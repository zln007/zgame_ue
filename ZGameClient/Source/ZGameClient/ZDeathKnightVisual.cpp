#include "ZDeathKnightVisual.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
namespace KnightArt
{
using Color = FLinearColor;
const Color Violet(.57f,.12f,1.f);
const Color Scarlet(1.f,.009f,.018f), Coal(.008f,.001f,.004f), Blood(.31f,.002f,.012f);
const Color Ember(1.f,.082f,.047f);
constexpr float Turn = 2 * PI;

// Coordinates are normalized within the visible crop. The two sword arcs have different timing.
struct FBladeTip
{
    int32 First = 0;
    TArray<FVector2D> Points;
    explicit FBladeTip(const TCHAR* Dir)
    {
        FRow Root;
        FString Json;
        const auto Path = FPaths::ProjectContentDir() / TEXT("B/battleunits") / Dir / TEXT("effect/sword.json");
        if (!FFileHelper::LoadFileToString(Json, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing sword anchors: %s"), *Path);
            return;
        }
        First = Root->GetIntegerField(TEXT("firstFrame")) - 1;
        for (const auto& V : Root->GetArrayField(TEXT("tipUV")))
        {
            const auto& UV = V->AsArray();
            Points.Emplace(UV[0]->AsNumber() - .5, .5 - UV[1]->AsNumber());
        }
    }
};

void Gem(FSurface& S, FVector P, FVector X, FVector Y, Color A, Color B)
{
    S.Quad(P + Y, P + X, P - Y, P - X, A, B);
}

void Ring(FSurface& S, FVector P, FVector X, FVector Y, float Phase, int32 N, Color C, float Width, float Gap = 0)
{
    auto At = [&](float A) { return X * FMath::Cos(A) + Y * FMath::Sin(A); };
    for (int32 I = 0; I < N; ++I)
    {
        const FVector A = At(Phase + Turn * I / N), B = At(Phase + Turn * (I + 1 - Gap) / N);
        S.Quad(P + A, P + B, P + B * (1 - Width), P + A * (1 - Width), C, C);
    }
}

float Ease(float A, float B, float T) { return FMath::SmoothStep(A, B, T); }

void Smoke(FSurface& Fog, const FAtlasRect& Sheet, FVector Center, FVector Width, FVector Height,
           int32 Ms, Color Tint, bool Flip = false)
{
    constexpr int32 Side = 160, Columns = 6, Count = 30;
    const int32 I = FMath::Max(0, Ms) % FDeathKnightPaint::MistPeriodMs * Count / FDeathKnightPaint::MistPeriodMs;
    Fog.Plate(Center - Height * .5, Width, Height, Sheet.Part(I % Columns * Side, I / Columns * Side, Side, Side), Tint, Flip);
}
}

void FDeathKnightPaint::Aura(FVector Foot, int32 Ms, bool Source, FSurface& Layer, const FAtlasRect& Sheet) const
{
    using namespace KnightArt;
    // The rim stays still. Only the upright glyphs travel, so that perspective
    // does not turn a narrow rune into a line at the front of the ellipse.
    const float Phase = Turn * ((Ms % RunePeriodMs) / float(RunePeriodMs));
    const float Pulse = .5f + .5f * FMath::Cos(4 * Phase);
    if (!Source)
    {
        // Beneficiaries, including the raised army, get one soft ring at their feet.
        Layer.Plate(Foot - Y * 18, X * 82, Y * 36, Sheet.Part(0, 112, 192, 88),
                    Color(1, 1, 1, .82f + .16f * Pulse));
        return;
    }
    constexpr float Width = 118.f, Height = 52.f;
    Layer.Plate(Foot - Y * (Height * .5), X * Width, Y * Height, Sheet.Part(0, 0, 256, 112),
                Color(1, 1, 1, .92f + .08f * Pulse));
    constexpr int32 Count = 10;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Angle = Turn * I / Count - Phase;
        const float Shine = FMath::Pow(.5f + .5f * FMath::Cos(Angle - 3 * Phase), 4.f);
        const auto P = Foot + X * (Width * .356f * FMath::Cos(Angle)) + Y * (Height * .292f * FMath::Sin(Angle));
        constexpr float Radius = 7.7f;
        const int32 Mark = I % 8;
        const Color Tint = FMath::Lerp(Color(.64f,.21f,1.f), Color(1,.88f,1), Shine);
        Layer.Plate(P - Y * Radius, X * (Radius * 1.58), Y * (Radius * 2),
            Sheet.Part(Mark * 32, 224, 32, 32), Tint);
        if (Shine > .15f)
            Glow.Disc(P, X * 10, Y * 9, Violet.CopyWithNewOpacity(.45f * Shine), Color::Transparent, 10);
    }
    for (int32 Side : {-1, 1})
    {
        const FVector P = Foot + X * (Side * Width * .446f);
        Glow.Disc(P, X * 11, Y * 9, Violet.CopyWithNewOpacity(.4f + .24f * Pulse), Color::Transparent, 10);
        Gem(Glow, P, X * 4, Y * 7, Color(.97f,.67f,1.f,.7f), Violet.CopyWithNewOpacity(.4f));
    }
}

void FDeathKnightPaint::Blade(FVector Center, FVector Axis, FVector Height, bool Advanced, int32 Frame, bool IsPact, int32 ToRelease) const
{
    using namespace KnightArt;
    static const FBladeTip Base(TEXT("death_knight")), Lord(TEXT("death_knight_v2"));
    const auto& Track = Advanced ? Lord : Base;
    const int32 Index = Frame - Track.First;
    if (!Track.Points.IsValidIndex(Index) || ToRelease < -190) return;
    const auto UV = Track.Points[Index];
    const FVector Tip = Center + Axis * UV.X + Height * UV.Y;
    const auto Tint = IsPact ? Blood : Scarlet;
    const float Energy = FMath::SmoothStep(-190.f, 0.f, float(ToRelease)) * (1 - FMath::SmoothStep(0.f, 580.f, float(ToRelease)));
    const float R = 5 + 15 * Energy;
    const Color Edge = Tint.CopyWithNewOpacity(Energy);
    Glow.Disc(Tip, X * R, Y * R, Edge, Color::Transparent);
    Gem(Glow, Tip, X * R, Y * (R * .10), Edge, Edge);
    Gem(Ink, Tip, X * (R * .17), Y * (R * .78), Color::White.CopyWithNewOpacity(Energy), Edge);
    for (int32 I = 0; I < (Mobile ? 5 : 9); ++I)
    {
        const float Angle = I * 2.4f + ToRelease * .003f;
        const float D = (1 - Energy) * (17 + 6 * (I % 3)) + 3;
        const FVector P = Tip + (X * FMath::Sin(Angle) + Y * FMath::Cos(Angle)) * D;
        Gem(Glow, P, X * 1.1, Y * 2.7, Edge, Color::Transparent);
    }
}

// Darken the actual sampled pose. A fully materialized unit still writes depth,
// so wisps behind it cannot wash out its face or weapons.
FLinearColor FDeathKnightPaint::RaisedTint(int32 Age, int32 Remaining)
{
    using namespace KnightArt;
    const float Show = Ease(0, 125, Age) * Ease(0, 600, Remaining);
    const float Pulse = .5f + .5f * FMath::Cos(Age * .005f);
    return FLinearColor(.60f + .19f * Pulse, .059f + .023f * Pulse, .076f + .027f * Pulse, Show);
}

// The ground seal opens first, followed by a vertical burst and its falling cinders.
void FDeathKnightPaint::Rise(FVector Foot, int32 Age, bool Departing) const
{
    if (Age < 0 || Age >= 950) return;
    using namespace KnightArt;
    const float T = Age / 950.f, A = 1 - Ease(.48f, 1, T);
    const float R = Departing ? 41 - 30 * T : 14 + 28 * Ease(0, .32f, T);
    const Color Red = Scarlet.CopyWithNewOpacity(A);
    Ink.Disc(Foot, X * R, Y * (R * .38), Coal.CopyWithNewOpacity(A), Blood.CopyWithNewOpacity(.42f * A), 22);
    Ring(Ink, Foot, X * R, Y * (R * .38), -T, 24, Red, .09f);
    Ring(Glow, Foot, X * (R * .82), Y * (R * .30), T, 12, Red, .12f, .18f);
    for (int32 I = 0; I < (Mobile ? 7 : 12); ++I)
    {
        const float Angle = I * 2.4f + .48f * T;
        const float P = FMath::Clamp(T * 1.28f - .062f * (I % 5), 0.f, 1.f);
        const float Beam = Ease(0, .24f, P) * (1 - Ease(.28f, .97f, P));
        const auto Root = Foot + X * (FMath::Cos(Angle) * R * .84) + Y * (FMath::Sin(Angle) * R * .30);
        const auto Top = Root + Y * ((58 + I % 4 * 19) * Ease(0, .44f, P) + P * 22) + X * (6 * P * FMath::Sin(Angle));
        const auto Width = X * ((I % 3 + 3) * Beam);
        Ink.Quad(Root - Width, Root + Width, Top + Width * .2, Top - Width * .2,
                 Coal.CopyWithNewOpacity(Beam), Blood.CopyWithNewOpacity(0));
        Glow.Quad(Root - Width * .48, Root + Width * .48, Top, Top, Scarlet.CopyWithNewOpacity(Beam), Color::Transparent);
        Gem(Glow, Top, X * (1.8 * Beam), Y * (6 * Beam), Red, Color::Transparent);
    }
}

void FDeathKnightPaint::Shroud(FVector Foot, FVector Back, int32 Age, int32 Remaining, int32 Serial,
                              int32 ShieldLeft, FSurface& Fog, const FAtlasRect& Mist) const
{
    using namespace KnightArt;
    const float A = Ease(20, 370, Age) * Ease(0, 520, Remaining);
    if (A <= 0) return;
    const int32 Clock = Age + (Serial & 31) * 101;
    const float Spin = Turn * (Clock % MistPeriodMs) / MistPeriodMs;
    // Curling rear plumes use the body's depth. Front tendrils have independent pitch and phase.
    Smoke(Fog, Mist, Back + Y * 37, X * 106, Y * 111, Clock, Color(.47f,.05f,.09f,.98f * A));
    for (int32 D : {-1,1})
    {
        const float Phase = Spin + D * 1.52f;
        const auto P = Foot + X * ((29 + 4 * FMath::Sin(Phase)) * D) + Y * (20 + 8 * FMath::Cos(Phase));
        Smoke(Fog, Mist, P, X * 41, Y * 68, Clock + (D + 1) * 227, Color(.23f,.043f,.08f,.83f * A), D < 0);
    }
    // Each half-turn passes in front of the soldier, tapers at the flanks and
    // reconnects behind the body. The centre of the helmet remains clear.
    const int32 Count = Mobile ? 10 : 17;
    for (int32 Lane = 0; Lane < 3; ++Lane)
    {
        const float RisePhase = FMath::Frac(Spin / Turn + Lane / 3.f);
        const float Lift = RisePhase * 55;
        const float Envelope = A * FMath::Sin(PI * RisePhase);
        FVector Prev, PrevW;
        for (int32 J = 0; J <= Count; ++J)
        {
            const float T = J / float(Count), Theta = PI * T;
            const float R = 32 + 4 * FMath::Sin(Theta * 2 + Spin + Lane * Turn / 3) + 6 * RisePhase;
            const float Wave = Spin * 2 + T * 5 + Lane * Turn / 3;
            const FVector P = Foot + X * (R * FMath::Cos(Theta)) +
                Y * (Lift + (T - .5f) * 21 - 8 * FMath::Sin(Theta) + 3 * FMath::Sin(Wave));
            const FVector W = Y * (Envelope * (3.5f + 1.6f * FMath::Cos(Wave)) * FMath::Sin(Theta));
            if (J)
            {
                Ink.Quad(Prev - PrevW, P - W, P + W, Prev + PrevW, Coal.CopyWithNewOpacity(.95f * Envelope),
                         Blood.CopyWithNewOpacity(.76f * Envelope));
                const Color Edge = Scarlet.CopyWithNewOpacity(Envelope);
                Glow.Quad(Prev + PrevW, Prev + PrevW * .57, P + W * .57, P + W, Edge, Edge);
            }
            Prev = P;
            PrevW = W;
        }
    }
    for (int32 I = 0; I < (Mobile ? 6 : 11); ++I)
    {
        const float T = FMath::Frac(Clock / 1120.f + I * .618f);
        const float Spark = A * FMath::Sin(T * PI);
        const auto P = Foot + Y * (T * 85) + X * ((I % 2 ? 1 : -1) * (29 + 9 * FMath::Sin(T * 6 + I)));
        Gem(Glow, P, X * (1.6 * Spark), Y * (3.7 * Spark), Scarlet.CopyWithNewOpacity(Spark), Color::Transparent);
    }
    if (ShieldLeft <= 0) return;
    // Only a permanent revenant's opening immunity has this enclosing scarlet ward.
    const float Ward = A * Ease(0, 420, ShieldLeft);
    const FVector C = Foot + Y * 40;
    Ring(Ink, C, X * 43, Y * 47, 0, Mobile ? 26 : 38, Coal.CopyWithNewOpacity(.62f * Ward), .052f);
    Ring(Glow, C, X * 42, Y * 46, 0, Mobile ? 26 : 38, Scarlet.CopyWithNewOpacity(.72f * Ward), .032f);
    for (int32 I = 0; I < 4; ++I)
    {
        const float T = Turn * ((Clock % 4800) / 4800.f + I * .25f);
        const auto D = X * FMath::Cos(T) + Y * FMath::Sin(T), N = X * FMath::Sin(T) - Y * FMath::Cos(T);
        const auto P = C + X * (42 * FMath::Cos(T)) + Y * (46 * FMath::Sin(T));
        Gem(Ink, P, N * 3.6, D * 7, Coal.CopyWithNewOpacity(Ward), Blood.CopyWithNewOpacity(Ward));
        Gem(Glow, P, N * 2, D * 4, Color(1,.23f,.12f,Ward), Scarlet.CopyWithNewOpacity(Ward));
    }
}

void FDeathKnightPaint::Field(FVector Center, int32 Age) const
{
    using namespace KnightArt;
    if (Age < 0 || Age >= FFearBurst::LifetimeMs) return;
    const float A = Ease(0, 185, Age) * Ease(0, 480, FFearBurst::LifetimeMs - Age);
    const float Up = Ease(0, 390, Age);
    const float Phase = Age * .0038f;
    const float Radius = 51 * (.42f + .58f * Up);
    const auto GroundY = FVector::ForwardVector * (Radius * X.Size());
    Ring(Ink, Center, X * Radius, GroundY, Phase, 32, Coal.CopyWithNewOpacity(.9f * A), .12f);
    Ring(Glow, Center, X * Radius, GroundY, Phase, 32, Scarlet.CopyWithNewOpacity(.85f * A), .07f, .1f);
}

// All offsets are relative to the current victim's upper body. A hit flash
// changes the glow, never the attachment point or position of a second mask.
void FDeathKnightPaint::FearMask(FVector Body, int32 Age, int32 MissAge, FSurface& Fog, const FAtlasRect& Mist,
                                 FSurface& Face, const FAtlasRect& Skull) const
{
    using namespace KnightArt;
    if (Age < 0 || Age >= FFearBurst::LifetimeMs) return;
    const float A = Ease(0, 135, Age) * Ease(0, 380, FFearBurst::LifetimeMs - Age);
    const float Flash = MissAge < 0 ? 0 : 1 - Ease(0, 300, MissAge);
    const float Phase = Age * .0038f;
    const float Size = 42 * (.56f + .44f * Ease(0, 210, Age) + .11f * FMath::Sin(PI * Ease(100, 400, Age)) + .09f * Flash);
    Smoke(Fog, Mist, Body, X * 70, Y * 72, Age, Color(.16f,.105f,.18f,.84f * A));
    for (int32 D : {-1,1})
    {
        const auto Side = X * D;
        const auto Offset = Side * (21 + 3 * FMath::Cos(Phase + D));
        Smoke(Fog, Mist, Body + Offset - Y * 6, X * 39, Y * 61, Age + 264 * (D + 1), Color(.15f,.09f,.14f,.8f * A), D < 0);
        for (int32 J = 0; J < (Mobile ? 2 : 4); ++J)
        {
            const float F = FMath::Frac(Age / 880.f + J * .618f + D * .28f + 1);
            const auto Spark = Body + Side * (24 + 6 * FMath::Sin(F * 5 + J)) + Y * (F * 61 - 32);
            Gem(Glow, Spark, X * 1.2, Y * 3, Scarlet.CopyWithNewOpacity(A * FMath::Sin(PI * F)), Color::Transparent);
        }
    }
    Face.Plate(Body - Y * (Size * .5), X * Size, Y * Size, Skull, Color(1,1,1,A));
    const float Pulse = A * (.72f + .22f * FMath::Cos(Phase * 3) + .26f * Flash);
    for (int32 D : {-1,1})
    {
        const auto Eye = Body + X * (D * Size * .149) - Y * (Size * .013);
        Glow.Disc(Eye, X * 9, Y * 7, Scarlet.CopyWithNewOpacity(Pulse), Color::Transparent, 10);
        Gem(Glow, Eye, X * (5 + 6 * Pulse), Y * .85, Color(1,.13f,.018f,Pulse), Scarlet.CopyWithNewOpacity(Pulse));
    }
}

// A small pair of eyes follows the affected soldier after the one-shot field clears.
void FDeathKnightPaint::Fear(FVector Head, int32 Ms, int32 Left, int32 MissAge) const
{
    using namespace KnightArt;
    const float Flash = MissAge < 0 ? 0 : 1 - Ease(0, 320, MissAge);
    const float A = Ease(0, 230, Left);
    const FVector P = Head + Y * (9 + FMath::Sin(Ms * .007f) + 4 * Flash);
    const FVector R = X * (1 + .45f * Flash), U = Y * (1 + .45f * Flash);
    Ink.Disc(P, R * 14, U * 10, Coal.CopyWithNewOpacity(A), Color::Transparent);
    for (int32 D : {-1,1})
    {
        const auto V = R * D;
        Gem(Ink, P + V * 4, V * 4 + U * 2, U * 2.4, Color(1,.65f,.32f,A), Scarlet.CopyWithNewOpacity(A));
        Glow.Disc(P + V * 4, R * 7, U * 5, Scarlet.CopyWithNewOpacity(.85f * A), Color::Transparent, 8);
    }
}

void FDeathKnightPaint::Soul(FVector From, FVector To, int32 Age) const
{
    if (Age < 0 || Age >= 800) return;
    using namespace KnightArt;
    const float T = Age / 800.f;
    auto At = [&](float F)
    {
        F = FMath::Clamp(F, 0.f, 1.f);
        return FMath::Lerp(From, To, F * F) + Y * (FMath::Sin(PI * F) * 42) + X * (FMath::Sin(F * Turn) * 13);
    };
    const float A = 1 - FMath::SmoothStep(.78f, 1.f, T);
    const auto Head = At(T * 1.26f);
    const int32 Count = Mobile ? 7 : 14;
    FVector Last = Head, PrevWidth = FVector::ZeroVector;
    for (int32 I = 1; I <= Count; ++I)
    {
        const float F = float(I) / Count;
        const FVector P = At(T * 1.26f - F * .42f);
        const FVector W = (Last - P).Cross(X.Cross(Y)).GetSafeNormal() * (X.Size() * 4 * (1 - F));
        if (I == 1) PrevWidth = W;
        const float Alpha = A * (1 - F);
        Ink.Quad(Last - PrevWidth * 1.65, Last + PrevWidth * 1.65, P + W * 1.65, P - W * 1.65,
                 Coal.CopyWithNewOpacity(Alpha), Coal.CopyWithNewOpacity(Alpha));
        Glow.Quad(Last - PrevWidth * .58, Last + PrevWidth * .58, P + W * .58, P - W * .58,
                  Scarlet.CopyWithNewOpacity(Alpha), Scarlet.CopyWithNewOpacity(Alpha));
        Last = P;
        PrevWidth = W;
    }
    Ink.Disc(Head, X * 10, Y * 11, Coal.CopyWithNewOpacity(A), Color::Transparent);
    Glow.Disc(Head, X * 12, Y * 13, Scarlet.CopyWithNewOpacity(A), Color::Transparent);
    Gem(Ink, Head, X * 3.2, Y * 5.2, Ember.CopyWithNewOpacity(A), Scarlet.CopyWithNewOpacity(A));
}

void FDeathKnightPaint::Sacrifice(FVector From, FVector To, int32 Age, FSurface& Fog, const FAtlasRect& Mist) const
{
    using namespace KnightArt;
    if (Age < 0 || Age >= 1160) return;
    // The offering collapses into a dark rupture. A high arc remains legible even when
    // both bodies share a formation slot in projection.
    const float Break = Ease(0, 390, Age);
    const float Cloud = 1 - Ease(160, 625, Age);
    if (Cloud > 0)
    {
        const auto Base = From - Y * 24;
        Smoke(Fog, Mist, From + Y * (Break * 19), X * (46 + 48 * Break), Y * (52 + 56 * Break),
              Age, Color(.30f,.025f,.034f,Cloud));
        Ring(Glow, Base, X * (37 * Break), Y * (13 * Break), Break, 18, Scarlet.CopyWithNewOpacity(Cloud), .1f);
        for (int32 I = 0; I < (Mobile ? 7 : 14); ++I)
        {
            const float T = I * 2.4f;
            const auto D = X * FMath::Cos(T) + Y * FMath::Sin(T);
            const auto N = X * FMath::Sin(T) - Y * FMath::Cos(T);
            const auto Tip = From + D * (Break * (26 + (I % 4) * 7)) + Y * (Break * 12);
            const auto Root = FMath::Lerp(From, Tip, .58f) + N * (5 * Break);
            Glow.Quad(Root - N * 1.6, Root + N * 1.6, Tip, Tip, Blood.CopyWithNewOpacity(Cloud), Color::Transparent);
            Gem(Glow, Tip, N * 1.7, D * 4, Scarlet.CopyWithNewOpacity(Cloud), Color::Transparent);
        }
    }

    const float Sign = (From - To).Dot(X) > 0 ? 1.f : -1.f;
    for (int32 I = 0; I < (Mobile ? 2 : 3); ++I)
    {
        const float Time = (Age - I * 80.f) / 540.f;
        if (Time <= 0 || Time >= 1.36f) continue;
        const float A = Ease(0, .17f, Time) * (1 - Ease(.89f, 1.36f, Time));
        const float Height = 64 + I * 12;
        auto At = [&](float T)
        {
            T = FMath::Clamp(T, 0.f, 1.f);
            const float Span = FMath::Sin(PI * T);
            const float Arc = Turn * (T * 1.6f + I / 3.f);
            return FMath::Lerp(From, To, T * T) + Y * ((Height + 8 * FMath::Cos(Arc)) * Span) +
                X * ((Sign * (38 - 21 * T) + 11 * FMath::Sin(Arc)) * Span);
        };
        const auto Tip = At(Time);
        const int32 Segments = Mobile ? 10 : 18;
        FVector P = Tip;
        FVector W = X * 3;
        for (int32 J = 1; J <= Segments; ++J)
        {
            const float T = float(J) / Segments;
            const auto B = At(Time - .43f * T);
            const auto N = (P - B).Cross(X.Cross(Y)).GetSafeNormal() * (X.Size() * (1 - T) * 4.6);
            if (J == 1) W = N;
            const float Bright = A * (1 - T);
            const float PrevA = A * (1 - float(J - 1) / Segments);
            Ink.Quad(P - W * 1.8, P + W * 1.8, B + N * 1.8, B - N * 1.8,
                     Coal.CopyWithNewOpacity(.96f * PrevA), Coal.CopyWithNewOpacity(.96f * Bright));
            Glow.Quad(P - W, P + W, B + N, B - N, Scarlet.CopyWithNewOpacity(.75f * PrevA),
                      Scarlet.CopyWithNewOpacity(.75f * Bright));
            if (!Mobile)
                Glow.Quad(P - W * .36, P + W * .36, B + N * .36, B - N * .36,
                          Ember.CopyWithNewOpacity(PrevA), Ember.CopyWithNewOpacity(Bright));
            P = B;
            W = N;
        }
        Ink.Disc(Tip, X * 14, Y * 15, Coal.CopyWithNewOpacity(A), Color::Transparent);
        Glow.Disc(Tip, X * 15, Y * 16, Scarlet.CopyWithNewOpacity(A), Color::Transparent);
        Gem(Ink, Tip, X * 3.9, Y * 6, Ember.CopyWithNewOpacity(A), Scarlet.CopyWithNewOpacity(A));
    }

    const float Hit = Ease(420, 630, Age) * (1 - Ease(680, 1160, Age));
    if (Hit <= 0) return;
    const float R = 12 + 41 * Ease(470, 1100, Age);
    Ring(Ink, To, X * R, Y * R, Age * .004f, 24, Coal.CopyWithNewOpacity(.9f * Hit), .13f);
    Glow.Disc(To, X * 38, Y * 46, Scarlet.CopyWithNewOpacity(.91f * Hit), Color::Transparent, 20);
    Gem(Glow, To, X * (Hit * 30), Y * 2.2, Ember.CopyWithNewOpacity(Hit), Color::Transparent);
    Gem(Glow, To, X * 3.1, Y * (Hit * 38), Ember.CopyWithNewOpacity(Hit), Color::Transparent);
    Ring(Glow, To, X * R, Y * R, Age * .004f, 24, Scarlet.CopyWithNewOpacity(.78f * Hit), .06f, .15f);
}

void FDeathKnightPaint::Pact(FVector Base, int32 Ms, int32 Stacks) const
{
    using namespace KnightArt;
    // Thin ascending wisps persist for the timed attack bonus.
    for (int32 I = 0; I < (Mobile ? 4 : 7) + FMath::Min(Stacks, 3); ++I)
    {
        const float F = FMath::Frac(Ms / 1210.f + I * .618f);
        const float A = FMath::Sin(F * PI);
        const auto P = Base + X * ((I % 2 ? 1 : -1) * (33 + 6 * FMath::Sin(8 * F + I))) + Y * (F * 63);
        const auto Tip = P + Y * (13 * A) + X * (4 * FMath::Cos(9 * F));
        Ink.Quad(P - X * (3 * A), P + X * (3 * A), Tip, Tip, Blood.CopyWithNewOpacity(A), Coal.CopyWithNewOpacity(0));
        Gem(Glow, P, X * (2.3 * A), Y * (4.8 * A), Ember.CopyWithNewOpacity(A), Scarlet.CopyWithNewOpacity(A));
        Glow.Disc(P, X * 7, Y * 10, Scarlet.CopyWithNewOpacity(.46f * A), Color::Transparent, 7);
    }
}
}
