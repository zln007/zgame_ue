#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
struct FBattle;
struct FGhostDomain;

struct FGhostDomainSurfaces
{
    FSurface& Ground;               // Shadow (M_Haze, before Sparks): dark rims, beam outer void, stream ink backing
    FSurface& Glow;                 // Sparks (M_Sparks, additive): crimson energy rails, streaming cores, photon rings, embers
    FSurface* AirInk = nullptr;     // Accents (M_Haze, after Sparks): vertical beam pitch-black core spine, floating dark miasma
    FSurface* DomainMesh = nullptr; // DomainFloor (M_GhostDomain, sort -1): GPU black-hole & spatial distortion layer
};

// 御鬼者 / 半神御鬼者 (2013). Only 瞬杀 uses the ornate blink thrust and slash.
struct FGhostTamerPaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Mobile = false;
    bool Advanced = false;

    static constexpr int32 ThrustLeadMs = 40;
    static constexpr int32 ThrustDurationMs = 140;
    static constexpr int32 BlinkWindupStartMs = 45;
    static constexpr int32 BlinkThrustDurationMs = 280;
    static constexpr int32 BurstDurationMs = 260;
    static constexpr int32 BlinkSlashDurationMs = 420;
    static constexpr int32 AbsorbDurationMs = 680;
    // 瞬杀 (3075) opens the same rift as the advanced camp, within the 500 ms teleport lifetime.
    static constexpr int32 BlinkTakeoffMs = 320;
    static constexpr int32 BlinkArrivalMs = 70;
    static constexpr int32 BlinkEmergeMs = 145;
    static constexpr int32 BlinkVisibleMs = 195;
    static constexpr int32 BlinkEndMs = 470;
    // 多重鬼域 (3079) black-hole expansion & dissolve timings.
    static constexpr int32 DomainExpandMs = 740;
    static constexpr int32 DomainFadeOutMs = 460;

    static float BlinkVisibility(int32 AgeMs);

    void Thrust(FVector Foot, int32 AgeMs, int32 ImpactMs) const;
    void BlinkThrust(FVector Foot, int32 AgeMs, int32 ImpactMs, int32 Serial) const;
    void Burst(FVector At, int32 AgeMs, int32 Seed) const;
    void AbsorbSoul(FVector From, FVector To, int32 AgeMs, int32 JobId) const;
    void SoulAura(FVector Foot, FVector Body, int32 Souls, int32 ClockMs, int32 Serial,
                    bool Empowered = false, const int32* RankCounts = nullptr) const;
    // Foot anchors the horizontal seal. Root is the camera-facing opening behind the character.
    void DrawRift(FSurface& Floor, FVector Foot, FVector Root, float Seconds, float Alpha, bool Inward = false) const;
    void BlinkRift(FSurface& Ground, FVector Foot, FVector Root, int32 AgeMs, bool Arrival) const;
    void BlinkSlash(FVector At, int32 AgeMs, int32 Seed) const;
    static void DrawDomainGround(const FGhostDomainSurfaces& Out, const TArray<FVector>& Centers,
                                 const FVector Corners[6], const FBattle& G, const FGhostDomain& Domain,
                                 int32 NowMs, bool Mobile);
    static void DrawDomainAir(const FGhostDomainSurfaces& Out, const TArray<FVector>& Centers,
                              const FVector Corners[6], const FBattle& G, const FGhostDomain& Domain,
                              int32 NowMs, bool Mobile, FVector Right = FVector(0, 1, 0));
    static void DrawDomain(FSurface& Ground, FSurface& Glow, const TArray<FVector>& Centers,
                           const FVector Corners[6], const FBattle& G, const FGhostDomain& Domain,
                           int32 NowMs, bool Mobile, FSurface* AirInk = nullptr, FSurface* DomainMesh = nullptr,
                           FVector Right = FVector(0, 1, 0));
};
}
