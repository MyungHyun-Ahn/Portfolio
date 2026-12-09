// Copyright Epic Games, Inc. All Rights Reserved.

#include "MMO_Client.h"
#include "Private/UI/SGameLogin.h"
#include "GameLoginSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogMMO_Client);

class FMMOClientModule final : public FDefaultGameModuleImpl
{
	struct FPresentation
	{
		TSharedPtr<SGameLogin> Screen;
		TWeakObjectPtr<UGameViewportClient> Viewport;

	};

public:
	void StartupModule() override
	{
		if (IsRunningCommandlet() || IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(), TEXT("MMOChatLogin"))) return;
		FWorldDelegates::OnWorldPostActorTick.AddRaw(this, &FMMOClientModule::UpdateScreen);
		FWorldDelegates::OnWorldCleanup.AddRaw(this, &FMMOClientModule::OnWorldCleanup);
	}

	void ShutdownModule() override
	{
		FWorldDelegates::OnWorldPostActorTick.RemoveAll(this);
		FWorldDelegates::OnWorldCleanup.RemoveAll(this);
		for (auto& Item : Presentations) RemoveScreen(Item.Value);
		Presentations.Empty();
	}

private:
	static void RemoveScreen(FPresentation& View)
	{
		if (!View.Screen) return;
		if (View.Viewport.IsValid()) View.Viewport->RemoveViewportWidgetContent(View.Screen.ToSharedRef());

		View.Screen.Reset();
	}

	void UpdateScreen(UWorld* World, ELevelTick, float)
	{
		if (!World || !World->IsGameWorld() || !World->HasBegunPlay() || !FSlateApplication::IsInitialized()) return;
		auto* Instance = World->GetGameInstance();
		if (!Instance) return;
		auto* Session = Instance->GetSubsystem<UGameLoginSubsystem>();
		if (!Session) return;
		if (auto* View = Presentations.Find(World))
		{
			// 화면을 제거한 이후에도 월드가 정리될 때까지 항목을 유지해 재전환을 막는다.
			if (View->Screen && Session->GetLoginPhase() == EGameLoginPhase::Accepted && Session->HasPaintedTravelCover())
			{
				RemoveScreen(*View);
				UE_LOG(LogMMO_Client, Log, TEXT("event=game_screen_entered | 로그인 화면을 닫았습니다."));
			}
			if (!Session->NeedsEntryRecovery() || View->Screen) return;
		}
		auto* Controller = Instance->GetFirstLocalPlayerController(World);
		auto* Viewport = Instance->GetGameViewportClient();
		if (!Controller || !Viewport || !Session || !Viewport->GetGameViewportWidget().IsValid()) return;
		auto& View = Presentations.FindOrAdd(World);
		if (!Session->NeedsEntryRecovery() && (World->URL.HasOption(TEXT("MMOEntry")) || Session->GetLoginPhase() == EGameLoginPhase::Accepted))
		{
			// The entry game mode owns input across completion and disconnect.
			if (!World->URL.HasOption(TEXT("MMOEntry"))) Controller->SetInputMode(FInputModeUIOnly());
			return;
		}
		View.Viewport = Viewport;

		View.Screen = SNew(SGameLogin).Session(Session);
		Viewport->AddViewportWidgetContent(View.Screen.ToSharedRef(), 1000);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(View.Screen->InitialFocus());
		Controller->SetInputMode(Mode);
		Controller->bShowMouseCursor = true;
		UE_LOG(LogMMO_Client, Log, TEXT("event=login_screen_shown | 로그인 화면을 표시했습니다."));
	}

	void OnWorldCleanup(UWorld* World, bool, bool)
	{
		if (auto* View = Presentations.Find(World)) RemoveScreen(*View);
		Presentations.Remove(World);
	}

private:
	TMap<TWeakObjectPtr<UWorld>, FPresentation> Presentations;
};

IMPLEMENT_PRIMARY_GAME_MODULE(FMMOClientModule, MMO_Client, "MMO_Client");
