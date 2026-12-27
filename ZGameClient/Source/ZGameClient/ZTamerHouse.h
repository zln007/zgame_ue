#pragma once
#include "ZBoardSurface.h"

// Procedural layers for the two Ghost Tamer houses. All sockets are texels
// on the registered, unmirrored 256 x 256 art, with the foundation at y=248.
namespace ZGame
{
inline void DrawTamerHouse(FSurface& Ink, FSurface& Fire, FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                           int32 Cell, float Time, float Alpha, bool Reduced, int32 ReleaseMs)
{
    if (Size <= 0 || Alpha < .005f)
        return;
    const FVector X = FVector::RightVector * ((Mirror ? -1. : 1.) * Size / 256.);
    const FVector Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const FLinearColor Red(1, .005f, .008f), Hot(1, .21f, .017f), Gold(1, .52f, .07f);
    const FLinearColor Jade(.012f, 1, .68f), Cream(1, .78f, .32f);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor C, float A) {
        if (A < .001f)
            return;
        Fire.Disc(P, X * W, Y * H, C.CopyWithNewOpacity(Alpha * A), C.CopyWithNewOpacity(0), Reduced ? 7 : 14);
    };
    const auto Glint = [&](FVector P, float R, float A) {
        Glow(P, R * 1.5f, R * .16f, Cream, A);
        Glow(P, R * .14f, R, Cream, A);
        Glow(P, R * .64f, R * .64f, Hot, A * .51f);
    };
    const auto S = [](float A, float B, float T) { return FMath::SmoothStep(A, B, T); };
    const auto Pulse = [&](float T, float A, float B, float C, float D) { return S(A, B, T) * (1 - S(C, D, T)); };
    const float T = FMath::Frac(Time * .25f + Cell * .381966f);
    const float R = 2.f * PI * T;
    const float Breath = .5f - .5f * FMath::Cos(R * 2);
    const float Release = ReleaseMs * .001f;
    const float Active = Pulse(Release, 0, .05f, .61f, .797f);
    const float Snap = Pulse(Release, .055f, .14f, .22f, .44f);
    const float Blink = FMath::Lerp(Pulse(T, .376f, .411f, .438f, .495f), Pulse(Release, 0, .045f, .058f, .119f), Active);
    const float Strike = Advanced ? FMath::Lerp(Pulse(T, .453f, .508f, .532f, .69f), Snap, Active) : 0.f;
    const float Surge = Advanced ? Pulse(T, .508f, .636f, .692f, .9f) : Pulse(T, .48f, .635f, .655f, .86f) * .59f;
    const float Center = Advanced ? 127.6f : 126.8f;

    // The stain of red climbs out of the door crack and spills onto the steps.
    const float Watch = .35f + .65f * FMath::Square(.5f + .5f * FMath::Cos(R - 3.92f));
    const float Slit = .04f + .095f * Breath + .63f * Surge;
    if (Active < .01f)
    {
        Glow(At(Center, 184), 6.6f, 43.f, Red, Slit);
        Glow(At(Center, 193), 22, 36, Red, Slit * .49f);
        Glow(At(Center, 212), 4.5f, 14, Hot, .47f * Surge);
        Glow(At(Center, 217), 39, 5.5f, Red, .085f * Breath + .80f * Surge);
        Glow(At(Center, 219), 18, 2, Hot, .65f * Surge);
        Glow(At(Center + 1, 159.5f), 12, 7, Red, .57f * Watch + .3f * Surge);
        Glow(At(Center + 1, 159.5f), 6, 1.45f, Hot, .66f * Watch + .36f * Surge);
    }
    if (!Reduced)
    {
        // Cyan passes from pane to pane, preserving the dark wooden bars.
        for (int32 J = 0; J < 6; ++J)
        {
            const float U = Center + (J - 2.5f) * 9;
            const float L = FMath::Square(.5f + .5f * FMath::Cos(R - 1.08f * J));
            Glow(At(U, Advanced ? 89.5f : 76.5f), 6, Advanced ? 10 : 9, Jade, (.035f + .32f * L) * (1 - .65f * Strike));
        }
    }

    for (int32 Side : {-1, 1})
    {
        const float Lx = Center + Side * (Advanced ? 75.1f : 77.6f);
        const float Ly = Advanced ? 162 : 158;
        if (!Advanced && Active > .02f)
            continue;
        const float A = R + .9f * Side;
        const float Wick =
            (.36f + .25f * FMath::Sin(2 * A) + .09f * FMath::Sin(5 * A) + .06f * FMath::Sin(11 * A)) * (1 - .73f * Blink);
        Glow(At(Lx, Ly), 37, 36, Red, .06f + .25f * Wick + .11f * Surge);
        Glow(At(Lx, Ly), 18, 16, Hot, .10f + .70f * Wick + .45f * Surge);
        Glow(At(Lx, Ly + 2), 7, 13, Gold, .05f + .36f * Wick + .29f * Surge);
        const float H = FMath::Frac(T + 1.f + Side * .045f);
        Glint(At(Center + Side * 19, Advanced ? 184 : 182), 6.f, Pulse(H, .57f, .64f, .65f, .73f) * .82f);
        if (!Advanced)
            continue;

        // The two flames shed embers independently. Each layered tongue bends
        // progressively with height while its base stays on the bronze cap.
        const float Fx = 127.5f + Side * 78;
        const float Flicker = .5f + .27f * FMath::Sin(6 * A) + .14f * FMath::Sin(11 * A) + .08f * FMath::Cos(19 * A);
        const float Feed = Pulse(T, .17f, .245f, .28f, .37f) + .45f * Strike + .43f * Snap;
        Glow(At(Fx, 31), 27, 29, Red, .18f + .28f * Flicker + .26f * Feed);
        Glow(At(Fx, 34), 15, 16, Hot, .17f + .29f * Flicker + .22f * Feed);
        const auto Tongue = [&](float Offset, float Wide, float Tall, float Wind, FLinearColor Base, FLinearColor Tip) {
            const int32 Steps = Reduced ? 5 : 10;
            for (int32 J = 0; J <= Steps; ++J)
            {
                const float P = float(J) / Steps;
                const float Wave = FMath::Sin(5 * A - 6 * P + Wind) + .45f * FMath::Sin(9 * A - 8 * P + Wind);
                const float U = Fx + Offset + Side * P * (Wave * 4.4f + 1.6f * FMath::Sin(A * 3.f));
                const float V = 39.f - P * Tall;
                const float W = Wide * (1 - P) * (.47f + .75f * FMath::Sin(PI * P));
                const auto C = FMath::Lerp(Base, Tip, P).CopyWithNewOpacity(Alpha * (.91f - .41f * P));
                const int32 K = Ink.Add(At(U - W, V), C);
                Ink.Add(At(U + W, V), C);
                if (J)
                {
                    Ink.Face(K - 2, K - 1, K);
                    Ink.Face(K, K - 1, K + 1);
                }
            }
        };
        Tongue(0, 6.7f, 18 + 13 * Flicker + 6 * Feed, 0, Gold, FLinearColor(1, .026f, .004f));
        Tongue(-Side * 2.f, 3.6f, 10 + 9 * Flicker + 5 * Feed, .46f, Cream, Hot);
        for (int32 J = 0; J < (Reduced ? 2 : 5); ++J)
        {
            const float Life = FMath::Frac(T * (J % 2 ? 4.f : 3.f) + 1.1f + .382f * J + .13f * Side);
            const float Fade = FMath::Square(FMath::Sin(PI * Life));
            const float Waver = (4 + 9 * Life) * FMath::Sin(J * 3.1f + Life * 5 + A * 2);
            const FVector P = At(Fx + Waver, 29 - (32 + J * 4) * Life);
            Glow(P, 4, 5, Hot, .55f * Fade);
            Glow(P, 1.35f, 2.4f, Gold, 1.4f * Fade);
        }

        // Follow the existing chains from both pinnacles to the bronze mirror.
        if (T > .19f && T < .45f && Active < .01f)
        {
            for (int32 J = 0; J < (Reduced ? 3 : 8); ++J)
            {
                const float Q = (T - .19f - .009f * J) / .185f;
                if (Q < 0 || Q > 1)
                    continue;
                const auto P = At(127.5f + Side * (65.f - 37.f * Q), 41 + 6 * Q + 20 * Q * (1 - Q));
                const float L = FMath::Sin(PI * Q) * (1 - J * .105f);
                Glow(P, 8, 7, Red, .60f * L);
                Glow(P, 3.2f, 3, Gold, .98f * L);
                if (!J)
                    Glint(P, 8, L);
            }
        }
    }
    if (!Advanced)
        return;

    // Mask only the interior of the bronze mirror. Rebuild the glowing almond
    // from vertical strips. Lids, gaze and the tapered pupil share one aperture.
    const FVector O = At(127.5f, 46.f);
    const auto Black = FLinearColor(.012f, .001f, .003f, Alpha);
    Ink.Disc(O, X * 18.4, Y * 15.7, Black, Black, 24);
    const float Open = 1 - Blink;
    const float Gaze =
        (4.3f * (S(.055f, .112f, T) - S(.25f, .33f, T)) - 3.7f * (S(.71f, .785f, T) - S(.88f, .97f, T))) * (1 - Active);
    const float Aperture = (6.2f + 1.8f * Strike + 2.2f * Snap) * Open;
    const int32 N = Reduced ? 14 : 28;
    for (int32 J = 0; J <= N; ++J)
    {
        const float U = 2.f * J / N - 1.f;
        const float V = Aperture * (1 - U * U);
        const FVector P = O + X * (U * 14.5f);
        const FLinearColor Rim(.63f, .004f, .003f, Alpha * Open);
        const FLinearColor Core(1, .048f + .27f * Strike, .016f + .036f * Strike, Alpha * Open);
        const int32 K = Ink.Add(P + Y * V, Rim);
        Ink.Add(P, Core);
        Ink.Add(P - Y * V, Rim);
        if (J)
            for (int32 D = K; D <= K + 1; ++D)
            {
                Ink.Face(D - 3, D - 2, D);
                Ink.Face(D, D - 2, D + 1);
            }
    }
    const float IrisH = Aperture * (1 - FMath::Square(Gaze / 14.5f));
    if (Open > .01f)
    {
        const FVector P = O + X * Gaze;
        Ink.Disc(P, X * (1.78f - .82f * Strike), Y * IrisH, Black, Black, 14);
        const auto Pin = FLinearColor(1, .81f, .52f, Alpha * Open);
        Ink.Disc(P - X * 2.8 + Y * (2.35 * Open), X * 1.35, Y * (1.14 * Open), Pin, Pin, 9);
    }
    Glow(O, 35, 30, Red, .065f + .11f * Breath + .48f * Strike);
    Glow(O, 27, 1.6f, Red, .67f * Blink);
    if (Strike > .001f)
    {
        Glow(O, 65, 2.1f, Red, .7f * Strike);
        for (int32 Side : {-1, 1})
            Glint(O + X * (Side * 17), 9, Strike);
    }
    // A single expanding ember ring marks the reopening, contained on the roof.
    const float Wave = Active > .01f ? S(.09f, .38f, Release) : S(.451f, .71f, T);
    if (Wave > 0 && Wave < 1)
    {
        const float Radius = 22 + 29 * Wave, Power = FMath::Sin(PI * Wave) * Alpha;
        const int32 Count = Reduced ? 26 : 52;
        for (int32 I = 0; I <= Count; ++I)
        {
            const float B = 2 * PI * I / Count;
            const FVector D = X * FMath::Cos(B) + Y * FMath::Sin(B);
            const int32 K = Fire.Add(O + D * (Radius - 5), Red.CopyWithNewOpacity(0));
            Fire.Add(O + D * Radius, Hot.CopyWithNewOpacity(.46f * Power));
            Fire.Add(O + D * (Radius + 1.4f), Gold.CopyWithNewOpacity(0));
            if (I)
                for (int32 J = K; J < K + 2; ++J)
                {
                    Fire.Face(J - 3, J - 2, J);
                    Fire.Face(J, J - 2, J + 1);
                }
        }
    }
}
}
