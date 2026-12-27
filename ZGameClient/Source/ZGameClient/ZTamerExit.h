#pragma once
#include "ZGhostTamerVisual.h"
#include "ZCampGate.h"

namespace ZGame
{
// A visual path only. The simulated soldier keeps its normal placement, AI and speed.
struct FTamerExit
{
    FVector Sill, Threshold;
    float Pixel;
    bool Advanced;
    static FTamerExit At(FVector Head, FVector Up, float Size, bool Mirror, bool Advanced)
    {
        const float Unit = Size / 256.f;
        const FVector Axis = Head + FVector::RightVector * ((Advanced ? -.5f : -1.3f) * (Mirror ? -Unit : Unit));
        const FVector Lip = Axis - Up * (Unit * 248) - FVector::ForwardVector * (Unit * 37);
        return {Advanced ? Lip : Axis - Up * (Unit * 216), Lip, Unit, Advanced};
    }
    float Step(float Ms) const { return FMath::SmoothStep(Advanced ? 260.f : 160.f, Advanced ? 455.f : 365.f, Ms); }
    float Travel(float Ms) const { return FMath::SmoothStep(Advanced ? 335.f : 268.f, float(TamerArrivalMs), Ms); }
    float Fade(float Ms) const { return FMath::SmoothStep(Advanced ? 245.f : 155.f, Advanced ? 320.f : 227.f, Ms); }
    FVector Foot(FVector RealFoot, float Ms) const
    {
        return FMath::Lerp(FMath::Lerp(Sill, Threshold, Step(Ms)), RealFoot, Travel(Ms));
    }
};

// Ordinary and advanced releases use the same facade transform, including
// mirrored team layouts, camera tilt, recoil and the real column spacing.
inline void DrawTamerExit(FSurface& Art, FSurface& Ink, FSurface& Light, FSurface& Floor, const FAtlasRect& Plate, FVector Head,
                          FVector Up, FVector Look, float Size, bool Mirror, bool Advanced, FLinearColor Hue, int32 Age,
                          bool Reduced)
{
    if (Age < 0 || Age >= TamerArrivalMs || Hue.A <= 0 || Size <= 0)
        return;
    const float Pix = Size / 256.f, A = Age * .001f;
    const FVector X = FVector::RightVector * (Mirror ? -Pix : Pix), Y = Up * Pix;
    const FVector Face = Head - Look * 2;
    const auto At = [&](float U, float V) { return Face + X * (U - 128) - Y * V; };
    const auto S = [&](float Start, float End) { return FMath::SmoothStep(Start, End, A); };
    const auto Pulse = [&](float Start, float Peak, float Hold, float End) { return S(Start, Peak) * (1 - S(Hold, End)); };
    const FLinearColor Blood(1, .002f, .013f), Fire(1, .055f, .012f), Pearl(1, .42f, .24f), Mint(.015f, 1, .75f);
    const FLinearColor Pit(.004f, 0, .008f), Wine(.095f, .002f, .017f);
    const auto Op = [&](FLinearColor Color, float Power) { return Color.CopyWithNewOpacity(Hue.A * Power); };
    const auto Glow = [&](FVector Point, float W, float H, FLinearColor C, float Power) {
        if (Power > .001f)
            Light.Disc(Point, X * W, Y * H, Op(C, Power), Op(C, 0), Reduced ? 7 : 14);
    };
    const auto Stroke = [&](FSurface& Target, FVector P, FVector Q, float Radius, FLinearColor C, float Power) {
        const auto D = (Q - P).GetSafeNormal();
        const auto B = (D.Cross(Look)).GetSafeNormal() * (Pix * Radius);
        Target.Quad(P + B, P - B, Q - B, Q + B, Op(C, Power), Op(C, Power));
    };
    const float Cx = Advanced ? 127.5f : 126.7f;
    const FVector Foot = FTamerExit::At(Head, Up, Size, Mirror, Advanced).Threshold;
    const FVector Z = FVector::ForwardVector * Pix;
    if (!Advanced)
    {
        // Blackout over the two red paper shells. Caps and tassels stay visible.
        const float Dark = Pulse(.002f, .065f, .47f, .766f);
        for (int32 Side : {-1, 1})
        {
            const auto Lamp = At(Cx + Side * 77.55f, 158);
            Ink.Disc(Lamp, X * 19, Y * 15.8, Op(Pit, .93f * Dark), Op(Wine, .84f * Dark), 18);
            Glow(Lamp, 28, 18, Fire, Pulse(.62f, .702f, .72f, .8f) * .50f);
        }
        // Each painted leaf narrows toward its hinge, carrying the brass pull.
        const float Open = 1 - FMath::Cos(1.45f * Pulse(.046f, .255f, .46f, .754f));
        const float Half = 41.f, H = 75.5f;
        const float Gap = Half * Open;
        const FVector Base = At(Cx, 216.3f);
        if (Open > .001f)
        {
            Ink.Quad(Base - X * Gap + Y * H, Base + X * Gap + Y * H, Base + X * Gap, Base - X * Gap, Op(Pit, 1),
                     Op(FLinearColor(.008f, .024f, .029f), 1));
            for (int32 Side : {-1, 1})
            {
                const FVector Outer = Base + X * (Side * Half), Inside = Base + X * (Side * Gap);
                const float W = Half - Gap;
                const float Mid = Cx + (Side > 0 ? 6.f : -Half);
                const auto Leaf = Plate.Part(Mid, 141, Half - 6, 75);
                const FVector FootLeaf = Base + X * (Side * (Half + Gap) * .5f) - Look * .70;
                Art.Plate(FootLeaf, X * W, Y * H, Leaf, (Hue * (1 - .49f * Open)).CopyWithNewOpacity(Hue.A));
                Stroke(Ink, Inside - Look, Inside + Y * H - Look, 1.45f, Pit, Open);
                Stroke(Light, Inside + Y * 3 - Look, Inside + Y * (H - 3) - Look, .56f, Mint, .57f * Open);
                Glow(Inside + Y * 27 - Look, 8, 32, Mint, .17f * Open);
                Glow(Outer + Y * 2, 18, 5, Mint, .15f * Open);
            }
            Glow(Base + Y * 1.5f, 54, 5, Mint, .42f * Open);
        }
        // Curling black mist spills over the threshold, edged in cool spirit light.
        const float Smoke = Pulse(.085f, .226f, .49f, .786f);
        const auto Coal = FLinearColor(.005f, .004f, .011f);
        for (int32 Sign : {-1, 1})
        {
            for (int32 J = 0; J < (Reduced ? 4 : 8); ++J)
            {
                const float L = FMath::Clamp((A - .069f - .042f * J) / .44f, 0.f, 1.f);
                const float K = FMath::Sin(PI * L) * Smoke;
                if (K < .004f)
                    continue;
                const float Drift = 1 - FMath::Square(1 - L);
                const float Wave = FMath::Sin(8 * L + J * 2.35f + Sign * .66f);
                const float U = Cx + Sign * (3 + (110 - 8 * J) * Drift + 8 * Wave * L);
                const float V = 216 + 32 * Drift - (36 + 14 * (J % 3)) * L * L + 10 * Wave;
                const FVector P = At(U, V) - Look * 1.3;
                const float R = (11 + 13 * L + 5 * (J % 2)) * (.6f + .4f * K);
                Ink.Disc(P, X * (R * 1.65f), Y * (R * 1.3f), Op(Coal, .9f * K), Op(Coal, 0), 12);
                Ink.Disc(P, X * R, Y * (R * .92f), Op(Pit, .99f * K), Op(Coal, .56f * K), 12);
                Glow(P + Y * (R * .54f), R * .9f, 6, Mint, .20f * K);
                const auto Ember = P + Y * (R * .68f + 21 * L * L) + X * (Sign * Wave * 7);
                Glow(Ember, 5, 8, Mint, .25f * K);
                Glow(Ember, 1.32f, 3.5f, Mint, .91f * K);
            }
            // A taper follows an expanding spiral rather than a row of billboards.
            const int32 N = Reduced ? 12 : 25;
            const float L = S(.075f, .59f);
            for (int32 I = 0; I <= N && Smoke > .001f; ++I)
            {
                const float U = float(I) / N, F = L * U;
                const float Angle = F * 8.f + A * 3.f;
                const float V = 221 + 23 * F - 33 * F * F + (11 + 10 * F) * FMath::Sin(Angle) * F;
                const auto P = At(Cx + Sign * (105 * F + 16 * F * FMath::Cos(Angle)), V) - Look * 1.65;
                const float Width = (1 - U) * 13 + 1;
                const int32 K = Ink.Add(P - Y * Width, Op(Pit, .08f * Smoke));
                Ink.Add(P, Op(Coal, .94f * Smoke * (1 - U * U)));
                Ink.Add(P + Y * Width, Op(FLinearColor(.05f, .25f, .24f), .38f * Smoke * (1 - U)));
                if (I)
                    for (int32 M = K; M < K + 2; ++M)
                    {
                        Ink.Face(M - 3, M - 2, M);
                        Ink.Face(M, M - 2, M + 1);
                    }
            }
        }
        Floor.Disc(Foot + FVector::UpVector * .5, X * (95 * Smoke), Z * (54 * Smoke), Op(Pit, .95f * Smoke), Op(Pit, 0), 20);
        return;
    }

    // Chain tension travels toward the eye, then rebounds in a damped wave.
    const float Snap = Pulse(0, .062f, .17f, .405f);
    for (int32 Side : {-1, 1})
    {
        FVector Prev = At(Cx + Side * 65, 41);
        for (int32 J = 1; J <= 12 && Snap > .001f; ++J)
        {
            const float F = J / 12.f;
            const float Tremor = FMath::Sin(PI * F) * (4.6f * FMath::Sin(A * 73 + F * 5) * Snap);
            const auto P = At(Cx + Side * (65 - 37 * F), 41 + 6 * F + 20 * F * (1 - F) + Tremor);
            Stroke(Ink, Prev, P, 2.05f, Pit, Snap);
            Stroke(Light, Prev, P, .82f, J % 2 ? Blood : Pearl, .90f * Snap);
            if (J % 2 == 0)
                Glow(P, 6, 6, Fire, .54f * Snap);
            Prev = P;
        }
    }

    FGhostTamerPaint{Ink, Light, X, Y, Reduced, Advanced}.DrawRift(Floor, Foot, At(Cx, 245) - Look * 3, A, Hue.A);
}
}
