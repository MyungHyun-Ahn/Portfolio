#include "MMOSkillFxAssetsCommandlet.h"
#include "AssetToolsModule.h"
#include "Engine/StaticMesh.h"
#include "FileHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemEmitterState.h"
#include "ObjectTools.h"
#include "Stateless/Modules/NiagaraStatelessModule_DynamicMaterialParameters.h"
#include "Stateless/Modules/NiagaraStatelessModule_InitializeParticle.h"
#include "Stateless/NiagaraStatelessEmitter.h"
#include "ViewModels/NiagaraEmitterHandleViewModel.h"
#include "ViewModels/NiagaraSystemViewModel.h"

namespace
{
	const TCHAR* const FabFolder = TEXT("/Game/Fab/CombatQWE");
	const TCHAR* const SlashPath = TEXT("/Game/Fab/CombatQWE/NS_Q_Slash.NS_Q_Slash");
	const TCHAR* const LightningPath = TEXT("/Game/Fab/CombatQWE/NS_E_Lightning.NS_E_Lightning");
	const TCHAR* const PierceName = TEXT("NS_E_Pierce");
	// 새 합본은 이 이름으로 만들어 검사와 컴파일을 모두 통과한 뒤에만 기존 NS_E_Pierce와 바꾼다.
	const TCHAR* const PierceBuildName = TEXT("NS_E_Pierce_Build");
	const TCHAR* const PierceMeshPath = TEXT("/Game/VFX/AutoTarget/SM_Pierce.SM_Pierce");
	const TCHAR* const PierceMaterialPath = TEXT("/Game/VFX/AutoTarget/M_AutoTargetFlux_Particle.M_AutoTargetFlux_Particle");

	// Effect 표 4행(E 발동)이 액터에 거는 값.
	constexpr float EffectOffsetZCm = 80.f;
	constexpr float EffectScaleYZ = 1.45f;
	constexpr float EffectPlaybackRate = .6f;
	// 메시가 보일 실제 시간(초). 이전 연출처럼 Effect 4행의 표시 시간(DisplayMs) 동안 Phase 0→1로 열고 닫는다.
	constexpr float PierceSeconds = .55f;

	int32 Fail(const FString& Reason)
	{
		UE_LOG(LogTemp, Error, TEXT("event=skill_fx_assets_failed reason=%s | 스킬 연출 에셋을 만들지 못했습니다. 저장하지 않았습니다."), *Reason);
		return 1;
	}

	bool HasUserParameter(UNiagaraSystem& System, const FNiagaraTypeDefinition& Type, const TCHAR* Name)
	{
		return System.GetExposedParameters().IndexOf(FNiagaraVariable(Type, Name)) != INDEX_NONE;
	}

	// 접근할 수 없는(protected) 구조체 UPROPERTY를 이름으로 찾는다. 엔진 버전이 바뀌어 없으면 nullptr이다.
	template<typename T>
	T* FindMember(UObject& Object, const TCHAR* Name)
	{
		const FStructProperty* Property = FindFProperty<FStructProperty>(Object.GetClass(), Name);
		return Property && Property->GetElementSize() == sizeof(T) ? Property->ContainerPtrToValuePtr<T>(&Object) : nullptr;
	}

	// 폴더의 같은 이름 시스템을 지운다. 없으면 아무것도 하지 않는다.
	bool DeleteSystem(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("%s/%s.%s"), FabFolder, Name, Name);
		UObject* Existing = FPackageName::DoesPackageExist(FString(FabFolder) / Name) ? LoadObject<UNiagaraSystem>(nullptr, *Path) : nullptr;
		return !Existing || ObjectTools::ForceDeleteObjects({Existing}, false) == 1;
	}
}

int32 UMMOSkillFxAssetsCommandlet::Main(const FString&)
{
	auto* Slash = LoadObject<UNiagaraSystem>(nullptr, SlashPath);
	auto* Lightning = LoadObject<UNiagaraSystem>(nullptr, LightningPath);
	auto* PierceMesh = LoadObject<UStaticMesh>(nullptr, PierceMeshPath);
	auto* PierceMaterial = LoadObject<UMaterialInterface>(nullptr, PierceMaterialPath);
	if (!Slash || !Lightning || !PierceMesh || !PierceMaterial)
	{
		return Fail(TEXT("source_asset_missing"));
	}
	if (!HasUserParameter(*Slash, FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Lifetime")) ||
		!HasUserParameter(*Slash, FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Color")) ||
		!HasUserParameter(*Lightning, FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.BeamEnd")))
	{
		return Fail(TEXT("user_parameter_missing"));
	}

	// Q: 짧게 끊기는 주황 칼자국.
	Slash->Modify();
	Slash->GetExposedParameters().SetParameterValue(.29f, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Lifetime")));
	Slash->GetExposedParameters().SetParameterValue(FLinearColor(1.f, .38f, .055f, 1.f), FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Color")));

	// E: 번개 복제본에 메시 이미터를 더한다. 이전 실행이 남긴 작업본은 먼저 지운다.
	const FString PiercePath = FString::Printf(TEXT("%s/%s.%s"), FabFolder, PierceName, PierceName);
	if (!DeleteSystem(PierceBuildName))
	{
		return Fail(TEXT("previous_build_not_deleted"));
	}
	IAssetTools& AssetTools = FAssetToolsModule::GetModule().Get();
	auto* Pierce = Cast<UNiagaraSystem>(AssetTools.DuplicateAsset(PierceBuildName, FabFolder, Lightning));
	if (!Pierce)
	{
		return Fail(TEXT("pierce_duplicate_failed"));
	}

	FNiagaraSystemViewModelOptions Options;
	Options.bCanAutoCompile = false;
	Options.bCanSimulate = false;
	Options.bIsForDataProcessingOnly = true;
	Options.bCompileForEdit = false;
	// 뷰모델은 메시지 로그 키가 있어야 만들어진다. 화면이 없으니 아무 키나 쓴다.
	Options.MessageLogGuid = FGuid::NewGuid();
	const TSharedRef<FNiagaraSystemViewModel> ViewModel = MakeShared<FNiagaraSystemViewModel>();
	ViewModel->Initialize(*Pierce, Options);
	const TSharedPtr<FNiagaraEmitterHandleViewModel> Added = ViewModel->AddStatelessEmitter();
	FNiagaraEmitterHandle* Handle = Added.IsValid() ? Added->GetEmitterHandle() : nullptr;
	UNiagaraStatelessEmitter* Emitter = Handle ? Handle->GetStatelessEmitter() : nullptr;
	auto* Initialize = Emitter ? const_cast<UNiagaraStatelessModule_InitializeParticle*>(Emitter->GetModule<UNiagaraStatelessModule_InitializeParticle>()) : nullptr;
	auto* Dynamic = Emitter ? const_cast<UNiagaraStatelessModule_DynamicMaterialParameters*>(Emitter->GetModule<UNiagaraStatelessModule_DynamicMaterialParameters>()) : nullptr;
	if (!Initialize || !Dynamic)
	{
		return Fail(TEXT("stateless_emitter_not_created"));
	}
	Handle->SetName(TEXT("PierceMesh"), *Pierce);
	Emitter->Modify();

	// 액터의 재생 속도만큼 시뮬레이션 시간이 느리다. 한 번만 하나를 낸다.
	auto* State = FindMember<FNiagaraEmitterStateData>(*Emitter, TEXT("EmitterState"));
	auto* Bounds = FindMember<FBox>(*Emitter, TEXT("FixedBounds"));
	if (!State || !Bounds)
	{
		return Fail(TEXT("engine_member_missing"));
	}
	State->LoopBehavior = ENiagaraLoopBehavior::Once;
	State->LoopDuration.InitConstant(PierceSeconds * EffectPlaybackRate);
	if (Emitter->GetNumSpawnInfos() != 1)
	{
		return Fail(TEXT("spawn_info_count"));
	}
	FNiagaraStatelessSpawnInfo& Spawn = *Emitter->GetSpawnInfoByIndex(0);
	Spawn.Type = ENiagaraStatelessSpawnInfoType::Burst;
	Spawn.SpawnTime = 0.f;
	Spawn.Amount.InitConstant(1);

	// 액터가 올린 높이와 키운 폭·높이를 되돌려 메시를 바닥 기준 원래 크기로 둔다.
	Initialize->LifetimeDistribution.InitConstant(PierceSeconds * EffectPlaybackRate);
	Initialize->MeshScaleDistribution.InitConstant(FVector3f(1.f, 1.f / EffectScaleYZ, 1.f / EffectScaleYZ));
	Initialize->InitialPositionDistribution.InitConstant(FVector3f(0.f, 0.f, -EffectOffsetZCm / EffectScaleYZ));

	// 경량 이미터는 파티클 나이(Particle Relative Time)를 재질에 넘기지 않는다.
	// 재질의 Phase는 Dynamic Parameter 0번 X로 받고, 파티클 나이 0→1을 그대로 싣는다.
	Dynamic->SetIsModuleEnabled(true);
	Dynamic->bParameter0Enabled = true;
	Dynamic->Parameter0.XChannelDistribution.InitCurve({0.f, 1.f});

	// SM_Pierce는 앞으로 0~600cm, 옆으로 ±75cm, 높이 61~120cm다. 상쇄한 지역 좌표로 경계를 잡는다.
	*Bounds = FBox(FVector(-10., -60., -20.), FVector(610., 60., 35.));

	TArray<UNiagaraRendererProperties*> Renderers;
	Emitter->ForEachRenderer([&Renderers](UNiagaraRendererProperties* Renderer) { Renderers.Add(Renderer); });
	for (UNiagaraRendererProperties* Renderer : Renderers)
	{
		Emitter->RemoveRenderer(Renderer, FGuid());
	}
	auto* MeshRenderer = NewObject<UNiagaraMeshRendererProperties>(Emitter, TEXT("MeshRenderer"), RF_Transactional);
	MeshRenderer->Meshes.SetNum(1);
	MeshRenderer->Meshes[0].Mesh = PierceMesh;
	MeshRenderer->bOverrideMaterials = true;
	MeshRenderer->OverrideMaterials.SetNum(1);
	MeshRenderer->OverrideMaterials[0].ExplicitMat = PierceMaterial;
	Emitter->AddRenderer(MeshRenderer, FGuid());
	Emitter->PostEditChange();

	for (UNiagaraSystem* System : {Slash, Pierce})
	{
		System->RequestCompile(false);
		System->WaitForCompilationComplete(true, false);
		if (!System->IsValid())
		{
			return Fail(FString::Printf(TEXT("compile_failed system=%s"), *System->GetName()));
		}
	}
	for (const UNiagaraStatelessModule* Module : Emitter->GetModules())
	{
		UE_LOG(LogTemp, Display, TEXT("event=skill_fx_module module=%s enabled=%d"), *Module->GetClass()->GetName(), Module->IsModuleEnabled());
	}
	// 여기까지 통과해야 기존 합본을 바꾼다. 지운 뒤 이름 바꾸기가 실패하면 기존 합본 없이 작업본만 남는다.
	if (!DeleteSystem(PierceName))
	{
		return Fail(TEXT("previous_pierce_not_deleted"));
	}
	if (!AssetTools.RenameAssets({FAssetRenameData(Pierce, FabFolder, PierceName)}))
	{
		return Fail(TEXT("pierce_rename_failed"));
	}
	// 합본을 먼저 저장하고, 성공했을 때만 Q 기본값을 저장한다.
	if (!UEditorLoadingAndSavingUtils::SavePackages({Pierce->GetPackage()}, false) ||
		!UEditorLoadingAndSavingUtils::SavePackages({Slash->GetPackage()}, false))
	{
		return Fail(TEXT("save_failed"));
	}
	UE_LOG(LogTemp, Display, TEXT("event=skill_fx_assets_saved slash=%s pierce=%s | 스킬 연출 에셋을 저장했습니다."), SlashPath, *PiercePath);
	return 0;
}
