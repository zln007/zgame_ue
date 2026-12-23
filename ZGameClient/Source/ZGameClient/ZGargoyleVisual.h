#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
struct FGargoylePaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    int32 Now;

    void Ring(FVector P, FVector A, FVector B, float Width, FLinearColor Tint) const
    {
        FVector Prev = A;
        for (int32 I = 1; I <= 24; ++I)
        {
            const float T = I * (2 * PI / 24);
            const FVector Next = A * FMath::Cos(T) + B * FMath::Sin(T);
            Ink.Quad(P + Prev, P + Next, P + Next * (1 - Width), P + Prev * (1 - Width), Tint, Tint);
            Prev = Next;
        }
    }

    // A second atlas region for the statue shares the original registration and alpha.
    // Shade it once at load time so every petrified unit uses the same stable carved details.
    static void Carve(FColor* Pixels, int32 Stride, int32 W, int32 H, bool Obsidian)
    {
        const FColor Limestone[] = {{34,32,31}, {65,61,56}, {96,90,80}, {128,120,105},
            {158,149,130}, {188,178,156}, {218,208,185}, {243,234,209}};
        const FColor Slate[] = {{24,25,28}, {54,55,59}, {76,77,80}, {96,97,100},
            {115,117,119}, {132,135,137}, {154,157,158}, {178,180,179}};
        const auto* Ramp = Obsidian ? Slate : Limestone;
        for (int32 J = 0; J < H; ++J)
            for (int32 I = 0; I < W; ++I)
            {
                auto& C = Pixels[J*Stride + I];
                if (!C.A)
                    continue;
                // Set the eyes and emissive veins into the stone as recessed cuts.
                const int32 Chroma = FMath::Max3(C.R,C.G,C.B) - FMath::Min3(C.R,C.G,C.B);
                const float L = (C.R + 2*C.G + C.B) * .25f;
                const int32 X = I * 131 / W, Y = J * 121 / H;
                const uint32 Face = uint32((X + Y/2)/10) * 2654435761u ^ uint32((Y + (131-X)/3)/8) * 2246822519u;
                const float Plane = int32((Face >> 26) % 3) - 1;
                const float Level = (L - (Obsidian ? 18 : 27)) / (Obsidian ? 16.f : 21.f) +
                    Plane * .58f + (60 - Y) * .009f;
                int32 Band = FMath::Clamp(FMath::RoundToInt(Level), 0, 7);
                if (Chroma > (Obsidian ? 55 : 68))
                    Band = L > 174 ? 3 : 1;
                // Broken sun-facing bevel inside the silhouette. Keep the outer ink contour.
                if (Band > 1 && J >= 3 && Pixels[(J-3)*Stride+I].A < 64)
                    Band = 6;
                const uint8 Alpha = C.A;
                C = Ramp[Band];
                C.A = Alpha;
            }

        // Each fissure has a dark lip and a narrow light-facing chipped edge.
        auto Cut = [&](FVector2D A, FVector2D B, double Radius)
        {
            const auto D = B - A;
            const double Length2 = D.SizeSquared();
            auto Distance = [&](FVector2D P)
            {
                const double T = FMath::Clamp(((P-A) | D) / Length2, 0., 1.);
                return (P - (A + D*T)).SizeSquared();
            };
            for (int32 J = 0; J < H; ++J)
                for (int32 I = 0; I < W; ++I)
                {
                    auto& C = Pixels[J*Stride + I];
                    if (C.A < 220)
                        continue;
                    const FVector2D P((I+.5)*131/W, (J+.5)*121/H);
                    const bool Deep = Distance(P) < Radius*Radius;
                    if (Deep || (C.R > Ramp[1].R && Distance(P - FVector2D(1,1.25)) < Radius*Radius))
                    {
                        const uint8 Alpha = C.A;
                        C = Ramp[Deep ? 0 : 6];
                        C.A = Alpha;
                    }
                }
        };
        Cut({30,9},{26,27},1.2);
        Cut({26,27},{32,32},1);
        Cut({32,32},{22,48},.82);
        Cut({26,27},{16,30},.67);
        Cut({53,43},{47,55},1.15);
        Cut({47,55},{53,60},1);
        Cut({53,60},{47,72},.8);
        Cut({47,55},{39,53},.65);
        Cut({81,34},{78,42},.95);
        Cut({78,42},{83,47},.8);
        Cut({83,47},{79,52},.65);
        Cut({112,28},{109,39},.85);
        Cut({109,39},{117,46},.75);
        Cut({109,39},{104,42},.65);
        Cut({78,80},{68,87},1);
        Cut({68,87},{70,94},.87);
        Cut({70,94},{61,101},.7);
    }

    float Ground(const FSoldier& U) const
    {
        if (U.StoneStart < 0)
            return 0;
        const float Drop = FMath::Clamp((Now - U.StoneStart * BattleTime::Ms) / 240.f, 0.f, 1.f);
        return Drop * Drop * (1 - FMath::SmoothStep(0.f, 300.f, float(Now - U.StoneUntil * BattleTime::Ms)));
    }

    void Stone(FVector P, float Size, const FSoldier& U) const
    {
        const int32 Age = Now - U.StoneStart * BattleTime::Ms;
        const int32 Rise = Now - U.StoneUntil * BattleTime::Ms;
        const float T = (Rise >= 0 ? Rise : Age - 220) / 390.f;
        const FVector A = X * Size, B = Y * Size;
        if (T >= 0 && T < 1)
        {
            Ring(P, A * (12 + 31*T), B * (4 + 9*T), .11f, {.83f,.79f,.68f,.86f*(1-T)});
            for (int32 I = 0; I < 10; ++I)
            {
                const float Angle = I * 2.4f;
                const FVector Q = P + A * (FMath::Cos(Angle)*(13 + 26*T)) +
                    B * (3 + 4*T*(1-T)*(9 + I%4*4) + 4*FMath::Sin(Angle));
                const float R = (2 + I%3)*(1-T);
                Ink.Quad(Q+B*R, Q+A*R, Q-B*R, Q-A*R, {.68f,.72f,.78f}, {.12f,.15f,.19f});
            }
        }
        if (Rise >= 0 || Age < 240)
            return;
        const float Pulse = FMath::Frac(Age / 1000.f);
        const float Light = .23f + .47f*FMath::Square(1-Pulse);
        const float Heal = (Now - U.HealEffectAt * BattleTime::Ms) / 650.f;
        if (U.HealEffectAt >= 0 && Heal >= 0 && Heal < 1)
            for (int32 Side : {-1,1})
            {
                const FVector Q = P + A*(31*Side) + B*(14 + Heal*25);
                const float Fade = 1 - Heal*Heal;
                Glow.Disc(Q, A*9, B*9, {.08f,.94f,.34f,.65f*Fade}, FLinearColor::Transparent);
                const FLinearColor Jade(.42f,1,.65f,Fade);
                auto Bar = [&](FVector L, FVector R)
                {
                    Ink.Quad(Q-L+R,Q+L+R,Q+L-R,Q-L-R,Jade,Jade);
                };
                Bar(A*5,B*1.6);
                Bar(A*1.6,B*5);
            }
        Glow.Disc(P+B*4, A*34, B*12, {.12f,1,.52f,Light}, FLinearColor::Transparent);
        Ring(P+B*3, A*28, B*8, .085f, {.27f,1,.62f,Light});
        for (int32 I = 0; I < 6; ++I)
        {
            const float V = FMath::Frac(Pulse + I/6.f);
            const FVector Q = P + A * ((I%2 ? -1 : 1)*(15 + I*2 + 3*FMath::Sin(6*V))) + B * (4 + V*39);
            const float R = 2*FMath::Sin(PI*V);
            Ink.Quad(Q+B*R*2, Q+A*R, Q-B*R*2, Q-A*R, {.87f,1,.86f}, {.08f,.85f,.44f});
        }
    }

    void Wave(FVector Mouth, FVector Target, const FImpact& E, float Size) const
    {
        const float T = float(Now - E.LaunchMs()) / E.FlightMs();
        if (T < 0 || T >= 2)
            return;
        const bool Dark = E.SourceForm == EUnitForm::Advanced;
        const FLinearColor Tint = Dark ? FLinearColor(.77f,.32f,1) : FLinearColor(.26f,.85f,1);
        const FVector Axis = (Target - Mouth).GetSafeNormal();
        const FVector Across = Y * Axis.Dot(X) - X * Axis.Dot(Y);
        for (int32 I = 0; I < 3; ++I)
        {
            const float V = T - .16f*I;
            if (V < 0 || V > 1)
                continue;
            const FVector P = FMath::Lerp(Mouth, Target, V);
            const float R = (7 + 12*V)*Size;
            Ring(P, Axis*(R*.45), Across*R, .18f, Tint.CopyWithNewOpacity(1-.22f*I));
            Glow.Disc(P, Axis*R, Across*R, Tint.CopyWithNewOpacity(.36f), FLinearColor::Transparent);
        }
        if (T >= 1)
        {
            const float R = (12 + 19*(T-1))*Size;
            Ring(Target, X*R, Y*R, .12f, Tint.CopyWithNewOpacity(2-T));
        }
    }
};
}
