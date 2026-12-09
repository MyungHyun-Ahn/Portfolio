#if WITH_DEV_AUTOMATION_TESTS
#include "NearbyActors.h"
#include "SkillFxSettings.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTargetVfxTest, "MMO.GameClient.AutoTargetVfx", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTargetVfxTest::RunTest(const FString&)
{
	auto* Settings = GetMutableDefault<USkillFxSettings>();
	TGuardValue<FSkillFxSelection> UseFallbackW(Settings->W, FSkillFxSelection{});
	TGuardValue<FSkillFxSelection> UseFallbackE(Settings->E, FSkillFxSelection{});
	Settings->E.System = FSoftObjectPath(TEXT("/Game/MissingTestEffect.MissingTestEffect"));
	uint32 Name, CooldownMs, CastMs, ProjectileRadius;
	const bool bAlreadyLoaded = GameLoginBridge::GetSkill(3, Name, CooldownMs, CastMs, ProjectileRadius);
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("GameData"));
	if (!TestTrue(TEXT("Client tables loaded"), GameLoginBridge::LoadGameData(*Root))) return false;
	ON_SCOPE_EXIT { if (!bAlreadyLoaded) GameLoginBridge::UnloadGameData(); };
	if (!TestTrue(TEXT("Pierce has a cast time"), GameLoginBridge::GetSkill(3, Name, CooldownMs, CastMs, ProjectileRadius) && CastMs > 0)) return false;
	const double CastSeconds = CastMs / 1000.;
	GameLoginBridge::SSkillArea Area{};
	Area.shape = GameLoginBridge::EAreaShape::Cone;
	Area.radius = 525;
	Area.halfAngleRadians = UE_DOUBLE_PI / 3;
	FVector Scale;
	TestTrue(TEXT("Sweep scales its planar radius only"), AutoTargetVfx::GetActivationScale(2, Area, Scale) && Scale.Equals(FVector(1.5, 1.5, 1)));
	Area.halfAngleRadians *= .5;
	TestFalse(TEXT("Different cone aperture needs different art"), AutoTargetVfx::GetActivationScale(2, Area, Scale));
	Area.shape = GameLoginBridge::EAreaShape::Rectangle;
	Area.length = 300;
	Area.halfWidth = 150;
	TestTrue(TEXT("Pierce scales length and full width separately"), AutoTargetVfx::GetActivationScale(3, Area, Scale) && Scale.Equals(FVector(.5, 2, 1)));
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FNearbyActors Nearby(*World);
	auto Meshes = [World]() {
		TArray<AStaticMeshActor*> Result;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It) Result.Add(*It);
		return Result;
	};
	constexpr uint64 Self = 1, Peer = 0x100000001ULL;
	Nearby.SkillCastStarted(Self, 2, -10, 20, -10, 100);
	TestTrue(TEXT("Instant Sweep has no windup"), Meshes().IsEmpty());
	Nearby.SkillActivated(Self, 2, -10, 20, -10, 100);
	auto Actors = Meshes();
	if (TestEqual(TEXT("One Sweep"), Actors.Num(), 1))
	{
		const UStaticMesh* Mesh = Actors[0]->GetStaticMeshComponent()->GetStaticMesh();
		GameLoginBridge::SSkillArea SweepArea{};
		TestTrue(TEXT("Rendered Sweep radius follows the loaded table"), GameLoginBridge::GetSkillArea(2, -10, 20, -10, 100, SweepArea) &&
			Actors[0]->GetActorScale3D().Equals(FVector(SweepArea.radius / 350., SweepArea.radius / 350., 1)));
		TestTrue(TEXT("Sweep package"), Mesh && Mesh->GetPathName() == TEXT("/Game/VFX/AutoTarget/SM_Sweep.SM_Sweep"));
		TestTrue(TEXT("Captured Sweep transform"), Actors[0]->GetActorLocation().Equals(FVector(-10,20,0)) && Actors[0]->GetActorForwardVector().Equals(FVector::RightVector));
	}
	Nearby.StepSkillFlashes(.2);
	Nearby.SkillActivated(Self, 2, -10, 20, -10, 100);
	TestEqual(TEXT("Identical observed activations are independent"), Meshes().Num(), 2);
	Nearby.StepSkillFlashes(.07);
	TestEqual(TEXT("Second activation keeps its own lifetime"), Meshes().Num(), 1);
	Nearby.StepSkillFlashes(.2);
	Nearby.SkillCastStarted(Peer, 3, -10, 0, -10, 100);
	Nearby.StepSkillFlashes(CastSeconds * .75);
	Nearby.SkillCastStarted(Peer, 3, 10, 0, 10, 100);
	Nearby.StepSkillFlashes(CastSeconds * .5);
	UMaterialInstanceDynamic* WindupMaterial = nullptr;
	Actors = Meshes();
	if (TestEqual(TEXT("Only Pierce windup remains"), Actors.Num(), 1))
	{
		auto* CastActor = Actors[0];
		const UStaticMesh* Mesh = CastActor->GetStaticMeshComponent()->GetStaticMesh();
		TestTrue(TEXT("Pierce windup mesh"), Mesh && Mesh->GetName() == TEXT("SM_PierceCast"));
		WindupMaterial = Cast<UMaterialInstanceDynamic>(CastActor->GetStaticMeshComponent()->GetMaterial(0));
		TestTrue(TEXT("New windup starts its own Phase"), WindupMaterial && FMath::IsNearlyEqual(WindupMaterial->K2_GetScalarParameterValue(TEXT("Phase")), .5f));
		TestTrue(TEXT("Windup origin and aim"), CastActor->GetActorLocation().Equals(FVector(10,0,0)) && CastActor->GetActorForwardVector().Equals(FVector::RightVector));
		Nearby.SkillCastOriginChanged(Peer, 3, -90, 100);
		TestTrue(TEXT("Correct existing windup without restarting"), IsValid(CastActor) && CastActor->GetActorLocation().Equals(FVector(-90,100,0)) && CastActor->GetActorForwardVector().Equals(FVector::ForwardVector));
	}
	Nearby.StepSkillFlashes(CastSeconds * .5);
	TestTrue(TEXT("Expiry does not write Phase"), WindupMaterial && FMath::IsNearlyEqual(WindupMaterial->K2_GetScalarParameterValue(TEXT("Phase")), .5f));
	TestTrue(TEXT("Table-timed windup expires without inventing activation"), Meshes().IsEmpty());
	Nearby.SkillActivated(Peer, 3, -90, 100, 10, 100);
	Actors = Meshes();
	if (TestEqual(TEXT("One Pierce activation"), Actors.Num(), 1))
	{
		auto* Body = Actors[0]->GetStaticMeshComponent();
		GameLoginBridge::SSkillArea PierceArea{};
		TestTrue(TEXT("Rendered Pierce footprint follows the loaded table"), GameLoginBridge::GetSkillArea(3, -90, 100, 10, 100, PierceArea) &&
			Actors[0]->GetActorScale3D().Equals(FVector(PierceArea.length / 600., PierceArea.halfWidth / 75., 1)));
		TestTrue(TEXT("Pierce package"), Body->GetStaticMesh() && Body->GetStaticMesh()->GetPathName() == TEXT("/Game/VFX/AutoTarget/SM_Pierce.SM_Pierce"));
		TestTrue(TEXT("Pierce uses corrected origin and aim"), Actors[0]->GetActorLocation().Equals(FVector(-90,100,0)) && Actors[0]->GetActorForwardVector().Equals(FVector::ForwardVector));
		TestFalse(TEXT("Does not receive decals"), !!Body->bReceivesDecals);
		TestTrue(TEXT("No hit collision"), !Actors[0]->GetActorEnableCollision());
	}
	Nearby.SkillCastStarted(Self, 3, 20, 30, 50, 30);
	Nearby.Despawn(Peer);
	TestEqual(TEXT("Despawn removes only the matching full ID"), Meshes().Num(), 1);
	Nearby.SkillActivated(Self, 3, 20, 30, 50, 30);
	Actors = Meshes();
	if (TestEqual(TEXT("Release retires the active windup"), Actors.Num(), 1))
	{
		const UStaticMesh* Mesh = Actors[0]->GetStaticMeshComponent()->GetStaticMesh();
		TestTrue(TEXT("Release before timeout shows the activation"), Mesh && Mesh->GetName() == TEXT("SM_Pierce"));
	}
	Nearby.Clear();
	Nearby.SkillCastOriginChanged(Self, 3, 10, 20);
	Nearby.SkillActivated(Self, 4, 0, 0, 10, 20);
	TestTrue(TEXT("No stale cast or NonTarget mesh"), Meshes().IsEmpty());
	World->DestroyWorld(false);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSelectedSkillFxTest, "MMO.GameClient.SelectedSkillFx", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSelectedSkillFxTest::RunTest(const FString&)
{
	const auto* Settings = GetDefault<USkillFxSettings>();
	TestNull(TEXT("Unknown skill does not select Q"), Settings->FindSelection(4));
	const FSkillFxSelection* Slots[] = { &Settings->Q, &Settings->W, &Settings->E };
	uint32 Name, Cooldown, CastMs, Radius;
	const bool bAlreadyLoaded = GameLoginBridge::GetSkill(3, Name, Cooldown, CastMs, Radius);
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("GameData"));
	if (!TestTrue(TEXT("Client tables loaded"), GameLoginBridge::LoadGameData(*Root))) return false;
	ON_SCOPE_EXIT { if (!bAlreadyLoaded) GameLoginBridge::UnloadGameData(); };
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FNearbyActors Nearby(*World);
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const auto& Selection = *Slots[Slot];
		const uint64 Id = Slot == 0 ? 1 : 0x100000001ULL;
		Nearby.SkillActivated(Id, Slot + 1, -45, 30, -45, 230);
		TArray<ANiagaraActor*> Effects;
		for (TActorIterator<ANiagaraActor> It(World); It; ++It) Effects.Add(*It);
		if (Slot == 1)
		{
			TestTrue(TEXT("Sweep uses only the sword mesh"), Selection.System.IsNull());
			TestEqual(TEXT("No gray Sweep fan"), Effects.Num(), 0);
			TArray<AStaticMeshActor*> Bodies;
			for (TActorIterator<AStaticMeshActor> It(World); It; ++It) Bodies.Add(*It);
			if (TestEqual(TEXT("One selected Sweep sword"), Bodies.Num(), 1))
			{
				auto* Body = Bodies[0]->GetStaticMeshComponent();
				TestTrue(TEXT("Selected Sweep mesh identity"), Body->GetStaticMesh() && Body->GetStaticMesh()->GetName() == TEXT("SM_Sweep"));
				TestTrue(TEXT("Selected Sweep has a display duration"), Selection.DisplaySeconds > 0.f);
				auto* Material = Cast<UMaterialInstanceDynamic>(Body->GetMaterial(0));
				Nearby.StepSkillFlashes(Selection.DisplaySeconds * .75);
				TestTrue(TEXT("Sweep progresses at selected duration"), IsValid(Bodies[0]) && Material && FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Phase")), .75f));
				Nearby.StepSkillFlashes(Selection.DisplaySeconds * .26);
				TestFalse(TEXT("Selected Sweep retired"), IsValid(Bodies[0]));
			}
		}
		else if (Selection.System.IsNull() || !FPackageName::DoesPackageExist(Selection.System.GetLongPackageName()))
		{
			TestFalse(TEXT("External acceptance requires Q and E paths"), FParse::Param(FCommandLine::Get(), TEXT("RequireSelectedSkillFx")));
			TestEqual(TEXT("Unconfigured slot needs no Niagara"), Effects.Num(), 0);
		}
		else if (TestEqual(TEXT("Configured slot spawns one Niagara"), Effects.Num(), 1))
		{
			auto* Actor = Effects[0];
			auto* System = Actor->GetNiagaraComponent()->GetAsset();
			TestTrue(TEXT("Selected system identity"), System && FSoftObjectPath(System) == Selection.System);
			const FRotator Yaw(0, 90, 0);
			TestTrue(TEXT("Packet origin plus caster-local offset"), Actor->GetActorLocation().Equals(FVector(-45,30,0) + Yaw.RotateVector(Selection.Offset)));
			TestTrue(TEXT("Orientation follows packet aim"), Actor->GetActorQuat().Equals(Yaw.Quaternion() * Selection.Rotation.Quaternion()));
			auto* Component = Actor->GetNiagaraComponent();
			bool bValid = false;
			for (const auto& Param : Selection.Floats)
			{
				TestTrue(*Param.Key.ToString(), Component->GetVariableFloat(Param.Key, bValid) == Param.Value && bValid);
			}
			for (const auto& Param : Selection.Colors)
			{
				TestTrue(*Param.Key.ToString(), Component->GetVariableColor(Param.Key, bValid).Equals(Param.Value) && bValid);
			}
			for (const auto& Param : Selection.Vectors)
			{
				TestTrue(*Param.Key.ToString(), Component->GetVariableVec3(Param.Key, bValid).Equals(Param.Value) && bValid);
			}
			GameLoginBridge::SSkillArea Area{};
			FVector Scale = FVector::OneVector;
			double Reach = 200.;
			if (Slot > 0 && TestTrue(TEXT("Table footprint loaded"), GameLoginBridge::GetSkillArea(Slot + 1, -45, 30, -45, 230, Area)))
			{
				Reach = Slot == 1 ? Area.radius : Area.length;
				Scale = Slot == 1 ? FVector(Reach / 350., Reach / 350., 1) : FVector(Reach / 600., Area.halfWidth / 75., 1);
			}
			TestTrue(TEXT("Scaled to table footprint"), Actor->GetActorScale3D().Equals(Scale * Selection.Scale));
			if (!Selection.EndPosition.IsNone())
			{
				TestTrue(TEXT("World-space effect end"), Component->GetVariablePosition(Selection.EndPosition, bValid).Equals(
					Actor->GetActorLocation() + FVector::RightVector * Reach) && bValid);
			}
			if (!Selection.LocalBeamEnd.IsNone())
			{
				const FNiagaraVariable Beam(FNiagaraTypeDefinition::GetVec3Def(), Selection.LocalBeamEnd);
				TestTrue(TEXT("Local beam end exposed as Vector3f on selected system"), System && System->GetExposedParameters().IndexOf(Beam) != INDEX_NONE);
				const FVector Local = Component->GetVariableVec3(Selection.LocalBeamEnd, bValid);
				TestTrue(TEXT("Local beam end reaches table distance along packet aim"), bValid && Actor->GetActorTransform().TransformPosition(Local).Equals(Actor->GetActorLocation() + FVector::RightVector * Reach, .001));
			}
			if (Slot > 0)
			{
				TArray<AStaticMeshActor*> Bodies;
				for (TActorIterator<AStaticMeshActor> It(World); It; ++It) Bodies.Add(*It);
				if (TestEqual(TEXT("Selected E/W retains authored silhouette"), Bodies.Num(), 1))
				{
					auto* Body = Bodies[0]->GetStaticMeshComponent();
					TestTrue(TEXT("Authored mesh matches skill and footprint"), Body->GetStaticMesh() &&
						Body->GetStaticMesh()->GetName() == (Slot == 1 ? TEXT("SM_Sweep") : TEXT("SM_Pierce")) && Bodies[0]->GetActorScale3D().Equals(Scale));
					auto* Material = Cast<UMaterialInstanceDynamic>(Body->GetMaterial(0));
					Nearby.StepSkillFlashes(Selection.DisplaySeconds * .75);
					TestTrue(TEXT("Mesh and Niagara survive to selected three-quarter phase"), IsValid(Actor) && IsValid(Bodies[0]) && Material &&
						FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Phase")), .75f));
					Nearby.StepSkillFlashes(Selection.DisplaySeconds * .26);
					TestFalse(TEXT("Timed silhouette retired"), IsValid(Bodies[0]));
				}
			}
			Nearby.StepSkillFlashes(1.);
			TestFalse(TEXT("Timed Niagara retired"), IsValid(Actor));
		}
		Nearby.Clear();
	}
	{
		auto* Mutable = GetMutableDefault<USkillFxSettings>();
		TGuardValue<FSoftObjectPath> Missing(Mutable->A.System, FSoftObjectPath(TEXT("/Game/MissingSpin.MissingSpin")));
		AddExpectedMessage(TEXT("reason=asset_missing skill=5"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Nearby.SkillActivated(1, 5, 0, 0, 0, 0);
		Nearby.SkillActivated(1, 5, 0, 0, 0, 0);
		TestFalse(TEXT("Missing spin has no Niagara substitute"), !!TActorIterator<ANiagaraActor>(World));
		TestFalse(TEXT("Missing spin has no mesh substitute"), !!TActorIterator<AStaticMeshActor>(World));
	}
	const auto& Spin = Settings->A;
	const FSoftObjectPath Whirlwind(TEXT("/Game/Fab/CombatQWE/NS_A_Whirlwind.NS_A_Whirlwind"));
	TestTrue(TEXT("A selects Whirlwind"), Spin.System == Whirlwind);
	if (FPackageName::DoesPackageExist(Whirlwind.GetLongPackageName()))
	{
		GameLoginBridge::SSkillArea Area{};
		const FVector Origin(83, -97, 0);
		Nearby.SkillActivated(0x100000001ULL, 5, Origin.X, Origin.Y, Origin.X, Origin.Y);
		TArray<ANiagaraActor*> Actors;
		for (TActorIterator<ANiagaraActor> It(World); It; ++It) Actors.Add(*It);
		if (TestEqual(TEXT("Caster-centered activation spawns once"), Actors.Num(), 1))
		{
			auto* Actor = Actors[0];
			TestTrue(TEXT("A system identity"), FSoftObjectPath(Actor->GetNiagaraComponent()->GetAsset()) == Whirlwind);
			TestTrue(TEXT("A is grounded at the caster"), Actor->GetActorLocation().Equals(Origin + Spin.Offset));
			TestTrue(TEXT("A radius follows data"), GameLoginBridge::GetSkillArea(5, Origin.X, Origin.Y, Origin.X, Origin.Y, Area) &&
				Settings->WhirlwindArtRadiusCm > 0 && Actor->GetActorScale3D().Equals(Spin.Scale * FVector(Area.radius / Settings->WhirlwindArtRadiusCm, Area.radius / Settings->WhirlwindArtRadiusCm, 1)));
			Nearby.StepSkillFlashes(Spin.DisplaySeconds * .75);
			TestTrue(TEXT("A survives before its deadline"), IsValid(Actor));
			Nearby.StepSkillFlashes(Spin.DisplaySeconds * .26);
			TestFalse(TEXT("A expires at its own deadline"), IsValid(Actor));
		}
	}
	else TestFalse(TEXT("Acceptance requires selected A asset"), FParse::Param(FCommandLine::Get(), TEXT("RequireSelectedSkillFx")));
	Nearby.Clear();
	World->DestroyWorld(false);
	return true;
}
#endif
