#include "GameLoginSubsystem.h"
#include "NearbyActors.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	// Server/GameServer/Config.conf: ContentsRuntime.CONTENTS_FPS = 20.
	constexpr double MovementTickSeconds = 1.0 / 20.0;
}

bool UGameLoginSubsystem::SubmitLoginId(const FString& Id)
{
	check(IsInGameThread());
	if (Id.IsEmpty() || Id.Len() > 20)
	{
		return false;
	}
	for (int32 Index = 0; Index < Id.Len(); ++Index)
	{
		if (Id[Index] < TEXT('0') || Id[Index] > TEXT('9'))
		{
			return false;
		}
	}
	if (!Session)
	{
		FString PortText;
		if (!FParse::Value(FCommandLine::Get(), TEXT("-MMOGamePort="), PortText) && GConfig)
		{
			GConfig->GetString(TEXT("GameLogin"), TEXT("Port"), PortText, GGameIni);
		}
		int32 Port = 0;
		if (PortText.IsEmpty() || PortText.Len() > 5 || !PortText.IsNumeric() || !LexTryParseString(Port, *PortText) || Port <= 0 || Port > MAX_uint16)
		{
			bStartFailed = true;
			return false;
		}
		Session = GameLoginBridge::Create(static_cast<uint16>(Port));
		bStartFailed = !Session;
		if (!Session)
		{
			return false;
		}
		// 클라이언트 게임 데이터는 세션을 만들 때 한 번 로드한다. 실패해도 접속은 하고 이동만 끈다.
		const FString DataRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("GameData"));
		if (!Session->LoadGameData(*DataRoot))
		{
			UE_LOG(LogTemp, Warning, TEXT("event=game_data_load_failed data_root=%s | 클라이언트 게임 데이터를 읽지 못했습니다. 이동은 꺼집니다."), *DataRoot);
		}
		FWorldDelegates::OnWorldCleanup.AddWeakLambda(this, [this](UWorld* World, bool, bool)
		{
			// 출발 월드의 여행은 연결을 유지하고 입장 월드의 종료만 정리한다.
			if (CompletionWorld.Get() == World) CloseSession();
		});
		GEngine->OnTravelFailure().AddWeakLambda(this, [this](UWorld* FailedWorld, ETravelFailure::Type, const FString&)
		{
			if (FailedWorld && FailedWorld == GetGameInstance()->GetWorld())
			{
				TravelTicket.Reset();
				if (CompletionWorld.Get() == FailedWorld) CloseSession();
			}
		});
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UGameLoginSubsystem::TickSession));
	}
	if (!Session->Submit(*Id)) return false;
	CompletionWorld.Reset();
	return true;
}

bool UGameLoginSubsystem::TickSession(float DeltaSeconds)
{
	check(IsInGameThread());
	UWorld* World = GetGameInstance()->GetWorld();
	Session->Tick(World && World == CompletionWorld.Get() && !World->bIsTearingDown ? Nearby.Get() : nullptr);
	if (Nearby && Session->GetPhase() == GameLoginBridge::EPhase::Failed)
	{
		Nearby->Clear();
		Nearby.Reset();
		CompletionWorld.Reset();
	}
	unsigned int MapId = 0;
	unsigned long long InstanceId = 0;
	if (!Session->GetApprovedWorld(MapId, InstanceId))
	{
		bMovementConfigured = false;
		MovementAccumulator = 0.0;
		TravelMapId = 0;
		TravelInstanceId = 0;
		TravelTicket.Reset();
		return true;
	}
	static const FString Target(TEXT("/Game/Maps/Lvl_FlatTest"));
	if (!World || World->GetGameInstance() != GetGameInstance() || !World->IsGameWorld() || World->bIsTearingDown) return true;
	if (TravelMapId != MapId || TravelInstanceId != InstanceId)
	{
		TravelMapId = MapId;
		TravelInstanceId = InstanceId;
		CompletionWorld.Reset();
		TravelTicket.Reset();
		if (Nearby) Nearby->Clear();
		Nearby.Reset();
		MovementAccumulator = 0.0;
		bMovementConfigured = Session->ConfigureMovement(MapId, MovementTickSeconds);
		if (!bMovementConfigured)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=self_movement_disabled map=%u | 이동 데이터를 설정하지 못했습니다. 월드 입장은 계속합니다."), MapId);
		}
		if (!FPackageName::DoesPackageExist(Target))
		{
			UE_LOG(LogTemp, Error, TEXT("event=world_package_missing package=%s"), *Target);
			return true;
		}
		TravelTicket = FGuid::NewGuid().ToString();
		UE_LOG(LogTemp, Log, TEXT("event=world_travel_requested map=%u instance=%llu package=%s"), MapId, InstanceId, *Target);
		UGameplayStatics::OpenLevel(World, FName(*Target), true, TEXT("game=/Script/MMO_Client.MMOEntryGameMode?MMOEntry=") + TravelTicket);
	}
	else if (!TravelTicket.IsEmpty() && World->HasBegunPlay() && UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) == Target &&
		TravelTicket == World->URL.GetOption(TEXT("MMOEntry="), TEXT("")))
	{
		TravelTicket.Reset(); // 접수 실패도 자동 재시도하지 않는다.
		const bool bSubmitted = Session->RequestCompletion();
		if (bSubmitted)
		{
			CompletionWorld = World;
			Nearby = MakePimpl<FNearbyActors>(*World);
		}
		UE_LOG(LogTemp, Log, TEXT("event=world_ready map=%u instance=%llu submitted=%d"), MapId, InstanceId, bSubmitted);
	}
	if (CanMove(World))
	{
		MovementAccumulator += DeltaSeconds;
		while (MovementAccumulator >= MovementTickSeconds)
		{
			Session->StepMovement(Nearby.Get());
			MovementAccumulator -= MovementTickSeconds;
		}
	}
	else MovementAccumulator = 0.0;
	return true;
}

bool UGameLoginSubsystem::CanMove(const UWorld* World) const
{
	return bMovementConfigured && World && World == CompletionWorld.Get() && World == GetGameInstance()->GetWorld() &&
		!World->bIsTearingDown && Session && Session->GetPhase() == GameLoginBridge::EPhase::Accepted;
}

bool UGameLoginSubsystem::StartSelfMove(const UWorld* World, double X, double Y, bool bHeldSample)
{
	return CanMove(World) && Session->StartSelfMove(X, Y, bHeldSample);
}

void UGameLoginSubsystem::StopSelfMove(const UWorld* World)
{
	if (CanMove(World)) Session->StopSelfMove();
}

bool UGameLoginSubsystem::GetSelfMotion(const UWorld* World, double& X, double& Y, double& VX, double& VY) const
{
	return CanMove(World) && Session->GetSelfMotion(X, Y, VX, VY);
}

bool UGameLoginSubsystem::GetSelfSpawn(const UWorld* World, uint64& Id, int32& X, int32& Y) const
{
	return World && CompletionWorld.Get() == World && GetGameInstance()->GetWorld() == World &&
		!World->bIsTearingDown && Session && Session->GetPhase() == GameLoginBridge::EPhase::Accepted &&
		Session->GetSelfSpawn(Id, X, Y);
}

EGameLoginPhase UGameLoginSubsystem::GetLoginPhase() const
{
	if (!Session)
	{
		return bStartFailed ? EGameLoginPhase::Failed : EGameLoginPhase::Idle;
	}
	using GameLoginBridge::EPhase;
	switch (Session->GetPhase())
	{
	case EPhase::Idle: return EGameLoginPhase::Idle;
	case EPhase::Connecting: return EGameLoginPhase::Connecting;
	case EPhase::Waiting: return EGameLoginPhase::Waiting;
	case EPhase::Rejected: return EGameLoginPhase::Rejected;
	case EPhase::Accepted: return EGameLoginPhase::Accepted;
	default: return EGameLoginPhase::Failed;
	}
}

void UGameLoginSubsystem::CloseSession()
{
	bMovementConfigured = false;
	MovementAccumulator = 0.0;
	if (Nearby) Nearby->Clear();
	Nearby.Reset();
	CompletionWorld.Reset();
	TravelMapId = 0;
	TravelInstanceId = 0;
	TravelTicket.Reset();
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	if (GEngine) GEngine->OnTravelFailure().RemoveAll(this);
	FTSTicker::RemoveTicker(TickHandle);
	TickHandle.Reset();
	if (Session)
	{
		GameLoginBridge::Destroy(Session);
		Session = nullptr;
	}
}

void UGameLoginSubsystem::Deinitialize()
{
	CloseSession();
	Super::Deinitialize();
}
