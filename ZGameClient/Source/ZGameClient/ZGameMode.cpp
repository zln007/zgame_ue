#include "ZGameMode.h"
#include "ZBattleHUD.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformFramePacer.h"
#include "Misc/App.h"

AZGameMode::AZGameMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = AZBattleHUD::StaticClass();
}

void AZGameMode::BeginPlay()
{
    Super::BeginPlay();
    // Never change the editor's process-wide cap in PIE or the time base of benchmark captures.
    if (!GEngine || GetWorld()->WorldType != EWorldType::Game || FApp::IsBenchmarking() ||
        GetNetMode() == NM_DedicatedServer)
        return;

    int32 Target = 60;
    int32 Requested = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("ZRenderFPS="), Requested) &&
        (Requested == 30 || Requested == 60 || Requested == 120))
        Target = Requested;
#if PLATFORM_IOS || PLATFORM_ANDROID
    if (!FPlatformRHIFramePacer::SupportsFramePace(Target))
        Target = FPlatformRHIFramePacer::SupportsFramePace(60) ? 60 : 30;
    if (FPlatformRHIFramePacer::SupportsFramePace(Target))
        FPlatformRHIFramePacer::SetFramePace(Target);
#endif
    GEngine->SetMaxFPS(float(Target));
    UE_LOG(LogTemp, Display, TEXT("ZGame frame target %.0f FPS, battle %d Hz, decisions %d Hz"),
           GEngine->GetMaxFPS(), ZGame::BattleTime::Hz, ZGame::BattleTime::AIHz);
}
