#pragma once

#include "ZCampDoors.h"

namespace ZGame
{
// Both hulls share the same plate anchors. All movement uses the battle clock.
inline void DrawCaptainLight(FSurface& Light, FSurface& Mist, const FAtlasRect& Smoke,
                             FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                             int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f || Size <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const float Cycle = FMath::Frac(Time / 4.f + FMath::Frac(Cell * .381966f));
    const float Phase = 2 * PI * Cycle;
    const float Breath = .5f - .5f * FMath::Cos(Phase);
    const float Age = FMath::Clamp(float(ArrivalMs) / FCampGate::CueMs, 0.f, 1.f);
    const float Wake = FMath::SmoothStep(0.f, .16f, Age) * (1 - FMath::SmoothStep(.24f, .9f, Age));
    const FLinearColor Soul = CampGateColor(2014, Advanced);
    const FLinearColor Core = FMath::Lerp(Soul, FLinearColor::White, .64f);
    const auto Clear = Soul.CopyWithNewOpacity(0);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Color, float Power)
    {
        Light.Disc(P, X * W, Y * H, Color.CopyWithNewOpacity(Alpha * Power), Clear, Mobile ? 7 : 12);
    };
    // Leave the mouth dark. Only the sill and the mist below it catch the light.
    Glow(At(128, 222), 40, 10 + 9 * Breath, Soul, .16f + .23f * Breath + .23f * Wake);
    if (Advanced)
    {
        const float Glint = FMath::Max(Wake, FMath::SmoothStep(.80f, 1.f, Breath));
        Glow(At(128, 44), 18, 19, FLinearColor(1, .012f, .05f), .08f + .41f * Glint);
        Glow(At(128, 43), 19, 2, FLinearColor(1, .19f, .22f), .58f * Glint);
    }
    for (int32 Side : {-1, 1})
    {
        const float A = Phase * 5 + Side * 1.8f;
        const float Flicker = .50f + .31f * FMath::Sin(A) + .19f * FMath::Sin(3 * A + Side);
        const FVector Eye = At(128 + 11.5f * Side, 115.5f);
        const FVector Lamp = At(127.5f + 63 * Side, 188);
        const float Glare = FMath::Max(FMath::Square(Breath), Wake);
        Glow(Eye, 9 + 9 * Glare, 5 + 6 * Glare, Soul, .09f + .60f * Glare);
        Glow(Eye, 6 + 16 * Glare, 1.4f, Core, .56f * Glare);
        Glow(Lamp, 19 + 10 * Flicker, 21 + 12 * Flicker, Soul, .12f + .32f * Flicker + .26f * Wake);
        Glow(Lamp + Y * (6 * Flicker - 2), 7, 11, Core, .40f * Flicker + .25f * Wake);

        // A pair of low banks rolls away from the steps. Split the mist on a successful spawn.
        const int32 Banks = Mobile ? 1 : 2;
        for (int32 J = 0; J < Banks; ++J)
        {
            const float T = FMath::Frac(Cycle + float(J) / Banks + (Side > 0 ? .23f : 0.f));
            const float Fade = FMath::Square(FMath::Sin(PI * T));
            const float W = 61 + T * 32, H = 28 + 10 * FMath::Sin(2 * PI * T + Side) + 9 * Wake;
            const float U = 128 + Side * (12 + 66 * T + 13 * Wake);
            const float V = 221 + 4 * FMath::Sin(4 * PI * T) - 7 * Wake;
            const float Power = Alpha * (.41f + .22f * Wake) * Fade;
            Mist.Plate(At(U, V + H / 2), X * W, Y * H, Smoke, Core.CopyWithNewOpacity(Power),
                       (Side < 0) != Mirror, Soul.CopyWithNewOpacity(.68f * Power));
        }

        // The lanterns shed free wisps. The admiral also vents a curling flame through each gun.
        const FVector Gun = At(128 + Side * 80, 42);
        if (Advanced)
        {
            Glow(Gun, 19, 17, Soul, .26f + .35f * Flicker + .29f * Wake);
            const float Height = 24 + 12 * Flicker + 10 * Wake;
            const int32 Steps = Mobile ? 5 : 9;
            for (int32 J = 0; J <= Steps; ++J)
            {
                const float T = float(J) / Steps;
                const float Offset = 16 * T + (2 + 5 * T) * FMath::Sin(A - 8 * T);
                const FVector P = Gun + X * (Side * Offset) + Y * (T * Height);
                const FVector W = X * ((10 + 3 * Wake) * FMath::Sin(PI * FMath::Sqrt(T)));
                const int32 I = Light.Add(P - W, Clear);
                Light.Add(P, FMath::Lerp(Core, Soul, T).CopyWithNewOpacity(Alpha * (.84f - .60f * T)));
                Light.Add(P + W, Clear);
                if (J)
                    for (int32 K : {I, I + 1})
                    {
                        Light.Face(K - 3, K - 2, K + 1);
                        Light.Face(K - 3, K + 1, K);
                    }
            }
        }
        const int32 Embers = Mobile ? 1 : 3;
        for (int32 J = 0; J < Embers + int32(Advanced); ++J)
        {
            const bool Vent = J == Embers;
            const float T = FMath::Frac(2 * Cycle + J * .31f + (Side > 0 ? .24f : 0.f));
            const float Fade = FMath::Square(FMath::Sin(PI * T));
            const float Drift = (Vent ? 26 : 36) * T + 6 * FMath::Sin(4 * PI * T + J);
            const FVector P = (Vent ? Gun : Lamp) + X * (Side * Drift) + Y * ((Vent ? 41 : 57) * T + 3);
            Glow(P, 3, 5 + 2 * Wake, Core, .92f * Fade);
            if (!Mobile)
                Glow(P, 9, 12, Soul, .31f * Fade);
        }
    }
}
}
