#include "ZBlizzardVisual.h"
#include "ZBoardSurface.h"

namespace ZGame
{
namespace BlizzardArt
{
const FVector GroundX = FVector::ForwardVector;
const FVector Z = FVector::UpVector;
const FLinearColor WhiteIce(.83f, 1, 1), SkyIce(.15f, .85f, 1), BlueIce(.018f, .31f, 1), DeepIce(.015f, .075f, .32f);
constexpr float Turn = 2 * PI;
}

void FBlizzardPaint::Star(FVector P, float Radius, float Alpha) const
{
    using namespace BlizzardArt;
    const auto White = WhiteIce.CopyWithNewOpacity(Alpha);
    const auto X = Right * Radius, Y = Up * Radius;
    Light.Quad(P - Y, P + X * .19, P + Y, P - X * .19, White, White);
    Light.Quad(P - X * .81, P + Y * .16, P + X * .81, P - Y * .16, White, White);
}

// The point of the long facet is the contact point. Keep a cobalt edge against pale terrain.
void FBlizzardPaint::Ice(FVector Tip, FVector Axis, FVector Across, float Alpha) const
{
    using namespace BlizzardArt;
    const auto L = Tip + Axis * .66 - Across, R = Tip + Axis * .71 + Across * .88;
    const auto Cap = Tip + Axis, Shoulder = Tip + Axis * .93 + Across * .45;
    const auto Seam = Tip + Axis * .59 - Across * .26;
    const auto Dark = DeepIce.CopyWithNewOpacity(Alpha), Blue = BlueIce.CopyWithNewOpacity(Alpha);
    const auto Cyan = SkyIce.CopyWithNewOpacity(Alpha), White = WhiteIce.CopyWithNewOpacity(Alpha);
    const int32 Base = Ink.Add(Tip, White);
    Ink.Add(L, Dark);
    Ink.Add(Cap - Across * .57, Blue);
    Ink.Add(Shoulder, Cyan);
    Ink.Add(R, Blue);
    Ink.Add(Seam, Cyan);
    for (int32 I = 0; I < 5; ++I)
        Ink.Face(Base + 5, Base + I, Base + (I + 1) % 5);
    Ink.Quad(Tip, L, L + Across * .16, Seam, Dark, Blue);
    Ink.Quad(Tip, Seam, Shoulder, Seam + Across * .24, White, Cyan);
    Ink.Quad(L, Cap - Across * .57, Shoulder, Seam, Cyan, White);
    Ink.Quad(Tip, R - Across * .23, Shoulder, R, White, Cyan);
    Ink.Quad(Seam, Shoulder, R - Across * .23, Seam + Across * .24, Blue, Cyan);
    Ink.Quad(Tip + Axis * .11, Seam, Seam + Across * .2, Tip + Axis * .22, White, White);
}

void FBlizzardPaint::Staff(FVector P, float K, int32 Ms, int32 WindupMs) const
{
    using namespace BlizzardArt;
    const float A = FMath::SmoothStep(0.f, float(WindupMs), float(Ms));
    const float Beat = .5f + .5f * FMath::Cos((Ms - WindupMs) * .001f * Turn);
    const float R = K * (15 + 9 * Beat);
    Light.Disc(P, Right * R, Up * R, BlueIce.CopyWithNewOpacity(A), FLinearColor::Transparent);
    Star(P, R * .7f, A);
    for (int32 I = 0; I < 7; ++I)
    {
        const float T = FMath::Frac(Ms * .0014f + I / 7.f), Angle = I * 2.4f + T * 2.8f;
        const auto D = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
        Star(P + D * ((1 - T) * K * 35), 3 * K, A * T);
    }
}

void FBlizzardPaint::Fall(FVector P, float T, float K, float Lean, float Alpha, FRandomStream& R) const
{
    using namespace BlizzardArt;
    const float H = R.FRandRange(182, 239);
    const auto Ray = Z - Right * Lean;
    const auto Axis = (Up * Up.Z - Right * Lean).GetSafeNormal();
    const auto X = Right * Axis.Dot(Up) - Up * Axis.Dot(Right);
    const float Distance = H * (1 - T) * (1 + .42f * T);
    const auto Tip = P + Ray * Distance;
    const float A = Alpha * FMath::SmoothStep(0.f, .17f, T);
    const float Length = K * R.FRandRange(33, 44), Width = K * R.FRandRange(7, 10);
    const auto Head = Tip + Axis * (Length * .65f);
    const auto Tail = Head + Axis * (K * (46 + 50 * T));
    const auto Side = X * Width;
    Light.Disc(Head, Side * 2.2, Axis * Length, BlueIce.CopyWithNewOpacity(.68f * A), FLinearColor::Transparent, 10);
    Light.Quad(Head - Side, Head + Side, Tail + Side * .12, Tail - Side * .12,
               SkyIce.CopyWithNewOpacity(.65f * A), BlueIce.CopyWithNewOpacity(0));
    for (int32 I = 0; I < 3; ++I)
    {
        const auto D = Side * (I - 1);
        const auto Start = Head + D * 1.08;
        const auto End = FMath::Lerp(Head, Tail, R.FRandRange(.54f, 1.15f)) + D * 1.5;
        Light.Quad(Start - Side * .11, Start + Side * .11, End + Side * .03, End - Side * .03,
                   WhiteIce.CopyWithNewOpacity(A), SkyIce.CopyWithNewOpacity(0));
    }
    Ice(Tip, Axis * Length, Side, A);
    if (K < .65f)
        return;
    Star(Head - Side * .61, Width * .93f, A);
    for (int32 I = 0; I < (Mobile ? 3 : 6); ++I)
    {
        const float F = FMath::Frac(T * 1.8f + I * .38197f);
        const auto Q = FMath::Lerp(Head, Tail, F) + Side * (R.FRandRange(-1.6f, 1.6f) * (1 + F));
        const auto C = SkyIce.CopyWithNewOpacity(A * (1 - F));
        Light.Quad(Q - Axis * 3, Q + X * 1.4, Q + Axis * 5, Q - X * 1.4, C, C);
    }
}

void FBlizzardPaint::Shatter(FVector P, float Age, float K, bool Major, FRandomStream& R) const
{
    using namespace BlizzardArt;
    const float T = Age / (Major ? .53f : .31f);
    if (T >= 1)
        return;
    const float Fade = FMath::Square(1 - T);
    const float Size = K * (19 + 39 * (1 - Fade));
    const float Flash = FMath::Max(0.f, 1 - T * 4);
    Light.Disc(P, Right * Size, GroundX * Size, SkyIce.CopyWithNewOpacity(.91f * Fade),
               BlueIce.CopyWithNewOpacity(0), 12);
    Light.Disc(P + Up * (7 * K), Right * (32 * K), Up * (24 * K), WhiteIce.CopyWithNewOpacity(Flash),
               BlueIce.CopyWithNewOpacity(0), 10);
    if (Major)
    {
        // A low puff of powder expands sideways after the white contact, under the airborne fragments.
        for (int32 I = -1; I <= 1; ++I)
        {
            const auto Q = P + (Right * (I * (11 + 29 * T)) + Up * (5 + 15 * T - 4 * FMath::Abs(I))) * K;
            const float Radius = (9 + T * 27) * K;
            const float Opacity = .42f * Fade * FMath::Min(1.f, T * 10);
            Ink.Disc(Q, Right * Radius * 1.4, Up * Radius * .68, WhiteIce.CopyWithNewOpacity(Opacity),
                     SkyIce.CopyWithNewOpacity(0), 8);
        }
        // Broken wave with short frost fissures lying on the actual tile plane.
        const float Offset = R.FRand() * Turn;
        for (int32 I = 0; I < 12; ++I)
        {
            const float Angle = Offset + I * Turn / 12;
            const auto D = GroundX * FMath::Cos(Angle) + Right * FMath::Sin(Angle);
            const auto Perp = Z.Cross(D);
            const auto Rim = P + D * (Size * .82f);
            const auto Color = SkyIce.CopyWithNewOpacity(Fade);
            Light.Quad(Rim - Perp * (Size * .22), Rim + Perp * (Size * .22), Rim + D * (4 * K) + Perp * 3,
                       Rim + D * (5 * K) - Perp * 4, Color, WhiteIce.CopyWithNewOpacity(0));
            if (I % 2 == 0)
            {
                const auto Bend = P + (D * 14 + Perp * R.FRandRange(-6, 6)) * K;
                const auto End = P + D * R.FRandRange(29, 43) * K;
                Light.Quad(P - Perp, P + Perp, Bend + Perp, Bend - Perp, Color, Color);
                Light.Quad(Bend - Perp, Bend + Perp, End, Bend + D * 5, Color, SkyIce.CopyWithNewOpacity(0));
            }
        }
        Star(P + Up * 6, K * 29, Flash);
    }
    const int32 N = Major ? (Mobile ? 8 : 13) : 4;
    for (int32 I = 0; I < N; ++I)
    {
        const float Angle = (I + R.FRand()) * Turn / N;
        const auto D = GroundX * FMath::Cos(Angle) + Right * FMath::Sin(Angle);
        const float U = T / R.FRandRange(.53f, 1.f);
        const float Range = R.FRandRange(20, 59), Lift = R.FRandRange(9, 42), Spin = R.FRandRange(-7, 7);
        if (U >= 1)
            continue;
        const auto Q = P + (D * (Range * U) + Z * (4 * Lift * U * (1 - U))) * K;
        const float A = FMath::Min(1.f, 3 * (1 - U));
        if (I % 3 == 0)
        {
            const auto Y = Up * FMath::Cos(Spin * U) + Right * FMath::Sin(Spin * U);
            const auto X = Right * FMath::Cos(Spin * U) - Up * FMath::Sin(Spin * U);
            Ice(Q, Y * (K * (12 - 7 * U)), X * (3.4f * K), A);
        }
        else
            Star(Q, K * (5 - 3 * U), A);
    }
}

void FBlizzardPaint::Snow(FVector P, float Time, float Alpha, int32 Count, FRandomStream& R) const
{
    using namespace BlizzardArt;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Cycle = Time * R.FRandRange(.6f, 1.35f) + R.FRand();
        const float U = FMath::Frac(Cycle), Phase = R.FRand() * Turn + Cycle * Turn;
        const float Drift = (U - .5f) * 58 + 10 * FMath::Sin(Phase + Time);
        const auto Q = P + Right * (R.FRandRange(-52, 52) + Drift) + GroundX * R.FRandRange(-49, 49) +
                       Z * (R.FRandRange(75, 206) * (1 - U));
        const float A = Alpha * FMath::Min(1.f, 5 * U * (1 - U)) * (.77f + .22f * FMath::Cos(Phase * 2));
        const float Size = R.FRandRange(.75f, 1.75f);
        const auto C = WhiteIce.CopyWithNewOpacity(A);
        if (I == 0)
        {
            // A few larger six-point flakes rotate slowly through the finer spindrift.
            for (int32 Arm = 0; Arm < 3; ++Arm)
            {
                const float Angle = Phase * .3f + Arm * Turn / 6;
                const auto X = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
                const auto Y = Up * FMath::Cos(Angle) - Right * FMath::Sin(Angle);
                Ink.Quad(Q - X * 4.6, Q + Y * .87, Q + X * 4.6, Q - Y * .87, C, C);
            }
        }
        else if (I % 4 == 0)
            Star(Q, Size * 2.1f, A);
        else
        {
            const auto Tail = (Up - Right * .39) * (I % 3 ? Size * 1.7 : 9);
            Ink.Quad(Q - Up * Size, Q + Right * Size, Q + Tail, Q - Right * Size, C, SkyIce.CopyWithNewOpacity(A * .55f));
        }
    }
}

void FBlizzardPaint::Draw(const FBattle& G, const TArray<FVector>& Centers, int32 NowMs) const
{
    using namespace BlizzardArt;
    if (G.SnowStart >= 0 && NowMs < G.SnowEnd * BattleTime::Ms)
    {
        const float Age = (NowMs - G.SnowStart * BattleTime::Ms) * .001f;
        const float Left = (G.SnowEnd * BattleTime::Ms - NowMs) * .001f;
        const float Alpha = FMath::SmoothStep(0.f, .2f, Age) * FMath::SmoothStep(0.f, .4f, Left);
        for (int32 I = 0; I < Centers.Num(); I += 2)
        {
            FRandomStream Random(1757 + I);
            const FVector Offset = Right * Random.FRandRange(-54, 54) + GroundX * Random.FRandRange(-36, 36);
            Snow(Centers[I] + Offset + Z * 3, Age, Alpha, Mobile ? 5 : 9, Random);
        }
    }
    // Budget the decorative layers first. Every cast retains a contact cue in every valid tile.
    int32 Detailed = Mobile ? 2 : 4;
    for (const auto& B : G.Blizzards)
    {
        const int32 Age = NowMs - B.Release * BattleTime::Ms;
        if (Age < 0 || (B.Stopped != INDEX_NONE && B.Stopped <= B.Release))
            continue;
        const int32 End = (B.End - B.Release) * BattleTime::Ms;
        const int32 Stop = B.Stopped == INDEX_NONE ? End : (B.Stopped - B.Release) * BattleTime::Ms;
        const float Time = Age * .001f;
        const float Alpha = FMath::SmoothStep(0.f, .27f, Time) * (1 - FMath::SmoothStep(0.f, 430.f, float(Age - Stop)));
        const bool Full = Detailed-- > 0;
        // Wind skims the floor in short curved wisps between impacts.
        if (Full && Alpha > 0)
        {
            for (int32 I = 0; I < (Mobile ? 2 : 4); ++I)
            {
                const float Phase = Time * 1.16f + I * .25f;
                const float U = FMath::Frac(Phase);
                const auto Start = Centers[B.Cell] + GroundX * (I * 57 - 84) + Z * (9 + 5 * I);
                FVector Prev;
                float Last = 0;
                for (int32 J = 0; J <= 10; ++J)
                {
                    const float S = J * .1f, X = U * 414 - 220 + (S - .5f) * 98;
                    const float A = .45f * Alpha * FMath::Sin(PI * S) * FMath::Sin(PI * U);
                    const auto P = Start + Right * X + Z * (7 * FMath::Sin(.032f * X + Time * 4 + I));
                    if (J)
                        Light.Quad(Prev, Prev + Up * (Last * 6), P + Up * (A * 6), P,
                                   SkyIce.CopyWithNewOpacity(Last), WhiteIce.CopyWithNewOpacity(A));
                    Last = A;
                    Prev = P;
                }
            }
        }
        const int32 Rings = G.RevisedSkillAreas() ? G.SkillRadius(TEXT("3035")).Ceil() : 1;
        int32 Index = 0;
        G.VisitSkillCells(B.Cell, Rings, [&](int32 Cell)
        {
            const int32 I = Index++;
            const FVector Ground = Centers[Cell] + Z * 3;
            const uint32 Seed = uint32(B.Source) * 747796405u ^ uint32(B.Release) * 2891336453u ^ uint32(Cell) * 277803737u;
            if (Alpha > 0)
            {
                FRandomStream R(Seed);
                // Only the local mage spell marks individual damage cells.
                Light.Disc(Ground, Right * 69, GroundX * 69, BlueIce.CopyWithNewOpacity(Alpha * .27f), FLinearColor::Transparent);
                Snow(Ground, Time, Alpha, Full ? (Mobile ? 8 : 15) : 2, R);
            }
            // Screen-independent sampling. A previous wave's fragments can outlive the next launch.
            for (int32 Wave = FMath::Max(0, Age / 1000 - 1); Wave <= Age / 1000 && Wave * 1000 < End; ++Wave)
            {
                const int32 Order = (I + Wave * 5 + B.Source) % 6;
                for (int32 Drop = 0; Drop < (Full ? (Mobile ? 2 : 3) : 1); ++Drop)
                {
                    FRandomStream R(Seed ^ uint32(1 + Wave * 3 + Drop) * 0x9e3779b9u);
                    const bool Major = Drop == 0;
                    const int32 Hit = Wave * 1000 + (Major ? (I ? 645 + Order * 54 + R.RandRange(0, 32) : 1000)
                        : (Drop == 1 ? 355 : 685) + R.RandRange(0, 265));
                    const int32 FallMs = Major ? R.RandRange(385, 485) : R.RandRange(260, 350);
                    if (Hit > Stop || Age < Hit - FallMs || Age >= Hit + (Major ? 530 : 310))
                        continue;
                    const float Angle = R.FRand() * Turn;
                    const float Radius = R.FRandRange(.24f, 1.f) * (Major ? (I ? 28 : 5) : 46);
                    const auto P = Ground + (Right * FMath::Cos(Angle) + GroundX * FMath::Sin(Angle)) * Radius;
                    const float K = Major ? (I ? R.FRandRange(.75f, 1.02f) : 1.24f) : R.FRandRange(.32f, .59f);
                    if (Age < Hit)
                        Fall(P, 1.f - float(Hit - Age) / FallMs, K, R.FRandRange(.26f, .41f), Major ? 1.f : .8f, R);
                    else
                        Shatter(P, (Age - Hit) * .001f, K, Major && Full, R);
                }
            }
        });
    }
}
}
