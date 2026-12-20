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
        case 1002: return {113, 32, 159, 187, 241};
        case 1003: return {137, 27, 170, 193, 241};
        case 1004: return {112, 16, 178, 198, 241};
        case 1005: return {114, 28, 164, 190, 240};
        case 1007: return {116, 13, 176, 191, 224};
        case 1008: return {119, 15, 163, 181, 230};
        case 2003: return {126, 24, 139, 156, 214, true};
        case 2004: return {Advanced ? 121.f : 116.f, 29, 165, 187, 239};
        case 2005: return {Advanced ? 125.f : 120.f, 19, 163, 183, 234};
        case 2006: return {Advanced ? 118.f : 116.f, 24, 154, 182, 226, true};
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
    int32 ContactMs() const { return FCampMarch::ContactMs(Card); }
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
        return FMath::Lerp(Front, Destination, Progress);
    }
};

// Building light and arrival ring lifetime only. Travel to the first cell can take longer.
inline int32 CampArrivalDuration(int32 Id)
{
    if (Id == 2010) return FPagodaSummon::DurationMs;
    if (FGraveExit::Supports(Id)) return FGraveExit::CueMs;
    return FCampGate::Supports(Id) ? FCampGate::CueMs : FMarchPose::SpawnDurationMs;
}
}
