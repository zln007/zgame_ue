#include "ZTowerVisual.h"
#include "ZTowerConstruction.h"

namespace ZGame
{
int32 FTowerCue::FlightMs() const
{
    // Mortar contact also starts a gameplay field, so both clocks share a whole tick.
    if (TowerId == 241) return FMortarFire::FlightTicks(Skill) * BattleTime::Ms;
    switch (Skill)
    {
    case 3013: return 110;
    case 3031: return 80;
    case 3064: return 165;
    case 3065: return 450;
    case 3066: return 315;
    case 0: break;
    default: return 0;
    }
    if (TowerId == 142) return 125;
    if (TowerId == 242) return 0;
    switch (TowerId / 100)
    {
    case 1: return 210;
    case 2: return 345;
    case 3: return 235;
    case 4: return 190;
    case 5: return 260;
    default: return 200;
    }
}

namespace TowerArt
{
using Color = FLinearColor;
const Color Dark(.015f, .009f, .028f), Gold(1, .58f, .08f), Cream(1, .96f, .64f), Ember(1, .135f, .016f);
const Color Blue(.12f, .55f, 1), Ice(.56f, .96f, 1), Jade(.075f, .96f, .54f), Violet(.68f, .20f, 1);
const Color Green(.49f, .94f, .075f), Scarlet(1, .025f, .09f);

// Keep the soul trails, orbiting charges and shots on the same painted features.
const FVector2D SoulOrb(185, 87), BellSkull(127, 140);

void Stroke(FSurface& Surface, FVector A, FVector B, FVector HalfWidth, Color Begin, Color End)
{
    Surface.Quad(A - HalfWidth, A + HalfWidth, B + HalfWidth, B - HalfWidth, Begin, End);
}

void Facet(FSurface& Surface, FVector At, FVector Across, FVector Along, Color Top, Color Bottom)
{
    Surface.Quad(At + Along, At + Across, At - Along, At - Across, Top, Bottom);
}

void Flare(FSurface& Surface, FVector At, FVector X, FVector Y, Color Tint, float Alpha)
{
    Surface.Disc(At, X, Y, Tint.CopyWithNewOpacity(Alpha), Color::Transparent, 10);
    const auto Core = Color::White.CopyWithNewOpacity(Alpha);
    const auto Rim = Tint.CopyWithNewOpacity(Alpha * .76f);
    Facet(Surface, At, X, Y * .12, Core, Rim);
    Facet(Surface, At, X * .09, Y * .74, Core, Rim);
}

// Broken rings fade towards their open ends. The radius and orientation are in world space.
void Halo(FSurface& Surface, FVector At, FVector X, FVector Y, Color Tint, float Phase,
          float Width = .09f, int32 Segments = 18)
{
    const auto Axis = [&](float A) { return X * FMath::Cos(A) + Y * FMath::Sin(A); };
    auto Last = Axis(Phase);
    for (int32 I = 1; I <= Segments; ++I)
    {
        const auto Next = Axis(Phase + I * (2.f * PI / Segments));
        const float Strength = FMath::Abs(FMath::Sin(I * (2.f * PI / Segments)));
        const auto Dye = Tint.CopyWithNewOpacity(Tint.A * Strength);
        Surface.Quad(At + Last, At + Last * (1 - Width), At + Next * (1 - Width), At + Next, Dye, Dye);
        Last = Next;
    }
}

void SparkFan(FSurface& Ink, FVector At, FVector X, FVector Y, Color Tint, float Life, int32 Count)
{
    const float Fade = 1 - Life;
    for (int32 I = 0; I < Count; ++I)
    {
        const float A = 2.4f * I + .42f;
        const FVector D = X * FMath::Cos(A) + Y * FMath::Sin(A);
        const FVector N = Y * FMath::Cos(A) - X * FMath::Sin(A);
        const auto Point = At + D * ((1 - Fade * Fade) * (16 + (I * 7 % 13))) - Y * (Life * Life * 13);
        Facet(Ink, Point, N * (1.7f * Fade), D * (6 * Fade), Cream.CopyWithNewOpacity(Fade),
              Tint.CopyWithNewOpacity(Fade));
    }
}

void Skull(FSurface& Ink, FVector P, FVector X, FVector Y, Color Tint)
{
    Ink.Disc(P, X * 6, Y * 5.5, Cream, Tint, 8);
    Ink.Quad(P - X * 4, P + X * 4, P + X * 3 - Y * 6.5, P - X * 3 - Y * 6.5, Cream, Tint);
    for (int32 S : {-1, 1})
    {
        const auto Eye = P + X * (S * 2.35);
        Facet(Ink, Eye, X * 1.7, Y * 2.2 + X * (.85 * S), Dark, Dark);
        Stroke(Ink, P + X * S - Y * 4, P + X * S - Y * 7, X * .4, Dark, Dark);
    }
}

Color Tone(int32 Tower)
{
    switch (Tower)
    {
    case 141: return Green;
    case 142: return Ember;
    case 341: return Ice;
    case 342: return Green;
    case 430: return Gold;
    case 441: return Cream;
    case 442: return Gold;
    case 541: return Jade;
    case 542: return Violet;
    default: break;
    }
    switch (Tower / 100)
    {
    case 2: return Ember;
    case 3: return Violet;
    case 4: return Ice;
    case 5: return Jade;
    default: return Gold;
    }
}

// Metal head, wood shaft and two cut feather vanes. The shaft follows the ballistic tangent.
void Arrow(FSurface& Ink, FVector Head, FVector D, FVector N, Color Tint, bool Heavy)
{
    const auto Tail = Head - D * (Heavy ? 34 : 28);
    const double Width = Heavy ? 2.3 : 1.7;
    Stroke(Ink, Tail, Head, N * Width, Dark, Dark);
    Stroke(Ink, Tail, Head, N * (Width * .5), Tint, Cream);
    for (int32 S : {-1, 1})
    {
        const FVector Wing = N * (Width * S * 2.3);
        Ink.Quad(Tail + D * 2, Tail - D * 2 + Wing, Tail + D * 6 + Wing * .8, Tail + D * 10,
                 Dark, Tint);
    }
    Facet(Ink, Head - D * 3, N * (Width * 2.55), D * 9, Dark, Dark);
    Facet(Ink, Head - D * 3, N * (Width * 1.85), D * 7, Cream, Tint);
}

// The spire fires a short pulse. Only the disintegration skill connects both endpoints.
void ArcaneBolt(const FTowerPaint& FX, FVector Start, FVector Tip, FVector D, FVector N)
{
    const Color Aqua(.008f, .38f, .54f), Cyan(.04f, .94f, 1.f);
    const FVector Span = (Tip - Start).GetClampedToMaxSize(34 * D.Size());
    const FVector Tail = Tip - Span;
    FX.Glow.Disc(Tip - Span * .5, Span * .5 + D * 11, N * 12, Cyan.CopyWithNewOpacity(.95f), Color::Transparent);

    // Round both ends of the cyan rim and white core, including the first frame at the lens.
    auto Stripe = [&](double Radius, Color Tint)
    {
        Stroke(FX.Ink, Tail, Tip, N * Radius, Tint, Tint);
        for (const auto& End : {Tail, Tip})
            FX.Ink.Disc(End, D * Radius, N * Radius, Tint, Tint, 10);
    };
    Stripe(3.8, Aqua);
    Stripe(3, Cyan);
    Stripe(1.65, Color::White);
}

// The bright filament and translucent edge share a curling centreline. The outer red
// flame breaks up earlier than the white-hot base, so small flames stay legible in motion.
void FireWisp(FSurface& Glow, FVector Base, FVector Axis, FVector Width, float Phase, float Alpha, int32 Steps)
{
    FVector Mid = Base, Half = Width;
    for (int32 I = 1; I <= Steps; ++I)
    {
        const float U = float(I) / Steps, V = 1 - U;
        const float Curl = FMath::Sin(Phase - 6 * U) + .48f * FMath::Sin(1.6f * Phase - 11 * U);
        const FVector Next = Base + Axis * U + Width * (U * Curl);
        const FVector Span = Width * (V * (1 + .3f * FMath::Sin(Phase - 9 * U)));
        const auto Hot = FMath::Lerp(Ember, Gold, V * V).CopyWithNewOpacity(Alpha * (.18f + .82f * V));
        const Color Edge(1, .055f, .002f, 0);
        Glow.Quad(Mid, Next, Next + Span, Mid + Half, Hot, Edge);
        Glow.Quad(Next, Mid, Mid - Half, Next - Span, Hot, Edge);
        Half = Span;
        Mid = Next;
    }
}

// Main rounds grow from radius 6.4 to 11.2. The mortar artwork uses a 10-unit core.
constexpr float CannonPower(int32 Level) { return .8f + .2f * (Level - 1); }
constexpr float MortarScale(bool Cluster) { return Cluster ? .62f : CannonPower(4) * .8f; }
constexpr float BlastScale(int32 Level) { return 1 + .16f * (Level - 1); }
constexpr double FireRadius = .45;
constexpr int32 FireSpreadMs = 180;
float FireSpread(int32 Age) { return FMath::SmoothStep(0.f, float(FireSpreadMs), float(Age)); }

// The shock front lies on the board. Only the smoke and sparks face the camera.
float CannonWave(const FTowerPaint& FX, FVector At, float T, int32 Level)
{
    const float Fade = 1 - T;
    const float Radius = 7 + 36 * (1 - Fade * Fade);
    const float Reach = Radius * BlastScale(Level);
    const auto Across = FX.X * Reach, Depth = FVector::ForwardVector * Reach;
    FX.Glow.Disc(At, Across, Depth, Ember.CopyWithNewOpacity(.22f * Level * Fade * Fade), Color::Transparent);
    Halo(FX.Glow, At, Across, Depth, Gold.CopyWithNewOpacity(Fade), T, .09f + .012f * (Level - 1),
         FX.Mobile ? 16 : 24);
    return Radius;
}

void MortarImpact(const FTowerPaint& FX, FVector At, float T, bool Cluster, int32 Seed)
{
    if (!Cluster) CannonWave(FX, At, T, 4);
    const double Scale = MortarScale(Cluster);
    const FVector X = FX.X * Scale, Y = FX.Y * Scale;
    const float Fade = 1 - T, Heat = Fade * Fade;
    FX.Glow.Disc(At, X * 49, Y * 36, Ember.CopyWithNewOpacity(Heat), Color::Transparent);
    FX.Glow.Disc(At, X * 26, Y * 17, Cream.CopyWithNewOpacity(Heat * Heat), Color::Transparent);
    FRandomStream Rng(Seed);
    const int32 Count = Cluster || FX.Mobile ? 8 : 20;
    for (int32 I = 0; I < Count; ++I)
    {
        const float DX = Rng.FRandRange(-65, 65), DY = Rng.FRandRange(30, 166);
        const auto P = At + X * (DX * T) + Y * (T * (DY - T * 126));
        if (I % 3 == 0)
        {
            const double R = 8 + 19 * T;
            FX.Ink.Disc(At + X * (DX * T * .6) + Y * (T * DY * .46), X * R, Y * R,
                        Color(.065f, .037f, .025f, .55f * Fade), Color::Transparent, 7);
        }
        if (T < .5f && I % 2 == 0)
            FireWisp(FX.Glow, At + X * (DX * .1), (X * DX + Y * DY) * (.44 * Heat),
                     X * (11 * Fade), I + T * 25, Heat, 5);
        if (P.Z > At.Z)
            Facet(FX.Glow, P, X * (1.7 * Fade), (X * DX + Y * (DY - 252 * T)) * (.055 * Fade),
                  Cream.CopyWithNewOpacity(Fade), Ember.CopyWithNewOpacity(Fade));
    }
}

// Shed embers stay on the earlier arc and drift independently of the core.
void MortarRound(const FTowerPaint& FX, FVector Head, FVector D, FVector N, FVector Start, FVector Delta,
                 FVector Arch, float U, int32 Age, bool Cluster, int32 Seed)
{
    const float Phase = Age * .043f + (Seed & 31);
    const double S = MortarScale(Cluster);
    D *= S;
    N *= S;
    const double Trail = FMath::Min(double(U), 100 * D.Size() / FMath::Max(1., Delta.Size()));
    const int32 Segments = FX.Mobile || Cluster ? 7 : 13;
    FVector Prev = Head, LastWidth = N * 10;
    for (int32 I = 1; I <= Segments; ++I)
    {
        const double T = double(I) / Segments, B = 1 - T, A = U - Trail * T;
        const FVector Axis = Start + Delta * A + Arch * (4 * A * (1 - A));
        const FVector P = Axis + N * (T * 4 * FMath::Sin(Phase - T * 11));
        const auto W = N * (B * (10 + 3 * FMath::Sin(Phase - T * 18)));
        const auto Flame = FMath::Lerp(Ember, Gold, B * B).CopyWithNewOpacity(B);
        for (int32 Side : {-1, 1})
        {
            const auto L = LastWidth * Side, R = W * Side;
            FX.Ink.Quad(Prev, P, P + R, Prev + L, Color(1,.23,.005,B), Color(.58,.018,.002,B * .65));
            FX.Glow.Quad(Prev, P, P + R * 1.65, Prev + L * 1.65, Flame, Ember.CopyWithNewOpacity(0));
            FX.Glow.Quad(Prev, P, P + R * .61, Prev + L * .61, Cream.CopyWithNewOpacity(B * B), Gold.CopyWithNewOpacity(0));
        }
        if (I % 2 && Trail > .01)
        {
            const auto Smoke = P + FX.Y * (S * T * 12);
            const auto Radius = 9 + T * 10;
            FX.Ink.Disc(Smoke, D * Radius, N * Radius, Color(.048, .028, .02, .38 * B), Color::Transparent, 7);
            const double Side = I % 4 == 1 ? 1. : -1.;
            FireWisp(FX.Glow, P, (P - Prev) * 3 + N * (Side * B * 21), N * (B * 8), Phase + I, B, 5);
        }
        Prev = P;
        LastWidth = W;
    }
    FX.Glow.Disc(Head, D * 32, N * 27, Ember.CopyWithNewOpacity(.93f), Color::Transparent, 12);
    FRandomStream Rng(Seed);
    // Rotate the branching fissures with the slag. Keep the hot leading edge aligned to flight.
    const float Angle = Age * .012f;
    const auto A = D * FMath::Cos(Angle) + N * FMath::Sin(Angle);
    const auto B = N * FMath::Cos(Angle) - D * FMath::Sin(Angle);
    const auto Point = [&](double H, double V) { return Head + A * H + B * V; };
    FX.Ink.Disc(Head, D * 10, N * 10, Color(.022,.008,.004), Color(.48,.047,.003), 15);
    FX.Ink.Disc(Head + D * 2, D * 7.7, N * 8, Color(.009,.006,.004), Color(.085,.014,.004,.55), 12);
    const Color Lava(1,.22,.003), Hot(1,.79,.19);
    const auto Crack = [&](FVector From, FVector To, double Width)
    {
        const FVector V = To - From;
        const FVector W = (B * V.Dot(A) - A * V.Dot(B)).GetSafeNormal() * (S * Width);
        Stroke(FX.Ink, From, To, W * 1.9, Color(.9,.037,.001,.86), Color(.74,.048,.001,.68));
        Stroke(FX.Ink, From, To, W, Hot, Lava);
    };
    Crack(Point(-8,-5), Point(-4,-2), .65);
    Crack(Point(-4,-2), Point(-1,-3), .83);
    Crack(Point(-1,-3), Point(2,2), .56);
    Crack(Point(2,2), Point(6,3), .39);
    Crack(Point(6,3), Point(7,7), .35);
    Crack(Point(-4,-2), Point(-5,3), .43);
    Crack(Point(-5,3), Point(-9,4), .38);
    Crack(Point(1,1), Point(-2,6), .24);
    Crack(Point(6,-7), Point(4,-4), .38);
    for (int32 I = 0; I < (FX.Mobile ? 5 : 14); ++I)
    {
        const float R = Rng.FRandRange(3.f, 9.f);
        const auto P = Point(FMath::Cos(I * 2.4) * R, FMath::Sin(I * 2.4) * R);
        Facet(FX.Ink, P, A * .73, B * .46, I % 4 ? Color(.47,.057,.006) : Lava, Color(.12,.009,.001));
    }
    for (int32 Side : {-1, 1})
    {
        const auto Height = N * Side;
        FireWisp(FX.Glow, Head + Height * 8, Height * 8 - D * (31 + 7 * Side), Height * 7, Phase + Side, 1, 7);
    }
    for (int32 I = 0; I < (FX.Mobile || Cluster ? 5 : 12); ++I)
    {
        const float T = FMath::Frac(Age / 148.f + Rng.FRand());
        const double Born = FMath::Max(0., U - T * Trail);
        const auto P = Start + Delta * Born + Arch * (4 * Born * (1 - Born)) +
                       N * (Rng.FRandRange(-23.f, 23.f) * T) + FX.Y * (T * T * S * 9);
        Facet(FX.Glow, P, D * (4 - T * 3), N * 1.2, Cream.CopyWithNewOpacity(1 - T), Ember);
    }
}

void Explosion(const FTowerPaint& FX, FVector At, float T, int32 Level)
{
    const float Scale = BlastScale(Level);
    const auto X = FX.X * Scale, Y = FX.Y * Scale;
    const float A = 1 - T;
    const float Radius = CannonWave(FX, At, T, Level);
    for (int32 I = 0; I < (FX.Mobile ? 4 : 7); ++I)
    {
        const float Angle = I * 2.4f;
        const float R = (7 + (I % 3) * 3 + 11 * T) * FMath::Min(1.f, 2.5f * A);
        const auto P = At + X * (Radius * .52 * FMath::Sin(Angle)) +
                       Y * (T * (24 + 5 * (I % 4)) + Radius * .32 * FMath::Cos(Angle));
        FX.Ink.Disc(P, X * R, Y * R, FMath::Lerp(Ember, Dark, FMath::Min(1.f, T * 2)).CopyWithNewOpacity(A),
                    Dark.CopyWithNewOpacity(.82f * A), 8);
        if (T < .48f)
            FX.Glow.Disc(P, X * R, Y * (R * 1.45), Cream.CopyWithNewOpacity(1 - 2 * T),
                         Ember.CopyWithNewOpacity(0), 8);
    }
    Flare(FX.Glow, At, X * (A * 37), Y * (A * 42), Ember, A * A);
    // The first upgrade adds an outward burst, the second a taller inner pair.
    if (T < .56f)
        for (int32 I = 1; I < Level; ++I)
            for (int32 Side : {-1, 1})
            {
                const float Heat = 1 - T / .56f;
                const auto Axis = X * (Side * (I == 1 ? 32 : 12)) + Y * (I == 1 ? 23 : 42);
                FireWisp(FX.Glow, At + X * (Side * 4), Axis * (1 - Heat * Heat),
                         X * (9 * Heat), T * 20 + Side * I, Heat, FX.Mobile ? 3 : 5);
            }
    SparkFan(FX.Ink, At, X * 1.66, Y * 1.66, Gold, T, (FX.Mobile ? 1 : 2) * (4 + Level));
}

void Cast(const FTowerPaint& FX, FVector At, int32 Skill, float T)
{
    const auto X = FX.X, Y = FX.Y;
    const bool Bell = Skill == 3068;
    const bool Sanctuary = Skill == 3061 || Skill == 3062;
    const auto Dye = Sanctuary ? Gold : Skill == 3034 ? Green : Violet;
    const float A = 1 - T;
    const float Radius = 8 + (1 - A * A) * (Bell ? 82 : Skill == 3062 ? 45 : 22);
    Halo(FX.Glow, At, X * Radius, Y * (Radius * .39), Dye.CopyWithNewOpacity(A), T * 3);
    Flare(FX.Glow, At, X * (20 * A), Y * (30 * A), Dye, A);
    if (Bell)
    {
        // Two travelling waves share a source. The second wave lags and reaches a smaller radius.
        Halo(FX.Ink, At, X * (Radius * .72), Y * (Radius * .28), Dye.CopyWithNewOpacity(A), -T * 3);
        if (T < .66f)
            Skull(FX.Ink, At + Y * (27 * T), X * (A * 1.9), Y * (A * 1.9), Dye);
    }
    else if (Sanctuary)
    {
        if (Skill == 3061)
        {
            const auto C = At + Y * (T * 8);
            FX.Ink.Quad(C - X * 12 + Y * 12, C + X * 12 + Y * 12, C + X * 10 - Y * 6, C - X * 10 - Y * 6,
                        Cream.CopyWithNewOpacity(.6f * A), Gold.CopyWithNewOpacity(.55f * A));
            Facet(FX.Ink, C - Y * 6, X * 10, Y * 9, Gold.CopyWithNewOpacity(.56f * A), Cream.CopyWithNewOpacity(A));
        }
        for (int32 I = 0; I < (Skill == 3061 ? 1 : 5); ++I)
        {
            const auto P = At + X * (16 * FMath::Sin(I * 2.4)) + Y * (T * (8 + 11 * I));
            const auto Light = Cream.CopyWithNewOpacity(A);
            Stroke(FX.Glow, P - X * 6, P + X * 6, Y * 1.5, Light, Light);
            Stroke(FX.Glow, P - Y * 7, P + Y * 8, X * 1.5, Light, Light);
        }
    }
    else
    {
        SparkFan(FX.Ink, At, X, Y, Dye, T, FX.Mobile ? 4 : 8);
    }
}
} // namespace TowerArt

void FTowerPaint::ManaSeal(FVector Center, const FVector (&Corners)[6], int32 AgeMs) const
{
    using namespace TowerArt;
    // One pulse on the original tile. Only the marks on the victims travel with them.
    if (AgeMs < 0 || AgeMs >= 1150) return;
    const float T = AgeMs * .001f;
    const float Fade = 1.f - FMath::SmoothStep(.54f, 1.15f, T);
    const float Flash = 1.f - FMath::SmoothStep(.06f, .42f, T);
    const float Rise = FMath::SmoothStep(0.f, .25f, T);
    const Color Lilac(.98f, .67f, 1.f, Fade), Amethyst(.54f, .055f, 1.f, Fade);
    const auto Up = FVector::UpVector;
    Center += Up * 2;
    const auto Fill = Color(.25f, .014f, .56f, (.44f + Flash * .19f) * Fade);
    const auto Rim = Color(.66f, .19f, 1.f, (.54f + Flash * .20f) * Fade);
    const auto Veil = Color(.38f, .045f, 1.f, (.39f + Flash * .18f) * Fade);
    const auto Wall = Up * (14 + 26 * Rise);
    const int32 Hub = Ink.Add(Center, Fill);
    for (int32 I = 0; I < 6; ++I)
    {
        const auto A = Corners[I], B = Corners[(I + 1) % 6];
        const auto P = Center + A * .98, Q = Center + B * .98;
        const int32 Edge = Ink.Add(P, Fill);
        Ink.Add(Q, Fill);
        Ink.Face(Hub, Edge, Edge + 1);
        // Trace the same six edges as the board, with a second hairline inside the rim.
        Ink.Quad(P, Q, Center + B * .925, Center + A * .925, Lilac, Amethyst);
        Glow.Quad(P, Q, Q + Wall, P + Wall, Veil, Color::Transparent);
        Glow.Quad(P, Q, Center + B * .81, Center + A * .81, Rim, Color::Transparent);
        const auto Tip = Center + A * .86;
        const auto Across = Up.Cross(A).GetSafeNormal();
        Facet(Ink, Tip, Across * 4, A * .115, Lilac, Amethyst);
        const auto Gem = P + Up * (4 + Rise * (11 + 3 * FMath::Sin(T * 8 + I * PI)));
        Facet(Ink, Gem, X * 3.6, Y * 7, Lilac, Amethyst);
        Flare(Glow, Gem, X * (7 + 6 * Flash), Y * (11 + 14 * Flash), Violet, Fade * .79f);
        const auto Next = Corners[(I + 2) % 6];
        Stroke(Glow, Tip, Center + Next * .86, (A + Next).GetSafeNormal() * 1.05, Rim, Lilac);
    }
    // A turning ring closes around the six-point seal.
    const double R = 45 - 10 * Rise;
    Halo(Glow, Center, FVector::RightVector * R, FVector::ForwardVector * R, Lilac, -T * 3, .064f, Mobile ? 18 : 36);
    Flare(Glow, Center + Y * 10, X * 46, Y * 73, Violet, Flash);
}

void FTowerPaint::MortarGround(const FMortarFire& Fire, FVector Center, double Step, int32 NowMs) const
{
    using namespace TowerArt;
    const int32 Age = NowMs - Fire.Start * BattleTime::Ms, Left = Fire.End * BattleTime::Ms - NowMs;
    if (Age < 0 || Left <= 0) return;
    const float Fade = FMath::SmoothStep(0.f, 340.f, float(Left));
    const float Time = Age * .001f;
    const double Radius = Step * FMath::Lerp(.22, FireRadius, double(FireSpread(Age)));
    const FVector Across = X * Radius, Depth = FVector::ForwardVector * Radius;
    const auto Ground = Center + FVector::UpVector * 2;
    Ink.Disc(Ground, Across, Depth, Color(.043, .011, .004, .93f * Fade), Color(.036, .008, .003, 0), 16);
    Glow.Disc(Ground, Across * 1.09, Depth * 1.09, Color(.79, .066, .004, .43f * Fade), Color::Transparent, 16);
    FRandomStream Rng(uint32(Fire.Cell) * 239u + uint32(Fire.Start) * 7919u);
    const int32 Count = Mobile ? 9 : 17;
    for (int32 I = 0; I < Count; ++I)
    {
        const double Angle = I * 2.4;
        const double Distance = FMath::Sqrt((I + .5) / Count) * .87;
        const auto Radial = Across * FMath::Cos(Angle) + Depth * FMath::Sin(Angle);
        const auto P = Ground + Radial * Distance;
        const float Phase = Rng.FRandRange(0.f, 6.28f) + Time * Rng.FRandRange(8.f, 15.f);
        const float Flicker = .78f + .17f * FMath::Sin(Phase) + .12f * FMath::Sin(2.3f * Phase);
        const float Heat = Fade * Flicker;
        const double H = Radius * Rng.FRandRange(.32f, .76f) * Heat;
        const auto Axis = Y * H + X * (H * (.18 + .22 * FMath::Sin(Phase * .75f)));
        const auto W = X * (Radius * .15 * Heat);
        // Coal bed and ground light sit below the upright, independently moving flames.
        Ink.Disc(P, Across * .28, Depth * .27, Color(.135, .024, .002, .73 * Fade), Color::Transparent, 7);
        Glow.Disc(P, Across * .33, Depth * .32, Ember.CopyWithNewOpacity(Heat), Color::Transparent, 8);
        Stroke(Glow, P - Radial * .21, P + Radial * .09, Across * .018, Gold.CopyWithNewOpacity(Heat),
               Ember.CopyWithNewOpacity(Heat));
        FireWisp(Glow, P, Axis, W, Phase, Fade, Mobile ? 4 : 6);
        if (!Mobile)
            FireWisp(Glow, P + W * .6, Axis * .58 - W, W * .63, Phase + 1.4f, Heat, 4);
        const float U = FMath::Frac(Phase * .12f);
        const auto Drift = X * (Radius * U * (.23 + .11 * FMath::Cos(Phase))) + Y * (Radius * U);
        if (!Mobile && I % 3 == 0)
            Ink.Disc(P + Drift + Y * 8, X * (7 + 7 * U), Y * (11 + 9 * U),
                     Color(.054, .043, .034, .36 * Heat * (1 - U)), Color::Transparent, 7);
        Facet(Glow, P + Drift * 1.36, X * .92, Y * 2, Gold.CopyWithNewOpacity(Heat * (1 - U)),
              Ember.CopyWithNewOpacity(Heat * (1 - U)));
    }
}

void FSniperPose::Split(FColor* Layer, int32 Stride, bool Gunner)
{
    // Trace the three foreground merlons of the cartoon plate. The plume extends
    // past the left merlon and the muzzle clears the right battlement.
    for (int32 Col = 0; Col < Width; ++Col)
    {
        const int32 X = Left + Col;
        const int32 Cut = X < 68 ? 64 : X < 80 ? 76 : X < 84 ? 79 : X < 108 ? 83 :
                          X < 112 ? 80 : X < 132 ? 78 : X < 136 ? 80 : X < 155 ? 83 :
                          X < 163 ? 85 : X < 168 ? 81 : X < 176 ? 78 : 76;
        FColor* Pixel = Layer + (Gunner ? Col : X);
        if (!Gunner)
        {
            for (int32 Y = 0; Y < Cut; ++Y) Pixel[Y * Stride] = FColor::Transparent;
            continue;
        }
        // Continue the coat behind the stone to cover the lift during a skill shot.
        const bool Extend = X >= 73 && X < 174;
        for (int32 Y = Cut; Y < Height; ++Y)
            Pixel[Y * Stride] = Extend && Y < Cut + 12 ? FColor(39, 21, 16) : FColor::Transparent;
    }
}

FSniperPose FSniperPose::Sample(TConstArrayView<FTowerCue> Cues, int32 Cell, const FTile& Site, int32 NowMs)
{
    // Read the most recent release, never advance a local timer. Replay seeks and pause are exact.
    for (int32 I = Cues.Num() - 1; I >= 0; --I)
    {
        const auto& Cue = Cues[I];
        const int32 AgeMs = NowMs - Cue.StartMs;
        if (Cue.From != Cell || Cue.TowerId != 142 || Cue.Side != Site.Side ||
            Cue.StartMs < Site.BuiltTick * BattleTime::Ms || AgeMs < 0 || AgeMs >= DurationMs) continue;
        const float Power = Cue.Skill == 3013 ? 1.25f : 1.f;
        const float T = float(AgeMs);
        // The stock pushes first. The muzzle then rises about the shoulder and settles a little later.
        const float Push = FMath::SmoothStep(0.f, 50.f, T) * (1 - FMath::SmoothStep(55.f, 305.f, T));
        const float Rise = FMath::SmoothStep(0.f, 83.f, T) * (1 - FMath::SmoothStep(90.f, 348.f, T));
        return {AgeMs, Cue.Skill, 10.f * Power * Push, .115f * Power * Rise};
    }
    return {};
}

FVector2D FSniperPose::Transform(FVector2D Pixel) const
{
    const FVector2D Shoulder(102, 74);
    return Shoulder + (Pixel - Shoulder).GetRotated(-FMath::RadiansToDegrees(Angle)) + FVector2D(-Kick, Kick * .16);
}

namespace TowerArt
{
void BuildDust(FSurface& Ink, FSurface& Dust, const FAtlasRect& Smoke, FVector Center, FVector X, FVector Y,
               const FTowerBuildStroke& Hit, float Age, float Clear, float Alpha, bool Mobile)
{
    // Narrow, translucent sheets of grit stay close to the stone. Their edges break up
    // as they spread apart, leaving the masonry visible between strikes.
    const Color Umber(.13f, .075f, .049f), Sand(.73f, .55f, .37f), Ash(.34f, .29f, .27f);
    auto Plume = [&](float U, float V, float W, float H, float Angle, Color Tint, float Opacity)
    {
        const float C = FMath::Cos(Angle), S = FMath::Sin(Angle);
        const FVector Across = (X * C + Y * S) * W, Up = (Y * C - X * S) * H;
        const FVector At = Center + X * U + Y * (V + 10 * Clear);
        Dust.Plate(At - Up * .5, Across, Up, Smoke, Tint.CopyWithNewOpacity(Alpha * Opacity), false,
                   Umber.CopyWithNewOpacity(Alpha * Opacity * .85f));
    };
    const float Beat = Hit.Beat;
    const float Kick = FMath::SmoothStep(0.f, .16f, Beat) * (1 - FMath::SmoothStep(.16f, .92f, Beat));
    const float Curl = FMath::Sin(Age * 8);
    Plume(0, -3, 125 + 14 * Kick, 35, .04f * Curl, Ash, .9f);
    Plume(4 * Curl, 6, 96 + 13 * Kick, 42 - 8 * Kick, -.12f * Curl, Ash, .95f);
    const int32 Count = Mobile ? 8 : 11;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Direction = (I & 1) ? 1.f : -1.f;
        const float Life = FMath::Frac(Age * (1.32f + .08f * (I % 4)) + I * .38197f);
        const float Swirl = FMath::Sin(Age * 6 + I * 4);
        const float U = Direction * (Life * (16 + I % 3 * 16) + Clear * 26) + 9 * Swirl;
        const float V = -6 + Life * (I % 3 ? 27 : 47) + 5 * FMath::Sin(Age * 8 + I);
        Plume(U, V, 26 + 36 * Life, 16 + 24 * Life, .6f * Swirl + Direction * .24f,
              I % 3 ? Ash : Sand, .72f * FMath::Sin(PI * Life));
    }
    if (!Hit.Index) return;

    // A pair of low jets starts at the actual contact, not at the centre of the tower.
    const float Travel = 1 - FMath::Square(1 - Beat);
    const float Power = Hit.Index % 3 ? 1.f : 1.22f;
    for (int32 D : {-1, 1})
    {
        const float U = FMath::Lerp(Hit.HitX(), D * (52.f + 12 * Clear), Travel);
        Plume(U, 1 - 11 * Travel, 26 + 45 * Travel, Power * (12 + 16 * Travel), D * -.18f, Sand, .96f * Kick);
        Plume(U * .52f, 2 + (D == Hit.Side() ? 23 : 11) * Travel, 19 + 26 * Travel,
              Power * 20, D * .52f, Ash, .70f * Kick);
    }

    // Short parabolic arcs and tumbling chips give each tap a distinct direction.
    for (int32 I = 0; I < (Mobile ? 6 : 9); ++I)
    {
        const int32 Seed = (Hit.Index * 13 + I * 7) % 23;
        const float T = (Beat - (I % 3) * .045f) * (1.1f + .06f * (Seed % 6));
        if (T <= 0 || T >= 1) continue;
        const float D = (I & 1) ? 1.f : -1.f;
        const float U = FMath::Lerp(Hit.HitX(), D * (31 + Seed * 1.25f), T);
        const float V = (14 + Seed) * Power * 4 * T * (1 - T) - 12 * T;
        const auto P = Center + X * U + Y * V;
        const float A = Seed + D * T * 5, C = FMath::Cos(A), S = FMath::Sin(A);
        const float R = (2.f + .23f * (Seed % 10)) * (1 - T * T);
        const auto W = (X * C + Y * S) * R, H = (Y * C - X * S) * R;
        const auto Edge = Dark.CopyWithNewOpacity(Alpha * .9f);
        Facet(Ink, P, W * 1.5, H, Edge, Edge);
        Facet(Ink, P + Y * (.13f * R), W * 1.05, H * .66, Sand.CopyWithNewOpacity(Alpha), Umber.CopyWithNewOpacity(Alpha));
    }
}

void BuildHammer(FSurface& Ink, FVector Head, FVector Along, FVector Across, float Alpha)
{
    // A steel double-faced mallet with beveled striking faces, brass ferrules and a wrapped grip.
    const Color Line = Dark.CopyWithNewOpacity(Alpha), Brass(.96f, .47f, .055f, Alpha);
    const Color Brown(.32f, .085f, .024f, Alpha), Wood(.83f, .31f, .055f, Alpha);
    const Color Steel(.27f, .34f, .48f, Alpha), Light(.66f, .79f, .89f, Alpha), Shine(1, .97f, .84f, Alpha);
    auto Handle = [&](float From, float To, float Radius, Color Fill)
    {
        Stroke(Ink, Head - Along * From, Head - Along * To, Across * Radius, Fill, Fill);
    };
    Handle(6, 44, 5.3f, Line);
    Handle(7, 42, 3.5f, Brown);
    Stroke(Ink, Head - Along * 10 + Across, Head - Along * 38 + Across, Across * 1.8, Wood, Brass);
    for (int32 I = 0; I < 3; ++I)
        Handle(27 + I * 5, 29 + I * 5, 3.7f, Brown);
    Handle(39, 45, 6, Line);
    Handle(40, 43, 4.3f, Brass);
    Handle(10, 17, 6, Line);
    Handle(11, 15, 4.3f, Brass);
    auto Face = [&](float From, float To, float Radius, Color Fill)
    {
        Stroke(Ink, Head + Across * From, Head + Across * To, Along * Radius, Fill, Fill);
    };
    Face(-16, 16, 11, Line);
    Face(-14, 14, 9, Steel);
    Stroke(Ink, Head - Across * 13 + Along * 6, Head + Across * 13 + Along * 6, Along * 2, Light, Light);
    for (int32 End : {-1, 1})
    {
        Face(End * 11, End * 19, 12.5f, Line);
        Face(End * 13, End * 17, 10.5f, Light);
        Face(End * 15, End * 17, 9, Shine);
    }
    Ink.Disc(Head, Along * 7, Across * 7, Line, Line, 8);
    Ink.Disc(Head, Along * 5, Across * 5, Shine, Brass, 8);
    Facet(Ink, Head, Along * 2.8, Across * 2.8, Brown, Line);
}
}

FAtlasRect FTowerPaint::Construction(FSurface& Wall, const FAtlasRect& Art, FSurface& Dust, const FAtlasRect& Smoke,
                                     FVector Base, FVector Look,
                                     float Size, float Width, bool Flip, FLinearColor Hue, float Progress, float Age) const
{
    using namespace TowerArt;
    // The foundation stays visible under the dust. The roof emerges as the final puff clears.
    const float Clear = FMath::SmoothStep(.91f, 1.f, Progress);
    const float Built = .20f + .14f * Progress;
    const double Rows = Art.Size.Y - 1;
    const double Row = Rows * (1 - Built);
    const Color Shade = (Hue * .54f).CopyWithNewOpacity(Hue.A);
    const auto Courses = Art.Part(0, Row, Art.Size.X, Art.Size.Y - Row);
    Wall.Plate(Base, X * Size, Y * (Size * Built), Courses, FMath::Lerp(Shade, Hue, Built), Flip, Shade);
    // Slide the upper section out of the smoke, keeping the complete roof silhouette at every height.
    const double Rise = FMath::SmoothStep(.90f, .995f, Progress);
    if (Rise > 0)
    {
        const double Visible = Row * Rise;
        Wall.Plate(Base + Y * (Size * Built), X * Size, Y * (Size * Visible / Rows),
                   Art.Part(0, 0, Art.Size.X, 1 + Visible), Hue, Flip,
                   FMath::Lerp(Shade, Hue, float(1 - Visible / Rows)));
    }
    const double Hidden = Row * (1 - Rise);
    const auto Facade = Art.Part(0, Hidden, Art.Size.X, Art.Size.Y - Hidden);

    // Alternate contact points during the backswing, keeping the face still during the strike.
    const auto Hit = FTowerBuildStroke::Sample(Age, Progress);
    const float Beat = Hit.Beat;
    const float Shift = FMath::SmoothStep(.10f, .58f, Beat);
    const float Unit = FMath::Min(Width * .01f, Size / 110.f);
    const auto HammerRight = X * (Flip ? -Unit : Unit), Up = Y * Unit;
    const auto Center = Base + Y * (Size * Built) - Look * 5;
    BuildDust(Ink, Dust, Smoke, Center, HammerRight, Up, Hit, Age, Clear, Hue.A * (1 - Clear), Mobile);

    const float Alpha = Hue.A * Hit.Opacity;
    if (Alpha <= 0) return Facade;
    const float Fall = FMath::Clamp((Beat - .63f) / .37f, 0.f, 1.f);
    const float Recoil = .12f * FMath::Sin(PI * FMath::Min(1.f, Beat / .23f));
    const float Angle = Recoil + Hit.Lift * (FMath::SmoothStep(.08f, .59f, Beat) - Fall * Fall);
    const auto Along = -HammerRight * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
    const auto Across = Up * FMath::Cos(Angle) + HammerRight * FMath::Sin(Angle);
    const auto Contact = Center + HammerRight * (Hit.HitX() - Hit.Side() * 32 * Shift) + Up * 1.5 - Look;
    const auto Grip = Contact + HammerRight * 33 + Up * 19;
    const auto Head = Grip + Along * 33;
    if (Fall > .22f)
    {
        // Two short curved streaks follow the head only on the accelerating downstroke.
        for (float Radius : {42.f, 48.f})
        {
            FVector Last = Head + Along * (Radius - 33);
            for (int32 I = 1; I <= 5; ++I)
            {
                const float A = Angle + Fall * .14f * I;
                const auto Next = Grip + (Up * FMath::Sin(A) - HammerRight * FMath::Cos(A)) * Radius;
                const Color Tint = Cream.CopyWithNewOpacity(Alpha * (1 - I / 6.f));
                Stroke(Ink, Last, Next, Along * (1.8 - .28 * I), Tint, Tint);
                Last = Next;
            }
        }
    }
    BuildHammer(Ink, Head, Along, Across, Alpha);
    if (Beat < .40f)
    {
        const float Life = Beat / .40f;
        const auto Strike = Center + HammerRight * Hit.HitX() + Up * 1.5 - Look * 2;
        Flare(Glow, Strike, HammerRight * 32, Up * 18, Gold, Alpha * FMath::Square(1 - Life));
        const float Burst = Alpha * (1 - FMath::SmoothStep(.12f, .65f, Life));
        const auto Hot = Cream.CopyWithNewOpacity(Burst), Edge = Ember.CopyWithNewOpacity(Burst);
        Facet(Ink, Strike, HammerRight * (21 * Burst), Up * (5 * Burst), Edge, Edge);
        Facet(Ink, Strike, HammerRight * (6 * Burst), Up * (15 * Burst), Edge, Edge);
        Facet(Ink, Strike, HammerRight * (16 * Burst), Up * (4 * Burst), Hot, Hot);
        Facet(Ink, Strike, HammerRight * (4 * Burst), Up * (11 * Burst), Hot, Hot);
        SparkFan(Ink, Strike, HammerRight * 1.4, Up * 1.3, Ember, Life, Mobile ? 5 : 8);
    }
    return Facade;
}

void FTowerPaint::Sniper(const FSniperPose& Pose, FSurface& Layer, const FAtlasRect& Gunner, FVector Head,
                         FVector Look, float Size, bool Flip, FLinearColor Hue) const
{
    using namespace TowerArt;
    const double Unit = Size / 256.;
    const double Sign = Flip ? -1. : 1.;
    const auto At = [&](FVector2D P) { return Head + X * ((P.X - 128) * Sign * Unit) - Y * (P.Y * Unit); };
    const float C = FMath::Cos(Pose.Angle), S = FMath::Sin(Pose.Angle);
    const FVector Forward = X * (Sign * C) + Y * S, Vertical = Y * C - X * (Sign * S);
    // Match Plate's half-texel inset on the original 256px canvas, including the mirrored view.
    const double Step = 256. / 255.;
    const FVector2D Bottom((FSniperPose::Left + (Gunner.Size.X - 1) * .5) * Step, (Gunner.Size.Y - 1) * Step);
    const auto Tint = (Hue * float(1. - .46 * Bottom.Y / 256.)).CopyWithNewOpacity(Hue.A);
    Layer.Plate(At(Pose.Transform(Bottom)) + Look * .4, Forward * (Sign * (Gunner.Size.X - 1) * Step * Unit),
                Vertical * (Bottom.Y * Unit), Gunner, Hue, Flip, Tint);
    if (Pose.Age < 0) return;

    const float T = Pose.Age;
    const FVector Front = -Look * 4;
    const FVector Tip = At(Pose.Transform(FSniperPose::Muzzle)) + Front;
    const FVector F = Forward * Unit, V = Vertical * Unit;
    const FVector Out = X * (Sign * Unit), Up = Y * Unit;
    if (T < 135)
    {
        // A hot core and two short, asymmetric jets. The flash stays on the rising barrel.
        const float A = 1.f - FMath::SmoothStep(24.f, 135.f, T);
        const float Reach = (Pose.Skill == 3013 ? 52.f : 38.f) * A;
        const float Width = 10.f * A;
        const FVector Mid = Tip + F * (Reach * .25f);
        Glow.Disc(Mid, F * Reach, V * (Width * 2.6), Ember.CopyWithNewOpacity(.84f * A), Color::Transparent, 10);
        const auto White = Cream.CopyWithNewOpacity(A), Hot = Gold.CopyWithNewOpacity(A * .84f);
        Glow.Quad(Tip, Mid + V * (Width * .65), Tip + F * Reach, Mid - V * (Width * .56), White, Hot);
        for (int32 Side : {-1, 1})
        {
            const FVector Jet = F * (Reach * (.48 + Side * .08)) + V * (Side * Width * 1.6);
            Facet(Glow, Tip + Jet * .5, V * (Width * .27), Jet * .5, White, Hot);
        }
        Flare(Glow, Mid, F * (Reach * .55), V * Width, Cream, A);
    }
    // The smoke separates from the muzzle and disperses above the line of fire.
    for (int32 I = 0; I < (Mobile ? 2 : 4); ++I)
    {
        const float U = (T - 45 - 32 * I) / 375.f;
        if (U <= 0 || U >= 1) continue;
        const float A = .58f * FMath::SmoothStep(0.f, .14f, U) * (1 - U);
        const auto P = At(FSniperPose::Muzzle) + Front + Out * (29 * U - 4 * I + 4 * FMath::Sin(6 * U + I))
                       + Up * (7 + (34 - 4 * I) * U * U + 6 * FMath::Sin(4 * U + I));
        const double R = 5 + 12 * U - I;
        Ink.Disc(P, Out * (R * 1.2), Up * R, Color(.90, .86, .77, A), Color(.38, .4, .48, 0), 8);
    }
    if (!Mobile && T > 65 && T < 405)
    {
        // A single brass casing spins away from the breech and drops behind the parapet.
        const float U = (T - 65) / 340.f;
        const auto P = At({142, 62}) + Front - Out * (98 * U) + Up * (242 * U - 262 * U * U);
        const auto Axis = Out * FMath::Cos(14 * U) + Up * FMath::Sin(14 * U);
        const auto N = Up * FMath::Cos(14 * U) - Out * FMath::Sin(14 * U);
        const float A = 1 - FMath::SmoothStep(.78f, .97f, U);
        Stroke(Ink, P - Axis * 5, P + Axis * 5, N * 2.5, Dark.CopyWithNewOpacity(A), Dark.CopyWithNewOpacity(A));
        Stroke(Ink, P - Axis * 4, P + Axis * 4, N * 1.7, Color(.67, .24, .018, A), Gold.CopyWithNewOpacity(A));
        Stroke(Ink, P + Axis * 2, P + Axis * 4, N * 2, Gold.CopyWithNewOpacity(A), Cream.CopyWithNewOpacity(A));
    }
    if (T > 315 && T < 490)
    {
        const float A = FMath::Sin(PI * (T - 315) / 175);
        Flare(Glow, At(Pose.Transform(FSniperPose::Lens)) + Front, Out * (16 * A), Up * (14 * A), Ice, A);
    }
}

void FTowerPaint::Ambient(int32 Id, FVector Head, int32 Cell, float Time, float Alpha,
                          const FSniperPose& Pose, float LaserPower) const
{
    using namespace TowerArt;
    if (Alpha <= 0) return;
    const auto At = [&](double U, double V) { return Head + X * (U - 128) - Y * V; };
    const auto Light = [&](FVector P, double W, double H, Color Tint, float Strength)
    {
        Glow.Disc(P, X * W, Y * H, Tint.CopyWithNewOpacity(Alpha * Strength),
                  Tint.CopyWithNewOpacity(0), Mobile ? 7 : 12);
    };
    // Phase belongs to the cell, so adjacent towers breathe independently and replay seeks are exact.
    const float Cycle = FMath::Frac(Time * .25f + FMath::Frac(Cell * .618034f));
    const float A = 2 * PI * Cycle;
    const auto Pulse = [](float Angle) { return .5f + .5f * FMath::Cos(Angle); };
    const float Breath = Pulse(2 * A);
    switch (Id)
    {
    case 141:
    {
        // Sap travels up the spiral. Separate fireflies lift from the leaves on each side.
        const FVector Thorns[] = {At(95, 201), At(161, 179), At(71, 157), At(120, 142),
                                  At(160, 108), At(118, 77), At(99, 42), At(147, 16), At(189, 30)};
        const float Rise = FMath::Frac(2 * Cycle) * 12 - 2;
        for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Thorns)); ++I)
        {
            const float Shine = 1 - FMath::SmoothStep(0.f, 1.65f, FMath::Abs(Rise - I));
            if (Shine > 0) Light(Thorns[I], 20, 17, Green, .62f * Shine);
        }
        for (int32 I = 0; I < (Mobile ? 3 : 6); ++I)
        {
            const float T = FMath::Frac(Cycle + .381966f * I), Fade = FMath::Sin(PI * T);
            const float Drift = (I % 2 ? 1 : -1) * (60 + 14 * FMath::Sin(T * 10 + I * 4));
            const FVector P = At(119 + Drift, 222 - 192 * T + 7 * FMath::Cos(16 * T + I));
            const float Shine = Fade * (.45f + .55f * Pulse(5 * A + I));
            Light(P, 12, 12, Green, .65f * Shine);
            Facet(Glow, P, X * 3, Y * 4 + X * 1.5, Cream.CopyWithNewOpacity(Alpha * Shine),
                  Green.CopyWithNewOpacity(Alpha * Shine));
        }
        break;
    }
    case 142:
    {
        for (int32 Side : {-1, 1})
            Light(At(122 + 76 * Side, 164), 18, 24, Gold, .21f + .38f * Pulse(3 * A + Side));
        // The firing animation owns the lens until the rifle returns to the shoulder.
        if (Pose.Age < 0)
        {
            const float Flash = FMath::SmoothStep(.79f, 1.f, Pulse(2 * A));
            const FVector Lens = At(FSniperPose::Lens.X, FSniperPose::Lens.Y);
            Light(Lens, 15, 13, Blue, .28f + .5f * Flash);
            Flare(Glow, Lens, X * (8 + 23 * Flash), Y * (6 + 16 * Flash), Ice, Alpha * Flash);
        }
        break;
    }
    case 241:
    {
        const float Heat = .46f + .33f * Breath + .16f * Pulse(13 * A);
        Light(At(115, 183), 24, 32, Ember, Heat * .72f);
        Light(At(188, 40), 37, 30, Ember, Heat);
        // Tongues tip out of the sloping lip, then the cinders drift upwards.
        FireWisp(Glow, At(184, 40), X * 21 + Y * (39 + Heat * 24), X * 11, A * 5, Alpha * Heat, Mobile ? 3 : 6);
        if (!Mobile)
            FireWisp(Glow, At(200, 51), X * 14 + Y * (31 + 15 * Breath), X * 7, A * 5 + 2, Alpha * Heat, 5);
        for (int32 I = 0; I < (Mobile ? 3 : 7); ++I)
        {
            const float T = FMath::Frac(Cycle * (3 + I % 2) + .618034f * I);
            const float Fade = FMath::Sin(PI * T);
            const FVector P = At(169 + I * 6 + 27 * T + 7 * FMath::Sin(8 * T + I), 31 + I * 4 - 66 * T);
            Light(P, 6, 8, Ember, Fade * .77f);
            Facet(Glow, P, X * 2, Y * 4 + X * 1.5, Gold.CopyWithNewOpacity(Alpha * Fade),
                  Ember.CopyWithNewOpacity(Alpha * Fade));
        }
        break;
    }
    case 242:
    {
        // Red capacitor and blue output stay separate. Only send current along the bore under load.
        Light(At(108, 174), 19, 20, Scarlet, .18f + .38f * Breath);
        Light(At(83, 57), 25, 24, Scarlet, .23f + .46f * LaserPower);
        if (LaserPower > 0)
        {
            const float T = FMath::Frac(Cycle * 5);
            const FVector P = At(135 + T * 83, 59);
            const float Power = (.35f + .65f * LaserPower) * FMath::Sin(PI * T);
            Light(P, 27, 10, Blue, Power);
            Light(P, 14, 3.8, Ice, Power);
        }
        break;
    }
    case 341:
    {
        // The four small gems pass a pulse to the crystal, then a glint runs out along its point.
        const FVector Gems[] = {At(77, 143), At(176, 143), At(129, 145), At(134, 80)};
        for (int32 I = 0; I < 4; ++I)
            Light(Gems[I], 14, 16, Blue, .2f + .54f * Pulse(2 * A - I * 1.15f));
        Light(At(137, 58), 35, 27, Blue, .12f + .22f * Breath);
        const float T = FMath::Frac(2 * Cycle), Flash = FMath::Sin(PI * T);
        Flare(Glow, At(116 + 87 * T, 58), X * 25, Y * (12 + 19 * Flash), Ice, Alpha * Flash * .88f);
        for (int32 I = 0; I < (Mobile ? 1 : 3); ++I)
        {
            const float Angle = A + 2 * PI * I / 3;
            const FVector P = At(134 + 46 * FMath::Cos(Angle), 58 + 29 * FMath::Sin(Angle));
            Flare(Glow, P, X * 10, Y * 14, Ice, Alpha * .78f);
        }
        break;
    }
    case 342:
    {
        // Leave the slit black. The two halves of the iris close in, then flare apart.
        const float Gaze = FMath::SmoothStep(.45f, 1.f, Pulse(A));
        for (int32 Side : {-1, 1})
        {
            Light(At(129 + Side * (9 + 6 * Gaze), 95), 9 + 5 * Gaze, 17, Green, .31f + .53f * Gaze);
            Light(At(125.5 + Side * 41.5, 119), 14, 17, Jade, .21f + .45f * Pulse(A * 3 + Side));
            // Wisps curl past the brim of the hat, clear of the eye.
            for (int32 I = 0; I < (Mobile ? 3 : 6); ++I)
            {
                const float T = FMath::Frac(Cycle * 2 + Side * .19f + 1 - I * .065f);
                const FVector P = At(125.5 + Side * (41.5 + 42 * T + 11 * FMath::Sin(8 * T)), 119 - T * 76);
                const float Shine = FMath::Sin(PI * T) * (1 - I * .16f);
                Light(P, 10, 13, Jade, .54f * Shine);
                if (!I) Flare(Glow, P, X * 6, Y * 12, Green, Alpha * Shine);
            }
        }
        break;
    }
    case 343:
    {
        // Trace the painted, tilted accretion disk. Hide the far arc behind the event horizon.
        const int32 Steps = Mobile ? 5 : 10;
        for (int32 I = 0; I < 2; ++I)
            for (int32 J = 0; J < Steps; ++J)
            {
                const float T = float(J) / Steps, Angle = 2 * A + PI * I - T * 1.5f;
                const float U = 63 * FMath::Cos(Angle), V = 9 * FMath::Sin(Angle);
                const float Near = V > 0 ? 1.f : FMath::SmoothStep(28.f, 45.f, FMath::Abs(U));
                const FVector P = At(127 + U, 62 - U * .246 + V);
                Light(P, 12, 8, Violet, Near * (1 - T) * .65f);
                if (!J) Flare(Glow, P, X * 15 + Y * 4, Y * 13, Violet, Alpha * Near);
            }
        for (int32 I = 0; I < (Mobile ? 3 : 6); ++I)
        {
            const float T = FMath::Frac(Cycle * 2 + I * .381966f);
            const float Angle = I * 2.4f + T * (2 + 3 * T), R = 78 - 46 * T;
            const FVector P = At(127 + R * FMath::Cos(Angle), 62 + R * FMath::Sin(Angle));
            const float Shine = FMath::Sin(PI * T);
            Light(P, 8, 8, Violet, .68f * Shine);
            const FVector Tangent = X * FMath::Sin(Angle) + Y * FMath::Cos(Angle);
            const FVector Radial = X * FMath::Cos(Angle) - Y * FMath::Sin(Angle);
            Facet(Glow, P, Radial * 2, Tangent * (3 + T * 5), Ice.CopyWithNewOpacity(Alpha * Shine),
                  Violet.CopyWithNewOpacity(Alpha * Shine));
        }
        break;
    }
    case 441:
    {
        // The sunstone pulses first, then the light travels out along both wings.
        const FVector Sun = At(128, 60);
        const float Radiance = FMath::SmoothStep(.36f, 1.f, Breath);
        const float Radius = 34 + 7 * Radiance;
        Light(Sun, 54, 54, Gold, .24f + .44f * Radiance);
        Halo(Glow, Sun, X * Radius, Y * Radius, Cream.CopyWithNewOpacity(Alpha * (.32f + .38f * Radiance)),
             A, .055f, Mobile ? 14 : 24);
        Flare(Glow, Sun, X * (14 + 21 * Radiance), Y * (17 + 27 * Radiance), Cream, Alpha * (.38f + .58f * Radiance));
        for (int32 Side : {-1, 1})
        {
            Light(At(127 + Side * 31, 174), 14, 21, Gold, .24f + .33f * Pulse(4 * A + Side));
            const float T = FMath::Frac(2 * Cycle);
            const FVector Feather = At(128 + Side * (36 + 36 * T), 84 - 47 * T * T);
            Light(Feather, 18, 15, Cream, .68f * FMath::Sin(PI * T));
            // Tiny flecks rise beyond the feathers, leaving the shield unobscured.
            for (int32 I = 0; I < (Mobile ? 1 : 3); ++I)
            {
                const float U = FMath::Frac(Cycle + I / 3.f + Side * .12f + 1);
                const float Shine = FMath::Sin(PI * U) * (.45f + .55f * Pulse(5 * A + I + Side));
                const FVector P = At(127 + Side * (75 + 19 * FMath::Sin(5 * U + I)), 115 - 123 * U);
                Light(P, 9, 10, Gold, .66f * Shine);
                Facet(Glow, P, X * 2.6, Y * 5, Cream.CopyWithNewOpacity(Alpha * Shine),
                      Gold.CopyWithNewOpacity(Alpha * Shine));
            }
        }
        break;
    }
    case 442:
    {
        // A warm reflection follows the two gilded limbs. The steel tip catches it last.
        Light(At(79, 63), 21, 21, Gold, .17f + .42f * Breath);
        const float T = FMath::Frac(2 * Cycle);
        const float Sweep = FMath::SmoothStep(.04f, .54f, T);
        const float Angle = Sweep * PI * .5f;
        const float Gleam = 4 * Sweep * (1 - Sweep);
        for (int32 Side : {-1, 1})
        {
            const FVector P = At(152 + 48 * FMath::Sin(Angle), 61 + Side * (14 + 26 * FMath::Cos(Angle)));
            Light(P, 18, 13, Gold, .84f * Gleam);
        }
        const float Slide = FMath::SmoothStep(.32f, .77f, T);
        const float Shine = 4 * Slide * (1 - Slide);
        const FVector Bolt = At(103 + 115 * Slide, 61);
        Light(Bolt, 28, 6, Cream, .81f * Shine);
        if (!Mobile) Light(Bolt, 17, 2, Ice, Shine);
        const float Flash = 1 - FMath::SmoothStep(0.f, .16f, FMath::Abs(T - .76f));
        Flare(Glow, At(222, 61), X * (8 + 16 * Flash), Y * (10 + 18 * Flash), Ice, Alpha * Flash);
        break;
    }
    case 541:
    {
        // Two tapered wisps spiral into the jaws. Keep the faceted soul counters distinct.
        const FVector Orb = At(SoulOrb.X, SoulOrb.Y);
        Light(At(124, 107), 14, 21, Jade, .06f + .42f * Pulse(2 * A + 1.7f));
        Light(At(165, 61), 15, 7, Jade, .12f + .56f * Pulse(2 * A + .8f));
        Light(Orb, 29, 27, Jade, .05f + .32f * Breath);
        const int32 Steps = Mobile ? 4 : 8;
        for (int32 I = 0; I < 2; ++I)
        {
            for (int32 J = 0; J < Steps; ++J)
            {
                const float Tail = float(J) / Steps;
                const float T = FMath::Frac(Cycle * 2 + I * .5f + 1 - Tail * .2f);
                const float Angle = T * (3 + 5 * T) + PI * I;
                const float R = 44 - 37 * T;
                const FVector P = Orb + X * (R * FMath::Cos(Angle)) + Y * (.83f * R * FMath::Sin(Angle));
                const float Shine = FMath::Sin(PI * T) * (1 - Tail);
                Light(P, 8 - 4 * Tail, 8 - 4 * Tail, Jade, .48f * Shine);
                if (!J) Light(P, 3.5, 3.5, Ice, Shine);
            }
        }
        break;
    }
    case 542:
    {
        // Light runs down the fracture before the echo spreads out from the clapper.
        const FVector Skull = At(BellSkull.X, BellSkull.Y);
        const float T = FMath::Frac(2 * Cycle);
        const float Strike = FMath::SmoothStep(0.f, .24f, T);
        Light(Skull + Y * (25 - 48 * Strike), 10, 19, Violet, 4 * Strike * (1 - Strike));
        const float Echo = FMath::SmoothStep(.19f, .94f, T);
        const float Shine = 4 * Echo * (1 - Echo);
        if (Shine > 0)
        {
            const FVector Lip = Skull - Y * 35;
            const FVector W = X * (26 + 76 * Echo), H = Y * (7 + 18 * Echo);
            Halo(Glow, Lip, W, H, Violet.CopyWithNewOpacity(Alpha * Shine * .67f),
                 PI * .5f, .048f, Mobile ? 16 : 28);
            Light(Lip, 39, 13, Violet, .33f * Shine);
        }
        for (int32 Side : {-1, 1})
        {
            const FVector Torch = At(127 + Side * 50, 146);
            Light(Torch, 16, 24, Violet, .14f + .39f * Pulse(5 * A + Side));
            for (int32 I = 0; I < (Mobile ? 1 : 3); ++I)
            {
                const float U = FMath::Frac(2 * Cycle + I / 3.f + Side * .16f + 1);
                const FVector P = Torch + Y * (53 * U) + X * (Side * (9 * U + 6 * FMath::Sin(8 * U + I)));
                const float Fade = FMath::Sin(PI * U);
                Light(P, 7, 10, Violet, .7f * Fade);
                Facet(Glow, P, X * 2, Y * 5, Cream.CopyWithNewOpacity(Alpha * Fade),
                      Violet.CopyWithNewOpacity(Alpha * Fade));
            }
        }
        break;
    }
    }
}

FVector FTowerPaint::Socket(int32 TowerId, int32 Side, FVector Foot, FVector SocketRight, FVector Up, double Height)
{
    // Authored on the blue 256 canvas with the foot on row 248. Mirror the barrel with the body.
    // Each fork can move the muzzle substantially, e.g. the skull between the
    // spires of the belfry versus the orb inside the dragon's jaws.
    FVector2D Pixel(128, 70);
    switch (TowerId)
    {
    case 110: Pixel = {185, 119}; break;
    case 120: Pixel = {185, 115}; break;
    case 130: Pixel = {185, 117}; break;
    case 141: Pixel = {210, 35}; break; // Forward thorn at the top of the coiled vine.
    case 142: Pixel = FSniperPose::Muzzle; break;
    case 210: Pixel = {204, 29}; break;
    case 220: Pixel = {229, 36}; break;
    case 230: Pixel = {210, 52}; break;
    case 241: Pixel = {188, 40}; break;
    case 242: Pixel = {237, 59}; break;
    case 310: Pixel = {128, 57}; break;
    case 320: Pixel = {140, 46}; break;
    case 330: Pixel = {128, 48}; break;
    case 341: Pixel = {202, 58}; break;
    case 342: Pixel = {129, 95}; break;
    case 343: Pixel = {127, 62}; break; // Centre of the accretion disk.
    case 410: Pixel = {153, 56}; break; // Gap between the centre and right merlons.
    case 420:
    case 430: Pixel = {161, 79}; break; // Same opening under the two slate roofs.
    case 441: Pixel = {128, 60}; break;
    case 442: Pixel = {228, 61}; break;
    case 510: Pixel = {127, 49}; break;
    case 520: Pixel = {128, 41}; break;
    case 530: Pixel = {127, 38}; break;
    case 541: Pixel = TowerArt::SoulOrb; break;
    case 542: Pixel = TowerArt::BellSkull; break;
    default: break;
    }
    return Foot + (SocketRight * ((Side ? -1 : 1) * (Pixel.X - 128)) + Up * (248 - Pixel.Y)) * (Height / 248.);
}

void FTowerPaint::Shot(const FTowerCue& Cue, int32 NowMs, FVector Start, FVector Target, int32 Ray) const
{
    using namespace TowerArt;
    const int32 Age = NowMs - Cue.StartMs;
    // Entanglement follows each victim's rendered feet, never the centre of its reserved hex.
    if (Age < 0 || Cue.TowerId == 242 || Cue.Skill == 3012 || Cue.Skill == 3032) return;
    const int32 Travel = Cue.FlightMs();
    if (!Travel)
    {
        if (Age < 630)
            TowerArt::Cast(*this, Target, Cue.Skill, Age / 630.f);
        return;
    }
    const int32 Id = Cue.TowerId;
    const bool Gun = Id == 142, Mortar = Id == 241;
    const int32 Seed = int32(uint32(Cue.StartMs) * 31337u + uint32(Cue.To) * 719u + uint32(Ray));
    const bool Cannon = Id / 100 == 2;
    const bool Physical = (Id / 100 == 1 || Id / 100 == 4) && Id != 441;
    const bool Harvest = Cue.Skill == 3065, Volley = Cue.Skill == 3066;
    const bool Beam = Cue.Skill == 3031;
    const auto Tint = Tone(Id);
    const int32 Level = Id / 10 % 10;
    const float Power = (Volley || Harvest) ? .67f : Cue.Skill ? 1.18f :
        Cannon ? CannonPower(Level) : .72f + Level * .08f;
    const int32 FadeMs = Cannon ? FMarch::CannonFadeMs : Harvest ? 205 : Beam ? 395 : 245;
    if (Age >= Travel + FadeMs) return;
    const auto DX = X * Power, DY = Y * Power;
    const FVector Delta = Target - Start;
    const auto Plane = [&](FVector V)
    {
        return (X * X.Dot(V) + Y * Y.Dot(V)).GetSafeNormal(UE_SMALL_NUMBER, X.GetSafeNormal()) * X.Size();
    };
    const auto Normal = [&](FVector V)
    {
        return (Y * X.Dot(V) - X * Y.Dot(V)).GetSafeNormal(UE_SMALL_NUMBER, Y.GetSafeNormal()) * X.Size();
    };
    const float U = FMath::Min(1.f, float(Age) / Travel);
    const float A = 1.f - FMath::Clamp(float(Age - Travel) / FadeMs, 0.f, 1.f);
    if (Gun && Cue.Skill == 3013)
    {
        // Close the four scope marks on the actual target at contact, then let them fade.
        const double Radius = 14 + 15 * (1 - U) + 8 * (1 - A);
        const auto Ring = Gold.CopyWithNewOpacity(.86f * A);
        Halo(Ink, Target, X * Radius, Y * Radius, Ring, PI * .25f, .075f, Mobile ? 16 : 28);
        for (int32 Side : {-1, 1})
        {
            Stroke(Ink, Target + X * (Side * (Radius - 4)), Target + X * (Side * (Radius + 5)), Y, Ring, Ring);
            Stroke(Ink, Target + Y * (Side * (Radius - 4)), Target + Y * (Side * (Radius + 5)), X, Ring, Ring);
        }
    }
    if (Age < 135 && !Gun && !Harvest && !Ray && !Beam)
    {
        const float Pulse = 1.f - Age / 135.f;
        const auto D = Plane(Delta);
        const float Reach = (Cannon ? 33.f : Physical ? 14.f : 21.f) * Power;
        Flare(Glow, Start + D * (Pulse * Reach * .25f), D * (Reach * Pulse), Normal(D) * (14 * Pulse), Tint, Pulse);
        if (!Physical)
            Halo(Ink, Start, DX * (12 - Pulse * 7), DY * (12 - Pulse * 7), Tint.CopyWithNewOpacity(Pulse), Pulse);
    }
    if (Beam)
    {
        const FVector D = Plane(Delta), W = Normal(Delta);
        const auto End = Start + Delta * U;
        // The white core and the soft edges widen from the same point on the crystal.
        const double Length = FMath::Max(1., (End - Start).Size());
        const auto Neck = FMath::Lerp(Start, End, FMath::Min(.48, 28. / Length));
        const auto Core = Ice.CopyWithNewOpacity(A);
        const auto Edge = Color(.035f, .52f, 1.f, .82f * A);
        const auto Tip = W * (.12 * A), Width = W * (2 * A);
        // Each side feathers out across the beam, including the short section next to the lens.
        for (int32 Side : {-1, 1})
        {
            const auto Inner = Width * (Side * .65), Outer = Width * (Side * 5.6);
            Glow.Quad(Start, Neck + Inner, Neck + Outer, Start + Tip * Side, Edge, Color::Transparent);
            Glow.Quad(Neck + Inner, End + Inner, End + Outer, Neck + Outer, Edge, Color::Transparent);
        }
        Ink.Quad(Start - Tip, Start + Tip, Neck + Width, Neck - Width, Core, Core);
        Stroke(Ink, Neck, End, Width, Core, Color::White.CopyWithNewOpacity(A));
        // Keep a soft, round emitter for the entire fade, including the last frames after impact.
        Flare(Glow, Start, D * (18 * A), W * (18 * A), Color(.09f, .78f, 1.f), A);
        for (int32 I = 1; I <= 3; ++I)
            Halo(Glow, Start + Delta * (U * I * .28), W * (16 * A), D * (5 * A),
                 Ice.CopyWithNewOpacity(A), I + U * PI);
    }
    if (Age >= Travel)
    {
        if (Mortar)
            MortarImpact(*this, Target, 1 - A, Cue.Skill == 3022, Seed);
        else if (Cannon)
            Explosion(*this, Target, 1 - A, Level);
        else
        {
            Flare(Glow, Target, DX * (A * 23), DY * (A * 20), Tint, A);
            if (!Physical)
                Halo(Ink, Target, DX * (19 - 15 * A), DY * (19 - 15 * A), Tint.CopyWithNewOpacity(A), A * PI);
            if (!Harvest)
                SparkFan(Ink, Target, DX, DY, Tint, 1 - A, Mobile || Volley ? 4 : 7);
        }
        return;
    }
    if (Beam) return;
    if (Id == 341 && Cue.Skill == 0)
    {
        ArcaneBolt(*this, Start, Start + Delta * U, Plane(Delta) * Power, Normal(Delta) * Power);
        return;
    }

    // A parabolic path for the shell, flatter for bolts. Volley rays fan apart and reconverge.
    const double Length = FMath::Max(1., Delta.Size());
    const double Lift = Cannon ? FMath::Min(96., .23 * Length) :
        Gun || Cue.Skill == 3064 ? 0. : Harvest ? 45. : FMath::Min(19., .072 * Length);
    const double Spread = Volley ? (Ray % 6 - 2.5) * 16 : Cue.Skill == 3022 ? (Ray % 3 - 1) * 16 : 0.;
    const auto Arch = Y * Lift + Normal(Delta) * Spread;
    const auto At = [&](float Time) { return Start + Delta * Time + Arch * (4 * Time * (1 - Time)); };
    const auto Head = At(U);
    if (Mortar)
    {
        const auto Tangent = Plane(Delta + Arch * (4 - 8 * U));
        MortarRound(*this, Head, Tangent, Normal(Tangent), Start, Delta, Arch, U, Age, Cue.Skill == 3022, Seed);
        return;
    }
    const auto D = Plane(Delta + Arch * (4 - 8 * U)) * Power, N = Normal(D) * Power;
    const int32 Count = Mobile || Physical ? 4 : 9;
    const float Trail = FMath::Min(U, float((Cannon ? 76. : 60.) * X.Size() / Length));
    FVector Last = Head;
    for (int32 I = 1; I <= Count; ++I)
    {
        const float T = float(I) / Count, B = 1 - T;
        const auto P = At(U - Trail * T);
        const auto V = N * ((Cannon || !Physical ? 4.8 : 2.4) * (B + .06));
        Stroke(Glow, Last, P, V, Tint.CopyWithNewOpacity(B * .9f), Tint.CopyWithNewOpacity(B * .63f));
        if (Cannon && !Mobile)
        {
            const auto Smoke = P + DY * (11 * T) + DX * (3 * FMath::Sin(I * 2.4f));
            Ink.Disc(Smoke, DX * (4 + T * 7), DY * (4 + T * 7), Dark.CopyWithNewOpacity(.65f * B),
                     Dark.CopyWithNewOpacity(0), 7);
        }
        else if (!Physical)
        {
            const auto Curl = N * (7 * FMath::Sin(T * 6 + U * 8) * T);
            Stroke(Ink, Last, P + Curl, N * (B * 1.6f), Tint.CopyWithNewOpacity(B), Tint.CopyWithNewOpacity(B * .75f));
            Last = P + Curl;
            continue;
        }
        Last = P;
    }
    if (Cannon)
    {
        Ink.Disc(Head, DX * 8, DY * 8, Dark, Ember, 10);
        Ink.Disc(Head + D, DX * 6, DY * 6, Dark, Dark, 10);
        Facet(Ink, Head + DY * 3 - DX, DX * 2.6, DY * 1.6, Cream, Gold);
        Flare(Glow, Head - D * 8, DX * 9, DY * 8, Gold, .85f);
    }
    else if (Gun)
    {
        // Keep the tracer in front of the barrel even on the first sub-frame.
        const double Span = FMath::Min(12., Length * U / FMath::Max(.001, D.Size()));
        Facet(Ink, Head, D * Span, N * 1.8, Cream, Gold);
        Flare(Glow, Head, D * Span, N * 4, Ember, .94f);
    }
    else if (Id == 141)
    {
        // A barbed thorn with the same ivory point and coral base as the parent vine.
        const FVector Base = Head - D * 16;
        Ink.Quad(Head + D * 8, Base + N * 6, Base + D * 3, Base - N * 6, Dark, Dark);
        for (int32 Sign : {-1, 1})
        {
            const FVector Edge = N * Sign;
            const Color Root = Sign > 0 ? Color(1.f, .16f, .055f) : Color(.55f, .035f, .022f);
            Ink.Quad(Head + D * 4, Head - D * 4 + Edge * 1.8, Base + D * 2 + Edge * 4.3,
                     Base + D * 5, Cream, Root);
        }
    }
    else if (Physical)
        Arrow(Ink, Head, D, N, Tint, Id == 442);
    else
    {
        Flare(Glow, Head, DX * 18, DY * 16, Tint, .8f);
        if (Id / 100 == 5 && !Harvest)
            Skull(Ink, Head, DX, DY, Tint);
        else
        {
            const float Pulse = .84f + .15f * FMath::Cos(14 * U);
            Facet(Ink, Head, N * 6, D * 10, Tint, Dark);
            Facet(Ink, Head, N * (4 * Pulse), D * (9 * Pulse), Color::White, Tint);
            Halo(Glow, Head, N * 9, D * 5, Tint, U * 6);
        }
    }
}

namespace TowerArt
{
// A photon has a hot round centre, soft coloured light and a faint trail behind its motion.
// Use only the additive layer: opaque facets read as shards against the dark courtyard.
void Photon(FSurface& Glow, FVector At, FVector X, FVector Y, FVector Trail, float Radius, float Light)
{
    const FVector Axis = Trail.GetSafeNormal(UE_SMALL_NUMBER, X);
    const FVector Normal = Y * Axis.Dot(X) - X * Axis.Dot(Y);
    const Color HaloBlue(.018f, .33f, 1.f, Light * .82f);
    Glow.Disc(At + Trail*.42, Trail*.65, Normal*(Radius*1.25), HaloBlue, Color::Transparent, 8);
    Glow.Disc(At, X*(Radius*3.4), Y*(Radius*3.4), HaloBlue, Color::Transparent, 10);
    Glow.Disc(At, X*Radius, Y*Radius, Color::White.CopyWithNewOpacity(Light), Ice.CopyWithNewOpacity(0), 10);
}
}

void FTowerPaint::Laser(FVector Start, FVector End, ETowerPhase Phase, float Progress, int32 NowMs) const
{
    using namespace TowerArt;
    const Color Azure(.012f, .22f, 1.f), Cobalt(.006f, .065f, .95f);
    const float Clock = NowMs * .001f;
    if (Phase == ETowerPhase::Charging)
    {
        const float Power = .45f + .55f * Progress;
        const float Swell = 1.f + .055f * FMath::Sin(Clock * 9);
        const float Core = (3.f + 9.f * Progress + 3.f * FMath::Pow(Progress, 5.f)) * Swell;
        // Stagger the incoming paths. Accelerating the phase, not the clock, avoids jumps on replay seeks.
        for (int32 I = 0; I < (Mobile ? 12 : 21); ++I)
        {
            const float Seed = FMath::Frac((I+1) * .75487767f);
            const float T = FMath::Frac(Clock*(.68f+.55f*Seed) + Progress*Progress*4.f + I*.618034f);
            const float Spin = (I%2 ? 1.f : -1.f) * (1.2f + Seed);
            const float Angle = I*2.4f + Clock*.62f + Spin*T;
            const FVector Radial = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
            const FVector Tangent = Y * FMath::Cos(Angle) - X * FMath::Sin(Angle);
            const float Dist = (1.f-T*T) * (31.f + 25.f*Seed);
            const FVector Trail = (Radial*(1.f+T) - Tangent*(Spin*(1.f-T))) * (2.2f + 3.8f*T);
            const float Fade = FMath::SmoothStep(0.f,.22f,T) * (1.f-FMath::SmoothStep(.84f,1.f,T));
            Photon(Glow, Start+Radial*Dist, X, Y, Trail, 1.25f+Seed+T, Power*Fade);
        }
        Glow.Disc(Start, X*(Core*3.1), Y*(Core*3.1), Azure.CopyWithNewOpacity(Power), Color::Transparent, 24);
        Glow.Disc(Start, X*(Core*1.75), Y*(Core*1.75), Blue, Azure.CopyWithNewOpacity(0), 24);
        Glow.Disc(Start, X*Core, Y*Core, Color::White, Ice.CopyWithNewOpacity(0), 24);
        Glow.Disc(Start, X*(Core*3.8), Y*(Core*.23), Ice.CopyWithNewOpacity(Power), Color::Transparent, 16);
        return;
    }
    if (Phase == ETowerPhase::Cooling)
    {
        const float A = 1.f - FMath::SmoothStep(0.f, .26f, Progress);
        if (A > 0) Glow.Disc(Start, X * 16, Y * 16, Blue.CopyWithNewOpacity(A), Color::Transparent);
        return;
    }
    if (Phase != ETowerPhase::Firing) return;
    const FVector Beam = End - Start;
    const auto Along = Beam.GetSafeNormal(UE_SMALL_NUMBER, X.GetSafeNormal()) * X.Size();
    const auto Across = (Y * X.Dot(Beam) - X * Y.Dot(Beam)).GetSafeNormal(UE_SMALL_NUMBER, Y.GetSafeNormal()) * X.Size();
    const float K = 1.f + .028f * FMath::Cos(Clock * 18) + .015f * FMath::Cos(Clock * 39);
    const float Pulse = 1.f - FMath::SmoothStep(0.f, .038f, Progress);
    const float Width = (26.f + 2.f * Pulse) * K;
    // The outer band refracts the scene. UV.y=0 is the beam axis, +-1 is undisturbed background.
    if (Wake && !Beam.IsNearlyZero())
    {
        const float Weight = FMath::SmoothStep(0.f, .022f, Progress) * (1 - FMath::SmoothStep(.94f, 1.f, Progress));
        const Color State(FMath::Frac(Clock * .4f), Weight * (Mobile ? .70f : 1.f),
                          FMath::Min(1.f, float(Beam.Size()) / 4096.f), 1.f);
        const auto R = Across * (Width * 2.85f);
        const int32 First = Wake->Add(Start - R, State, {0,-1});
        Wake->Add(Start + R, State, {0,1});
        Wake->Add(End + R, State, {1,1});
        Wake->Add(End - R, State, {1,-1});
        Wake->Face(First, First+1, First+2);
        Wake->Face(First, First+2, First+3);
    }

    // Fade the near end into the round lens flare. An opaque first cross-section leaves a
    // vertical cut through the flare, especially where the blue border meets the white core.
    const float Neck = FMath::Min(.47f, 42.f / FMath::Max(1.f, float(Beam.Size())));
    const FVector Mouth = Start + Beam*Neck;
    for (int32 Sign : {-1,1})
    {
        const auto Side = Across * (Sign * Width);
        auto Band = [&](FSurface& Layer, float From, float To, Color Inside, Color Outside, float FadeEnd)
        {
            constexpr int32 Sections = 8;
            for (int32 I = 0; I <= Sections; ++I)
            {
                const float T = float(I) / Sections;
                const float Fade = FMath::SmoothStep(0.f, FadeEnd, T);
                const FVector Center = Start + (Mouth-Start)*T;
                const FVector Radius = Side*(1.f-.74f*(1.f-T)*(1.f-T));
                const int32 V = Layer.Add(Center + Radius*From, Inside.CopyWithNewOpacity(Inside.A*Fade));
                Layer.Add(Center + Radius*To, Outside.CopyWithNewOpacity(Outside.A*Fade));
                if (I > 0)
                {
                    Layer.Face(V-2, V, V+1);
                    Layer.Face(V-2, V+1, V-1);
                }
            }
            Layer.Quad(Mouth + Side*From, End + Side*From, End + Side*To, Mouth + Side*To, Inside, Outside);
        };
        Band(Glow, 0.f, .52f, Color::White, Color::White, .25f);
        Band(Glow, 0.f, .52f, Color::White, Ice.CopyWithNewOpacity(.42f), .25f);
        Band(Glow, .52f, .73f, Color::White, Ice.CopyWithNewOpacity(0), .25f);
        Band(Ink, .52f, .79f, Ice.CopyWithNewOpacity(.48f), Azure, .52f);
        Band(Ink, .79f, 1.f, Azure, Cobalt.CopyWithNewOpacity(.78f), .52f);
        Band(Glow, .52f, 1.f, Ice.CopyWithNewOpacity(.42f), Azure.CopyWithNewOpacity(.22f), .42f);
        Band(Glow, 1.f, 1.60f, Cobalt.CopyWithNewOpacity(.5f), Cobalt.CopyWithNewOpacity(0), .55f);

        const int32 Steps = Mobile ? 18 : 36;
        auto Prev = Mouth + Side;
        auto PrevDye = Blue.CopyWithNewOpacity(0.f);
        for (int32 I = 1; I <= Steps; ++I)
        {
            const float T = float(I) / Steps;
            const float Oscillation = FMath::Sin(T*43 - Clock*12 + Sign*.8f);
            const auto Next = Mouth + (End-Mouth)*T + Side*(1 + FMath::Sin(PI*T)*(.13f+.11f*Oscillation));
            const auto Dye = Blue.CopyWithNewOpacity(.45f+.27f*Oscillation);
            Stroke(Glow, Prev, Next, Across*.83, PrevDye, Dye);
            Prev = Next;
            PrevDye = Dye;
        }
    }
    // Analytic particle paths: independent ages, forward travel and outward drift. No simulation RNG.
    const int32 Grains = Mobile ? 24 : 48;
    for (int32 I = 0; I < Grains; ++I)
    {
        const float Seed = FMath::Frac((I+1)*.75487767f);
        const float Age = FMath::Frac(Clock * (1.4f + Seed*1.9f) + I*.618034f);
        const float U = FMath::Frac((I+.5f)*.39117f + Age*(.024f+Seed*.057f));
        const float Fade = FMath::Sin(PI*Age) * FMath::Min(1.f, FMath::Min(U,1-U)*35);
        const float Size = 1.15f + 1.45f*Seed;
        const auto Side = Across * (I % 2 ? 1. : -1.);
        const auto Pos = Start + Beam*U + Side * (Width + Age*(12 + 24*FMath::Frac(I*.317f)));
        const auto Drift = Along + Side*(.15f+Seed*.60f);
        Photon(Glow, Pos, X, Y, -Drift*(Size*3.6f), Size, Fade);
    }
    Glow.Disc(Start, Along*36, Across*32, Blue, Color::Transparent, 20);
    Glow.Disc(Start, Along*18, Across*18, Color::White, Ice.CopyWithNewOpacity(0), 24);
    Glow.Disc(Start + Along*5, Along*17, Across*12, Color::White, Ice.CopyWithNewOpacity(0), 24);
    Glow.Disc(Mouth, Along*14, Across*(Width*1.22f), Ice.CopyWithNewOpacity(.7f), Color::Transparent, 18);
}

void FTowerPaint::Contact(FVector Point, int32 Seed, int32 NowMs) const
{
    using namespace TowerArt;
    const float T = FMath::Frac((NowMs % 1000) * .003f + (Seed % 33) * .312f);
    const float Angle = 2.4f * (Seed % 13) + T;
    const auto U = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
    const auto V = Y * FMath::Cos(Angle) - X * FMath::Sin(Angle);
    for (int32 I = 0; I < (Mobile ? 3 : 6); ++I)
    {
        const FVector Dir = U * FMath::Cos(I*2.4f) + V * FMath::Sin(I*2.4f);
        Photon(Glow, Point + Dir*(18+34*T), X, Y, -Dir*8, 1.8f, FMath::Sin(PI*T));
    }
    Glow.Disc(Point, X * 21, Y * 44, Ice.CopyWithNewOpacity(.92f - .52f * T), Color::Transparent, 16);
}

void FTowerPaint::UnitAuras(FVector Foot, FVector Depth, const FBattle::FAuras& Auras, int32 Serial, int32 NowMs) const
{
    using namespace TowerArt;
    const float Angle = (NowMs % 6000) * (2 * PI / 6000.f) + (Serial % 11) * .57f;
    const float Pulse = .5f + .5f * FMath::Cos(2 * Angle);
    auto Axis = [&](float A) { return X * FMath::Cos(A) + Depth * (.38 * FMath::Sin(A)); };
    // A continuous colored rim stays readable even at the dimmest point of the moving highlight.
    auto Ring = [&](float Radius, Color Edge, Color Light)
    {
        const int32 N = Mobile ? 16 : 24;
        FVector Last = X;
        for (int32 I = 1; I <= N; ++I)
        {
            const float A = I * (2.f * PI / N);
            const auto Next = Axis(A);
            const float Shine = .5f + .5f * FMath::Cos(2 * (A - Angle));
            const auto Lit = Light.CopyWithNewOpacity(.34f + .3f * Shine);
            Ink.Quad(Foot + Last * Radius, Foot + Next * Radius,
                     Foot + Next * (Radius - 3.5), Foot + Last * (Radius - 3.5),
                     Edge.CopyWithNewOpacity(.82f), FMath::Lerp(Light, Color::White, .48f * Shine).CopyWithNewOpacity(.74f));
            Glow.Quad(Foot + Last * (Radius + 4), Foot + Next * (Radius + 4),
                      Foot + Next * Radius, Foot + Last * Radius, Color::Transparent, Lit);
            Glow.Quad(Foot + Last * Radius, Foot + Next * Radius,
                      Foot + Next * (Radius - 10), Foot + Last * (Radius - 10), Lit, Color::Transparent);
            Last = Next;
        }
    };
    if (Auras.MagicAttack > 0)
    {
        Ring(28, Color(.025f, .19f, .92f), Color(.08f, .92f, 1));
        for (int32 I = 0; I < 3; ++I)
        {
            const float A = Angle + I * (2.f * PI / 3);
            const FVector Gem = Foot + Axis(A) * 26.5 + Y * (2.5 + 1.5 * FMath::Sin(3 * A));
            Glow.Disc(Gem, X * 9, Y * 10, Blue.CopyWithNewOpacity(.75f), Color::Transparent, 8);
            Facet(Ink, Gem, X * 3.6, Y * 5.6, Blue, Color(.025f, .22f, 1));
            Facet(Ink, Gem, X * 2.2, Y * 4, Color::White, Ice);
        }
    }
    if (Auras.Defense > 0)
    {
        const float Radius = Auras.MagicAttack > 0 ? 36.f : 28.f;
        Ring(Radius, Color(.91f, .29f, .018f), Gold);
        for (int32 Side : {-1, 1})
        {
            const auto Center = Foot + X * (Side * (Radius - 1.5)) + Y * (3 + Pulse);
            auto Shield = [&](double S, Color Top, Color Tip)
            {
                const auto W = X * (5 * S), H = Y * (5 * S);
                for (int32 Half : {-1, 1})
                    Ink.Quad(Center + H, Center + H + W * Half,
                             Center + W * (.8 * Half) - H * .32, Center - H * 1.2, Top, Tip);
            };
            Glow.Disc(Center, X * 10, Y * 10, Gold.CopyWithNewOpacity(.48f), Color::Transparent, 8);
            Shield(1, Cream, Gold);
            Shield(.66, Color(.14f, .22f, .42f), Dark);
            Facet(Ink, Center, X * 1.5, Y * 2.6, Cream, Gold);
        }
    }
    if (Auras.Gravity > 0)
    {
        Ring(Auras.MagicAttack > 0 || Auras.Defense > 0 ? 20 : 25, Color(.35f, .045f, .73f), Violet);
        for (float Offset : {0.f, .5f})
        {
            const float Phase = FMath::Frac(FMath::Max(0, NowMs) * .00085f + Offset);
            const double Radius = 13 + 9 * Phase;
            Halo(Glow, Foot + Y * (21 * (1 - Phase)), X * Radius, Y * (.34 * Radius),
                 Violet.CopyWithNewOpacity(.85f * FMath::Sin(PI * Phase)), -NowMs * .006f - Serial,
                 .13f, Mobile ? 12 : 18);
        }
    }
}

void FTowerPaint::Conditions(FVector Foot, const FSoldier& Unit, int32 Tick, int32 NowMs, bool MortarBurn) const
{
    using namespace TowerArt;
    const auto& State = Unit.TowerDebuffs;
    const float Age = NowMs * .006f + Unit.Serial;
    if (State.SealFxUntil > Tick && Unit.Sealed(Tick))
    {
        const float Fade = FMath::SmoothStep(0.f, 230.f, float(State.SealFxUntil * BattleTime::Ms - NowMs));
        const auto At = Foot + Y * (9 + 1.4 * FMath::Sin(Age));
        Halo(Glow, At, X * 19, Y * 5, Violet.CopyWithNewOpacity(.94f * Fade), Age, .25f, Mobile ? 12 : 20);
        for (int32 Side : {-1, 1})
        {
            const auto Gem = At + X * (Side * 18);
            Facet(Ink, Gem, X * 2.6, Y * 5, Ice.CopyWithNewOpacity(Fade), Violet.CopyWithNewOpacity(Fade));
            Flare(Glow, Gem, X * 5, Y * 8, Violet, .8f * Fade);
        }
    }
    if (MortarBurn)
    {
        // Fire clings to the lower silhouette after leaving the hex. Keep the face and badge clear.
        for (int32 I = 0; I < (Mobile ? 3 : 5); ++I)
        {
            const float Phase = Age * 2.1f + 4 * I;
            const float T = FMath::Frac(Phase * .12f);
            const float Side = I % 2 ? -1.f : 1.f;
            const auto P = Foot + X * (Side * (8 + I * 2)) + Y * (3 + T * 15);
            FireWisp(Glow, P, Y * (16 + 6 * FMath::Sin(Phase)) + X * (Side * 5), X * 6, Phase,
                     FMath::Sin(T * PI), 5);
            Facet(Glow, P + Y * (T * 18), X, Y * 2.2, Gold.CopyWithNewOpacity(1 - T), Ember.CopyWithNewOpacity(1 - T));
        }
    }
    if (State.Frog(Tick))
    {
        // A compact silhouette for the entire transformed interval, even on a hovering victim.
        const auto Belly = Foot + Y * (10 + 4 * FMath::Max(0.f, FMath::Sin(Age * 1.7f)));
        const Color Moss(.12f, .43f, .038f);
        for (int32 Sign : {-1, 1})
        {
            const auto Leg = Belly + X * (12 * Sign) - Y * 5;
            Ink.Disc(Leg, X * 8, Y * 5.5, Green, Dark, 8);
            Ink.Disc(Leg - Y * 3, X * 7, Y * 2.5, Moss, Dark, 8);
        }
        Ink.Disc(Belly, X * 15, Y * 10, Moss, Dark, 12);
        Ink.Disc(Belly + Y, X * 13.5, Y * 8.5, Green, Moss, 10);
        Ink.Disc(Belly - Y * 4, X * 9, Y * 4.5, Cream, Moss, 10);
        Stroke(Ink, Belly - X * 7, Belly + X * 7, Y, Dark, Dark);
        for (int32 Sign : {-1, 1})
        {
            const auto Eye = Belly + X * (Sign * 7) + Y * 7;
            Ink.Disc(Eye, X * 6.8, Y * 6.8, Green, Dark, 10);
            Ink.Disc(Eye, X * 4.6, Y * 4.6, Cream, Cream, 9);
            Ink.Disc(Eye + X * (Unit.Side ? -1 : 1), X * 2.4, Y * 3.2, Dark, Dark, 8);
            Facet(Ink, Eye + Y * 1.8, X, Y, Color::White, Cream);
        }
    }
    if (State.Rooted(Tick))
    {
        Roots(Foot, Unit.Serial, NowMs - State.RootStart * BattleTime::Ms, State.RootUntil * BattleTime::Ms - NowMs);
    }
    else if (State.Slow(Tick) < 1.f)
    {
        const auto V = Foot + Y * (6.f + FMath::Sin(Age));
        Halo(Ink, V, X * 21, Y * 5.5, Green.CopyWithNewOpacity(.8f), Age * .4f, .20f, 14);
        for (int32 Sign : {-1, 1})
        {
            const auto Stem = V + X * (Sign * 17);
            Stroke(Ink, Foot + X * (Sign * 10), Stem, X * 2.1, Dark, Green);
            Facet(Ink, Stem + Y * 3, X * 3, Y * 6 + X * (Sign * 3), Green, Dark);
        }
    }
    if (State.Aged(Tick))
    {
        // A backwards clock under the victim, with an hourglass beside the feet. Use the
        // battle clock so the sand and dial also stop when paused or reviewing a frame.
        const float Fade = FMath::SmoothStep(0.f, 250.f, float(State.AgeUntil * BattleTime::Ms - NowMs));
        const float Phase = FMath::Frac(NowMs * .0005f + (Unit.Serial & 7) * .125f);
        const auto Rim = Violet.CopyWithNewOpacity(Fade), Sand = Gold.CopyWithNewOpacity(Fade);
        const auto Edge = Dark.CopyWithNewOpacity(Fade), Highlight = Cream.CopyWithNewOpacity(Fade);
        const auto Dial = Foot + Y * 2;
        Halo(Ink, Dial, X * 21, Y * 6, Rim, 0, .14f, Mobile ? 16 : 24);
        for (int32 I = 0; I < 12; ++I)
        {
            const float Angle = I * PI / 6;
            const auto TickMark = X * (21 * FMath::Cos(Angle)) + Y * (6 * FMath::Sin(Angle));
            Stroke(Ink, Dial + TickMark * (I % 3 ? .84 : .65), Dial + TickMark,
                (X * -FMath::Sin(Angle) + Y * FMath::Cos(Angle)) * .85, Sand, Highlight);
        }
        const float HandX = FMath::Cos(2 * PI * Phase), HandY = FMath::Sin(2 * PI * Phase);
        Stroke(Ink, Dial, Dial + X * (17 * HandX) + Y * (5 * HandY), Y * HandX - X * HandY, Highlight, Sand);
        const auto At = Foot + X * (Unit.Side ? 17 : -17) + Y * (19 + 1.5 * FMath::Sin(Age));
        const float Turn = PI * FMath::SmoothStep(.82f, 1.f, Phase);
        const auto R = X * FMath::Cos(Turn) + Y * FMath::Sin(Turn);
        const auto Up = Y * FMath::Cos(Turn) - X * FMath::Sin(Turn);
        Flare(Glow, At, X * 14, Y * 18, Violet, Fade * .72f);
        const float Fill = FMath::Min(1.f, Phase / .82f);
        const auto Level = At + Up * (7 * (1 - Fill));
        for (int32 Sign : {-1, 1})
        {
            const auto V = Up * Sign;
            const auto End = At + V * 9;
            Ink.Quad(End - R * 8, End + R * 8, At + R * 2, At - R * 2, Edge, Edge);
            Ink.Quad(End - R * 6, End + R * 6, At + R, At - R, Rim, Rim);
            if (Sign > 0)
                Ink.Quad(Level - R * (5 - 4 * Fill), Level + R * (5 - 4 * Fill), At + R, At - R, Highlight, Sand);
            else
                Ink.Quad(End - R * 5, End + R * 5, End - V * (7 * Fill) + R, End - V * (7 * Fill) - R, Sand, Highlight);
            Stroke(Ink, End - R * 8, End + R * 8, V * 2.5, Edge, Edge);
            Stroke(Ink, End - R * 7, End + R * 7, V * 1.3, Highlight, Sand);
        }
        Facet(Ink, At - Up * (7 * FMath::Frac(Phase * 8)), R, Up * 1.5, Highlight, Sand);
    }
}

void FTowerPaint::Battlefield(const FBattle& G, const AZTable& Table, const TMap<int32, FUnitPicture>& Pictures,
                              FVector Look, FVector Eye, float ColumnStep, int32 NowMs) const
{
    using namespace TowerArt;
    const auto& Centers = Table.Centers;
    auto CannonPoint = [&](const FTowerCue& Cue)
    {
        const auto Ground = Centers[Cue.To] + FVector::UpVector * 2;
        if (Cue.Target < 0) return Ground;
        const auto* Landing = Table.March.CannonLanding(Cue);
        const auto* Target = Pictures.Find(Cue.Target);
        const auto Foot = Landing ? *Landing : Target ? Target->Foot : Ground;
        if (Cue.TowerId != 241) return Foot;
        // The mortar ignites its original hex even if the target has already left it.
        const FVector Offset(Foot.X - Ground.X, Foot.Y - Ground.Y, 0);
        return Ground + Offset.GetClampedToMaxSize(FireRadius * ColumnStep);
    };
    for (const auto& Fire : G.MortarFires)
    {
        if (!Centers.IsValidIndex(Fire.Cell)) continue;
        auto Center = Centers[Fire.Cell];
        const int32 Contact = Fire.Start * BattleTime::Ms, Age = NowMs - Contact;
        // Spread from the shell's contact point to the whole tile as the coal bed opens.
        if (Age >= 0 && Age < FireSpreadMs)
        {
            const auto* ShotCue = G.TowerCues.FindByPredicate([&](const FTowerCue& Cue)
            {
                return Cue.TowerId == 241 && !Cue.Skill && Cue.From == Fire.Source && Cue.To == Fire.Cell &&
                       Cue.StartMs + Cue.FlightMs() == Contact;
            });
            if (ShotCue)
                Center = FMath::Lerp(CannonPoint(*ShotCue) - FVector::UpVector * 2, Center, double(FireSpread(Age)));
        }
        MortarGround(Fire, Center, ColumnStep, NowMs);
    }
    auto Building = [&](int32 Cell)
    {
        return Table.Buildings.FindByPredicate([&](const FBoardLabel& Label) { return Label.Id == Cell; });
    };
    // The release may still be visible after a tower is razed or the victim has shattered.
    auto Muzzle = [&](int32 Id, int32 Cell, int32 Side)
    {
        const auto* Body = Building(Cell);
        const FVector Foot = Body ? Body->Foot : Centers[Cell] + FVector(-32, 0, 1);
        const double Height = Body ? (Body->Head - Foot).Dot(Y) : ColumnStep * .85;
        if (Body && G.Tiles[Cell].Ship()) return Foot + Y * (Height * .27);
        return Socket(Id, Side, Foot, X, Y, Height);
    };
    // Bring effects forward along the view ray without shifting contact points on the tiled floor.
    auto Front = [&](FVector P, double Depth)
    {
        const double D = (P - Eye).Dot(Look);
        return Eye + (P - Eye) * FMath::Clamp(Depth / FMath::Max(1., D), .1, 1.);
    };
    const float Seconds = NowMs * .001f;
    for (const auto& Cue : G.FleetCues)
    {
        const bool Tide = Cue.Slot == 2;
        const float U = (NowMs - Cue.At * BattleTime::Ms) / (Tide ? 950.f : 665.f);
        if (U < 0 || U >= 1.f) continue;
        const FVector Center = Centers[Cue.Cell] - Look * 45 + FVector::UpVector * 3;
        const float Radius = ColumnStep * (Cue.Radius + (Tide ? .45f : 0.f));
        const float Fade = 1 - FMath::SmoothStep(.45f, 1.f, U);
        const Color Tint = Tide ? Color(.13f,.67f,.96f) : Color(.06f,.67f,.86f);
        const FVector Axis = FVector::ForwardVector;
        if (!Tide)
        {
            // A single pressure ripple inside the range marker keeps the breakers visible.
            const float R = Radius*(.18f+.82f*FMath::Sqrt(U));
            Halo(Glow, Center, X * R, Axis * R, Tint.CopyWithNewOpacity(.38f*Fade), U*5, .024f);
            Halo(Glow, Center, X * Radius, Axis * Radius, Tint.CopyWithNewOpacity(.42f*Fade), 0.f, .016f);
            continue;
        }
        for (int32 J = 0; J < 3; ++J)
        {
            const float K = 1.f - FMath::Frac(U + J / 3.f);
            Halo(Glow, Center, X * (Radius*K), Axis * (Radius*K), Tint.CopyWithNewOpacity(.6f*Fade), U*5+J, .04f);
        }
        for (int32 J = 0; J < 3; ++J)
        {
            FVector Last = Center;
            for (int32 K = 1; K <= 22; ++K)
            {
                const float T = K / 22.f, A = J * (2 * PI / 3) - U * 10 + T * 4;
                const FVector Radial = X * FMath::Cos(A) + Axis * FMath::Sin(A);
                const FVector Tip = Center + Radial * (Radius*T);
                Stroke(Glow, Last, Tip, Radial * (5.f - 4.f*T), Ice.CopyWithNewOpacity(Fade*(1-T)), Tint.CopyWithNewOpacity(Fade*(1-T)));
                Last = Tip;
            }
        }
    }
    int32 LastSource = INDEX_NONE, LastTime = INDEX_NONE, LastSkill = INDEX_NONE, Ray = 0;
    for (const auto& Cue : G.TowerCues)
    {
        if (Cue.TowerId == 242 || Cue.Skill == 3071 || Cue.TowerId / 100 == 6 || NowMs < Cue.StartMs ||
            !Centers.IsValidIndex(Cue.From) || !Centers.IsValidIndex(Cue.To))
            continue;
        if (Cue.Skill == 3032)
        {
            FVector Corners[6];
            for (int32 I = 0; I < 6; ++I) Corners[I] = Table.Corner(I);
            ManaSeal(Centers[Cue.To], Corners, NowMs - Cue.StartMs);
            continue;
        }
        const bool Absorb = Cue.Skill == 3065;
        const int32 Origin = Absorb ? Cue.To : Cue.From;
        const int32 Cell = Absorb ? Cue.From : Cue.To;
        auto A = Muzzle(Cue.TowerId, Origin, Cue.Side);
        auto B = Centers[Cell] + Y * 17;
        if (Cue.TowerId / 100 == 2)
            B = CannonPoint(Cue);
        else if (const auto* Target = Pictures.Find(Cue.Target))
            B = Target->Foot + Y * Target->BodyHeight;
        else if (const auto* Body = Building(Cell); Body && !Absorb)
            B = Body->HitPoint();
        if (Absorb) Swap(A, B);
        const double Depth = FMath::Min((A - Eye).Dot(Look), (B - Eye).Dot(Look)) - 53;
        Ray = Cue.From == LastSource && Cue.StartMs == LastTime && Cue.Skill == LastSkill ? Ray + 1 : 0;
        LastSource = Cue.From;
        LastTime = Cue.StartMs;
        LastSkill = Cue.Skill;
        Shot(Cue, NowMs, Front(A, Depth), Front(B, Depth), Ray);
        if (Cue.TowerId == 210 && !Cue.Skill && G.Tiles[Cue.From].Ship())
        {
            const float Age = (NowMs - Cue.StartMs - Cue.FlightMs()) / 465.f;
            if (Age < 0.f || Age >= 1.f) continue;
            const float Reach = ColumnStep * G.ShipRules(G.Tiles[Cue.From]).ShellRadius;
            if (Reach <= 0) continue;
            const float K = FMath::SmoothStep(0.f, .46f, Age);
            const float Fade = 1.f - FMath::SmoothStep(.36f, 1.f, Age);
            const FVector Center = Centers[Cue.To] - Look * 45 + FVector::UpVector * 3;
            const FVector Axis = FVector::ForwardVector;
            Halo(Glow, Center, X * Reach, Axis * Reach, Color(.06f,.67f,.86f,.58f*Fade), 0.f, .016f);
            const float Wave = Reach * (.13f + .87f*K);
            Halo(Glow, Center, X * Wave, Axis * Wave, Color(.38f,.9f,1.f,.65f*Fade), Age*3, .032f);
        }
    }
    for (const auto& Body : Table.Buildings)
    {
        const int32 Cell = Body.Id;
        const auto& Site = G.Tiles[Cell];
        if (Site.Site != ESite::Tower || !G.TowerStats.IsValidIndex(Site.Tower) || G.TowerBuilding(Site)) continue;
        const auto& Stats = G.TowerStats[Site.Tower];
        const int32 Id = G.Towers[Site.Tower]->GetIntegerField(TEXT("id"));
        const auto Start = Muzzle(Id, Cell, Site.Side) - Look * 5;
        if (Site.Ship())
        {
            if (!G.Gunship(Site)) continue;
            const auto& S = Site.TowerState.Ship;
            const auto& R = G.ShipRules(Site);
            const bool Firing = S.Phase == ETowerPhase::Firing;
            const float Age = float(NowMs) / BattleTime::Ms - S.PhaseAt;
            const float Progress = S.Phase == ETowerPhase::Charging ? float(S.ChargeWork) / R.Charge :
                Age / (Firing ? R.Duration : R.Cooldown);
            const FVector Origin = FMath::Lerp(Body.Foot, Body.Head, .27) - Look * 8;
            // Six overlapping full-size tower flares hide both the ship and the front line.
            const double Scale = Firing ? .22 : .52;
            const FTowerPaint Broadside{Ink, Glow, X * Scale, Y * Scale, Mobile, Wake};
            for (int32 J = 0; J < (Firing ? R.Rays : 1); ++J)
            {
                const int32 EndCell = G.ShipRayEnd(Cell, J);
                if (Firing && EndCell == Cell) continue;
                const FVector End = Centers[EndCell] + Origin - Centers[Cell];
                const double Depth = FMath::Min((Origin - Eye).Dot(Look), (End - Eye).Dot(Look)) - 68;
                Broadside.Laser(Front(Origin, Depth), Front(End, Depth), S.Phase, FMath::Clamp(Progress, 0.f, 1.f), NowMs);
            }
            continue;
        }
        if (Stats.Trait.Id == 3065)
        {
            // Souls circle the finial. Empty sockets stay dark.
            const int32 N = Site.TowerState.Souls;
            for (int32 I = 0; I < N; ++I)
            {
                const float Angle = I * 2 * PI / N + Seconds * 1.4f;
                const auto P = Start + X * (19 * FMath::Cos(Angle)) + Y * (8 * FMath::Sin(Angle));
                Glow.Disc(P, X * 6, Y * 6, Jade.CopyWithNewOpacity(.62f), Color::Transparent, 7);
                Facet(Ink, P, X * 2.1, Y * 3, Ice, Jade);
            }
        }
        if (Stats.Trait.Id == 3003)
        {
            // The tower keeps its own base light. Each recipient draws its combined bonuses once.
            const auto Base = Centers[Cell] + FVector::UpVector * 2;
            Halo(Glow, Base, X * 41, FVector::ForwardVector * 41, Blue.CopyWithNewOpacity(.31f), Seconds * .5f, .038f);
        }
        if (Id != 242) continue;
        const int32 EndCell = G.LaserEndCell(Cell);
        const auto Phase = G.LaserPhase(Cell);
        if (Phase == ETowerPhase::Idle || !Centers.IsValidIndex(EndCell)) continue;
        const float Sub = float(NowMs - G.Tick * BattleTime::Ms) / BattleTime::Ms;
        const float Progress = G.LaserProgress(Cell, Sub);
        const auto End = Centers[EndCell] + Y * 25;
        const double Depth = FMath::Min((Start - Eye).Dot(Look), (End - Eye).Dot(Look)) - 68;
        const FVector A = Front(Start, Depth);
        // Keep the far end at lane height but a full tile beyond both the map and the widest pan.
        // A fixed endpoint at this zoom keeps the beam and its particles steady while dragging.
        const bool Left = Site.Side == 1;
        const double Reach = FMath::Max(Table.Span().X * .5, Table.ViewReach(Depth, Left)) + Table.StepX();
        FVector B = Front(End, Depth);
        B.Y = Left ? -Reach : Reach;
        Laser(A, B, Phase, Progress, NowMs);
        if (Phase != ETowerPhase::Firing || EndCell == Cell) continue;
        // Keep contact sparks on enemy targets between damage ticks.
        for (const auto& Other : Table.Buildings)
        {
            if (G.Tiles[Other.Id].IsEnemySkillBuilding(Site.Side) && G.LaserCovers(Cell, Other.Id))
                Contact(FMath::ClosestPointOnSegment(Front(Centers[Other.Id], Depth), A, B), Other.Id, NowMs);
        }
        for (const auto& Unit : Table.Units)
        {
            const auto& U = G.Army[Unit.Id];
            if (U.Side != 1 - Site.Side || !G.LaserCovers(Cell, U.Cell)) continue;
            const auto* Pic = Pictures.Find(U.Serial);
            if (!Pic) continue;
            const auto C = Front(Pic->Foot + Y * Pic->BodyHeight, Depth);
            const auto Spark = FMath::ClosestPointOnSegment(C, A, B);
            Contact(Spark, U.Serial, NowMs);
            const auto Tint = Ice.CopyWithNewOpacity(.5f);
            Stroke(Glow, Spark, C, X * 1.3, Tint, Blue.CopyWithNewOpacity(.12f));
        }
    }
}
} // namespace ZGame
