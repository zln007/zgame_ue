#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
struct FDeathKnightPaint
{
    static constexpr auto AuraPath = TEXT("battleunits/death_knight/effect/dark_aura");
    static constexpr int32 RunePeriodMs = 12000;
    static constexpr auto SkullPath = TEXT("battleunits/death_knight/effect/fear_skull");
    static constexpr auto MistPath = TEXT("battleunits/death_knight/effect/black_mist");
    static constexpr int32 MistPeriodMs = 1400, RiseMs = 380;
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Mobile;

    void Aura(FVector Foot, int32 Ms, bool Source, FSurface& Layer, const FAtlasRect& Sheet) const;
    void Blade(FVector Center, FVector Axis, FVector Height, bool Advanced, int32 Frame, bool IsPact, int32 ToRelease) const;
    static FLinearColor RaisedTint(int32 Age, int32 Remaining);
    void Rise(FVector Foot, int32 Age, bool Departing) const;
    void Shroud(FVector Foot, FVector Back, int32 Age, int32 Remaining, int32 Serial, int32 ShieldLeft,
                FSurface& Fog, const FAtlasRect& Mist) const;
    void Field(FVector Center, int32 Age) const;
    void FearMask(FVector Body, int32 Age, int32 MissAge, FSurface& Fog, const FAtlasRect& Mist,
                  FSurface& Face, const FAtlasRect& Skull) const;
    void Fear(FVector Head, int32 Ms, int32 Left, int32 MissAge) const;
    void Soul(FVector From, FVector To, int32 Age) const;
    void Sacrifice(FVector From, FVector To, int32 Age, FSurface& Fog, const FAtlasRect& Mist) const;
    void Pact(FVector Base, int32 Ms, int32 Stacks) const;
};
}
