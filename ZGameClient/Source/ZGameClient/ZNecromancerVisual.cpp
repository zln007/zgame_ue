#include "ZNecromancerVisual.h"
#include "ZGhostVisual.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
namespace NecroArt
{
using Color = FLinearColor;
const Color Dark(.009f,.003f,.024f), Mint(.05f,1.f,.62f), Lime(.64f,1.f,.065f), Violet(.69f,.09f,1.f);
const Color Bone(.94f,1.f,.78f), Gold(1.f,.56f,.06f), Lilac(1.f,.64f,1.f);
// Foot-relative offsets in effect units, sampled from the original uncropped GIFs.
struct FLordSockets
{
    FVector2D Muzzle{44, 36};
    struct FPair { FVector2D Staff, Book; };
    TArray<FPair> Channel;
    static const FLordSockets& Get()
    {
        static const FLordSockets Data;
        return Data;
    }
    FLordSockets()
    {
        FString Json;
        FRow Root;
        const auto File = FPaths::ProjectContentDir() / TEXT("B/battleunits/necromancer_v2/effect/manifest.json");
        if (!FFileHelper::LoadFileToString(Json, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing necromancer lord sockets: %s"), *File);
            return;
        }
        const auto& XY = Root->GetArrayField(TEXT("muzzle"));
        if (XY.Num() == 2)
            Muzzle = {XY[0]->AsNumber(), XY[1]->AsNumber()};
        for (const auto& Row : Root->GetArrayField(TEXT("channel")))
        {
            const auto& V = Row->AsArray();
            if (V.Num() == 4)
                Channel.Add({{V[0]->AsNumber(), V[1]->AsNumber()}, {V[2]->AsNumber(), V[3]->AsNumber()}});
        }
    }
};

Color SpellTint(int32 Slot)
{
    if (Slot == FNecromancerRules::Blast)
        return Color(.20f, 1.f, .04f);
    return Slot == FNecromancerRules::Curse ? Violet : Slot == FNecromancerRules::Raise ? Mint : Lime;
}
void Diamond(FSurface& Ink, FVector P, FVector X, FVector Y, Color Top, Color Bottom)
{
    Ink.Quad(P + Y, P + X, P - Y, P - X, Top, Bottom);
}
}

void FNecromancerPaint::Bolt(FVector Foot, FVector Target, bool Flip, const FImpact& Shot, int32 NowMs) const
{
    using namespace NecroArt;
    const int32 Launch = NowMs - Shot.LaunchMs(), Age = NowMs - Shot.ContactMs();
    const bool Lord = Shot.SourceForm == EUnitForm::Advanced;
    const int32 Windup = Lord ? 65 : ChargeMs; // The skull first points forward on pose 4.
    if (Shot.Projectile != EAttackProjectile::SoulBolt || Launch < -Windup || Age >= BurstMs)
        return;
    static const GhostArt::FFlame Palm{{.002f, .085f, .033f}, {.05f, 1.f, .12f}, {.74f, 1.f, .42f}};
    static const GhostArt::FFlame Skull{{.20f, .034f, .76f}, {.12f, 1.f, .075f}, {.84f, 1.f, .21f}};
    const auto& Fire = Lord ? Skull : Palm;
    const float Phase = (Launch + Windup) * .032f;
    if (Age >= 0)
    {
        const float T = float(Age) / BurstMs, A = FMath::Square(1 - T);
        Glow.Disc(Target, X * (18 + 17*T), Y * (18 + 17*T), Fire.Flame.CopyWithNewOpacity(A), Color::Transparent);
        // The flame turns upward on contact and burns out before the last sparks.
        if (T < .72f)
        {
            const float K = 1 - T / .72f;
            GhostArt::Wisp(Ink, Glow, Target + Y * (T * 19), X * (8 * K), Y * (11 * K), Fire, Phase, K);
        }
        for (int32 I = 0; I < (Mobile ? 5 : 8); ++I)
        {
            const float Angle = I * 2.4f + T * .35f;
            const auto D = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
            const auto N = Y * FMath::Cos(Angle) - X * FMath::Sin(Angle);
            const auto P = Target + D * ((1 - A) * (21 + I%3 * 5)) + Y * (T * 6);
            Diamond(Ink, P, N * (3.2 * (1 - T)), D * (10 * A),
                    Fire.Heart.CopyWithNewOpacity(1 - T), (Lord && I%2 ? Fire.Edge : Fire.Flame).CopyWithNewOpacity(1 - T));
        }
        Diamond(Glow, Target, X * (21 * A), Y * (5 * A), Fire.Heart, Fire.Flame);
        Diamond(Glow, Target, X * (4 * A), Y * (16 * A), Fire.Heart, Fire.Flame);
        return;
    }
    // The base mage opens his palm. The lord holds the skull level through release.
    const float Charge = FMath::Clamp(1.f + float(Launch) / Windup, 0.f, 1.f);
    const auto Socket = Lord ? FLordSockets::Get().Muzzle : FVector2D(26.5 + 5.5 * Charge, 37);
    const FVector Start = Foot + X * ((Flip ? -1 : 1) * Socket.X) + Y * Socket.Y;
    if (Launch < 0)
    {
        const float K = 2 + 6 * Charge;
        GhostArt::Wisp(Ink, Glow, Start, X * K, (Y + X * (Flip ? .18 : -.18)) * K, Fire, Phase, 1);
        return;
    }
    const FVector Delta = Target - Start;
    const float T = float(Launch) / Shot.FlightMs();
    const auto Path = [&](float U) { return Start + Delta * U + Y * (34 * U * (1 - U)); };
    const FVector Head = Path(T);
    const FVector V = Delta + Y * (34 - 68 * T);
    const auto D = (X * V.Dot(X) + Y * V.Dot(Y)).GetSafeNormal(UE_SMALL_NUMBER, X.GetSafeNormal());
    const auto N = Y * D.Dot(X) - X * D.Dot(Y);
    if (T > 0)
    {
        const float Span = FMath::Min(T, float(49 * X.Size() / FMath::Max(1., Delta.Size())));
        // Keep the wisps connected at the tip and let them curl apart behind it.
        for (int32 Sign : {-1, 1})
        {
            const auto Tint = Sign > 0 ? Fire.Flame : Lord ? Fire.Edge : Color(.015f, .76f, .25f);
            FVector Prev = Head, W = N * 5;
            auto Last = Tint;
            const int32 Count = Mobile ? 5 : 9;
            for (int32 I = 1; I <= Count; ++I)
            {
                const float F = float(I) / Count;
                const float Curl = FMath::Min(1.f, T * 5) * F * (1 - F);
                const FVector P = Path(T - Span * F) + N * (Sign * (16 + 9 * FMath::Sin(10*F - Phase)) * Curl)
                                + Y * (F * F * 8 * FMath::Min(1.f, T * 5));
                const FVector Next = N * (5 * FMath::Square(1 - F));
                const auto Shade = FMath::Lerp(Tint, Fire.Edge, F * .55f).CopyWithNewOpacity(1 - F);
                Ink.Quad(Prev + W, Prev - W, P - Next, P + Next, Last, Shade);
                if (I == Count / 2)
                    Diamond(Ink, P + N * (Sign * 24 * Curl), D * (X.Size() * 16 * Curl), N * (6 * Curl), Fire.Heart, Tint);
                Last = Shade;
                Prev = P;
                W = Next;
            }
        }
    }
    // Sweep the upright flame back along the arc without flattening its silhouette.
    const float Sweep = FMath::SmoothStep(0.f, .24f, T);
    const float Angle = FMath::Atan2(float(-D.Dot(X)), float(.42 * Y.Size() - D.Dot(Y))) * Sweep;
    const auto Tail = Y * FMath::Cos(Angle) + X * FMath::Sin(Angle);
    const auto Across = X * FMath::Cos(Angle) - Y * FMath::Sin(Angle);
    GhostArt::Wisp(Ink, Glow, Head, Across * (8 + 1.8 * Sweep),
                   Tail * (8 + Sweep * (4 + FMath::Sin(Phase))), Fire, Phase, 1);
}

void FNecromancerPaint::Passives(FVector Foot, int32 Stars, int32 Age) const
{
    using namespace NecroArt;
    // A short heart and a faceted knowledge gem only when the corresponding passive is unlocked.
    if (Stars < 1 || Age < 0 || Age >= 840) return;
    for (int32 I = 0; I < FMath::Min(Stars, 2); ++I)
    {
        const float T = (Age - I * 120) / 720.f;
        if (T <= 0 || T >= 1) continue;
        const float A = FMath::Sin(PI * T);
        const auto P = Foot + X * ((I ? 1 : -1) * (23 + 7 * A)) + Y * (10 + 42 * T);
        const auto Tint = (I ? Color(.08f,.57f,1.f) : Color(1.f,.08f,.19f)).CopyWithNewOpacity(A);
        const auto Ice = Color::White.CopyWithNewOpacity(A);
        Glow.Disc(P, X * 14, Y * 14, Tint, Color::Transparent, 10);
        if (I)
        {
            Diamond(Ink, P, X * 6, Y * 9, Dark.CopyWithNewOpacity(A), Tint);
            Diamond(Ink, P, X * 4, Y * 7, Ice, Tint);
        }
        else
        {
            for (int32 Sign : {-1, 1})
                Ink.Disc(P + X * (3 * Sign) + Y * 2, X * 3.8, Y * 4, Tint, Tint, 10);
            Diamond(Ink, P - Y, X * 6, Y * 6, Tint, Tint);
            Diamond(Ink, P - X * 3 + Y * 3, X * 1.7, Y * 1.4, Ice, Tint);
        }
    }
}

void FNecromancerPaint::Channel(FVector Staff, FVector Palm, FVector To, int32 Slot, int32 Age) const
{
    using namespace NecroArt;
    const float T = float(Age) / (FNecromancerRules::ReleaseTicks * BattleTime::Ms);
    if (T < 0 || T >= 1) return;
    const auto Tone = SpellTint(Slot);
    const float Weight = FMath::Sin(T * PI);
    // A pair of converging trails carries the color of the incoming spell to its destination.
    for (int32 Sign : {-1, 1})
    {
        const auto From = Sign > 0 ? Staff : Palm;
        Glow.Disc(From, X * 15, Y * 15, Tone.CopyWithNewOpacity(Weight), Color::Transparent);
        const int32 N = Mobile ? 6 : 11;
        FVector Last = From;
        float Width = 0;
        for (int32 I = 0; I <= N; ++I)
        {
            const float U = float(I) / N;
            const float F = FMath::Max(0.f, T - .43f * (1 - U));
            const float Arc = 4 * F * (1 - F);
            const auto P = FMath::Lerp(From, To, F) + Y * (Arc * (35 + 12 * Sign)) +
                           X * (Arc * Sign * 18 * FMath::Cos(F * 5));
            const float Next = U * Weight * 2.5f;
            if (I > 0 && F > 0)
                Ink.Quad(P + Y * Next, P - Y * Next, Last - Y * Width, Last + Y * Width,
                         Tone.CopyWithNewOpacity(U), Tone.CopyWithNewOpacity(U * .75f));
            Last = P;
            Width = Next;
        }
        Glow.Disc(Last, X * 13, Y * 13, Tone, Color::Transparent, 9);
        Diamond(Ink, Last, X * 4, Y * 7, Bone, Tone);
    }
}

void FNecromancerPaint::LordCast(FVector Foot, bool Flip, int32 Pose, int32 Slot, int32 Age, TOptional<FVector> Target) const
{
    using namespace NecroArt;
    constexpr int32 Release = FNecromancerRules::ReleaseTicks * BattleTime::Ms;
    constexpr int32 Afterglow = 310;
    const auto& Track = FLordSockets::Get().Channel;
    if (!Track.IsValidIndex(Pose) || Age < 0 || Age >= Release + Afterglow || (Age < Release && !Target.IsSet()))
        return;
    const auto Side = Flip ? -X : X;
    const auto Socket = [&](FVector2D P) { return Foot + Side * P.X + Y * P.Y; };
    const FVector Staff = Socket(Track[Pose].Staff), Book = Socket(Track[Pose].Book);
    if (Age < Release)
        Channel(Staff, Book, Target.GetValue(), Slot, Age);

    // A broken seal tightens on the raised staff, then opens as the spell lands.
    // The target reservation is already cleared at release. Only local light remains.
    const float T = FMath::Min(1.f, float(Age) / Release);
    const float Out = FMath::Clamp(float(Age - Release) / Afterglow, 0.f, 1.f);
    const float Alpha = FMath::SmoothStep(0.f, .5f, T) * (1 - Out);
    const float Radius = 19 - 9 * T + 14 * Out;
    const auto Tone = SpellTint(Slot).CopyWithNewOpacity(Alpha);
    const auto Light = Bone.CopyWithNewOpacity(Alpha);
    const auto Rim = Violet.CopyWithNewOpacity(Alpha);
    const auto Axis = [&](float A) { return Side * FMath::Cos(A) + Y * FMath::Sin(A); };
    const int32 Steps = Mobile ? 4 : 7;
    for (int32 I = 0; I < 4; ++I)
    {
        const float A = I * PI * .5f + T * 2.5f + Out;
        auto D = Axis(A);
        Diamond(Ink, Staff + D * Radius, Side * 2, Y * 3.6, Light, Tone);
        for (int32 J = 1; J <= Steps; ++J)
        {
            const auto Next = Axis(A + 1.25f * J / Steps);
            Ink.Quad(Staff + D * Radius, Staff + Next * Radius,
                     Staff + Next * (Radius - 1.7), Staff + D * (Radius - 1.7), Rim, Tone);
            D = Next;
        }
    }
    const float Flash = FMath::Square(T * (1 - Out));
    for (const FVector& P : {Staff, Book})
    {
        Glow.Disc(P, X * 19, Y * 22, Tone.CopyWithNewOpacity(.84f * Flash), Color::Transparent, 12);
        Diamond(Glow, P, X * (12 * Flash), Y * (2.3 * Flash), Light, Tone);
        Diamond(Glow, P, X * (2.2 * Flash), Y * (18 * Flash), Light, Tone);
    }
}

void FNecromancerPaint::PoisonBlast(FVector Center, int32 Age, float Foreshortening,
                                    FSurface& Mist, const FAtlasRect& Smoke) const
{
    using namespace NecroArt;
    // Negative age is the windup. Only a successful release advances past zero.
    constexpr int32 Windup = FNecromancerRules::ReleaseTicks * BattleTime::Ms;
    if (Age <= -Windup || Age >= FPoisonBurst::LifetimeMs) return;
    const float Gather = FMath::SmoothStep(-.9f * Windup, -.18f * Windup, float(Age));
    if (Gather <= 0) return;
    const float T = FMath::Max(0.f, float(Age) / FPoisonBurst::LifetimeMs);
    const float Front = 1 - FMath::Cube(1 - FMath::Min(1.f, T * 1.42f));
    const float Fade = 1 - FMath::SmoothStep(.23f, 1.f, T);
    const float Depth = FMath::Clamp(Foreshortening, .25f, 1.f);
    const Color Pine(.006f, .065f, .031f), Venom(.11f, .63f, .018f), Hot(.86f, 1.f, .18f);
    const auto Core = Center + Y * (12 + 7 * Gather);
    auto Puff = [&](FVector P, float W, float H, float Roll, float Alpha, bool Flip)
    {
        const FVector Across = (X * FMath::Cos(Roll) + Y * FMath::Sin(Roll)) * W;
        const FVector Rise = (Y * FMath::Cos(Roll) - X * FMath::Sin(Roll)) * H;
        Mist.Plate(P - Rise * .5, Across, Rise, Smoke, Venom.CopyWithNewOpacity(Alpha),
                   Flip, Pine.CopyWithNewOpacity(Alpha));
        Mist.Plate(P - Rise * .23, Across * .79, Rise * .78, Smoke, Lime.CopyWithNewOpacity(.74f * Alpha),
                   !Flip, Venom.CopyWithNewOpacity(.43f * Alpha));
    };

    // Roll a single low bank into a compact, brightening cloud. Its lobes become the escaping vapor.
    const float Squeeze = FMath::SmoothStep(-105.f, 0.f, float(Age));
    const float Size = Gather * (1 - .18f * Squeeze);
    const float Heat = Gather * (1 - FMath::SmoothStep(0.f, .44f, T));
    Glow.Disc(Center, X * (50 + 100 * Front), Y * ((50 + 100 * Front) * Depth),
              Venom.CopyWithNewOpacity(.38f * Fade * Gather), Color::Transparent);
    const int32 Count = Mobile ? 8 : 13;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Phase = I * 2.39996f;
        const float A = Phase + .0027f * FMath::Min(Age, 0) + .18f * Front;
        const float Spread = Front * (104 + 18 * FMath::Sin(Phase * 3));
        const float Roll = FMath::Sin(Phase + Age * .006f);
        const float Drift = (19 * Size + Spread) * FMath::Cos(A);
        const float Lift = (12 * Size + Depth * Spread) * FMath::Sin(A) + T * (12 + (I % 4) * 9);
        const float W = (35 + (I % 4) * 4) * Size + (41 + 14 * Roll) * Front;
        const float H = (27 + (I % 3) * 6) * Size + Front * (12 + (I % 4) * 6);
        const float Opacity = (.84f - .27f * Front) * Gather * Fade;
        const auto Offset = X * Drift + Y * Lift;
        // Thinner trails lag behind each rolling edge, breaking up an otherwise uniform ring.
        if (T > 0)
        {
            const float Lag = .48f + .16f * Roll;
            const auto Wake = Core + Offset * Lag + Y * (Front * (11 * Roll + T * 24));
            Puff(Wake, W * 1.23f, H * .82f, .38f * Roll, .58f * Opacity * Front, I % 2 != 0);
        }
        Puff(Core + Offset, W, H, .64f * Roll, Opacity, I % 2 != 0);
    }
    Glow.Disc(Core, X * (32 + 36 * Front), Y * (26 + 16 * Front),
              Lime.CopyWithNewOpacity(Heat * (.27f + .23f * Squeeze)), Color::Transparent);
    if (Age < 0) return;

    // The pressure wave outruns the smoke. Keep a clear center as the vapor breaks apart.
    const float Flash = 1 - FMath::SmoothStep(.02f, .27f, T);
    if (Flash > 0)
    {
        Glow.Disc(Core, X * (42 + 90 * Front), Y * (36 + 44 * Front),
                  Hot.CopyWithNewOpacity(.76f * Flash), Color::Transparent);
        Diamond(Ink, Core, X * (20 + 58 * Front), Y * (8 * Flash),
                Bone.CopyWithNewOpacity(Flash), Lime.CopyWithNewOpacity(Flash));
        Diamond(Ink, Core, X * (6 * Flash), Y * (27 + 24 * Front),
                Bone.CopyWithNewOpacity(Flash), Lime.CopyWithNewOpacity(Flash));
    }
    const float Wave = 1 - FMath::SmoothStep(.13f, .48f, T);
    if (Wave > 0)
    {
        const float Radius = 21 + 122 * (1 - FMath::Cube(1 - T * 2));
        auto Axis = [&](float A) { return X * FMath::Cos(A) + Y * (Depth * FMath::Sin(A)); };
        const int32 Steps = Mobile ? 4 : 7;
        for (int32 I = 0; I < 6; ++I)
        {
            const float A = I * PI / 3 + .22f * T;
            auto Prev = Axis(A);
            float Width = 0;
            for (int32 J = 1; J <= Steps; ++J)
            {
                const float F = float(J) / Steps;
                const auto Next = Axis(A + F * .94f);
                const float Thick = 5 * Wave * FMath::Sin(PI * F);
                Ink.Quad(Center + Prev * Radius, Center + Next * Radius,
                         Center + Next * (Radius - Thick), Center + Prev * (Radius - Width),
                         Hot.CopyWithNewOpacity(Wave), Venom.CopyWithNewOpacity(.18f * Wave));
                Prev = Next;
                Width = Thick;
            }
        }
    }
    // Acid flecks carry the impulse upward, then fall back into the dissipating cloud.
    for (int32 I = 0; I < (Mobile ? 11 : 21); ++I)
    {
        const float A = I * 2.4f;
        const float Life = T / (.5f + (I % 5) * .12f);
        if (Life >= 1) continue;
        const float L = 1 - FMath::Square(1 - Life);
        const auto D = X * FMath::Cos(A) + Y * (Depth * FMath::Sin(A));
        const float Arc = Life * (1 - Life) * (90 + (I % 4) * 35);
        const auto P = Core + D * (9 + L * (84 + (I % 3) * 24)) + Y * Arc;
        const float Alpha = 1 - FMath::SmoothStep(.45f, 1.f, Life);
        const float R = (1.1f + I % 3 * .53f) * Alpha;
        const auto Tip = (D * (1 - Life) + Y * (.65f - Life)) * (R * (2 + Flash * 5));
        Diamond(Ink, P, Y.Cross(X).Cross(Tip).GetSafeNormal() * X.Size() * R, Tip,
                Hot.CopyWithNewOpacity(Alpha), Venom.CopyWithNewOpacity(Alpha));
        Glow.Disc(P, X * R * 2, Y * R * 2, Lime.CopyWithNewOpacity(.44f * Alpha), Color::Transparent, 7);
    }
}

void FNecromancerPaint::Summon(FVector Foot, int32 Age, bool King) const
{
    using namespace NecroArt;
    const float T = Age / 900.f;
    if (T < 0 || T >= 1) return;
    const float Fade = 1 - FMath::SmoothStep(.46f, 1.f, T);
    const auto Rim = (King ? Lime : Mint).CopyWithNewOpacity(Fade);
    const auto Core = (King ? Gold : Bone).CopyWithNewOpacity(Fade);
    const auto Edge = Dark.CopyWithNewOpacity(Fade);
    const float Radius = (King ? 40 : 32) * (.48f + .52f * FMath::SmoothStep(0.f, .29f, T));
    const auto Center = Foot + Y * 2;
    Glow.Disc(Center, X * (Radius * 1.5), Y * (Radius * .75), Rim.CopyWithNewOpacity(Fade * .68f), Color::Transparent);
    // Six broken arcs and rising shards. All geometry is sampled from the battle clock.
    const int32 Steps = Mobile ? 4 : 7;
    auto Axis = [&](float A) { return X * FMath::Cos(A) + Y * (.36 * FMath::Sin(A)); };
    for (int32 I = 0; I < 6; ++I)
    {
        const float A = I * (PI / 3) + T * 1.6f;
        FVector Prev = Axis(A);
        for (int32 J = 1; J <= Steps; ++J)
        {
            const FVector D = Axis(A + J * .87f / Steps);
            Ink.Quad(Center + Prev * Radius, Center + D * Radius, Center + D * (Radius - 5),
                     Center + Prev * (Radius - 5), Rim, Edge);
            Prev = D;
        }
        Diamond(Ink, Center + Axis(A - .09f) * Radius, X * 3, Y * 4, Core, Rim);
        const float Rise = FMath::Clamp((T - (I % 3) * .06f) * 1.15f, 0.f, 1.f);
        const FVector Side = X * (I % 2 ? 1 : -1);
        const auto P = Center + Side * (Radius * (.53 + .23 * (I / 2)) + 5 * FMath::Sin(Rise * 6 + I)) +
                       Y * ((42 + 13 * (I / 2)) * Rise);
        const auto Spike = Y * (5 + 11 * FMath::Sin(PI * Rise)) + Side * 2;
        Diamond(Ink, P, X * 3.6, Spike, Rim, Edge);
        Diamond(Ink, P, X * 1.6, Spike * .61, Core, Rim);
        Glow.Disc(P, X * 9, Y * 16, Rim.CopyWithNewOpacity(.54f * Fade), Color::Transparent, 8);
    }
    if (King)
    {
        const auto P = Foot + Y * (97 + 10 * FMath::SmoothStep(.03f, .55f, T));
        Glow.Disc(P + Y * 7, X * 22, Y * 16, Gold.CopyWithNewOpacity(Fade * .65f), Color::Transparent);
        for (int32 I : {-1, 0, 1})
        {
            const auto Q = P + X * (9 * I);
            const auto Tip = Q + Y * (I ? 12 : 18) + X * (6 * I);
            Ink.Quad(Q - X * 6, Q + X * 6, Tip + X, Tip - X, Edge, Edge);
            Ink.Quad(Q - X * 4 + Y, Q + X * 4 + Y, Tip - Y * 2 + X * .5, Tip - Y * 2 - X * .5, Core, Bone.CopyWithNewOpacity(Fade));
            Ink.Disc(Tip, X * 1.9, Y * 1.9, Core, Core, 8);
        }
        Ink.Quad(P - X * 15 - Y * 2, P + X * 15 - Y * 2, P + X * 15 + Y * 4, P - X * 15 + Y * 4, Edge, Edge);
        Ink.Quad(P - X * 13, P + X * 13, P + X * 13 + Y * 3, P - X * 13 + Y * 3, Core, Bone.CopyWithNewOpacity(Fade));
        Diamond(Ink, P + Y * 3, X * 4, Y * 6, Edge, Edge);
        Diamond(Ink, P + Y * 3, X * 2.6, Y * 4, Rim, Mint.CopyWithNewOpacity(Fade));
    }
}

void FNecromancerPaint::Curse(FVector Center, int32 Age, int32 Left) const
{
    using namespace NecroArt;
    if (Age < 0 || Left <= 0) return;
    const float Fade = FMath::Min(1.f, Left / 350.f);
    const float Hit = 1 - FMath::SmoothStep(40.f, 460.f, float(Age));
    const float Pulse = FMath::Sin(Age * .005f);
    const auto P = Center + Y * (1.8 * Pulse + 19 * Hit);
    const float Scale = .78f + .56f * Hit;
    const auto W = X * Scale, H = Y * Scale;
    const auto Edge = Dark.CopyWithNewOpacity(Fade), Light = Lilac.CopyWithNewOpacity(Fade);
    const auto Purple = Violet.CopyWithNewOpacity(Fade);
    Glow.Disc(P, W * 18, H * 19, Violet.CopyWithNewOpacity(Fade * (.57f + .13f * Pulse)), Color::Transparent);
    // Split shield with a lightning-shaped gap and a downward chevron.
    for (int32 Sign : {-1, 1})
    {
        const auto R = W * Sign;
        const auto Base = P + R * (1.4 + Hit * 5);
        Ink.Quad(Base + H * 9, Base + R * 9 + H * 6, Base + R * 8 - H * 4, Base - H * 10, Edge, Edge);
        Ink.Quad(Base + H * 7, Base + R * 7 + H * 5, Base + R * 6 - H * 3, Base - H * 7, Light, Purple);
        Ink.Quad(P - H * 16, P + R * 7 - H * 10, P + R * 7 - H * 7, P - H * 12, Light, Purple);
    }
    Ink.Quad(P + W * 2 + H * 9, P + W * 4 + H * 9, P + H, P - W * 4 - H, Edge, Edge);
    Ink.Quad(P - H, P + W * 4 + H, P - W * 2 - H * 9, P - W * 4 - H * 9, Edge, Edge);
}
}
