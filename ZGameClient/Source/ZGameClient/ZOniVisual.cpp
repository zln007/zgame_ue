#include "ZOniVisual.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
namespace YomiArt
{
using Color = FLinearColor;
const Color Black(.004f, .001f, .013f), Plum(.042f, .002f, .12f), Violet(.32f, .018f, .89f);
const Color Lilac(.93f, .43f, 1.f), Halo(.26f, .003f, .69f, .24f);
const Color Orchid(.79f, .024f, .81f), Ember(1.f, .135f, .25f);

struct FTracks
{
    TMap<FString,TArray<FOniBlade>> Clips;
    explicit FTracks(const TCHAR* Dir)
    {
        FString Json;
        FRow Set;
        const FString File = FPaths::ProjectContentDir() / TEXT("B/battleunits") / Dir / TEXT("effect/yomi.json");
        if (!FFileHelper::LoadFileToString(Json, *File) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Set) || !Set)
        {
            UE_LOG(LogTemp, Warning, TEXT("Missing blade sockets in %s"), *File);
            return;
        }
        for (const auto& Entry : Set->Values)
        {
            auto& Clip = Clips.Add(FString(*Entry.Key));
            for (const auto& Row : Entry.Value->AsArray())
            {
                const auto& A = Row->AsArray();
                if (A.Num() != 6)
                    return;
                Clip.Add({{A[0]->AsNumber(), A[1]->AsNumber()}, {A[2]->AsNumber(), A[3]->AsNumber()},
                              {A[4]->AsNumber(), A[5]->AsNumber()}});
            }
        }
    }
};

// A narrow strip with independently tapered ends. Width is perpendicular to the path at each sample.
template<typename Curve>
void Ribbon(FSurface& S, Curve At, FVector Axis, float Width, Color Start, Color End, int32 Steps)
{
    FVector P = At(0.f), W = FVector::ZeroVector;
    Color C = Start;
    for (int32 I = 1; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        const FVector Q = At(T);
        const FVector N = Axis.Cross(Q - P).GetSafeNormal() * (Width * FMath::Sqrt(4 * T * (1 - T)));
        const auto Shade = FMath::Lerp(Start, End, T);
        S.Quad(P - W, P + W, Q + N, Q - N, C, Shade);
        P = Q;
        W = N;
        C = Shade;
    }
}

// The removed fan starts just beyond the guard, follows the curved cutting edge
// and comes to a single point above it. Sweep coordinates are in blade space,
// so the trailing edge stays attached through the next two follow-through poses.
void SlashFan(const FOniPaint& Paint, FVector A, FVector B, FVector C, int32 Age, bool Enchanted, bool Cleave)
{
    if (Age < 0 || Age >= 148)
        return;
    const FVector Axis = Paint.X.Cross(Paint.Y).GetSafeNormal();
    const FVector Along = C - A, Up = Axis.Cross(Along);
    const float Fade = (1.f - FMath::SmoothStep(24.f,148.f,float(Age))) * (Cleave ? .68f : 1.f);
    const float Cut = FMath::SmoothStep(16.f,160.f,float(Age));
    const FVector Apex = A + Along * (.38 + .42 * Cut) + Up * (1.25 - .78 * Cut);
    const FVector Root = FMath::Lerp(A,C,.08 + .36 * Cut);
    auto Curve = [&](FVector P, FVector Control, float T)
    {
        return FMath::Lerp(FMath::Lerp(P,Control,T), FMath::Lerp(Control,Apex,T), T);
    };
    auto Outer = [&](float T) { return Curve(C, C + Along * .12 + Up * (.82 - .5 * Cut), T); };
    const FVector Bow = B - (A + C) * .5;
    const Color Cool(.32f,.63f,.98f), Silver(.86f,.97f,1.f);
    const Color Rim = Enchanted ? Violet : Cool;
    const Color Hot = Enchanted ? Lilac : Silver;
    const Color Fill = Enchanted ? Plum : Color(.63f,.82f,1.f);
    const int32 Steps = Paint.Mobile ? 12 : 22;
    // Four bands give the outer edge a bright bevel and feather the inside.
    int32 Last = INDEX_NONE;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        const float Alpha = Fade * (1.f - .47f * T);
        const FVector Outside = Outer(T);
        const FVector Inside = Curve(Root, Apex - Up * (.54 - .32 * Cut) + Along * .12, T);
        auto Band = [&](float V, Color Shade, float Opacity)
        {
            const FVector P = FMath::Lerp(Inside, Outside, V) + Bow * (4 * V * (1 - V) * FMath::Square(1 - T));
            return Paint.Ink.Add(P, Shade.CopyWithNewOpacity(Alpha * Opacity));
        };
        // Let the ground show through the steel trail. Keep the light on its leading edge.
        const int32 J = Band(0, Rim, Enchanted ? .16f : 0.f);
        Band(.12f, Fill, Enchanted ? .58f : .14f);
        Band(.62f, Fill, Enchanted ? .82f : .34f);
        Band(.9f, Rim, Enchanted ? .96f : .64f);
        Band(1, Hot, Enchanted ? 1.f : .9f);
        if (Last != INDEX_NONE)
            for (int32 K = 0; K < 4; ++K)
            {
                Paint.Ink.Face(Last + K, J + K, J + K + 1);
                Paint.Ink.Face(Last + K, J + K + 1, Last + K + 1);
            }
        Last = J;
    }
    const float Width = Paint.X.Size() * Fade;
    Ribbon(Paint.Glow, Outer, Axis, Width * 2.6f, Rim.CopyWithNewOpacity(.4f * Fade),
           Rim.CopyWithNewOpacity(.08f * Fade), Steps);
    Ribbon(Paint.Glow, Outer, Axis, Width * .77f, Color::White.CopyWithNewOpacity(Fade),
           Hot.CopyWithNewOpacity(.82f * Fade), Steps);
}

// Width and lateral displacement travel up the flame together. The hot side rolls around a
// darker hollow and the tip thins into a transparent thread instead of a solid spike.
void Lick(FSurface& S, FVector Base, FVector Across, FVector Rise, float Phase, bool Small)
{
    const int32 Steps = Small ? 7 : 14;
    int32 Last = INDEX_NONE;
    const float Bend = FMath::Sin(Phase * .57f);
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float V = float(I) / Steps, F = 1 - V;
        const float Wave = FMath::Sin(Phase - 8.4f * V);
        const float Curl = V * (.84f * Wave + Bend * .68f + .18f * FMath::Sin(2 * Phase - 13 * V));
        const FVector P = Base + Rise * V + Across * Curl;
        const FVector W = Across * (F * (.79f + .29f * FMath::Cos(Phase - V * 10)));
        const float Bright = FMath::Square(F);
        const auto Rim = FMath::Lerp(Violet, Orchid, Bright).CopyWithNewOpacity(FMath::Min(1.f, F * 2));
        const auto Hot = FMath::Lerp(Violet, Lilac, Bright).CopyWithNewOpacity(FMath::Min(1.f, F * 2.5f));
        const int32 J = S.Add(P - W * 1.32, Plum.CopyWithNewOpacity(0));
        S.Add(P - W * .64, Rim);
        S.Add(P + W * (.07 * Wave), Black.CopyWithNewOpacity(FMath::Min(.98f, F * 1.62f)));
        S.Add(P + W * .46, Hot);
        S.Add(P + W * 1.16, Violet.CopyWithNewOpacity(0));
        if (Last != INDEX_NONE)
            for (int32 K = 0; K < 4; ++K)
            {
                S.Face(Last + K, J + K, J + K + 1);
                S.Face(Last + K, J + K + 1, Last + K + 1);
            }
        Last = J;
    }
}

// Short fragments are solid at the center and violet around the edges.
void Tongue(FSurface& S, FVector Root, FVector W, FVector H, float Phase, float Alpha)
{
    auto Layer = [&](float Width, float Height, float Offset, Color Bottom, Color Top)
    {
        FVector P = Root + W * Offset, R = W * Width;
        auto C = Bottom.CopyWithNewOpacity(Alpha);
        for (int32 I = 1; I <= 7; ++I)
        {
            const float T = I / 7.f, V = T * Height;
            const float Curl = V * (.85f * FMath::Sin(Phase - 6.f * V) - .32f * FMath::Sin(Phase * .7f));
            const FVector Q = Root + H * V + W * (Curl + Offset * (1 - T));
            const FVector N = W * (Width * (1 - T) * (1 + T * .59f));
            const auto Shade = FMath::Lerp(Bottom, Top, T).CopyWithNewOpacity(Alpha * (1 - .28f * T));
            S.Quad(P - R, P + R, Q + N, Q - N, C, Shade);
            P = Q;
            R = N;
            C = Shade;
        }
    };
    Layer(1, 1, 0, Plum, Black);
    Layer(.78f, .85f, .07f, Violet, Plum);
    Layer(.47f, .68f, -.13f, Black, Black);
}
}

const FOniBlade* FOniBlade::Find(const FUnitSpec& Card, FUnitFrame Frame)
{
    static const YomiArt::FTracks Base(TEXT("oni_samurai")), General(TEXT("oni_samurai_v2"));
    if (Frame.Track < 0 || Frame.Track >= Card.TrackCount())
        return nullptr;
    const auto* Track = (Card.Dir == TEXT("oni_samurai_v2") ? General : Base).Clips.Find(Card.Action(Frame.Track));
    return Track && Track->Num() == Card.Ends(Frame.Track).Num() && Track->IsValidIndex(Frame.Index) ? &(*Track)[Frame.Index] : nullptr;
}

void FOniPaint::Blade(FVector TopLeft, float Density, const FUnitSpec& Card, FUnitFrame Frame,
                      const FSoldier& U, bool Enchanted, int32 ClockMs, int32 AttackMs) const
{
    using namespace YomiArt;
    const auto* Socket = FOniBlade::Find(Card, Frame);
    if (!Socket)
        return;
    const auto Point = [&](FVector2D P) { return TopLeft + (X * P.X - Y * P.Y) / Density; };
    const FVector A = Point(Socket->Guard), B = Point(Socket->Middle), C = Point(Socket->Tip);
    const bool General = Card.Dir == TEXT("oni_samurai_v2");
    if (!General && Frame.Strike)
        SlashFan(*this, A, B, C, AttackMs - Card.ImpactMs, Enchanted, U.Oni.Cleaved);
    if (!Enchanted)
        return;
    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    const float Time = ClockMs * .001f + U.Serial * .237f;
    // Both rituals time the ignition to the registered upright pose.
    const bool Ritual = Card.IsSkillTrack(Frame.Track);
    const float Duration = Ritual ? FMath::Max(1, Card.SkillClips[Frame.Track - 3].ReleaseMs) : 170.f;
    const float Rise = U.Oni.BladeStartMs < 0 ? 1.f : FMath::Clamp((ClockMs - U.Oni.BladeStartMs) / Duration, .06f, 1.f);
    const float Ignition = FMath::Sin(PI * Rise);
    const float Since = Frame.Strike ? AttackMs - Card.ImpactMs : 1000;
    const float Swing = 1 - FMath::SmoothStep(0.f, 175.f, FMath::Abs(Since));
    const bool Run = Frame.Track == 1;
    const auto Edge = [&](float T)
    {
        T *= Rise;
        return FMath::Lerp(A, C, T) + (B - (A + C) * .5) * (4 * T * (1 - T));
    };
    const int32 Segments = Mobile ? 9 : 15;
    // The silhouette stays black between the burning spine and the hairline cutting edge.
    const FVector Along = (C - A).GetSafeNormal() * Scale;
    const FVector Normal = Axis.Cross(Along) * (Socket->Tip.X < Socket->Guard.X ? -1 : 1);
    const auto Offset = [&](float T)
    {
        const FVector D = Edge(T + .01f) - Edge(T - .01f);
        const float Width = FMath::Sqrt(FMath::Max(0.f, 4 * T * (1 - T)));
        return Axis.Cross(D).GetSafeNormal() * (Scale * Width * (Socket->Tip.X < Socket->Guard.X ? -1.8 : 1.8));
    };
    const auto Spine = [&](float T) { return Edge(T) + Offset(T); };
    const auto Ridge = [&](float T) { return Edge(T) - Offset(T); };
    const FVector Trail = Ritual ? X * .65 + Y * .55 : Normal * .32 + Y * .68 - X * (Run ? .43 : .015);
    const float Power = (.82f + .46f * Ignition + .26f * Swing) * Rise;
    constexpr float Heights[] = {5.1f, 8.5f, 4.3f, 6.6f, 11.5f, 5.8f, 12.7f};
    for (int32 I = 0; I < 7; ++I)
    {
        const float Phase = Time * (8.1f + .42f * I) - I * 2.15f;
        const float T = .104f + .137f * I + .024f * FMath::Sin(Phase);
        const float Length = Heights[I] * (.98f + .26f * FMath::Sin(Phase)) * Power;
        const FVector W = Along * (Rise * (2.5 + .4 * FMath::Cos(Phase)));
        const FVector Root = Spine(T) - Normal * .6;
        Glow.Disc(Root + Trail * (Length * .32), Along * 4.8, Trail * Length, Halo, Color::Transparent, 8);
        Lick(Ink, Root, W, Trail * Length, Phase, Mobile);
        if (!Mobile && I % 3 != 0)
            Lick(Ink, Root + W * .55, W * .55, (Trail + Along * .32) * (Length * .52), Phase + 2, true);
    }
    Ribbon(Ink, Edge, Axis, Scale * 2.12f, Black, Black, Segments);
    Ribbon(Ink, Spine, Axis, Scale * .55f, Plum, Orchid, Segments);
    Ribbon(Ink, Ridge, Axis, Scale * .88f, Violet, Orchid, Segments);
    Ribbon(Glow, Ridge, Axis, Scale * .35f, Orchid, Lilac, Segments);
    for (int32 I = 0; I < (Mobile ? 3 : 5); ++I)
    {
        const float Phase = Time * 10 + I * 2.62f;
        const float T = .14f + I * .18f + .03f * FMath::Sin(Phase);
        Lick(Ink, Ridge(T) - Normal * .51, Along * (Rise * 1.66),
             (Normal + Along * .56) * (Power * (3.8 + FMath::Sin(Phase))), Phase, true);
    }
    for (int32 I = 0; I < (Mobile ? 4 : 9); ++I)
    {
        const float F = FMath::Frac(Time * (1.25f + .07f * I) + I * .618f);
        const float T = .12f + .86f * FMath::Frac(I * .38f + .2f);
        const FVector Drift = I % 3 ? Trail : -Normal * .55;
        const FVector Spark = Edge(T) + Drift * (3 + F * (I % 2 ? 15 : 11)) - Along * (F * F * 5);
        const float S = .35f * Rise * FMath::Sin(PI * F);
        Glow.Disc(Spark, (Along - Drift * .46) * (S * 3.4), Normal * S, Ember, Ember.CopyWithNewOpacity(.18f), 5);
    }
    Glow.Disc(Edge(1), X * (3 + 4 * Ignition), Y * (3 + 4 * Ignition), Halo, Color::Transparent, 9);

    if (Ritual)
    {
        const float Flash = 1 - FMath::SmoothStep(0.f, 145.f, FMath::Abs(ClockMs - U.SkillStartMs - Duration));
        Glow.Disc(C, X * (10 * Flash), Y * (2 * Flash), Lilac.CopyWithNewOpacity(Flash), Color::Transparent, 10);
        Glow.Disc(C, X * (1.7 * Flash), Y * (7 * Flash), Orchid.CopyWithNewOpacity(Flash), Color::Transparent, 10);
    }
}

void FOniPaint::Cleave(FVector Foot, int32 SinceContactMs) const
{
    using namespace YomiArt;
    // The last windup cel still holds the sword overhead. Reveal the sweep only on the
    // actual contact cel, already at the front rank, then carry the edge through the follow-through.
    const float Ms = SinceContactMs;
    if (Ms < 0 || Ms >= 280)
        return;
    const float Head = 1.f - .42f * FMath::Square(1.f - FMath::Min(1.f, Ms / 80.f));
    const float Tail = FMath::SmoothStep(74.f, 252.f, Ms);
    const float Travel = 1 - FMath::Square(1 - FMath::Clamp((Ms + 50) / 260, 0.f, 1.f));
    const float Fade = (.65f + .35f * FMath::SmoothStep(0.f, 30.f, Ms)) * (1 - FMath::SmoothStep(112.f, 252.f, Ms));
    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    // The leading edge first crosses the front rank at the hit frame, then curls back past the feet.
    auto Path = [&](float T)
    {
        float S, C;
        FMath::SinCos(&S, &C, 3.63f * T - .36f);
        const float Back = FMath::Square(FMath::Square(1 - T));
        return Foot + X * (12 + 10 * Travel + 3 * C + (38 + 17 * Travel) * S - 18 * Back)
                    + Y * (32 + 29 * C + 3 * S - 3 * T - 6 * Back);
    };
    auto Outward = [&](float T)
    {
        return Axis.Cross(Path(T + .005f) - Path(T - .005f)).GetSafeNormal() * Scale;
    };
    if (Fade > 0)
    {
        const int32 Steps = Mobile ? 22 : 38;
        const float Thickness = FMath::SmoothStep(0.f, .5f, Head - Tail) * (1.18f - .7f * Tail);
        auto Edge = [&](float T) { return Path(FMath::Lerp(Tail, Head, T)); };
        auto Inset = [&](float T, float Depth)
        {
            const float U = FMath::Lerp(Tail, Head, T);
            return Path(U) - Outward(U) * (Depth * Thickness * FMath::Sin(PI * T));
        };
        // Dark concave face, a hot violet bevel, and a thin separated arc of light.
        auto Face = [&](float T) { return Inset(T, 5.6f); };
        auto Bevel = [&](float T) { return Inset(T, 1.65f); };
        auto Echo = [&](float T) { return Inset(T, -3.6f); };
        const float W = Scale * Thickness;
        Ribbon(Ink, Face, Axis, 5.7f * W, Plum.CopyWithNewOpacity(.68f * Fade), Black.CopyWithNewOpacity(Fade), Steps);
        Ribbon(Ink, Bevel, Axis, 2.55f * W, Violet.CopyWithNewOpacity(Fade), Orchid.CopyWithNewOpacity(Fade), Steps);
        Ribbon(Glow, Edge, Axis, 4.2f * W, Halo.CopyWithNewOpacity(.18f * Fade), Halo.CopyWithNewOpacity(.33f * Fade), Steps);
        Ribbon(Glow, Edge, Axis, .87f * W, Orchid.CopyWithNewOpacity(Fade), Lilac.CopyWithNewOpacity(Fade), Steps);
        Ribbon(Glow, Echo, Axis, .33f * W, Violet.CopyWithNewOpacity(.3f * Fade), Lilac.CopyWithNewOpacity(.85f * Fade), Steps);
        const int32 Count = Mobile ? 8 : 14;
        for (int32 I = 0; I < Count; ++I)
        {
            const float T = (I + .5f) / Count;
            const float U = FMath::Lerp(Tail, Head, T);
            const FVector N = Outward(U), D = Axis.Cross(N);
            const float Strength = Fade * FMath::Min(1.f, Thickness) * FMath::Sin(PI * T);
            const float Length = (11 + (I * 7) % 12) * Strength;
            const FVector Trail = (D * .69 - N * .83 + Y * .35) * Length;
            Lick(Ink, Inset(T, 2.3f), D * (Strength * 4.2f), Trail, Ms * .025f + I * 2.3f, Mobile);
        }
        const float Flare = Fade * (1 - FMath::SmoothStep(10.f, 80.f, Ms));
        Glow.Disc(Path(Head), X * (8 * Flare), Y * (8 * Flare), Lilac, Color::Transparent, 10);
    }
    // Detached embers outlive the ribbon. Their motion is a pure function of attack time.
    const int32 Sparks = Mobile ? 10 : 21;
    for (int32 I = 0; I < Sparks; ++I)
    {
        const float T = .08f + .88f * FMath::Frac(.618034f * I);
        const float Life = (Ms - 52 * T) / (164 + I % 5 * 16);
        if (Life <= 0 || Life >= 1)
            continue;
        const FVector N = Outward(T);
        const FVector Drift = N * (6 + (I * 11) % 13) + Y * (5 + (I * 7) % 12);
        const FVector P = Path(T) + Drift * Life - Y * (Life * Life * 10);
        const float A = FMath::Sin(PI * Life);
        const FVector Ray = (Drift - Y * (Life * 20)).GetSafeNormal() * (Scale * A);
        Glow.Disc(P, Ray * (2 + I % 3), Axis.Cross(Ray) * .61, I % 3 ? Lilac : Ember,
                  Violet.CopyWithNewOpacity(.18f), 5);
    }
}

float FOniPaint::BlinkVisibility(int32 Age)
{
    // The landing stays on the original attack clock, including the 189 ms base-form contact.
    if (Age < 0 || Age >= 125)
        return 1.f;
    return FMath::SmoothStep(float(ArrivalMs), 125.f, float(Age));
}

namespace YomiArt
{
// Opposite sweeps on the same narrow ellipse bind the flames to the planted foot.
void BlinkRing(FSurface& Ink, FSurface& Glow, FVector Foot, FVector X, FVector Y, float Radius, float Alpha, float Phase)
{
    const auto Axis = X.Cross(Y).GetSafeNormal();
    const float Width = X.Size() * Alpha;
    Glow.Disc(Foot, X * (Radius * 1.32), Y * (Radius * .44), Halo.CopyWithNewOpacity(.72f * Alpha), Color::Transparent);
    for (float Sign : {-1.f, 1.f})
    {
        auto Ring = [&](float V)
        {
            const float Angle = Phase + 2.68f * V;
            return Foot + (X * FMath::Cos(Angle) + Y * (.23 * FMath::Sin(Angle))) * (Sign * Radius);
        };
        Ribbon(Ink, Ring, Axis, 2.3f * Width, Black.CopyWithNewOpacity(Alpha), Plum.CopyWithNewOpacity(Alpha), 14);
        Ribbon(Glow, Ring, Axis, .86f * Width, Violet.CopyWithNewOpacity(Alpha), Lilac.CopyWithNewOpacity(Alpha), 14);
    }
}
}

void FOniPaint::Depart(FVector Foot, int32 Age) const
{
    using namespace YomiArt;
    if (Age < 0 || Age >= TakeoffMs)
        return;
    const float T = float(Age) / TakeoffMs;
    const float Fold = FMath::SmoothStep(.04f, .78f, T);
    const float A = 1 - FMath::SmoothStep(.34f, 1.f, T);
    const FVector Base = Foot + Y * 2;
    BlinkRing(Ink, Glow, Base, X, Y, 20 - 15 * Fold, A, T * 4);
    // A violet silhouette closes into a narrow, crooked seam. Stray sparks follow the jump.
    const int32 Count = Mobile ? 5 : 9;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Side = 2.f * I / (Count - 1) - 1;
        const float R = Side * (18 - 15 * Fold) * A;
        const float Height = (22 + ((I * 11) % 19) + 16 * Fold) * A * (.32f + .68f * FMath::SmoothStep(0.f, .15f, T));
        const FVector Root = Base + X * R + Y * (A * (Side * Side * 4 - 1));
        const FVector Rise = Y * Height + X * ((-R * (.28 + Fold) + T * 17) * A);
        const FVector W = X * ((3.2 + Fold * 2) * A);
        Tongue(Ink, Root, W * 1.4, Rise, 8 * T + I * 2.4f, A * .9f);
        Lick(Ink, Root, W, Rise * .92, 10 * T + I * 2.4f, Mobile);
    }
    const float Flash = A * (.25f + .75f * FMath::Sin(PI * T));
    const FVector Core = Base + Y * (20 + 8 * Fold);
    Glow.Disc(Core, X * (14 * Flash), Y * (35 * Flash), Halo, Color::Transparent);
    Glow.Disc(Core, X * (1.6 * Flash), (Y + X * .21) * (34 * Flash), Lilac, Violet.CopyWithNewOpacity(0), 8);
    for (int32 I = 0; I < (Mobile ? 4 : 8); ++I)
    {
        const float F = FMath::Clamp((T - I * .042f) * 1.55f, 0.f, 1.f);
        const FVector P = Base + Y * (6 + (I * 13) % 38 + F * 4) + X * (F * (26 + (I % 3) * 10));
        const float Size = FMath::Sin(PI * F);
        Glow.Disc(P, X * (11 * Size), Y * (.83 * Size), Orchid, Violet.CopyWithNewOpacity(0), 6);
    }
}

void FOniPaint::Arrive(FVector Foot, int32 Age) const
{
    using namespace YomiArt;
    if (Age < ArrivalMs || Age >= EndMs)
        return;
    const float T = float(Age - ArrivalMs) / (EndMs - ArrivalMs);
    const float Open = 1 - FMath::Cube(1 - T);
    const float A = 1 - FMath::SmoothStep(.25f, 1.f, T);
    const float Flash = 1 - FMath::SmoothStep(.03f, .4f, T);
    const FVector Base = Foot + Y * 2;
    const FVector Core = Base + Y * 20;
    // The seam opens outwards at the landing, clearing the hands before the blade hits.
    Glow.Disc(Core, X * (14 * Flash), Y * (39 * Flash), Lilac.CopyWithNewOpacity(.88f), Color::Transparent, 12);
    Glow.Disc(Core, X * (2 * Flash), (Y + X * .21) * (38 * Flash), Lilac, Orchid.CopyWithNewOpacity(0), 8);
    BlinkRing(Ink, Glow, Base, X, Y, 8 + 22 * Open, .76f * A, -T * 4);
    const auto Axis = X.Cross(Y).GetSafeNormal();
    for (float Sign : {-1.f, 1.f})
    {
        auto Wing = [&](float V)
        {
            return Base + X * (Sign * (4 + 23 * Open + 7 * FMath::Sin(PI * V))) +
                   Y * (V * (56 - 29 * Open) * A + Open * 5);
        };
        const float W = X.Size() * A * (1 - FMath::SmoothStep(.18f, .65f, T));
        Ribbon(Ink, Wing, Axis, W * 4.2f, Black.CopyWithNewOpacity(A), Plum.CopyWithNewOpacity(.72f * A), 13);
        Ribbon(Glow, Wing, Axis, W * 1.1f, Lilac.CopyWithNewOpacity(A), Violet.CopyWithNewOpacity(.45f * A), 13);
        for (int32 I = 0; I < (Mobile ? 3 : 5); ++I)
        {
            const float V = .05f + I * .16f;
            const FVector H = (Y * (13 + 6 * (I % 2)) + X * (Sign * (5 + I * 2))) * A;
            Lick(Ink, Wing(V), X * (Sign * A * 3.3), H, 10 * T + I * 2.7f, Mobile);
        }
        for (int32 I = 0; I < (Mobile ? 5 : 9); ++I)
        {
            const float F = FMath::Clamp((T - I * .022f) * 1.22f, 0.f, 1.f);
            const FVector D = X * (Sign * (16 + (I * 7) % 24)) + Y * (9 + (I * 13) % 40);
            const FVector P = Base + D * (1 - FMath::Square(1 - F)) - Y * (F * F * 12);
            const float S = FMath::Sin(PI * F);
            Glow.Disc(P, D * (.12 * S), Y * (.81 * S), I % 3 ? Orchid : Lilac, Violet.CopyWithNewOpacity(0), 6);
        }
    }
}

// Twin shadows form outside the caster's silhouette, then settle onto their formation slots.
void FOniPaint::Split(FVector Foot, int32 Age, bool Clone) const
{
    if (Age < 0 || Age >= 540)
        return;
    using namespace YomiArt;
    const float T = Age / 540.f;
    const float A = 1 - FMath::SmoothStep(.38f, 1.f, T);
    const float Wave = FMath::Sin(T * PI);
    const FVector Base = Foot + Y * 2;
    if (!Clone)
    {
        BlinkRing(Ink, Glow, Base, X, Y, 10 + 26 * (1 - A * (1 - T)), A, -T * 5);
        const auto Axis = X.Cross(Y).GetSafeNormal();
        for (float Side : {-1.f, 1.f})
        {
            auto SplitArc = [&](float V)
            {
                const float Bend = FMath::Sin(PI * V);
                return Base + X * (Side * ((12 + 20 * Wave) * Bend + T * 12)) + Y * (V * 54);
            };
            Ribbon(Ink, SplitArc, Axis, X.Size() * 2.6f * A, Black.CopyWithNewOpacity(A), Plum.CopyWithNewOpacity(A), 17);
            Ribbon(Glow, SplitArc, Axis, X.Size() * A, Orchid.CopyWithNewOpacity(A), Lilac.CopyWithNewOpacity(A), 17);
        }
    }
    else
    {
        for (int32 I = 0; I < (Mobile ? 3 : 6); ++I)
        {
            const float F = FMath::Frac(I * .618f + T * .5f);
            const FVector P = Base + Y * (5 + 37 * F);
            const FVector Streak = X * ((8 + (I % 3) * 5) * A);
            Glow.Disc(P - Streak, Streak, Y * (1.6 * A), I % 2 ? Orchid : Violet, Color::Transparent, 6);
        }
        Lick(Ink, Base + X * 8, X * (7 * A), (Y * 29 + X * 12) * A, T * 13, Mobile);
    }
}

// A soul rises from each actual contact, following an arched path back to the caster.
void FOniPaint::Soul(FVector From, FVector To, int32 Age, int32 Seed) const
{
    using namespace YomiArt;
    const float T = (Age - (Seed % 3) * 24) / 435.f;
    if (T < 0 || T >= 1)
        return;
    const float Head = T * (.5f + .5f * T);
    const float Tail = FMath::Max(0.f, Head - .5f * FMath::Sin(PI * T));
    const float A = FMath::Min(1.f, 1.4f * FMath::Sin(PI * T));
    const auto Axis = X.Cross(Y).GetSafeNormal();
    const float Height = 24 + (Seed % 4) * 6;
    auto Path = [&](float U)
    {
        return FMath::Lerp(From, To, U) + Y * (4 * U * (1 - U) * Height) +
            X * (FMath::Sin(U * 2 * PI) * (Seed % 2 ? 9 : -9));
    };
    auto Trail = [&](float V) { return Path(FMath::Lerp(Tail, Head, V)); };
    Ribbon(Ink, Trail, Axis, X.Size() * (3.4 * A), Plum.CopyWithNewOpacity(0), Violet.CopyWithNewOpacity(A), 15);
    Ribbon(Glow, Trail, Axis, X.Size() * (1.5 * A), Violet.CopyWithNewOpacity(.12f), Lilac.CopyWithNewOpacity(A), 15);
    const FVector P = Path(Head);
    const FVector D = (Path(Head - .02f) - P).GetSafeNormal() * (A * X.Size());
    const FVector W = Axis.Cross(D);
    Glow.Disc(P, X * (11 * A), Y * (11 * A), Orchid, Color::Transparent, 12);
    Tongue(Ink, P, W * 4, D * 12, T * 8 + Seed, A);
    Glow.Disc(P, W * 4, D * 5, Color::White, Violet, 9);
}

void FOniPaint::Aura(FVector Foot, int32 Age, int32 Remaining) const
{
    using namespace YomiArt;
    if (Age <= 0 || Remaining <= 0)
        return;
    const float T = (Age % AuraPeriodMs) / float(AuraPeriodMs);
    const float Cycle = 2 * PI * T;
    const float Power = FMath::SmoothStep(0.f, 340.f, float(Age)) * FMath::SmoothStep(0.f, 265.f, float(Remaining));
    const float Pulse = .93f + .07f * FMath::Sin(3 * Cycle);
    const float Flare = Power * Pulse;
    const FVector Root = Foot + Y * 3;
    const FVector Body = Root + Y * 24;
    const FVector Axis = X.Cross(Y).GetSafeNormal();
    // The continuous flame field is behind the actor. Only drifting flecks and short
    // electrical branches are geometric, so the envelope never oscillates in unison.
    Glow.Disc(Body, X * (44 * Flare), Y * (52 * Flare), Halo.CopyWithNewOpacity(.5f * Power), Color::Transparent, 16);
    for (float Sign : {-1.f, 1.f})
    {
        for (int32 I = 0; I < (Mobile ? 5 : 9); ++I)
        {
            const float F = FMath::Frac(2 * T + I * .618034f + .12f * Sign);
            const float S = FMath::Sin(PI * F) * Power;
            const FVector P = Root + X * (Sign * (20 + (I * 7) % 14 - F * 6)) + Y * (F * 76);
            Glow.Disc(P, X * (.59 * S), Y * ((1.5 + I % 4) * S), Lilac, Violet.CopyWithNewOpacity(.13f), 6);
        }
        const float Bolt = FMath::Frac(T * 2 + Sign * .16f);
        if (Bolt < .22f)
        {
            const float K = FMath::Sin(PI * Bolt / .22f) * Power;
            auto Arc = [&](float V)
            {
                const float Zig = FMath::Sin(24 * V + Cycle * 3) * 4;
                return Root + X * (Sign * (17 + 13 * FMath::Sin(V * PI) + Zig)) + Y * (V * 54 + Bolt * 18);
            };
            Ribbon(Ink, Arc, Axis, X.Size() * .84 * K, Violet, Orchid, 12);
            Ribbon(Glow, Arc, Axis, X.Size() * .34 * K, Lilac, Color::White, 12);
        }
    }
}

void FOniPaint::Mask(FVector Foot, int32 Age, int32 Remaining, FSurface& Faces, const FAtlasRect& Face) const
{
    using namespace YomiArt;
    if (Age < 0 || Remaining <= 0)
        return;
    const float Time = Age * .001f;
    const float Fade = FMath::SmoothStep(0.f, 300.f, float(Remaining));
    const float Power = FMath::SmoothStep(0.f, 425.f, float(Age)) * Fade;
    const float Pulse = FMath::SmoothStep(330.f, 490.f, float(Age)) * (1 - FMath::SmoothStep(790.f, 1210.f, float(Age))) * Fade;
    if (Pulse > 0)
    {
        const auto Center = Foot + Y * (32 + FMath::Min(1.f, (Age - 330) / 800.f) * 22);
        const float Size = 21 + 16 * Pulse;
        Glow.Disc(Center, X * Size, Y * Size, Halo.CopyWithNewOpacity(.88f * Pulse), Color::Transparent, 18);
        Faces.Plate(Center - Y * (Size * .5), X * Size, Y * Size, Face, Color(1, 1, 1, Pulse));
        BlinkRing(Ink, Glow, Foot + Y * 2, X, Y, 12 + 16 * Pulse, .41f * Pulse, Time * 5);
    }
    const float Phase = (Age % AuraPeriodMs) * (2 * PI / AuraPeriodMs);
    Glow.Disc(Foot + Y * 2, X * (25 + 3 * FMath::Cos(2 * Phase)), Y * 6, Halo.CopyWithNewOpacity(.73f * Power), Color::Transparent, 16);
    // Keep small motes circling the sides throughout the buff, clear of the eyes and HUD.
    for (int32 I = 0; I < (Mobile ? 10 : 18); ++I)
    {
        const float F = FMath::Frac((Age % AuraPeriodMs) / float(AuraPeriodMs) + I * .618034f);
        const float Angle = Phase + I * 2.4f;
        const float S = FMath::Sin(Angle), C = FMath::Cos(Angle);
        const float Radius = 16 + 4 * FMath::Sin(PI * F) + (I % 3) * 2;
        const FVector P = Foot + X * (C * Radius) + Y * (5 + F * 39 + 4 * S);
        const float A = FMath::Sin(PI * F) * Power * (.35f + .65f * FMath::Abs(C));
        const FVector D = (Y * 2.4 - X * (S * 2.5)) * A;
        const FVector W = X * (1.3 * A);
        Glow.Disc(P, X * (4.6 * A), Y * (5.1 * A), Violet, Color::Transparent, 7);
        Glow.Disc(P, W * .59, D * .8, Lilac, Violet.CopyWithNewOpacity(0), 6);
    }

}

void FOniPaint::Fire(FVector Foot, int32 Age, int32 Stacks, int32 Serial, FSurface& Layer, const FAtlasRect& Atlas) const
{
    using namespace YomiArt;
    if (Age < 0 || Stacks <= 0)
        return;
    // Preserve the fire's phase when another layer is added. Stagger victims of the same cleave.
    const int32 Phase = (Age % AuraPeriodMs + (Serial & 31) * 137) % AuraPeriodMs;
    const int32 Index = Phase * 36 / AuraPeriodMs;
    const auto Frame = Atlas.Part(Index % 9 * 192, Index / 9 * 160, 192, 160);
    const float Level = FMath::Clamp((Stacks - 1) / 3.f, 0.f, 1.f);
    const float Start = FMath::SmoothStep(0.f, 105.f, float(Age));
    const float H = (32 + Level * 18) * (.55f + .45f * Start);
    const float W = 54 + 8 * Level;
    // Two rising plumes flank the body. The clear middle leaves the face and weapon readable.
    Layer.Plate(Foot - Y * (H * .085), X * W, Y * H, Frame,
                Color(1, 1, 1, Start * (.86f + .14f * Level)), (Serial & 1) != 0);
    Glow.Disc(Foot + Y * 2, X * (W * .4), Y * 5, Halo.CopyWithNewOpacity(.48f * Start), Color::Transparent, 10);
    const float T = float(Phase) / AuraPeriodMs;
    for (int32 I = 0; I < (Mobile ? 4 : 7) + FMath::Min(4, Stacks); ++I)
    {
        const float F = FMath::Frac(T * (I % 3 ? 2 : 3) + I * .618034f);
        const float Drift = FMath::Sin(I * 2.4f + F * 5);
        const float Side = I % 2 ? 1 : -1;
        const FVector P = Foot + X * (Side * (W * .24 + 4 * Drift)) + Y * (3 + H * F * .92);
        const float S = Start * FMath::Sin(PI * F);
        Glow.Disc(P, X * (.7 * S), (Y + X * (.25 * Drift)) * (1.65 * S), Lilac, Violet.CopyWithNewOpacity(0), 6);
    }
}

// Three fast cuts only on the selected victim. Keep the white edge short and let the ink split apart.
void FOniPaint::Cuts(FVector At, int32 Age) const
{
    using namespace YomiArt;
    if (Age < 0 || Age >= 360)
        return;
    constexpr float Angles[] = { .54f, -.91f, .08f };
    const auto Axis = X.Cross(Y).GetSafeNormal();
    for (int32 I = 0; I < 3; ++I)
    {
        const float T = (Age - I * 43) / 184.f;
        if (T < 0 || T >= 1)
            continue;
        const FVector D = X * FMath::Cos(Angles[I]) + Y * FMath::Sin(Angles[I]);
        const FVector N = Axis.Cross(D);
        const float A = 1 - FMath::SmoothStep(.22f, 1.f, T);
        const float Length = I == 2 ? 46 : 35;
        const float Front = FMath::Min(1.f, .18f + T * 5.4f);
        auto Trace = [&](float V)
        {
            return At + D * (Length * FMath::Lerp(-1 + 1.75f * T * T, Front, V)) + N * (I * 2 - 2);
        };
        const float W = X.Size() * A;
        Ribbon(Ink, Trace, Axis, 3.7f * W, Black.CopyWithNewOpacity(A), Plum.CopyWithNewOpacity(A), 10);
        Ribbon(Ink, Trace, Axis, 2.2f * W, Violet.CopyWithNewOpacity(A), Orchid.CopyWithNewOpacity(A), 10);
        Ribbon(Glow, Trace, Axis, .77f * W, Lilac.CopyWithNewOpacity(A), Color::White.CopyWithNewOpacity(A), 10);
        Glow.Disc(Trace(1), D * (7 * A), N * (1.3 * A), Lilac, Color::Transparent, 8);
    }
    const float F = Age / 360.f;
    const float Fade = 1 - F;
    Glow.Disc(At, X * (18 * Fade), Y * (18 * Fade), Lilac.CopyWithNewOpacity(Fade), Color::Transparent);
    for (int32 I = 0; I < (Mobile ? 6 : 13); ++I)
    {
        const FVector D = X * FMath::Cos(I * 2.4f) + Y * FMath::Sin(I * 2.4f);
        const FVector N = Axis.Cross(D);
        const FVector P = At + D * ((1 - Fade * Fade) * (19 + (I * 7) % 24)) - Y * (F * F * 10);
        Ink.Quad(P - D * (6 * Fade), P - N * Fade, P + D * (3 * Fade), P + N * Fade, Violet, Lilac);
    }
}

namespace YomiArt
{
// The pressure front outruns the fireball. Hot lobes roll out, cool to plum smoke,
// and leave the middle hollow as the last pieces travel beyond the ring.
void Detonate(FSurface& Ink, FSurface& Glow, FVector At, FVector X, FVector Y, int32 Age, bool Mobile)
{
    if (Age < 0 || Age >= 680)
        return;
    const float T = Age / 680.f;
    const float Flash = 1 - FMath::SmoothStep(26.f, 166.f, float(Age));
    const float Heat = 1 - FMath::SmoothStep(85.f, 330.f, float(Age));
    const float Wave = 1 - FMath::SmoothStep(45.f, 285.f, float(Age));
    const float Eject = 1 - FMath::Cube(1 - FMath::Min(1.f, Age / 270.f));
    const float Radius = 9 + 62 * Eject;
    const auto Axis = X.Cross(Y).GetSafeNormal();
    auto Dir = [&](float Angle) { return X * FMath::Cos(Angle) + Y * (.83 * FMath::Sin(Angle)); };
    if (Wave > 0)
    {
        for (int32 I = 0; I < 6; ++I)
        {
            auto Arc = [&](float V) { return At + Dir((I + V * .95f) * (PI / 3)) * Radius; };
            const float Width = X.Size() * Wave * (3.3f - Eject * 2);
            Ribbon(Ink, Arc, Axis, Width * 1.7f, Violet.CopyWithNewOpacity(Wave), Plum.CopyWithNewOpacity(Wave), 9);
            Ribbon(Glow, Arc, Axis, Width * .72f, Lilac.CopyWithNewOpacity(Wave), Orchid.CopyWithNewOpacity(Wave), 9);
        }
    }
    const int32 Lobes = Mobile ? 9 : 14;
    for (int32 I = 0; I < Lobes; ++I)
    {
        const float Angle = I * (2 * PI / Lobes) + .16f * FMath::Sin(I * 3.7f) + .14f * T;
        const float F = FMath::Clamp((T - .012f * (I % 4)) / (.75f + .06f * (I % 5)), 0.f, 1.f);
        if (F <= 0 || F >= 1)
            continue;
        const float Expand = 1 - FMath::Pow(1 - F, 7.f);
        const float Size = (13 + (I * 7) % 13) * Expand * (1 - F * F);
        const auto D = Dir(Angle);
        const auto P = At + D * ((23 + (I * 13) % 21) * Expand) + Y * (21 * F * F);
        const float Alpha = 1 - FMath::SmoothStep(.41f, 1.f, F);
        const auto Smoke = FMath::Lerp(Black, Plum, .28f * Heat).CopyWithNewOpacity(Alpha * .92f);
        Ink.Disc(P, X * Size, Y * Size, Smoke, Black.CopyWithNewOpacity(Alpha * .68f), 11);
        Ink.Disc(P - D * (Size * .25), X * (.89 * Size), Y * (.83 * Size),
                 FMath::Lerp(Plum, Lilac, Heat).CopyWithNewOpacity(Alpha), Violet.CopyWithNewOpacity(.79f * Heat), 11);
        if (Heat > 0)
        {
            const FVector N = Axis.Cross(D);
            Lick(Ink, P - D * 3, N * (Size * .4), (D + Y * .21) * (Size * 1.52 * Heat), Angle * 5 + 13 * T, true);
        }
    }
    const float Core = (8 + Eject * 35) * Heat;
    if (Core > 0)
    {
        Ink.Disc(At, X * Core, Y * (.91 * Core), Lilac.CopyWithNewOpacity(Heat), Violet.CopyWithNewOpacity(0), 20);
        Glow.Disc(At, X * (Core * 1.55), Y * (Core * 1.55), Color(1,.55,1,Heat), Orchid.CopyWithNewOpacity(0), 20);
    }
    if (Flash > 0)
    {
        for (int32 I = 0; I < 11; ++I)
        {
            const auto D = Dir(I * 2.4f + .13f);
            const auto N = Axis.Cross(D);
            const auto Point = At + D * ((30 + (I * 13) % 44) * Flash);
            const auto W = N * (Flash * 6);
            Glow.Quad(At, At + W, Point, At - W, Color::White, Lilac.CopyWithNewOpacity(Flash));
        }
        Glow.Disc(At, X * (83 * Flash), Y * (6 * Flash), Color::White, Lilac.CopyWithNewOpacity(0), 12);
    }
    for (int32 I = 0; I < (Mobile ? 15 : 31); ++I)
    {
        const float F = FMath::Min(1.f, T * (1 + .12f * (I % 6)));
        if (F >= 1)
            continue;
        const FVector D = Dir(I * 2.4f), N = Axis.Cross(D);
        const float Life = 1 - F;
        const FVector P = At + D * ((1 - Life * Life * Life) * (54 + I * 17 % 45)) - Y * (F * F * 42);
        const FVector Flight = D * (13 * Life) - Y * (F * 5);
        const FVector W = N * (Life * (I % 3 ? 1.6 : 3.6));
        Ink.Quad(P - Flight, P - W, P + Flight * .46, P + W, Plum.CopyWithNewOpacity(Life), Black.CopyWithNewOpacity(Life));
        Glow.Disc(P, Flight * 1.4, W * .86, (I % 4 ? Lilac : Ember).CopyWithNewOpacity(Life), Violet.CopyWithNewOpacity(0), 6);
    }
}
}

void FOniPaint::Burst(FVector At, int32 Age, bool Blast) const
{
    using namespace YomiArt;
    if (Blast)
        return Detonate(Ink, Glow, At, X, Y, Age, Mobile);
    const float F = Age / 270.f;
    if (F < 0 || F >= 1)
        return;
    const float A = 1 - F;
    constexpr int32 Count = 4;
    const float Radius = 16 * (1 - A * A);
    const FVector Slash = X + Y * .57;
    const FVector Across = Y - X * .57;
    const auto Flash = Lilac.CopyWithNewOpacity(A);
    Glow.Disc(At, X * (Radius + 9), Y * (Radius + 9), Flash, Color::Transparent);
    const float Reach = 19.f * A;
    Ink.Quad(At - Slash * Reach, At - Across * (Reach * .13), At + Slash * Reach, At + Across * (Reach * .13),
             Violet.CopyWithNewOpacity(A), Flash);
    Glow.Disc(At, Slash * Reach, Across * (Reach * .08), Flash, Color::Transparent, 8);
    for (int32 I = 0; I < Count; ++I)
    {
        const float Angle = 2 * PI * I / Count + F * .32f + .31f * FMath::Sin(I * 5.4f);
        const FVector D = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
        const FVector W = Y * FMath::Cos(Angle) - X * FMath::Sin(Angle);
        const FVector P = At + D * ((Radius + 5) * (.55 + .19 * (I % 3))) + Y * (F * 7);
        Tongue(Ink, P, W * (A * 1.9), (D + Y * (.24 + F)) * (A * 8), I + F * 5, A);
    }
}
}
