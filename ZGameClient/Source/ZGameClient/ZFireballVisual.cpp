#include "ZFireballVisual.h"

namespace ZGame
{
namespace FirePaint
{
const FLinearColor Red(.57f, .012f, .003f), Orange(1, .145f, .007f), Gold(1, .58f, .035f), Hot(1, .97f, .64f);
const FLinearColor Clear = FLinearColor::Transparent;

float Ramp(float T) { return FMath::Clamp(T, 0.f, 1.f); }
float Ease(float T) { return 1 - FMath::Cube(1 - Ramp(T)); }

void Fleck(FSurface& Layer, FVector P, FVector A, FVector B, FLinearColor C)
{
    Layer.Quad(P - A, P + B, P + A, P - B, C, C);
}
}

void FFireballPaint::Ember(FVector P, FVector Axis, FVector Cross, float Alpha, bool Hot) const
{
    using namespace FirePaint;
    Fleck(Ink, P, Axis * 1.1, Cross * 1.32, Red.CopyWithNewOpacity(Alpha));
    Fleck(Ink, P + Axis * .23, Axis * .74, Cross * .73, (Hot ? FirePaint::Hot : Gold).CopyWithNewOpacity(Alpha));
    if (Hot && !Mobile)
        Glow.Disc(P, Axis * 1.6, Cross * 3.5, Orange.CopyWithNewOpacity(.46f * Alpha), Clear, 6);
}

// A swept, curling tongue with a narrow gold fold and a sharp, freely moving tip.
void FFireballPaint::Flame(FVector P, FVector Axis, FVector Width, float Phase, float Alpha) const
{
    using namespace FirePaint;
    const int32 Steps = Mobile ? 5 : 8;
    FVector L = P - Width, R = P + Width, M = P;
    for (int32 I = 1; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        const FVector Center = P + Axis * T + Width * (T * (.72f * FMath::Sin(Phase - 7 * T) + .4f * T));
        const FVector Side = Width * ((1 - T) * (1 + .21f * FMath::Sin(Phase + T * 9)));
        const auto Edge = FMath::Lerp(Orange, Red, .45f + .55f * T).CopyWithNewOpacity(Alpha);
        const auto Wick = FMath::Lerp(Gold, Orange, T * T).CopyWithNewOpacity(Alpha);
        Ink.Quad(L, Center - Side, Center, M, Edge, Wick);
        Ink.Quad(M, Center, Center + Side, R, Wick, Edge);
        L = Center - Side;
        R = Center + Side;
        M = Center;
    }
}

void FFireballPaint::Charge(FVector Staff, float T) const
{
    using namespace FirePaint;
    const float R = 2 + 7 * T;
    Glow.Disc(Staff, X * R * 2.8, Y * R * 2.8, Orange.CopyWithNewOpacity(T), Clear);
    Ink.Disc(Staff, X * R, Y * R, Hot, Orange.CopyWithNewOpacity(T), 10);
    for (int32 I = 0; I < 4; ++I)
    {
        const float A = 5 * T + I * .5f * PI;
        const FVector D = X * FMath::Cos(A) + Y * FMath::Sin(A);
        const FVector N = Y * FMath::Cos(A) - X * FMath::Sin(A);
        Ember(Staff + D * (22 - 16 * T), -D * 3, N * 1.25, Ramp(T * 4), I % 2 == 0);
    }
}

void FFireballPaint::Draw(const FFireballShot& Shot, int32 NowMs, FVector Staff, FVector Cell, float FloorRatio) const
{
    using namespace FirePaint;
    const int32 Ms = NowMs - Shot.Launch * BattleTime::Ms;
    const int32 ImpactAge = NowMs - Shot.Contact * BattleTime::Ms;
    if (Ms < 0 || ImpactAge >= Shot.BurstMs)
        return;
    const int32 Seed = int32(uint32(Shot.Owner.Serial) * 9929u ^ uint32(Shot.TargetCell) * 31337u ^ uint32(Shot.Launch));
    const float Elapsed = Ms * .001f;
    const float Flight = (Shot.Contact - Shot.Launch) * BattleTime::Seconds;
    const FVector Delta = Cell - Staff;
    const float Size = X.Size();
    const double DX = Delta.Dot(X) / Size, DY = Delta.Dot(Y) / Size;
    const double Length = FMath::Max(1., FMath::Sqrt(DX * DX + DY * DY));
    const FVector D = Length > 1 ? (X * DX + Y * DY) / Length : X;
    const FVector N = Length > 1 ? (Y * DX - X * DY) / Length : Y;

    // Emission positions stay on the path after the head has landed. Only the sparks coast on.
    if (ImpactAge < 240)
    {
        FRandomStream Rng(Seed);
        const int32 Count = Mobile ? 22 : 38;
        for (int32 I = 0; I < Count; ++I)
        {
            const float Born = Flight * (I + Rng.FRand()) / Count;
            const float Age = Elapsed - Born, T = Age / Rng.FRandRange(.115f, .235f);
            const float Drift = Rng.FRandRange(9.f, 21.f), Span = Rng.FRandRange(3.5f, 8.5f);
            if (T < 0 || T >= 1)
                continue;
            const float Side = I % 2 ? -1.f : 1.f;
            const auto P = Staff + Delta * (Born / Flight) + N * (Side * (7 + T * Drift)) + Y * (7 * T * T)
                           + D * (Age * 38 - 4);
            Ember(P, (D - N * (.28 * Side)) * (Span * (1 - .65 * T)), N * (2.15 - T), 1 - T * T, I % 3 != 0);
        }
    }
    if (ImpactAge >= 0)
    {
        Burst(Cell, ImpactAge * .001f, FloorRatio, Seed);
        return;
    }

    const float T = Elapsed / Flight;
    const float Phase = Elapsed * 31 + (Seed & 15);
    const float Radius = (10 + 6 * Ease(T * 4)) * (1 + .05f * FMath::Sin(Phase));
    const FVector Head = Staff + Delta * T;
    const float Tail = FMath::Min(Length * T / Size + 3, 72. + 7 * FMath::Sin(Phase * .72f));
    Glow.Disc(Head - D * 8, D * 44, N * 33, Orange.CopyWithNewOpacity(.76f), Clear, 16);
    for (int32 I = -1; I <= 1; ++I)
    {
        const auto Root = Head + N * (I * Radius * .55);
        const auto Tip = -D * (Tail * (I ? .66 + .09 * FMath::Sin(Phase + I) : 1.)) + N * (I * 3.);
        Flame(Root, Tip, N * (Radius * (I ? .46 : .83)), Phase + I * 2.3f, 1);
    }
    // Red hooks peel away from the rim. Fit the sweep to the distance already travelled.
    for (float Side : {-1.f, 1.f})
    {
        FVector Last = Head + N * (Side * Radius * .85);
        FVector Inner = Last;
        for (int32 I = 1; I <= 8; ++I)
        {
            const float S = I / 8.f;
            const float Offset = .78f + .32f * FMath::Sin(S * 4.3f) + .18f * FMath::Sin(Phase + S * 8 + Side);
            const auto Next = Head - D * (Tail * S * .77) + N * (Side * Radius * Offset);
            const auto Rim = Next - N * (Side * 4 * FMath::Sin(PI * S));
            Ink.Quad(Last, Next, Rim, Inner, Red, Orange);
            Last = Next;
            Inner = Rim;
        }
    }
    // Hot spherical head, with two uneven folds streaming back around the core.
    Ink.Disc(Head, D * Radius * 1.13, N * Radius, Gold, Red, 18);
    Ink.Disc(Head + D * 1.2, D * Radius * .96, N * Radius * .83, Hot, Orange, 16);
    for (float Side : {-1.f, 1.f})
    {
        const auto A = Head + N * (Side * Radius * .45);
        const auto B = Head - D * (Tail * .63) + N * (Side * (8 + 4 * FMath::Sin(Phase * Side)));
        Fleck(Ink, (A + B) * .5, (A - B) * .5, N * 2.8, Gold);
    }
    Ink.Disc(Head + D * 2, D * Radius * .8, N * Radius * .64, Hot, Gold, 16);
    Ink.Disc(Head + D * 3, D * Radius * .55, N * Radius * .43, FLinearColor::White, Hot, 14);
    Fleck(Ink, Head - D * (Tail * .21), D * (Tail * .34), N * 4.5, Hot);
}

void FFireballPaint::Burst(FVector P, float Time, float FloorRatio, int32 Seed) const
{
    using namespace FirePaint;
    // A broken shock front recedes along the ground. The upright fire keeps its shape at either pitch.
    const float Wave = Ramp(Time / .32f), Rise = Ease(Time / .14f);
    const float Radius = 14 + 66 * Ease(Wave);
    auto Shock = [&](float Sign)
    {
        if (Wave >= 1)
            return;
        const FVector A = X * Radius, B = Y * (Radius * FloorRatio);
        if (Sign > 0)
            Glow.Disc(P, A * 1.4, B * 1.4, Orange.CopyWithNewOpacity(.7f * (1 - Wave)), Clear, 24);
        const int32 Steps = Mobile ? 14 : 24;
        FVector Previous = P + A;
        for (int32 I = 1; I <= Steps; ++I)
        {
            const float Angle = Sign * PI * I / Steps;
            const FVector Next = P + A * FMath::Cos(Angle) + B * FMath::Sin(Angle);
            const float Strength = (1 - Wave * Wave) * (.83f + .17f * FMath::Sin(Angle * 7 + Time * 27));
            const float W = .04f + .18f * Strength;
            Ink.Quad(Previous, Next, FMath::Lerp(Next, P, W), FMath::Lerp(Previous, P, W),
                     Red.CopyWithNewOpacity(Strength), Orange.CopyWithNewOpacity(.26f * Strength));
            const FLinearColor Bright = Hot.CopyWithNewOpacity(Strength);
            Ink.Quad(FMath::Lerp(Previous, P, W * .27), FMath::Lerp(Next, P, W * .27),
                     FMath::Lerp(Next, P, W * .64), FMath::Lerp(Previous, P, W * .64), Bright, Bright);
            Previous = Next;
        }
    };
    Shock(1);
    FRandomStream Rng(Seed ^ 3817);
    for (int32 I = 0; I < (Mobile ? 4 : 7); ++I)
    {
        const float T = (Time - .075f - .016f * I) / Rng.FRandRange(.34f, .54f);
        const float Side = (I % 2 ? -1 : 1) * Rng.FRandRange(12.f, 39.f);
        const float Lift = Rng.FRandRange(42.f, 73.f);
        if (T < 0 || T >= 1)
            continue;
        const FVector Center = P + X * (Side * Ease(T) + 4 * FMath::Sin(7 * T + I)) + Y * (8 + Lift * T);
        const float R = (9 + 17 * Ease(T)) * (1 - T * T);
        const FLinearColor Smoke(.083, .043, .059, .77f * (1 - T * T));
        Ink.Disc(Center, X * R, Y * R * .93, Smoke, Smoke.CopyWithNewOpacity(.06), 10);
        Ink.Disc(Center + Y * R * .53, X * R * .72, Y * R * .72, Smoke, Clear, 9);
    }

    // Offset the ignition of each tongue. Fast lateral jets open first, then rising curls pull apart.
    const int32 Plumes = Mobile ? 7 : 11;
    if (Time < .46f)
    {
        Glow.Disc(P + Y * (13 * Rise), X * 68, Y * 58, Orange.CopyWithNewOpacity(1 - Time / .46f), Clear, 18);
        for (int32 I = 0; I < Plumes; ++I)
        {
            const float Side = (2.f * I / (Plumes - 1) - 1);
            const float T = (Time - Rng.FRandRange(0.f, .04f)) / Rng.FRandRange(.26f, .41f);
            const float Reach = Rng.FRandRange(30.f, 60.f), Tilt = Rng.FRandRange(-.27f, .27f);
            if (T < 0 || T >= 1)
                continue;
            const float Lift = Ease(T * 1.6f), Size = (1 - T * T) * (.48f + .52f * Rise);
            const float Angle = (Side * 1.22f + Tilt) * (1 - .54f * T);
            const FVector D = X * FMath::Sin(Angle) + Y * FMath::Cos(Angle);
            const FVector N = X * FMath::Cos(Angle) - Y * FMath::Sin(Angle);
            const FVector Base = P + X * (Side * (32 + Reach * .34f) * Lift) + Y * (4 + (34 - 23 * FMath::Abs(Side)) * T + Rise * (5 + 5 * FMath::Sin(2.1f * I)));
            const float R = Size * (14 + 5 * FMath::Cos(I * 1.7f));
            Ink.Disc(Base, X * R * 1.17, Y * R, Orange, Red.CopyWithNewOpacity(1 - T * T), 12);
            Flame(Base, D * (Reach * Size), N * R, I * 2.f + 8 * T, 1 - T * T);
            Ink.Disc(Base + D * R * .37, N * R * .71, D * R * 1.14, Gold, Orange, 10);
        }
    }
    if (Time < .21f)
    {
        const float Flash = 1 - FMath::SmoothStep(.06f, .21f, Time);
        const FVector Center = P + Y * (5 + 12 * Rise);
        const float R = Flash * (12 + 14 * Rise);
        Glow.Disc(Center, X * 74, Y * 58, Gold.CopyWithNewOpacity(.55f * Flash), Clear, 20);
        Ink.Disc(Center, X * R * 1.2, Y * R, Hot, Gold, 16);
        for (int32 I = 0; I < 7; ++I)
        {
            const float Angle = .12f + I * .48f + Time;
            const FVector D = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
            const FVector N = Y * FMath::Cos(Angle) - X * FMath::Sin(Angle);
            Fleck(Ink, Center + D * R * .65, D * R * (I % 2 ? 1.16 : .73), N * R * .19, Gold);
        }
        Ink.Disc(Center, X * R * .82, Y * R * .69, FLinearColor::White, Hot, 12);
    }

    Shock(-1);

    // Streaks decelerate into falling cinders. A second, lighter spray drifts above the smoke.
    Rng.Initialize(Seed ^ 1729);
    const int32 Count = Mobile ? 23 : 43;
    for (int32 I = 0; I < Count; ++I)
    {
        const bool Late = I % 3 == 0;
        const float Age = Time - (Late ? .14f + .14f * Rng.FRand() : .046f * Rng.FRand());
        const float T = Age / Rng.FRandRange(Late ? .31f : .21f, .48f);
        const float Angle = .08f + (I + Rng.FRand()) * 3.02f / Count;
        const float Speed = Rng.FRandRange(180.f, 390.f) * (Late ? .51f : 1.f);
        if (T < 0 || T >= 1)
            continue;
        const float VX = FMath::Cos(Angle) * Speed, VY = FMath::Sin(Angle) * Speed;
        const float G = Late ? 95 : 270;
        const float DX = VX * (1 - .78f * T), DY = VY + 38 - 2 * G * Age;
        const float SpeedNow = FMath::Max(1.f, FMath::Sqrt(DX * DX + DY * DY));
        const FVector D = (X * DX + Y * DY) / SpeedNow, N = (Y * DX - X * DY) / SpeedNow;
        const auto Pos = P + X * (VX * (.034f + Age * (1 - .39f * T)))
                       + Y * (6 + VY * (.035f + Age) + 38 * Age - G * Age * Age);
        const float Span = Late ? 3.8f : 2 + (I % 4 ? 6 : 11) * FMath::Square(1 - T);
        Ember(Pos, D * Span, N * ((I % 5 ? 2.f : 3.3f) * (1 - .65f * T)), Ramp(Age * 16) * (1 - T * T), I % 4 != 0);
        if (!Late && I % 5 == 0)
            Fleck(Ink, Pos, D * Span * .52, N * (2.9 - T), FLinearColor(.14, .024, .008, 1 - T * T));
    }
}
}
