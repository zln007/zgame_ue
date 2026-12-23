#pragma once

#include "ZBoardSurface.h"
#include "ZExitPace.h"

namespace ZGame
{
// Both mounted families use the same threshold and simulation-owned first edge.
struct FRiderExit
{
    static constexpr int32 ContactMs = FCampMarch::ContactMs(1006);
    static_assert(ContactMs == FCampMarch::ContactMs(2007));
    static constexpr int32 EndMs = FMarchPose::SpawnDurationMs;
    static bool Mounted(int32 Id) { return Id == 1006 || Id == 2007; }

    FVector Sill;
    float Pixel;
    bool Nighthall;

    static FRiderExit At(FVector Head, FVector Up, float Canvas, bool Mirror, int32 CardId)
    {
        const bool Night = CardId == 2007;
        const float Unit = Canvas / 256.f;
        const float Offset = Night ? -3.f : 6.f;
        return {Head + (FVector::RightVector * (Mirror ? -Offset : Offset) - Up * 244.) * Unit, Unit, Night};
    }

    static float Open(float Ms)
    {
        return FMath::SmoothStep(0.f, 87.f, Ms) * (1 - FMath::SmoothStep(312.f, float(EndMs), Ms));
    }
    static int32 WaveAge(int32 Ms)
    {
        return Ms < ContactMs ? INDEX_NONE : (FMath::Min(Ms, EndMs) - ContactMs) * EndMs / (EndMs - ContactMs);
    }
    FVector Contact() const { return Sill - FVector::ForwardVector * (52 * Pixel); }

    FVector Foot(FVector Up, FVector Destination, float Progress, float Ms) const
    {
        const float Step = FMath::SmoothStep(45.f, float(ContactMs), Ms);
        const FVector Inside = Sill + Up * (16 * Pixel);
        const FVector Front = FMath::Lerp(Inside, Contact(), Step);
        return FMath::Lerp(Front, Destination, Progress);
    }

    float Scale(float BodyScale, float Ms) const
    {
        // Fit the mounted silhouette under the lintel independently of the user's unit zoom.
        const float Inside = FMath::Min(BodyScale, Pixel * (Nighthall ? .63f : .80f));
        return FMath::Lerp(Inside, BodyScale, FMath::SmoothStep(76.f, 356.f, Ms));
    }
};

// Animate only the existing gate pixels. The rest of the castle stays on its original plate.
inline void DrawRiderGate(FSurface& Art, FSurface& Ink, const FAtlasRect& Rect, const FRiderExit& Gate,
                          FVector Up, FVector Look, bool Mirror, bool Advanced, float Age, FLinearColor Tint)
{
    const float Open = FRiderExit::Open(Age);
    if (Open <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Gate.Pixel * (Mirror ? -1 : 1));
    const FVector Y = Up * Gate.Pixel;
    const FVector Base = Gate.Sill - Look * .8;
    const auto At = [&](float U, float V) { return Base + X * U + Y * (244 - V); };
    const FLinearColor Shade = (Tint * .64f).CopyWithNewOpacity(Tint.A);
    if (Gate.Nighthall)
    {
        // Lift the teeth behind the stone arch and expose more of the lit passage below.
        constexpr float Left = 102.f, Width = 46.f;
        // Lift the gilded portcullis slightly higher while keeping the same hinge.
        const float Lift = (Advanced ? 19 : 17) * Open;
        Art.Plate(At(0, 242), X * Width, Y * (42 + Lift), Rect.Part(Left, 200, Width, 42), Shade);
        Art.Plate(At(0, 200 - Lift), X * Width, Y * (29 - Lift), Rect.Part(Left, 171 + Lift, Width, 29 - Lift), Shade);
    }
    else
    {
        // Stable doors fold back against their jambs. Keep the outer hinges fixed.
        const float Gap = 30 * Open;
        const FLinearColor Dark(.009f, .005f, .013f, Tint.A);
        const FLinearColor Floor(.19f, .055f, .012f, Tint.A);
        const auto Crown = [&](float U) { return At(U, 162 + 20 * FMath::Square(U / 33)); };
        // Follow the rounded arch. Leave a lit strip of floor between the shaded jambs.
        for (int32 I = -4; I < 4; ++I)
        {
            const float L = Gap * I / 4, R = Gap * (I + 1) / 4;
            Ink.Quad(Crown(L), Crown(R), At(R, 229), At(L, 229), Dark, FLinearColor(.075f, .018f, .004f, Tint.A));
        }
        Ink.Quad(At(-Gap, 229), At(Gap, 229), At(Gap, 243), At(-Gap, 243), Floor,
                 FLinearColor(.47f, .165f, .035f, Tint.A));
        for (int32 Side : {-1, 1})
        {
            const FVector Foot = At(Side * (33 + Gap) * .5f, 243);
            Art.Plate(Foot, X * (33 - Gap), Y * 59, Rect.Part(Side < 0 ? 101 : 134, 184, 33, 59), Shade);
        }
    }
}
}
