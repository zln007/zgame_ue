#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Coordinates follow the two 256 px sprites. Keep the light on the opaque
// standee so foreground soldiers occlude it, including in tactical view.
inline void DrawGoldOreLight(FSurface& Light, FVector Head, FVector Up, float Width,
                             bool Mirror, bool Rich, int32 Cell, float Time, float Alpha, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const double Pixel = Width / 256.;
    const FVector DX = FVector::RightVector * (Mirror ? -Pixel : Pixel), DY = Up * Pixel;
    const auto At = [&](double X, double Y) { return Head + DX * (X - 128.) - DY * Y; };
    // Four seconds on the simulation clock. Adjacent mines do not pulse in sync.
    const float Seed = FMath::Frac(Cell * .381966f);
    const float Phase = FMath::Frac(Time * .25f + Seed);
    const float S = 4.f * Phase;
    const float Warmth = .5f - .5f * FMath::Cos(4.f * PI * Phase);
    const auto Amber = [Alpha](float A) { return FLinearColor(1.f, .42f, .042f, A * Alpha); };
    const auto Hot = [Alpha](float A) { return FLinearColor(1.f, .92f, .56f, A * Alpha); };
    const auto Halo = [&](FVector P, double W, double H, float Energy)
    {
        Light.Disc(P, DX * W, DY * H, Amber(Energy), Amber(0), Mobile ? 8 : 12);
    };
    Halo(At(128, 219), 103, 40, (.055f + .093f * Warmth) * (Rich ? 1.45f : 1.f));
    Halo(Rich ? At(104, 83) : At(118, 94), Rich ? 98 : 68, 76, .026f + .056f * Warmth);

    // A small four-point glint with an ivory core and a soft, amber falloff.
    const auto Glint = [&](float Start, float Span, int32 X, int32 Y, float Radius)
    {
        const float T = (S - Start) / Span;
        if (T <= 0.f || T >= 1.f)
            return;
        const float Pulse = FMath::SmoothStep(0.f,.37f,T) * (1.f-FMath::SmoothStep(.37f,1.f,T));
        const FVector P = At(X, Y);
        const double R = Radius * Pulse;
        Halo(P, R * 1.42, R * 1.35, .54f * Pulse);
        const double Angle = (T - .4f) * .46;
        const FVector A = (DY * FMath::Cos(Angle) + DX * FMath::Sin(Angle)) * R;
        const FVector B = (DX * FMath::Cos(Angle) - DY * FMath::Sin(Angle)) * R;
        const auto Core = Hot(.98f * Pulse);
        Light.Quad(P+A, P+B*.135, P-A, P-B*.135, Core, Core);
        Light.Quad(P+B*.80, P+A*.127, P-B*.80, P-A*.127, Core, Core);
        Light.Quad(P+A*.26, P+B*.26, P-A*.26, P-B*.26, Core, Core);
    };
    if (!Rich)
    {
        Glint(.29f,.76f, 87,39, 23);
        Glint(1.68f,.62f, 201,150, 17);
        Glint(2.92f,.69f, 48,111, 19);
    }
    else
    {
        // The moving highlights stay inside the crown and its front bevel.
        const auto Sweep = [&](float Start, FVector A, FVector B, FVector C, FVector D, float Power)
        {
            const float T = (S - Start) / .98f;
            if (T <= 0.f || T >= 1.f)
                return;
            const float Cursor = T * 1.52f - .18f;
            const auto Band = [&](float L, float R, float Low, float High)
            {
                const float Left = FMath::Max(0.f,L), RightEdge = FMath::Min(1.f,R);
                if (RightEdge <= Left)
                    return;
                const auto Value = [&](float U){return Hot(Power * FMath::Lerp(Low,High,(U-L)/(R-L)));};
                Light.Quad(FMath::Lerp(A,B,Left), FMath::Lerp(C,D,Left),
                           FMath::Lerp(C,D,RightEdge), FMath::Lerp(A,B,RightEdge),
                           Value(Left), Value(RightEdge));
            };
            Band(Cursor-.19f,Cursor,0,.50f);
            Band(Cursor,Cursor+.12f,.50f,0);
            Band(Cursor-.28f,Cursor-.24f,.13f,.13f);
        };
        Sweep(.54f, At(87,22),At(195,55),At(48,59),At(126,88), 1.f);
        Sweep(.64f, At(48,60),At(126,89),At(45,83),At(137,128), .62f);
        Glint(.10f,.58f, 66,170, 17);
        Glint(.57f,.70f, 82,28, 25);
        Glint(1.01f,.86f, 190,56, 31);
        Glint(2.20f,.75f, 210,165, 20);
        Glint(3.08f,.82f, 123,91, 24);
        Glint(3.39f,.48f, 48,63, 13);
    }

    // Tiny drifting flecks only at the shoulders, clear of the income label.
    const int32 Count = (Rich ? 4 : 2) - (Mobile ? 1 : 0);
    for (int32 J = 0; J < Count; ++J)
    {
        const float Life = FMath::Frac(2.f * Phase + J * .273f);
        const float Fade = FMath::Square(FMath::Sin(PI * Life));
        const float X = (J==0 ? 36.f : J==1 ? 208.f : J==2 ? 162.f : 58.f);
        const float Y = (J==0 ? 119.f : J==1 ? 109.f : J==2 ? 62.f : 65.f);
        const float Shift = (J%2 ? 1.f : -1.f) * (9.f * Life + 4.f * FMath::Sin(6.283185f * Life));
        const FVector P = At(X + Shift, Y - (J<2 ? 80 : 67) * Life);
        const double D = (J==1 || J==3 ? 2.3 : 3.1) * FMath::Sqrt(Fade);
        if (!Mobile)
            Halo(P, D*3.2, D*3.2, .27f*Fade);
        Light.Quad(P+DY*(D*1.35),P+DX*D,P-DY*(D*1.35),P-DX*D,Hot(Fade),Amber(Fade));
    }
}
}
