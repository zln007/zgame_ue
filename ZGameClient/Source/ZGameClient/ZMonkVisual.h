#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Build the cap and its honeycomb only once. All coordinates are relative to the body centre.
struct FWardDome
{
    static constexpr double Radius = 39, Floor = -31, Rise = 78, Crown = Floor + Rise;
    static constexpr double R = 6.6, H = R * .866025403784;
    static constexpr float Period = 1.25f;
    static constexpr int32 Steps = 32;
    FVector2D Rim[Steps + 1];
    struct FEdge { FVector2D A, B, Normal, Phase; };
    struct FCell { FVector2D Center, Phase; float Opacity; };
    TArray<FEdge> Edges;
    TArray<FCell> Cells;

    // Delay the shoulders slightly behind the crown. Cache the phase so the whole mesh
    // needs only one sine/cosine pair per frame and never moves relative to the shell.
    static FVector2D PhaseAt(FVector2D Point)
    {
        const double Lag = .18 * (1 - Point.Y / Crown) + .08 * FMath::Abs(Point.X) / Radius;
        return {FMath::Cos(2 * UE_DOUBLE_PI * Lag), FMath::Sin(2 * UE_DOUBLE_PI * Lag)};
    }

    static float Breath(FVector2D Clock, FVector2D Phase)
    {
        return FMath::Clamp(float(.5 - .5 * FVector2D::DotProduct(Clock, Phase)), 0.f, 1.f);
    }

    static bool Inside(const FVector2D& P)
    {
        return FMath::Pow(FMath::Abs(P.X) / Radius, 2.5) + FMath::Pow((P.Y - Floor) / Rise, 2.5) <= 1.;
    }

    FWardDome()
    {
        for (int32 I = 0; I <= Steps; ++I)
        {
            const double Angle = UE_DOUBLE_PI * I / Steps;
            const double C = FMath::Cos(Angle);
            Rim[I] = {Radius * FMath::Sign(C) * FMath::Pow(FMath::Abs(C), .8),
                      Floor + Rise * FMath::Pow(FMath::Max(0., FMath::Sin(Angle)), .8)};
        }
        // Each cell owns only its three upper edges. Clip the last segment against the curved rim.
        const FVector2D Corners[] = {{R, 0}, {R * .5, H}, {-R * .5, H}, {-R, 0}};
        for (int32 Col = -4; Col <= 4; ++Col)
            for (int32 Row = 0; Row < 5; ++Row)
            {
                const FVector2D Center(Col * R * 1.5, (Row * 2 + FMath::Abs(Col) % 2) * H);
                // Only tint complete cells. Leave the band across the eyes clear.
                const double Outer = FMath::Abs(Center.X);
                if (Center.Y >= 2 * H && Inside({Outer + R, Center.Y}) && Inside({Outer + R * .5, Center.Y + H}))
                {
                    const float Weight = FMath::SmoothStep(10.f, 35.f, float(Center.Y + .45 * Outer));
                    Cells.Add({Center, PhaseAt(Center), Weight});
                }
                for (int32 I = 0; I < 3; ++I)
                {
                    auto A = Center + Corners[I], B = Center + Corners[I + 1];
                    if (!Inside(A))
                        Swap(A, B);
                    if (!Inside(A))
                        continue;
                    if (!Inside(B))
                    {
                        auto In = A, Out = B;
                        for (int32 K = 0; K < 10; ++K)
                        {
                            const auto Mid = (In + Out) * .5;
                            (Inside(Mid) ? In : Out) = Mid;
                        }
                        B = In;
                    }
                    const auto D = (B - A).GetSafeNormal();
                    Edges.Add({A, B, FVector2D(-D.Y, D.X) * .66, PhaseAt((A + B) * .5)});
                }
            }
    }
};

// Logical sprite coordinates in the same layers as the holy bolt. No new atlas pages.
struct FMonkPaint
{
    static constexpr int32 HealMs = 640;
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;

    void Star(FVector P, double W, double H, FLinearColor C) const
    {
        Ink.Quad(P - X * W, P + Y * H, P + X * W, P - Y * H, C, C);
    }

    void Ring(FVector P, double W, double H, FLinearColor C) const
    {
        FVector A = X * W;
        for (int32 I = 1; I <= 24; ++I)
        {
            const double Angle = I * UE_DOUBLE_PI / 12;
            const FVector B = X * (W * FMath::Cos(Angle)) + Y * (H * FMath::Sin(Angle));
            Ink.Quad(P + A, P + B, P + B * .91, P + A * .91, C, C);
            A = B;
        }
    }

    void Plus(FVector P, float Radius, float Alpha) const
    {
        if (Alpha <= 0)
            return;
        const FVector H = X * Radius, V = Y * Radius;
        Glow.Disc(P, H * 1.7, V * 1.7, FLinearColor(.025, 1, .19, Alpha * .56f), FLinearColor::Transparent);
        auto Cross = [&](double Arm, double Half, FLinearColor Bottom, FLinearColor Top)
        {
            const FVector A = V * Arm, B = H * Half, C = H * Arm, D = V * Half;
            Ink.Quad(P - B - A, P + B - A, P + B + A, P - B + A, Bottom, Top);
            for (int32 Side : {-1, 1})
                Ink.Quad(P + B * Side - D, P + C * Side - D, P + C * Side + D, P + B * Side + D, Bottom, Top);
        };
        const FLinearColor Edge(.003, .15, .056, Alpha);
        Cross(1.12, .47, Edge, Edge);
        Cross(.96, .31, FLinearColor(.01, .86, .12, Alpha), FLinearColor(.32, 1, .46, Alpha));
    }

    void Heal(FVector P, float T) const
    {
        const float A = FMath::Min(1.f, (1 - T) / .62f);
        const FLinearColor Green(.1, 1, .31, A);
        const float Size = 1.07f - .52f * FMath::Square(1 - T);
        const FMonkPaint Ground{Ink, Glow, X, FVector::ForwardVector * X.Size()};
        Ground.Ring(P, 23 * Size, 23 * Size, Green);
        // The central cross follows Cocos' rise and swell. Two smaller crosses trail at the shoulders.
        auto Rise = [&](float Delay, float Side, float Start, float Travel, float Radius)
        {
            if (T < Delay)
                return;
            const float U = (T - Delay) / (1 - Delay);
            const float Fade = FMath::Min(1.f, (1 - U) / .42f);
            const float Pop = .6f + .45f * FMath::Sin(PI * U);
            Plus(P + X * (Side * (18 + 6 * U)) + Y * (Start + Travel * U), Radius * Pop, Fade);
        };
        Rise(0, 0, 12, 57, 8.3f);
        Rise(.10f, -1, 24, 56, 5.7f);
        Rise(.24f, 1, 16, 53, 5.2f);
        Star(P - X * (8 + T * 16) + Y * (5 + 25 * T), 1.8, 3.2, Green);
        Star(P + X * (9 + T * 13) + Y * (13 + 50 * T), 1.6, 3, Green);
    }

    void Ward(FVector P, float Strength, float Time) const
    {
        static const FWardDome Dome;
        const double Angle = 2 * UE_DOUBLE_PI * FMath::Frac(Time / Dome.Period);
        const FVector2D Clock(FMath::Cos(Angle), FMath::Sin(Angle));
        const float Pulse = .5f - .5f * Clock.X;
        const float Power = .68f + .2f * Strength + .12f * Pulse;
        const FVector Base = P + Y * Dome.Floor;
        auto Offset = [&](FVector2D V) { return X * V.X + Y * V.Y; };
        const FLinearColor Indigo(.024, .034, .42), Blue(.065, .105, .97), Ice(.37, .78, 1);
        auto TileColor = [&](FVector2D V, float Light)
        {
            const float Left = .5f - .5f * V.X / Dome.Radius;
            const float Height = FMath::SmoothStep(0.f, 24.f, float(V.Y));
            const float Border = FMath::Clamp(float((V.Size() - 15) / 23), 0.f, 1.f);
            const auto Tint = FMath::Lerp(Blue, Ice, Left);
            const float Alpha = Power * Height * (.23f + .68f * Border) * (.35f + .75f * Light);
            return FMath::Lerp(Tint, FLinearColor(.77f, .96f, 1.f), .68f * Light).CopyWithNewOpacity(Alpha);
        };
        // Transparent centre, a stronger sapphire edge and a fine icy highlight over the crown.
        const int32 Center = Ink.Add(Base, Blue.CopyWithNewOpacity(.03f));
        int32 Previous = Ink.Add(P + Offset(Dome.Rim[0]), Indigo.CopyWithNewOpacity(.15f * Power));
        for (int32 I = 1; I <= Dome.Steps; ++I)
        {
            const FVector A = Offset(Dome.Rim[I - 1]) - Y * Dome.Floor;
            const FVector B = Offset(Dome.Rim[I]) - Y * Dome.Floor;
            const float T = float(I) / Dome.Steps;
            const float Light = FMath::Square(FMath::Max(0.f, 1 - FMath::Abs(T - .66f) * 3.4f));
            const auto Tint = FMath::Lerp(Blue, Ice, T);
            const float Cap = FMath::SmoothStep(0.f, 35.f, float(Dome.Rim[I].Y));
            const int32 Next = Ink.Add(Base + B, Indigo.CopyWithNewOpacity((.15f + .22f * Cap) * Power));
            Ink.Face(Center, Previous, Next);
            Previous = Next;
            const auto Rim = Indigo.CopyWithNewOpacity(.75f * Power);
            const auto Core = FMath::Lerp(Tint, FLinearColor::White, .28f + .65f * Light).CopyWithNewOpacity(Power);
            Ink.Quad(Base + A * .95, Base + B * .95, Base + B * 1.028, Base + A * 1.028, Rim, Tint.CopyWithNewOpacity(.85f * Power));
            Ink.Quad(Base + A * .982, Base + B * .982, Base + B * 1.009, Base + A * 1.009, Core, Core);
        }
        // A soft blue fill peaks inside each hexagon as its edges brighten.
        const FVector DX = X * Dome.R, DY = Y * Dome.H;
        for (const auto& Cell : Dome.Cells)
        {
            const float Light = FMath::Square(Dome.Breath(Clock, Cell.Phase));
            const FVector C = P + Offset(Cell.Center);
            const auto Tint = FMath::Lerp(Blue, Ice, Light).CopyWithNewOpacity(.30f * Light * Cell.Opacity * Power);
            Ink.Quad(C - DX, C - DX * .5 + DY, C + DX * .5 + DY, C + DX, Tint, Tint);
            Ink.Quad(C + DX, C + DX * .5 - DY, C - DX * .5 - DY, C - DX, Tint, Tint);
        }
        for (const auto& Edge : Dome.Edges)
        {
            const FVector A = P + Offset(Edge.A), B = P + Offset(Edge.B), N = Offset(Edge.Normal);
            const float Light = Dome.Breath(Clock, Edge.Phase);
            const auto CA = TileColor(Edge.A, Light), CB = TileColor(Edge.B, Light);
            // A thin indigo underside keeps the pale cells legible against sand.
            const FVector Shade = Y * .8;
            Ink.Quad(A - N - Shade, A + N - Shade, B + N - Shade, B - N - Shade,
                     Indigo.CopyWithNewOpacity(.82f * CA.A), Indigo.CopyWithNewOpacity(.82f * CB.A));
            Ink.Quad(A - N, A + N, B + N, B - N, CA, CB);
        }
        Ring(Base, Dome.Radius, 6, FLinearColor(.18, .38, 1, .55f * Power));
        Star(P + Offset(Dome.Rim[22]), 3.2, 5.2, FLinearColor(.8, .94, 1, Power));
        Star(P + Offset(Dome.Rim[9]), 1.9, 3.6, FLinearColor(.51, .74, 1, .82f * Power));
    }

    void Smite(FVector P, int32 Age) const
    {
        const float Seal = 1 - Age / 480.f;
        // The seal lies on the tile. A camera-facing ellipse would sink halfway below the floor.
        const FMonkPaint Ground{Ink, Glow, X, FVector::ForwardVector};
        Ground.Ring(P, 43, 43, FLinearColor(1, .76, .15, Seal));
        Ground.Ring(P, 33, 33, FLinearColor(1, .58, .08, Seal));
        if (Age >= 340)
            return;
        const float A = 1 - FMath::Square(Age / 340.f);
        const FLinearColor Gold(1, .48, .04, A), Core(1, .93, .65, A);
        const FVector Top = P + Y * (124 - 16 * A);
        Glow.Quad(P - X * 29, P + X * 29, Top + X * 18, Top - X * 18, Gold, FLinearColor::Transparent);
        Ink.Quad(P - X * 12, P + X * 12, Top + X * 4, Top - X * 4, Core, FLinearColor::Transparent);
        const FVector Flash = P + Y * 27;
        Star(Flash, 22, 6, Gold);
        Star(Flash, 8, 26, Gold);
        Star(Flash, 15, 3, Core);
        Star(Flash, 4, 21, Core);
        for (int32 I = 0; I < 5; ++I)
            Star(P + X * ((I % 2 ? -1 : 1) * (14 + 4 * I)) + Y * (7 + I * 10 + 18 * (1 - A)), 2, 6, Core);
    }
};
}
