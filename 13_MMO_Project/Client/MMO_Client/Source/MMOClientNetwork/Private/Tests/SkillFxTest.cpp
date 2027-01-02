#if WITH_DEV_AUTOMATION_TESTS
#include "NearbyActors.h"
#include "NearbyMonster.h"
#include "Engine/Engine.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// 클라이언트 표를 읽는다. 이미 읽혀 있었으면 시험이 끝나도 내리지 않는다.
	bool LoadTables(FAutomationTestBase& Test, bool& bAlreadyLoaded)
	{
		uint32 Name, CooldownMs, CastMs, ProjectileRadius;
		bAlreadyLoaded = GameClientLib::GetSkill(1, Name, CooldownMs, CastMs, ProjectileRadius);
		const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("GameData"));
		return Test.TestTrue(TEXT("Client tables loaded"), GameClientLib::LoadGameData(*Root));
	}

	// 스킬의 이펙트 행. 이펙트가 없으면 false다.
	bool FindSkillEffect(uint32 Skill, bool bWindup, GameClientLib::SEffect& OutEffect)
	{
		uint32 CastEffectId = 0, ActivateEffectId = 0, ObjectEffectId = 0;
		const char* Material = nullptr;
		return GameClientLib::GetSkillEffects(Skill, CastEffectId, ActivateEffectId, ObjectEffectId, Material) &&
			GameClientLib::GetEffect(bWindup ? CastEffectId : ActivateEffectId, OutEffect);
	}

	bool AssetExists(const char* Path)
	{
		const FSoftObjectPath Asset(UTF8_TO_TCHAR(Path));
		return Asset.IsValid() && FPackageName::DoesPackageExist(Asset.GetLongPackageName());
	}

	template<typename TActor>
	TArray<TActor*> ActorsOf(UWorld* World)
	{
		TArray<TActor*> Result;
		for (TActorIterator<TActor> It(World); It; ++It) Result.Add(*It);
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(CMonsterAttackFxTest, "MMO.GameClient.MonsterAttackFx",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool CMonsterAttackFxTest::RunTest(const FString&)
{
	bool isAlreadyLoaded = false;
	if (!LoadTables(*this, isAlreadyLoaded))
	{
		return false;
	}
	auto* pWorld = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(pWorld);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(pWorld);
		pWorld->DestroyWorld(false);
		if (!isAlreadyLoaded)
		{
			GameClientLib::UnloadGameData();
		}
	};
	FNearbyActors nearby(*pWorld);
	constexpr uint64 kCaster = 0x100000001ULL;
	nearby.SpawnMonster(kCaster, -20, 50, 2, 150, 150);
	auto* pMonster = nearby.FindMonster(kCaster);
	if (!TestNotNull(TEXT("시전자"), pMonster))
	{
		return false;
	}
	constexpr uint32 kBite = 100001;
	constexpr uint32 kClaw = 100002;
	for (const uint32 skill : {kBite, kClaw})
	{
		const bool isBite = skill == kBite;
		GameClientLib::SEffect effect{};
		if (!TestTrue(isBite ? TEXT("물기 발동 이펙트") : TEXT("할퀴기 발동 이펙트"), FindSkillEffect(skill, false, effect)))
		{
			continue;
		}
		// 시전만으로는 나오지 않는다. 물기는 발동 순간 +X에서 +Y로, 할퀴기는 처음부터 -Y로 향한다.
		nearby.SkillCastStarted(kCaster, skill, -20, 50, isBite ? 80 : -20, isBite ? 50 : -50);
		TestTrue(TEXT("시전 중 메시 없음"), ActorsOf<AStaticMeshActor>(pWorld).IsEmpty());
		nearby.SkillActivated(kCaster, skill, -20, 50, -20, isBite ? 150 : -50);
		const auto actors = ActorsOf<AStaticMeshActor>(pWorld);
		if (!TestEqual(TEXT("발동마다 한 개"), actors.Num(), 1))
		{
			return false;
		}
		auto* pActor = actors[0];
		auto* pBody = pActor->GetStaticMeshComponent();
		UStaticMesh* pMesh = pBody->GetStaticMesh();
		if (!TestNotNull(TEXT("발동 메시"), pMesh))
		{
			return false;
		}
		TestEqual(TEXT("메시 종류"), pMesh->GetFName(), FName(isBite ? TEXT("SM_Bite") : TEXT("SM_Claw")));
		TestTrue(TEXT("시전자 발밑 기준"), pActor->GetActorLocation().Equals(FVector(-20, 50, 0)));
		const FVector direction = isBite ? FVector::RightVector : -FVector::RightVector;
		TestTrue(TEXT("몸과 같은 조준 방향"), pActor->GetActorForwardVector().Equals(direction) &&
			pMonster->GetActorForwardVector().Equals(direction));
		// 표의 원본 크기가 아니라 실제 임포트된 메시의 앞쪽 끝으로 검사한다.
		const auto boundsCm = pMesh->GetBoundingBox();
		const double scale = pActor->GetActorScale3D().X;
		if (isBite)
		{
			TestTrue(TEXT("입 근처"), FMath::IsNearlyEqual(boundsCm.GetCenter().X * scale, 90., 5.));
		}
		else
		{
			GameClientLib::SSkillArea area{};
			TestTrue(TEXT("실제 발톱 궤적과 판정 반지름"), GameClientLib::GetSkillArea(skill, -20, 50, -20, -50, area) &&
				FMath::IsNearlyEqual(boundsCm.Max.X * scale, double(area.radius), 1.));
		}
		const double durationSeconds = effect.displayMs / 1000.;
		auto* pMaterial = Cast<UMaterialInstanceDynamic>(pBody->GetMaterial(0));
		nearby.StepSkillFx(durationSeconds * .75);
		TestTrue(TEXT("재질 진행률"), IsValid(pActor) && pMaterial &&
			FMath::IsNearlyEqual(pMaterial->K2_GetScalarParameterValue(TEXT("Phase")), .75f));
		nearby.StepSkillFx(durationSeconds * .25 + .001);
		TestTrue(TEXT("표시가 끝나면 제거"), ActorsOf<AStaticMeshActor>(pWorld).IsEmpty());
		nearby.SkillActivated(kCaster, skill, -20, 50, -20, 50);
		TestTrue(TEXT("방향이 없으면 생략"), ActorsOf<AStaticMeshActor>(pWorld).IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillFxScaleTest, "MMO.GameClient.SkillFxScale", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillFxScaleTest::RunTest(const FString&)
{
	GameClientLib::SEffect Effect{"/Game/Test.Test", 0.f, 1.f, 1.5f, 2.f, 1.f, 0, 300.f, 0.f, 0.f, nullptr};
	GameClientLib::SSkillArea Area{};
	TestTrue(TEXT("No area keeps the table scale"), SkillFx::GetEffectScale(Effect, nullptr).Equals(FVector(1, 1.5, 2)));
	Area.shape = GameClientLib::EAreaShape::Circle;
	Area.radius = 450;
	TestTrue(TEXT("Circle stretches X and Y by the art radius"), SkillFx::GetEffectScale(Effect, &Area).Equals(FVector(1.5, 2.25, 2)));
	Area.shape = GameClientLib::EAreaShape::Cone;
	TestTrue(TEXT("Cone uses the same radius rule"), SkillFx::GetEffectScale(Effect, &Area).Equals(FVector(1.5, 2.25, 2)));
	Area.shape = GameClientLib::EAreaShape::Rectangle;
	Area.length = 300;
	Area.halfWidth = 150;
	TestTrue(TEXT("Rectangle without art size keeps the table scale"), SkillFx::GetEffectScale(Effect, &Area).Equals(FVector(1, 1.5, 2)));
	Effect.artLengthCm = 600.f;
	Effect.artWidthCm = 150.f;
	TestTrue(TEXT("Rectangle scales length and full width separately"), SkillFx::GetEffectScale(Effect, &Area).Equals(FVector(.5, 3, 2)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillFxTimingTest, "MMO.GameClient.SkillFxTiming", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillFxTimingTest::RunTest(const FString&)
{
	bool bAlreadyLoaded = false;
	if (!LoadTables(*this, bAlreadyLoaded)) return false;
	ON_SCOPE_EXIT { if (!bAlreadyLoaded) GameClientLib::UnloadGameData(); };
	GameClientLib::SEffect Sweep, PierceCast;
	uint32 Name, CooldownMs, CastMs, ProjectileRadius;
	if (!TestTrue(TEXT("Sweep activation effect"), FindSkillEffect(2, false, Sweep) && Sweep.displayMs > 0) ||
		!TestTrue(TEXT("Pierce windup effect"), FindSkillEffect(3, true, PierceCast) && PierceCast.displayMs == 0) ||
		!TestTrue(TEXT("Pierce has a cast time"), GameClientLib::GetSkill(3, Name, CooldownMs, CastMs, ProjectileRadius) && CastMs > 0))
	{
		return false;
	}
	if (!AssetExists(Sweep.assetPath) || !AssetExists(PierceCast.assetPath))
	{
		TestFalse(TEXT("Acceptance requires the W and E meshes"), FParse::Param(FCommandLine::Get(), TEXT("RequireSelectedSkillFx")));
		return true;
	}
	const double SweepSeconds = Sweep.displayMs / 1000.;
	const double CastSeconds = CastMs / 1000.;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	FNearbyActors Nearby(*World);
	constexpr uint64 Self = 1, Peer = 0x100000001ULL;

	Nearby.SkillCastStarted(Self, 2, -10, 20, -10, 100);
	TestTrue(TEXT("Instant Sweep has no windup"), ActorsOf<AStaticMeshActor>(World).IsEmpty());
	Nearby.SkillActivated(Self, 2, -10, 20, -10, 100);
	auto Meshes = ActorsOf<AStaticMeshActor>(World);
	if (TestEqual(TEXT("One Sweep"), Meshes.Num(), 1))
	{
		GameClientLib::SSkillArea Area{};
		TestTrue(TEXT("Sweep follows the table scale and footprint"), GameClientLib::GetSkillArea(2, -10, 20, -10, 100, Area) &&
			Meshes[0]->GetActorScale3D().Equals(SkillFx::GetEffectScale(Sweep, &Area)));
		TestTrue(TEXT("Sweep mesh from the table"), FSoftObjectPath(Meshes[0]->GetStaticMeshComponent()->GetStaticMesh()) == FSoftObjectPath(UTF8_TO_TCHAR(Sweep.assetPath)));
		TestTrue(TEXT("Sweep origin and aim"), Meshes[0]->GetActorLocation().Equals(FVector(-10, 20, Sweep.offsetZCm)) &&
			Meshes[0]->GetActorForwardVector().Equals(FVector::RightVector));
		TestFalse(TEXT("Does not receive decals"), !!Meshes[0]->GetStaticMeshComponent()->bReceivesDecals);
		TestTrue(TEXT("No hit collision"), !Meshes[0]->GetActorEnableCollision());
		auto* Material = Cast<UMaterialInstanceDynamic>(Meshes[0]->GetStaticMeshComponent()->GetMaterial(0));
		Nearby.StepSkillFx(SweepSeconds * .75);
		TestTrue(TEXT("Sweep progresses over the table duration"), Material && FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Phase")), .75f));
	}
	Nearby.SkillActivated(Self, 2, -10, 20, -10, 100);
	TestEqual(TEXT("Identical activations are independent"), ActorsOf<AStaticMeshActor>(World).Num(), 2);
	Nearby.StepSkillFx(SweepSeconds * .3);
	TestEqual(TEXT("Each activation keeps its own lifetime"), ActorsOf<AStaticMeshActor>(World).Num(), 1);
	Nearby.StepSkillFx(SweepSeconds);

	Nearby.SkillCastStarted(Peer, 3, -10, 0, -10, 100);
	Nearby.StepSkillFx(CastSeconds * .75);
	Nearby.SkillCastStarted(Peer, 3, 10, 0, 10, 100);
	Nearby.StepSkillFx(CastSeconds * .5);
	UMaterialInstanceDynamic* WindupMaterial = nullptr;
	Meshes = ActorsOf<AStaticMeshActor>(World);
	if (TestEqual(TEXT("A new cast replaces the windup"), Meshes.Num(), 1))
	{
		auto* CastActor = Meshes[0];
		TestTrue(TEXT("Windup mesh from the table"), FSoftObjectPath(CastActor->GetStaticMeshComponent()->GetStaticMesh()) == FSoftObjectPath(UTF8_TO_TCHAR(PierceCast.assetPath)));
		WindupMaterial = Cast<UMaterialInstanceDynamic>(CastActor->GetStaticMeshComponent()->GetMaterial(0));
		TestTrue(TEXT("Windup lasts the cast time"), WindupMaterial && FMath::IsNearlyEqual(WindupMaterial->K2_GetScalarParameterValue(TEXT("Phase")), .5f));
		TestTrue(TEXT("Windup origin and aim"), CastActor->GetActorLocation().Equals(FVector(10, 0, 0)) && CastActor->GetActorForwardVector().Equals(FVector::RightVector));
		Nearby.SkillCastOriginChanged(Peer, 3, -90, 100);
		TestTrue(TEXT("Correct the windup without restarting"), IsValid(CastActor) && CastActor->GetActorLocation().Equals(FVector(-90, 100, 0)) &&
			CastActor->GetActorForwardVector().Equals(FVector::ForwardVector));
	}
	Nearby.StepSkillFx(CastSeconds * .5);
	TestTrue(TEXT("Expiry does not write Phase"), WindupMaterial && FMath::IsNearlyEqual(WindupMaterial->K2_GetScalarParameterValue(TEXT("Phase")), .5f));
	TestTrue(TEXT("Windup expires without inventing an activation"), ActorsOf<AStaticMeshActor>(World).IsEmpty());

	// 같은 하위 32비트를 가진 다른 시전자의 이펙트는 남아야 한다.
	Nearby.Spawn(Peer, -90, 100, TEXT("Peer"), 100, 100);
	Nearby.SkillCastStarted(Self, 3, 20, 30, 50, 30);
	Nearby.SkillActivated(Peer, 2, -90, 100, 10, 100);
	Nearby.SkillCastStarted(Peer, 3, -90, 100, 10, 100);
	TestEqual(TEXT("사망 전 예고 두 개와 발동 한 개"), ActorsOf<AStaticMeshActor>(World).Num(), 3);
	Nearby.SkillHit(7, 100001, Peer, 100, 0);
	const auto remaining = ActorsOf<AStaticMeshActor>(World);
	if (TestEqual(TEXT("죽은 캐릭터의 예고와 발동만 제거"), remaining.Num(), 1))
	{
		TestEqual(TEXT("다른 시전자의 예고 위치"), remaining[0]->GetActorLocation().X, 20.);
	}
	Nearby.HpChanged(Peer, 100);
	Nearby.SkillCastStarted(Peer, 3, -90, 100, 10, 100);
	TestEqual(TEXT("부활 후 시전"), ActorsOf<AStaticMeshActor>(World).Num(), 2);
	Nearby.HpChanged(Peer, 0);
	TestEqual(TEXT("체력 통지로 죽어도 같은 처리"), ActorsOf<AStaticMeshActor>(World).Num(), 1);
	Nearby.Clear();

	Nearby.SkillCastStarted(Self, 3, 20, 30, 50, 30);
	Nearby.SkillCastStarted(Peer, 3, -90, 100, 10, 100);
	Nearby.Despawn(Peer);
	TestEqual(TEXT("Despawn removes only the matching full ID"), ActorsOf<AStaticMeshActor>(World).Num(), 1);
	Nearby.SkillActivated(Self, 3, 20, 30, 50, 30);
	TestTrue(TEXT("Activation retires the windup"), ActorsOf<AStaticMeshActor>(World).IsEmpty());
	Nearby.Clear();
	Nearby.SkillCastOriginChanged(Self, 3, 10, 20);
	Nearby.SkillActivated(Self, 4, 0, 0, 10, 20);
	TestTrue(TEXT("No stale cast and no effect for a skill without one"), ActorsOf<AStaticMeshActor>(World).IsEmpty() && ActorsOf<ANiagaraActor>(World).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillNiagaraFxTest, "MMO.GameClient.SkillNiagaraFx", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillNiagaraFxTest::RunTest(const FString&)
{
	bool bAlreadyLoaded = false;
	if (!LoadTables(*this, bAlreadyLoaded)) return false;
	ON_SCOPE_EXIT { if (!bAlreadyLoaded) GameClientLib::UnloadGameData(); };
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	FNearbyActors Nearby(*World);
	// 베기(대상 지정, 범위 없음), 꿰뚫기(직사각형, 빔), 회전 베기(시전자 중심 원, 방향 없음).
	for (const uint32 Skill : {1u, 3u, 5u})
	{
		GameClientLib::SEffect Effect;
		if (!TestTrue(TEXT("Activation effect in the table"), FindSkillEffect(Skill, false, Effect))) continue;
		const FVector2D Origin(-45, 30);
		const FVector2D Aim = Skill == 5 ? Origin : FVector2D(-45, 230);
		Nearby.SkillActivated(0x100000001ULL, Skill, Origin.X, Origin.Y, Aim.X, Aim.Y);
		const auto Effects = ActorsOf<ANiagaraActor>(World);
		if (!AssetExists(Effect.assetPath))
		{
			TestFalse(TEXT("Acceptance requires the Niagara assets"), FParse::Param(FCommandLine::Get(), TEXT("RequireSelectedSkillFx")));
			TestEqual(TEXT("Missing asset spawns nothing"), Effects.Num(), 0);
			Nearby.Clear();
			continue;
		}
		if (!TestEqual(TEXT("One Niagara per activation"), Effects.Num(), 1))
		{
			Nearby.Clear();
			continue;
		}
		auto* Actor = Effects[0];
		auto* Component = Actor->GetNiagaraComponent();
		auto* System = Component->GetAsset();
		TestTrue(TEXT("System from the table"), System && FSoftObjectPath(System) == FSoftObjectPath(UTF8_TO_TCHAR(Effect.assetPath)));
		GameClientLib::SSkillArea Area{};
		const bool bArea = GameClientLib::GetSkillArea(Skill, Origin.X, Origin.Y, Aim.X, Aim.Y, Area);
		TestTrue(TEXT("Origin raised by the table offset"), Actor->GetActorLocation().Equals(FVector(Origin.X, Origin.Y, Effect.offsetZCm)));
		const FRotator Yaw = Skill == 5 ? FRotator::ZeroRotator : FRotator(0, 90, 0);
		TestTrue(TEXT("Orientation follows the aim, none for a caster circle"), Actor->GetActorQuat().Equals(Yaw.Quaternion()));
		TestTrue(TEXT("Scale from the table and footprint"), Actor->GetActorScale3D().Equals(SkillFx::GetEffectScale(Effect, bArea ? &Area : nullptr)));
		if (Effect.beamEndParam)
		{
			bool bValid = false;
			const FName Beam(UTF8_TO_TCHAR(Effect.beamEndParam));
			TestTrue(TEXT("Beam end exposed as Vector3f"), System && System->GetExposedParameters().IndexOf(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), Beam)) != INDEX_NONE);
			const FVector Local = Component->GetVariableVec3(Beam, bValid);
			const double Reach = bArea ? Area.length : FVector2D::Distance(Origin, Aim);
			TestTrue(TEXT("Beam end reaches the footprint along the aim"), bValid &&
				Actor->GetActorTransform().TransformPosition(Local).Equals(Actor->GetActorLocation() + FVector::RightVector * Reach, .001));
		}
		Nearby.StepSkillFx(Effect.displayMs / 1000. * .75);
		TestTrue(TEXT("Alive before the table duration"), IsValid(Actor));
		Nearby.StepSkillFx(Effect.displayMs / 1000. * .26);
		TestFalse(TEXT("Retired at the table duration"), IsValid(Actor));
		Nearby.Clear();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillObjectFxTest, "MMO.GameClient.SkillObjectFx", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillObjectFxTest::RunTest(const FString&)
{
	bool bAlreadyLoaded = false;
	if (!LoadTables(*this, bAlreadyLoaded)) return false;
	ON_SCOPE_EXIT { if (!bAlreadyLoaded) GameClientLib::UnloadGameData(); };
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	FNearbyActors Nearby(*World);
	uint32 CastEffectId = 0, ActivateEffectId = 0, ObjectEffectId = 0;
	const char* Material = nullptr;

	// 불기둥: 바닥 재질만 있다.
	GameClientLib::SSkillArea Area{};
	if (TestTrue(TEXT("Pillar effects"), GameClientLib::GetSkillEffects(4, CastEffectId, ActivateEffectId, ObjectEffectId, Material) && Material) &&
		TestTrue(TEXT("Pillar footprint"), GameClientLib::GetSkillArea(4, 0, 0, 200, -280, Area)))
	{
		Nearby.SpawnAreaEffect(710, 4, Area);
		const auto Grounds = ActorsOf<AStaticMeshActor>(World);
		if (TestEqual(TEXT("One ground"), Grounds.Num(), 1))
		{
			const auto* Surface = Grounds[0]->GetStaticMeshComponent()->GetMaterial(0);
			if (AssetExists(Material))
			{
				TestTrue(TEXT("Ground material from the table"), Surface && FSoftObjectPath(Surface) == FSoftObjectPath(UTF8_TO_TCHAR(Material)));
			}
			TestTrue(TEXT("Ground at the server center"), Grounds[0]->GetActorLocation().Equals(FVector(Area.x, Area.y, 2.)));
		}
		Nearby.Despawn(710);
		TestTrue(TEXT("Despawn removes the ground"), ActorsOf<AStaticMeshActor>(World).IsEmpty());
	}

	// 화염구: 코어 재질과 꼬리 이펙트.
	GameClientLib::SEffect Trail{};
	if (TestTrue(TEXT("Fireball effects"), GameClientLib::GetSkillEffects(6, CastEffectId, ActivateEffectId, ObjectEffectId, Material) && Material &&
		GameClientLib::GetEffect(ObjectEffectId, Trail)))
	{
		Nearby.SpawnProjectile(701, -260, 220, 57, 6);
		const auto Bodies = ActorsOf<AStaticMeshActor>(World);
		if (TestEqual(TEXT("One projectile"), Bodies.Num(), 1))
		{
			const auto* Core = Bodies[0]->GetStaticMeshComponent()->GetMaterial(0);
			const auto* Flame = Bodies[0]->FindComponentByClass<UNiagaraComponent>();
			if (AssetExists(Material))
			{
				TestTrue(TEXT("Core material from the table"), Core && FSoftObjectPath(Core) == FSoftObjectPath(UTF8_TO_TCHAR(Material)));
			}
			if (AssetExists(Trail.assetPath) && TestNotNull(TEXT("Trail attached"), Flame))
			{
				TestTrue(TEXT("Trail system from the table"), Flame->GetAsset() && FSoftObjectPath(Flame->GetAsset()) == FSoftObjectPath(UTF8_TO_TCHAR(Trail.assetPath)));
				TestTrue(TEXT("Trail keeps the table scale apart from the sphere"), Flame->GetComponentScale().Equals(FVector(Trail.scaleX, Trail.scaleY, Trail.scaleZ)));
				TestTrue(TEXT("Trail faces backward"), Flame->GetForwardVector().Equals(-Bodies[0]->GetActorForwardVector()));
			}
		}
		Nearby.Despawn(701);
		TestTrue(TEXT("Despawn removes the projectile"), ActorsOf<AStaticMeshActor>(World).IsEmpty());
	}
	return true;
}
#endif
