#pragma once

#include "ZMarch.h"
#include "ZExitPace.h"

namespace ZGame
{
// All anchors follow the rendered cemetery, including its bounce and team mirror.
// Only the apparent foot travels. The recruit is already in its reserved hex.
struct FGraveExit
{
    static constexpr int32 CueMs = 900;
    static bool Supports(int32 Id) { return Id == 2001 || Id == 2002; }

    FVector Mouth, Threshold;
    float Pixel;
    bool Zombie, King;

    // The flame or mist and the recruit share the lip of the same painted opening.
    static FIntPoint CryptLip(bool Advanced)
    {
        return Advanced ? FIntPoint(115, 192) : FIntPoint(117, 194);
    }
    static FIntPoint OssuaryLip(bool Advanced)
    {
        return Advanced ? FIntPoint(111, 228) : FIntPoint(115, 222);
    }

    static FGraveExit At(FVector Head, FVector Up, float Canvas, bool Red, int32 Id, bool Advanced)
    {
        const bool Rot = Id == 2002;
        const float Unit = Canvas / 256.f;
        const auto AtPixel = [&](float X, float Y)
        {
            return Head + (FVector::RightVector * ((X - 128) * (Red ? -1 : 1)) - Up * Y) * Unit;
        };
        const auto Lip = Rot ? OssuaryLip(Advanced) : CryptLip(Advanced);
        const float FrontX = Rot ? Lip.X : (Advanced ? 121.f : 119.f);
        return {AtPixel(Lip.X, Lip.Y), AtPixel(FrontX, 247) - FVector::ForwardVector * (36 * Unit),
                Unit, Rot, Rot && Advanced};
    }
    int32 ContactMs() const { return FCampMarch::ContactMs(Zombie ? 2002 : 2001); }
    float Rise(float Ms) const
    {
        // The head clears the rim first. Zombies pause briefly at shoulder height.
        if (Zombie)
            return .52f * FMath::SmoothStep(36.f, 183.f, Ms) + .48f * FMath::SmoothStep(205.f, 365.f, Ms);
        return FMath::SmoothStep(24.f, 272.f, Ms);
    }
    float Ground(float Ms) const { return FMath::SmoothStep(ContactMs() - 65.f, float(ContactMs()), Ms); }
    float Scale(float Live, float Ms) const
    {
        const float Inside = FMath::Min(Live, Pixel * (King ? 1.72f : 1.62f));
        return FMath::Lerp(Inside, Live, FMath::SmoothStep(Zombie ? 255.f : 175.f, 625.f, Ms));
    }
    FVector Foot(FVector Destination, float Progress, float Ms) const
    {
        const float Step = FMath::SmoothStep(Zombie ? 300.f : 214.f, float(ContactMs()), Ms);
        const FVector Front = FMath::Lerp(Mouth, Threshold, Step);
        return FMath::Lerp(Front, Destination, Progress);
    }
    FLinearColor Tint() const
    {
        return Zombie ? FLinearColor(.48f, 1.f, .055f) : FLinearColor(.055f, 1.f, .73f);
    }
    int32 WaveAge(int32 Ms) const
    {
        return Ms < ContactMs() ? INDEX_NONE :
            (FMath::Min(Ms, CueMs) - ContactMs()) * FMarchPose::SpawnDurationMs / (CueMs - ContactMs());
    }
};
}
