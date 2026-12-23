#include "ZGhostVisual.h"

namespace ZGame
{
namespace GhostArt
{
using Color = FLinearColor;
constexpr float Turn = 2 * PI;
const FFlame Cyan{{.006f,.059f,.15f}, {.015f,.78f,.94f}, {.82f,1,1}};
const FFlame Purple{{.047f,.008f,.12f}, {.55f,.075f,.96f}, {1,.83f,1}};

void Glint(FSurface& S, FVector P, FVector A, FVector B, Color C)
{
    S.Quad(P + A, P + B, P - A, P - B, C, C);
}

// A rounded flame base narrows into a hooked tongue. The smaller side tongues peel off
// independently so the silhouette stays legible both in the hand and in horizontal flight.
void Wisp(FSurface& Ink, FSurface& Glow, FVector P, FVector Across, FVector Tail,
          const FFlame& Palette, float Phase, float Alpha)
{
    const auto Edge = Palette.Edge.CopyWithNewOpacity(Alpha);
    const auto Fire = Palette.Flame.CopyWithNewOpacity(Alpha);
    const auto Heart = Palette.Heart.CopyWithNewOpacity(Alpha);
    Glow.Disc(P, Across * 2.3, Tail * 2.3, Fire.CopyWithNewOpacity(.54f * Alpha), Color::Transparent, 12);
    auto Tongue = [&](FVector Base, FVector W, FVector H, float Curl, Color Tip, Color Root)
    {
        FVector Prev = Base, Width = W;
        Color Tint = Root;
        for (int32 I = 1; I <= 8; ++I)
        {
            const float T = I / 8.f;
            const FVector Q = Base + H * (2.42 * T) +
                W * (Curl * FMath::Sin(T * 6.3f) * T + .47f * T * T * FMath::Cos(Phase));
            const FVector Next = W * ((1 - T) * (1 + T * .62));
            const auto Shade = FMath::Lerp(Root, Tip, T);
            Ink.Quad(Q - Next, Q + Next, Prev + Width, Prev - Width, Shade, Tint);
            Prev = Q;
            Width = Next;
            Tint = Shade;
        }
    };
    const float Bend = .64f + .18f * FMath::Sin(Phase);
    Tongue(P, Across, Tail, Bend, Edge, Edge);
    Ink.Disc(P, Across, Tail * .94, Edge, Edge, 13);
    for (int32 Sign : {-1, 1})
    {
        const float Sway = .61f + .13f * FMath::Sin(Phase + Sign * 1.4f);
        const FVector Base = P + Across * (.61 * Sign);
        const FVector H = Tail * Sway + Across * (.16 * Sign);
        Tongue(Base, Across * (.49 * Sign), H, .92f, Edge, Edge);
        Tongue(Base, Across * (.33 * Sign), H * .85, .92f, Fire, Fire);
    }
    Tongue(P, Across * .82, Tail * .86, Bend, Fire, Fire);
    Ink.Disc(P, Across * .83, Tail * .79, Heart, Fire, 12);
    Tongue(P, Across * .46, Tail * .51, -.53f, Heart, Heart);
    Ink.Disc(P - Tail * .09, Across * .55, Tail * .53, Heart, Heart, 11);
}

void Flare(FSurface& Ink, FSurface& Glow, FVector P, FVector R, FVector U,
           const FFlame& Palette, float T, bool Mobile)
{
    const float A = (1 - T) * (1 - T);
    Glow.Disc(P, R * (18 + T * 26), U * (18 + T * 26), Palette.Flame.CopyWithNewOpacity(A), Color::Transparent);
    for (int32 J = 0; J < (Mobile ? 6 : 10); ++J)
    {
        const float Angle = J * 2.4f + .4f * T;
        const FVector D = R * FMath::Cos(Angle) + U * FMath::Sin(Angle);
        const FVector N = U * FMath::Cos(Angle) - R * FMath::Sin(Angle);
        const FVector Q = P + D * ((1 - A) * (20 + (J % 4) * 5)) + U * (T * 9);
        Glint(Ink, Q, D * (9 * A + 1), N * (3.2 * (1 - T)), Palette.Flame.CopyWithNewOpacity(1 - T));
        Glint(Ink, Q, D * (5 * A), N * (1.6 * A), Palette.Heart.CopyWithNewOpacity(1 - T));
    }
    Glint(Glow, P, R * (28 * A), U * (6 * A), Palette.Heart);
    Glint(Glow, P, U * (24 * A), R * (5 * A), Palette.Heart);
}

void ReturnSoul(FSurface& Ink, FSurface& Glow, FVector From, FVector To, FVector R, FVector U,
                const FFlame& Palette, float T)
{
    for (int32 J = 0; J < 3; ++J)
    {
        const float F = T * 1.38f - J * .19f;
        if (F < 0 || F >= 1)
            continue;
        const float Lift = F * (1 - F);
        const FVector P = FMath::Lerp(From, To, F) + U * (Lift * (95 + J * 27)) +
                          R * (Lift * 25 * FMath::Sin(F * 9 + J * 3));
        const float K = 1 - J * .16f;
        Glow.Disc(P, R * (11 * K), U * (11 * K), Palette.Flame, Color::Transparent, 8);
        Glint(Ink, P, R * (3.5 * K), U * (5.5 * K), Palette.Flame);
        Glint(Ink, P, R * (2 * K), U * (3 * K), Palette.Heart);
    }
}
}

void FGhostPaint::Shot(FVector Body, FVector Target, float Size, bool Flip,
                       const FUnitSpec& Art, const FImpact& E, bool SourceAlive) const
{
    using namespace GhostArt;
    const int32 Age = NowMs - E.ContactMs(), Elapsed = NowMs - E.Tick * BattleTime::Ms;
    if (Elapsed < 0 || Age >= 700)
        return;
    const auto& Colors = E.SourceForm == EUnitForm::Advanced ? Purple : Cyan;
    const FVector R = X * Size, U = Y * Size;
    if (Age >= 0)
    {
        if (Age < 330)
            Flare(Ink, Glow, Target, R, U, Colors, Age / 330.f, Mobile);
        if (E.SoulDrain && SourceAlive && Age >= 85)
            ReturnSoul(Ink, Glow, Target, Body, R, U, Colors, (Age - 85) / 615.f);
        return;
    }
    const float Phase = Elapsed * .027f;
    const int32 Pose = Art.Frames[2].IndexOfByPredicate([&](int32 End) { return End > Elapsed; });
    const int32 Last = Art.GhostSockets.Num() - 1;
    const int32 Frame = E.InFlight(NowMs) || Pose < 0 ? Last : FMath::Min(Last, Pose);
    const auto Socket = Frame < 0 ? FVector2D(22,0) : Art.GhostSockets[Frame];
    const FVector Hand = Body + R * (Flip ? -Socket.X : Socket.X) + U * Socket.Y;
    if (!E.InFlight(NowMs))
    {
        const float K = 2.5f + 4.8f * FMath::SmoothStep(0.f, 1.f, float(Elapsed) / FMath::Max(1, Art.ImpactMs));
        Wisp(Ink, Glow, Hand, R * K, (U * .76 + R * (Flip ? -.29 : .29)) * K, Colors, Phase, 1);
        return;
    }
    const float T = 1 + float(Age) / E.FlightMs();
    const FVector Delta = Target - Hand;
    const auto Path = [&](float F) { return Hand + Delta * F + U * (58 * F * (1 - F)); };
    const FVector Head = Path(T);
    const FVector Motion = Delta + U * (58 - 116 * T);
    const FVector D = (X * Motion.Dot(X) + Y * Motion.Dot(Y)).GetSafeNormal(UE_SMALL_NUMBER, X);
    const FVector N = Y * D.Dot(X) - X * D.Dot(Y);
    // Width is in sprite coordinates. A close same-cell shot has a shorter wake.
    const float Length = FMath::Min(T, float(65 * Size / FMath::Max(1., Delta.Size())));
    FVector Prev = Head, Width = N * (6 * Size);
    for (int32 J = 1; J <= 10; ++J)
    {
        const float F = J * .1f;
        const FVector Q = Path(T - F * Length) + N * (Size * 4 * F * FMath::Sin(F * 8 + Phase));
        const FVector W = N * (6 * Size * (1 - F));
        const Color Tint = Colors.Flame.CopyWithNewOpacity((1 - F) * .79f);
        Ink.Quad(Prev - Width, Prev + Width, Q + W, Q - W, Tint, Tint);
        if (J % 3 == 0)
            Glint(Ink, Q + N * ((J == 6 ? -9 : 8) * Size), D * Size * 4, N * Size * 1.7, Colors.Flame);
        Prev = Q;
        Width = W;
    }
    Wisp(Ink, Glow, Head, N * (10 * Size), (Y * .23 - D) * (11 * Size), Colors, Phase, 1);
}

void FGhostPaint::Execution(FVector Center, float Size, const FReapedSoul& Soul, FSurface& Face,
                            const FAtlasRect& Skull) const
{
    using namespace GhostArt;
    const int32 Age = NowMs - Soul.StartMs;
    if (!Soul.InstantDeath || Age < 0 || Age >= ExecutionMs)
        return;

    const FVector R = X * Size, U = Y * Size;
    const Color Blood(.95f, .015f, .045f), Core(1, .85f, .66f);
    // Two cuts close on the victim in quick succession, beneath the departing soul.
    for (int32 Sign : {-1, 1})
    {
        const int32 Elapsed = Age - (Sign > 0 ? 55 : 0);
        if (Elapsed < 0 || Elapsed >= 355) continue;
        const float Sweep = FMath::SmoothStep(0.f, 95.f, float(Elapsed));
        const float A = 1 - FMath::SmoothStep(90.f, 355.f, float(Elapsed));
        const FVector D = R * (.72f * Sign) + U * .69f;
        const FVector N = U * (.72f * Sign) - R * .69f;
        const FVector P = Center + D * (16 * (1 - Sweep));
        const FVector Length = D * (17 + 29 * Sweep);
        Glint(Glow, P, Length * 1.1, N * (12 * A), Blood.CopyWithNewOpacity(A * .8f));
        Glint(Ink, P, Length, N * (5.4f * A), Color(.12f, .003f, .035f, A));
        Glint(Ink, P, Length * .96, N * (3.8f * A), Blood.CopyWithNewOpacity(A));
        Glint(Ink, P, Length * .86, N * (1.65f * A), Core.CopyWithNewOpacity(A));
    }

    ExecutionSkull(Center, Size, Soul.StartMs, Face, Skull);
}

void FGhostPaint::ExecutionSkull(FVector Center, float Size, int32 ContactMs, FSurface& Face,
                                 const FAtlasRect& Skull) const
{
    using namespace GhostArt;
    const int32 Age = NowMs - ContactMs;
    if (Age < 0 || Age >= ExecutionMs) return;
    const FVector R = X * Size, U = Y * Size;
    const Color Blood(.95f, .015f, .045f), Core(1, .85f, .66f);
    const float Pop = FMath::SmoothStep(0.f, 115.f, float(Age));
    const float Fade = FMath::SmoothStep(410.f, float(ExecutionMs), float(Age));
    const float A = (1 - Fade) * (.45f + .55f * Pop);
    const float Width = (21 + 22 * Pop - 7 * FMath::SmoothStep(115.f, 210.f, float(Age))) * (1 - Fade * .42f);
    const FVector Mark = Center + U * (38 + 9 * Pop + Age * .014f);
    Glow.Disc(Mark, R * Width, U * (Width * .83), Blood.CopyWithNewOpacity(.92f * A), Color::Transparent);
    Face.Plate(Mark - U * (Width * .5), R * Width, U * Width, Skull, Color(1, .86f, .91f, A));
    for (int32 Sign : {-1, 1})
    {
        const FVector Eye = Mark + R * (Sign * Width * .155f);
        Glint(Glow, Eye, R * (Width * .42f), U * 2.6, Blood.CopyWithNewOpacity(A));
        for (int32 I = 0; I < (Mobile ? 2 : 4); ++I)
        {
            const float T = FMath::Clamp((Age - 35.f - 32 * I) / 440.f, 0.f, 1.f);
            if (T <= 0 || T >= 1) continue;
            const FVector Ray = R * Sign + U * (.38f * I - .48f);
            const FVector P = Mark + Ray * (12 + T * (12 + 4 * I)) + U * (9 * T * T);
            const float K = FMath::Sin(PI * T);
            Glint(Ink, P, Ray * (5 * K), U * (2 * K), Blood.CopyWithNewOpacity(K));
            Glint(Glow, P, Ray * (3 * K), U * K, Core.CopyWithNewOpacity(K));
        }
    }
}

void FGhostPaint::ReapedSoul(FVector Center, float Size, const FReapedSoul& Soul) const
{
    using namespace GhostArt;
    const int32 Age = NowMs - Soul.StartMs;
    if (Age < 0 || Age >= Soul.LifetimeMs)
        return;

    const float T = float(Age) / Soul.LifetimeMs;
    const float Rise = FMath::SmoothStep(0.f, .14f, T);
    const float Fade = FMath::SmoothStep(.76f, 1.f, T);
    const float Alpha = (.32f + .68f * Rise) * (1 - Fade);
    const float Sign = (Soul.Serial & 1) ? -1.f : 1.f;
    const float Phase = T * Turn * 1.35f;
    const FVector R = X * Size, U = Y * Size;
    const FVector Head = Center + U * (T * (113 - 38 * T)) + R * (Sign * 9 * Rise * FMath::Sin(Phase));
    const float Scale = (.28f + .72f * Rise) * (1 - .66f * Fade);
    const FVector Wide = R * (Scale * 8.5f), Tall = U * (Scale * 9.f);
    const Color Rim(.015f, .26f, .34f, .92f * Alpha), Mist(.10f, .86f, .92f, .87f * Alpha);
    const Color Light(.78f, 1.f, .98f, .97f * Alpha);
    Glow.Disc(Head, Wide * 2.6, Tall * 2.8, Mist.CopyWithNewOpacity(.65f * Alpha), Color::Transparent);

    // One continuous ribbon. Delay the curl towards the tip so it trails each change of direction.
    const int32 Steps = Mobile ? 9 : 15;
    const float Length = FMath::Min(31.f * Scale, T * 113.f);
    FVector Prev = Head;
    float Width = 1;
    for (int32 I = 1; I <= Steps; ++I)
    {
        const float F = float(I) / Steps;
        const float Curl = F * FMath::Sin(Phase * 1.6f - F * 6.f);
        const FVector P = Head - U * (Length * F) + Wide * (Sign * 1.2f * Curl);
        const float W = (1 - F) * (1 - .38f * F);
        auto Strip = [&](float K, Color Tint)
        {
            Ink.Quad(Prev - Wide * (Width * K), Prev + Wide * (Width * K),
                     P + Wide * (W * K), P - Wide * (W * K),
                     Tint.CopyWithNewOpacity(Tint.A * (1 - F + 1.f / Steps)), Tint.CopyWithNewOpacity(Tint.A * (1 - F)));
        };
        Strip(1, Rim);
        Strip(.86f, Mist);
        Strip(.51f, Light);
        Prev = P;
        Width = W;
    }
    Ink.Disc(Head, Wide, Tall, Rim, Rim, 18);
    Ink.Disc(Head + Tall * .04, Wide * .87, Tall * .9, Light, Mist, 18);
    for (int32 Side : {-1, 1})
        Ink.Disc(Head + Wide * (.33 * Side) + Tall * .09, Wide * .13, Tall * .25,
                 Color(.01f, .05f, .13f, Alpha), Rim, 9);
    for (int32 I = 0; I < (Mobile ? 3 : 5); ++I)
    {
        const float F = FMath::Frac(T * 2 + I * .41f);
        const float A = FMath::Sin(PI * F) * Alpha * Rise;
        const float Drift = ((I & 1) ? -1.f : 1.f) * (7 + F * 8 + Fade * 10);
        const FVector P = Head + R * Drift + U * (F * 26 - 18 + Fade * 9);
        Glint(Ink, P, R * (A * 1.65f), U * (A * 3.f), Light.CopyWithNewOpacity(A));
    }
}

// Contact can lag the side change when a ranged hit kills the wraith. Follow the
// visual event so the new soldier flashes exactly when the first strand reaches it.
float FGhostPaint::PossessionFlash(int32 Serial, TConstArrayView<FSpiritLink> Links) const
{
    for (const auto& Link : Links)
        if (Link.Possession && Link.Target == Serial)
        {
            const float Age = NowMs - Link.StartMs - ArrivalMs;
            return FMath::SmoothStep(0.f, 46.f, Age) * (1 - FMath::SmoothStep(94.f, 360.f, Age));
        }
    return 0;
}

// 1040 has no projectile sprite. A dark plume divides into translucent currents that
// converge on the victim. Sample every strand from the same clock, including the trailing end.
void FGhostPaint::Possession(FVector Source, FVector Target, float Size, int32 Age) const
{
    using namespace GhostArt;
    const Color Smoke(.016f, .002f, .046f), Violet(.34f, .042f, .76f), Lilac(.77f, .40f, 1.f);
    const FVector R = X * Size, U = Y * Size;
    Target -= U * 8;
    const float Phase = Age * .009f;
    const float Distance = (Target - Source).Size() / Size;
    const float Arc = FMath::Clamp(Distance * .24f, 27.f, 62.f);
    const float Direction = (Target - Source).Dot(X) < 0 ? -1.f : 1.f;
    auto Fog = [&](FVector P, float Radius, float A)
    {
        Ink.Disc(P, R * Radius, U * (Radius * 1.18), Smoke.CopyWithNewOpacity(A), Smoke.CopyWithNewOpacity(0), 10);
    };
    // Lift wisps off the fading body. They narrow as the moving stream takes over.
    if (Age < 360)
    {
        const float T = Age / 360.f;
        const float Lift = FMath::Sin(PI * T);
        Glow.Disc(Source + U * (12 * T), R * 37, U * 48, Violet.CopyWithNewOpacity(.52f * Lift),
                  Color::Transparent, 14);
        for (int32 J = 0; J < (Mobile ? 6 : 9); ++J)
        {
            const float A = J * 2.4f + Phase;
            const FVector P = Source + R * (FMath::Sin(A) * 23 * (1 - T) + Direction * 15 * T * T) +
                U * ((J % 4) * 9 - 25 + T * 49);
            Fog(P, 17 + 9 * T, .74f * Lift);
            Glow.Disc(P, R * 8, U * 17, Violet.CopyWithNewOpacity(.68f * Lift), Color::Transparent, 9);
            Glow.Disc(P + U * 4, R * 2.6, U * 10, Lilac.CopyWithNewOpacity(.58f * Lift), Color::Transparent, 7);
        }
    }

    if (Age >= 40 && Age < 650)
    {
        // Blend across the width as well as down the length. The outer edges are fully transparent.
        auto Ribbon = [](FSurface& Layer, FVector P, FVector W, Color C, int32& Last)
        {
            const Color Clear = C.CopyWithNewOpacity(0);
            const int32 K = Layer.Add(P - W, Clear);
            Layer.Add(P, C);
            Layer.Add(P + W, Clear);
            if (Last >= 0)
                for (int32 J = 0; J < 2; ++J)
                {
                    Layer.Face(Last + J, K + J, K + J + 1);
                    Layer.Face(Last + J, K + J + 1, Last + J + 1);
                }
            Last = K;
        };
        const int32 Steps = Mobile ? 14 : 24;
        for (int32 Strand = 0; Strand < (Mobile ? 3 : 5); ++Strand)
        {
            const float Travel = float(Age - 40 - Strand * 13) / (ArrivalMs - 40);
            const float Head = FMath::Min(1.f, Travel);
            const float Tail = FMath::Max(0.f, (Age - 220 - Strand * 13) / 375.f);
            if (Head <= Tail)
                continue;
            const float Life = FMath::SmoothStep(0.f, .18f, Head) * FMath::SmoothStep(0.f, .42f, 1 - Tail);
            const float Curl = Phase + 2.4f * Strand;
            int32 LastInk = INDEX_NONE, LastGlow = INDEX_NONE;
            for (int32 I = 0; I <= Steps; ++I)
            {
                const float F = float(I) / Steps;
                const float T = FMath::Lerp(Tail, Head, F);
                const float Bend = 4 * T * (1 - T);
                const float Swirl = T * 9 - Curl;
                const float Drift = (Strand ? 9.f + Strand : 2.f) * FMath::Sin(Swirl) * Bend;
                const FVector Base = FMath::Lerp(Source, Target, T) + U * (Arc * Bend) +
                    R * (Direction * Bend * 2 * FMath::Cos(Swirl));
                const FVector Tangent = Target - Source + U * (4 * Arc * (1 - 2 * T));
                const FVector N = (U * Tangent.Dot(X) - R * Tangent.Dot(Y)).GetSafeNormal(UE_SMALL_NUMBER, X) * Size;
                const FVector P = Base + N * Drift;
                const float Fade = Life * FMath::Sqrt(FMath::Max(0.f, FMath::Sin(PI * F))) * (.28f + F);
                const float Width = (Strand ? 7.f : 22.f) * Fade * (1 + .15f * FMath::Cos(Swirl * 2));
                Ribbon(Ink, P, N * Width, Smoke.CopyWithNewOpacity(.92f * Fade), LastInk);
                Ribbon(Glow, P, N * (Width * (Strand ? .64f : .48f)),
                       (Strand ? Violet : Lilac).CopyWithNewOpacity((Strand ? .94f : .83f) * Fade), LastGlow);
                if (!Strand || !(I % 4))
                    Glow.Disc(P, R * (Width * .95), U * Width, Violet.CopyWithNewOpacity(.15f * Fade),
                              Color::Transparent, 7);
                if (Strand && I && I % 5 == 0)
                {
                    const FVector Dust = P + N * (12 * FMath::Cos(Curl + I) * (1 - F));
                    Glow.Disc(Dust, R * 2.4, U * 2.4, Lilac.CopyWithNewOpacity(Fade * .91f), Color::Transparent, 6);
                }
            }
        }
    }
    // Two coils sweep around the silhouette and contract into the chest.
    if (Age > 378)
    {
        const float T = (Age - 378) / 472.f;
        const float A = FMath::Sin(PI * T);
        const float Radius = 38 * (1 - FMath::SmoothStep(.34f, 1.f, T));
        const int32 Count = Mobile ? 18 : 28;
        Glow.Disc(Target + U * 6, R * 48, U * 53, Violet.CopyWithNewOpacity(.32f * A), Color::Transparent, 16);
        FVector Prev = FVector::ZeroVector;
        float PrevLight = 0;
        for (int32 J = 0; J < Count; ++J)
        {
            const float F = float(J) / Count;
            const float Angle = F * 2 * GhostArt::Turn + 7 * T;
            const FVector Q = Target + R * (Radius * FMath::Cos(Angle)) +
                U * (Radius * (F * 1.56 - .8 + .25f * FMath::Sin(Angle)));
            const float Light = A * (1 - T) * FMath::Sin(PI * F) * (.65f + .35f * FMath::Cos(Angle));
            if (J > 0)
            {
                const FVector Span = U * (1.4 + A * 1.4);
                for (int32 Sign : {-1, 1})
                    Glow.Quad(Prev, Q, Q + Span * Sign, Prev + Span * Sign,
                              Violet.CopyWithNewOpacity((PrevLight + Light) * .55f), Color::Transparent);
            }
            Prev = Q;
            PrevLight = Light;
            Fog(Q, 10 + 6 * A, .49f * A * (1 - T));
            Glow.Disc(Q, R * 12, U * 10, Violet.CopyWithNewOpacity(.78f * A * (1 - T)), Color::Transparent, 9);
            Glow.Disc(Q, R * 3.4, U * 3, Lilac.CopyWithNewOpacity(A * (1 - T)), Color::Transparent, 7);
        }
    }
}

void FGhostPaint::Link(FVector Source, FVector Target, float Size, const FSpiritLink& Event) const
{
    using namespace GhostArt;
    const int32 Age = NowMs - Event.StartMs;
    if (Age < 0 || Age >= 850)
        return;
    const FVector R = X * Size, U = Y * Size;
    if (Event.Possession)
    {
        Possession(Source, Target, Size, Age);
        return;
    }
    // Buff 118: an inward-moving violet stamp, with the same lock motif as the status badge.
    if (Age >= 450)
        return;
    const float T = Age / 450.f;
    const float Opacity = 1 - FMath::SmoothStep(.51f, 1.f, T);
    const float Radius = 16 + 10 * (1 - FMath::SmoothStep(0.f, .38f, T));
    const FVector P = Target - U * 5;
    const auto Rim = Purple.Flame.CopyWithNewOpacity(Opacity);
    const auto Light = Purple.Heart.CopyWithNewOpacity(Opacity);
    const auto Dark = Purple.Edge.CopyWithNewOpacity(Opacity);
    Glow.Disc(P, R * Radius * 1.8, U * Radius * 1.8, Rim.CopyWithNewOpacity(Opacity * .58f), Color::Transparent);
    auto Dir = [&](float A) { return R * FMath::Cos(A) + U * FMath::Sin(A); };
    for (int32 J = 0; J < 24; ++J)
    {
        if (J % 6 == 5)
            continue;
        const auto A = Dir(T + J * GhostArt::Turn / 24), B = Dir(T + (J + 1) * GhostArt::Turn / 24);
        Ink.Quad(P + A * Radius, P + B * Radius, P + B * (Radius - 2), P + A * (Radius - 2), Light, Rim);
        if (!(J % 6))
            Glint(Ink, P + A * Radius, A * 4, Dir(T + J * GhostArt::Turn / 24 + PI / 2) * 2.5, Light);
    }
    const FVector Lock = P - U * 2;
    Ink.Disc(P + U * 4, R * 6.3, U * 7.4, Light, Rim, 12);
    Ink.Disc(P + U * 4, R * 3.7, U * 4.8, Dark, Dark, 12);
    Ink.Quad(Lock - R * 9 + U * 5, Lock + R * 9 + U * 5, Lock + R * 9 - U * 7, Lock - R * 9 - U * 7, Dark, Dark);
    Ink.Quad(Lock - R * 7 + U * 4, Lock + R * 7 + U * 4, Lock + R * 7 - U * 6, Lock - R * 7 - U * 6, Light, Rim);
    Ink.Disc(Lock + U * .5, R * 2.2, U * 2.2, Dark, Dark, 9);
    Ink.Quad(Lock - R, Lock + R, Lock + R * 1.6 - U * 4.3, Lock - R * 1.6 - U * 4.3, Dark, Dark);
}

void FGhostPaint::Veil(FVector Center, float Size, bool Advanced, int32 Serial) const
{
    using namespace GhostArt;
    const auto& Palette = Advanced ? Purple : Cyan;
    const FVector R = X * Size, U = Y * Size;
    // A few cold embers under the hem signal the ethereal body even when physical enemies retarget.
    for (int32 J = 0; J < (Mobile ? 3 : 5); ++J)
    {
        const float Phase = FMath::Frac(NowMs * .00088f + J * .273f + Serial * .41f);
        const float A = FMath::Sin(Phase * PI);
        const FVector P = Center + R * ((J % 2 ? 1 : -1) * (14 + 6 * FMath::Cos(Phase * GhostArt::Turn + J)))
            + U * (Phase * 29 - 37);
        Glow.Disc(P, R * 4, U * 7, Palette.Flame.CopyWithNewOpacity(.48f * A), Color::Transparent, 7);
        Glint(Ink, P, R * A * 1.35, U * A * 3.5, Palette.Flame.CopyWithNewOpacity(A));
    }
}
}
