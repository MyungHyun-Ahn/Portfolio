#if WITH_DEV_AUTOMATION_TESTS
#include "NearbyActors.h"
#include "NearbyMonster.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "UnrealClient.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

namespace
{
	// 화면이 없는 시험에서도 뼈를 평가한다. 재생 시각을 시험에서 직접 바꾸지 않는다.
	void AppendMotionSample(ANearbyMonster& monster, bool shouldObserveAttack, FString& outSample)
	{
		auto* pBody = monster.FindComponentByClass<USkeletalMeshComponent>();
		if (!FApp::CanEverRender())
		{
			pBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		auto* pNode = pBody->GetSingleNodeInstance();
		if (!pNode)
		{
			return;
		}
		const auto pawCm = pBody->GetSocketTransform(TEXT("bip01_l_finger0"), RTS_Component).GetLocation();
		// 구간 끝 직전의 float 시각이 반올림으로 끝 시각과 같아지지 않도록 유효 숫자 9자리로 남긴다.
		outSample.Appendf(TEXT(",%.6f,%s,%.9g,%.6f,%.3f"), monster.GetWorld()->GetTimeSeconds(),
			*GetNameSafe(pNode->GetCurrentAsset()), pNode->GetCurrentTime(), pNode->GetPlayRate(), pawCm.Z);
		if (shouldObserveAttack)
		{
			// 메시의 앞쪽은 +Y다. 재생 시각만 맞고 실제 자세가 멈춘 경우를 구분한다.
			const auto headCm = pBody->GetSocketTransform(TEXT("bip01_head"), RTS_Component).GetLocation();
			outSample.Appendf(TEXT(",%.3f,%.3f"), headCm.Y, pawCm.Y);
		}
	}
	// MonsterMovementWire.py가 보낸 통지가 실제 월드의 액터와 선택 상자에 반영됐는지 관찰한다.
	void ObserveMonsterMovement(UWorld* pWorld)
	{
		FString logPath;
		if (!pWorld || !pWorld->IsGameWorld() || !FParse::Value(FCommandLine::Get(), TEXT("abslog="), logPath))
		{
			return;
		}

		auto* pInstance = pWorld->GetGameInstance();
		const FString samplesPath = logPath + TEXT(".positions.csv");
		const bool shouldObserveAttack = FParse::Param(FCommandLine::Get(), TEXT("MonsterAttack"));
		const bool shouldObserveMotion = shouldObserveAttack || FParse::Param(FCommandLine::Get(), TEXT("MonsterMotion"));
		const bool shouldCapture = FParse::Param(FCommandLine::Get(), TEXT("MonsterMotionShots"));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(pInstance,
			[pInstance, samplesPath, shouldObserveMotion, shouldObserveAttack, shouldCapture](float)
			{
				UWorld* pCurrent = pInstance->GetWorld();
				if (!pCurrent || !pCurrent->HasBegunPlay() || !pCurrent->URL.HasOption(TEXT("MMOEntry=")))
				{
					return true;
				}

				if (shouldCapture && !FScreenshotRequest::IsScreenshotRequested())
				{
					const FString path = samplesPath + FString::Printf(TEXT("-%.3f.png"), pCurrent->GetTimeSeconds());
					FScreenshotRequest::RequestScreenshot(path, false, false);
				}
				for (TActorIterator<ANearbyMonster> it(pCurrent); it; ++it)
				{
					const FVector positionCm = it->GetActorLocation();
					const auto* pSelection = it->FindComponentByClass<UBoxComponent>();
					FString sample = FString::Printf(TEXT("%llu,%u,%.6f,%.6f,%.3f,%.3f,%u"),
						it->GetEntityId(), it->GetUniqueID(), positionCm.X, positionCm.Y, it->GetActorRotation().Yaw,
						pSelection->GetComponentRotation().Yaw, it->GetHp());
					if (shouldObserveMotion)
					{
						AppendMotionSample(**it, shouldObserveAttack, sample);
					}
					sample += TEXT("\n");
					if (!FFileHelper::SaveStringToFile(sample, *samplesPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
						&IFileManager::Get(), FILEWRITE_Append | FILEWRITE_AllowRead))
					{
						return false;
					}
				}
				return true;
			}));
	}

	FAutoConsoleCommandWithWorld g_observeMonsterMovement(TEXT("MMO.Test.MonsterMovement"), TEXT("Monster movement wire test"),
		FConsoleCommandWithWorldDelegate::CreateStatic(&ObserveMonsterMovement));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(CMonsterMovementTest, "MMO.GameClient.MonsterMovement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool CMonsterMovementTest::RunTest(const FString&)
{
	constexpr uint64 kEntityId = 0x100000007ULL;
	constexpr uint32 kMonsterId = 1;
	uint32 nameId = 0;
	uint32 scalePercent = 0;
	const char* pMeshPath = nullptr;
	const bool isLoaded = GameClientLib::GetMonster(kMonsterId, nameId, pMeshPath, scalePercent);
	const FString dataRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("GameData"));
	if (!TestTrue(TEXT("클라이언트 표 로드"), GameClientLib::LoadGameData(*dataRoot)))
	{
		return false;
	}

	UWorld* pWorld = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(pWorld);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(pWorld);
		pWorld->DestroyWorld(false);
		if (!isLoaded)
		{
			GameClientLib::UnloadGameData();
		}
	};
	pWorld->InitializeActorsForPlay(FURL());
	pWorld->BeginPlay();
	FNearbyActors nearby(*pWorld);
	nearby.SpawnMonster(kEntityId, -20, 50, kMonsterId, 50, 50);
	auto* pMonster = nearby.FindMonster(kEntityId);
	if (!TestNotNull(TEXT("스폰된 몬스터"), pMonster))
	{
		return false;
	}
	if (!pMonster->HasActorBegunPlay())
	{
		pMonster->DispatchBeginPlay();
	}

	// 외부 메시가 설치된 환경에서도 임시 도형으로 같은 이동 경로를 시험한다.
	pMonster->InitializeFromSpawn(kEntityId, nullptr, .55f, FText::GetEmpty(), 50, 50);
	auto* pBody = pMonster->FindComponentByClass<UStaticMeshComponent>();
	auto* pSelection = pMonster->FindComponentByClass<UBoxComponent>();
	if (!TestNotNull(TEXT("선택 상자"), pSelection) || !TestNotNull(TEXT("임시 도형"), pBody))
	{
		return false;
	}
	TestTrue(TEXT("처음에는 +X"), pMonster->GetActorForwardVector().Equals(FVector::ForwardVector));

	// 메시가 없어도 시전 좌표에서 조준 좌표로 몸과 선택 상자를 돌린다.
	constexpr uint32 kBiteSkillId = 100001;
	constexpr uint32 kClawSkillId = 100002;
	nearby.SkillCastStarted(kEntityId, kBiteSkillId, -20, 50, -20, -50);
	TestTrue(TEXT("물기 시전 방향"), pMonster->GetActorForwardVector().Equals(-FVector::RightVector));
	nearby.SkillActivated(kEntityId, kBiteSkillId, -20, 50, -120, 50);
	TestTrue(TEXT("물기 발동 때 방향 갱신"), pMonster->GetActorForwardVector().Equals(-FVector::ForwardVector));
	TestTrue(TEXT("선택 상자도 새 조준 방향"), pSelection->GetForwardVector().Equals(-FVector::ForwardVector));
	nearby.SkillCastStarted(kEntityId, kBiteSkillId, -20, 50, -20, 50);
	nearby.SkillActivated(kEntityId, kBiteSkillId, -20, 50, -20, 50);
	TestTrue(TEXT("조준 방향이 없으면 유지"), pMonster->GetActorForwardVector().Equals(-FVector::ForwardVector));
	nearby.SkillCastStarted(kEntityId, kClawSkillId, -20, 50, -20, -50);
	nearby.SkillActivated(kEntityId, kClawSkillId, -20, 50, 80, 50);
	TestTrue(TEXT("할퀴기는 시전 방향 유지"), pMonster->GetActorForwardVector().Equals(-FVector::RightVector));

	nearby.Move(kEntityId, -20, 80, false, 0, 400);
	TestEqual(TEXT("일반 이동은 즉시 반영"), pMonster->GetActorLocation(), FVector(-20, 80, 0));
	TestTrue(TEXT("임시 도형도 이동"), pBody->IsVisible() && pBody->GetComponentLocation().Y == 80.);
	TestTrue(TEXT("몸은 +Y"), pMonster->GetActorForwardVector().Equals(FVector::RightVector));
	TestTrue(TEXT("선택 상자도 +Y"), pSelection->GetForwardVector().Equals(FVector::RightVector));

	// 같은 자동화 프레임에서 월드를 여러 번 진행해도 매번 실제 액터 Tick이 실행되게 한다.
	TGuardValue<uint64> savedFrame(GFrameCounter, GFrameCounter);
	nearby.Move(kEntityId, 80, 80, true, 0, 400);
	TestEqual(TEXT("보정 시작 시 점프 없음"), pMonster->GetActorLocation(), FVector(-20, 80, 0));
	++GFrameCounter;
	pWorld->Tick(LEVELTICK_All, .05f);
	TestEqual(TEXT("0.05초에 차이의 절반 해소"), pMonster->GetActorLocation(), FVector(30, 80, 0));
	nearby.Move(kEntityId, 80, 100, false, 0, 400);
	TestEqual(TEXT("보정 중에도 최신 좌표를 따라감"), pMonster->GetActorLocation(), FVector(30, 100, 0));
	++GFrameCounter;
	pWorld->Tick(LEVELTICK_All, .05f);
	TestEqual(TEXT("피해 숫자 없이도 0.1초에 수렴"), pMonster->GetActorLocation(), FVector(80, 100, 0));
	TestFalse(TEXT("보정이 끝나면 Tick 종료"), pMonster->IsActorTickEnabled());

	nearby.Move(kEntityId, 120, 100, true, 0, 0);
	TestTrue(TEXT("정지 후 마지막 방향 유지"), pMonster->GetActorForwardVector().Equals(FVector::RightVector));
	++GFrameCounter;
	pWorld->Tick(LEVELTICK_All, .05f);
	TestEqual(TEXT("첫 보정의 중간 위치"), pMonster->GetActorLocation(), FVector(100, 100, 0));
	nearby.Move(kEntityId, -60, 20, true, 0, 0);
	TestEqual(TEXT("새 보정도 현재 표시 위치에서 시작"), pMonster->GetActorLocation(), FVector(100, 100, 0));
	++GFrameCounter;
	pWorld->Tick(LEVELTICK_All, .05f);
	TestEqual(TEXT("새 보정의 중간 위치"), pMonster->GetActorLocation(), FVector(20, 60, 0));
	++GFrameCounter;
	pWorld->Tick(LEVELTICK_All, .05f);
	TestEqual(TEXT("새 보정부터 0.1초에 수렴"), pMonster->GetActorLocation(), FVector(-60, 20, 0));

	nearby.Move(kEntityId, 120, 100, true, 0, 0);
	nearby.SpawnMonster(kEntityId, 10, -30, kMonsterId, 50, 50);
	TestTrue(TEXT("동일 ID의 액터 재사용"), nearby.FindMonster(kEntityId) == pMonster);
	TestEqual(TEXT("재등장 즉시 배치"), pMonster->GetActorLocation(), FVector(10, -30, 0));
	TestTrue(TEXT("재등장 방향 초기화"), pMonster->GetActorForwardVector().Equals(FVector::ForwardVector));
	nearby.Move(kEntityId, 0, -30, false, -400, 0);
	TestEqual(TEXT("이전 보정 잔여량 없음"), pMonster->GetActorLocation(), FVector(0, -30, 0));

	nearby.Move(kEntityId, 0, 70, true, 0, 0);
	++GFrameCounter;
	pWorld->Tick(LEVELTICK_All, .05f);
	TestEqual(TEXT("정지 보정 도중"), pMonster->GetActorLocation(), FVector(0, 20, 0));
	nearby.SkillHit(23, 1, kEntityId, 50, 0);
	nearby.Move(kEntityId, 120, 250, false, 0, 400);
	nearby.SkillCastStarted(kEntityId, kBiteSkillId, 0, 20, 0, 120);
	nearby.SkillActivated(kEntityId, kBiteSkillId, 0, 20, 100, 20);
	++GFrameCounter;
	pWorld->Tick(LEVELTICK_All, .1f);
	TestEqual(TEXT("사망한 위치 유지"), pMonster->GetActorLocation(), FVector(0, 20, 0));
	TestTrue(TEXT("사망한 방향 유지"), pMonster->GetActorForwardVector().Equals(-FVector::ForwardVector));
	TestTrue(TEXT("사망 후에도 피해 숫자는 갱신"), pMonster->IsActorTickEnabled());
	return true;
}
#endif
