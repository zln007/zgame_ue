// Copyright Epic Games, Inc. All Rights Reserved.

#include "ZGameClient.h"
#include "Modules/ModuleManager.h"
#if WITH_EDITOR
#include "HAL/IConsoleManager.h"
#include "ZCourtyard.h"
#endif

class FZGameClientModule final : public FDefaultGameModuleImpl
{
#if WITH_EDITOR
    // Hot Reload destroys the module instance before replacing its CVar, but
    // keeps the old dylib's file-scope destructors until process exit.
    TAutoConsoleVariable<float> PreviewWaterHeight{
        ZGame::WaterHeightCVar, float(ZGame::WaterHeight),
        TEXT("Water surface Z for the current editor session (-10 to -2). Default -8.")};
#endif
};

IMPLEMENT_PRIMARY_GAME_MODULE(FZGameClientModule, ZGameClient, "ZGameClient");
