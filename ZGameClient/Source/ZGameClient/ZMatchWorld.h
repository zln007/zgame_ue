#pragma once
#include "ZMatchLink.h"
#include "Engine/World.h"

namespace ZGame
{
// Engine adapter. The simulation/recording API has no scene, player controller or HUD dependency.
struct FMatchWorld : FMatchSession
{
    explicit FMatchWorld(FBattle& InGame) : Game(InGame) {}
    ~FMatchWorld() { FWorldDelegates::OnWorldPreActorTick.Remove(Handle); }
    FBattle& Game;
    TWeakObjectPtr<UWorld> World;
    FDelegateHandle Handle;
    TSharedPtr<FMatchLink> Link;
    float Rate = 1;
    bool Running = false;
    bool Manual = false;
    // Local selection only. A single confirmed order enters the simulation and replay.
    struct FPortalPick
    {
        int32 Gate = 0, Tower = 0;
        TArray<int32> Cards;
    } PortalPick;
    void Tick(UWorld* W, ELevelTick Type, float Seconds)
    {
        if (!Manual && W == World.Get() && Type != LEVELTICK_ViewportsOnly && Type != LEVELTICK_PauseTick)
            Pump(Seconds);
    }
    void Pump(float Seconds)
    {
        if (!Error.IsEmpty()) return;
        if (Link)
        {
            if (!Link->Settled() && !Link->Pump(Game, *this, Seconds) && Error.IsEmpty())
                Error = Link->Error;
        }
        else if (Running && Game.Winner == -2)
            Advance(Game, Seconds, Rate);
    }
    float RenderTime() const { return Link ? Link->Fraction(*this) : Fraction(); }
};
}
