#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
// Local coordinates in the tightly trimmed frame, before mirroring.
struct FOniBlade
{
    FVector2D Guard, Middle, Tip;
    static const FOniBlade* Find(const FUnitSpec& Card, FUnitFrame Frame);
};

struct FOniPaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Mobile;

    void Blade(FVector TopLeft, float Density, const FUnitSpec& Card, FUnitFrame Frame,
               const FSoldier& U, bool Enchanted, int32 ClockMs, int32 AttackMs) const;
    void Cleave(FVector Foot, int32 SinceContactMs) const;
    static constexpr int32 TakeoffMs = 250, ArrivalMs = 55, EndMs = 400;
    static float BlinkVisibility(int32 Age);
    void Depart(FVector Foot, int32 Age) const;
    void Arrive(FVector Foot, int32 Age) const;
    void Split(FVector Foot, int32 Age, bool Clone) const;
    static constexpr int32 AuraPeriodMs = 1200;
    void Aura(FVector Foot, int32 Age, int32 Remaining) const;
    void Mask(FVector Foot, int32 Age, int32 Remaining, FSurface& Faces, const FAtlasRect& Face) const;
    void Soul(FVector From, FVector To, int32 Age, int32 Seed) const;
    static constexpr auto FireSheet = TEXT("battleunits/oni_samurai/effect/yomi_fire");
    void Fire(FVector Foot, int32 Age, int32 Stacks, int32 Serial, FSurface& Layer, const FAtlasRect& Atlas) const;
    void Cuts(FVector At, int32 Age) const;
    void Burst(FVector At, int32 Age, bool Blast) const;
};
}
