// Copyright Epic Games, Inc. All Rights Reserved.

#include "ZGameClient.h"
#include "Modules/ModuleManager.h"
#if WITH_EDITOR
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreMisc.h"
#include "Rendering/SlateRenderer.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "ZCourtyard.h"
#include "ZUIAudio.h"
#endif

#if WITH_EDITOR
namespace
{
FTSTicker::FDelegateHandle GUIAudioWatchHandle;
} // namespace
#endif

class FZGameClientModule final : public FDefaultGameModuleImpl
{
#if WITH_EDITOR
    FDelegateHandle PIEEndedHandle;
    FDelegateHandle WindowDestroyHandle;

    // Finish Slate's last draw while the game thread still owns the viewport.
    // Otherwise the render thread can drop the last reference and run FSceneViewport::Destroy.
    static void FlushViewportDraws()
    {
        if (FSlateApplication::IsInitialized())
        {
            if (FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer())
            {
                Renderer->FlushCommands();
                UE_LOG(LogTemp, Verbose, TEXT("ZGameClient flushed Slate before viewport teardown"));
            }
        }
    }

    void StartupModule() override
    {
        // Standalone Game (-game) skips EndPlayMap. This event precedes
        // UGameEngine::OnGameWindowClosed, which resets SceneViewport.
        if (IsRunningGame() && FSlateApplication::IsInitialized())
        {
            WindowDestroyHandle = FSlateApplication::Get().OnWindowBeingDestroyed().AddLambda([](const SWindow& Window)
            {
                if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().Get() == &Window)
                    FlushViewportDraws();
            });
        }

        PIEEndedHandle = FWorldDelegates::OnPIEEnded.AddLambda([](UGameInstance*)
        {
            FlushViewportDraws();
        });

        if (GIsEditor && !IsRunningCommandlet() && !IsRunningGame())
        {
            GUIAudioWatchHandle = FTSTicker::GetCoreTicker().AddTicker(
                FTickerDelegate::CreateLambda([](float)
                {
                    if (!GEditor || !GEditor->IsPlaySessionInProgress())
                        ZGame::ReimportStaleUIAudio(true);
                    return true;
                }),
                1.0f);
        }
    }

    void ShutdownModule() override
    {
        if (GUIAudioWatchHandle.IsValid())
        {
            FTSTicker::GetCoreTicker().RemoveTicker(GUIAudioWatchHandle);
            GUIAudioWatchHandle.Reset();
        }
        FWorldDelegates::OnPIEEnded.Remove(PIEEndedHandle);
        if (WindowDestroyHandle.IsValid() && FSlateApplication::IsInitialized())
            FSlateApplication::Get().OnWindowBeingDestroyed().Remove(WindowDestroyHandle);
    }

    // Hot Reload destroys the module instance before replacing its CVar, but
    // keeps the old dylib's file-scope destructors until process exit.
    TAutoConsoleVariable<float> PreviewWaterHeight{
        ZGame::WaterHeightCVar, float(ZGame::WaterHeight),
        TEXT("Water surface Z for the current editor session (-10 to -2). Default -8.")};
#endif
};

IMPLEMENT_PRIMARY_GAME_MODULE(FZGameClientModule, ZGameClient, "ZGameClient");
