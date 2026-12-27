#pragma once

#include "ZMarch.h"
#include "ZExitPace.h"
#include "ZGraveExit.h"
#include "ZPagodaSummon.h"

namespace ZGame
{
// Measurements are on the untrimmed 256px Abbey plates. X follows the door seam,
// not the centre of the building. Open portals have no hinged panels.
struct FCampGate
{
    struct FArch
    {
        float X, HalfWidth, Crown, Jamb, Floor;
        bool Portal = false;
    };

    static constexpr int32 CueMs = 760;
    static FArch Arch(int32 Id, bool Advanced)
    {
        switch (Id)
        {
        case 1001:
        case 1002: return {108, 29, 163, 185, 240};
        case 1003: return {136, 26, 173, 194, 241};
        case 1004: return {109, 25, 188, 207, 243};
        case 1005: return {113, 26, 166, 189, 243};
        case 1007: return {118, 17, 176, 193, 226};
        case 1008: return {116, 19, 173, 191, 234};
        case 2003: return Advanced ? FArch{126, 24, 148, 170, 205, true} : FArch{127, 26, 135, 158, 200, true};
        case 2004: return Advanced ? FArch{122, 29, 163, 185, 239} : FArch{117, 30, 158, 184, 239};
        case 2005: return {126, 19, 163, 184, 229};
        case 2006: return {116, 25, 157, 188, Advanced ? 226.f : 225.f, true};
        case 2014: return Advanced ? FArch{128, 28, 164, 187, 223, true} : FArch{128, 29, 161, 184, 222, true};
        default: return {};
        }
    }
    static bool Supports(int32 Id) { return Arch(Id, false).HalfWidth > 0; }

    FArch Opening;
    FVector Sill, Threshold;
    float Pixel;
    int32 Card;

    static FCampGate At(FVector Head, FVector Up, float Canvas, bool Red, int32 Id, bool Advanced)
    {
        const auto A = Arch(Id, Advanced);
        const float Unit = Canvas / 256.f;
        const FVector Axis = Head + FVector::RightVector * ((A.X - 128) * Unit * (Red ? -1 : 1));
        return {A, Axis - Up * (A.Floor * Unit),
                Axis - Up * (247 * Unit) - FVector::ForwardVector * (38 * Unit), Unit, Id};
    }
    // The captain spawns in the adjacent cell. Only the rendering crosses the dock.
    int32 ContactMs() const { return Card == 2014 ? 260 : FCampMarch::ContactMs(Card); }
    float JoinMarch(float Ms) const { return FMath::SmoothStep(float(ContactMs()), float(CueMs), Ms); }
    float Open(float Ms) const
    {
        return FMath::SmoothStep(0.f, 144.f, Ms) *
            (1 - FMath::SmoothStep(ContactMs() + 75.f, CueMs - 42.f, Ms));
    }
    float Ground(float Ms) const { return FMath::SmoothStep(ContactMs() - 86.f, float(ContactMs()), Ms); }
    float Flight(float Ms) const
    {
        // Wings clear the lintel before taking off. A ghost drifts up through the arch sooner.
        return FMath::SmoothStep(Card == 2003 ? 85.f : 180.f, ContactMs() + 96.f, Ms);
    }
    float Scale(float Live, float Ms) const
    {
        const float Inside = FMath::Min(Live, Pixel * FMath::Clamp(Opening.HalfWidth / 26.f, .76f, 1.08f));
        return FMath::Lerp(Inside, Live, FMath::SmoothStep(122.f, ContactMs() + 315.f, Ms));
    }
    int32 WaveAge(int32 Ms) const
    {
        return Ms < ContactMs() ? INDEX_NONE :
            (FMath::Min(Ms, CueMs) - ContactMs()) * FMarchPose::SpawnDurationMs / (CueMs - ContactMs());
    }
    FVector Foot(FVector Up, FVector Destination, float Progress, float Ms) const
    {
        const float Step = FMath::SmoothStep(78.f, float(ContactMs()), Ms);
        const FVector Front = FMath::Lerp(Sill + Up * (6 * Pixel), Threshold, Step);
        FVector At = FMath::Lerp(Front, Destination, Progress);
        // For a rear spawn, clear the steps laterally before turning behind the neighbouring hull.
        if (Card == 2014 && Destination.X > Threshold.X)
            At.X = FMath::Lerp(Front.X, Destination.X, Progress * Progress);
        return At;
    }
};

inline constexpr int32 TamerArrivalMs = 800;

// Building light and arrival ring lifetime only. Travel to the first cell can take longer.
inline int32 CampArrivalDuration(int32 Id)
{
    if (Id == 2013) return TamerArrivalMs;
    if (Id == 2010) return FPagodaSummon::DurationMs;
    if (FGraveExit::Supports(Id)) return FGraveExit::CueMs;
    return FCampGate::Supports(Id) ? FCampGate::CueMs : FMarchPose::SpawnDurationMs;
}
}
