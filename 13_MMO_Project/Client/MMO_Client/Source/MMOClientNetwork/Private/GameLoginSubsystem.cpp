#include "GameLoginSubsystem.h"
#include "SWorldTransitionCover.h"
#include "Engine/GameViewportClient.h"
#include "Misc/App.h"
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
#include "NiagaraSystem.h"
#include <string_view>
#include "GameLoginId.h"


bool UGameLoginSubsystem::EnsureGameData()
{
	// 기본은 Content/GameData다. -MMOGameData=<폴더>로 다른 묶음을 읽는다(에셋이 없을 때의 표시를 보는 시험 등).
	FString DataRoot = FPaths::ProjectContentDir() / TEXT("GameData");
	FParse::Value(FCommandLine::Get(), TEXT("MMOGameData="), DataRoot);
	DataRoot = FPaths::ConvertRelativePathToFull(DataRoot);
	if (!GameLoginBridge::LoadGameData(*DataRoot))
	{
		UE_LOG(LogTemp, Error,
			TEXT("event=game_data_load_failed data_root=%s | 클라이언트 게임 데이터를 읽지 못했습니다. 서버 목록과 이동이 꺼집니다."), *DataRoot);
		return false;
	}
	// 로드에 성공한 첫 호출에서 언어를 정하고 화면 문자열 키가 모두 있는지 확인한다.
	static bool bUiStringsChecked = false;
	static bool bUiStringsValid = false;
	if (!bUiStringsChecked)
	{
		bUiStringsChecked = true;
		FString Language;
		if (!FParse::Value(FCommandLine::Get(), TEXT("MMOLanguage="), Language))
		{
			GConfig->GetString(TEXT("MMO"), TEXT("Language"), Language, GGameIni);
		}
		GameLoginBridge::SetLanguage(Language.Equals(TEXT("en"), ESearchCase::IgnoreCase) ?
			GameLoginBridge::ELanguage::English : GameLoginBridge::ELanguage::Korean);
		bUiStringsValid = true;
		for (uint32 Id = static_cast<uint32>(EMMOUiString::First); Id <= static_cast<uint32>(EMMOUiString::Last); ++Id)
		{
			const char* pText = nullptr;
			if (!GameLoginBridge::GetText(Id, pText))
			{
				bUiStringsValid = false;
				UE_LOG(LogTemp, Error, TEXT("event=ui_string_missing string_id=%u | String 표에 화면 문자열이 없습니다."), Id);
			}
		}
	}
	return bUiStringsValid;
}

FText UGameLoginSubsystem::GetText(EMMOUiString Key)
{
	check(IsInGameThread());
	const char* pText = nullptr;
	// 화면이 프레임마다 부르므로 이미 로드된 경우를 먼저 본다. 실패하면 로드(와 언어 초기화)를 한 번 시도한다.
	if (!GameLoginBridge::GetText(static_cast<unsigned int>(Key), pText) &&
		(!EnsureGameData() || !GameLoginBridge::GetText(static_cast<unsigned int>(Key), pText)))
	{
		return FText::FromString(FString::Printf(TEXT("#%u"), static_cast<uint32>(Key)));
	}
	return FText::FromString(UTF8_TO_TCHAR(pText));
}

EMMOLanguage UGameLoginSubsystem::GetLanguage()
{
	check(IsInGameThread());
	EnsureGameData();	// 시작 언어(실행 인자, 설정)를 먼저 반영한다.
	return static_cast<EMMOLanguage>(GameLoginBridge::GetLanguage());
}

void UGameLoginSubsystem::SetLanguage(EMMOLanguage Language)
{
	check(IsInGameThread());
	EnsureGameData();	// 시작 언어 초기화가 이 선택을 덮어쓰지 않게 먼저 끝낸다.
	GameLoginBridge::SetLanguage(static_cast<GameLoginBridge::ELanguage>(Language));
	GConfig->SetString(TEXT("MMO"), TEXT("Language"), Language == EMMOLanguage::English ? TEXT("en") : TEXT("ko"), GGameIni);
	GConfig->Flush(false, GGameIni);
}

int32 UGameLoginSubsystem::GetServerCount()
{
	check(IsInGameThread());
	if (!EnsureGameData())
	{
		return 0;
	}
	int32 Count = 0;
	unsigned int ServerId = 0;
	const char* pName = nullptr;
	const char* pIp = nullptr;
	unsigned short Port = 0;
	while (GameLoginBridge::GetServer(static_cast<unsigned int>(Count), ServerId, pName, pIp, Port))
	{
		++Count;
	}
	return Count;
}

bool UGameLoginSubsystem::GetServer(int32 Index, uint32& OutServerId, FString& OutName)
{
	check(IsInGameThread());
	unsigned int ServerId = 0;
	const char* pName = nullptr;
	const char* pIp = nullptr;
	unsigned short Port = 0;
	if (Index < 0 || !EnsureGameData() || !GameLoginBridge::GetServer(static_cast<unsigned int>(Index), ServerId, pName, pIp, Port))
	{
		return false;
	}
	OutServerId = ServerId;
	OutName = UTF8_TO_TCHAR(pName);
	return true;
}

bool UGameLoginSubsystem::SubmitLoginId(const FString& Id, uint32 ServerId)
{
	check(IsInGameThread());
	// 서버·네이티브 클라이언트와 같은 규칙(영문 대소문자·숫자·'_' 1~20자)으로 세션을 건드리기 전에 거른다.
	if (!Game::IsValidLoginId(std::wstring_view(*Id, Id.Len())))
	{
		return false;
	}
	// 다른 서버를 고르면 이전 서버와의 세션을 닫고 새로 만든다.
	if (bEntryFailed || (Session && SessionServerId != ServerId))
	{
		CloseSession();
	}
	if (!Session)
	{
		// 시험 러너는 자기 loopback peer의 포트를 명령줄로 넘긴다. 그 외에는 선택한 서버 목록 행으로 접속한다.
		FString Ip;
		int32 Port = 0;
		FString PortText;
		if (FParse::Value(FCommandLine::Get(), TEXT("-MMOGamePort="), PortText))
		{
			if (PortText.Len() > 5 || !PortText.IsNumeric() || !LexTryParseString(Port, *PortText) || Port <= 0 || Port > MAX_uint16)
			{
				bStartFailed = true;
				return false;
			}
			Ip = TEXT("127.0.0.1");
			EnsureGameData();	// 실패해도 접속은 하고 이동만 끈다.
		}
		else
		{
			unsigned int RowServerId = 0;
			const char* pName = nullptr;
			const char* pIp = nullptr;
			unsigned short RowPort = 0;
			for (unsigned int Index = 0; EnsureGameData() && GameLoginBridge::GetServer(Index, RowServerId, pName, pIp, RowPort); ++Index)
			{
				if (RowServerId == ServerId)
				{
					Ip = UTF8_TO_TCHAR(pIp);
					Port = RowPort;
					break;
				}
			}
			if (Ip.IsEmpty())
			{
				bStartFailed = true;
				return false;
			}
		}
		Session = GameLoginBridge::Create(TCHAR_TO_ANSI(*Ip), static_cast<uint16>(Port));
		bStartFailed = !Session;
		if (!Session)
		{
			return false;
		}
		// UE 입력과 같은 MMOMovementSettings 섹션을 읽되, 네트워크 모듈은 게임 모듈에 의존하지 않는다.
		const TCHAR* MovementSection = TEXT("/Script/MMO_Client.MMOMovementSettings");
		double MarginCm, HoldSeconds;
		if (!GConfig->GetDouble(MovementSection, TEXT("ApproachMarginCm"), MarginCm, GGameIni) ||
			!GConfig->GetDouble(MovementSection, TEXT("HoldIntervalSeconds"), HoldSeconds, GGameIni) ||
			!Session->ConfigureApproach(MarginCm, HoldSeconds))
		{
			UE_LOG(LogTemp, Error, TEXT("event=invalid_approach_settings | Invalid approach margin or hold interval"));
			GameLoginBridge::Destroy(Session);
			Session = nullptr;
			bStartFailed = true;
			return false;
		}
		SessionServerId = ServerId;
		FWorldDelegates::OnWorldCleanup.AddWeakLambda(this, [this](UWorld* World, bool, bool)
		{
			// 출발 월드의 여행은 연결을 유지하고 입장 월드의 종료만 정리한다.
			if (CompletionWorld.Get() == World) CloseSession();
		});
		GEngine->OnTravelFailure().AddWeakLambda(this, [this](UWorld* FailedWorld, ETravelFailure::Type, const FString&)
		{
			if (FailedWorld && FailedWorld == GetGameInstance()->GetWorld())
			{
				FailWorldEntry();
			}
		});
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UGameLoginSubsystem::TickSession));
	}
	if (!Session->Submit(*Id)) return false;
	CompletionWorld.Reset();
	return true;
}

void UGameLoginSubsystem::ShowCover()
{
	RemoveCover();
	auto* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!FApp::CanEverRender() || !Viewport || !Viewport->GetGameViewportWidget().IsValid()) return;
	CoverViewport = Viewport;
	Cover = SNew(SWorldTransitionCover).Message(GetText(EMMOUiString::LoginWaiting));
	Viewport->AddViewportWidgetContent(Cover.ToSharedRef(), MAX_int32);
}

void UGameLoginSubsystem::RemoveCover()
{
	if (Cover && CoverViewport.IsValid()) CoverViewport->RemoveViewportWidgetContent(Cover.ToSharedRef());
	Cover.Reset();
	CoverViewport.Reset();
	bFading = false;
	FadeSeconds = 0.f;
}

bool UGameLoginSubsystem::HasPaintedTravelCover() const
{
	return !bEntryFailed && (Cover ? Cover->HasPainted() : !FApp::CanEverRender());
}

void UGameLoginSubsystem::FailWorldEntry()
{
	bEntryFailed = true;
	bAwaitingCover = false;
	DepartureWorld.Reset();
	TravelTicket.Reset();
	RemoveCover();
}

void UGameLoginSubsystem::OnSelfCameraView(const UWorld* World, uint64 EntityId)
{
	uint64 Id;
	int32 X, Y;
	if (Cover && !bFading && GetSelfSpawn(World, Id, X, Y) && EntityId == Id)
	{
		// 현재 뷰의 제출이 끝난 다음 세션 틱부터만 불투명도를 낮춘다.
		bFading = true;
	}
}

bool UGameLoginSubsystem::TickSession(float DeltaSeconds)
{
	check(IsInGameThread());
	UWorld* World = GetGameInstance()->GetWorld();
	// 진행 → 수신 순서다. 지난 프레임까지의 이동만 이번 경과 시간만큼 진행하고, 이번에 받은 통지·보정은 받은 좌표에 둔 채
	// 다음 프레임부터 진행한다. 긴 프레임 직후에도 새 통지를 그 시간만큼 앞질러 보내지 않는다.
	// 서버 틱과 맞추지 않는다. 직선 등속 이동이라 경과 시간을 나눠 진행해도 같은 시각의 위치는 같다.
	if (CanMove(World))
	{
		Session->StepMovement(Nearby.Get(), DeltaSeconds);
	}
	if (Nearby) Nearby->StepSkillFlashes(DeltaSeconds);
	const auto PreviousPhase = Session->GetPhase();
	Session->Tick(World && World == CompletionWorld.Get() && !World->bIsTearingDown ? Nearby.Get() : nullptr, DeltaSeconds);
	if (Nearby && Session->GetPhase() == GameLoginBridge::EPhase::Failed)
	{
		Nearby->Clear();
		Nearby.Reset();
		CompletionWorld.Reset();
	}
	if (Session->GetPhase() == GameLoginBridge::EPhase::Failed || Session->IsEntryRejected())
	{
		FailWorldEntry();
	}
	else if (PreviousPhase != GameLoginBridge::EPhase::Accepted && Session->GetPhase() == GameLoginBridge::EPhase::Accepted)
	{
		ShowCover();
	}
	if (bFading && Cover)
	{
		constexpr float DurationSeconds = 0.25f;
		FadeSeconds += DeltaSeconds;
		if (FadeSeconds >= DurationSeconds) RemoveCover();
		else Cover->SetRenderOpacity(1.f - FadeSeconds / DurationSeconds);
	}
	unsigned int MapId = 0;
	unsigned long long InstanceId = 0;
	if (PendingMoveMapId != 0 && !Session->IsWorldMovePending())
	{
		// 응답이 왔다. 승인이면 아래에서 새 인스턴스로의 이동이 시작되고, 인스턴스가 그대로면 거절이다.
		if (Session->GetApprovedWorld(MapId, InstanceId) && InstanceId == TravelInstanceId)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=world_move_rejected map=%u | 맵 이동이 거절됐습니다. 지금 맵에 머뭅니다."), PendingMoveMapId);
		}
		PendingMoveMapId = 0;
	}
	if (!Session->GetApprovedWorld(MapId, InstanceId))
	{
		PendingMoveMapId = 0;
		bMovementConfigured = false;
		TravelMapId = 0;
		TravelInstanceId = 0;
		TravelTicket.Reset();
		return true;
	}
	// 승인된 맵의 레벨은 Map 테이블의 LevelAssetPath다. 없으면 Target이 비어 이동도 완료 요청도 하지 않는다.
	const char* pLevelAssetPath = nullptr;
	const bool bHasLevel = GameLoginBridge::GetMapLevel(MapId, pLevelAssetPath);
	const FString Target = bHasLevel ? FString(UTF8_TO_TCHAR(pLevelAssetPath)) : FString();
	if (bEntryFailed || !World || World->GetGameInstance() != GetGameInstance() || !World->IsGameWorld() || World->bIsTearingDown) return true;
	if (TravelMapId != MapId || TravelInstanceId != InstanceId)
	{
		if (!Cover || TravelInstanceId != 0) ShowCover();
		bAwaitingCover = true;
		TravelMapId = MapId;
		TravelInstanceId = InstanceId;
		CompletionWorld.Reset();
		TravelTicket.Reset();
			}
			if (bAwaitingCover)
			{
				if (Cover && !Cover->HasPainted()) return true;
				bAwaitingCover = false;
				if (Nearby) Nearby->Clear();
		Nearby.Reset();
		bMovementConfigured = Session->ConfigureMovement(MapId);
		if (!bMovementConfigured)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=self_movement_disabled map=%u | 이동 데이터를 설정하지 못했습니다. 월드 입장은 계속합니다."), MapId);
		}
		if (!bHasLevel)
				{
					FailWorldEntry();
			UE_LOG(LogTemp, Error, TEXT("event=world_level_missing map=%u | Map 테이블에 레벨 경로가 없습니다."), MapId);
			return true;
		}
		if (!FPackageName::DoesPackageExist(Target))
				{
					FailWorldEntry();
			UE_LOG(LogTemp, Error, TEXT("event=world_package_missing package=%s"), *Target);
			return true;
		}
		DepartureWorld = World;
		TravelTicket = FGuid::NewGuid().ToString();
		UE_LOG(LogTemp, Log, TEXT("event=world_travel_requested map=%u instance=%llu package=%s"), MapId, InstanceId, *Target);
		UGameplayStatics::OpenLevel(World, FName(*Target), true, TEXT("game=/Script/MMO_Client.MMOEntryGameMode?MMOEntry=") + TravelTicket);
	}
	else if (!TravelTicket.IsEmpty() && DepartureWorld.Get() != World && World->HasBegunPlay())
		{
			DepartureWorld.Reset();
			if (UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != Target || TravelTicket != World->URL.GetOption(TEXT("MMOEntry="), TEXT("")))
			{
				FailWorldEntry();
				return true;
			}
		TravelTicket.Reset(); // 접수 실패도 자동 재시도하지 않는다.
		const bool bSubmitted = Session->RequestCompletion();
		if (bSubmitted)
		{
			CompletionWorld = World;
			PreloadSkillAssets();
			Nearby = MakePimpl<FNearbyActors>(*World);
		}
		else FailWorldEntry();
		UE_LOG(LogTemp, Log, TEXT("event=world_ready map=%u instance=%llu submitted=%d"), MapId, InstanceId, bSubmitted);
	}
	return true;
}

bool UGameLoginSubsystem::CanMove(const UWorld* World) const
{
	return bMovementConfigured && IsEnteredWorld(World);
}

bool UGameLoginSubsystem::IsEnteredWorld(const UWorld* World) const
{
	return World && World == CompletionWorld.Get() && World == GetGameInstance()->GetWorld() && !World->bIsTearingDown && Session &&
		Session->GetPhase() == GameLoginBridge::EPhase::Accepted;
}

bool UGameLoginSubsystem::StartSelfMove(const UWorld* World, double X, double Y, bool bHeldSample)
{
	return CanMove(World) && Session->StartSelfMove(X, Y, bHeldSample);
}

bool UGameLoginSubsystem::RequestSkill(const UWorld* World, uint32 SkillId, uint64 Target, FVector2D Aim)
{
	return CanMove(World) && Session->RequestSkill(Nearby.Get(), SkillId, Target, FMath::RoundToInt32(Aim.X), FMath::RoundToInt32(Aim.Y));
}

bool UGameLoginSubsystem::RequestSkillOrApproach(const UWorld* World, uint32 SkillId, uint64 Target)
{
	return CanMove(World) && Session->RequestSkillOrApproach(Nearby.Get(), SkillId, Target);
}

void UGameLoginSubsystem::CancelApproach(const UWorld* World)
{
	if (CanMove(World))
	{
		Session->CancelApproach();
	}
}

ANearbyMonster* UGameLoginSubsystem::FindApproachTarget(const UWorld* World) const
{
	unsigned long long Target{};
	return CanMove(World) && Nearby && Session->FindApproachTarget(Target) ? Nearby->FindMonster(Target) : nullptr;
}

TOptional<float> UGameLoginSubsystem::SelfCastProgress(const UWorld* World) const
{
	double Fraction{};
	if (IsEnteredWorld(World) && Session->GetSelfCastProgress(Fraction))
	{
		return static_cast<float>(Fraction);
	}
	return {};
}

float UGameLoginSubsystem::SkillReadyFraction(const UWorld* World, uint32 SkillId) const
{
	double Remain, Total;
	if (CanMove(World) && Session->GetSkillCooldown(SkillId, Remain, Total) && Total > 0)
		return FMath::Clamp(1. - Remain / Total, 0., 1.);
	return 1.f;
}

void UGameLoginSubsystem::StopSelfMove(const UWorld* World)
{
	if (CanMove(World)) Session->StopSelfMove();
}

bool UGameLoginSubsystem::RequestWorldMove(const UWorld* World, uint32 MapId)
{
	// 이동 설정에 실패한 맵에서도 다른 맵으로 나갈 수 있어야 한다. 입장 완료와 중복 요청은 공용 RequestWorldMove가 판정한다.
	if (!IsEnteredWorld(World) || !Session->RequestWorldMove(MapId))
	{
		return false;
	}
	PendingMoveMapId = MapId;
	UE_LOG(LogTemp, Log, TEXT("event=world_move_requested map=%u | 맵 이동을 요청했습니다."), MapId);
	return true;
}

void UGameLoginSubsystem::DrawSkillAreas(const UWorld* World, ULineBatchComponent& Lines, double FloorZ) const
{
	if (Nearby && IsEnteredWorld(World)) Nearby->DrawSkillAreas(Lines, FloorZ);
}

bool UGameLoginSubsystem::GetSelfDestination(const UWorld* World, FVector2D& Destination) const
{
	return CanMove(World) && Session->GetSelfDestination(Destination.X, Destination.Y);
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
	RemoveCover();
	DepartureWorld.Reset();
	bAwaitingCover = false;
	bEntryFailed = false;
	bMovementConfigured = false;
	if (Nearby) Nearby->Clear();
	Nearby.Reset();
	CompletionWorld.Reset();
	TravelMapId = 0;
	TravelInstanceId = 0;
	PendingMoveMapId = 0;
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

void UGameLoginSubsystem::PreloadSkillAssets()
{
	if (bSkillAssetsPreloaded)
	{
		return;
	}
	bSkillAssetsPreloaded = true;
	TSet<FString> Paths;
	GameLoginBridge::VisitSkillAssetPaths([](const char* AssetPath, void* Context)
	{
		static_cast<TSet<FString>*>(Context)->Add(UTF8_TO_TCHAR(AssetPath));
	}, &Paths);
	int32 Missing = 0;
	for (const FString& Path : Paths)
	{
		const FSoftObjectPath Asset(Path);
		UObject* Loaded = Asset.IsValid() && FPackageName::DoesPackageExist(Asset.GetLongPackageName()) ? Asset.TryLoad() : nullptr;
		if (!Loaded)
		{
			// 없는 에셋은 발동할 때 FNearbyActors가 경고하고 그 연출 없이 표시한다.
			++Missing;
			continue;
		}
#if WITH_EDITOR
		if (auto* System = Cast<UNiagaraSystem>(Loaded); System && System->HasOutstandingCompilationRequests())
		{
			System->WaitForCompilationComplete(false, false);
		}
#endif
		SkillAssets.Add(Loaded);
	}
	UE_LOG(LogTemp, Log, TEXT("event=skill_assets_preloaded loaded=%d missing=%d | 스킬 연출 에셋을 미리 읽었습니다."), SkillAssets.Num(), Missing);
}

void UGameLoginSubsystem::Deinitialize()
{
	CloseSession();
	GameLoginBridge::UnloadGameData();
	Super::Deinitialize();
}
