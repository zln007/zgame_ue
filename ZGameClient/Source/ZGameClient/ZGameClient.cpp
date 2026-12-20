// Copyright Epic Games, Inc. All Rights Reserved.

#include "ZGameClient.h"
#include "Modules/ModuleManager.h"
#if WITH_EDITOR
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/SlateRenderer.h"
#include "ZCourtyard.h"
#endif

class FZGameClientModule final : public FDefaultGameModuleImpl
{
#if WITH_EDITOR
    FDelegateHandle PIEEndedHandle;

    void StartupModule() override
    {
        PIEEndedHandle = FWorldDelegates::OnPIEEnded.AddLambda([](UGameInstance*)
        {
            // EndPlayMap still owns the PIE/SIE viewport here. Finish Slate's last window draw
            // before teardown so its render-thread reference cannot be the last one released.
            if (FSlateApplication::IsInitialized())
            {
                if (FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer())
                    Renderer->FlushCommands();
            }
        });
    }

    void ShutdownModule() override
    {
        FWorldDelegates::OnPIEEnded.Remove(PIEEndedHandle);
    }

    // Hot Reload destroys the module instance before replacing its CVar, but
    // keeps the old dylib's file-scope destructors until process exit.
    TAutoConsoleVariable<float> PreviewWaterHeight{
        ZGame::WaterHeightCVar, float(ZGame::WaterHeight),
        TEXT("Water surface Z for the current editor session (-10 to -2). Default -8.")};
#endif
};

IMPLEMENT_PRIMARY_GAME_MODULE(FZGameClientModule, ZGameClient, "ZGameClient");
