#include "ZMageVisual.h"
#include "ZHomeGate.h"

namespace ZGame
{
namespace
{
namespace MageVisual
{
const FLinearColor IceBlue(.14f,.82f,1), MageViolet(.56f,.19f,1), Amber(1,.49f,.07f), Pale(1,.93f,.64f);
constexpr float Tau = 2 * PI;
float Clamp01(float T) { return FMath::Clamp(T, 0.f, 1.f); }

void Diamond(FSurface& S, FVector P, FVector A, FVector B, FLinearColor C)
{
    S.Quad(P + A, P + B, P - A, P - B, C, C);
}

// Broken ellipses on the spell plane, also used for the orbital trail.
void Orbit(FSurface& S, FVector P, FVector X, FVector Y, float Start, float Sweep, float Thickness, FLinearColor Tint)
{
    const int32 Steps = FMath::Max(5, FMath::CeilToInt(26 * FMath::Abs(Sweep) / Tau));
    auto Point = [&](float Angle) { return X * FMath::Cos(Angle) + Y * FMath::Sin(Angle); };
    FVector Last = Point(Start);
    for (int32 I = 1; I <= Steps; ++I)
    {
        const FVector Next = Point(Start + Sweep * I / Steps);
        S.Quad(P + Last, P + Next, P + Next * (1 - Thickness), P + Last * (1 - Thickness), Tint, Tint);
        Last = Next;
    }
}
} // namespace MageVisual
}

void FMagePaint::Cast(FVector Tip, float Scale, float Phase, bool Falling) const
{
    using namespace MageVisual;
    if (Phase < 0 || Phase >= 1.34f)
        return;
    const float T = Clamp01(Phase), A = FMath::Min(Clamp01(Phase * 6), Clamp01((1.34f - Phase) * 3));
    const FVector R = X * Scale, U = Y * Scale;
    const FLinearColor Color = Falling ? Amber : IceBlue;
    const float Radius = 6 + 17 * FMath::SmoothStep(0.f, 1.f, T) + 25 * FMath::Max(0.f, Phase - 1);
    Glow.Disc(Tip, R * Radius * 1.5, U * Radius * 1.5, Color.CopyWithNewOpacity(.48f * A), FLinearColor::Transparent);
    for (int32 J = 0; J < 3; ++J)
    {
        const float Angle = J * Tau / 3 + Phase * 3;
        Orbit(Glow, Tip, R * Radius, U * Radius, Angle, 1.51f, .07f, Color.CopyWithNewOpacity(A));
        const FVector D = R * FMath::Cos(Angle) + U * FMath::Sin(Angle);
        const FVector N = U * FMath::Cos(Angle) - R * FMath::Sin(Angle);
        Diamond(Ink, Tip + D * Radius, D * 4, N * 2, Pale.CopyWithNewOpacity(A));
    }
    Orbit(Ink, Tip, R * Radius * .74, U * Radius * .74, -T * 4, Tau, .06f, Pale.CopyWithNewOpacity(A));
    for (int32 I = 0; I < (Mobile ? 6 : 12); ++I)
    {
        const float Angle = I * 2.4f + Phase * 2;
        const float Life = FMath::Frac(I * .318f + T * 1.75f);
        const FVector D = R * FMath::Cos(Angle) + U * FMath::Sin(Angle);
        const FVector P = Tip + D * (38 - 34 * Life);
        Glow.Disc(P, R * 2.5, U * 2.5, Color.CopyWithNewOpacity(A * FMath::Sin(PI * Life)), FLinearColor::Transparent, 6);
    }
    const float Flash = A * (3 + T * T * 12);
    Diamond(Glow, Tip, R * Flash * 1.35, U * Flash * .23, Pale.CopyWithNewOpacity(A));
    Diamond(Glow, Tip, U * Flash, R * Flash * .2, Color.CopyWithNewOpacity(A));
}

void FMagePaint::Orb(FVector Source, FVector Target, float Scale, const FImpact& Hit, int32 NowMs) const
{
    using namespace MageVisual;
    const int32 Age = NowMs - Hit.ContactMs();
    if (NowMs < Hit.LaunchMs() || Age >= 245)
        return;
    const bool Star = Hit.SourceForm == EUnitForm::Advanced;
    const FLinearColor Edge = Star ? FLinearColor(.012f,.075f,.61f) : FLinearColor(.22f,.013f,.61f);
    const FLinearColor Light = Star ? IceBlue : MageViolet;
    const FLinearColor Core = Star ? FLinearColor(.83f,1,1) : Pale;
    const FVector V = Target - Source;
    const FVector D = (X * V.Dot(X) + Y * V.Dot(Y)).GetSafeNormal(UE_SMALL_NUMBER, X);
    const FVector N = Y * D.Dot(X) - X * D.Dot(Y);
    const FVector R = X * Scale, U = Y * Scale;
    if (Age < 0)
    {
        const float T = 1.f + float(Age) / Hit.FlightMs();
        const auto At = [&](float P) { return Source + V * P + U * (27 * P * (1 - P)); };
        const FVector Head = At(T);
        const float Length = FMath::Min(T, float(78 * Scale / FMath::Max(1., V.Size())));
        for (int32 Side : {-1, 1})
        {
            FVector Prev = Head;
            for (int32 J = 1; J <= 10; ++J)
            {
                const float F = J / 10.f;
                const FVector P = At(T - Length * F) + N * (Side * Scale * 7 * FMath::Sin(F * 6 + T * 4) * (1 - F));
                const FVector W = N * (Scale * (1 - F));
                Ink.Quad(Prev + W * 2.1, P + W * 1.65, P - W * 1.65, Prev - W * 2.1,
                         Edge.CopyWithNewOpacity(1 - F), Light.CopyWithNewOpacity(.85f * (1 - F)));
                if (J == 4 || J == 7)
                    Diamond(Ink, P + N * (Side * Scale * (J + 1)), D * (Scale * 3.5), N * Scale,
                            (Star ? IceBlue : Amber).CopyWithNewOpacity(.85f));
                Glow.Disc(P, W * 3.7, D * (Scale * 6), Light.CopyWithNewOpacity(.68f * (1 - F)), FLinearColor::Transparent, 8);
                Prev = P;
            }
        }
        Glow.Disc(Head, R * 19, U * 19, Light.CopyWithNewOpacity(.78f), FLinearColor::Transparent);
        Ink.Disc(Head, R * 9, U * 9, Light, Edge);
        Ink.Disc(Head, R * 6, U * 6, Core, Light);
        Orbit(Ink, Head, (D + N * .45) * (14 * Scale), N * (6 * Scale), T * 8, 5.1f, .19f,
              Star ? IceBlue : Amber);
        Diamond(Ink, Head, R * (Star ? 12 : 7), U * 2.4, Core);
        Diamond(Ink, Head, U * (Star ? 12 : 7), R * 2.4, Core);
        if (Star)
            Orbit(Ink, Head, (D - N * .56) * (11 * Scale), N * (6 * Scale), -T * 6, 3.3f, .14f, Core);
        return;
    }
    const float T = Age / 245.f, A = 1 - T;
    Glow.Disc(Target, R * (24 * A), U * (24 * A), Core.CopyWithNewOpacity(A), FLinearColor::Transparent);
    Orbit(Glow, Target, R * (7 + T * 17), U * (7 + T * 17), 2 * T, 5.35f, .13f, Light.CopyWithNewOpacity(A));
    for (int32 I = 0; I < 9; ++I)
    {
        const float Angle = I * 2.4f + Hit.Source;
        const FVector Ray = R * FMath::Cos(Angle) + U * FMath::Sin(Angle);
        const FVector W = U * FMath::Cos(Angle) - R * FMath::Sin(Angle);
        Diamond(Glow, Target + Ray * (5 + (20 + 4 * (I % 3)) * T), Ray * (6 * A), W * (1.6 * A),
                (I % 3 ? Light : Core).CopyWithNewOpacity(A));
    }
}

void FMagePaint::Aura(FVector Foot, float Scale, float Time, int32 Serial, bool Source) const
{
    const float Phase = Time + Serial * .31f;
    const int32 I = int32(FMath::Frac(Phase) * 16) % 16 + (Source ? 0 : 16);
    const auto R = Circle.Part(I % 4 * 128, I / 4 * 56, 128, 56);
    const double Width = (Source ? 81 : 70) * Scale;
    const float A = (Source ? .9f : .62f) + .09f * FMath::Sin(PI * Phase);
    Pages[R.Page].Plate(Foot - Y * (Width * .21875), X * Width, Y * (Width * .4375), R,
                        FLinearColor(1,1,1,A));
}

void FMagePaint::SpaceGate(FSurface& Gates, FVector Center, float Scale, int32 Age, bool White, bool Arrival) const
{
    const int32 Delay = Arrival ? HomeGate::ExitStart : 0, End = Arrival ? HomeGate::ExitEnd : 635;
    if (Age < Delay || Age >= End) return;
    const float Phase = float(Age - Delay) / (End - Delay);
    // Grow to just inside the six adjacent centers. The lens reaches beyond the horizon.
    const float Radius = Scale * HomeGate::Radius(Phase, Arrival);
    // Each portal carries its own playback clock so the entire group shares one material.
    const FLinearColor State(Phase, White ? 1.f : 0.f, Arrival ? 1.f : 0.f);
    auto Corner = [&](float U, float V)
    {
        return Gates.Add(Center + (X * U + Y * V) * Radius, State, {U, V});
    };
    constexpr float Extent = 2.35f;
    const int32 A = Corner(-Extent, Extent), B = Corner(-Extent, -Extent);
    const int32 C = Corner(Extent, -Extent), D = Corner(Extent, Extent);
    Gates.Face(A, C, B);
    Gates.Face(A, D, C);

    // The shader carries the dense dust. These nearer motes stretch along the tangent
    // of the same curved flow, outside the horizon. No simulation RNG or emitter state.
    const int32 Count = (Arrival ? 105 : 156) / (Mobile ? 2 : 1);
    for (int32 I = 0; I < Count; ++I)
    {
        const float Seed = FMath::Frac(I * .5698403f);
        const float Speed = .72f + FMath::Frac(I * .4142136f) * .83f;
        const float Life = FMath::Frac(Phase * Speed + FMath::Frac(I * .754878f));
        const float Energy = FMath::Sin(PI * Life) * FMath::Min(1.f, Radius / 68.f);
        const float Travel = White || Arrival ? Life : 1 - Life;
        const float Distance = (Arrival ? .94f : 1.39f) * Travel;
        const float Twist = 1.12f * FMath::Loge(1 + 3.4f * Distance);
        const float Angle = I * 2.399963f - Twist + (White ? Phase : -Phase) * .56f;
        const float V = FMath::Sin(Angle), H = FMath::Cos(Angle);
        const FVector Radial = X * H + Y * V;
        const FVector Tangent = Y * H - X * V;
        const float Size = .7f + Seed * Seed * 1.42f;
        const FVector P = Center + Radial * (Radius * (1.025f + Distance));
        const FVector Dir = (Radial - Tangent * ((1 + Distance) * 3.81f / (1 + 3.4f * Distance))).GetSafeNormal();
        const FVector Normal = Y * Dir.Dot(X) - X * Dir.Dot(Y);
        const FVector Along = Dir * (Scale * Size * (1.4f + 1.95f * Speed * Energy));
        const FVector Across = Normal * (Scale * Size);
        const FLinearColor Hue = White ? FLinearColor(.49f,.82f,1) :
            FMath::Lerp(FLinearColor(.29f,.29f,1), FLinearColor(.98f,.63f,1), Seed);
        Glow.Disc(P, Along, Across, Hue.CopyWithNewOpacity(.84f * Energy), FLinearColor::Transparent, 6);
        if (Seed > .79f)
            Glow.Disc(P, Along * 1.6, Across * 3.1, Hue.CopyWithNewOpacity(.27f * Energy), FLinearColor::Transparent, 8);
    }
}

void FMagePaint::FormationBurst(FVector Foot, float Scale, int32 Age, bool Arrival) const
{
    using namespace MageVisual;
    const float T = Age / (Arrival ? 480.f : 360.f);
    if (T < 0 || T >= 1) return;
    const FVector R = X * Scale, U = Y * Scale;
    const float Alpha = 1 - FMath::SmoothStep(.24f, 1.f, T);
    const float Open = Arrival ? 1 - FMath::Square(1 - T) : FMath::Square(1 - T);
    const float Radius = 19 + 39 * Open;
    const FLinearColor Tint = Arrival ? IceBlue : MageViolet;
    const FLinearColor White(.94f, .97f, 1, Alpha);
    Glow.Disc(Foot + U * 16, R * 65, U * 54, Tint.CopyWithNewOpacity(.74f * Alpha), FLinearColor::Transparent);
    Orbit(Ink, Foot, R * Radius, U * (Radius * .36f), 0, Tau, .14f, Tint.CopyWithNewOpacity(Alpha));
    Orbit(Ink, Foot, R * Radius, U * (Radius * .36f), 0, Tau, .05f, White);
    // Inward streaks collapse at the entrance. The exit fans out past the outer soldiers.
    const int32 Count = Mobile ? 8 : 14;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Angle = I * Tau / Count + Open;
        const float Height = 14 + (32 + (I * 17) % 43) * (Arrival ? T : 1 - T);
        const FVector P = Foot + R * (Radius * FMath::Cos(Angle)) + U * (Height + 12 * FMath::Sin(Angle));
        const FVector Trail = U * (Arrival ? -Height : Height) * .64;
        Ink.Quad(P - R * 1.3, P + R * 1.3, P + Trail + R, P + Trail - R,
                 Tint.CopyWithNewOpacity(.88f * Alpha), Tint.CopyWithNewOpacity(0));
        const float Size = (2 + I % 3) * Alpha;
        Diamond(Ink, P, R * Size, U * (Size * 1.8), White);
        Glow.Disc(P, R * 8, U * 12, Tint.CopyWithNewOpacity(Alpha), FLinearColor::Transparent, 8);
    }
}

void FMagePaint::Vortex(FVector Back, FVector Foot, float Scale, float FrontScale,
                        int32 Age, int32 Duration, int32 First, int32 Count) const
{
    using namespace MageVisual;
    if (Age < 0 || Age >= Duration)
        return;
    const float T = float(Age) / Duration;
    const int32 Frame = 2 * (First + FMath::Min(Count - 1, int32(T * Count)));
    const FVector R = X * FrontScale, U = Y * FrontScale;
    if (!First)
    {
        Orbit(Glow, Foot, R * 34, U * 12.5, 0, Tau, .055f, MageViolet.CopyWithNewOpacity(.6f + .4f * T));
        Orbit(Ink, Foot, R * 28, U * 10, 0, Tau, .04f, IceBlue);
        for (int32 I = 0; I < 6; ++I)
        {
            const float A = I * Tau / 6, B = A + Tau / 3;
            const FVector Start = Foot + R * (24 * FMath::Cos(A)) + U * (8.5 * FMath::Sin(A));
            const FVector End = Foot + R * (24 * FMath::Cos(B)) + U * (8.5 * FMath::Sin(B));
            const FVector W = (End - Start).Cross(X.Cross(Y)).GetSafeNormal() * (.48f * FrontScale);
            Ink.Quad(Start + W, End + W, End - W, Start - W, IceBlue, MageViolet);
        }
        for (int32 I = 0; I < 8; ++I)
        {
            const float A = I * Tau / 8;
            Diamond(Glow, Foot + R * (38 * FMath::Cos(A)) + U * (14 * FMath::Sin(A)), R * 2, U * 3, IceBlue);
        }
    }
    // Cocos keeps each back/front pair in order, with the feet at row 84.
    for (int32 I : {Frame, Frame + 1})
    {
        const auto Part = Portal.Part(I % 8 * 144, I / 8 * 112, 144, 112);
        if (I == Frame)
            Pages[Portal.Page].Plate(Back - Y * (28 * Scale), X * (144 * Scale), Y * (112 * Scale), Part, FLinearColor::White);
        else
            Pages[Portal.Page].Plate(Foot - U * 28, R * 144, U * 112, Part, FLinearColor::White);
    }
}
}

namespace ZGame
{
// The approved atlas lives in battleunits/archmage_v2/effect. Use the same
// 137-unit anchors and non-uniform impact exposures as MeteorVisual.ts.
void FMagePaint::Meteor(const FMeteorShot& Shot, int32 NowMs, FVector Foot, FVector Ground, float Scale,
                        float Top, float RightSpace, float BlastRadius) const
{
    using namespace MageVisual;
    const int32 HitAge = NowMs - Shot.Contact * BattleTime::Ms;
    if (NowMs < Shot.Launch * BattleTime::Ms || HitAge >= Shot.BurstMs)
        return;
    const float Duration = (Shot.Contact - Shot.Launch) * BattleTime::Seconds;
    const float Age = (NowMs - Shot.Launch * BattleTime::Ms) * .001f, T = Clamp01(Age / Duration);
    const float Height = FMath::Max(80.f, Top + 12), Drift = FMath::Min(Height * .25f, FMath::Max(0.f, RightSpace - 45));
    const FVector R = X * Scale, U = Y * Scale;
    auto& Layer = Pages[Rock.Page];
    const auto Cell = [&](int32 Id) { return Rock.Part((Id % 7) * 137, (Id / 7) * 137, 137, 137); };
    auto Plate = [&](int32 Id, FVector Pivot, double AX, double AY, double W = 1, double H = 1, float Opacity = 1)
    {
        const auto Base = Pivot + R * ((68.5 - AX) * W) + U * ((AY - 137) * H);
        Layer.Plate(Base, R * (137 * W), U * (137 * H), Cell(Id), FLinearColor(1,1,1,Opacity));
    };
    auto Dot = [&](int32 Id, float DX, float DY, float Size, float Angle, float A)
    {
        if (A <= 0 || Size < .25f)
            return;
        const auto Rect = Id < 0 ? Rock.Part(866, 2, 52, 52)
                                 : Rock.Part(826 + (Id % 4) * 32, 56 + (Id / 4) * 32, 24, 24);
        const FVector W = (R * FMath::Cos(Angle) + U * FMath::Sin(Angle)) * Size;
        const FVector H = (U * FMath::Cos(Angle) - R * FMath::Sin(Angle)) * Size;
        Layer.Plate(Foot + R * DX + U * DY - H * .5, W, H, Rect, FLinearColor(1,1,1,Clamp01(A)));
    };

    const uint32 Seed = uint32(Shot.Owner.Serial) * 9929u ^ uint32(Shot.Cell) * 31337u ^ uint32(Shot.Launch);
    FRandomStream Random(Seed);
    const int32 N = FMath::Min(42, FMath::CeilToInt(Height / 18));
    for (int32 I = 0; I < N; ++I)
    {
        const float F = (I + .5f) / N, Phase = I * 2.4f + (Seed & 255);
        const float Birth = Duration * (FMath::Sqrt(.54f * .54f + 1.84f * F) - .54f) / .92f;
        const float Life = (Age - Birth) / (.34f + .065f * FMath::Sin(Phase * 3));
        if (Life < 0 || Life >= 1)
            continue;
        Dot(-1, (1 - F) * Drift + 14 + 6 * FMath::Sin(Phase) + Life * (18 * FMath::Sin(Phase) - 7),
            (1 - F) * Height + 92 + 5 * FMath::Cos(Phase) + Life * (23 + 10 * FMath::Cos(Phase)),
            (51 + 9 * FMath::Cos(Phase * 2)) * (.69f + .74f * FMath::Sqrt(Life)),
            FMath::Sin(Phase) * (1 + Life), .94f * Clamp01(12 * Life) * (1 - FMath::Pow(Life,1.65f)));
    }
    auto Altitude = [](float P) { return 1 - P * (.54f + .46f * P); };
    if (HitAge < 0)
    {
        const float Lift = Altitude(T);
        const FVector P = Foot + (R * Drift + U * Height) * Lift;
        const int32 Pieces = Random.RandRange(6,10);
        for (int32 I = 0; I < Pieces; ++I)
        {
            const float Born = .04f + (I + Random.FRand() * .9f) * .73f / Pieces;
            const float Life = (T - Born) / FMath::Min(1 - Born, .31f + .33f * Random.FRand());
            const float Side = Random.FRand() < .5f ? -1 : 1;
            const float Spread = 24 + Random.FRand() * 47, Rise = 19 + Random.FRand() * 43;
            const float Drag = .11f + Random.FRand() * .3f, Size = 11 + Random.FRand() * 19;
            const float Spin = Random.FRandRange(-3.84f,3.84f), Start = Random.FRand() * Tau;
            const int32 Kind = Random.RandRange(4,6);
            if (Life < 0 || Life >= 1)
                continue;
            const float Along = Lift + (Altitude(Born) - Lift) * Life * Drag;
            const float Lateral = Side * (27 + Spread * Life * (1.45f - .45f * Life));
            Dot(Kind, Along * Drift + Lateral, Along * Height + Rise - .22f * Lateral, Size * (1-.64f*Life*Life),
                Start + Spin * Life, FMath::Min3(8 * Life, 3.6f * (1 - Life), 10 * (1 - T)));
        }
        for (int32 I = 0; I < 14; ++I)
        {
            const float Life = FMath::Frac(T / (.26f + .14f * Random.FRand()) + I / 14.f);
            const float Lag = Altitude(FMath::Max(0.f,T - .23f * Life));
            const float Side = (I % 2 ? 1 : -1) * (20 + Random.FRand() * 22) * (.79f + .86f * Life);
            const float Rear = 10 + Random.FRand() * 30 + 28 * Life;
            Dot(I % 3 ? 0 : 3, Drift * Lag + .24f * Rear + .97f * Side, Height * Lag + 38 + .97f * Rear - .24f * Side,
                (I % 3 ? 20 : 11) * (1 - .64f * Life), 1.32f - .005f * Side,
                FMath::Min3(T * 12, (1 - T) * 12, FMath::Min(Life * 5, (1 - Life) * 2.3f)));
        }
        Plate(35 + FMath::Min(13,int32(T * 14)), P + U * 38, 62,108);
        Plate(FMath::Min(5,int32(T * 6)), P,57,126); // fixed leading face, including enemy casts
        return;
    }
    constexpr int32 Beats[] = {0,28,55,82,110,145,185,225,270,320,380,450,530,600};
    int32 I = 0;
    while (I+1 < UE_ARRAY_COUNT(Beats) && HitAge >= Beats[I+1])
        ++I;
    const float Mirror = (Seed & 1) ? -1.f : 1.f;
    // Conform the crater to the ground. Its artwork already has a shallow ellipse.
    const float Spread = BlastRadius > 0 ? BlastRadius / 68.5f : 1.f;
    const float Rise = FMath::Sqrt(Spread);
    Layer.Plate(Ground - FVector::ForwardVector * (36 * 1.55 * Spread), X * (137 * Spread), FVector::ForwardVector * (137 * 1.55 * Spread),
                Cell(7 + I), FLinearColor::White, Mirror < 0);
    if (HitAge < 112)
    {
        const float F = HitAge / 112.f;
        Plate(48, Foot + U * (38 * (1 - F)),62,108,1-.7*F,1-.45*F,FMath::Square(1 - F));
    }
    Plate(21 + I, Foot,68,101,Mirror*Spread,Rise);
    if (BlastRadius > 0 && HitAge < 360)
    {
        // The shock front runs over the floor, reaching all four cardinal cell centres together.
        const float Wave = 1 - FMath::Square(1-Clamp01(HitAge/130.f));
        const float Heat = 1 - HitAge/360.f;
        const FVector Hub = Ground + FVector::UpVector * 2;
        const float Radius = BlastRadius * (.30f + .70f * Wave);
        Glow.Disc(Hub, X*Radius, FVector::ForwardVector*Radius,
                  FLinearColor(1,.64f,.08f,Heat*.38f),FLinearColor(1,.18f,.01f,Heat*.12f),32);
        const int32 Pieces = Mobile ? 12 : 22;
        for (int32 J=0; J<Pieces; ++J)
        {
            const float Theta = Tau*J/Pieces;
            const FVector D = X*FMath::Cos(Theta)+FVector::ForwardVector*FMath::Sin(Theta);
            const FVector Side = FVector::CrossProduct(D,FVector::UpVector);
            const FVector P = Hub + D*(Radius*(.90f+.09f*FMath::Cos(J*7.f)));
            const float Lift = (7+J%5*4)*Heat;
            Glow.Quad(P-Side*4,P+Side*4,P+D*7+U*Lift,P+D*4+U*Lift,
                      FLinearColor(1,.78f,.2f,Heat),FLinearColor(1,.18f,.02f,0));
        }
    }
    for (int32 J = 0; J < 34; ++J)
    {
        const bool RockChip = J >= 14 && J < 22, Ember = J >= 22;
        const float Delay = Ember ? 80 + Random.FRand() * 190 : 14 + Random.FRand() * 58;
        const float Life = (HitAge - Delay) / ((RockChip ? 320 : Ember ? 230 : 160) + Random.FRand() * 160);
        const float Sign = J % 2 ? 1.f : -1.f;
        const float VX = Sign * (30 + Random.FRand() * 56)*Spread, VY = (22 + Random.FRand() * 58)*Rise;
        const float Angle = (J % 4 == 0 ? -.17f : J % 4 == 1 ? 2.84f : J % 4 == 2 ? 1.92f : .84f) + Random.FRandRange(-.3f,.3f);
        const float Spin = Random.FRandRange(-5.f,5.f);
        if (Life < 0 || Life >= 1)
            continue;
        const float A = FMath::Min(10 * Life,4 * (1 - Life)), Travel = Life * (2 - Life);
        if (RockChip)
            Dot(2, VX * Life * (1.36f - .36f * Life), (1-Life) * (9+4*VY*Life), (13 + J % 6) * (1-.66f*Life*Life), Spin * Life, A);
        else if (Ember)
            Dot(J % 4 ? 3 : 1,VX * Travel + 5 * FMath::Sin(6*Life+Spin),12+VY*Life, 13-7*Life,Spin*Life,A);
        else
            Dot(0, Mirror * FMath::Cos(Angle) * (68+VY*.58f) * Travel, 6 + FMath::Sin(Angle) * (Angle<0?38:99) * Travel,
                25 * (1-.8f*Life), Mirror < 0 ? PI-Angle : Angle, A);
    }
    Glow.Disc(Foot, R * (48*Spread), U * (23*Rise), Amber.CopyWithNewOpacity(.65f * Clamp01(1 - HitAge / 215.f)), FLinearColor::Transparent);
}
}
