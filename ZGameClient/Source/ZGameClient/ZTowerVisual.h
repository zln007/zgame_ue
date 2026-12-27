#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Only the guard and his rifle move. Coordinates refer to the unmirrored 256px sprite.
struct FSniperPose
{
    static constexpr auto TowerPath = TEXT("buildings/abbey/tower_142");
    static constexpr auto GunnerKey = TEXT("sniper_gunner");
    static constexpr int32 Left = 36, Width = 192, Height = 98, DurationMs = 520;
    inline static const FVector2D Muzzle{218, 63};
    inline static const FVector2D Lens{172, 47};
    int32 Age = INDEX_NONE, Skill = 0;
    float Kick = 0, Angle = 0;

    static void Split(FColor* Layer, int32 Stride, bool Gunner);
    static FSniperPose Sample(TConstArrayView<FTowerCue> Cues, int32 Cell, const FTile& Site, int32 NowMs);
    FVector2D Transform(FVector2D Pixel) const;
};

// The battle supplies release times and stable soldier serials. All phases use battle time,
// including the laser charge, so a pause or replay seek does not advance a particle system.
struct FTowerPaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Mobile;
    FSurface* Wake = nullptr;

    static FVector Socket(int32 TowerId, int32 Side, FVector Foot, FVector SocketRight, FVector Up, double Height);
    // Retain only the completed courses for the collapse animation.
    FAtlasRect Construction(FSurface& Wall, const FAtlasRect& Art, FSurface& Dust, const FAtlasRect& Smoke,
                            FVector Base, FVector Look,
                            float Size, float Width, bool Flip, FLinearColor Hue, float Progress, float Age) const;
    // For Ambient, X and Y are the mirrored right and up vectors of one sprite pixel.
    void Ambient(int32 Id, FVector Head, int32 Cell, float Time, float Alpha,
                 const FSniperPose& Pose, float LaserPower) const;
    void Sniper(const FSniperPose& Pose, FSurface& Layer, const FAtlasRect& Gunner, FVector Head,
                FVector Look, float Size, bool Flip, FLinearColor Hue) const;
    void Shot(const FTowerCue& Cue, int32 NowMs, FVector Start, FVector Target, int32 Ray) const;
    void ManaSeal(FVector Center, const FVector (&Corners)[6], int32 AgeMs) const;
    void MortarGround(const FMortarFire& Fire, FVector Center, double Step, int32 NowMs) const;
    void Laser(FVector Start, FVector End, ETowerPhase Phase, float Progress, int32 NowMs) const;
    void Contact(FVector Point, int32 Seed, int32 NowMs) const;
    void Roots(FVector Foot, int32 Serial, int32 AgeMs, int32 RemainingMs) const;
    void UnitAuras(FVector Foot, FVector Depth, const FBattle::FAuras& Auras, int32 Serial, int32 NowMs) const;
    void Conditions(FVector Foot, const FSoldier& Unit, int32 Tick, int32 NowMs, bool MortarBurn = false) const;
    void Battlefield(const FBattle& G, const AZTable& Table, const TMap<int32, FUnitPicture>& Pictures,
                     FVector Look, FVector Eye, float ColumnStep, int32 NowMs) const;
};
}
