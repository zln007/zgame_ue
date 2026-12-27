#include "ZTable.h"
#include "ZBoardSurface.h"
#include "ZPortalVisual.h"
#include "ZJudgmentBalance.h"
#include "ZGoldOreLight.h"
#include "ZArcheryLight.h"
#include "ZCavalryLight.h"
#include "ZRiderExit.h"
#include "ZCampDoors.h"
#include "ZGraveExit.h"
#include "ZCryptLight.h"
#include "ZGraveyardLight.h"
#include "ZGrimoireLight.h"
#include "ZManorLight.h"
#include "ZNighthallLight.h"
#include "ZPagodaLight.h"
#include "ZReaperLight.h"
#include "ZArbiterLight.h"
#include "ZTamerHouse.h"
#include "ZTamerExit.h"
#include "ZFoundryLight.h"
#include "ZObservatoryLight.h"
#include "ZOssuaryMist.h"
#include "ZCaptainLight.h"
#include "ZRoostLight.h"
#include "ZSanctumLight.h"
#include "ZSeraphLight.h"
#include "ZCourtyard.h"
#include "ZCombatVisual.h"
#include "ZTowerVisual.h"
#include "ZShipWater.h"
#include "ZFrostVisual.h"
#include "ZInfectionVisual.h"
#include "ZZombieTurn.h"
#include "ZGhostVisual.h"
#include "ZGhostTamerVisual.h"
#include "ZNecromancerVisual.h"
#include "ZDeathKnightVisual.h"
#include "ZArmyBannerVisual.h"
#include "ZOniVisual.h"
#include "ZGargoyleVisual.h"
#include "ZPlagueVisual.h"
#include "ZZombieSlam.h"
#include "ZSpearSweep.h"
#include "ZBlizzardVisual.h"
#include "ZMonkVisual.h"
#include "ZAngelVisual.h"
#include "ZFireballVisual.h"
#include "ZMageVisual.h"
#include "ZHomeGate.h"
#include "ProceduralMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Camera/CameraTypes.h"

using namespace ZGame;

FBuildingImpact FBuildingImpact::Sample(float Age)
{
    FBuildingImpact P;
    if (!(Age >= 0 && Age < Duration))
        return P;
    const auto Ramp = [Age](float Start, float Length) { return FMath::Clamp((Age - Start) / Length, 0.f, 1.f); };
    const auto Ease = [&](float Start, float Length) { return 1 - FMath::Cube(1 - Ramp(Start, Length)); };
    P.Hit = Ramp(0, .048f) * FMath::Pow(1 - Ramp(.082f, .19f), 1.4f);
    P.Surface = (162.f / 255) * Ease(.025f, .05f) * FMath::Pow(1 - Ramp(.088f, .132f), 1.5f);
    P.Lift = Ease(0, .16f);
    P.Column = Ramp(0, .043f) * FMath::Pow(1 - Ramp(.082f, .32f), 1.8f);
    P.Pulse = Age < .078f ? .96f + .125f * Ease(0, .078f) : 1 + .085f * FMath::Square(1 - Ramp(.078f, .22f));
    const float Main = Ease(0, .48f);
    P.SealScale = .93f + .09f * Main;
    P.MainScale = .94f + .43f * Main;
    P.MainAlpha = Ramp(0, .044f) * FMath::Pow(1 - Ramp(.10f, .44f), 1.5f);
    P.EchoScale = .72f + .49f * Ease(.10f, .49f);
    P.EchoAlpha = (200.f / 255) * Ramp(.10f, .065f) * FMath::Pow(1 - Ramp(.20f, .42f), 1.6f);
    return P;
}

namespace
{
constexpr int32 AtlasSize = 2048;
constexpr auto WoodArrow = TEXT("textures/temp/fx/fx_arrow");
constexpr auto IronArrow = TEXT("fx/fx_arrow_iron");
constexpr auto PoisonBubble = TEXT("textures/status/unit_poison_bubble");
constexpr auto UnitGrave = TEXT("textures/unit_grave");
constexpr auto MarshSkull = TEXT("textures/abbey/marsh_skull");
constexpr auto SunkenSkull = TEXT("textures/abbey/marsh_skull_sunk");
constexpr auto CloneSmoke = TEXT("battleunits/oni_samurai/effect/clone_smoke");
constexpr auto OniAuraSheet = TEXT("battleunits/oni_samurai_v2/effect/mask_aura");
constexpr auto JudgmentSeal = TEXT("battleunits/scales_arbiter/effect/judgment");
constexpr auto BurnFlameA = TEXT("textures/status/unit_burn_flame_a");
constexpr auto BurnFlameB = TEXT("textures/status/unit_burn_flame_b");
const FVector Right(0, 1, 0);
constexpr double ClassicPitch = 42., HDPitch = 16.5;
constexpr double IceHeight = 2.4;
constexpr double ThirdRow = 98. / 3.;
const FVector2D Hex[] = {{0, -2*ThirdRow}, {56, -ThirdRow}, {56, ThirdRow},
                         {0, 2*ThirdRow}, {-56, ThirdRow}, {-56, -ThirdRow}};

constexpr float DesktopFov = 32.f, MobileFov = 24.f;

struct FJudgmentField
{
    int32 Cell, Radius;
    float Power, Tilt, Flash;
};

auto JudgmentFields(const FBattle& Game, int32 NowMs)
{
    TArray<FJudgmentField, TInlineAllocator<4>> Fields;
    for (const auto& Trial : Game.ScaleTrials)
    {
        const auto* Judge = Game.Soldier(Trial.Caster);
        if (!Judge) continue;
        const auto& Rules = Game.Cards[Judge->Card].Judgment;
        const int32 Age = NowMs - Judge->AI.Born * BattleTime::Ms;
        const float Pulse = .5f - .5f * FMath::Cos(Age * (.001f * PI));
        const float Progress = Trial.Release == INDEX_NONE ? 0.f : FMath::Clamp(1.f -
            float(Trial.Release * BattleTime::Ms - NowMs) / (Rules.Windup * BattleTime::Ms), 0.f, 1.f);
        const float Charge = FMath::SmoothStep(0.f, 1.f, Progress);
        const float Tilt = .26f * FMath::Sin(UE_TWO_PI * Charge);
        const float Flash = Trial.LastExchange == INDEX_NONE ? 0.f :
            1.f - FMath::SmoothStep(0.f, 380.f, float(NowMs - Trial.LastExchange * BattleTime::Ms));
        const float Fade = Judge->ExpiresAt < 0 ? 1.f :
            FMath::SmoothStep(0.f, 350.f, float(Judge->ExpiresAt * BattleTime::Ms - NowMs));
        const float Power = Fade * (.53f + .07f * Pulse + (Trial.Release != INDEX_NONE ? .12f + .14f * Charge : 0.f));
        // A doubled summon can share the same hex. Keep the brighter warning without stacking opacity.
        auto* Same = Fields.FindByPredicate([&](const FJudgmentField& F)
            { return F.Cell == Judge->Cell && F.Radius == Rules.Radius; });
        if (!Same) Fields.Add({Judge->Cell, Rules.Radius, Power, Tilt, Flash * Fade});
        else
        {
            if (Power > Same->Power) { Same->Power = Power; Same->Tilt = Tilt; }
            Same->Flash = FMath::Max(Same->Flash, Flash * Fade);
        }
    }
    return Fields;
}

void DrawJudgmentField(FSurface& Ink, FSurface& Rim, FSurface& Glow, const FAtlasRect& Seal,
                       const AZTable& Table, const FBattle& Game, const FJudgmentField& Field, int32 NowMs)
{
    const FLinearColor Tint(1, 1, 1, Field.Power), Gold(1, .72f, .20f, Field.Power), Jade(.01f, .26f, .23f, Field.Power * .64f);
    const float Angle = NowMs * (UE_TWO_PI / 8000.f);
    const FVector Axis(FMath::Cos(Angle), FMath::Sin(Angle), 0);

    // One continuous print on the floor, clipped by the same occupied-cell distance as CanWeigh.
    // A shared plane keeps the design unbroken across paving, water and ice.
    const auto& Centers = Table.Centers;
    const auto Origin = Centers[Field.Cell];
    const double Diameter = (2 * Field.Radius + 1) * Table.StepX();
    const auto Ring = Seal.Part(0, 0, 896, 896);
    const FVector Floor(Origin.X, Origin.Y, IceHeight + .35);
    const FJudgmentBalance Balance(Seal, Floor, Diameter, Field.Tilt, Field.Power, Field.Flash);
    // Evaluate both moving glints at shared endpoints to keep the light continuous around corners.
    const auto Glint = [&](const FVector& Point)
    {
        const float Alignment = (Point - Origin).GetSafeNormal2D().Dot(Axis);
        const float Shine = FMath::SmoothStep(.7f, 1.f, FMath::Abs(Alignment));
        return FLinearColor(1, .63f, .14f, Field.Power * (.12f + .64f * Shine));
    };
    FVector Corners[6];
    for (int32 K = 0; K < 6; ++K) Corners[K] = Table.Corner(K);
    for (int32 I = 0; I < Centers.Num(); ++I)
    {
        const int32 Distance = Game.Distance(Field.Cell, I);
        if (Distance > Field.Radius) continue;
        const FVector Center(Centers[I].X, Centers[I].Y, IceHeight + .35);
        const int32 First = Ink.P.Num();
        for (const auto& Offset : Corners)
        {
            const auto P = Center + Offset;
            const auto UV = FVector2D(.5, .5) + FVector2D(P.Y - Origin.Y, Origin.X - P.X) / Diameter;
            Ink.Add(P, Tint, Ring.UV(UV));
        }
        for (int32 K = 1; K < 5; ++K) Ink.Face(First, First + K, First + K + 1);
        Balance.Draw(Ink, Center, Corners);

        // Trace only exposed edges, including the cut where the field reaches the map boundary.
        const auto& Neighbors = Game.Tiles[I].Adjacent;
        if (Neighbors.Num() == 6 && Distance < Field.Radius) continue;
        bool Exposed[6];
        for (int32 K = 0; K < Table.SideCount(); ++K)
        {
            const auto Across = Center + Corners[K] + Corners[(K + 1) % Table.SideCount()];
            Exposed[K] = !Neighbors.ContainsByPredicate([&](int32 N)
                { return (Centers[N] - Across).SizeSquared2D() < 1 && Game.Distance(Field.Cell, N) <= Field.Radius; });
        }
        for (int32 K = 0; K < Table.SideCount(); ++K)
        {
            if (!Exposed[K]) continue;
            const FVector A = Corners[K], B = Corners[(K + 1) % Table.SideCount()];
            // At a concave turn, inset along the shared side so the two hexes meet without a notch.
            const FVector P = Center + A, Q = Center + B;
            const FVector U = Exposed[(K + Table.SideCount() - 1) % Table.SideCount()] ? A : B, V = Exposed[(K + 1) % Table.SideCount()] ? B : A;
            Rim.Quad(P, Q, Q - V * .07, P - U * .07, Gold, Gold);
            Rim.Quad(P - U * .07, Q - V * .07, Q - V * .32, P - U * .32, Jade, Jade.CopyWithNewOpacity(0));
            const int32 Start = Glow.Add(P, Glint(P));
            Glow.Add(Q, Glint(Q));
            Glow.Add(Q - V * .47, FLinearColor::Transparent);
            Glow.Add(P - U * .47, FLinearColor::Transparent);
            Glow.Face(Start, Start + 1, Start + 2);
            Glow.Face(Start, Start + 2, Start + 3);
        }
    }
}

// One short standard at each end. Both pennants share the pole so the colours
// stay on their own sides, even when the camera moves past the centre.
void DrawBoundaryFlag(FSurface& Layer, FVector Foot, FVector Up, double Pixel)
{
    const auto At = [&](double X, double Y) { return Foot + (Right * X + Up * Y) * Pixel; };
    const FLinearColor Ink(.042f, .018f, .035f), Brass(.60f, .27f, .038f), Gold(1.f, .77f, .23f);
    Layer.Disc(Foot, Right * (14 * Pixel), FVector::ForwardVector * (9 * Pixel),
               Ink.CopyWithNewOpacity(.68f), Ink.CopyWithNewOpacity(0));

    for (int32 Side : {-1, 1})
    {
        const auto Flag = [&](double X, double Y) { return At(Side * X, Y); };
        const FLinearColor Cloth = Side < 0 ? FLinearColor(.016f, .24f, .88f) : FLinearColor(.91f, .036f, .065f);
        const FLinearColor Fold = Side < 0 ? FLinearColor(.006f, .066f, .42f) : FLinearColor(.48f, .008f, .032f);
        // A raised fold leads into a forked fly. Inset the cloth to leave a dark hem.
        const auto Pennant = [&](double Inset, FLinearColor Face, FLinearColor Back)
        {
            const auto Top = Flag(11, 26 - Inset), Bottom = Flag(11, 10 + Inset);
            Layer.Quad(Flag(1, 24 - Inset), Top, Bottom, Flag(1, 8 + Inset), Face, Back);
            const int32 I = Layer.Add(Top, Face);
            Layer.Add(Flag(26 - 2 * Inset, 23 - .7 * Inset), Back);
            Layer.Add(Flag(20 - 1.3 * Inset, 15), Back);
            Layer.Add(Flag(26 - 2 * Inset, 7 + 1.3 * Inset), Back);
            Layer.Add(Bottom, Face);
            Layer.Face(I, I + 1, I + 2);
            Layer.Face(I, I + 2, I + 4);
            Layer.Face(I + 4, I + 2, I + 3);
        };
        Pennant(0, Ink, Ink);
        Pennant(1.6, Cloth, Fold);
        Layer.Quad(Flag(9, 21), Flag(12, 17.5), Flag(9, 14), Flag(6, 17.5), Gold, Gold);
    }

    Layer.Quad(At(-2, 27), At(2, 27), At(2, 1), At(-2, 1), Ink, Ink);
    Layer.Quad(At(-.9, 27), At(.9, 27), At(.9, 1), At(-.9, 1), Gold, Brass);
    Layer.Quad(At(0, 33), At(4, 27), At(0, 23), At(-4, 27), Ink, Ink);
    Layer.Quad(At(0, 30.5), At(2.2, 27), At(0, 25), At(-2.2, 27), Gold, Brass);
    Layer.Quad(At(-4, 5), At(4, 5), At(8, 0), At(-8, 0), Ink, Ink);
    Layer.Quad(At(-3, 3.5), At(3, 3.5), At(5, 1), At(-5, 1), Gold, Brass);
}

void DrawTerritoryDivider(FSurface& Ground, const AZTable& Table, const FBattle& Game, FVector2D FieldY, FVector Up)
{
    const int32 Ranks = Table.bLegacy ? Game.Cols : Game.Rows;
    const int32 Width = Table.bLegacy ? Game.Rows : Game.Cols;
    const double Step = Table.bLegacy ? Table.StepX() : Table.StepY();
    const double HalfLength = .5 * (Ranks - 1) * Step;
    const FVector Origin = FVector::UpVector * (IceHeight + .35);
    const FVector Forward = FVector::ForwardVector;
    const FVector Near = Origin - Forward * HalfLength, Far = Origin + Forward * HalfLength;

    // Keep the opening colours on ordinary ground. Taper both sides before neutral terrain.
    const FVector Reach = Right * (.5 * (Table.bLegacy ? Table.StepY() : Table.StepX()));
    const FLinearColor Blue(.018f, .35f, .84f, .10f), Red(.95f, .11f, .045f, .10f);
    const auto Paved = [&](int32 Rank)
    {
        for (int32 Across : {(Width - 1) / 2, Width / 2})
        {
            const int32 Cell = Table.bLegacy ? Across * Game.Cols + Rank : Rank * Game.Cols + Across;
            if (Game.Tiles[Cell].Terrain)
                return false;
        }
        return true;
    };
    for (int32 Rank = 0; Rank < Ranks; ++Rank)
    {
        if (!Paved(Rank))
            continue;
        const FVector Start = Far - Forward * (Rank * Step);
        while (Rank + 1 < Ranks && Paved(Rank + 1))
            ++Rank;
        const FVector Finish = Far - Forward * (Rank * Step);
        for (int32 Side : {-1, 1})
        {
            const FVector Out = Reach * Side;
            const auto Tint = Side < 0 ? Blue : Red;
            const auto Clear = Tint.CopyWithNewOpacity(0);
            if (Start != Finish)
                Ground.Quad(Start, Finish, Finish + Out, Start + Out, Tint, Clear);
            for (int32 End : {-1, 1})
            {
                const auto P = End > 0 ? Start : Finish;
                const int32 I = Ground.Add(P, Tint);
                Ground.Add(P + Out, Clear);
                Ground.Add(P + Forward * (.5 * Step * End), Clear);
                Ground.Face(I, I + 1, I + 2);
            }
        }
    }

    // Anchor the feet to the ground and keep both flags upright above the cards.
    for (int32 End : {-1, 1})
    {
        FVector Foot = End > 0 ? Far : Near;
        const double EdgeY = End > 0 ? FieldY.X + 33 * FMath::Clamp(Table.ScaleAt(Foot), .82f, 1.15f) + 9
                                     : FieldY.Y - 8;
        if ((Table.ProjectAt(Foot).Y - EdgeY) * End < 0)
            Foot.X = Table.GroundAt({0, EdgeY}).Y;
        const double Scale = Table.ScaleAt(Foot);
        DrawBoundaryFlag(Ground, Foot, Up, FMath::Clamp(Scale, .82, 1.15) / Scale);
    }
}

// The two lamps and the door gap are registered in the 256px barracks sprite.
// Head already includes the hit offset and the build/upgrade bounce.
void DrawBarracksLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Flip,
                       int32 Cell, float Time, float Alpha, bool Mobile)
{
    const float Pixel = Size / 256.f;
    const FVector X = Right * (Flip ? -Pixel : Pixel), Y = Up * Pixel;
    const FVector Door = Head - X * 20 - Y * 240;
    const float Phase = Cell * 2.39996f;
    const float Spill = Alpha * (.092f + .021f * FMath::Sin(3.1f * Time + Phase));
    Light.Disc(Door + Y * 43, X * 34, Y * 54, FLinearColor(1, .43, .085, Spill), FLinearColor::Transparent);
    Light.Disc(Door - FVector::ForwardVector * 10 + FVector::UpVector * 2, X * 89, FVector::ForwardVector * (121 * Pixel),
               FLinearColor(1, .46, .11, Spill), FLinearColor::Transparent);

    for (int32 J = 0; J < 2; ++J)
    {
        const FVector Lamp = Head + X * (J ? 29 : -73) - Y * 175;
        const float Seed = Phase + J * 3.7f;
        const float Flame = Alpha * (.74f + .18f * FMath::Sin(Time * 5.3f + Seed)
                                         + .08f * FMath::Sin(Time * 12.7f + Seed * 1.7f));
        Light.Disc(Lamp, X * 30, Y * 35, FLinearColor(1, .35, .045, .23f * Flame), FLinearColor::Transparent, 10);
        Light.Disc(Lamp, X * 7, Y * 10, FLinearColor(1, .74, .24, .49f * Flame), FLinearColor(1, .31, .04, 0), 6);
        if (Mobile)
            continue;

        // Keep one faint drifting ember per lantern, well below the roof and away from the crest.
        const float Life = FMath::Frac(Time * (.61f + .08f * J) + .37f * Cell + .53f * J);
        const float Drift = (J ? 1.f : -1.f) * Life * 9 + 4 * FMath::Sin(Seed + Life * 6);
        const FVector Ember = Lamp + X * Drift + Y * (12 + 40 * Life);
        const float Heat = Alpha * FMath::Square(FMath::Sin(PI * Life));
        Light.Disc(Ember, X * 3, Y * 4, FLinearColor(1, .64, .12, .76f * Heat), FLinearColor(1, .22, .01, 0), 5);
    }
}

// Shared by every camp. The gate lights first, then the team-coloured wave
// stays on the spawn tile while the soldier takes its first step.
void DrawCampSpawn(FSurface& Light, TArray<FSurface>& Layers, const FArtRegion& Ring, FVector Gate,
                   FVector Ground, FVector Up, int32 Side, int32 AgeMs, float Size, bool Mobile,
                   TOptional<FLinearColor> Soul)
{
    const float T = float(AgeMs) / FMarchPose::SpawnDurationMs;
    const float Pulse = 1.f - FMath::SmoothStep(.04f, .55f, T);
    const float Fade = 1.f - FMath::SmoothStep(.22f, 1.f, T);
    const auto Team = Side ? FLinearColor(1, .18, .08) : FLinearColor(.12, .65, 1);
    const auto Tint = Soul.Get(FMath::Lerp(Team, FLinearColor(1, .86, .5), Pulse * .6f));
    const auto Glint = Soul ? FMath::Lerp(Tint, FLinearColor::White, .58f) : FLinearColor(1, .78, .26);
    const auto Trail = Soul.Get(FLinearColor(1, .36, .06));
    const auto Halo = Soul.Get(FLinearColor(1, .48, .08));
    if (Pulse > 0)
    {
        // Camps with a soul tint light their own arches in facade coordinates.
        if (!Soul)
            Light.Disc(Gate, Right * 22, Up * 28, FLinearColor(1, .54, .12, .32f * Pulse), FLinearColor::Transparent, 10);
        Light.Disc(Ground, Right * (40 * Size), FVector::ForwardVector * (36 * Size),
                   Tint.CopyWithNewOpacity(.5f * Pulse), FLinearColor::Transparent, 14);
    }
    const float Diameter = (24 + 60 * (1 - FMath::Cube(1 - T))) * Size;
    const FVector Depth = FVector::ForwardVector * Diameter;
    Layers[Ring.Page].Plate(Ground - Depth * .5, Right * Diameter, Depth, Ring, Tint.CopyWithNewOpacity(.95f * Fade));
    // Across, lift and start time. Stagger the glints so they don't form a line.
    static constexpr struct { float X, Height, Delay; } Glints[] = {
        {-16, 41, 0}, {22, 29, .08f}, {-29, 22, .17f}, {14, 46, .19f}, {-21, 33, .26f}, {28, 19, .02f}};
    const int32 Count = Mobile ? 4 : UE_ARRAY_COUNT(Glints);
    for (int32 J = 0; J < Count; ++J)
    {
        const auto& G = Glints[J];
        const float Life = FMath::Clamp((T - G.Delay) / .74f, 0.f, 1.f);
        const float Power = FMath::Sin(PI * Life);
        if (Power <= 0)
            continue;
        const float Drift = G.X * (1 + .36f * Life);
        const float Rise = G.Height * (1 - FMath::Square(1 - Life));
        const FVector P = Ground + (Right * Drift + Up * (Rise + 2)) * Size;
        const FVector W = Right * (1.65f * Size * Power), H = Up * ((6 - Life * 4) * Size * Power);
        Light.Quad(P + H, P + W, P - H, P - W, Glint.CopyWithNewOpacity(Power), Trail.CopyWithNewOpacity(.22f * Power));
        if (!Mobile)
            Light.Disc(P, W * 4, H * 2, Halo.CopyWithNewOpacity(.18f * Power), FLinearColor::Transparent, 6);
    }
}

// Anchor the duckweed at the waterline. Only the skull faces the camera, so it
// keeps its silhouette at low pitch while the contact shadow stays on the tile.
void DrawMarshSkulls(TArray<FSurface>& Layers, FSurface& Shadow, const FArtRegion& Skull,
                     const FArtRegion& Sunken, FVector Center, FVector Up, int32 Cell)
{
    auto Draw = [&](const FArtRegion& Sprite, double Across, double Depth, double Width, bool Flip)
    {
        const FVector Base = Center + FVector(Depth, Across, .35);
        Shadow.Disc(Base + FVector::ForwardVector * 3, Right * (Width * .68), FVector::ForwardVector * (Width * .42),
                    FLinearColor(.012, .017, .003, .94), FLinearColor::Transparent, 10);
        Layers[Sprite.Page].Plate(Base, Right * Width, Up * (Width * Sprite.Size.Y / Sprite.Size.X), Sprite,
                                  FLinearColor(.94, 1, .81, .98), Flip, FLinearColor(.54, .65, .33, .84));
    };
    // Fixed arrangements leave the centre free and never consume battle randomness.
    switch (Cell % 8)
    {
    case 0: Draw(Sunken, -31, -20, 22, false); break;
    case 1: Draw(Skull, 25, -28, 24, true); break;
    case 2:
        Draw(Skull, -32, -17, 24, false);
        Draw(Sunken, -17, -28, 16, true);
        break;
    case 3: Draw(Sunken, 28, -15, 21, true); break;
    case 4: Draw(Skull, -23, -30, 23, true); break;
    case 5: Draw(Skull, 32, -21, 23, false); break;
    case 6: Draw(Skull, -27, -25, 24, false); break;
    case 7:
        Draw(Sunken, 32, -21, 22, true);
        Draw(Skull, 16, -29, 17, false);
        break;
    }
}

// Preserve the screen position when projecting a point onto the tile at either camera pitch.
FVector ProjectToTile(FVector Point, FVector Eye, double GroundZ)
{
    const FVector Ray = Point - Eye;
    return Point + Ray * ((GroundZ - Point.Z) / Ray.Z);
}

// The sole moves as one piece, the lower leg pivots back to the knee, and the
// rest of the drawing stays rigid. Adjacent strips share the same texel centres.
// Use the same profile for the body, hit flash and projected contact shadow.
void DrawGroundedPlate(FSurface& Layer, const FAtlasRect& R, FVector Base, FVector Up, double W, double H,
                       FLinearColor Top, FLinearColor Bottom, bool Flip, float HoofShift, double Scale)
{
    if (!HoofShift || Scale <= 0.)
    {
        Layer.Plate(Base, Right * W, Up * H, R, Top, Flip, Bottom);
        return;
    }
    const double Sole = FMath::Min(1., 3.5 * Scale / H);
    const double Knee = FMath::Min(1., 14. * Scale / H);
    const FVector Shift = Right * (HoofShift * Scale);
    const auto Strip = [&](double Low, double High, double From, double To)
    {
        if (High <= Low)
            return;
        const double Rows = R.Size.Y - 1.;
        const auto Area = R.Part(0, (1. - High) * Rows, R.Size.X, 1. + (High - Low) * Rows);
        Layer.Plate(Base + Up * (H * Low) + Shift * From, Right * W,
                    Up * (H * (High - Low)) + Shift * (To - From), Area,
                    FMath::Lerp(Bottom, Top, float(High)), Flip, FMath::Lerp(Bottom, Top, float(Low)));
    };
    Strip(0., Sole, 1., 1.);
    Strip(Sole, Knee, 1., FMath::Max(0., (14. - H / Scale) / 10.5));
    Strip(Knee, 1., 0., 0.);
}

// Project the bottom strip onto the tile. Sprite alpha follows each boot, hoof or foundation edge.
void DrawSpriteContact(FSurface& Layer, const FAtlasRect& R, FVector Base, FVector Eye, FVector Up,
                       double GroundZ, float W, float H, float Band, float SpreadWidth, float Alpha, bool Mirror,
                       float HoofShift = 0.f, float ArtScale = 1.f)
{
    if (Alpha <= 0 || Eye.Z <= Base.Z + Band)
        return;
    const double Crop = (R.Size.Y - 1) * (1 - Band / H);
    const auto Strip = R.Part(0, Crop, R.Size.X, R.Size.Y - Crop);
    auto Contact = [&](float Spread, float Opacity)
    {
        const int32 First = Layer.P.Num();
        DrawGroundedPlate(Layer, Strip, Base - Up * Spread, Up, W + 2 * Spread, Band,
                          FLinearColor::Transparent, FLinearColor(.004f, .002f, .009f, Alpha * Opacity),
                          Mirror, HoofShift, ArtScale);
        // Move along the viewing rays so changing pitch or zoom cannot detach the shadow.
        for (int32 I = First; I < Layer.P.Num(); ++I)
        {
            FVector& Point = Layer.P[I];
            Point = ProjectToTile(Point, Eye, GroundZ);
            Layer.N[I] = FVector::UpVector;
        }
    };
    // A dark seam and two progressively lighter edges, batched on the existing atlas page.
    Contact(SpreadWidth * .046f, .22f);
    Contact(SpreadWidth * .025f, .40f);
    Contact(SpreadWidth * .012f, .72f);
}

FLinearColor UpgradeTint(FColor Color, float Opacity)
{
    return FLinearColor::FromSRGBColor(Color).CopyWithNewOpacity(Opacity);
}

void DrawUpgradeWave(const TMap<FString, FArtRegion>& Art, TArray<FSurface>& Layers, const FBuildingImpact& P,
                     FVector Center, FVector Across, FVector Along)
{
    const auto& Bloom = Art.FindChecked(TEXT("buildings/fx/glow"));
    const auto& Halo = Art.FindChecked(TEXT("buildings/fx/cell_halo"));
    auto Ground = [&](const FArtRegion& R, float W, float H, FLinearColor Color)
    {
        if (Color.A > 0)
            Layers[R.Page].Plate(Center - Along * (H * .5), Across * W, Along * H, R, Color);
    };
    Ground(Bloom, 1.75f * P.SealScale, 1.70f * P.SealScale, UpgradeTint({255, 157, 44}, P.Hit * (210.f / 255)));
    // The original 112 x 88 hex in cell_halo has 8px of padding on each edge.
    auto Wave = [&](float Scale, FLinearColor Color)
    {
        Ground(Halo, Scale * (128.f / 112), Scale * (104.f / 88), Color);
    };
    Wave(P.MainScale + .042f, UpgradeTint({255, 142, 34}, P.MainAlpha * .52f));
    Wave(P.MainScale, UpgradeTint({255, 246, 194}, P.MainAlpha));
    Wave(P.EchoScale, UpgradeTint({255, 181, 54}, P.EchoAlpha));
}

void DrawUpgradeLight(const TMap<FString, FArtRegion>& Art, TArray<FSurface>& Layers, int32 Cell, float Age,
                      const FBuildingImpact& P, FVector Top, FVector Up, FVector Look, float Width, float Height,
                      float ArtOpacity)
{
    const auto& Bloom = Art.FindChecked(TEXT("buildings/fx/glow"));
    const auto& Spark = Art.FindChecked(TEXT("buildings/fx/spark"));
    // The beam sits behind the standee. The flash and shards share its foot-locked 256px canvas.
    const FVector X = Right * (Width / 256.), Y = Up * (Height / 256.);
    auto Light = [&](const FAtlasRect& R, float YPos, float W, float H, FLinearColor Color, double Depth)
    {
        Color.A *= ArtOpacity;
        if (Color.A > 0)
            Layers[R.Page].Plate(Top + Look * Depth - Y * (YPos + H * .5), X * W, Y * H, R, Color);
    };
    if (P.Column > 0)
    {
        const auto Core = Art.FindChecked(TEXT("buildings/fx/legendary_impact")).Part(0, 512, 512, 512);
        Light(Bloom, 102 - 30 * P.Lift, 340, 303, UpgradeTint({255, 145, 32}, P.Column * .90f), 3);
        Light(Bloom, 99 - 53 * P.Lift, (145 - 38 * P.Lift) * 1.35f, 305 + 65 * P.Lift,
              UpgradeTint({255, 181, 59}, P.Column), 3);
        Light(Core, 94 - 63 * P.Lift, (105 - 20 * P.Lift) * 1.35f, 277 + 70 * P.Lift,
              UpgradeTint({255, 249, 215}, P.Column), 3);
    }
    Light(Bloom, 134, 262, 248, UpgradeTint({255, 225, 151}, P.Hit * (200.f / 255)), -2);
    static constexpr float Lanes[] = {-1, 1, -.62f, .69f, -.31f, .26f, -.87f, .92f, .08f};
    for (int32 I = 0; I < UE_ARRAY_COUNT(Lanes); ++I)
    {
        const int32 Group = I % 3;
        const float T = (Age - .038f - Group * .035f) / (.48f + Group * .055f);
        if (T <= 0 || T >= 1)
            continue;
        const float Travel = 1 - FMath::Square(1 - T);
        const float Rise = (108 + Group * 33) * Travel - 39 * T * T;
        const float Offset = Lanes[I] * (37 + 115 * Travel) + FMath::Sin(Cell + I * 2.7f) * 8;
        const float Size = (Group == 2 ? 22 : 17) * (1 - .62f * T);
        const float Angle = FMath::DegreesToRadians(44 * Lanes[I]);
        const FVector Axis = (X * FMath::Cos(Angle) - Y * FMath::Sin(Angle)) * Size;
        const FVector Length = (Y * FMath::Cos(Angle) + X * FMath::Sin(Angle)) * Size * (2.2 - .8 * T);
        const FVector Pos = Top - Look * 3 + X * Offset - Y * (148 - Rise);
        const float Alpha = ArtOpacity * FMath::Min(1.f, T * 10) * FMath::Pow(1 - T, .65f);
        Layers[Spark.Page].Plate(Pos - Length * .5, Axis, Length, Spark,
            UpgradeTint(Group == 1 ? FColor(255, 177, 55) : FColor(255, 239, 168), Alpha));
    }
}

// The column sits behind the halo. Only the falling motes cross the painted facade.
void DrawAngelColumn(FSurface& Layer, const FArtRegion& Atlas, float Time, FVector Top, FVector Up, FVector Look,
                     float Width, bool Mirror, float ArtOpacity)
{
    const auto Beam = Atlas.Part(0, 0, 64, 96);
    const auto Band = Atlas.Part(64, 0, 56, 96);
    const auto Dust = Atlas.Part(120, 1, 8, 12);
    const FVector X = Right * (Width / 512. * (Mirror ? -1 : 1)), Y = Up * (Width / 512.);
    const FVector Behind = Top + Look * 2, Front = Top - Look * 2;
    auto Part = [&](FVector Origin, const FAtlasRect& R, float CX, float CY, float W, float H, float Alpha)
    {
        Layer.Plate(Origin + X * (CX - 256) - Y * (CY + H * .5), X * W, Y * H, R, FLinearColor(1, 1, 1, Alpha * ArtOpacity));
    };
    // Fade the shafts towards the top and stagger their ends above the sun disc.
    const auto Shaft = [&](float Offset, float W, float H, float Strength)
    {
        Layer.Plate(Behind + X * (Offset - 12) - Y * 348, X * W, Y * H, Beam,
                    FLinearColor(1, 1, 1, 0), false, FLinearColor(1, 1, 1, Strength * ArtOpacity));
    };
    Shaft(0, 276, 488, .48f);
    Shaft(-24, 88, 548, .40f);
    Shaft(54, 50, 451, .28f);
    for (int32 I = 0; I < 3; ++I)
    {
        const float Phase = FMath::Frac((Time + I) / 3.f);
        Part(Behind, Band, 244, -85 + 420 * Phase, 264, 152, .21f * FMath::Square(FMath::Sin(PI * Phase)));
    }
    struct FDust { float Offset, Speed, X, Sway, Start, End, Size; };
    static constexpr FDust Motes[] = {
        {.04f,1,96,9,-38,417,30},   {.29f,2,132,11,-54,444,24}, {.57f,1,168,9,-63,414,28},
        {.81f,2,204,13,-18,459,25}, {.42f,1,240,9,-52,429,33},  {.13f,1,276,10,-44,421,22},
        {.66f,2,312,12,-58,448,29}, {.90f,1,348,9,-36,416,26},  {.22f,2,384,13,-60,452,24},
        {.48f,1,420,10,-50,432,32}, {.71f,1,452,9,-40,424,25},  {.35f,2,114,12,-56,446,21},
        {.06f,1,186,8,-34,412,36},  {.59f,2,258,11,-62,455,21}, {.84f,1,330,9,-46,428,34},
        {.27f,1,402,10,-42,422,23}};
    for (const auto& M : Motes)
    {
        const float Phase = FMath::Frac(Time * M.Speed / 6 + M.Offset);
        Part(Front, Dust, M.X + M.Sway * FMath::Sin(2 * PI * Phase), FMath::Lerp(M.Start, M.End, Phase),
             M.Size * (8.f / 12), M.Size, FMath::Square(FMath::Sin(PI * Phase)));
    }
}

// Living and mortally wounded units must use the same recovery curve across army removal.
int32 VisualAttackMs(const FUnitSpec& Card, const FBodyMotion* Motion, EUnitForm Form, int32 AgeMs)
{
    const auto& Attack = Motion ? Motion->Ends[2] : Card.Frames[2];
    const int32 Window = Card.RecoveryTicks(Form) * BattleTime::Ms;
    if (Window <= 0 || Attack.IsEmpty() || Attack.Last() <= Window)
        return AgeMs;
    const int32 Contact = FMath::Clamp(Motion ? Motion->ImpactMs : Card.ImpactMs, 0, Window - 1);
    if (AgeMs < Contact)
        return AgeMs;
    return AgeMs >= Window ? FMath::Max(AgeMs, Attack.Last()) :
        Contact + int32(int64(AgeMs - Contact) * (Attack.Last() - Contact) / (Window - Contact));
}

// Rotate each atlas region about its centre.
void Stamp(FSurface& Surface, const FAtlasRect& Rect, FVector Center, FVector Up, FVector2D Size,
           float Radians, FLinearColor Tint, bool Flip = false)
{
    float Sin, Cos;
    FMath::SinCos(&Sin, &Cos, Radians);
    const FVector Axis = (Right * Cos + Up * Sin) * Size.X;
    const FVector Height = (Up * Cos - Right * Sin) * Size.Y;
    Surface.Plate(Center - Height * .5, Axis, Height, Rect, Tint, Flip);
}

void DrawGraveTimer(FSurface& Ink, const FGraveVisual& V, FVector Center, FVector X, FVector Y)
{
    const FLinearColor Rim(.025f, .018f, .016f, .9f * V.Opacity), Sand(.98f, .72f, .35f, V.Opacity);
    constexpr int32 Steps = 16;
    Ink.Disc(Center, X * 5, Y * 5, Rim, Rim, Steps);
    const int32 Hub = Ink.Add(Center, Sand);
    for (int32 I = 0; I <= FMath::CeilToInt(Steps * V.Remaining); ++I)
    {
        const float Angle = 2 * PI * FMath::Min(float(I) / Steps, V.Remaining);
        const int32 Edge = Ink.Add(Center + (X * FMath::Sin(Angle) + Y * FMath::Cos(Angle)) * 3.5, Sand);
        if (I > 0)
            Ink.Face(Hub, Edge - 1, Edge);
    }
}

// BattleView.launchHolyBolt / burstHolyBolt, in logical sprite pixels.
void DrawHolyBolt(FSurface& Ink, FSurface& Light, FVector Center, FVector X, FVector Y, float Burst)
{
    // Keep the amber contour visible against the sunlit sand and the victim's white flash.
    static const auto Edge = FLinearColor::FromSRGBColor(FColor(165, 77, 17, 225));
    static const auto Gold = FLinearColor::FromSRGBColor(FColor(255, 170, 37));
    static const auto Ivory = FLinearColor::FromSRGBColor(FColor(255, 229, 150));
    static const auto Core = FLinearColor::FromSRGBColor(FColor(255, 249, 219));
    const float Opacity = Burst > 0 ? FMath::Pow(Burst, 1.5f) : 1.f;
    auto Diamond = [&](double DX, double DY, double W, double H, FLinearColor Tint)
    {
        const FVector P = Center + X * DX + Y * DY;
        Tint.A *= Opacity;
        Ink.Quad(P - X * W, P + Y * H, P + X * W, P - Y * H, Tint, Tint);
    };
    Light.Disc(Center, X * 13, Y * 11, Gold.CopyWithNewOpacity(.55f * Opacity), FLinearColor::Transparent);
    if (Burst > 0)
    {
        Diamond(0, 0, 10.5, 6, Edge);
        Diamond(0, 0, 5.5, 10, Gold);
        Diamond(0, 0, 9, 5, Gold);
        Diamond(0, 0, 4.5, 8, Ivory);
        Diamond(0, 0, 4, 3.5, Core);
        Diamond(-13, 3, 2.6, 1.4, Ivory);
        Diamond(-6, 11, 1.3, 2.4, Ivory);
        Diamond(9, 8, 1.9, 2.1, Ivory);
        Diamond(13, -4, 2.7, 1.3, Ivory);
        Diamond(-6, -9, 1.8, 1.4, Ivory);
        return;
    }
    Ink.Disc(Center, X * 7.8, Y * 6.2, Edge, Edge);
    Ink.Disc(Center - X * 4, X * 10, Y * 4.5, Edge, Edge);
    Ink.Quad(Center - X * 15 - Y * 2, Center - X * 5 + Y * 3, Center + X * 3 + Y * 4, Center - Y * 4, Gold, Gold);
    Ink.Disc(Center, X * 6.8, Y * 5.3, Gold, Gold);
    Ink.Disc(Center + X * .7 + Y * .2, X * 5.1, Y * 4, Ivory, Ivory);
    Ink.Disc(Center + X * 1.5 + Y * .8, X * 3.4, Y * 2.6, Core, Core);
    Diamond(-11, 4, 1.6, 1, Ivory);
}

// The arrowhead, streaks and impact all follow the same arc, including mirrored shots.
struct FArrowPath
{
    FVector Bow, Delta, Up;
    double Lift;
    FVector At(double T) const { return Bow + Delta * T + Up * (Lift * T * (1 - T)); }
    double Vertical(double T) const { return Delta.Dot(Up) + Lift * (1 - 2 * T); }
    FVector Direction(double T) const
    {
        return (Right * Delta.Y + Up * Vertical(T)).GetSafeNormal(UE_SMALL_NUMBER, Right);
    }
    FVector Normal(FVector D) const { return Up * D.Y - Right * D.Dot(Up); }
};

// A cobalt silhouette stays visible across sand, ice and the hit flash.
// Only the soft halo is additive. Opaque white cuts keep their shape on dark stone.
struct FPiercePaint
{
    FSurface& Ink;
    FSurface& Light;
    const FArrowPath& Path;
    float Size;
    const FLinearColor Edge{.004f, .02f, .27f}, Blue{.006f, .115f, 1.f};
    const FLinearColor Azure{.022f, .45f, 1.f}, Hot{.58f, .88f, 1.f};

    void Splinter(FVector P, FVector Axis, FVector Width, float A) const
    {
        Ink.Quad(P - Axis, P + Width, P + Axis, P - Width, Blue.CopyWithNewOpacity(A), Azure.CopyWithNewOpacity(A));
        Ink.Quad(P - Axis * .64, P + Width * .48, P + Axis, P - Width * .48,
                 Azure.CopyWithNewOpacity(A), Hot.CopyWithNewOpacity(A));
    }

    void Glint(FVector P, FVector X, FVector Y, float A) const
    {
        Light.Disc(P, X * 1.38, Y * 1.38, Azure.CopyWithNewOpacity(.9f * A), FLinearColor::Transparent);
        Splinter(P, X, Y * .21, A);
        Splinter(P, Y, X * .18, A);
        const auto White = Hot.CopyWithNewOpacity(A);
        Ink.Quad(P + X * .61, P + Y * .17, P - X * .61, P - Y * .17, White, White);
    }

    void Release(float A) const
    {
        const FVector X = Path.Direction(0) * Size, Y = Path.Normal(X);
        const FVector P = Path.Bow + X * 5;
        for (int32 I = 0; I < 5; ++I)
        {
            const float Angle = I * 1.257f + A * .59f;
            const FVector D = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
            const float R = 12 + (1 - A) * (18 + I);
            Splinter(P + D * R, D * (3 + A * 4), Path.Normal(D) * 1.5, A);
        }
        Glint(P, X * (8 + A * 24), Y * (6 + A * 18), A);
    }

    void Flight(double T, float Trail, bool Flying) const
    {
        // Let the tip start just beyond the bow and meet the body exactly at contact.
        const double Span = FMath::Max(1., FMath::Sqrt(FMath::Square(Path.Delta.Y) + FMath::Square(Path.Delta.Dot(Path.Up))));
        const double End = T + (1 - T) * FMath::Min(.45, 22. * Size / Span);
        const double Length = FMath::Min(End, 165. * Size / Span) * Trail;
        const FVector X = Path.Direction(End) * Size, Y = Path.Normal(X);
        const FVector Tip = Path.At(End);
        const float Width = Size * Trail * FMath::Min(1., .5 + T * 2);
        FVector Last = Path.At(End - Length), Prev = FVector::ZeroVector;
        float LastA = 0;
        for (int32 I = 1; I <= 14; ++I)
        {
            const float U = I / 14.f;
            const double S = End - Length * (1 - U);
            const FVector P = Path.At(S);
            const FVector N = Path.Normal(Path.Direction(S));
            const float W = U * (1.65f - .65f * U) * FMath::SmoothStep(0.f, .19f, 1 - U);
            const FVector Rim = N * (W * Width);
            const float A = Trail * FMath::Min(1.f, U * 2.2f);
            auto Band = [&](FSurface& Layer, float Radius, FLinearColor Tint)
            {
                Layer.Quad(Last - Prev * Radius, Last + Prev * Radius, P + Rim * Radius, P - Rim * Radius,
                           Tint.CopyWithNewOpacity(Tint.A * LastA), Tint.CopyWithNewOpacity(Tint.A * A));
            };
            Band(Light, 13.f, Blue.CopyWithNewOpacity(.21f));
            Band(Ink, 8.6f, Edge);
            Band(Ink, 7.2f, Blue);
            Band(Ink, 5.f, Azure);
            Band(Ink, 2.4f, Hot);
            Last = P;
            Prev = Rim;
            LastA = A;
        }
        // Two loose flank strokes and small flecks break up the smooth central streak.
        for (int32 I = 0; I < 6; ++I)
        {
            const float U = .17f + I * .105f;
            const double S = End - Length * (1 - U);
            const FVector D = Path.Direction(S) * Size, N = Path.Normal(D);
            const FVector P = Path.At(S) + N * ((I % 2 ? -1 : 1) * (8 + 6 * FMath::Sin(I * 1.4 + T * 5) + I));
            const float Extent = I == 2 || I == 5 ? 17 : 4;
            Splinter(P, D * FMath::Min(double(Extent), Length * Span * .13 / Size), N * 1.5, Trail * float(T));
        }
        if (!Flying)
            return;
        // Swept barbs, beveled facets and a long white spine replace the ordinary iron sprite.
        Light.Disc(Tip - X * 18, X * 36, Y * 21, Azure, FLinearColor::Transparent);
        for (int32 Sign : {-1, 1})
        {
            const FVector Wing = Y * Sign;
            auto Barb = [&](float Back, float Reach, float Height, float Notch, FLinearColor A, FLinearColor B)
            {
                const FVector Start = Tip - X * Back;
                Ink.Quad(Start, Start - X * (Reach * .66) + Wing * (Height * .77),
                         Start - X * Reach + Wing * Height, Start - X * Notch, A, B);
            };
            Barb(0, 42, 14, 23, Edge, Edge);
            Barb(3, 34, 11, 18, Hot, Blue);
            Barb(5, 27, 8, 14, Hot, Azure);
        }
        Ink.Quad(Tip - X * 2, Tip - X * 20 + Y * 3.5, Tip - X * 42, Tip - X * 20 - Y * 3.5, Hot, Hot);
    }

    void Impact(float A) const
    {
        const float T = 1 - A;
        const FVector P = Path.At(1), X = Path.Direction(1) * Size, Y = Path.Normal(X);
        const float Flash = 1 - FMath::SmoothStep(.08f, .56f, T);
        if (Flash > 0)
        {
            const float Sweep = 1 - FMath::Cube(1 - FMath::Min(1.f, T * 2.4f));
            Light.Disc(P, X * 48, Y * 39, Blue.CopyWithNewOpacity(.86f * Flash), FLinearColor::Transparent);
            // A narrow cut exits along the incoming tangent. The tapered rays clear the face first.
            Splinter(P + X * (8 + Sweep * 22), X * (42 + Sweep * 17), Y * (7 * Flash), Flash);
            for (int32 I = 0; I < 7; ++I)
            {
                const float Angle = I * .898f + .41f;
                const FVector Ray = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
                const float Radius = (I % 2 ? 19 : 28) * (.65f + .6f * Sweep);
                Splinter(P + Ray * (Radius * .65), Ray * (.67 * Radius), Path.Normal(Ray) * (4.7 * Flash), Flash);
            }
            Glint(P, X * (39 * Flash), Y * (21 * Flash), Flash);
        }
        // Blue chips keep travelling after the hit and lethal white flashes have receded.
        for (int32 I = 0; I < 11; ++I)
        {
            const float Angle = I * 2.4f + .33f;
            const FVector D = X * (.48 + FMath::Cos(Angle)) + Y * FMath::Sin(Angle);
            const float Life = FMath::Min(1.f, T * (1 + .12f * (I % 4)));
            if (Life >= 1)
                continue;
            const float Speed = 24 + (I * 17 % 27);
            const FVector Spot = P + D * (9 + Speed * Life * (2 - Life)) - Path.Up * (Size * 20 * Life * Life);
            const float K = 1 - Life * Life;
            const FVector Axis = (D - Path.Up * (Size * Life * .8)).GetSafeNormal() * (Size * K);
            const FVector Cross = Path.Normal(Axis);
            if (I % 3 == 0)
                Glint(Spot, Axis * 8, Cross * 5, K);
            else
                Splinter(Spot, Axis * (10 - 6 * Life), Cross * 2.4, K);
        }
    }
};

// Match BattleView's staggered flames and rising, popping bubbles. A local hash keeps
// the phases stable through army compaction without advancing the battle RNG.
void DrawTerrainDot(TArray<FSurface>& Layers, const TMap<FString, FArtRegion>& Art, FVector Foot,
                    FVector Up, float Size, float Time, int32 Serial, bool Burning)
{
    const auto& A = Art.FindChecked(Burning ? BurnFlameA : PoisonBubble);
    const auto& B = Burning ? Art.FindChecked(BurnFlameB) : A;
    const uint32 Seed = uint32(Serial) * 131u + (Burning ? 7919u : 0u);
    for (int32 I = 0; I < (Burning ? 8 : 3); ++I)
    {
        auto Hash = [=](uint32 N)
        {
            uint32 V = Seed + I * 17u + N;
            V = (V ^ (V >> 16)) * 0x45d9f3bu;
            V = (V ^ (V >> 16)) * 0x45d9f3bu;
            return float((V ^ (V >> 16)) / 4294967296.);
        };
        const float Life = Burning ? .55f + .45f * Hash(1) : 2.4f + 1.2f * Hash(1);
        const float T = FMath::Frac(Time / Life + Hash(2));
        const float Phase = Hash(8) * 2 * PI;
        float X, Y, Width;
        FLinearColor Tint;
        if (Burning)
        {
            X = (Hash(3) - .5f) * 34 + FMath::Sin(4 * PI * T + Phase) * (1.5f + 2 * Hash(7)) * (.4f + T);
            Y = 14 + 24 * Hash(4) + (16 + 14 * Hash(5)) * FMath::Pow(T, .8f);
            Width = (6.5f + 4 * Hash(6)) * (T < .25f ? .45f + 2.2f * T : 1 - .7f * (T - .25f) / .75f);
            Tint = FLinearColor(1, .86f - .63f * T, .32f - .29f * T, .85f * FMath::Min3(1.f, T / .08f, 2 * (1 - T)));
        }
        else
        {
            X = (Hash(3) - .5f) * 26 + FMath::Sin(2.4f * PI * T + Phase) * (2 + 3 * Hash(7));
            Y = 22 + 14 * Hash(4) + (28 + 14 * Hash(5)) * T * (2 - T);
            const float Pop = FMath::Max(0.f, (T - .82f) / .18f);
            Width = (6.5f + 4.5f * Hash(6)) * FMath::Min(1.f, .25f + .75f * T / .35f) * (1 + .35f * Pop);
            Tint = FLinearColor(1, 1, 1, .94f * FMath::Min(1.f, T / .1f) * (1 - Pop));
        }
        const auto& R = I % 2 ? B : A;
        const float Height = Burning ? Width * 4 / 3 : Width;
        Layers[R.Page].Plate(Foot + (Right * X + Up * (Y - Height / 2)) * Size, Right * (Width * Size),
                             Up * (Height * Size), R, Tint);
    }
}

// The atlas alpha masks both the cool fill and the moving reflection to the current pose.
// Reuse the rim pass on both rendering paths, without duplicating any action textures.
void DrawFrostLight(FSurface& Mask, const FAtlasRect& R, FVector Base, FVector Up, double W, double H,
                    bool Flip, const FFrostVisual& V, float Time)
{
    const auto Fill = FMath::Lerp(FLinearColor(.012f, .039f, .085f), FLinearColor(.014f, .063f, .123f), V.Ice);
    if (V.Ice == 0)
    {
        Mask.Plate(Base, Right * W, Up * H, R, Fill.CopyWithNewOpacity(V.Chill), Flip);
        return;
    }
    const auto Light = [&](float X, float Y)
    {
        const float Wave = FMath::Sin((Base.Z + H * Y * Up.Z) * .09 + X * 1.7 + Time * 1.6);
        const float Glint = V.Ice * .064f * FMath::SmoothStep(.84f, 1.f, Wave);
        const float Rime = V.Ice * (1 - FMath::SmoothStep(.12f, .68f, Y));
        return FLinearColor(Fill.R + Glint + .035f * Rime, Fill.G + Glint + .11f * Rime,
                            Fill.B + Glint + .15f * Rime, V.Chill);
    };
    constexpr int32 Rows = 10;
    for (int32 I = 0; I < Rows; ++I)
    {
        const float Y0 = float(I) / Rows, Y1 = float(I + 1) / Rows;
        const double V0 = (R.Pixel.Y + .5 + (R.Size.Y - 1) * (1 - Y0)) * R.Texel.Y;
        const double V1 = (R.Pixel.Y + .5 + (R.Size.Y - 1) * (1 - Y1)) * R.Texel.Y;
        const int32 K = Mask.P.Num();
        Mask.Plate(Base + Up * (H * Y0), Right * W, Up * (H / Rows), R, Fill, Flip);
        Mask.UV[K].Y = Mask.UV[K + 3].Y = V1;
        Mask.UV[K + 1].Y = Mask.UV[K + 2].Y = V0;
        Mask.Colors[K] = Light(0, Y1);
        Mask.Colors[K + 1] = Light(0, Y0);
        Mask.Colors[K + 2] = Light(1, Y0);
        Mask.Colors[K + 3] = Light(1, Y1);
    }
}

void DrawImpact(FSurface& Ink, FSurface& Accent, const FAtlasRect& Sheet, FVector Center, FVector Up,
                const FHitVisual& Hit, float Direction, float Size)
{
    const float Age = Hit.AgeMs * .001f;
    const float Scale = Size * (Hit.Critical ? 1.25f : 1.f);
    const uint32 Seed = uint32(Hit.Event->Target) + uint32(Hit.Event->Tick) * 7919u;
    FRandomStream Stream(Seed);
    const FVector Forward = Right * Direction;
    // Use translucent ink for the edge so it remains orange against a bright silhouette.
    auto Fleck = [&](FVector Start, FVector Tip, FVector Width, float Power)
    {
        const FVector Belly = FMath::Lerp(Start, Tip, .58);
        const FLinearColor Edge(.81f, .105f, .008f, Power);
        const FLinearColor Gold(1, .54f, .035f, Power);
        const FLinearColor Core(1, .95f, .66f, Power);
        Accent.Quad(Start, Belly + Width, Tip, Belly - Width, Edge, Gold);
        Accent.Quad(FMath::Lerp(Start, Tip, .12), Belly + Width * .54, Tip, Belly - Width * .54, Gold, Core);
        Accent.Quad(FMath::Lerp(Start, Tip, .20), Belly + Width * .30, Tip, Belly - Width * .30, Core, Core);
    };

    // A tapered stroke sweeps through the contact, then breaks up into sparks.
    // Only criticals get the backstroke. No persistent glow over the whole tile.
    if (Age < .145f)
    {
        const float T = Age / .145f, Reach = 1 - FMath::Cube(1 - T);
        const float Power = 1 - T * T;
        const float Slope = (Seed & 1 ? 1 : -1) * (.54f + (Seed % 5) * .075f);
        auto Stroke = [&](float Angle, float Length, float Width)
        {
            const FVector Axis = (Forward * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * Scale;
            const FVector Cross = (Up * FMath::Cos(Angle) - Forward * FMath::Sin(Angle)) * (Scale * Width * Power);
            const FVector Start = Center + Axis * (Length * (-.94f + T * T * 1.58f));
            const FVector Tip = Center + Axis * (Length * (.58f + .65f * Reach));
            Fleck(Start, Tip, Cross, Power);
        };
        Stroke(Slope, 30, 4.f);
        if (Hit.Critical)
            Stroke(-Slope, 22, 2.9f);
        if (Age < .10f)
            Stamp(Ink, Sheet.Part(Age < .045f ? 0 : 40, 0, 32, 32), Center, Up, FVector2D(32, 32) * Scale,
                  0, FLinearColor::White, Direction < 0);
    }

    // Three long flecks keep the incoming momentum, two chips kick back towards the source.
    for (int32 I = 0; I < (Hit.Critical ? 7 : 5); ++I)
    {
        const bool Streak = I < 3 || I >= 5;
        const float Angle = (I < 3 ? (I - 1) * .91f : (I % 2 ? 2.34f : -2.52f)) + Stream.FRandRange(-.31f, .31f);
        const float Speed = Stream.FRandRange(125.f, 176.f) * (Streak ? 1.f : .78f);
        const float VX = FMath::Cos(Angle) * Speed * Direction, VY = FMath::Sin(Angle) * Speed + 23;
        const float T = Age / Stream.FRandRange(.18f, .28f);
        if (T >= 1)
            continue;
        const FVector Point = Center + (Right * VX + Up * (VY - 180 * Age)) * ((Age + .03f) * Scale);
        const float Rotation = Streak ? FMath::Atan2(VY - 360 * Age, VX) : .785f + 8 * Age;
        const auto Part = Streak ? Sheet.Part(80, 0, 12, 4) : Sheet.Part(80, 12, 6, 6);
        const auto Color = FLinearColor(1.f, .81f - T * .42f, .29f - T * .24f, FMath::Min(1.f, 2 - T * 2));
        if (Streak)
        {
            const FVector Axis = (Right * FMath::Cos(Rotation) + Up * FMath::Sin(Rotation)) * Scale;
            const FVector Width = (Up * FMath::Cos(Rotation) - Right * FMath::Sin(Rotation)) * Scale;
            Fleck(Point - Axis * (9 - 5 * T), Point + Axis * 6, Width * (1.9f - T), Color.A);
        }
        Stamp(Ink, Part, Point, Up, Part.Size * (Scale * (1 - .4f * T)), Rotation, Color);
    }
}

static void StunStars(FSurface& Ink, FSurface& Glow, FVector Head, FVector Up, FVector Look, float Size, float Clock)
{
    const FVector Origin = Head + Up * (Size*9) - Look * 64;
    FVector Previous;
    for (int32 I=0; I<=24; ++I)
    {
        const float A = I*(2*PI/24);
        const FVector P = Origin + Right*(Size*17*FMath::Cos(A)) + Up*(Size*4*FMath::Sin(A));
        if (I>0) Ink.Quad(Previous,P,P-Up*Size,Previous-Up*Size,{1,.66f,.09f,.9f},{1,.29f,.01f,.6f});
        Previous=P;
    }
    for (int32 I=0; I<3; ++I)
    {
        const float A=I*(2*PI/3)+Clock*5.6f;
        const FVector P=Origin+Right*(Size*17*FMath::Cos(A))+Up*(Size*4*FMath::Sin(A))-Look*2;
        Glow.Disc(P,Right*Size*9,Up*Size*9,{1,.57f,.03f,.53f},FLinearColor::Transparent,10);
        for (int32 K=0; K<5; ++K)
        {
            const auto Arm = [&](float J)
            {
                const float B=A*.45f+J*(2*PI/5);
                return (Up*FMath::Cos(B)+Right*FMath::Sin(B))*Size;
            };
            Ink.Quad(P+Arm(K)*5.9,P+Arm(K+.5f)*2.6,P,P+Arm(K-.5f)*2.6,{1,1,.37f,1},{1,.53f,.015f,1});
        }
    }
}

void DrawCollapse(const FTileVisual& V, TArray<FSurface>& Echo, FSurface& Light, FSurface& Shadow,
                  const FAtlasRect& Stone, const FAtlasRect& Smoke, FVector Foot, FVector Up,
                  float Width, float Age, int32 Cell, bool Mobile)
{
    const FVector X = Right * Width, Y = Up * Width;
    auto At = [&](float U, float H) { return Foot + X * U + Y * H; };
    const float Flash = 1 - FMath::SmoothStep(.035f, .23f, Age);
    const float Fade = 1 - FMath::SmoothStep(.48f, 1.15f, Age);
    Shadow.Disc(Foot, X * .51, FVector::ForwardVector * Width * .41,
                FLinearColor(.035,.012,.008,.86f * Fade), FLinearColor::Transparent);
    if (Age < .32f)
    {
        const float Drop = FMath::Square(Age / .32f);
        const float Size = Width * V.CanvasRatio;
        // Sink the facade through its foundation, clipping the buried courses.
        const auto& R = V.Facade;
        const auto Top = R.Part(0, 0, R.Size.X, R.Size.Y * (1 - Drop));
        // A tower destroyed during construction has only its finished lower rows.
        const float H = Size * (1 - Drop) * R.Size.Y / R.Size.X;
        Stamp(Echo[R.Page], Top, Foot + Up * (H * .5 - Size / 32), Up, {Size,H},
              (V.Mirror ? -.16f : .16f) * Drop, {1,.78f-.48f*Drop,.64f-.45f*Drop,1-Drop}, V.Mirror);
    }
    if (Flash > 0)
        Light.Disc(At(0,.36), X * .67, Y * .54, {1,.69,.26,.79f*Flash}, {.12,.025,0,0});

    FRandomStream Stream(7919 + Cell * 173);
    // Staggered fire pockets cool to soot, with the low pair rolling out along the ground.
    static const FVector2f Plume[] = {
        {-.09f,.46f}, {.21f,.26f}, {-.34f,.18f}, {.055f,.055f},
        {-.18f,.10f}, {.38f,.09f}, {.075f,.32f}, {-.48f,0}, {.49f,0}
    };
    for (int32 I = 0; I < UE_ARRAY_COUNT(Plume); ++I)
    {
        const float Side = Plume[I].X < 0 ? -1 : 1;
        const float T = Age - I * .014f;
        if (T < 0) break;
        const bool Low = I >= 7;
        const float Spread = 1 - FMath::Square(1 - FMath::Min(1.f,T * 3));
        const float U = Plume[I].X * Spread;
        const float H = Low ? .075f : .18f + (.24f + .1f*(I % 3)) * T + Plume[I].Y * Spread;
        const FVector C = At(U,H);
        const float D = (.12f + (.22f + .055f*(I % 3)) * Spread + .18f * T) * Width;
        const float Heat = 1 - FMath::SmoothStep(.065f,.39f,T);
        const float Grey = Low ? .24f : .072f + .038f * (I % 3);
        Stamp(Echo[Smoke.Page], Smoke, C, Up, {D,Low ? D*.48 : D}, Low ? Side*.09f : Side * (.7f*T + I),
              {Grey + (.99f-Grey)*Heat,Grey*.89f,Grey*.9f,.94f*Fade});
        if (!Low && Heat > 0)
        {
            Light.Disc(C, Right * D*.67, Up * D*.62, {1,.19,.012,.86f*Heat}, {.38,.025,0,0}, 10);
            Light.Disc(C - Y*.05, Right * D*.36, Up * D*.4, {1,.81,.23,Heat}, {.46,.09,.01,0}, 9);
        }
    }
    for (int32 I = 0; I < (Mobile ? 21 : 36); ++I)
    {
        const float Sign = I % 2 ? -1 : 1;
        const float VX = Sign * Stream.FRandRange(.24f,1.09f);
        const float VY = Stream.FRandRange(.45f,2.42f);
        const float H = Stream.FRandRange(.14f,.52f);
        const float D = Width * Stream.FRandRange(.055f,.145f);
        const float T = Age - (I % 5)*.021f;
        if (T < 0) continue;
        const float Land = (VY + FMath::Sqrt(VY*VY + 15*H)) / 7.5f;
        const float A = FMath::Min(T,Land);
        const FVector C = At(VX*(A+.09f), H + A*(VY-3.75f*A));
        if (I % 3 == 0)
            Stamp(Echo[Stone.Page], Stone, C, Up, {D,D}, VX*A*12, {.59,.49,.44,Fade});
        else if (T < Land)
        {
            const FVector Tail = (X*VX + Y*(VY-7.5f*A)) * .028;
            const float Power = 1 - FMath::Square(T/Land);
            Light.Disc(C, Tail, (X*(VY-7.5f*A)-Y*VX).GetSafeNormal()*Width*.013,
                       {1,.77,.22,Power}, {1,.11,0,0}, 6);
        }
    }
}

void DrawBuildingHit(TArray<FSurface>& Echo, const FAtlasRect& Stone, const FAtlasRect& Smoke,
                     FVector Foot, FVector Up, float Scale, const FHitVisual& Hit, float ArtOpacity,
                     const FVector2D* Wall)
{
    FRandomStream Stream(uint32(Hit.Event->To) + uint32(Hit.Event->Tick) * 7919u);
    const float X = Wall ? Wall->X / Scale : (Stream.FRand() < .5f ? -1 : 1) * Stream.FRandRange(35, 58);
    const float Height = Wall ? Wall->Y / Scale : Stream.FRandRange(72, 112);
    static const FColor Colors[] = {{190, 186, 208}, {144, 138, 166}, {104, 96, 130}, {174, 168, 194}};
    for (int32 I = 0; I < 7; ++I)
    {
        const bool Dust = I >= 5;
        const float Delay = Dust ? (I - 5) * .025f : Stream.FRandRange(0, .025f);
        const float Life = Dust ? Stream.FRandRange(.45f, .58f) : Stream.FRandRange(.54f, .62f);
        const float X0 = X + Stream.FRandRange(-20, 20);
        const float Y0 = FMath::Max(1.f, Height + Stream.FRandRange(-18, 18) - (Dust ? 18 : 0));
        const float VX = Dust ? Stream.FRandRange(-14, 14) : (I % 2 ? -1 : 1) * Stream.FRandRange(145, 235);
        const float VY = Dust ? Stream.FRandRange(14, 30) : Stream.FRandRange(42, 110);
        const float Width = Dust ? Stream.FRandRange(48, 65) : Stream.FRandRange(20, 29);
        const float Spin = Stream.FRandRange(-1, 1) * (Dust ? .31f : 9.42f);
        const float Time = Hit.AgeMs * .001f - Delay, T = Time / Life;
        if (T < 0 || T >= 1)
            continue;
        const float A = Dust ? Time : FMath::Min(Time, (VY + FMath::Sqrt(VY * VY + 1120 * Y0)) / 560);
        const float Y = Y0 + VY * A - (Dust ? 0 : 280 * A * A);
        const FVector Center = Foot + (Right * (X0 + VX * A) + Up * Y) * Scale;
        const auto& Part = Dust ? Smoke : Stone;
        const float D = Width * Scale * (Dust ? .55f + 1.35f * FMath::Pow(T, .7f) : 1.f);
        FLinearColor Tint = FLinearColor::FromSRGBColor(Colors[Dust ? 3 : I % 3]);
        Tint.A = Dust ? .4f * FMath::Min(1.f, T / .15f) * FMath::Pow(1 - T, 1.3f) : FMath::Min(1.f, (1 - T) / .4f);
        Tint.A *= ArtOpacity;
        Stamp(Echo[Part.Page], Part, Center, Up, {D, D}, Spin * A, Tint);
    }
}

// All dimensions on the standee are in the 256px mine artwork. The wave alone follows the ground.
void DrawMineUpgrade(FSurface& Light, FSurface& Ink, FSurface& Wave, const FArtRegion& Ring, float Age,
                     FVector Ground, FVector Top, FVector Eye, FVector Up, FVector Look, float Width, float ArtOpacity, bool Mirror)
{
    const auto Unit = [](float T) { return FMath::Clamp(T, 0.f, 1.f); };
    const auto Gold = [ArtOpacity](float A) { return FLinearColor(1.f, .44f, .035f, A * ArtOpacity); };
    const auto Shine = [ArtOpacity](float A) { return FLinearColor(1.f, .91f, .55f, A * ArtOpacity); };
    // Move the entire effect halfway to the camera, clear of the mine and the rows in front.
    // Scaling about the eye keeps the painted highlights and the tilted ripple fixed on screen.
    constexpr double OverlayScale = .5;
    Top = FMath::Lerp(Eye, Top, OverlayScale);
    Width *= OverlayScale;
    const double Scale = Width / 256.;
    const auto Point = [&](double X, double Y) { return Top + (Right * (Mirror ? 128 - X : X - 128) - Up * Y) * Scale; };
    const FVector Core = Point(128, 154);

    // A single low ripple and a short fan of tapered rays across the mine.
    if (Age < .52f)
    {
        const float T = Age / .52f;
        const float Pulse = (1 - T) * Unit(.3f + Age / .055f);
        const FVector Base = FMath::Lerp(Eye, Ground + FVector::UpVector * 2, OverlayScale);
        const double D = (94 + 100 * (1 - FMath::Square(1 - T))) * OverlayScale;
        Wave.Plate(Base - FVector::ForwardVector * (D * .5), Right * D, FVector::ForwardVector * D, Ring,
                   FLinearColor(1, .77, .2, Pulse * ArtOpacity));
        Light.Disc(Base, Right * (76 * OverlayScale), FVector::ForwardVector * (69 * OverlayScale),
                   Gold(Pulse * .84f), Gold(0), 20);
        Light.Disc(Core + Up * Width * .18, Right * Width * .75, Up * Width * .49, Gold(Pulse), Gold(0), 20);
        const float Reach = 1 - FMath::Cube(1 - Unit(Age / .19f));
        for (int32 I = -3; I <= 3; ++I)
        {
            const float Angle = I * .34f;
            const FVector Axis = (Up * FMath::Cos(Angle) + Right * FMath::Sin(Angle)) * Scale;
            const FVector Middle = Core + Axis * (90 + Reach * 52);
            const FVector Across = Axis.Cross(Look) * ((I % 2 ? 10 : 20) * Pulse);
            const FVector Tip = Core + Axis * (104 + Reach * (I % 2 ? 105 : 151));
            Light.Quad(Core, Middle - Across, Tip, Middle + Across, Gold(Pulse), Gold(Pulse * .8f));
            Light.Quad(Core, Middle - Across * .53, Tip, Middle + Across * .53, Shine(Pulse), Shine(Pulse * .6f));
        }
    }

    // Sweep a pair of specular bands along the painted faces. Endpoints stay inside the dark seams.
    auto Polish = [&](float Start, FVector A, FVector B, FVector C, FVector D)
    {
        const float T = (Age - Start) / .25f;
        if (T <= 0 || T >= 1)
            return;
        auto Band = [&](float From, float To, FLinearColor Color)
        {
            const double L = Unit(From), R = Unit(To);
            if (L < R)
                Light.Quad(FMath::Lerp(A, B, L), FMath::Lerp(A, B, R), FMath::Lerp(C, D, R), FMath::Lerp(C, D, L),
                           Color, Color);
        };
        const float Edge = T * 1.49f;
        Band(Edge - .30f, Edge, Shine(.64f));
        Band(Edge - .49f, Edge - .41f, Shine(.39f));
    };
    Polish(.01f, Point(39, 183), Point(63, 158), Point(62, 188), Point(88, 169));
    Polish(.09f, Point(66, 142), Point(122, 172), Point(47, 72), Point(117, 108));
    Polish(.18f, Point(123, 109), Point(190, 75), Point(128, 157), Point(171, 134));
    Polish(.26f, Point(165, 169), Point(195, 154), Point(192, 185), Point(224, 169));
    Polish(.36f, Point(46, 66), Point(119, 92), Point(94, 18), Point(188, 52));

    // Gold chips tumble on short arcs either side of the income number. No emitters or battle RNG.
    struct FChip { float X, Height, Delay, Size; };
    static constexpr FChip Chips[] = {{-158, 145, .04f, 15}, {149, 152, .065f, 13}, {-87, 195, .085f, 18},
                                      {76, 212, .115f, 17}, {-132, 94, .15f, 10}, {137, 99, .19f, 11}};
    for (const auto& Chip : Chips)
    {
        const float T = Unit((Age - Chip.Delay) / .60f);
        const float Power = Unit(T * 8) * Unit((1 - T) * 3);
        const float X = Chip.X * (.21f + .79f * T);
        const float Y = 153 - Chip.Height * (3.2f * T - 2.56f * T * T);
        const FVector Center = Point(128 + X, Y);
        const float Turn = Chip.X * .07f + (Chip.X > 0 ? 1 : -1) * T * 4.8f;
        const double Size = Chip.Size * Scale * Power;
        const FVector Long = (Up * FMath::Cos(Turn) + Right * FMath::Sin(Turn)) * Size;
        const FVector Wide = (Right * FMath::Cos(Turn) - Up * FMath::Sin(Turn)) * (.65 * Size);
        const FLinearColor Edge(.19f, .059f, .003f, Power * ArtOpacity);
        const FLinearColor Amber(.91f, .25f, .008f, Power * ArtOpacity);
        const FLinearColor Yellow(1.f, .77f, .05f, Power * ArtOpacity);
        Ink.Quad(Center + Long * 1.22, Center + Wide * 1.26, Center - Long * 1.22, Center - Wide * 1.26, Edge, Edge);
        Ink.Quad(Center + Long, Center + Wide, Center - Long, Center - Wide, Yellow, Amber);
        Light.Quad(Center + Long, Center - Wide, Center - Long, Center + Wide * .1, Shine(.82f * Power), Gold(.15f * Power));
        Light.Disc(Center, Right * Size * 1.7, Up * Size * 1.7, Gold(.24f * Power), Gold(0), 8);
    }

    // Finish on the central ridge. At normal zoom build markers can cover both outer corners.
    auto Glint = [&](float Start, float Duration, double X, double Y, float Radius)
    {
        const float T = (Age - Start) / Duration;
        if (T <= 0 || T >= 1)
            return;
        const float Pulse = FMath::Sin(PI * T);
        const FVector Center = Point(X, Y);
        const double R = Radius * Scale * Pulse;
        Light.Disc(Center, Right * R * 1.4, Up * R * 1.4, Gold(Pulse * .54f), Gold(0), 12);
        const double Turn = (T - .5f) * .72;
        const FVector A = (Up * FMath::Cos(Turn) + Right * FMath::Sin(Turn)) * R;
        const FVector B = (Right * FMath::Cos(Turn) - Up * FMath::Sin(Turn)) * (R * .82);
        for (const auto& Axis : {A, B})
        {
            const FVector Wing = Axis.Cross(Look) * .16;
            Light.Quad(Center + Axis, Center + Wing, Center - Axis, Center - Wing, Shine(Pulse), Shine(Pulse));
        }
    };
    Glint(.24f, .34f, 66, 158, 30);
    Glint(.40f, .36f, 207, 161, 30);
    Glint(.52f, FTileVisual::MineUpgradeDuration - .52f, 120, 99, 47);
}

} // namespace

AZTable::AZTable()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("TableRoot"));
    auto Layer = [this](const TCHAR* Name)
    {
        auto M = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
        M->SetupAttachment(RootComponent);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetCastShadow(false);
        M->SetCanEverAffectNavigation(false);
        return M;
    };
    Terrain = Layer(TEXT("Hexes"));
    Figures = Layer(TEXT("Standee"));
    Effects = Layer(TEXT("Magic"));
    DomainFloor = Layer(TEXT("GhostDomain"));
    // Draw the black-hole floor & spatial refraction behind Shadow/Sparks/Accents so crimson rims stay bright.
    DomainFloor->SetTranslucentSortPriority(-1);
    Skyline = Layer(TEXT("Cloister"));
    Parapet = Layer(TEXT("Parapet"));
    Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Key"));
    Sun->SetupAttachment(RootComponent);
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetRelativeRotation(FRotator(-54, 38, 0));
    Sun->SetDynamicShadowDistanceMovableLight(14000);
    for (int32 I = 0; I < 4; ++I)
    {
        auto L = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("Pool%d"), I));
        L->SetMobility(EComponentMobility::Movable);
        L->SetupAttachment(RootComponent);
        L->SetCastShadows(false);
        L->SetAttenuationRadius(395);
        L->bUseInverseSquaredFalloff = false;
        Lights.Add(L);
    }
}

bool AZTable::LoadArt(const FBattle& G, bool GMOnly)
{
    // One copy of each native frame, shared across soldiers. Runtime atlases keep draw calls independent of army size.
    auto Lit = LoadObject<UMaterialInterface>(nullptr, Mobile ? TEXT("/Game/B/materials/M_Mobile.M_Mobile")
                                                              : TEXT("/Game/B/materials/M_Painted.M_Painted"));
    auto Echo = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Echo.M_Echo"));
    // The same alpha-only material draws brief hit silhouettes on both rendering paths.
    auto Edge = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Rim.M_Rim"));
    auto Core = LoadObject<UMaterialInterface>(nullptr, Mobile ? TEXT("/Game/B/materials/M_MobileUnit.M_MobileUnit")
                                                               : TEXT("/Game/B/materials/M_PaintedUnit.M_PaintedUnit"));
    auto Coverage = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_UnitEdge.M_UnitEdge"));
    GateMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_SpaceGate.M_SpaceGate"));
    auto* DomainBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_GhostDomainFX.M_GhostDomainFX"));
    auto* WakeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_LaserWake.M_LaserWake"));
    // Fresh editor shader maps can otherwise draw the whole sprite quad with
    // the default checker material. Cooked builds already include these maps.
#if WITH_EDITOR
    if (GateMaterial) GateMaterial->EnsureIsComplete();
    if (DomainBase) DomainBase->EnsureIsComplete();
    if (WakeMaterial) WakeMaterial->EnsureIsComplete();
    if (Core && Coverage)
    {
        Core->EnsureIsComplete();
        Coverage->EnsureIsComplete();
    }
#endif
    if (DomainBase && !DomainMaterial)
        DomainMaterial = UMaterialInstanceDynamic::Create(DomainBase, this);
    const bool SmoothUnits = Core && Coverage && Core->IsComplete() && Coverage->IsComplete();
    if (!SmoothUnits)
        UE_LOG(LogTemp, Warning, TEXT("Unit coverage materials unavailable; using the original masked pass"));
    Shade = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Haze.M_Haze"));
    Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Sparks.M_Sparks"));
    Solid = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Sky.M_Sky"));
    if (!Lit || !Echo || !Shade || !Glow || !Solid || !Edge)
        return false;
    TSet<FString> Names;
    if (!GMOnly)
        Names = {WoodArrow, IronArrow, PoisonBubble, UnitGrave, MarshSkull, SunkenSkull, BurnFlameA, BurnFlameB,
                 TEXT("battleunits/vampire/effect/aura/aura"),
                 TEXT("battleunits/vampire/effect/bat_swarm/back"),
                 TEXT("battleunits/vampire/effect/bat_swarm/front"),
                 TEXT("battleunits/vampire/effect/skill_cast/back"),
                 TEXT("battleunits/vampire/effect/skill_cast/front"),
                 TEXT("battleunits/vampire_v2/effect/revive/back"),
                 TEXT("battleunits/vampire_v2/effect/revive/front"),
                 TEXT("battleunits/archmage_v2/effect/meteor"), TEXT("textures/mage_fx/teleport_vortex"),
                 TEXT("textures/mage_fx/arcane_aura_ring_source"),
                 TEXT("textures/temp/fx/fx_capture"), TEXT("textures/unit_hit/unit_hit_atlas"),
                 TEXT("buildings/fx/debris"), TEXT("buildings/fx/smoke"), TEXT("buildings/fx/spawn_ring"),
                 TEXT("buildings/fx/legendary_impact"), TEXT("buildings/fx/cell_halo"), TEXT("buildings/fx/glow"),
                 TEXT("buildings/fx/spark"), TEXT("buildings/angel_cloud/upgrade_column")};
    const FString Root = FPaths::ProjectContentDir() / TEXT("B");
    if (!GMOnly)
    {
        FAngelPaint::AddArt(Names);
        Names.Add(JudgmentSeal);
        Names.Add(FOniPaint::FireSheet);
        Names.Add(FDeathKnightPaint::AuraPath);
        Names.Add(FDeathKnightPaint::SkullPath);
        Names.Add(FDeathKnightPaint::MistPath);
        Names.Add(FArmyBannerVisual::StandardPath);
        Names.Add(FArmyBannerVisual::SealPath);
        Names.Add(CloneSmoke);
        if (const auto* Mask = G.Buffs.Find(112); Mask && !Mask->Sprite.IsEmpty())
            Names.Add(Mask->Sprite);
    }
    TMap<FString, FMotionFrame> MotionFrames;
    auto AddPose = [&](const FMotionFrame& Pose)
    {
        Names.Add(Pose.Key);
        MotionFrames.Add(Pose.Key, Pose);
    };
    auto AddClips = [&](const FUnitSpec& C)
    {
        if (C.Dir == TEXT("oni_samurai_v2"))
            Names.Add(OniAuraSheet);
        FBattleFrames Set;
        if (!Set.Load(C.Dir))
        {
            UE_LOG(LogTemp, Error, TEXT("Invalid frames137 manifest for %s"), *C.Dir);
            return false;
        }
        TArray<FMotionFrame> Poses;
        TArray<int32> Ends;
        int32 Count = 0;
        for (int32 K = 0; K < C.TrackCount(); ++K)
        {
            if (C.Ends(K).IsEmpty())
                continue;
            if (!Set.Read(C.Action(K), Poses, Ends) || Ends != C.Ends(K))
            {
                UE_LOG(LogTemp, Error, TEXT("Incomplete or mistimed frames137 track: %s/%s"), *C.Dir, *C.Action(K));
                return false;
            }
            for (const auto& Pose : Poses)
                AddPose(Pose);
            Count += Poses.Num();
        }
        UE_LOG(LogTemp, Display, TEXT("Battle art %s: %d trimmed frames"), *C.Dir, Count);
        return true;
    };
    for (int32 I = 0; I < G.DeployCount(); ++I)
    {
        const auto& C = G.DeployUnit(I);
        if (GMOnly)
        {
            if (C.AdvancedSpec.Dir != C.Dir && !AddClips(C.AdvancedSpec))
                return false;
            continue;
        }
        if (G.IsPlayerCard(I) || C.Id == 2011 || C.Judgment.Enabled())
        {
            Names.Add(AbbeyCamp(C.Id));
            Names.Add(AbbeyCamp(C.Id, 2));
        }
        if (!AddClips(C))
            return false;
        if (C.AdvancedMotion)
            for (const auto& Track : C.AdvancedMotion->Poses)
                for (const auto& Pose : Track)
                    AddPose(Pose);
    }
    if (GMOnly && Names.IsEmpty())
        return true;
    if (!GMOnly)
    {
        Names.Add(GuardTowerArt);
        Names.Add(GhostShipArt);
        Names.Add(DreadnoughtArt);
        for (const auto& Tower : G.Towers)
            Names.Add(AbbeyTower(Tower));
        for (const TCHAR* Key : {TEXT("keep"), TEXT("citadel"), TEXT("mine"), TEXT("mine_lv2")})
            Names.Add(AbbeyAsset(Key));
    }
    struct FSource
    {
        FString Name;
        TArray<uint8> Encoded;
        int32 Width, Height, Page;
        FIntPoint Position;
        const FMotionFrame* Pose = nullptr;
        bool Statue = false;
    };
    // Sort the compressed PNGs by IHDR height. Only one sprite needs a decoded CPU buffer at a time.
    TArray<FSource> Sources;
    for (const auto& Path : Names)
    {
        FSource& Src = Sources.AddDefaulted_GetRef();
        Src.Name = Path;
        Src.Pose = MotionFrames.Find(Path);
        auto& Bytes = Src.Encoded;
        if (!FFileHelper::LoadFileToArray(Bytes, *(Root / (Path + TEXT(".png")))) || Bytes.Num() < 24 ||
            FMemory::Memcmp(Bytes.GetData() + 12, "IHDR", 4))
        {
            UE_LOG(LogTemp, Error, TEXT("Cannot read board art: %s"), *Path);
            return false;
        }
        auto ReadDimension = [&](int32 I)
        {
            return (uint32(Bytes[I]) << 24) | (uint32(Bytes[I + 1]) << 16) | (uint32(Bytes[I + 2]) << 8) | Bytes[I + 3];
        };
        const uint32 W = ReadDimension(16), H = ReadDimension(20);
        if (!W || !H || W > AtlasSize - 2 || H > AtlasSize - 2)
        {
            UE_LOG(LogTemp, Error, TEXT("Invalid atlas sprite size %ux%u: %s"), W, H, *Path);
            return false;
        }
        Src.Width = W;
        Src.Height = H;
        if (Src.Pose && Src.Pose->Box.Size() != FIntPoint(Src.Width, Src.Height))
        {
            UE_LOG(LogTemp, Error, TEXT("Frame dimensions disagree with frames137 manifest: %s"), *Path);
            return false;
        }
        if (Path == FSniperPose::TowerPath)
        {
            if (W != 256 || H != 256)
            {
                UE_LOG(LogTemp, Error, TEXT("Sniper tower requires a 256px registered sprite"));
                return false;
            }
            // Reuse the guide sprite. Only the cropped moving layer needs additional atlas space.
            FSource Gunner = Src;
            Gunner.Name = FSniperPose::GunnerKey;
            Gunner.Width = FSniperPose::Width;
            Gunner.Height = FSniperPose::Height;
            Sources.Add(MoveTemp(Gunner));
        }
        else if (Path == TEXT("battleunits/gargoyle/frames137/idle/1") || Path == TEXT("battleunits/gargoyle_v2/frames137/idle/1"))
        {
            FSource Statue = Src;
            Statue.Statue = true;
            Sources.Add(MoveTemp(Statue));
        }
    }
    // Fill gaps on earlier pages before allocating another 2048² texture. In descending height
    // order every existing row is tall enough. Leave one transparent texel on each edge.
    Sources.Sort([](const FSource& A, const FSource& B)
                 { return A.Height != B.Height ? A.Height > B.Height : A.Width > B.Width; });
    struct FAtlasRow
    {
        int32 Page, Y, NextX;
    };
    TArray<FAtlasRow> RowsInUse;
    TArray<int32> NextY;
    for (auto& S : Sources)
    {
        auto* Row = RowsInUse.FindByPredicate([&](const FAtlasRow& R) { return R.NextX + S.Width < AtlasSize; });
        if (!Row)
        {
            int32 Page = NextY.IndexOfByPredicate([&](int32 Y) { return Y + S.Height < AtlasSize; });
            if (Page == INDEX_NONE)
                Page = NextY.Add(1);
            Row = &RowsInUse.Add_GetRef({Page, NextY[Page], 1});
            NextY[Page] += S.Height + 2;
        }
        S.Page = Row->Page;
        S.Position = FIntPoint(Row->NextX, Row->Y);
        Row->NextX += S.Width + 2;
    }
    // Decode in page order so only one atlas staging buffer is needed.
    Sources.Sort([](const FSource& A, const FSource& B) { return A.Page < B.Page; });
    TArray<uint8> Pixels;
    // A short final row of HD frames only needs a fraction of a 2048-square texture.
    // Every sprite on a page shares its real texture height, including sub-rects.
    int32 AtlasBytes = 0;
    for (int32& Height : NextY)
    {
        Height = Align(Height - 1, 32);
        AtlasBytes += AtlasSize * Height * 4;
    }
    const int32 FirstPage = Paint.Num();
    TMap<FString, FArtRegion> Regions;
    auto Flush = [&]()
    {
        auto Tex = UTexture2D::CreateTransient(AtlasSize, NextY[Paint.Num() - FirstPage], PF_B8G8R8A8, NAME_None, Pixels);
        Tex->SRGB = true;
        Tex->Filter = TF_Bilinear;
        Tex->UpdateResource();
        auto Bind = [&](UMaterialInterface* Mat)
        {
            auto Instance = UMaterialInstanceDynamic::Create(Mat, this);
            Instance->SetTextureParameterValue(TEXT("Art"), Tex);
            return Instance;
        };
        Paint.Add(Bind(Lit));
        Reflection.Add(Bind(Echo));
        Rim.Add(Bind(Edge));
        UnitCore.Add(SmoothUnits ? Bind(Core) : nullptr);
        UnitEdge.Add(SmoothUnits ? Bind(Coverage) : nullptr);
        if (auto* AA = UnitEdge.Last().Get())
            AA->SetVectorParameterValue(TEXT("AtlasStep"), FLinearColor(1.f / Tex->GetSizeX(), 1.f / Tex->GetSizeY(), 0, 0));
        Pixels.Reset();
    };
    for (auto& S : Sources)
    {
        if (S.Page + FirstPage != Paint.Num())
            Flush();
        if (Pixels.IsEmpty())
            Pixels.SetNumZeroed(AtlasSize * NextY[S.Page] * 4);
        FImage Img;
        const bool Gunner = S.Name == FSniperPose::GunnerKey;
        const FIntPoint Crop = Gunner ? FIntPoint(FSniperPose::Left, 0) : FIntPoint::ZeroValue;
        if (!FImageUtils::DecompressImage(S.Encoded.GetData(), S.Encoded.Num(), Img) ||
            Img.SizeX < Crop.X + S.Width || Img.SizeY < Crop.Y + S.Height)
        {
            UE_LOG(LogTemp, Error, TEXT("Cannot decode board art: %s"), *S.Name);
            Paint.SetNum(FirstPage);
            UnitCore.SetNum(FirstPage);
            UnitEdge.SetNum(FirstPage);
            Reflection.SetNum(FirstPage);
            Rim.SetNum(FirstPage);
            return false;
        }
        S.Encoded.Empty();
        Img.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
        const int32 X = S.Position.X, Y = S.Position.Y;
        auto& Region = Regions.Add(S.Statue ? S.Name + TEXT("_stone") : S.Name, FArtRegion{{S.Page + FirstPage, FVector2D(X, Y), FVector2D(S.Width, S.Height),
                                                       FVector2D(1. / AtlasSize, 1. / NextY[S.Page])}, {}, 1, {}});
        // Keep one bit per sprite pixel. The atlas otherwise lives only on the GPU after loading.
        if (S.Name.StartsWith(TEXT("battleunits/")))
        {
            if (S.Pose)
            {
                Region.Density = S.Pose->Density;
                Region.EffectScale = S.Pose->EffectScale;
                const auto Pivot = S.Pose->Pivot;
                const bool DeathKnight = S.Name.StartsWith(TEXT("battleunits/death_knight/")) ||
                                         S.Name.StartsWith(TEXT("battleunits/death_knight_v2/"));
                const double BodyCenter = DeathKnight ? 52. : 38.;
                Region.Offset = FVector2D((S.Width * .5 - Pivot.X) / Region.Density,
                                          (Pivot.Y - S.Height * .5) / Region.Density - BodyCenter);
            }
            Region.Opaque.SetNumUninitialized(S.Width * S.Height);
        }
        else if (S.Name.StartsWith(TEXT("buildings/abbey/")))
        {
            Region.BuildingBodyFraction = AbbeyBodyFraction(Img.AsBGRA8().GetData(), Img.SizeX, Img.SizeY);
            Region.WallEdges.SetNumUninitialized(S.Height);
        }
        for (int32 Line = 0; Line < S.Height; ++Line)
        {
            const uint8* Row = Img.RawData.GetData() + ((Line + Crop.Y) * Img.SizeX + Crop.X) * 4;
            FMemory::Memcpy(Pixels.GetData() + ((Y + Line) * AtlasSize + X) * 4, Row, S.Width * 4);
            if (Region.Opaque.Num())
                for (int32 I = 0; I < S.Width; ++I)
                    Region.Opaque[Line * S.Width + I] = Row[I * 4 + 3] >= 64;
            if (!Region.WallEdges.IsEmpty())
            {
                int32 L = 0, R = S.Width - 1;
                while (L <= R && Row[4 * L + 3] < 64) ++L;
                while (R >= L && Row[4 * R + 3] < 64) --R;
                Region.WallEdges[Line] = FIntPoint(L, R);
            }
        }
        // Keep the original footprint and picking silhouette before separating the guard.
        if (Gunner || S.Name == FSniperPose::TowerPath)
            FSniperPose::Split(reinterpret_cast<FColor*>(Pixels.GetData()) + Y * AtlasSize + X, AtlasSize, Gunner);
        if (S.Statue)
            FGargoylePaint::Carve(reinterpret_cast<FColor*>(Pixels.GetData()) + Y * AtlasSize + X,
                AtlasSize, S.Width, S.Height, S.Name.Contains(TEXT("gargoyle_v2/")));
    }
    Flush();
    // Use the already decoded pick masks once per run clip. Include the individual crop and anchor
    // of each pose so neither the texel density nor the transparent padding affects its height.
    for (const auto& Card : G.Cards)
    {
        const auto& C = Card.Spec(GMOnly ? EUnitForm::Advanced : EUnitForm::Base);
        if (C.Flying || C.Frames[1].IsEmpty() || (GMOnly && C.Dir == Card.Dir))
            continue;
        TArray<FVector2D> Heights;
        for (int32 F = 0; F < C.Frames[1].Num(); ++F)
        {
            const auto& R = Regions.FindChecked(C.FrameKey(1, F));
            const int32 Width = R.Size.X;
            int32 Count = 0, Bottom = 0;
            double Sum = 0;
            for (int32 Y = 0; Y < R.Size.Y; ++Y)
            {
                const int32 N = R.Opaque.CountSetBits(Y * Width, (Y + 1) * Width);
                if (N)
                    Bottom = Y + 1;
                Count += N;
                Sum += (Y + .5) * N;
            }
            if (!Count)
                break;
            const double Top = (C.Id == 2007 ? 52 : 38) + R.Offset.Get(C.Offset[1]).Y + R.Size.Y * .5 / R.Density;
            Heights.Emplace(Top - Sum / Count / R.Density, Top - Bottom / R.Density);
        }
        if (Heights.Num() == C.Frames[1].Num())
            RunHeights.FindOrAdd(C.Dir).Measure(Heights);
    }
    Art.Append(MoveTemp(Regions));
    // The effect component owns the material. Loading more atlas pages moves the last section.
    Effects->SetMaterial(Paint.Num() * 2 + 4, WakeMaterial);
    UE_LOG(LogTemp, Display, TEXT("%s: %d sprites in %d pages, %d native HD frames, %.2f MiB"),
           GMOnly ? TEXT("GM") : TEXT("Board"), Sources.Num(), NextY.Num(),
           MotionFrames.Num(), AtlasBytes / 1048576.);
    return true;
}

void AZTable::LoadAdvancedArt(const FBattle& Game)
{
    GMArtReady = LoadArt(Game, true);
    if (GMArtReady.GetValue())
    {
        // Adding atlas pages changes effect section indices on a reused board.
        bGroundDirty = true;
        Effects->ClearAllMeshSections();
    }
    else
        UE_LOG(LogTemp, Warning, TEXT("GM art unavailable, using base sprites"));
}

bool AZTable::Setup(const FBattle& Game, bool Compact)
{
    Mobile = Compact;
    if (Paint.IsEmpty() && !LoadArt(Game))
    {
        Paint.Reset();
        UnitCore.Reset();
        UnitEdge.Reset();
        Rim.Reset();
        Reflection.Reset();
        Art.Reset();
        return false;
    }
    // Decode promoted units during mobile board setup, before the first spawn can stall a frame.
    if (Mobile && !GMArtReady.IsSet() && (Game.HandMode || Game.Deck[0].ContainsByPredicate([&Game](int32 Card)
        {
            return Game.Cards.IsValidIndex(Card) &&
                   Game.Cards[Card].BattleForm(0, EUnitForm::Standard) == EUnitForm::Advanced;
        })))
        LoadAdvancedArt(Game);
    if (!LoadCourtyard(Game.MapId == SunkenPassId))
        return false;
    UE_LOG(LogTemp, Display, TEXT("Battle FX map=%d particles=%s bloom=%.2f mobile=%d"),
           Game.MapId, UseReducedEffects() ? TEXT("reduced") : TEXT("full"), BattleBloom(), int32(Mobile));
    Sun->SetVisibility(!Mobile);
    Sun->SetIntensity(2.65f);
    Sun->SetLightColor(bSunkenPass ? FLinearColor(1, .96, .90) : FLinearColor(.82, .89, 1));
    Figures->SetCastShadow(!Mobile);
    Cols = Game.Cols;
    Rows = Game.Rows;
    bLegacy = !Game.Horizontal;
    SquareGrid = Game.RTS();
    March.Reset();
    UnitAudio.Load(Game);
    Pictures.Reset();
    IceShatters.Reset();
    TileVisuals.Init(FTileVisual{}, Game.Tiles.Num());
    UpdateTerrainCenters(Game);
    MaxPan = Span() * .5;
    ResetView();
    Landscape(Game);
    return true;
}

void AZTable::UpdateTerrainCenters(const FBattle& Game)
{
    Centers.Reset();
    bGroundDirty = true;
    TMap<int32, FVector> LightPos;
    TMap<int32, int32> Count;
    for (int32 I = 0; I < Game.Tiles.Num(); ++I)
    {
        int32 R = I / Cols, C = I % Cols;
        const auto& Tile = Game.Tiles[I];
        TileVisuals[I].TerrainId = Tile.Terrain;
        // Keep the risers low enough for the camera to see the row behind them.
        const double Z = Tile.Terrain == 104 ? IceHeight : Tile.Terrain == 102 ? WaterHeight : Tile.Terrain ? -.6 :
                         .65 * FMath::Sin(C * 1.13 + R * .52) + .45 * FMath::Cos(R * 1.58 - C * .46);
        FVector Point(((Rows - 1) * .5 - R) * StepY(), (C - (Cols - 1) * .5 + (SquareGrid ? 0. : (R % 2) * .5 - .25)) * StepX(), Z);
        if (bLegacy)
            Point = FVector(-Point.Y, Point.X, Point.Z);
        Centers.Add(Point);
        if (Tile.Terrain)
        {
            LightPos.FindOrAdd(Tile.Terrain, FVector::ZeroVector) += Point;
            ++Count.FindOrAdd(Tile.Terrain);
        }
    }
    const FLinearColor Tints[] = {{.38f, 1, .14f}, {.09f, .51f, 1}, {1, .17f, .02f}, {.45f, .84f, 1}};
    for (int32 I = 0; I < Lights.Num(); ++I)
    {
        auto* Light = Lights[I].Get();
        int32 Kind = 101 + I;
        Light->SetVisibility(!Mobile && Count.Contains(Kind));
        if (!Count.Contains(Kind))
            continue;
        Light->SetRelativeLocation(LightPos[Kind] / Count[Kind] + FVector(0, 0, 115));
        Light->SetLightColor(Tints[I]);
        Light->SetIntensity(I == 2 ? 5.5 : 1.8);
    }
}

void AZTable::Layout(FVector2D Screen, FVector2D Center, FVector2D Area, float PixelsPerUnit, bool Overview)
{
    ScreenSize = Screen;
    Origin = Center;
    // The camera, sprite planes, projected labels and pick rays share this basis.
    const double Top = TopDownAmount();
    const double Pitch = -FMath::Lerp(HDPitch, ClassicPitch, Top);
    if (Tilt.Pitch != Pitch)
    {
        Tilt = FRotator(Pitch, 0, 0);
        Look = Tilt.Vector();
        Up = Look.Cross(Right);
    }
    // Derive the HD lens from the visible board height so both layouts keep
    // the same perspective falloff with the lower camera.
    const double Lens = Area.Y * 5.05;
    const double LowFov = FMath::Min(72., FMath::RadiansToDegrees(2 * FMath::Atan(Screen.X / (2 * Lens))));
    FieldOfView = FMath::Lerp(LowFov, double(Mobile ? MobileFov : DesktopFov), Top);
    Focal = Screen.X / (2 * FMath::Tan(FMath::DegreesToRadians(FieldOfView * .5f)));
    const auto Extent = Span();
    // Keep the chosen step when the HUD, projection or aspect ratio changes.
    // Wide boards can still be panned at the farthest step.
    if (Overview)
        Zoom = MinZoomStep / 10.f;
    const double Unit = PixelsPerUnit * Zoom;
    MaxPan = FVector2D(FMath::Max(0., Extent.X * .5 - Area.X * .46 / Unit),
                       FMath::Max(0., Extent.Y * .5 - Area.Y * FMath::Lerp(.205, .36, Top) / (Unit * Up.X)));
    Focus(Pan);
    Range = Focal / FMath::Max(PixelsPerUnit * Zoom, .01f);
    Aim = FVector(Pan.Y, Pan.X, 0);
    FrameBackdrop(Area);
}

void AZTable::CalcCamera(float DeltaTime, FMinimalViewInfo& View)
{
    View.Rotation = Tilt;
    View.Location = Aim - Look * Range;
    View.FOV = FieldOfView;
    View.bConstrainAspectRatio = false;
    View.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
    View.OffCenterProjectionOffset = FVector2D(1 - 2 * Origin.X / ScreenSize.X, 2 * Origin.Y / ScreenSize.Y - 1);
    View.PostProcessBlendWeight = 1;
    auto& Post = View.PostProcessSettings;
    Post.bOverride_AutoExposureBias = true;
    Post.AutoExposureBias = Mobile ? .14f : .26f;
    Post.bOverride_BloomIntensity = true;
    Post.BloomIntensity = BattleBloom();
    Post.bOverride_DepthOfFieldFstop = true;
    Post.DepthOfFieldFstop = 0;
    Post.bOverride_VignetteIntensity = true;
    Post.VignetteIntensity = bSunkenPass ? .13f : (Mobile ? .18f : .43f);
    Post.bOverride_DynamicGlobalIlluminationMethod = true;
    Post.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
    Post.bOverride_ReflectionMethod = true;
    Post.ReflectionMethod = EReflectionMethod::None;
}

float AZTable::ScaleAt(FVector World) const
{
    return Focal / FMath::Max(1., Range + (World - Aim).Dot(Look));
}

FVector2D AZTable::ProjectAt(FVector World) const
{
    auto P = World - Aim;
    return Origin + FVector2D(P.Y, -P.Dot(Up)) * ScaleAt(World);
}

void AZTable::ResetView(bool Overview)
{
    Pan = FVector2D::ZeroVector;
    Zoom = (Overview ? MinZoomStep : DefaultZoomStep) / 10.f;
}
void AZTable::Focus(FVector2D CellWorld)
{
    const auto Extent = MaxPan;
    Pan.X = FMath::Clamp(CellWorld.X, -Extent.X, Extent.X);
    Pan.Y = FMath::Clamp(CellWorld.Y, -Extent.Y, Extent.Y);
}
FVector2D AZTable::GroundAt(FVector2D Pixel) const
{
    const auto D = (Pixel - Origin) / Focal;
    const auto Ray = Look + Right * D.X - Up * D.Y;
    const auto Eye = Aim - Range * Look;
    const auto Point = Eye - Ray * (Eye.Z / Ray.Z);
    return {Point.Y, Point.X};
}
void AZTable::Move(FVector2D Shift)
{
    Focus(Pan + FVector2D(-Shift.X, Shift.Y / Up.X) * (Range / Focal));
}
int32 AZTable::PickUnit(FVector2D Screen, float Padding) const
{
    int32 Best = INDEX_NONE;
    float Front = 0;
    double Nearest = FMath::Square(Padding);
    for (const auto& Item : Units)
    {
        // Match the billboard, including animation offsets, flying height, mirroring and camera zoom.
        const auto& Sprite = *Item.Sprite;
        const float DepthScale = ScaleAt(Item.Head);
        const float Pixel = Item.Scale * DepthScale;
        const auto Local = (Screen - ProjectAt(Item.Head)) / Pixel;
        const int32 X = FMath::FloorToInt(Sprite.Size.X * .5 + (Item.Mirrored ? -Local.X : Local.X));
        const int32 Y = FMath::FloorToInt(Local.Y);
        if (X >= 0 && X < Sprite.Size.X && Y >= 0 && Y < Sprite.Size.Y && Sprite.Opaque[Y * int32(Sprite.Size.X) + X])
        {
            if (DepthScale > Front)
            {
                Best = Item.Id;
                Front = DepthScale;
            }
        }
        else if (Front == 0)
        {
            const double D = (Screen - ProjectAt((Item.Head + Item.Foot) * .5)).SizeSquared();
            if (D < Nearest)
            {
                Best = Item.Id;
                Nearest = D;
            }
        }
    }
    return Best;
}

int32 AZTable::Pick(FVector2D Screen) const
{
    // Test the six sides as well as the top. Otherwise a visible riser in front
    // of a low tile (notably at a shoreline) selects the low tile behind it.
    FVector2D D = (Screen - Origin) / Focal;
    FVector Ray = Look + Right * D.X - Up * D.Y, Eye = Aim - Range * Look;
    if (Ray.Z >= 0)
        return -1;
    int32 Result = -1, Seam = -1;
    double Closest = DBL_MAX, SeamDistance = DBL_MAX;
    const auto Direction = bLegacy ? FVector(Ray.Y, Ray.X, Ray.Z) : Ray;
    const double Depth = -18. / Ray.Z;
    const double Slope = SquareGrid ? 0. : 98. / 168.;
    const double HalfDepth = SquareGrid ? 56. : 65.334;
    for (int32 I = 0; I < Centers.Num(); ++I)
    {
        const auto& C = Centers[I];
        const double T = (C.Z - Eye.Z) / Ray.Z;
        if (T >= Closest)
            continue;
        FVector Local = (Eye - C) + Ray * T;
        if (bLegacy)
            Swap(Local.X, Local.Y);
        if (FMath::Abs(Local.Y) > 56 + FMath::Abs(Direction.Y) * Depth ||
            FMath::Abs(Local.X) > HalfDepth + FMath::Abs(Direction.X) * Depth)
            continue;
        if (T < SeamDistance && FMath::Abs(Local.Y) <= 56 &&
            FMath::Abs(Local.X) + FMath::Abs(Local.Y) * Slope <= HalfDepth)
        {
            SeamDistance = T;
            Seam = I;
        }
        double Enter = 0, Exit = Depth;
        auto Clip = [&](double OriginAxis, double Dir, double Limit)
        {
            if (FMath::Abs(Dir) < 1.e-8)
                return FMath::Abs(OriginAxis) <= Limit;
            const double A = (-Limit - OriginAxis) / Dir, B = (Limit - OriginAxis) / Dir;
            Enter = FMath::Max(Enter, FMath::Min(A, B));
            Exit = FMath::Min(Exit, FMath::Max(A, B));
            return Enter <= Exit;
        };
        if (Clip(Local.Y, Direction.Y, 56 * RimRadius) &&
            Clip(Local.X + Local.Y * Slope, Direction.X + Direction.Y * Slope, HalfDepth * RimRadius) &&
            Clip(Local.X - Local.Y * Slope, Direction.X - Direction.Y * Slope, HalfDepth * RimRadius) &&
            T + Enter < Closest)
        {
            Closest = T + Enter;
            Result = I;
        }
    }
    return Result == -1 ? Seam : Result;
}

FVector AZTable::Corner(int32 Index) const
{
    static const FVector2D Square[] = {{-56,-56},{56,-56},{56,56},{-56,56}};
    auto P = SquareGrid ? Square[FMath::Min(Index,3)] : Hex[Index % 6];
    return bLegacy ? FVector(-P.X, -P.Y, 0) : FVector(-P.Y, P.X, 0);
}

FVector AZTable::ImpactPoint(const FImpact& Event) const
{
    if (const auto* Picture = Pictures.Find(Event.Target))
        return Picture->Foot + Up * Picture->BodyHeight;
    if (Event.Target == INDEX_NONE)
        for (const auto& Site : Buildings)
            if (Site.Id == Event.To && Site.BuiltFraction < 1)
                return Site.HitPoint();
    return Centers[Event.To] + Up * 38;
}

bool AZTable::LifeLinkPoint(int32 Serial, int32 Tick, FVector& Out) const
{
    const auto* Picture = Pictures.Find(Serial);
    if (!Picture || Picture->LastTick != Tick) return false;
    // Anchor just below the impact point so flying height and movement carry the knot with the body.
    const float Height = FMath::Max(10.f * Picture->Size, Picture->BodyHeight - 14.f * Picture->Size);
    Out = Picture->Foot + Up * Height;
    return true;
}

void AZTable::DrawCellOutline(FSurface& Layer, const FCellOutline& Outline) const
{
    // Keep the stroke on the tile plane so the masked building and unit pixels occlude it.
    const FVector Center = Centers[Outline.Cell] + FVector::UpVector;
    if (Outline.Cue == ECellCue::Highlight)
    {
        const auto Fill = Outline.Color.CopyWithNewOpacity(.36f);
        const int32 Mid = Layer.Add(Center, Fill);
        for (int32 K = 0; K < SideCount(); ++K)
            Layer.Add(Center + Corner(K) * Outline.Radius, Fill);
        for (int32 K = 0; K < SideCount(); ++K)
            Layer.Face(Mid, Mid + K + 1, Mid + (K + 1) % SideCount() + 1);
    }
    const FVector Eye = Aim - Look * Range;
    // Selection and GM placement use a round footprint, distinct from a buildable lot.
    constexpr int32 CircleSegments = 32;
    const bool Round = Outline.Cue == ECellCue::Target;
    const int32 Count = Round ? CircleSegments : SideCount();
    FVector Points[CircleSegments];
    FVector2D Pixels[CircleSegments], Normals[CircleSegments];
    for (int32 I = 0; I < Count; ++I)
    {
        const double Angle = I * UE_TWO_PI / CircleSegments;
        const FVector Offset = Round ? FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (SquareGrid ? 56. : 54.) : Corner(I);
        Points[I] = Center + Offset * Outline.Radius;
        Pixels[I] = ProjectAt(Points[I]);
    }
    for (int32 I = 0; I < Count; ++I)
    {
        const auto Edge = (Pixels[(I + 1) % Count] - Pixels[I]).GetSafeNormal();
        Normals[I] = FVector2D(-Edge.Y, Edge.X);
    }
    // Join the sides in screen space, then project the stroke back onto the ground along the view rays.
    // A thin umber edge keeps gold legible against bright sand, even in the overview.
    const auto Ink = Outline.Color;
    const FLinearColor Border(.065f, .025f, .006f, FMath::Min(.72f, Ink.A));
    const auto Clear = (bSunkenPass ? Border : Ink).CopyWithNewOpacity(0);
    const double Core = FMath::Max(bSunkenPass ? .42 : 0., (Outline.WidthPixels - 1.) * .5);
    const double Outer = Core + (bSunkenPass ? 1.85 : 1.);
    const int32 Stride = bSunkenPass ? 6 : 4;
    const int32 First = Layer.P.Num();
    for (int32 I = 0; I < Count; ++I)
    {
        const auto A = Normals[(I + Count - 1) % Count], B = Normals[I];
        const auto Miter = (A + B) / (1. + A.Dot(B));
        const auto Delta = (Right * Miter.X - Up * Miter.Y) / ScaleAt(Points[I]);
        const auto Ray = Points[I] - Eye;
        const auto Offset = Delta - Ray * (Delta.Z / Ray.Z);
        // Shared corners with a one-pixel feather on either side of the line.
        Layer.Add(Points[I] - Offset * Outer, Clear);
        if (bSunkenPass)
            Layer.Add(Points[I] - Offset * (Core + .85), Border);
        Layer.Add(Points[I] - Offset * Core, Ink);
        Layer.Add(Points[I] + Offset * Core, Ink);
        if (bSunkenPass)
            Layer.Add(Points[I] + Offset * (Core + .85), Border);
        Layer.Add(Points[I] + Offset * Outer, Clear);
    }
    for (int32 I = 0; I < Count; ++I)
    {
        const int32 A = First + Stride * I, B = First + Stride * ((I + 1) % Count);
        for (int32 J = 0; J < Stride - 1; ++J)
        {
            Layer.Face(A + J, B + J, B + J + 1);
            Layer.Face(A + J, B + J + 1, A + J + 1);
        }
    }
}

TOptional<FCaptureMark> FTileVisual::CaptureMark(double Now, bool Sand, int32 InitialSide) const
{
    if (Side < 0 || InitialSide < 0)
        return {};

    // Both sides flash on a takeover. Only territory held beyond the opening boundary stays marked.
    const bool Reclaimed = Side == InitialSide;
    const float Flash = CaptureOpacity(Now);
    if (Reclaimed && Flash <= 0)
        return {};
    const float Opacity = Reclaimed ? Flash : FMath::Lerp(Sand ? .36f : .15f, 1.f, Flash);
    FLinearColor Tint = Side ? FLinearColor(1, .058, .085) : FLinearColor(.035, .36, 1);
    FLinearColor Edge = Side ? FLinearColor(1, .135, .12) : FLinearColor(.085, .51, 1);
    if (Sand)
    {
        // A darker rim keeps the two colours distinct on sunlit sand.
        Tint = Side ? FLinearColor(.88, .008, .09) : FLinearColor(.008, .20, 1);
        Edge = Side ? FLinearColor(.57, .004, .055) : FLinearColor(.012, .23, .92);
    }
    const auto Glint = Side ? FLinearColor(1, .48, .40) : FLinearColor(.42, .84, 1);
    const float FillScale = Sand ? FMath::Lerp(Reclaimed ? 0.f : 1.04f, 1.58f, Flash) : Opacity;
    return FCaptureMark{Tint, Edge.CopyWithNewOpacity(Opacity), Glint, FillScale, Flash};
}

void AZTable::DrawCaptureMark(FSurface& Layer, FSurface& Sparks, int32 Cell, const FCaptureMark& Mark) const
{
    const FVector Center = Centers[Cell] + FVector::UpVector * .85;
    // Once the front moves on, skip offscreen marks without losing their ownership.
    const FVector2D Pixel = ProjectAt(Center);
    const double Margin = 80. * ScaleAt(Center) + 8.;
    if (Pixel.X < -Margin || Pixel.Y < -Margin || Pixel.X > ScreenSize.X + Margin || Pixel.Y > ScreenSize.Y + Margin)
        return;

    // Concentric bands follow the map's own hex orientation. Leave the stone and contact shadows visible.
    constexpr double Radius = .975;
    constexpr double Radii[] = {.59, .86, Radius};
    constexpr float Opacities[] = {.066f, .127f, .27f};
    int32 Previous = Layer.Add(Center, Mark.Tint.CopyWithNewOpacity(.046f * Mark.FillScale));
    for (int32 Band = 0; Band < UE_ARRAY_COUNT(Radii); ++Band)
    {
        const int32 Start = Layer.P.Num();
        const auto Color = Mark.Tint.CopyWithNewOpacity(Opacities[Band] * Mark.FillScale);
        for (int32 K = 0; K < 6; ++K)
            Layer.Add(Center + Corner(K) * Radii[Band], Color);
        for (int32 K = 0; K < 6; ++K)
        {
            const int32 Next = (K + 1) % 6;
            if (Band == 0)
                Layer.Face(Previous, Start + K, Start + Next);
            else
            {
                Layer.Face(Previous + K, Start + K, Start + Next);
                Layer.Face(Previous + K, Start + Next, Previous + Next);
            }
        }
        Previous = Start;
    }

    const float Flash = Mark.Flash;
    const auto Line = FMath::Lerp(Mark.Edge, Mark.Glint, .82f * Flash).CopyWithNewOpacity(Mark.Edge.A);
    DrawCellOutline(Layer, {Cell, Line, 1.45f + .38f * Flash, Radius, ECellCue::Capture});
    if (Flash <= 0)
        return;

    DrawCellOutline(Sparks, {Cell, Mark.Edge.CopyWithNewOpacity(.10f * Flash), 5.f, .963, ECellCue::Capture});
    DrawCellOutline(Sparks, {Cell, Mark.Glint.CopyWithNewOpacity(.35f * Flash), 1.35f, Radius, ECellCue::Capture});
    const int32 First = TileVisuals[Cell].Side ? 5 : 1;
    for (int32 K : {First, (First + 3) % 6})
    {
        const FVector P = Center + Corner(K) * Radius - Look * .7;
        const double Size = 1. / ScaleAt(P);
        Sparks.Disc(P, Right * (7 * Size), Up * (5 * Size), Mark.Edge.CopyWithNewOpacity(.4f * Flash),
                    Mark.Edge.CopyWithNewOpacity(0));
        Sparks.Disc(P, Right * (2.6 * Size), Up * (2.6 * Size), FLinearColor(1, 1, 1, Flash),
                    Mark.Glint.CopyWithNewOpacity(0));
    }
}

// One radial flash per cast, clipped to the actual changed tiles. The light stays on
// the floor in both camera views. Neighboring patches sample the same moving front.
static void DrawTerrainFlash(FSurface& Light, const AZTable& Table, const FBattle& Game, int32 Cell,
                             float Age, bool Reduced)
{
    const auto& Tile = Game.Tiles[Cell];
    if (Age < 0 || Age >= .46f || !Table.Centers.IsValidIndex(Tile.TerrainCastCenter)) return;
    const FVector Origin = Table.Centers[Tile.TerrainCastCenter];
    const FVector Center = Table.Centers[Cell] + FVector::UpVector * 1.15;
    const FLinearColor Hue = Tile.Terrain == 104 ? FLinearColor(.21f, .82f, 1.f) :
                             Tile.Terrain == 103 ? FLinearColor(1.f, .38f, .045f) :
                                                   FLinearColor(.47f, 1.f, .12f);
    const float Radius = 182.f * (1.f - FMath::Square(1.f - FMath::Min(Age / .35f, 1.f)));
    const float Fade = 1.f - FMath::SmoothStep(.17f, .46f, Age);
    const int32 Steps = Reduced ? 4 : 7;
    // Only feather the outside of the patch, including gaps around protected buildings.
    bool Shared[6] = {};
    for (int32 K = 0; K < Table.SideCount(); ++K)
    {
        const FVector Across = Center + Table.Corner(K) + Table.Corner((K + 1) % Table.SideCount());
        Shared[K] = Tile.Adjacent.ContainsByPredicate([&](int32 N)
        {
            const auto& Other = Game.Tiles[N];
            return Other.TerrainCastTick == Tile.TerrainCastTick && Other.TerrainCastCenter == Tile.TerrainCastCenter &&
                   Other.Terrain == Tile.Terrain && (Table.Centers[N] - Across).SizeSquared2D() < 1.;
        });
    }
    for (int32 K = 0; K < Table.SideCount(); ++K)
    {
        const FVector A = Table.Corner(K), B = Table.Corner((K + 1) % Table.SideCount());
        for (int32 Row = 0; Row <= Steps; ++Row)
        {
            for (int32 J = 0; J <= Row; ++J)
            {
                const FVector P = Center + (A * (Row - J) + B * J) / Steps;
                const float D = FVector::Dist2D(P, Origin);
                const float Front = 1.f - FMath::SmoothStep(2.f, 23.f, FMath::Abs(Radius - D));
                const float Wash = 1.f - FMath::SmoothStep(Radius - 18.f, Radius + 35.f, D);
                const float Rim = 1.f - FMath::SmoothStep(133.f, 174.f, D);
                float Edge = Shared[K] ? float(Steps) : float(Steps - Row);
                if (!Shared[(K + Table.SideCount() - 1) % Table.SideCount()]) Edge = FMath::Min(Edge, Steps - Row + .5f * J);
                if (!Shared[(K + 1) % Table.SideCount()]) Edge = FMath::Min(Edge, Steps - Row + .5f * (Row - J));
                const float Alpha = Fade * Rim * FMath::SmoothStep(0.f, Steps * .34f, Edge) * (.36f * Wash + .67f * Front);
                const auto Color = FMath::Lerp(Hue, FLinearColor::White, .54f * Front);
                const int32 V = Light.Add(P, Color.CopyWithNewOpacity(Alpha));
                if (J > 0) Light.Face(V - Row - 1, V - 1, V);
                if (J > 0 && J < Row) Light.Face(V - Row - 1, V, V - Row);
            }
        }
    }
    // Brief, flat four-point glints linger after the wave. No upright sprites or combat RNG.
    const float Local = Age - (Cell == Tile.TerrainCastCenter ? 0.f : .12f);
    for (int32 I = 0; I < (Reduced ? 1 : 3); ++I)
    {
        const float Life = (Local - .036f * I) / .24f;
        if (Life <= 0 || Life >= 1) continue;
        const float Pulse = FMath::Square(FMath::Sin(PI * Life));
        const float Angle = Cell * 2.4f + I * 2.1f;
        const auto P = Center + FVector(FMath::Sin(Angle), FMath::Cos(Angle), 0) * (I ? 32. : 14.);
        const auto White = FLinearColor::White.CopyWithNewOpacity(Pulse);
        const auto Clear = Hue.CopyWithNewOpacity(0);
        Light.Disc(P, Right * (23 * Pulse), FVector::ForwardVector * 3, White, Clear, 8);
        Light.Disc(P, Right * 4, FVector::ForwardVector * (21 * Pulse), White, Clear, 8);
    }
}

void AZTable::ResetReplayView(const FBattle& G)
{
    // Preserve the camera but drop poses, voices and building transitions from the previous time.
    UnitAudio.Stop();
    March.Reset();
    Pictures.Reset();
    IceShatters.Reset();
    TileVisuals.Init(FTileVisual{}, G.Tiles.Num());
    bGroundDirty = true;
}

void AZTable::AdvanceMarch(const FBattle& G)
{
    // Capture the last completed motion before the army is reindexed, even when
    // several battle ticks pass between draws. Gate and camp exits have their own paths.
    if (March.Precedes(G.Tick))
        for (const auto& Death : G.Deaths)
        {
            const auto& U = Death.Unit;
            if (Death.RecordedTick != G.Tick || Death.ContactMs <= G.Tick * BattleTime::Ms ||
                Death.ConvertedSerial >= 0 || Death.Absorbed || U.Oni.Clone() || U.Frost.Frozen(G.Tick) ||
                U.Petrified(G.Tick) || U.TeleportedAt == G.Tick || U.PossessedAt == G.Tick)
                continue;
            const auto* Pose = March.Find(U.Serial);
            auto* Picture = Pictures.Find(U.Serial);
            if (!Picture || !Pose || Pose->CampEdge)
                continue;
            const auto& Stance = Pose->Melee;
            if ((Pose->Moving() && Pose->Begin != Pose->End) ||
                (!Pose->OnEdge() && Stance.ClockMs < Stance.StartMs + Stance.DurationMs))
                Picture->FinalStride = MakeShared<FMarchPose>(*Pose);
        }
    March.Advance(G, Centers, {&Art, UnitPercent / 100.f, bLegacy ? StepY() : StepX(), float(Up.X)});
}

void AZTable::Frame(const FBattle& G, float Fraction, int32 Selected, TConstArrayView<FCellOutline> CellOutlines,
                    float AudioRate, FVector2D FieldY, int32 SelectedSerial)
{
    // Desktop, GM overrides and replay units can still request this atlas on demand.
    if (!GMArtReady.IsSet() && (G.GMUsed || G.Army.ContainsByPredicate(
        [](const FSoldier& U) { return U.Form == EUnitForm::Advanced; }) || G.TerminalAttacks.ContainsByPredicate(
        [](const FTerminalAttack& E) { return E.Unit.Form == EUnitForm::Advanced; })))
    {
        LoadAdvancedArt(G);
    }
    const bool UseGMArt = GMArtReady.Get(false);
    const float AlphaStep = FMath::Clamp(Fraction * BattleTime::Hz, 0.f, 1.f);
    // GM placement can change a tile while the simulation clock is stopped.
    const double Now = GetWorld()->GetTimeSeconds();
    const float Time = (G.Tick + BattleTime::Countdown) * BattleTime::Seconds + Fraction;
    Ground(G, Now, Time);
    AdvanceMarch(G);
    const int32 NowMs = G.Tick * BattleTime::Ms + FMath::RoundToInt(Fraction * 1000);
    // The dagger stroke is the whole basic attack. Keep hit reactions, but skip a second impact overlay.
    auto IsGhostTamerAttack = [&G](const FImpact& E)
    {
        return E.MageHit == EMageHit::None && G.Cards.IsValidIndex(E.SourceCard) && G.Cards[E.SourceCard].Id == 2013;
    };
    TMap<int32, FHitVisual> UnitHits, SiteHits;
    for (const auto& E : G.Impacts)
    {
        if (E.Target != INDEX_NONE)
            UnitHits.FindOrAdd(E.Target).Observe(E, NowMs);
        else if (E.Tick >= G.Tiles[E.To].BuiltTick)
            SiteHits.FindOrAdd(E.To).Observe(E, NowMs);
    }
    FSurface Shadow, Sparks, Accents, BladeInk, BladeGlow, Gates, LaserWake, TerrainFlash, GhostDomainMesh;
    TArray<FSurface> Planes, Echo, Outlines, Troops;
    Troops.SetNum(Paint.Num());
    Outlines.SetNum(Rim.Num());
    Planes.SetNum(Paint.Num());
    Echo.SetNum(Paint.Num());
    const bool bReducedFX = UseReducedEffects();
    if (!G.ScaleTrials.IsEmpty())
    {
        const auto& Seal = Art.FindChecked(JudgmentSeal);
        for (const auto& Field : JudgmentFields(G, NowMs))
            DrawJudgmentField(Echo[Seal.Page], Shadow, Sparks, Seal, *this, G, Field, NowMs);
    }
    if (!G.GhostDomains.IsEmpty())
    {
        // Guard against stale M_GhostDomain created before async Live Coding patch installation finishes.
        if (!DomainMaterial || !DomainMaterial->Parent || DomainMaterial->Parent->GetName() != TEXT("M_GhostDomainFX"))
        {
            if (auto* DomainBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_GhostDomainFX.M_GhostDomainFX")))
            {
#if WITH_EDITOR
                DomainBase->EnsureIsComplete();
#endif
                DomainMaterial = UMaterialInstanceDynamic::Create(DomainBase, this);
            }
        }
        if (DomainMaterial)
        {
            DomainMaterial->SetScalarParameterValue(TEXT("DomainClock"), NowMs * 0.001f);
            DomainMaterial->SetScalarParameterValue(TEXT("MobileFlag"), bReducedFX ? 1.f : 0.f);
            DomainMaterial->SetScalarParameterValue(TEXT("ColorMode"), 1.f);
        }
        FVector Corners[6];
        for (int32 K = 0; K < 6; ++K) Corners[K] = Corner(K);
        FGhostDomainSurfaces DomainOut{Shadow, Sparks, &Accents, DomainMaterial ? &GhostDomainMesh : nullptr};
        for (const auto& Domain : G.GhostDomains)
            FGhostTamerPaint::DrawDomainGround(DomainOut, Centers, Corners, G, Domain, NowMs, bReducedFX);
    }
    if (!G.ArmyBanners.IsEmpty())
    {
        const auto& Banner = Art.FindChecked(FArmyBannerVisual::StandardPath);
        const auto& Seal = Art.FindChecked(FArmyBannerVisual::SealPath);
        const auto Rules = G.ArmyBannerRules();
        FVector Corners[6];
        for (int32 K = 0; K < 6; ++K) Corners[K] = Corner(K);
        // Newest first. Two casts on the same tile must not double the opacity of the ground print.
        TArray<int32, TInlineAllocator<4>> Printed;
        for (int32 I = G.ArmyBanners.Num() - 1; I >= 0; --I)
        {
            const auto& Flag = G.ArmyBanners[I];
            const int32 Left = Flag.End * BattleTime::Ms - NowMs;
            const FArmyBannerVisual FX(Rules.Seconds * 1000 - Left, Left);
            const int32 Cell = Flag.Owner.Cell;
            const FVector Center = Centers[Cell];
            const FVector Floor(Center.X, Center.Y, IceHeight + .5);
            const auto Circle = FX.Circle(Seal, Floor, (2 * Rules.Radius + int32(G.RevisedSkillAreas())) * StepX());
            if (Circle.Alpha > 0 && !Printed.Contains(Cell))
            {
                Printed.Add(Cell);
                for (int32 Tile = 0; Tile < Centers.Num(); ++Tile)
                    if (G.Distance(Cell, Tile) <= Rules.Radius)
                        Circle.Draw(Echo[Seal.Page], Centers[Tile], Corners);
            }
            FX.Standard(Echo[Banner.Page], Sparks, Banner, Center + FVector::UpVector * 2, Up,
                        Flag.Owner.Side != 0, bReducedFX);
        }
    }
    // Draw ownership before the interactive gold outlines so they stay readable.
    if (!G.RTS() || !CellOutlines.IsEmpty()) DrawTerritoryDivider(Shadow, *this, G, FieldY, Up);
    for (int32 I = 0; I < TileVisuals.Num(); ++I)
    {
        if (G.Tiles[I].Terrain)
            continue;
        if (G.RTS()) continue;
        if (const auto Mark = TileVisuals[I].CaptureMark(Now, bSunkenPass, G.Tiles[I].InitialSide))
            DrawCaptureMark(Shadow, Sparks, I, *Mark);
    }
    for (const auto& Outline : CellOutlines)
        DrawCellOutline(Shadow, Outline);
    const FVector Eye = Aim - Look * Range;
    // A large sprite can reach across a terrace. Pull its plane up the view
    // rays so an adjacent tile cannot slice the hand off. Matching the size
    // to depth preserves the projected pivot, motion and alpha hit mask.
    auto Clearance = [&](FVector Point, double Floor)
    {
        return Floor <= Point.Z || Floor >= Eye.Z ? 1. : (Eye.Z - Floor) / (Eye.Z - Point.Z);
    };
    // Bring a sweeping weapon in front of the near rank without shifting its projected origin.
    auto SweepDepth = [&](FVector Foot, int32 Cell, double MaxScale)
    {
        const double Front = (Centers[Cell] - Eye).Dot(Look) - 60;
        const double Depth = FMath::Max(1., (Foot - Eye).Dot(Look));
        return FMath::Clamp(Front / Depth, .1, MaxScale);
    };
    const int32 SubMs = NowMs - G.Tick * BattleTime::Ms;
    auto LiftOf = [&](const FSoldier& U, bool Flying)
    {
        return Flying ? 18 + 4 * FMath::Sin(U.MotionMs(G.Tick, SubMs) * .003f + U.Serial * 2.4f) : 0.f;
    };
    // With masked early-Z, a transparent texel on one billboard can pass the
    // other billboard's equal-depth test. Keep intersecting troop spans on
    // distinct planes, including during idle and recovery on a level row.
    TMultiMap<int32, FVector2D> TroopSpans;
    auto TroopScale = [&](FVector Base, double Width, double Scale)
    {
        const double Depth = (Base - Eye).Dot(Look);
        constexpr double LayerStep = .5;
        if (Depth * Scale <= LayerStep) return Scale;
        const double X = (Base - Eye).Dot(Right);
        const FVector2D Span((X - Width * .5) / Depth, (X + Width * .5) / Depth);
        int32 Layer = FMath::FloorToInt(Depth * Scale / LayerStep);
        auto Overlaps = [&]()
        {
            for (auto It = TroopSpans.CreateConstKeyIterator(Layer); It; ++It)
                if (It.Value().X < Span.Y && Span.X < It.Value().Y) return true;
            return false;
        };
        while (Layer > 1 && Overlaps()) --Layer;
        TroopSpans.Add(Layer, Span);
        // Scale the quad along its view rays so its screen footprint is unchanged.
        return Layer * LayerStep / Depth;
    };
    TArray<int32, TInlineAllocator<2>> VortexPages;
    auto Cast = [&](FVector Foot, float W, float H, const FArtRegion& Rect, FLinearColor Color, bool Flip,
                    FVector2D Offset, double Floor = -1.e6, float Flash = 0.f, bool Building = false,
                    float HoofShift = 0.f, int32 PortalId = 0, float PortalTime = 0)
    {
        auto Base = Foot + Up * Offset.Y + Right * Offset.X;
        const bool Opaque = Color.A >= 1;
        double Scale = Clearance(Base, Floor);
        if (G.RTS() && Opaque && !Building)
            Scale = TroopScale(Base, W, Scale);
        const FVector VisibleBase = Base + (Eye - Base) * (1. - Scale);
        if (Building)
            DrawSpriteContact(Echo[Rect.Page], Rect, Base, Eye, Up, Foot.Z - .5, W, H,
                              FMath::Min(H * .45f, W * .38f), W, Color.A, Flip);
        const auto Lower = (Color * (Building ? .54f : .85f)).CopyWithNewOpacity(Color.A);
        const bool Unit = Opaque && !Building && UnitCore[Rect.Page];
        auto& Layer = Unit ? Troops : (Opaque ? Planes : Echo);
        const double DrawScale = HoofShift ? H * Rect.Density * Scale / Rect.Size.Y : 0.;
        if (PortalId)
        {
            if (Opaque) VortexPages.AddUnique(Rect.Page);
            FPortalPaint::Plate(Layer[Rect.Page], Rect, VisibleBase, Right*(W*Scale), Up*(H*Scale),
                                Color, Lower, Flip, PortalId, PortalTime, bReducedFX);
        }
        else
            DrawGroundedPlate(Layer[Rect.Page], Rect, VisibleBase, Up, W * Scale, H * Scale,
                              Color, Lower, Flip, HoofShift, DrawScale);
        if (Flash > 0)
        {
            const FLinearColor Tint(1, .94, .82, Flash);
            DrawGroundedPlate(Outlines[Rect.Page], Rect, VisibleBase - Look, Up, W * Scale, H * Scale,
                              Tint, Tint, Flip, HoofShift, DrawScale);
        }
        if (Building && !Mobile && Opaque)
        {
            const FLinearColor Tint = Foot.Y < 0 ? FLinearColor(.63, .78, 1, .17) : FLinearColor(1, .55, .33, .16);
            // Keep the roof light, fading the bright outline to zero at the foundation.
            Outlines[Rect.Page].Plate(VisibleBase + Look * 1.4 - Right * .38, Right * (W + 1.6) * Scale,
                                      Up * (H + 1.7) * Scale, Rect, Tint, Flip, Tint.CopyWithNewOpacity(0));
        }
        return Base + Up * H;
    };
    const FVector PadOffset(3, 0, -.85);
    auto DrawShadow = [&](FVector Pad, FVector2f Footprint, float Airborne, FVector Axis = Right)
    {
        const float Width = Footprint.X, Height = Footprint.Y;
        Shadow.Disc(Pad, Axis * Width * .49, FVector::ForwardVector * Width * .26,
                    FLinearColor(.009, .002, .023, FMath::Lerp(.95f, .54f, Airborne)), FLinearColor(.005, .002, .016, 0), 12);
        if (!Mobile)
            Shadow.Disc(Pad + FVector(.165, .12, 0) * Height, FVector(.35, .26, 0) * Height, FVector(-.2, .31, 0) * Width,
                        FLinearColor(.006, .004, .043, FMath::Lerp(.55f, .29f, Airborne)), FLinearColor(.012, .005, .02, 0), 14);
    };
    Units.Reset();
    Buildings.Reset();
    // Stable serial -> platform position and size. The regular soldier pass also draws the guard's skills.
    struct FGuardPose { FVector Foot; float Scale; };
    TMap<int32, FGuardPose> GuardPoses;
    const auto& HitSheet = Art.FindChecked(TEXT("textures/unit_hit/unit_hit_atlas"));
    // Only a successful spawn has a live arrival pose. Full and blocked camps stay idle.
    TMap<int32, int32, TInlineSetAllocator<4>> CampArrivals;
    TMap<int32, FRiderExit, TInlineSetAllocator<4>> RiderGates;
    TMap<int32, FCampGate, TInlineSetAllocator<4>> Doors;
    TMap<int32, FGraveExit, TInlineSetAllocator<4>> Graves;
    TMap<int32, FPagodaExit, TInlineSetAllocator<4>> Wells;
    TMap<int32, FTamerExit, TInlineSetAllocator<4>> TamerExits;
    const float ColumnStep = (bLegacy ? StepY() : StepX()) * FMath::Lerp(1.f, .64f, BuildAmount());
    const auto OpenGate = [&](int32 Cell, int32 Id, bool Advanced, bool Red, int32 Age, FVector Head,
                              float Size, const FArtRegion& Rect, FLinearColor Hue)
    {
        auto& Layer = Hue.A >= 1 ? Planes[Rect.Page] : Echo[Rect.Page];
        if (FCampGate::Supports(Id))
        {
            const auto Door = FCampGate::At(Head, Up, Size, Red, Id, Advanced);
            Doors.Add(Cell, Door);
            DrawCampDoors(Layer, Accents, Sparks, Rect, Door, Up, Look, Red, Advanced, Age, Hue, bReducedFX);
        }
        else if (FRiderExit::Mounted(Id))
        {
            const auto Gate = FRiderExit::At(Head, Up, Size, Red, Id);
            RiderGates.Add(Cell, Gate);
            DrawRiderGate(Layer, Accents, Rect, Gate, Up, Look, Red, Advanced, Age, Hue);
        }
    };
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        const int32 Age = March[I].CampEdge ? NowMs - G.Army[I].AI.Born * BattleTime::Ms : March[I].SpawnAgeMs(NowMs);
        if (Age < 0 || Age == MAX_int32)
            continue;
        const auto& U = G.Army[I];
        if (U.HP <= 0)
            continue;
        const int32 Id = G.Cards[U.Card].Id;
        const int32 Cue = CampArrivalDuration(Id);
        if (!March[I].CampEdge && Age >= Cue)
            continue;
        // Keep the final recruit's exit path while DrawCollapse owns the expired facade.
        const int32 OriginCell = March[I].From;
        if (March[I].CampEdge && (U.Home == INDEX_NONE || Age >= Cue || G.Tiles[OriginCell].Ruin ||
            G.Tiles[OriginCell].Side != U.Side || G.Tiles[OriginCell].Site != ESite::Camp))
        {
            const bool Advanced = U.Form == EUnitForm::Advanced;
            const bool Red = U.Side != 0;
            const auto& Rect = Art.FindChecked(AbbeyCamp(Id, Advanced ? 2 : 1));
            const float Size = AbbeyLayout(G.Tiles[OriginCell], ColumnStep, Rect.BuildingBodyFraction).Canvas;
            const FVector Head = Centers[OriginCell] + FVector(-32, 0, 1) + Up * (Size * (248. / 256.));
            if (FCampGate::Supports(Id))
                Doors.Add(OriginCell, FCampGate::At(Head, Up, Size, Red, Id, Advanced));
            else if (FGraveExit::Supports(Id))
                Graves.Add(OriginCell, FGraveExit::At(Head, Up, Size, Red, Id, Advanced));
            else if (FRiderExit::Mounted(Id))
                RiderGates.Add(OriginCell, FRiderExit::At(Head, Up, Size, Red, Id));
            else if (Id == 2010)
                Wells.Add(OriginCell, FPagodaExit::At(Head, Up, Size, Red, Advanced));
            continue;
        }
        if (!G.Tiles.IsValidIndex(U.Home))
            continue;
        const auto& Home = G.Tiles[U.Home];
        // The player owns the altar, but a recruit from its summon card is neutral.
        const bool NeutralRecruit = U.Side == NeutralSide && U.SpawnCamp == U.Home && Home.TemporaryCamp();
        if (Home.Site != ESite::Camp || Home.HP <= 0 || Home.Card != U.Card ||
            (Home.Side != U.Side && !NeutralRecruit))
            continue;
        CampArrivals.Add(U.Home, Age);
    }
    DrawBraziers(Sparks, Time);
    DrawIceGlints(Sparks, Time);
    const auto& Skull = Art.FindChecked(MarshSkull);
    const auto& Sunken = Art.FindChecked(SunkenSkull);
    const bool Audible = UnitAudio.BeginFrame(*this, G.Winner == -2 ? AudioRate : 0.f, Zoom, SelectedSerial);
    const FVector2D AudioArea(FMath::Max(1., ScreenSize.X), FMath::Max(1., FieldY.Y - FieldY.X));
    // Fit both axes of the projected impact circle without stretching the 2:1 artwork.
    const auto& ShipHull = Art.FindChecked(GhostShipArt);
    const auto* CaptainType = G.Cards.FindByPredicate([](const FCard& C) { return C.Fleet.IsValid(); });
    const float HullRadius = FMath::Max(1.7f, CaptainType ? float(CaptainType->Fleet->RamRadius) : 2.f);
    const float HullWidth = ColumnStep * HullRadius * FMath::Max(2.27f, 4.2f * float(Up.X));
    const float HullHeight = HullWidth * .5f;
    auto Keel = [&](int32 Cell)
    {
        return Centers[Cell] - FVector::ForwardVector*(ColumnStep*HullRadius*1.035) + FVector::UpVector*3;
    };
    auto Wake = [&](FVector Foot, int32 Side, float Age, float Opacity, bool Wreck)
    {
        // The lower half of the wake extends below the keel. Move the entire sheet
        // along the camera ray and scale it equally so the floor cannot cut a straight
        // edge across the foam, even at the shallowest camera angle.
        const double EyeHeight = FMath::Max(1., Eye.Z-Foot.Z);
        const double K = FMath::Clamp((EyeHeight-8.)/(EyeHeight+.125*HullWidth*Up.Z), .1, 1.);
        const FVector Forward = Right*((Side ? -HullWidth : HullWidth)*K);
        FShipWater{Accents, Sparks, Eye+(Foot-Eye)*K, Forward, Up*(HullWidth*K), bReducedFX, Opacity}.Wake(Time, Age, Wreck);
    };
    auto BreakShip = [&](const FTileVisual& Wreck, FVector Foot, int32 Cell, float Fall)
    {
        DrawCollapse(Wreck, Echo, Sparks, Shadow, Art.FindChecked(TEXT("buildings/fx/debris")),
                     Art.FindChecked(TEXT("buildings/fx/smoke")), Foot, Up, HullWidth*.65f, Fall, Cell, bReducedFX);
        if (Audible)
            UnitAudio.SubmitBuildingDestroy(Cell, Fall, NowMs - FMath::RoundToInt(Fall*1000),
                                           (ProjectAt(Foot) - FVector2D(0, FieldY.X)) / AudioArea, false);
    };
    for (const auto& U : G.Army)
    {
        if (U.FleetRelease <= G.Tick || U.SkillSlot != 5 || U.HP <= 0 || !Centers.IsValidIndex(U.FleetTarget)) continue;
        const auto& Fleet = G.Cards[U.Card].Fleet;
        if (!Fleet) continue;
        const float Duration = FMath::Max(1, int32(Fleet->SailTicks)) * BattleTime::Ms;
        const float Travel = FMath::Clamp(1.f - (U.FleetRelease * BattleTime::Ms - NowMs)/Duration, 0.f, 1.f);
        const float Fade = FMath::SmoothStep(0.f,.13f,Travel);
        if (Fade<=0) continue;
        // Uninterrupted broadside run. The last point is exactly the permanent ship's keel.
        const FVector Foot = Keel(U.FleetTarget) + Right*((U.Side ? 1. : -1.) * (1-Travel)*ColumnStep*6.5);
        Echo[ShipHull.Page].Plate(Foot, Right*HullWidth, Up*HullHeight, ShipHull,
                                  FLinearColor(.93f,.97f,1,Fade), U.Side != 0);
        Wake(Foot, U.Side, -1.f, Fade, false);
    }
    for (const auto& Cue : G.FleetCues)
    {
        if (Cue.Slot != 5 || !Centers.IsValidIndex(Cue.Cell)) continue;
        const float Fall = (NowMs - Cue.At*BattleTime::Ms)*.001f;
        if (Fall < 0 || Fall >= 1.15f) continue;
        const FVector Foot = Keel(Cue.Cell);
        if (Fall < .8f)
        {
            // Place the splash in front of the close keel but keep its projected origin on the target.
            const FVector Contact = Centers[Cue.Cell] + FVector::UpVector*3;
            const double K = FMath::Clamp(((Foot-Eye).Dot(Look)-34.) / FMath::Max(1.,(Contact-Eye).Dot(Look)), .1, 1.);
            const double Reach = ColumnStep*FMath::Max(1,Cue.Radius)*K;
            FShipWater{Accents, Sparks, Eye+(Contact-Eye)*K, Right*Reach, Up*Reach, bReducedFX}.Impact(Fall);
        }
        if (Cue.From != INDEX_NONE) continue;
        FTileVisual Wreck;
        Wreck.Facade = ShipHull;
        Wreck.CanvasRatio = 1.f/.65f;
        Wreck.Mirror = Cue.Side != 0;
        BreakShip(Wreck, Foot, Cue.Cell, Fall);
        if (Fall < .63f) Wake(Foot, Cue.Side, Fall, 1.f, true);
    }
    for (int32 I = 0; I < Centers.Num(); ++I)
    {
        auto& T = G.Tiles[I];
        FVector P = Centers[I];
        if (T.TerrainCastTick != INDEX_NONE)
            DrawTerrainFlash(TerrainFlash, *this, G, I, (G.Tick - T.TerrainCastTick) * BattleTime::Seconds + Fraction, bReducedFX);
        if (T.Terrain == 101)
            DrawMarshSkulls(Echo, Shadow, Skull, Sunken, P, Up, I);
        if (T.Terrain || I == Selected)
        {
            auto Tint = I == Selected                          ? FLinearColor(1, .63, .06)
                        : T.Terrain == 103                     ? FLinearColor(1, .16, .012)
                        : T.Terrain == 102 || T.Terrain == 104 ? FLinearColor(.035, .52, .95)
                                                               : FLinearColor(.32, .74, .05);
            const float Pulse = (T.Terrain == 103 ? .085f : .023f) + .038f * FMath::Sin(Time * 3 + I);
            Sparks.Disc(P + FVector(0, 0, 6), Right * 99, FVector::ForwardVector * 100,
                        FLinearColor(Tint.R, Tint.G, Tint.B, Pulse), FLinearColor(0, 0, 0, 0));
            if (!bReducedFX && T.Terrain)
            {
                // Reflected light spills onto the neighbouring stone.
                const float Spill = (T.Terrain == 103 ? .055f : .012f) * (1 + .21f * FMath::Sin(Time * 2 + I));
                Sparks.Disc(P + FVector(0, 0, 29), Right * 162, FVector::ForwardVector * 162,
                            FLinearColor(Tint.R, Tint.G, Tint.B, Spill), FLinearColor::Transparent, 16);
            }
            if (T.Terrain == 104)
            {
                // Keep the reflection flat against the sheet, including bare ice tiles.
                // The wave travels across neighbouring cells, broken up by the frost.
                const float Sheen = FMath::Frac(Time / 4.8f - P.Y * .00185 + P.X * .0008) / .35f;
                if (Sheen < 1)
                {
                    const float Power = FMath::Square(FMath::Sin(PI * Sheen));
                    const FVector Along = Right * .94 + FVector::ForwardVector * .34;
                    const FVector Across = FVector::ForwardVector * .94 - Right * .34;
                    const auto Spot = P + FVector::UpVector * .6 + Right * (Sheen * 30 - 15) +
                                      Across * (9 * FMath::Sin(I * 2.37) + Sheen * 14 - 7);
                    const auto Streak = Along * (21 + Power * 12);
                    Sparks.Disc(Spot, Streak, Across * 11, FLinearColor(.48, .84, 1, .18f * Power),
                                FLinearColor::Transparent, 10);
                    Sparks.Disc(Spot, Streak * .93, Across * 2.7, FLinearColor(.84, .98, 1, .50f * Power),
                                FLinearColor::Transparent, 8);
                    if (!bReducedFX)
                        Sparks.Disc(Spot + Along * 9 - Across * 6, Streak * .45, Across * 1.8,
                                    FLinearColor(.67, .93, 1, .36f * Power), FLinearColor::Transparent, 6);
                }
                for (int32 J = 0; J < (bReducedFX ? 2 : 5); ++J)
                {
                    float Phase = Time * (1.3f + J * .17f) + I * 64 + J * 37;
                    float Alpha = FMath::Pow(FMath::Max(0.f, FMath::Sin(Phase)), 2.f);
                    FVector Spot =
                        P + FVector(FMath::Sin(float(I + 13 * J)) * 33, FMath::Cos(float(I * 2 + J)) * 39, 6.);
                    Sparks.Disc(Spot, Right * 4.3, Up * 1.3, FLinearColor(.6, .95, 1, Alpha * .54f), FLinearColor(.1, .5, .9, 0),
                                6);
                }
            }
            if (!bReducedFX && (T.Terrain == 103 || T.Terrain == 101))
            {
                const bool Lava = T.Terrain == 103;
                for (int32 J = 0; J < (Lava ? 9 : 4); ++J)
                {
                    const float Life = FMath::Frac(Time * (Lava ? .53f : .28f) + I * .433f + J * .237f);
                    const float Phase = J * 13.73f + I * .91f;
                    const FVector Ember = P + FVector(FMath::Sin(Phase) * 37,
                        FMath::Cos(Phase * 3.21f) * 50 + FMath::Sin(Phase + Life * 4) * 9, Life * (Lava ? 146 : 85) + 4);
                    const float Power = FMath::Sin(Life * PI);
                    const auto Hot = Lava ? FLinearColor(1, .79, .2, Power) : FLinearColor(.49, 1, .09, Power);
                    Sparks.Disc(Ember, Right * 2.7, Up * 3.2, Hot, FLinearColor(Tint.R, Tint.G, Tint.B, 0), 6);
                    Sparks.Disc(Ember, Right * 10, Up * 10, FLinearColor(Tint.R, Tint.G, Tint.B, Power * .25f),
                                FLinearColor(0, 0, 0, 0), 8);
                }
            }
        }
        auto& Visual = TileVisuals[I];
        const float UpgradeAge = Visual.UpgradeAge(T, Now, Time);
        // A castle defeat stops simulation ticks immediately.
        const float Fall = Visual.CollapseAge(T, G.Winner == -2 ? Time : Now);
        if (Fall >= 0 && Visual.FacadeSite == ESite::Tower && Visual.CanvasRatio > 1.5f && Visual.Facade.Size.X > Visual.Facade.Size.Y*1.9)
            BreakShip(Visual, Keel(I), I, Fall);
        else if (Fall >= 0)
        {
            const FVector Foot = P + FVector(-32, 0, 1);
            DrawCollapse(Visual, Echo, Sparks, Shadow, Art.FindChecked(TEXT("buildings/fx/debris")),
                         Art.FindChecked(TEXT("buildings/fx/smoke")), Foot, Up,
                         ColumnStep * AbbeyRestFraction(Visual.FacadeSite), Fall, I, bReducedFX);
            if (Audible && !T.CampExpired)
                UnitAudio.SubmitBuildingDestroy(I, Fall, FMath::RoundToInt(Visual.FellAt * 1000.),
                    (ProjectAt(Foot) - FVector2D(0, FieldY.X)) / AudioArea,
                    Visual.FacadeSite == ESite::Castle);
        }
        if (T.Site == ESite::Empty || T.HP <= 0)
            continue;
        const FString SiteArt = AbbeySite(G, T);
        const auto& Rect = Art.FindChecked(SiteArt);
        if (T.Ship())
        {
            const FVector Foot = Keel(I);
            const float Since = (NowMs - T.BuiltTick*BattleTime::Ms)*.001f;
            Visual.Facade = Rect;
            Visual.FacadeSite = ESite::Tower;
            Visual.CanvasRatio = 1.f/.65f;
            Visual.Mirror = T.Side != 0;
            const auto Tint = T.Side ? FLinearColor(1,.81f,.78f,1) : FLinearColor(.93f,.97f,1,1);
            // Fade a haunted hull over nearby troops so their positions and stun markers stay legible.
            float Visibility = 1.f;
            for (const auto& Soldier : G.Army)
            {
                if (Soldier.HP<=0 || Soldier.OnTower()) continue;
                const auto Offset = G.FeetXY(Soldier) - G.CenterXY(I);
                const float D = float(FVector2D(Offset).Size()/FBattle::GridScale);
                Visibility = FMath::Min(Visibility, FMath::SmoothStep(HullRadius, HullRadius+.55f, D));
                if (Visibility<=0) break;
            }
            const float Alpha = 1.f - .40f*(1.f-Visibility)*FMath::SmoothStep(.1f,.45f,Since);
            Echo[Rect.Page].Plate(Foot, Right*HullWidth, Up*HullHeight, Rect, Tint.CopyWithNewOpacity(Alpha), Visual.Mirror);
            Wake(Foot, T.Side, Since, 1.f, false);
            Buildings.Add({{Foot, Foot + Up*HullHeight, I, SiteHits.FindRef(I).Pending}, 1.f});
            continue;
        }
        // Timed builds reveal the wall at full scale, then use the existing ground burst on completion.
        const int32 BuildTicks = G.SiteBuildDuration(T);
        const bool Building = G.SiteBuilding(T);
        const float SincePlacement = T.BuiltTick < 0 || T.TowerState.GMPlaced ? 10.f :
                                     (G.Tick - T.BuiltTick) * BattleTime::Seconds + Fraction;
        const float Age = FMath::Max(0.f, SincePlacement - BuildTicks * BattleTime::Seconds);
        const bool Legendary = T.Site == ESite::Camp && G.Cards[T.Card].Rank == 4;
        const float Phase = FMath::Clamp(Age / .48f, 0.f, 1.f);
        const float Grow = BuildTicks ? 1.f : Phase < .65f ? 1.12f - .5f * FMath::Pow(1 - Phase / .65f, 3.f)
                                        : 1.f + .12f * FMath::Square((1 - Phase) / .35f);
        const float Alpha = FTileVisual::BuildingOpacity(T, G.Army, BuildTicks ? 1.f : Phase);
        if (!Building && Age < (Legendary ? 1.28f : .48f))
        {
            const FVector Base = P + FVector(0, 0, 3);
            const auto& Flash = Art.FindChecked(TEXT("textures/temp/fx/fx_capture"));
            const auto& Ring = Art.FindChecked(TEXT("buildings/fx/spawn_ring"));
            auto GroundFlash = [&](const FArtRegion& R, float D, float Opacity)
            {
                Echo[R.Page].Plate(Base - FVector::ForwardVector * D * .5, Right * D, FVector::ForwardVector * D, R,
                                   FLinearColor(1, .84, .38, Opacity));
            };
            GroundFlash(Flash, 129, .95f * (1 - Phase));
            GroundFlash(Ring, 91 + 126 * Phase, 1 - Phase * Phase);
            if (Phase < 1)
            {
                const auto Pulse = FMath::Sin(Phase * PI);
                const FVector FlashPoint = Base + Up * (13 + Phase * 42) - Look * 42;
                Sparks.Disc(FlashPoint, Right * 68, Up * 53, FLinearColor(1, .7, .18, .53f * Pulse),
                            FLinearColor(1, .3, .02, 0));
            }
            const float Duration = Legendary ? 1.28f : .48f;
            const float Life = Age / Duration;
            const float Radius = Legendary ? 98 : 66;
            Sparks.Disc(Base, Right * Radius, FVector::ForwardVector * Radius, FLinearColor(1, .56, .06, 1 - Life),
                        FLinearColor(1, .35, 0, 0));
            if (Legendary)
            {
                const auto& Atlas = Art.FindChecked(TEXT("buildings/fx/legendary_impact"));
                auto Burst = [&](int32 Index, FVector Point, float D, float Opacity)
                {
                    FArtRegion Part;
                    Part.Texel = Atlas.Texel;
                    Part.Pixel = Atlas.Pixel + FVector2D(Index % 2, Index / 2) * 512;
                    Part.Size = {512, 512};
                    Echo[Atlas.Page].Plate(Point - Up * D * .5, Right * D, Up * D, Part,
                                           FLinearColor(1, .91, .62, Opacity));
                };
                const float Wave = FMath::Clamp((Age - .18f) / .64f, 0.f, 1.f);
                const auto Center = Base + Up * 58 - Look * 72;
                Burst(0, Center, Age < .18f ? 120 - Age * 450 : 145 + 135 * Wave, 1 - Wave);
                if (Age >= .18f)
                {
                    Burst(1, Center, 74 + Wave * 230, 1 - Wave);
                    Burst(2, Center, 270, FMath::Square(1 - Wave));
                }
            }
            for (int32 J = 0; J < (Legendary ? 18 : 8); ++J)
            {
                const float Angle = 2.4f * J;
                const float Rise = (54 + 12 * (J % 5)) * Life * (Legendary ? 2.7f : 1);
                const auto Spot = Base + Right * FMath::Cos(Angle) * Radius * (.52f + Life * .64f) +
                                  Up * (Rise + 12 * FMath::Sin(Angle)) - Look * 56;
                Sparks.Disc(Spot, Right * 4, Up * 8, FLinearColor(1, .94, .4, 1 - Life * Life),
                            FLinearColor(1, .36, .01, 0), 6);
            }
        }
        const bool AngelColumn = T.Site == ESite::Camp && !Building && T.HP > 0 && T.Level >= 2 && G.Cards[T.Card].Id == 1008;
        const bool Impact = UpgradeAge >= 0 && T.Site != ESite::Mine && !AngelColumn;
        const auto Upgrade = Impact ? FBuildingImpact::Sample(UpgradeAge) : FBuildingImpact{};
        // Keep the anchor and building proportions while exposing the row behind.
        const bool Portal = T.Site == ESite::Tower && G.TowerStats[T.Tower].Portal();
        const int32 GateId = Portal ? G.Towers[T.Tower]->GetIntegerField(TEXT("id")) : 0;
        const float GateTime = Time + T.TowerState.SaleToken*.37f;
        const auto Layout = AbbeyLayout(T, ColumnStep, Rect.BuildingBodyFraction, Grow * Upgrade.Pulse, Portal);
        Visual.Facade = Rect;
        Visual.FacadeSite = T.Site;
        // Collapse uses the ordinary tower footprint after the original tower has disappeared.
        Visual.CanvasRatio = Layout.Canvas / Layout.Width * (Portal ? .90f / AbbeyRestFraction(T.Site) : 1.f);
        Visual.Mirror = T.Side != 0;
        const float W = Layout.Canvas, H = Layout.Canvas;
        constexpr float FootRatio = 248.f / 256;
        // The authored foot is the front of the foundation, not its centre.
        const FVector Foot = P + FVector(-32, 0, 1);
        // Ambient shade stays on the cell, visible through doorways and gaps in the foundation.
        const float Radius = Layout.Width * .46f;
        Shadow.Disc(P + FVector(-5, 0, .5), Right * Radius, FVector::ForwardVector * (Radius * .93),
                    FLinearColor(.006, .003, .018, .72f * Alpha), FLinearColor::Transparent);
        const auto Hit = SiteHits.FindRef(I);
        // M_Rim adds 1.5x emissive light. Leave the roof and masonry visible under the flash.
        const float Flash = Upgrade.Surface * Alpha / 1.5f;
        const auto Hue = T.Side ? FLinearColor(1, .78, .74, Alpha) : FLinearColor(.92, .96, 1, Alpha);
        if (T.Garrisoned())
        {
            const FVector Platform = Foot + Up * (H * GuardDeck) - Look * 3 +
                                     Right * (Hit.BuildingShake() * Layout.Width / 256);
            GuardPoses.Add(T.TowerState.GuardSerial, FGuardPose{Platform, H / 124.f});
        }
        FSniperPose SniperPose;
        if (SiteArt == FSniperPose::TowerPath)
        {
            SniperPose = FSniperPose::Sample(G.TowerCues, I, T, NowMs);
            const auto& Gunner = Art.FindChecked(FSniperPose::GunnerKey);
            auto& Layer = Alpha >= 1 ? Planes[Gunner.Page] : Echo[Gunner.Page];
            const FVector Peak = Foot + Up * (H * FootRatio) + Right * (Hit.BuildingShake() * Layout.Width / 256);
            FTowerPaint{Accents, Sparks, Right, Up, bReducedFX}.Sniper(
                SniperPose, Layer, Gunner, Peak, Look, H, T.Side != 0, Hue);
        }
        const FVector2D Offset(Hit.BuildingShake() * Layout.Width / 256, H * (FootRatio - 1));
        FVector Head;
        float BuiltFraction = 1.f;
        const float Progress = Building ? G.SiteBuildProgress(T, Fraction) : 1.f;
        if (Audible && T.Site == ESite::Tower)
            UnitAudio.SubmitTower(T, SincePlacement, Progress, (ProjectAt(Foot) - FVector2D(0, FieldY.X)) / AudioArea,
                                  BuildTicks > 0 && !Building ? Age : -1.f, UpgradeAge);
        else if (Audible && T.TemporaryCamp() && !T.CastleCamp())
            UnitAudio.SubmitCamp(T, I, SincePlacement, Progress, (ProjectAt(Foot) - FVector2D(0, FieldY.X)) / AudioArea,
                                 BuildTicks > 0 && !Building ? Age : -1.f);
        else if (Audible && T.Site == ESite::Mine)
            UnitAudio.SubmitMine(T, I, SincePlacement, UpgradeAge, (ProjectAt(Foot) - FVector2D(0, FieldY.X)) / AudioArea);
        if (Building)
        {
            const auto Base = Foot + Right * Offset.X + Up * Offset.Y;
            Head = Base + Up * H;
            auto& Layer = Alpha >= 1 ? Planes[Rect.Page] : Echo[Rect.Page];
            const auto& Smoke = Art.FindChecked(TEXT("buildings/fx/smoke"));
            const auto Tint = FMath::Lerp(Hue, FLinearColor(1.f, .22f, .12f, Alpha), 2.f * Hit.Flash());
            Visual.Facade = FTowerPaint{Accents, Sparks, Right, Up, bReducedFX}.Construction(
                Layer, Rect, Echo[Smoke.Page], Smoke, Base, Look, H, Layout.Width, T.Side != 0, Tint,
                Progress, SincePlacement);
            BuiltFraction = 1.f - (Rect.Size.Y - Visual.Facade.Size.Y) / ((Rect.Size.Y - 1) * FootRatio);
        }
        else
            Head = Cast(Foot, W, H, Rect, Hue, T.Side != 0, Offset, -1.e6, Flash, /*Building=*/true, 0, GateId, GateTime);
        // Keep labels and health bars stationary during the short scale bounce.
        const float BaseHeight = AbbeyLayout(T, ColumnStep, Rect.BuildingBodyFraction, Grow, Portal).Canvas;
        Buildings.Add({{Foot, Foot + Up * (BaseHeight * FootRatio), I, Hit.Pending}, BuiltFraction});
        if (Portal && !Building && Alpha > 0)
        {
            const int32 Id = GateId;
            const int32 Cd = G.TowerStats[T.Tower].Trait.Ticks(2);
            const float Remaining = FMath::Clamp((T.TowerState.ReadyAt[0]-G.Tick-AlphaStep)/Cd, 0.f, 1.f);
            float Burst = 0;
            for (const auto& Cue : G.TowerCues)
                if (Cue.From == I && Cue.TowerId == Id && Cue.Side == T.Side && NowMs >= Cue.StartMs)
                    Burst = FMath::Max(Burst, 1.f-(NowMs-Cue.StartMs)/480.f);
            const double Unit = H / 256.;
            FPortalPaint{Accents, Sparks, Right*(T.Side ? -Unit : Unit), Up*Unit, bReducedFX}.Gate(
                Head-Look*3, Id, GateTime, Alpha, Remaining, Burst);
        }
        else if (T.Site == ESite::Tower && T.Level == 4 && !T.Garrisoned() && !T.Ship())
        {
            // Attach to the actual plate, including its hit shake and upgrade bounce.
            const int32 Id = G.Towers[T.Tower]->GetIntegerField(TEXT("id"));
            const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.22f, .52f, UpgradeAge);
            float Power = 0.f;
            if (Id == 242)
            {
                const auto LaserPhase = G.LaserPhase(I);
                if (LaserPhase == ETowerPhase::Charging) Power = G.LaserProgress(I, AlphaStep);
                if (LaserPhase == ETowerPhase::Firing) Power = 1.f;
            }
            const double Pixel = H / 256.;
            FTowerPaint{Accents, Sparks, Right * (T.Side ? -Pixel : Pixel), Up * Pixel, bReducedFX}.Ambient(
                Id, Head - Look * 2, I, Time, Alpha * Fade, SniperPose, Power);
        }
        if (!Building)
        {
            if (T.Site == ESite::Camp)
            {
                if (const int32* AgeMs = CampArrivals.Find(I))
                    OpenGate(I, G.Cards[T.Card].Id, T.Level >= 2, T.Side != 0, *AgeMs, Head, H, Rect, Hue);
            }
            if (T.Site == ESite::Mine)
            {
                // Let the existing upgrade burst play alone. Ease the glints back in during its tail.
                const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.87f, FTileVisual::MineUpgradeDuration, UpgradeAge);
                if (T.HP > 0 && Fade > 0)
                    DrawGoldOreLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2,
                                     I, Time, Alpha * Fade * FMath::SmoothStep(.36f,.65f,Age), bReducedFX);
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1003 && T.HP > 0)
            {
                const int32* Arrival = CampArrivals.Find(I);
                DrawArcheryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, Time, I,
                                 Alpha, Arrival ? *Arrival : INDEX_NONE, bReducedFX, T.Level >= 2);
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1005)
            {
                // Let the construction and upgrade flashes clear before relighting the furnace.
                const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.2f, .52f, UpgradeAge);
                const int32* Arrival = CampArrivals.Find(I);
                if (T.HP > 0)
                    DrawFoundryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2, I,
                                     Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age),
                                     Arrival ? *Arrival : INDEX_NONE, bReducedFX);
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1006 && T.HP > 0)
            {
                if (const int32* Arrival = CampArrivals.Find(I))
                    DrawCavalryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, Alpha, *Arrival, bReducedFX, T.Level >= 2);
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1007 && T.Level >= 2 && T.HP > 0)
            {
                const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.22f, .56f, UpgradeAge);
                const int32* Arrival = CampArrivals.Find(I);
                DrawObservatoryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, I, Time, Alpha * Fade,
                                     Arrival ? *Arrival : INDEX_NONE, bReducedFX);
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1004)
            {
                // Fade in the book and belfry after the upgrade flash.
                const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.20f, .55f, UpgradeAge);
                if (T.HP > 0)
                    DrawSanctumLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2,
                                      I, Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age), bReducedFX);
            }
            else if (T.Site == ESite::Camp && (G.Cards[T.Card].Id == 2001 || G.Cards[T.Card].Id == 2002 ||
                                              G.Cards[T.Card].Id == 2003 || G.Cards[T.Card].Id == 2014))
            {
                if (T.HP > 0)
                {
                    const auto& Smoke = Art.FindChecked(TEXT("buildings/fx/smoke"));
                    const int32* Arrival = CampArrivals.Find(I);
                    if (Arrival && FGraveExit::Supports(G.Cards[T.Card].Id))
                        Graves.Add(I, FGraveExit::At(Head, Up, H, T.Side != 0, G.Cards[T.Card].Id, T.Level >= 2));
                    const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.20f, .52f, UpgradeAge);
                    const auto Draw = G.Cards[T.Card].Id == 2014 ? DrawCaptainLight :
                                      G.Cards[T.Card].Id == 2003 ? DrawGraveyardLight :
                                      G.Cards[T.Card].Id == 2002 ? DrawOssuaryMist : DrawCryptLight;
                    Draw(Sparks, Echo[Smoke.Page], Smoke, Head - Look * 1.5, Up, H, T.Side != 0,
                         T.Level >= 2, I, Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age),
                         Arrival ? *Arrival : INDEX_NONE, bReducedFX);
                }
            }
            else if (T.Site == ESite::Camp && (G.Cards[T.Card].Id == 2004 || G.Cards[T.Card].Id == 2006 ||
                                              G.Cards[T.Card].Id == 2007 || G.Cards[T.Card].Id == 2010))
            {
                if (T.HP > 0)
                {
                    const int32* Arrival = CampArrivals.Find(I);
                    const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.20f, .52f, UpgradeAge);
                    if (Arrival && G.Cards[T.Card].Id == 2010)
                        Wells.Add(I, FPagodaExit::At(Head, Up, H, T.Side != 0, T.Level >= 2));
                    const auto Draw = G.Cards[T.Card].Id == 2006 ? DrawGrimoireLight :
                                      G.Cards[T.Card].Id == 2007 ? DrawNighthallLight :
                                      G.Cards[T.Card].Id == 2010 ? DrawPagodaLight : DrawRoostLight;
                    Draw(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2,
                         I, Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age),
                         Arrival ? *Arrival : INDEX_NONE, bReducedFX);
                }
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 2011 && T.HP > 0)
            {
                DrawReaperLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, I, Time,
                                Alpha * FMath::SmoothStep(.25f, .48f, Age), bReducedFX);
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 2012)
            {
                const int32* Arrival = CampArrivals.Find(I);
                DrawArbiterLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, I, Time,
                                 Alpha * FMath::SmoothStep(.25f, .48f, Age), Arrival ? *Arrival : INDEX_NONE, bReducedFX);
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 2013 && T.HP > 0)
            {
                const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.2f, .52f, UpgradeAge);
                const int32* Arrival = CampArrivals.Find(I);
                DrawTamerHouse(Accents, Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2, I,
                               Time, Alpha * Fade * FMath::SmoothStep(.25f,.48f,Age), bReducedFX, Arrival ? *Arrival : INDEX_NONE);
                if (Arrival)
                {
                    TamerExits.Add(I,FTamerExit::At(Head, Up, H, T.Side != 0, T.Level >= 2));
                    auto& Layer = Hue.A >= 1 ? Planes[Rect.Page] : Echo[Rect.Page];
                    DrawTamerExit(Layer, Accents, Sparks, Shadow, Rect, Head, Up, Look, H, T.Side != 0,
                                  T.Level >= 2, Hue, *Arrival, bReducedFX);
                }
            }
            else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 2005)
            {
                if (T.HP > 0)
                {
                    const int32* Arrival = CampArrivals.Find(I);
                    const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.20f, .52f, UpgradeAge);
                    DrawManorLight(Sparks, Accents, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2,
                                   I, Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age),
                                   Arrival ? *Arrival : INDEX_NONE, bReducedFX);
                }
            }
            else if (SiteArt == Barracks || SiteArt == HeavyBarracks)
                DrawBarracksLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, I, Time, Alpha, bReducedFX);
            else if (T.Site == ESite::Castle && SiteArt == TEXT("buildings/abbey/citadel"))
            {
                // The red portal and sockets follow the skull, including hit shake and bounce.
                const FVector X = Right * ((T.Side ? -H : H) / 256.f), Y = Up * (H / 256.f);
                const FVector CitadelAxis = Head - Look * 2 - X * 9;
                const float Pulse = .5f + .5f * FMath::Sin(Time * 3.1f + I);
                const FLinearColor Crimson(1, .022f, .013f, Alpha * (.18f + .18f * Pulse));
                Sparks.Disc(CitadelAxis - X * 4 - Y * 206, X * 23, Y * 25, Crimson, FLinearColor::Transparent, 12);
                for (int32 Sign : {-1, 1})
                    Sparks.Disc(CitadelAxis - Y * 146 + X * (Sign * 16), X * 9, Y * 5, Crimson, FLinearColor::Transparent, 8);
            }
            else if (T.Site != ESite::Tower)
                DrawBuildingLight(Sparks, Foot, H, Time, Alpha);
        }
        if (Hit.AgeMs < 650 && T.HP > 0)
        {
            const auto* Source = Hit.Event->Melee ? March.Find(Hit.Event->Source) : nullptr;
            const auto* Wall = Source && Source->Melee.StrikeTick == Hit.Event->Tick &&
                Source->Melee.Target == INDEX_NONE ? &Source->Melee.Wall : nullptr;
            FVector2D ConstructionHit;
            if (Building)
            {
                const double Height = H * FootRatio * BuiltFraction;
                ConstructionHit = Wall ? FVector2D(Wall->X, FMath::Min(Wall->Y, Height * .85)) :
                                         FVector2D(0, Height * .49);
                Wall = &ConstructionHit;
            }
            DrawBuildingHit(Echo, Art.FindChecked(TEXT("buildings/fx/debris")), Art.FindChecked(TEXT("buildings/fx/smoke")),
                            Foot - Look * 4, Up, W / 256, Hit, Alpha, Wall);
            if (Wall && Hit.AgeMs < FHitVisual::DurationMs && !IsGhostTamerAttack(*Hit.Event))
            {
                const FVector HitPoint = Foot + Right * Wall->X + Up * Wall->Y - Look * 6;
                const float WallDir = Wall->X < 0 ? 1.f : -1.f;
                DrawImpact(Echo[HitSheet.Page], Accents, HitSheet, HitPoint, Up, Hit, WallDir, .8f);
            }
        }
        if (AngelColumn)
        {
            const auto& Atlas = Art.FindChecked(TEXT("buildings/angel_cloud/upgrade_column"));
            DrawAngelColumn(Echo[Atlas.Page], Atlas, Time, Head, Up, Look, W, T.Side != 0, Alpha);
            const int32* Arrival = CampArrivals.Find(I);
            DrawSeraphLight(Sparks, Head - Look * 2.5, Up, H, T.Side != 0, I, Time, Alpha, UpgradeAge,
                            Arrival ? *Arrival : INDEX_NONE, bReducedFX);
        }
        else if (Impact)
        {
            // Lift the wave above neighboring terraces along the view rays. Its projected hex stays fixed.
            double Floor = P.Z;
            for (int32 Neighbor : T.Adjacent)
                Floor = FMath::Max(Floor, Centers[Neighbor].Z);
            const double Scale = Clearance(P, Floor + 1.);
            DrawUpgradeWave(Art, Echo, Upgrade, P + (Eye - P) * (1. - Scale),
                            (SquareGrid ? Corner(1)-Corner(0) : Corner(1)-Corner(5)) * (FaceRadius * Scale),
                            (SquareGrid ? Corner(0)-Corner(3) : Corner(0)*2) * (FaceRadius * Scale));
            DrawUpgradeLight(Art, Echo, I, UpgradeAge, Upgrade, Head, Up, Look, W, H, Alpha);
        }
        else if (T.Site == ESite::Mine && UpgradeAge >= 0)
        {
            const auto& Ring = Art.FindChecked(TEXT("buildings/fx/spawn_ring"));
            DrawMineUpgrade(Sparks, Shadow, Echo[Ring.Page], Ring, UpgradeAge, P, Head, Eye, Up, Look, W, Alpha, T.Side != 0);
        }
    }
    const FGargoylePaint Gargoyles{Accents, Sparks, Right, Up, NowMs};
    const FGhostPaint Spirits{Accents, Sparks, Right, Up, NowMs, bReducedFX};
    const FAngelPaint Angels{Accents, Sparks, Echo, Art, Right, Up, Look, NowMs};
    for (const auto& F : G.HolyFields)
        Angels.Field(Centers[F.Cell] + FVector(0, 0, 2), NowMs - F.Start * BattleTime::Ms, F.End * BattleTime::Ms - NowMs,
                     G.RevisedSkillAreas() ? StepX() * float(G.SkillRadius(TEXT("3043"))) : 52.f);
    auto RevivePoint = [&](int32 Cell, int32 Side)
    {
        return Centers[Cell] + FVector(-6, Side ? 27 : -27, 3);
    };
    for (const auto& L : G.Revivals)
        Angels.Revive(RevivePoint(L.Cell, L.Side), NowMs - L.Tick * BattleTime::Ms);
    const FBlizzardPaint BlizzardPaint{Accents, Sparks, Right, Up, bReducedFX};
    const FMagePaint Magic{Accents, Sparks, Echo, Art.FindChecked(TEXT("battleunits/archmage_v2/effect/meteor")),
        Art.FindChecked(TEXT("textures/mage_fx/teleport_vortex")), Art.FindChecked(TEXT("textures/mage_fx/arcane_aura_ring_source")),
        Right, Up, bReducedFX};
    const auto* DarkAura = Art.Find(FDeathKnightPaint::AuraPath);
    const auto* KnightMist = Art.Find(FDeathKnightPaint::MistPath);
    const auto* FearSkull = Art.Find(FDeathKnightPaint::SkullPath);
    int32 Bursts = 0;
    const float UnitFactor = UnitPercent / 100.f;
    auto GateCenter = [&](const FTeleport& Event, bool AtHome)
    {
        return Centers[AtHome ? Event.GateHome : Event.Gate] + Up * (AtHome ? 75 : 34);
    };
    auto GateDepth = [&](FVector At, int32 Cell)
    {
        // Include the outer dust, not just the core, when clearing the terrace below.
        return Clearance(At - Up * 230, Centers[Cell].Z + 6);
    };
    // The tower uses the same entry trajectory as a home gate, with no exit or landing.
    auto PullIntoGate = [&](const FAtlasRect& Rect, FVector From, FVector Mouth, FVector2D Dimensions,
                            float Size, bool Flip, int32 Serial, int32 GateAge, bool White, double Floor)
    {
        const FLinearColor Light = White ? FLinearColor(.64f, .86f, 1) : FLinearColor(.42f, .47f, 1);
        const float T = FMath::Clamp(GateAge / 350.f, 0.f, 1.f);
        const FVector Radial = From - Mouth;
        const FVector Tangent = Up * Radial.Dot(Right) - Right * Radial.Dot(Up);
        auto Path = [&](float F)
        {
            const float Angle = (White ? -1.42f : 1.42f) * F * F;
            const float Distance = 1.f - F * (.57f + .43f * F);
            return Mouth + (Radial * FMath::Cos(Angle) + Tangent * FMath::Sin(Angle)) * Distance +
                Up * (12 * FMath::Sin(PI * F));
        };
        const FVector Ghost = Path(T);
        const float Body = 1 - FMath::SmoothStep(.49f, 1.f, T);
        const double K = Clearance(Ghost - Up * (Dimensions.Y * .5 * Body), Floor + 10);
        const FLinearColor Tint = FMath::Lerp(FLinearColor::White, White ? Light :
            FLinearColor(.075f, .10f, .16f), T).CopyWithNewOpacity(1 - T * T * T);
        Stamp(Echo[Rect.Page], Rect, Ghost + (Eye - Ghost) * (1 - K) - Look * 3, Up,
              Dimensions * (K * Body), 0.f, Tint, Flip);
        for (int32 J = 0; J < (bReducedFX ? 3 : 7); ++J)
        {
            const float F = T - J * .028f;
            if (F <= 0) break;
            const FVector Particle = Path(F);
            const FVector Tail = Particle - Path(F * .86f);
            const FVector Across = (Up * Tail.Dot(Right) - Right * Tail.Dot(Up)).GetSafeNormal();
            const FVector At = Particle + Across * (FMath::Sin(J * 2.4f + Serial) * Body * Size * 12);
            Sparks.Disc(At - Tail * .5, Tail * .55, Across * (.9 * Size),
                        Light.CopyWithNewOpacity(.52f * FMath::Sin(PI * T)), FLinearColor::Transparent, 8);
        }
    };
    // Each cavalry family and form has its own resting crop and hoof alignment.
    const FArtRegion* CavalryIdle[2][2] = {};
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        auto& U = G.Army[I];
        if (U.HP <= 0)
            continue;
        const auto& Card = G.Cards[U.Card].Spec(UseGMArt ? U.Form : EUnitForm::Base);
        auto& Cell = G.Tiles[U.Cell];
        const auto& Pose = March[I];
        // Hovering along camera-up leaves the wings coplanar with the opposite front rank.
        // Separate their depth passes without changing slots, reach or the simulated foot.
        const auto* Platform = U.OnTower() ? GuardPoses.Find(U.Serial) : nullptr;
        auto P = Platform ? Platform->Foot : Pose.Foot(Centers, U, AlphaStep, Card.Flying) - Look * (Card.Angel.Enabled() ? .7 : 0.);
        const auto* Gate = U.TeleportedAt < 0 ? nullptr : G.Teleports.FindByPredicate([&](const FTeleport& Event)
            { return Event.Gate >= 0 && Event.Target == U.Serial && Event.Tick == U.TeleportedAt; });
        // A small deterministic stagger lets a group funnel in instead of blinking out at once.
        const int32 GateAge = Gate ? HomeGate::SoldierAge(NowMs - Gate->Tick * BattleTime::Ms, U.Serial) : INDEX_NONE;
        const float Jump = Gate ? FMath::Clamp(float(GateAge - HomeGate::JumpStart) / HomeGate::FlightMs, 0.f, 1.f) : 1.f;
        const bool Jumping = Jump > 0 && Jump < 1;
        const FVector GroundFoot = P;
        const int32 SplitAge = U.Oni.SplitAt < 0 ? INDEX_NONE : NowMs - U.Oni.SplitAt * BattleTime::Ms;
        const bool Splitting = SplitAge >= 0 && SplitAge < 540;
        float TwinSide = 1.f;
        if (Splitting && U.Oni.Clone())
        {
            // Place appends both clones after their caster. Fan out from the rendered body,
            // then settle on the reserved feet without changing the logical cells.
            if (const auto* Parent = Pictures.Find(U.Oni.Owner); Parent && Parent->LastTick == G.Tick)
            {
                TwinSide = P.Y < Parent->Foot.Y ? -1.f : 1.f;
                const float T = SplitAge / 540.f;
                const auto Fan = (Right * (TwinSide * 22.) + Up * 6) * (FMath::Sin(PI * T) * Pose.Size() * UnitFactor);
                P = FMath::Lerp(Parent->Foot, P, FMath::SmoothStep(0.f, .6f, T)) + Fan;
            }
        }
        const auto* Motion = G.Cards[U.Card].Motion(U.Side, U.Form);
        const auto Hit = UnitHits.FindRef(U.Serial);
        const bool Frozen = U.Frost.Disabled(G.Tick);
        // A hit pause must not rewind a new stride into the action that just finished.
        const int32 Hold = Frozen ? 0 : Pose.Moving() ? FMath::Min(Hit.HoldMs(), SubMs) : Hit.HoldMs();
        const int32 AgeMs = U.Bomber.BlastAt != INDEX_NONE
            ? FMath::Clamp(Card.ImpactMs + NowMs - U.Bomber.BlastAt * BattleTime::Ms, 0, FMath::Max(0, Card.ImpactMs - 1))
            : VisualAttackMs(Card, Motion, U.Form,
                FMath::Max(0, FMath::RoundToInt((U.AttackAge + (Frozen ? BattleTime::Seconds : Fraction)) * 1000) - Hold));
        const int32 SpawnAge = Pose.CampEdge ? NowMs - U.AI.Born * BattleTime::Ms : Pose.SpawnAgeMs(NowMs);
        const auto* Exit = Pose.CampEdge && FRiderExit::Mounted(Card.Id) ? RiderGates.Find(Pose.From) : nullptr;
        const auto* Grave = Pose.CampEdge && FGraveExit::Supports(Card.Id) ? Graves.Find(Pose.From) : nullptr;
        const bool FromDock = Card.Id == 2014 && U.Home != INDEX_NONE && SpawnAge >= 0 && SpawnAge < FCampGate::CueMs &&
                              !Platform && !Jumping && Pose.BlinkTick == INDEX_NONE;
        const auto* Door = FromDock ? Doors.Find(U.Home) :
                           Pose.CampEdge && FCampGate::Supports(Card.Id) ? Doors.Find(Pose.From) : nullptr;
        const auto* Well = Pose.CampEdge && Card.Id == 2010 ? Wells.Find(Pose.From) : nullptr;
        const auto* Tamer = Card.Id == 2013 && SpawnAge >= 0 && SpawnAge < TamerArrivalMs &&
            !Platform && !Jumping && Pose.BlinkTick == INDEX_NONE
            ? TamerExits.Find(U.Home) : nullptr;
        const bool Leaping = Jumping && !Card.Flying && !Frozen;
        const float Phase = Leaping ? .06f + .53f * Jump :
            Pose.RunPhase(FMath::Max(0.f, AlphaStep - float(Hold) / BattleTime::Ms));
        const bool Walking = Leaping || Pose.Moving();
        const int32 ClockMs = U.MotionMs(G.Tick, SubMs) - Hold;
        auto Frame = Card.Sample(U, Walking, Phase, ClockMs, AgeMs);
        const float Stone = Gargoyles.Ground(U);
        if (U.Petrified(G.Tick))
            Frame = {0, 0, false};
        // Hold the recovered sword pose only in place of idle. No second hit, movement lock or cast interruption.
        if (Frame.Track == 0 && !Pose.Moving() && Pose.Angel.Ready(ClockMs))
            Frame = {2, Card.Frames[2].Num() - 1, false};
        const bool Strike = Motion ? Motion->Attacking(AgeMs) : Frame.Strike;
        const bool Flip = Strike ? Pose.AttackMirrored : Pose.Mirrored;
        const float Direction = Flip ? -1.f : 1.f;
        // Tables already open during hot reload may still have the previous atlas.
        const auto* Statue = U.Petrified(G.Tick) ? Art.Find(Card.FrameKey(0, 0) + TEXT("_stone")) : nullptr;
        const auto& Rect = Statue ? *Statue : Art.FindChecked(Motion ? Motion->Sample(Walking, AgeMs,
            Walking ? int32(Phase * Motion->Ends[1].Last()) : ClockMs).Key : Card.FrameKey(Frame.Track, Frame.Index));
        const auto Summon = FPagodaSummon::Sample(Well ? SpawnAge : INDEX_NONE);
        const float Rise = Grave ? Grave->Rise(SpawnAge) : Summon.Rise;
        float Projection = 1.f;
        const float BodyScale = Pose.Size() * UnitFactor * (Platform ? Platform->Scale : 1.f);
        const bool Departing = Exit || Grave || Door || Well || Tamer;
        float DepartureScale = BodyScale;
        int32 RingAge = SpawnAge;
        FVector Landing = Pose.SpawnPoint;
        float GroundFade = Platform ? 0.f : 1.f;
        if (Tamer)
        {
            // Blend right into the current march pose. The camp never reserves
            // a cell or delays the AI to play the effect.
            const float Step = Tamer->Step(SpawnAge), Travel = Tamer->Travel(SpawnAge);
            P = Tamer->Foot(P, SpawnAge);
            GroundFade = Step;
            DepartureScale = FMath::Lerp(FMath::Min(BodyScale, Tamer->Pixel * 1.08f),BodyScale,
                                          .62f * Step + .38f * Travel);
            const double Front = (Tamer->Sill - Eye).Dot(Look) - 11;
            const double Depth = FMath::Max(1.,(P-Eye).Dot(Look));
            Projection = FMath::Lerp(float(FMath::Clamp(Front/Depth,.1,1.)),1.f,Travel);
            P = Eye + (P-Eye)*Projection;
        }
        else if (Departing)
        {
            FVector Sill;
            // A direct spawn has no reserved leg or To cell. Follow the live foot as it moves away.
            const float Progress = FromDock ? Door->JoinMarch(SpawnAge) : Pose.LegProgress(AlphaStep);
            const FVector Destination = FromDock ? P : Centers[Pose.To] + FMarchPose::StandingOffset(U.Side, Pose.Destination);
            if (Well)
            {
                Sill = Well->Surface;
                Landing = Well->Threshold;
                P = Well->Foot(Up, Destination, Progress, Summon.Descent);
                DepartureScale *= FMath::Lerp(.66f, 1.f, Summon.Descent);
                GroundFade = FMath::SmoothStep(.55f, 1.f, Summon.Descent);
                RingAge = SpawnAge - FPagodaSummon::LandMs;
            }
            else if (Door)
            {
                Sill = Door->Sill;
                Landing = Door->Threshold;
                P = Door->Foot(Up, Destination, Progress, SpawnAge);
                DepartureScale = Door->Scale(BodyScale, SpawnAge);
                GroundFade = Door->Ground(SpawnAge);
                RingAge = Door->WaveAge(SpawnAge);
            }
            else if (Grave)
            {
                Sill = Grave->Mouth;
                Landing = Grave->Threshold;
                P = Grave->Foot(Destination, Progress, SpawnAge);
                DepartureScale = Grave->Scale(BodyScale, SpawnAge);
                GroundFade = Grave->Ground(SpawnAge);
                RingAge = Grave->WaveAge(SpawnAge);
            }
            else
            {
                Sill = Exit->Sill;
                Landing = Exit->Contact();
                P = Exit->Foot(Up, Destination, Progress, SpawnAge);
                DepartureScale = Exit->Scale(BodyScale, SpawnAge);
                GroundFade = FMath::SmoothStep(140.f, float(FRiderExit::ContactMs), float(SpawnAge));
                RingAge = FRiderExit::WaveAge(SpawnAge);
            }
            // Keep the recruit in front of its own wall until it has crossed
            // the facade. This changes depth only, never progress on the leg.
            const double Depth = FMath::Max(1., (P - Eye).Dot(Look));
            const double Front = (Sill - Eye).Dot(Look) - 6;
            const float Release = FromDock ? Progress : FMath::SmoothStep(.72f, 1.f, Progress);
            Projection = FMath::Lerp(float(FMath::Clamp(Front / Depth, .1, 1.)), 1.f,
                                     Release);
            P = Eye + (P - Eye) * Projection;
        }
        const float Pivot = Card.Id == 2007 ? 52.f : 38.f;
        if (Jumping)
        {
            // Arc from the shared sphere to this soldier's live formation foot.
            const FVector Start = GateCenter(*Gate, true);
            const float Grow = FMath::SmoothStep(0.f, .47f, Jump);
            const float Height = 4 * Jump * (1 - Jump) * (Card.Flying ? 35.f : 52.f);
            const FVector Chest = P + Up * (Pivot * BodyScale * Rect.EffectScale);
            DepartureScale *= .09f + .91f * Grow;
            P = FMath::Lerp(Start, Chest, Jump) + Up * (Height - Pivot * DepartureScale * Rect.EffectScale);
            // Keep the masked sprite in front of the sphere until it clears the rim.
            const double Front = (Start - Eye).Dot(Look) * GateDepth(Start, Gate->GateHome) - 12;
            const double Depth = FMath::Max(1., (P - Eye).Dot(Look));
            Projection = FMath::Lerp(float(FMath::Clamp(Front / Depth, .1, 1.)), 1.f, FMath::SmoothStep(.67f, 1.f, Jump));
            P = Eye + (P - Eye) * Projection;
        }
        const float ArtScale = DepartureScale * Projection;
        const float Size = ArtScale * Rect.EffectScale;
        const bool FromCamp = G.Tiles.IsValidIndex(U.Home) && G.Tiles[U.Home].Site == ESite::Camp;
        const bool ShowSpawnRing = !Tamer && !Platform && !U.Raised() && RingAge >= 0 &&
            RingAge < FMarchPose::SpawnDurationMs && (FromCamp || U.HandStars >= 0);
        if (ShowSpawnRing)
        {
            const FVector CampOrigin = FromCamp ? Centers[U.Home] + FVector(-32, 0, 1) + Up * 20 - Look * 3
                                          : Pose.SpawnPoint + Up * 16;
            // The card lands with the ring. Do not wait for the body to finish its reveal.
            if (Audible && !FromCamp)
                UnitAudio.SubmitDeploy(U, RingAge, (ProjectAt(CampOrigin) - FVector2D(0, FieldY.X)) / AudioArea);
            const float SpawnScale = FMath::Clamp(Departing ? BodyScale * Rect.EffectScale : Size, .7f, 1.12f);
            TOptional<FLinearColor> Soul;
            if (Door)
                Soul = CampGateColor(Card.Id, U.Form == EUnitForm::Advanced);
            else if (Grave)
                Soul = Grave->Tint();
            else if (G.Cards[U.Card].Id == 2003)
                Soul = GraveyardTint(U.Form == EUnitForm::Advanced);
            else if (G.Cards[U.Card].Id == 2005)
                Soul = ManorTint(U.Form == EUnitForm::Advanced);
            else if (FromCamp && G.Cards[U.Card].Id == 2006)
                Soul = GrimoireTint(U.Form == EUnitForm::Advanced);
            else if (FromCamp && Card.Id == 2012)
                Soul = ArbiterTint();
            else if (Exit && Exit->Nighthall)
            {
                Soul = NighthallTint(U.Form == EUnitForm::Advanced);
                DrawNighthallImpact(Sparks, Landing, Up, SpawnScale, Soul.GetValue(), RingAge, bReducedFX);
            }
            else if (Well)
                Soul = PagodaTint(U.Form == EUnitForm::Advanced);
            const int32 RingClock = Well ? RingAge * FMarchPose::SpawnDurationMs /
                (FPagodaSummon::DurationMs - FPagodaSummon::LandMs) : RingAge;
            DrawCampSpawn(Sparks, Echo, Art.FindChecked(TEXT("buildings/fx/spawn_ring")), CampOrigin,
                          Landing, Up, U.Side, RingClock, SpawnScale, bReducedFX, Soul);
        }
        if (Audible)
        {
            const int32 BornAgeMs = NowMs - U.AI.Born * BattleTime::Ms;
            const int32 CampCell = G.Tiles.IsValidIndex(U.Home) ? U.Home
                                 : G.Tiles.IsValidIndex(U.SpawnCamp) ? U.SpawnCamp : INDEX_NONE;
            const FVector CampPoint = CampCell >= 0 ? Centers[CampCell] + FVector(-32, 0, 1) + Up * 20 - Look * 3
                                                    : P + Up * 16;
            UnitAudio.SubmitCampSpawn(U, BornAgeMs, (ProjectAt(CampPoint) - FVector2D(0, FieldY.X)) / AudioArea);
            UnitAudio.SubmitDeployVoice(Card, U, BornAgeMs,
                                        (ProjectAt(P + Up * 16) - FVector2D(0, FieldY.X)) / AudioArea);
        }
        const float PixelScale = ArtScale / Rect.Density;
        float W = Rect.Size.X * PixelScale, H = Rect.Size.Y * PixelScale;
        auto Offset = Rect.Offset.Get(Card.Origin(Frame.Track));
        if (Frame.Track == 1 && !Card.Flying && !Motion)
            if (const auto* Heights = RunHeights.Find(Card.Dir))
                Offset.Y += Heights->Offset(Phase, Frame.Index, Card.Frames[1]);
        // Low-angle views can hide feet and wide attack frames behind the next terrace.
        // Cast moves the plane along the view ray without changing its projected position.
        double Floor = Centers[U.Cell].Z + 2;
        for (int32 N : Cell.Adjacent)
            Floor = FMath::Max(Floor, Centers[N].Z + 2);
        if (U.Next >= 0)
            for (int32 N : G.Tiles[U.Next].Adjacent)
                Floor = FMath::Max(Floor, Centers[N].Z + 2);
        float Away = U.Side ? 1.f : -1.f;
        if (Hit.Event)
        {
            const auto* Source = Pictures.Find(Hit.Event->Source);
            const double From = Source ? Source->Foot.Y :
                Centers.IsValidIndex(Hit.Event->From) ? Centers[Hit.Event->From].Y : P.Y;
            if (!FMath::IsNearlyEqual(From, P.Y))
                Away = From < P.Y ? 1.f : -1.f;
        }
        const float Airborne = Card.Flying && !Platform ? (1.f - Pose.Angel.GroundFraction(ClockMs)) * (1 - Stone) : 0.f;
        const float Lift = LiftOf(U, Card.Flying) * Airborne * (Door ? Door->Flight(SpawnAge) : 1.f);
        const float BodyHeight = Pivot * Size + Lift;
        // Damage can still flash during the fuse, but must not shift the last
        // living frame sideways relative to the explosion that follows it.
        const float Recoil = Frozen || U.Petrified(G.Tick) || U.Bomber.BlastAt != INDEX_NONE ? 0.f : Away * Hit.Recoil();
        const FVector2D Center(Direction * Offset.X * ArtScale + Recoil * Size,
            FMath::Lerp(float((Pivot + Offset.Y) * ArtScale), H * .5f, Stone) + Lift);
        const auto Auras = G.Auras(U);
        if (Auras.MagicAttack > 0 || Auras.Defense > 0 || Auras.Gravity > 0)
        {
            // Follow the rendered foot, including airborne units and tower guards. The ring
            // lies parallel to the tile, while the crystals and shields face the camera.
            const auto Anchor = P + Up * Lift;
            const double K = Clearance(Anchor, Floor + 2);
            const double Scale = Size * K;
            const auto Depth = FVector::ForwardVector * (Scale / FMath::Max(.35, Up.X));
            FTowerPaint{Accents, Sparks, Right * Scale, Up * Scale, bReducedFX}.UnitAuras(
                Anchor + (Eye - Anchor) * (1 - K), Depth, Auras, U.Serial, NowMs);
        }
        const auto& Debuffs = U.TowerDebuffs;
        const bool MortarBurn = U.SpellBurns.ContainsByPredicate([](const FSpellBurn& B) { return B.Owner.Card == INDEX_NONE; });
        if (MortarBurn || Debuffs.Frog(G.Tick) || Debuffs.Rooted(G.Tick) ||
            Debuffs.Slow(G.Tick) < 1.f || Debuffs.Aged(G.Tick) || Debuffs.SealFxUntil > G.Tick)
        {
            const double K = Clearance(P, Floor + 2);
            const auto Foot = P + (Eye - P) * (1 - K) - Look * 5 + Up * (Lift * K);
            const FTowerPaint FX{Accents, Sparks, Right * (Size * K), Up * (Size * K), bReducedFX};
            FX.Conditions(Foot, U, G.Tick, NowMs, MortarBurn);
            if (Debuffs.Frog(G.Tick))
            {
                // Keep the unit's identity and picking region. Its temporary body is drawn above.
                const auto Top = P + Up * (Lift + 26 * Size);
                const FVector2f FrogSize(38 * Size, 24 * Size);
                DrawShadow(P + PadOffset, FrogSize, Airborne);
                Units.Add({{P, P + Up * (Center.Y + H * .5f) + Right * Center.X, I, Hit.Pending},
                           &Rect, PixelScale, Flip, Top, FrogSize});
                Pictures.Add(U.Serial, FUnitPicture{Rect, P, Center, Floor, Lift + 12 * Size, Size, PixelScale, Flip, G.Tick});
                continue;
            }
        }
        if (Auras.Blood > 0)
        {
            const bool Source = Card.Vampire.GivesAura(U.Stars(G.Cards[U.Card]));
            const auto& Ring = Art.FindChecked(TEXT("battleunits/vampire/effect/aura/aura"));
            const int32 Index = (FMath::Max(NowMs, 0) / 100 + U.Serial) % 16;
            const float Width = Source ? 84.f : 72.f;
            // Lay the ring on the ground so its lower arc cannot sink through the terrace.
            const auto Tile = Ring.Part(Index % 4 * 128, (Index / 4 + (Source ? 0 : 4)) * 56, 128, 56);
            const FVector Depth = FVector::ForwardVector * (Width * Size * .4375f / FMath::Max(.35, Up.X));
            Echo[Ring.Page].Plate(P + FVector::UpVector - Depth * .5, Right * (Width * Size), Depth, Tile,
                  FLinearColor(1, 1, 1, (Source ? .92f : .84f) + .075f * FMath::Sin(PI * Time)));
        }
        auto BloodLayer = [&](const TCHAR* Path, int32 Index, int32 Width, int32 Height, int32 X, int32 Y, bool Front)
        {
            const auto& Sheet = Art.FindChecked(Path);
            const auto Tile = Sheet.Part(Index % 4 * Width, Index / 4 * Height, Width, Height);
            const FVector PivotPoint = P + Up * Lift + Right * ((Width * .5f - X) * Direction * Size);
            // Only lift pixels below the feet over the floor. The rear column must stay behind the body.
            auto Strip = [&](int32 Top, int32 Bottom, bool Behind)
            {
                const auto Anchor = PivotPoint + Up * ((Y - (Top + Bottom) * .5f) * Size);
                const double K = Clearance(PivotPoint + Up * ((Y - Bottom) * Size), Behind ? Floor : Floor + 3);
                Stamp(Echo[Sheet.Page], Tile.Part(0, Top, Width, Bottom - Top),
                      Anchor + (Eye - Anchor) * (1 - K) + Look * (Behind ? 4 : -4),
                      Up, FVector2D(Width, Bottom - Top) * (Size * K), 0, FLinearColor::White, Flip);
            };
            if (Front)
                Strip(0, Height, false);
            else
            {
                Strip(0, Y, true);
                Strip(Y, Height, false);
            }
        };
        if (U.Bats.Active(G.Tick))
        {
            const int32 Index = (NowMs - U.Bats.Start * BattleTime::Ms) / 70 % 16;
            BloodLayer(TEXT("battleunits/vampire/effect/bat_swarm/back"), Index, 103, 89, 51, 76, false);
            BloodLayer(TEXT("battleunits/vampire/effect/bat_swarm/front"), Index, 103, 74, 52, 70, true);
        }
        if (Card.Vampire.Slot && Frame.Track >= 3 && U.SkillSlot == Card.Vampire.Slot && Frame.Index < 12)
        {
            BloodLayer(TEXT("battleunits/vampire/effect/skill_cast/back"), Frame.Index, 136, 110, 68, 93, false);
            BloodLayer(TEXT("battleunits/vampire/effect/skill_cast/front"), Frame.Index, 136, 99, 68, 96, true);
        }
        const int32 ReviveAge = NowMs - U.RevivedMs;
        if (U.RevivedMs >= 0 && ReviveAge >= 0 && ReviveAge < 960)
        {
            BloodLayer(TEXT("battleunits/vampire_v2/effect/revive/back"), ReviveAge / 60, 130, 128, 68, 108, false);
            BloodLayer(TEXT("battleunits/vampire_v2/effect/revive/front"), ReviveAge / 60, 136, 106, 68, 105, true);
        }
        if (Card.Ghost.ImmunePhysical)
            Spirits.Veil(P + Up * BodyHeight - Look * 4, Size, U.Form == EUnitForm::Advanced, U.Serial);
        if (Auras.Arcane > 0)
            Magic.Aura(P + Up * 3 + Look * 2, Size, Time, U.Serial,
                Card.Mage.AuraSlot && U.Stars(G.Cards[U.Card]) >= Card.Mage.AuraSlot);
        const int32 RaiseAge = U.Raised() ? NowMs - U.RaisedAt * BattleTime::Ms : INDEX_NONE;
        const int32 FadeMs = U.ExpiresAt >= 0 ? U.ExpiresAt * BattleTime::Ms - NowMs : MAX_int32;
        if (Auras.Dark > 0 && DarkAura)
        {
            const bool Source = Card.Knight.Enabled() && U.Stars(G.Cards[U.Card]) >= Card.Knight.Aura;
            const FVector Depth = FVector::ForwardVector / FMath::Max(.35, Up.X);
            FDeathKnightPaint{Accents, Sparks, Right * Size, Depth * Size, bReducedFX}
                .Aura(P + FVector::UpVector * 2, NowMs, Source, Echo[DarkAura->Page], *DarkAura);
        }
        const auto Frost = FFrostVisual::Sample(U.Frost, G.Tick, SubMs);
        if (U.Mage.Slot && !Frozen && Frame.Track >= 3 && Card.Fireball.Staff.IsValidIndex(Frame.Index))
        {
            const FVector2D Socket = Card.Fireball.Staff[Frame.Index];
            const FVector Tip = P + (Right * (Socket.X * Direction + Recoil) + Up * Socket.Y) * Size - Look * 6;
            const float PhaseAtStaff = float(NowMs - U.Mage.Start * BattleTime::Ms) / (Card.Fireball.ReleaseTicks * BattleTime::Ms);
            Magic.Cast(Tip, Size, PhaseAtStaff, U.Mage.Slot == FMageRules::Meteor);
        }
        if (U.BlizzardCell != INDEX_NONE && Frame.Track >= 3 && Card.Fireball.Staff.IsValidIndex(Frame.Index))
        {
            const FVector2D Socket = Card.Fireball.Staff[Frame.Index];
            const auto Tip = P + (Right * (Socket.X * Direction + Recoil) + Up * Socket.Y) * Size - Look * 4;
            BlizzardPaint.Staff(Tip, Size, ClockMs - U.SkillStartMs, Card.Blizzard.ReleaseTicks * BattleTime::Ms);
        }
        const float ChargeTrail = Pose.Moving() && Card.Bomber.Enabled()
            ? FBomberVisual::Trail(Card.Bomber, U.Stars(G.Cards[U.Card]), U.Bomber.RunTicks, AlphaStep) : 0.f;
        if (ChargeTrail > 0)
        {
            const auto Backward = Pose.Free ? (Pose.BeginFoot-Pose.EndFoot).GetSafeNormal() : (Centers[Pose.From] - Centers[Pose.To]).GetSafeNormal();
            for (int32 J = 0; J < 3; ++J)
            {
                const float T = FMath::Frac(Time * 3.4f + J / 3.f);
                const auto Trail = P + Backward * ((10 + T * 27) * Size) + Up * (Size * (6 + J * 6));
                Sparks.Disc(Trail, Backward * (Size * 16 * ChargeTrail), Up * (Size * 2.6),
                            FLinearColor(1, .54, .09, .85f * (1 - T) * ChargeTrail), FLinearColor::Transparent, 8);
            }
        }
        const bool Burning = U.Burn.Active(G.Tick) || !U.SpellBurns.IsEmpty(), Poisoned = U.Poisoned(G.Tick);
        const auto Infection = FInfectionVisual::Sample(U.Infection, NowMs);
        auto BodyTint = Frost.BodyTint();
        if (U.TeleportedAt >= 0 && G.Teleports.ContainsByPredicate([&](const FTeleport& Warp)
            { return Warp.Formation && Warp.Target == U.Serial && Warp.Tick == U.TeleportedAt; }))
        {
            const float Reveal = FMath::SmoothStep(0.f, 210.f, float(NowMs - U.TeleportedAt * BattleTime::Ms));
            BodyTint *= FMath::Lerp(FLinearColor(1.6f, 1.25f, 2.f, .22f), FLinearColor::White, Reveal);
        }
        if (U.Raised())
            BodyTint *= FDeathKnightPaint::RaisedTint(RaiseAge, FadeMs);
        if (Tamer)
        {
            const FLinearColor Inside = Tamer->Advanced ? FLinearColor(.47f,.044f,.068f) : FLinearColor(.09f,.20f,.23f);
            BodyTint = FMath::Lerp(Inside,BodyTint,Tamer->Step(SpawnAge));
            BodyTint.A *= Tamer->Fade(SpawnAge);
        }
        else if (Door)
        {
            const auto Tint = CampGateColor(Card.Id, U.Form == EUnitForm::Advanced);
            const auto Inside = FMath::Lerp(FLinearColor(.13f, .10f, .16f), Tint, .24f);
            BodyTint = FMath::Lerp(Inside, BodyTint, FMath::SmoothStep(82.f, 285.f, float(SpawnAge)));
            BodyTint.A *= FMath::SmoothStep(57.f, Door->Opening.Portal ? 203.f : 133.f, float(SpawnAge));
        }
        else if (Exit)
        {
            const float Light = FMath::SmoothStep(45.f, 213.f, float(SpawnAge));
            BodyTint = FMath::Lerp(FLinearColor(.21f, .19f, .30f, 1.f), BodyTint, Light);
            BodyTint.A *= FMath::SmoothStep(38.f, 95.f, float(SpawnAge));
        }
        if (Burning || Poisoned)
        {
            const FLinearColor Tint = Burning ? FLinearColor(1.f, .49f, .20f) : FLinearColor(.48f, .92f, .36f);
            BodyTint = FMath::Lerp(BodyTint, Tint, Frozen ? .25f : .85f);
        }
        if (Infection.Strength > 0)
            BodyTint = Infection.Tint(BodyTint, Frozen);
        const int32 FireStacks = U.VisibleMarks(G.Tick, NowMs).Stacks;
        const int32 FireAge = FireStacks > 0 ? NowMs - U.Yomi.FirstContactMs : INDEX_NONE;
        // Warm the lower body, with one brief pulse per second instead of a solid purple overlay.
        const float FireFlash = FireAge < 0 ? 0.f : FMath::Pow(.5f + .5f * FMath::Cos(FireAge * .0062831853f), 4.f);
        if (FireAge >= 0)
            BodyTint = FMath::Lerp(BodyTint, FLinearColor(.54f, .08f, .94f), (.24f + .44f * FireFlash) * (Frozen ? .5f : 1.f));
        if (U.Oni.Clone())
        {
            BodyTint.A *= .75f;
            if (Splitting)
                BodyTint = FMath::Lerp(FLinearColor(.47, .09, .96, .16), BodyTint, FMath::SmoothStep(0.f, 415.f, float(SplitAge)));
        }
        const float SoulFlash = U.PossessedAt >= 0 ? Spirits.PossessionFlash(U.Serial, G.SpiritLinks) : 0.f;
        if (SoulFlash > 0)
            BodyTint = FMath::Lerp(BodyTint, FLinearColor(.51f, .18f, 1.f), SoulFlash);
        if (Stone > 0)
        {
            const double K = Clearance(P - Up * (10 * Size), Floor);
            Gargoyles.Stone(P + (Eye - P) * (1 - K) - Look * 4, Size * K, U);
        }
        // The swing and charge trail extend far outside the mount. Keep the actual crop for
        // drawing and picking, but measure both shadows and the status bar from the resting body.
        FVector2f Footprint(Motion ? Size * 81.f : FMath::Min(W, 1.2f * H), H);
        FVector Pad = P + PadOffset, ShadowAxis = Right;
        float RiderTop = 0.f;
        if (Card.Id == 1006 || Card.Id == 2007)
        {
            auto*& Idle = CavalryIdle[Card.Id == 2007][UseGMArt && U.Form == EUnitForm::Advanced];
            if (!Idle)
                Idle = &Art.FindChecked(Card.FrameKey(0, 0));
            Footprint = FVector2f(Idle->Size) * (ArtScale / Idle->Density);
            const auto IdleOffset = Idle->Offset.Get(Card.Offset[0]);
            RiderTop = (Pivot + IdleOffset.Y) * ArtScale + Footprint.Y * .5f;
            // Both mounts' hoof pairs straddle the idle centre, about 3 units apart
            // vertically over a 24-unit span. Mirror that slope with the horse.
            const FVector Hooves = P + (Right * (Direction * IdleOffset.X) + Up * 2.) * ArtScale;
            if (Eye.Z > Hooves.Z)
            {
                Pad = ProjectToTile(Hooves, Eye, Pad.Z);
                const FVector Front = Hooves + (Right * (12. * Direction) - Up * 1.5) * ArtScale;
                ShadowAxis = (ProjectToTile(Front, Eye, Pad.Z) - Pad) / (12. * Direction * ArtScale);
            }
        }
        if (G.Cards[U.Card].Spec(U.Form).Zombie.AuraTicks > 0 && GroundFade > 0)
        {
            const double K = Clearance(P, Floor);
            FPlagueVisual::Draw(Shadow, Sparks, P + (Eye - P) * (1 - K), Eye, Right, Up,
                                Size * K * GroundFade, NowMs, U.Serial, bReducedFX);
        }
        // Clamp only the drawn portion. The full sprite remains the picking and HUD reference.
        const auto* Turn = U.ConvertedAt < 0 || U.Serial < 0 ? nullptr : G.Deaths.FindByPredicate(
            [&](const FUnitDeath& D) { return D.ConvertedSerial == U.Serial; });
        const int32 TurnAge = Turn ? NowMs - Turn->ContactMs : FUnitDeath::ConversionMs;
        const int32 SummonAge = U.SummonedAt < 0 ? INDEX_NONE : NowMs - U.SummonedAt * BattleTime::Ms;
        const float Reveal = SummonAge >= 0 ? FMath::SmoothStep(0.f, 350.f, float(SummonAge)) : FZombieTurn::Reveal(TurnAge);
        const bool GhostBlink = Card.GhostTamer.Enabled();
        const int32 BlinkAge = Pose.BlinkTick == INDEX_NONE ? INDEX_NONE : NowMs - Pose.BlinkTick * BattleTime::Ms;
        const float Visibility = Jump > 0
            ? (GhostBlink ? FGhostTamerPaint::BlinkVisibility(BlinkAge) : FOniPaint::BlinkVisibility(BlinkAge))
            : 0.f;
        if (Jumping)
        {
            Pad = FMath::Lerp(Centers[Gate->GateHome], GroundFoot, Jump) + PadOffset;
            GroundFade *= FMath::SmoothStep(.34f, 1.f, Jump);
        }
        if (Reveal > 0 && Visibility > 0 && GroundFade > 0)
            DrawShadow(Pad, Footprint * FMath::Sqrt(Reveal * Visibility * GroundFade), Airborne, ShadowAxis);
        const FVector2D BaseOffset = Center - FVector2D(0, H * .5);
        const bool Gallop = Card.Id == 2007 && Frame.Track == 1 && Walking;
        const float HoofShift = Gallop ? Pose.HoofOffset(Phase, Frame.Index, Card.Frames[1]) * GroundFade : 0.f;
        // The rear hooves sit higher in the painted pose than the front pair. Keep their
        // contact tied to the silhouette, fade it on airborne strides and skip charge trails.
        const bool GroundContact = Card.Id == 2007 || ((Card.Id == 1005 || Card.Id == 1006) && Frame.Track < 3);
        if (!Platform && GroundContact && Jump >= 1 && !Card.Flying && (!Departing || GroundFade > 0) &&
            !(Gallop && Frame.Index == FMarchPose::GatheredPose))
        {
            const FVector Base = P + Up * BaseOffset.Y + Right * BaseOffset.X;
            const float Contact = 1.f - FMath::SmoothStep(0.f, 2.f * ArtScale, float(BaseOffset.Y));
            DrawSpriteContact(Echo[Rect.Page], Rect, Base, Eye, Up, Pad.Z, W, H,
                              FMath::Min(H, 9.f * ArtScale), Footprint.X, Contact * GroundFade, Flip, HoofShift, ArtScale);
        }
        const FVector BodyBase = P + Up * BaseOffset.Y + Right * BaseOffset.X;
        const FVector Head = BodyBase + Up * H;
        if (Audible && Reveal > 0 && Visibility > 0 && Rise > 0)
        {
            const auto UV = (ProjectAt((BodyBase + Head) * .5) - FVector2D(0, FieldY.X)) / AudioArea;
            // The alternate zombie body has its own impact frame. A held recovery pose is silent.
            int32 Track = Motion ? (Strike ? 2 : Walking ? 1 : 0) : Frame.Track;
            if (Frozen || U.Petrified(G.Tick) || (Track == 2 && !Strike))
                Track = INDEX_NONE;
            const int32 SoundAge = Motion && Strike ? AgeMs + Card.ImpactMs - Motion->ImpactMs : AgeMs;
            UnitAudio.Submit(Card, U, U.Stars(G.Cards[U.Card]), Pose, Track, ClockMs, SoundAge, Phase, UV);
            if (!Frozen && !U.Petrified(G.Tick))
                UnitAudio.SubmitCavalryCharge(Card, U, ClockMs, UV);
            UnitAudio.SubmitHit(G.Cards[U.Card], U, Hit, UV);
            const int32 ClampedNow = FMath::Min(NowMs, (G.Tick + 1) * BattleTime::Ms - 1);
            UnitAudio.SubmitHeal(U, ClampedNow, UV);
            UnitAudio.SubmitShield(U, ClampedNow, UV);
        }
        if (Gate)
        {
            const FLinearColor Light = Gate->White ? FLinearColor(.64f, .86f, 1) : FLinearColor(.42f, .47f, 1);
            if (GateAge < 350)
            {
                // The silhouette accelerates toward the center along a shallow arc. Keep the
                // body upright and taper the trailing light into a few fine strands.
                const auto Start = Gate->Next < 0 ? Centers[Gate->From] :
                    FMath::Lerp(Centers[Gate->From], Centers[Gate->Next], float(Gate->Progress));
                const auto From = Start + FMarchPose::StandingOffset(U.Side, Gate->FromSlot) +
                    Right * Center.X + Up * Center.Y;
                PullIntoGate(Rect, From, GateCenter(*Gate, false), FVector2D(W, H), Size, Flip, U.Serial,
                             GateAge, Gate->White, FMath::Max(Start.Z, Centers[Gate->Gate].Z));
            }
            if (Jumping)
                BodyTint = FMath::Lerp(Light, BodyTint, FMath::SmoothStep(0.f, .54f, Jump));
            const int32 LandAge = GateAge - HomeGate::JumpStart - HomeGate::FlightMs;
            if (LandAge >= 0 && LandAge < HomeGate::LandingMs && !Card.Flying)
            {
                const float T = float(LandAge) / HomeGate::LandingMs;
                for (int32 J = 0; J < (bReducedFX ? 5 : 10); ++J)
                {
                    const float Angle = J * 2.4f + U.Serial;
                    const FVector Ray = Right * FMath::Cos(Angle) + Up * (.26 * FMath::Sin(Angle));
                    const FVector At = GroundFoot + (Ray * (10 + 24 * T) + Up * (16 * T * (1 - T))) * Size;
                    Sparks.Disc(At - Look * 4, Ray * (5 * Size), Up * (1.8 * Size),
                                Light.CopyWithNewOpacity(.76f * (1 - T)), FLinearColor::Transparent, 8);
                }
            }
        }
        const int32 BlinkTakeoff = GhostBlink ? FGhostTamerPaint::BlinkTakeoffMs : FOniPaint::TakeoffMs;
        const int32 BlinkArrival = GhostBlink ? FGhostTamerPaint::BlinkArrivalMs : FOniPaint::ArrivalMs;
        const int32 BlinkEnd = GhostBlink ? FGhostTamerPaint::BlinkEndMs : FOniPaint::EndMs;
        if (BlinkAge >= 0 && BlinkAge < BlinkEnd)
        {
            const auto& From = Pose.BlinkFrom;
            const float Sign = FMath::IsNearlyEqual(P.Y, From.Y) ? Direction : P.Y > From.Y ? 1.f : -1.f;
            if (BlinkAge < BlinkTakeoff)
            {
                const double K = Clearance(From, From.Z + 13);
                const auto Start = From + (Eye - From) * (1 - K) - Look * 2;
                const auto Scale = ArtScale * K;
                if (GhostBlink)
                {
                    // Leave a narrowing afterimage in front of the original opening until the caster vanishes.
                    const float Ghost = 1.f - FMath::SmoothStep(15.f, 105.f, float(BlinkAge));
                    if (Ghost > 0)
                    {
                        const float Pull = FMath::SmoothStep(15.f, 105.f, float(BlinkAge));
                        const float SqueezeX = FMath::Lerp(1.f, .24f, Pull);
                        const float StretchY = FMath::Lerp(1.f, 1.08f, Pull);
                        const auto& Rest = Art.FindChecked(Card.FrameKey(0, 0));
                        const auto Shift = Rest.Offset.Get(Card.Origin(0));
                        const auto Height = Up * (Rest.Size.Y * Scale * StretchY / Rest.Density);
                        const auto Base = Start + (Right * (Sign * Shift.X * SqueezeX) + Up * (Pivot + Shift.Y)) * Scale - Height * .5;
                        const FLinearColor EchoTint = FMath::Lerp(FLinearColor(1.f, .31f, .22f, Ghost),
                                                                  FLinearColor(.42f, .02f, .04f, Ghost), Pull);
                        const FLinearColor EchoLower(.085f, .004f, .012f, Ghost);
                        Echo[Rest.Page].Plate(Base, Right * (Rest.Size.X * Scale * SqueezeX / Rest.Density), Height, Rest,
                            EchoTint, Sign < 0, EchoLower);
                    }
                    FGhostTamerPaint{Accents, Sparks, Right * (Sign * Scale), Up * Scale, bReducedFX,
                                     U.Form == EUnitForm::Advanced}
                        .BlinkRift(Shadow, From, Start + Look * 1.2, BlinkAge, false);
                }
                else
                {
                    // Echo the original guard at the departure point until it dissolves into fire.
                    const float Ghost = 1 - FMath::SmoothStep(0.f, 130.f, float(BlinkAge));
                    if (Ghost > 0)
                    {
                        const auto& Rest = Art.FindChecked(Card.FrameKey(0, 0));
                        const auto Shift = Rest.Offset.Get(Card.Origin(0));
                        const auto Height = Up * (Rest.Size.Y * Scale / Rest.Density);
                        const auto Base = Start + (Right * (Sign * Shift.X) + Up * (Pivot + Shift.Y)) * Scale - Height * .5;
                        Echo[Rest.Page].Plate(Base, Right * (Rest.Size.X * Scale / Rest.Density), Height, Rest,
                            FLinearColor(.74, .32, 1, Ghost), Sign < 0, FLinearColor(.28, .04, .6, Ghost));
                    }
                    FOniPaint{BladeInk, BladeGlow, Right * (Sign * Scale), Up * Scale, bReducedFX}
                        .Depart(Start - Look, BlinkAge);
                }
            }
            if (BlinkAge >= BlinkArrival)
            {
                if (GhostBlink)
                {
                    const bool Adv = U.Form == EUnitForm::Advanced;
                    // The blade and the returning caster stay in front of the black core.
                    const double Rear = Clearance(BodyBase, Floor);
                    FGhostTamerPaint{Accents, Sparks, Right * (Sign * ArtScale * Rear), Up * (ArtScale * Rear), bReducedFX, Adv}
                        .BlinkRift(Shadow, P, P + (Eye - P) * (1 - Rear) + Look * 1.2, BlinkAge, true);
                }
                else
                {
                    const double K = Clearance(BodyBase, Floor + 8);
                    FOniPaint{BladeInk, BladeGlow, Right * (Sign * ArtScale * K), Up * (ArtScale * K), bReducedFX}
                        .Arrive(P + (Eye - P) * (1 - K) - Look * 3, BlinkAge);
                }
            }
            BodyTint = GhostBlink
                ? FMath::Lerp(FLinearColor(.45f, .035f, .055f, BodyTint.A), BodyTint, Visibility)
                : FMath::Lerp(FLinearColor(.43, .08, 1, 0), BodyTint, Visibility);
        }
        if ((Well || Grave) && Rise < 1.f)
        {
            // Reveal original sprite rows above the rim without squashing the body.
            if (Rise > 0 && Visibility > 0)
            {
                const auto Crop = Rect.Part(0, 0, Rect.Size.X, FMath::Max(1., Rect.Size.Y * Rise));
                const auto ExitTint = Grave ? Grave->Tint() : FLinearColor(.67f, .18f, 1.f, .74f);
                const auto RiseTint = FMath::Lerp(ExitTint, BodyTint, Grave ? .68f + .32f * Rise : Rise);
                const FVector Base = P + Right * BaseOffset.X + Up * (BaseOffset.Y * Rise);
                const auto Lower = Grave ? FMath::Lerp(ExitTint, BodyTint * .85f, Rise).CopyWithNewOpacity(1.f)
                                         : FMath::Lerp(FLinearColor(.59f, .075f, 1.f, .15f), BodyTint, Rise);
                // Depth-test the emerging body in front of the flames and fog just like the walking pose.
                auto& Layer = Grave ? (UnitCore[Rect.Page] ? Troops : Planes) : Echo;
                Layer[Rect.Page].Plate(Base, Right * W, Up * (H * Rise), Crop, RiseTint, Flip, Lower);
                if (Grave)
                {
                    const float Pulse = FMath::Sin(PI * Rise);
                    Sparks.Disc(P - Look * 3, Right * (46 * Grave->Pixel), Up * (8 * Grave->Pixel),
                                ExitTint.CopyWithNewOpacity(.48f * Pulse), ExitTint.CopyWithNewOpacity(0), 12);
                }
            }
        }
        else if (U.Raised() && RaiseAge < FDeathKnightPaint::RiseMs)
        {
            // Reveal from the helmet down at the seal. Keep pixel density and any weapon motion intact.
            const float FractionUp = FMath::SmoothStep(0.f, float(FDeathKnightPaint::RiseMs), float(RaiseAge));
            if (FractionUp > 0)
            {
                const auto Visible = Rect.Part(0, 0, Rect.Size.X, FMath::Max(1., Rect.Size.Y * FractionUp));
                const auto Base = P + Right * BaseOffset.X + Up * (BaseOffset.Y * FractionUp);
                const double K = Clearance(Base, Floor);
                auto& Layer = BodyTint.A < 1 ? Echo : UnitCore[Rect.Page] ? Troops : Planes;
                Layer[Rect.Page].Plate(Base + (Eye - Base) * (1 - K), Right * (W * K), Up * (H * FractionUp * K),
                    Visible, BodyTint, Flip, (BodyTint * .85f).CopyWithNewOpacity(BodyTint.A));
            }
        }
        else if (Reveal >= 1 && Visibility > 0)
        {
            // A thrust overlaps the opposite slot at identical depth. Separate the masked
            // planes, including two facing pikes, so transparent pixels don't black out a shield.
            const double ThrustDepth = Card.Id == 1002 && Strike ? (Flip ? .9 : .6) : 0.;
            FVector DrawP = P - Look * ThrustDepth;
            float DrawW = W;
            if (GhostBlink && BlinkAge >= FGhostTamerPaint::BlinkEmergeMs && BlinkAge < FGhostTamerPaint::BlinkVisibleMs)
            {
                DrawW = W * FMath::Lerp(.40f, 1.f, FMath::Sqrt(Visibility));
                DrawP -= Right * (Direction * (1.f - Visibility) * 5.f * ArtScale);
            }
            Cast(DrawP, DrawW, H, Rect, BodyTint, Flip, BaseOffset, Floor,
                 Hit.Flash() * (1 - SoulFlash), false, HoofShift);
        }
        else if (Reveal > 0 && Visibility > 0)
        {
            const double K = Clearance(BodyBase, Floor);
            FZombieTurn::Emerge(Echo[Rect.Page], Outlines[Rect.Page], Rect,
                BodyBase + (Eye - BodyBase) * (1 - K) - Look, Right * (W * K), Up * (H * K), Flip, BodyTint, Reveal);
        }
        const auto StatusHead = Grave ? P + (Head - P) * Rise : RiderTop > 0 ? P + Up * (RiderTop + Lift) : Head;
        Units.Add({{P, Head, I, Hit.Pending}, &Rect, PixelScale, Flip, StatusHead, Footprint});
        const bool SteelSwing = Frame.Strike && Card.Dir == TEXT("oni_samurai");
        const bool Enchanted = Frame.Strike && Card.SteelOffset.IsSet() ? U.Oni.EnchantedSwing : U.Oni.BladeActive(G.Tick);
        if ((Enchanted || SteelSwing) && Reveal >= 1 && Rise >= 1 && Visibility > .5f)
        {
            const double K = Clearance(BodyBase, Floor);
            const auto Corner = Head - Right * (Direction * W * .5);
            const auto BladeCorner = Corner + (Eye - Corner) * (1 - K) - Look * 2;
            const FOniPaint Flames{BladeInk, BladeGlow, Right * (Direction * ArtScale * K), Up * (ArtScale * K), bReducedFX};
            Flames.Blade(BladeCorner, Rect.Density, Card, Frame, U, Enchanted, ClockMs, AgeMs);
            if (Frame.Strike && U.Oni.Cleaved)
            {
                const FVector Foot = P + Right * (Recoil * Size);
                const double SweepScale = SweepDepth(Foot, U.Cell, K);
                const double Radius = ArtScale * SweepScale;
                FOniPaint{BladeInk, BladeGlow, Right * (Direction * Radius), Up * Radius, bReducedFX}
                    .Cleave(Foot + (Eye - Foot) * (1 - SweepScale) - Look * 3, AgeMs - Card.ImpactMs);
            }
        }
        if (Card.Id == 2013 && Frame.Strike && Reveal >= 1 && Rise >= 1 && Visibility > .5f)
        {
            const double K = Clearance(BodyBase, Floor);
            const FVector Foot = P + Right * (Recoil * Size);
            const double SweepScale = SweepDepth(Foot, U.Cell, K);
            const double Radius = ArtScale * SweepScale;
            const FGhostTamerPaint Dagger{BladeInk, BladeGlow, Right * (Direction * Radius), Up * Radius, bReducedFX,
                                         U.Form == EUnitForm::Advanced};
            const FVector Anchor = Foot + (Eye - Foot) * (1 - SweepScale) - Look * 3;
            if (BlinkAge >= 0 && BlinkAge < FGhostTamerPaint::BlinkEndMs)
                Dagger.BlinkThrust(Anchor, AgeMs, Card.ImpactMs, U.Serial);
            else
                Dagger.Thrust(Anchor, AgeMs, Card.ImpactMs);
        }
        if (Card.GhostTamer.Enabled() && U.GhostTamer.Souls > 0 && Reveal >= 1 && Rise >= 1 && Visibility > .5f)
        {
            const double K = Clearance(BodyBase, Floor + 6);
            const FVector Anchor = P + Up * Lift;
            const FVector Feet = Anchor + (Eye - Anchor) * (1 - K) - Look * 4;
            const FVector Torso = (Anchor + Up * BodyHeight) + (Eye - (Anchor + Up * BodyHeight)) * (1 - K) - Look * 4;
            const double S = K * ArtScale;
            const bool Empowered = Card.GhostTamer.EnhanceSlot > 0 && U.Stars(G.Cards[U.Card]) >= Card.GhostTamer.EnhanceSlot;
            FGhostTamerPaint{BladeInk, BladeGlow, Right * S, Up * S, bReducedFX, U.Form == EUnitForm::Advanced}
                .SoulAura(Feet, Torso, U.GhostTamer.Souls, ClockMs, U.Serial, Empowered, U.GhostTamer.RankCounts);
        }
        if (Splitting || U.Oni.Stacks(G.Tick) || FireAge >= 0)
        {
            const double K = Clearance(BodyBase, Floor + 9);
            const FVector Anchor = P + Up * Lift;
            const FVector Feet = Anchor + (Eye - Anchor) * (1 - K) - Look * 4;
            const double S = K * ArtScale;
            const FOniPaint FX{BladeInk, BladeGlow, Right * (S * TwinSide), Up * S, bReducedFX};
            if (Splitting)
                FX.Split(Feet, SplitAge, U.Oni.Clone());
            if (FireAge >= 0)
            {
                if (const auto* Fire = Art.Find(FOniPaint::FireSheet))
                    FX.Fire(Feet, FireAge, FireStacks, U.Serial, Echo[Fire->Page], *Fire);
                const float A = (Frozen ? .48f : 1.f) * (.08f + .28f * FireFlash);
                Outlines[Rect.Page].Plate(BodyBase + (Eye - BodyBase) * (1 - K) - Look * 1.5,
                    Right * (W * K), Up * (H * K), Rect, FLinearColor(.42, .018, .9, A * .57), Flip,
                    FLinearColor(.62, .028, 1, A * 1.24));
            }
            if (U.Oni.Stacks(G.Tick))
            {
                const int32 Left = U.Oni.MaskUntil * BattleTime::Ms - NowMs;
                const int32 Age = Card.Oni.MaskDuration * BattleTime::Ms - Left;
                // The large flame envelope belongs behind the masked body. Sparks and the
                // brief manifestation stay in front, below the small persistent status badge.
                const double Rear = Clearance(BodyBase, Floor);
                const double Radius = ArtScale * Rear;
                const auto Back = Anchor + (Eye - Anchor) * (1 - Rear) + Look * 3;
                FOniPaint{BladeInk, BladeGlow, Right * Radius, Up * Radius, bReducedFX}.Aura(Back, Age, Left);
                // Tools/oni_aura.cjs bakes 36 consecutive samples of advected gas. Keep the
                // foot fixed while the column ignites and cools, including during movement.
                if (const auto* Gas = Art.Find(OniAuraSheet))
                {
                    const int32 Index = FMath::Max(0, Age) % FOniPaint::AuraPeriodMs * 36 / FOniPaint::AuraPeriodMs;
                    const auto Plume = Gas->Part(Index % 9 * 224, Index / 9 * 256, 224, 256);
                    const float Start = FMath::SmoothStep(0.f, 325.f, float(Age));
                    const float Alpha = Start * FMath::SmoothStep(0.f, 285.f, float(Left));
                    const auto Height = Up * (Radius * (60 + Start * 37));
                    Echo[Gas->Page].Plate(Back - Up * (Radius * 7), Right * (Radius * 105), Height,
                                          Plume, FLinearColor(1,1,1,Alpha), Flip);
                }
                // Use the current sprite's alpha for both a luminous outline and a rising
                // highlight. The rear copies are depth-tested out by the opaque armor.
                auto& Light = Outlines[Rect.Page];
                const FVector Base = BodyBase + (Eye - BodyBase) * (1 - Rear);
                const FVector Wide = Right * (W * Rear), Tall = Up * (H * Rear);
                const float T = (Age % FOniPaint::AuraPeriodMs) / float(FOniPaint::AuraPeriodMs);
                const float Flux = .5f + .5f * FMath::Cos(4 * PI * T);
                const float Shine = FMath::SmoothStep(0.f, 280.f, float(Age)) *
                                    FMath::SmoothStep(0.f, 230.f, float(Left));
                const int32 Edges = bReducedFX ? 4 : 8;
                for (int32 J = 0; J < Edges; ++J)
                {
                    const float Angle = J * 2 * PI / Edges;
                    const auto OffsetRay = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
                    Light.Plate(Base + Look * 1.4 + OffsetRay * (Radius * (.75 + Flux * .45)), Wide, Tall, Rect,
                                FLinearColor(.83, .21, 1, Shine * .245f), Flip);
                }
                Light.Plate(Base - Look * 1.6, Wide, Tall, Rect,
                            FLinearColor(.42, .045, 1, Shine * (.085f + .085f * Flux)), Flip,
                            FLinearColor(.61, .055, 1, Shine * (.11f + .105f * Flux)));
                // Clip the band in texture space, preserving the blade, face and empty pixels.
                const float Band = T * 1.6f - .3f;
                for (int32 J : {-1, 1})
                {
                    const double Low = FMath::Clamp(Band + FMath::Min(J, 0) * .3, 0., 1.);
                    const double High = FMath::Clamp(Band + FMath::Max(J, 0) * .3, 0., 1.);
                    if ((High - Low) * Rect.Size.Y < 1)
                        continue;
                    const auto Part = Rect.Part(0, (1 - High) * Rect.Size.Y, Rect.Size.X, (High - Low) * Rect.Size.Y);
                    auto Tint = [&](double V) { return FLinearColor(.85, .24, 1,
                        Shine * .17f * FMath::Max(0., 1 - FMath::Abs(V - Band) / .3)); };
                    Light.Plate(Base + Tall * Low - Look * 1.8, Wide, Tall * (High - Low), Part, Tint(High), Flip, Tint(Low));
                }
                Units.Last().StatusHead += Up * (22 * S * FMath::SmoothStep(230.f, 620.f, float(Age)) *
                                                FMath::SmoothStep(0.f, 280.f, float(Left)));
                if (const auto* Badge = G.Buffs.Find(112))
                    if (const auto* Face = Art.Find(Badge->Sprite))
                        FX.Mask(Feet, Age, Left, Echo[Face->Page], *Face);
            }
        }
        const bool DeathWard = U.Invincible(G.Tick) && G.Tick < U.DeathWardUntil;
        const auto Fear = Auras.FearOn(U, G.Tick);
        if (Fear.Active(G.Tick) || U.Raised() ||
            (Card.Knight.Enabled() && (Frame.Track >= 3 || !U.Knight.Pacts.IsEmpty())))
        {
            const double K = Clearance(P - Up * (Size * 16), Floor);
            const FVector Base = P + (Eye - P) * (1 - K) - Look * 6;
            const FDeathKnightPaint FX{Accents, Sparks, Right * (Size * K), Up * (Size * K), bReducedFX};
            if (U.Raised())
            {
                const double Rear = Clearance(BodyBase, Floor);
                const auto Anchor = P + Up * Lift + Right * (Recoil * Size);
                const auto Front = Anchor + (Eye - Anchor) * (1 - K) - Look * 5;
                const auto Behind = Anchor + (Eye - Anchor) * (1 - Rear) + Look * 3;
                const auto Ground = BodyBase + (Eye - BodyBase) * (1 - Rear) + Look * 1.4;
                // Trace the real, mirrored silhouette, keeping the centre of the pose opaque.
                const float Power = FMath::SmoothStep(360.f, 540.f, float(RaiseAge)) *
                    (.39f + .13f * FMath::Cos(RaiseAge * .007f));
                // Additive silhouette copies require an opaque body in front of them.
                const int32 Edges = BodyTint.A >= 1 && RaiseAge >= FDeathKnightPaint::RiseMs ? 4 : 0;
                for (int32 J = 0; J < Edges; ++J)
                {
                    const float Angle = J * HALF_PI;
                    const FVector OffsetRay = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
                    Outlines[Rect.Page].Plate(Ground + OffsetRay * (1.65 * Size * Rear),
                        Right * (W * Rear), Up * (H * Rear), Rect, FLinearColor(.97f,.004f,.008f,Power), Flip);
                }
                if (KnightMist)
                    FX.Shroud(Front, Behind, RaiseAge, FadeMs, U.Serial,
                        DeathWard ? U.DeathWardUntil * BattleTime::Ms - NowMs : 0, Echo[KnightMist->Page], *KnightMist);
                FX.Rise(Base, FadeMs <= 650 ? 950 - FadeMs : RaiseAge, FadeMs <= 650);
                if (DeathWard)
                    Units.Last().StatusHead += Up * FMath::Max(0., 88. * Size + Lift - (StatusHead - P).Dot(Up));
            }
            if (Card.Knight.Enabled() && Frame.Track >= 3 && U.CastingUntil > 0 && !Frozen)
            {
                const int32 Release = U.CastingUntil - Card.Knight.CastTicks + Card.Knight.ReleaseTicks;
                FX.Blade(Base + (Right * Center.X + Up * Center.Y) * K, Right * (Direction * W * K),
                    Up * (H * K), Card.Dir == TEXT("death_knight_v2"), Frame.Index, U.SkillSlot == Card.Knight.Pact,
                    Release * BattleTime::Ms - NowMs);
            }
            if (!U.Knight.Pacts.IsEmpty())
                FX.Pact(Base, NowMs, U.Knight.Pacts.Num());
            if (Fear.Active(G.Tick))
            {
                const int32 Age = NowMs - Fear.StartMs;
                const int32 MissAge = Fear.MissedAt < 0 ? INDEX_NONE : NowMs - Fear.MissedAt * BattleTime::Ms;
                if (KnightMist && FearSkull && Fear.StartMs >= 0 && Age < FFearBurst::LifetimeMs)
                {
                    // The foot already includes marching and melee approach. Use the body pivot,
                    // not the top of an attack frame, so a long weapon cannot pull the skull away.
                    const FVector Body = Base + (Right * (Recoil * Size) + Up * (BodyHeight + 6 * Size)) * K;
                    FX.FearMask(Body, Age, MissAge, Echo[KnightMist->Page], *KnightMist, Echo[FearSkull->Page], *FearSkull);
                }
                else
                    FX.Fear(Base + (StatusHead - P) * K, NowMs, Fear.FromAura() ? MAX_int32 : Fear.Until * BattleTime::Ms - NowMs, MissAge);
                Units.Last().StatusHead += Up * (24 * Size);
            }
        }
        if (Card.Necromancer.Enabled() || (SummonAge >= 0 && SummonAge < 900) || U.Curse.Active(G.Tick))
        {
            const double K = Clearance(P - Up * (Size * 15), Floor);
            const auto Anchor = P + (Eye - P) * (1 - K) - Look * 5;
            const FNecromancerPaint Souls{Accents, Sparks, Right * (Size * K), Up * (Size * K), bReducedFX};
            if (Card.Necromancer.Enabled())
            {
                Souls.Passives(Anchor, U.Stars(G.Cards[U.Card]), NowMs - U.AI.Born * BattleTime::Ms);
                const int32 CellIndex = U.Necromancer.Cell;
                const bool Lord = Card.Necromancer.Promoted && Frame.Track >= 3;
                const auto CastOrigin = Anchor + Souls.X * Recoil;
                const int32 CastAge = NowMs - (U.CastingUntil - FNecromancerRules::CastTicks) * BattleTime::Ms;
                TOptional<FVector> SpellDestination;
                if (CellIndex >= 0 && !Frozen)
                {
                    FVector Target = Centers[CellIndex] + Up * 18;
                    if (U.SkillSlot == FNecromancerRules::Raise)
                    {
                        for (const auto& F : G.Fallen)
                            if (F.ReservedBy == U.Serial)
                            {
                                const auto* Remains = Pictures.Find(F.Serial);
                                Target = (Remains ? Remains->Foot : Centers[CellIndex] + FMarchPose::StandingOffset(F.Side, F.Slot)) + Up * 14;
                                break;
                            }
                    }
                    else if (U.SkillSlot == FNecromancerRules::Curse)
                        Target += FVector(0, U.Side ? -27 : 27, 12);
                    SpellDestination = Target - Look * 5;
                }
                if (Lord && U.CastingUntil && !Frozen)
                    Souls.LordCast(CastOrigin, Flip, Frame.Index, U.SkillSlot, CastAge, SpellDestination);
                else if (SpellDestination.IsSet())
                {
                    // Follow the skull during the lift, then hold it above the hood through release.
                    static const FVector2D Staff[] = {{-25,51}, {-25,51}, {-22,51}, {-21,54},
                        {-18,58}, {-16,62}, {-15,65}, {-14,67}};
                    const auto Tip = Frame.Track >= 3 ? Staff[FMath::Clamp(Frame.Index, 0, 7)] : FVector2D(-20,52);
                    const auto SkullTip = CastOrigin + Souls.Y * Tip.Y + Souls.X * (Direction * Tip.X);
                    const auto Palm = Frame.Track >= 3 ? CastOrigin + Souls.Y * 38 + Souls.X * (Direction * 22) : SkullTip;
                    Souls.Channel(SkullTip, Palm, SpellDestination.GetValue(), U.SkillSlot, CastAge);
                }
            }
            if (SummonAge >= 0)
                Souls.Summon(Anchor, SummonAge, Card.Id == 2002);
            if (U.Curse.Active(G.Tick))
                Souls.Curse(Anchor + Up * BodyHeight - Right * (Direction * 23 * Size),
                            NowMs - U.Curse.Start * BattleTime::Ms, U.Curse.Until * BattleTime::Ms - NowMs);
        }
        if (Infection.Strength > 0)
        {
            const FVector Base = Head - Up * H;
            const double K = Clearance(Base, Floor);
            const FVector Anchor = P + Up * Lift + Right * (Recoil * Size);
            Infection.Wash(Outlines[Rect.Page], Rect, Base + (Eye - Base) * (1 - K) - Look * 1.2,
                           Right * (W * K), Up * (H * K), Flip, Frozen);
            Infection.Draw(Accents, Sparks, Anchor + (Eye - Anchor) * (1 - K) - Look * 4,
                           Right * (Size * K), Up * (Size * K), U.Serial, bReducedFX);
        }
        if (U.Frost.Stunned(G.Tick))
            StunStars(Accents, Sparks, Head, Up, Look, Size, Time);
        if (Frost.Chill > 0)
        {
            const auto Base = Head - Up * H;
            const double Scale = Clearance(Base, Floor);
            DrawFrostLight(Outlines[Rect.Page], Rect, Base + (Eye - Base) * (1 - Scale) - Look * .5, Up,
                           W * Scale, H * Scale, Flip, Frost, Time);
            if (U.Frost.Frozen(G.Tick))
            {
                // Keep the rear crystals behind the sprite. Only the low front lip needs extra floor clearance.
                const auto Anchor = P + Up * Lift;
                const double ShellScale = FMath::Min(Scale, Clearance(Anchor - Up * (Size * 5), Floor));
                const auto Front = Anchor + (Eye - Anchor) * (1 - ShellScale) - Look * 3;
                const auto Rear = Anchor + (Eye - Anchor) * (1 - Scale) + Look * 2;
                const double K = Size * ShellScale;
                FFrostPaint{Accents, Right * K, Up * K}.Freeze(Front, Rear, Frost, U.Serial, Time);
            }
        }
        if (SoulFlash > 0 && Reveal >= 1)
        {
            // Use the current frame's alpha so the flash follows the pose and leaves the HUD untouched.
            const double K = Clearance(BodyBase, Floor);
            Outlines[Rect.Page].Plate(BodyBase + (Eye - BodyBase) * (1 - K) - Look * 1.4,
                Right * (W * K), Up * (H * K), Rect, FLinearColor(.41f, .105f, 1.f, SoulFlash * .66f), Flip,
                FLinearColor(.24f, .032f, .95f, SoulFlash * .53f));
        }
        if (!MortarBurn && (Burning || Poisoned))
        {
            // Burn wins the body effect when both are active. The two timers and icons stay independent.
            const double Scale = Clearance(Head - Up * H, Floor);
            const auto Anchor = P + Up * Lift;
            DrawTerrainDot(Echo, Art, Anchor + (Eye - Anchor) * (1 - Scale) - Look * 4, Up,
                           Size * Scale, Time, U.Serial, Burning);
        }
        // Detach at the last frozen foot. A fast unit can already be in the next cell when the chips fade.
        if (const auto* Last = Pictures.Find(U.Serial); Last && Last->Frozen && !Frozen)
            IceShatters.Add({Last->Foot, Last->Floor, Last->BodyHeight - Pivot * Last->Size, Last->Size, U.Frost.Until * BattleTime::Ms});
        auto& CurrentPicture = Pictures.Add(U.Serial, FUnitPicture{Rect, P, Center, Floor, BodyHeight, Size, PixelScale, Flip, G.Tick, Frozen});
        if (U.Oni.Clone())
            CurrentPicture.DissolveAtMs = U.Oni.CloneUntil * BattleTime::Ms;
        else if (U.Side == NeutralSide && U.ExpiresAt >= 0)
        {
            CurrentPicture.DissolveAtMs = U.ExpiresAt * BattleTime::Ms;
            CurrentPicture.NeutralDissolve = true;
        }
        if (U.Fireball.Cell != INDEX_NONE && Frame.Track >= 3 && Card.Fireball.Staff.IsValidIndex(Frame.Index))
        {
            const int32 Age = NowMs - U.Fireball.Start * BattleTime::Ms, Windup = Card.Fireball.ReleaseTicks * BattleTime::Ms;
            if (Age >= 0 && Age < Windup && !Frozen)
            {
                const auto Socket = Card.Fireball.Staff[Frame.Index];
                const FVector Tip = P + (Right * (Direction * Socket.X + Recoil) + Up * Socket.Y) * Size;
                const double K = Clearance(Head - Up * H, Floor);
                const FVector Staff = Tip + (Eye - Tip) * (1 - K) - Look * 4;
                FFireballPaint{Accents, Sparks, Right * (Size * K), Up * (Size * K), bReducedFX}.Charge(Staff, float(Age) / Windup);
            }
        }
        if (U.Shielded(G.Tick) || Card.Angel.Enabled())
        {
            const double K = Clearance(Head - Up * H, Floor);
            const FVector Foot = P + Up * Lift;
            const FVector Anchor = Foot + (Eye - Foot) * (1 - K) - Look * 4;
            const float Scale = Size * K;
            if (U.Shielded(G.Tick) && !DeathWard)
            {
                const float Shell = Scale * (Card.Id == 2007 ? 1.3f : 1.f);
                const FVector Ground = P + (Eye - P) * (1 - K);
                Angels.Shield(Ground, Eye, Shell, Lift * K, U.ShieldUntil * BattleTime::Ms - NowMs);
                Units.Last().StatusHead += Up * FMath::Max(0., 92. * Shell + Lift - (StatusHead - P).Dot(Up));
            }
            const int32 BornAge = NowMs - U.AI.Born * BattleTime::Ms;
            if (Card.Angel.Enabled() && U.Stars(G.Cards[U.Card]) >= 2 &&
                U.AI.Born >= 0 && BornAge >= 0 && BornAge < 700)
                Angels.Vitality(Anchor, Scale, BornAge / 700.f);
            if (U.Angel.Slot && !Frozen)
            {
                const int32 Windup = Card.Angel.ReleaseTicks * BattleTime::Ms;
                const int32 Age = NowMs - U.Angel.Start * BattleTime::Ms;
                if (U.Angel.Slot != FAngelSpell::Sword)
                    Angels.Charge(Anchor, Scale, float(Age) / Windup);
                if (Age < Windup && (U.Angel.Slot == FAngelSpell::Revive || U.Angel.Slot == FAngelSpell::Mass))
                    Angels.Revive(RevivePoint(U.Angel.Cell, U.Side), Age - Windup);
            }
            if (Card.Dir == TEXT("angel_v2") &&
                (Frame.Strike || U.Angel.Sword(G.Tick) || (!Frozen && U.Angel.Slot == FAngelSpell::Sword)))
            {
                const FVector RawGround = P + Right * (Recoil * Size);
                int32 TargetCell = Pose.Melee.Cell;
                if (!Centers.IsValidIndex(TargetCell) && Centers.IsValidIndex(U.AimCell) && G.Distance(U.Cell, U.AimCell) <= 1)
                    TargetCell = U.AimCell;
                double Front = (Centers[U.Cell] - Eye).Dot(Look) - 66.;
                if (Centers.IsValidIndex(TargetCell))
                    Front = FMath::Min(Front, (Centers[TargetCell] - Eye).Dot(Look) - 66.);
                const double FloorK = FMath::Min(K, Clearance(RawGround, Floor));
                const double SweepK = FMath::Clamp(Front / FMath::Max(1., (RawGround - Eye).Dot(Look)), .1, 1.);
                const double WaveK = FMath::Clamp(SweepK * FloorK, .1, FloorK);
                Angels.Sword(Anchor + Right * (Recoil * Scale), Eye + (RawGround - Eye) * WaveK, Eye,
                             Scale, Card, Frame, Flip, U.Angel, AgeMs, float(Size * WaveK));
            }
        }
        const int32 HealAge = NowMs - U.HealEffectAt * BattleTime::Ms;
        const bool StonePulse = U.StoneStart >= 0 && U.HealEffectAt >= U.StoneStart && U.HealEffectAt < U.StoneUntil;
        const bool Healing = !StonePulse && U.HealEffectAt >= 0 && HealAge >= 0 && HealAge < FMonkPaint::HealMs;
        const float WardFraction = float(U.WardFraction(G.Tick));
        if (WardFraction > 0 || Healing)
        {
            const double Scale = Clearance(Head - Up * H, Floor);
            const FVector Foot = P + Up * Lift;
            const FVector Anchor = Foot + (Eye - Foot) * (1 - Scale) - Look * 4;
            const FMonkPaint PaintFx{Accents, Sparks, Right * (Size * Scale), Up * (Size * Scale)};
            if (WardFraction > 0)
            {
                const double Top = (Pivot + FWardDome::Crown + 4) * Size + Lift;
                Units.Last().StatusHead += Up * FMath::Max(0., Top - (StatusHead - P).Dot(Up));
                PaintFx.Ward(Anchor + PaintFx.Y * Pivot, WardFraction, Time);
            }
            if (Healing)
                PaintFx.Heal(Anchor, float(HealAge) / FMonkPaint::HealMs);
        }
        if (Hit.Event && !Hit.Event->Tower && Hit.Event->Projectile != EAttackProjectile::GhostFire &&
            Hit.Event->Projectile != EAttackProjectile::SoulBolt &&
            !Hit.Event->Blizzard && Hit.Event->MageHit == EMageHit::None && !Hit.Event->Blast && !Hit.Event->PierceShot &&
            Hit.Event->Projectile != EAttackProjectile::HolyBolt && Hit.Event->Projectile != EAttackProjectile::MageOrb &&
            Hit.AgeMs < FHitVisual::DurationMs && Bursts < FHitVisual::Limit && !IsGhostTamerAttack(*Hit.Event))
        {
            const auto Contact = P + Up * BodyHeight - Right * (Away * 5 * Size);
            const double Scale = Clearance(Head - Up * H, Floor);
            const bool Heavy = Hit.Event->Amount >= G.MaxHP(U) * .2f && !Hit.Critical;
            const auto HitPoint = Contact + (Eye - Contact) * (1 - Scale) - Look * 4;
            if (Hit.Event->EnchantedBlade)
            {
                const double K = Size * Scale * (Hit.Critical ? 1.25 : .94);
                FOniPaint{Accents, Sparks, Right * K, Up * K, bReducedFX}.Burst(HitPoint, Hit.AgeMs, false);
            }
            else
                DrawImpact(Echo[HitSheet.Page], Accents, HitSheet, HitPoint,
                           Up, Hit, Away, Size * Scale * (Heavy ? 1.15f : 1.f));
            ++Bursts;
        }
        if (Motion && Strike && !Frozen && AgeMs >= Motion->ImpactMs && AgeMs < Motion->ImpactMs + FZombieSlam::DurationMs)
        {
            const auto Foot = P + Right * (Recoil * Size);
            const double K = Clearance(Foot, Floor + 4 * ArtScale);
            FZombieSlam::Draw(Accents, Sparks, Foot + (Eye - Foot) * (1 - K),
                              Right * (Direction * ArtScale * K), Up * (ArtScale * K), AgeMs - Motion->ImpactMs);
        }
        if (!Mobile && Cell.Terrain == 102)
        {
            Echo[Rect.Page].Plate(P + FVector(0, 0, 1), Right * W, FVector::ForwardVector * (-H * .6), Rect,
                                  FLinearColor(.36, .72, 1, .32), Flip);
        }
    }
    IceShatters.RemoveAll([NowMs](const FIceShatter& S) { return NowMs - S.StartMs >= FIceShatter::DurationMs; });
    for (const auto& S : IceShatters)
    {
        const auto Anchor = S.Foot + Up * S.Lift;
        const double Scale = Clearance(Anchor, S.Floor);
        const int32 Seed = FMath::RoundToInt(S.Foot.Y * 13 + S.Foot.X * 7);
        const double K = S.Size * Scale;
        FFrostPaint{Accents, Right * K, Up * K}.Shatter(Anchor + (Eye - Anchor) * (1 - Scale) - Look * 3,
                                                       NowMs - S.StartMs, Seed);
    }
    // Both exits dissolve the intact last frame at its last rendered foot, even mid-stride.
    // A kill waits for the weapon contact. A timeout never enters the combat death queue.
    auto Dissolve = [&](const FUnitPicture& Last, int32 Age, int32 Serial)
    {
        if (Age >= FUnitDeath::DurationMs)
            return;
        const FVector Center = Last.Foot + Up * Last.Offset.Y + Right * Last.Offset.X;
        const double K = Clearance(Last.Foot, Last.Floor + 6);
        const bool Neutral = Last.NeutralDissolve;
        const float Fade = FMath::SmoothStep(0.f, Neutral ? 410.f : 165.f, float(Age));
        if (Fade < 1)
        {
            const auto Tint = Neutral ? FMath::Lerp(FLinearColor::White, FLinearColor(.04, .91, 1, 0), Fade)
                : FMath::Lerp(FLinearColor(1, 1, 1, .75f), FLinearColor(.37, .06, .65, 0), Fade);
            Stamp(Echo[Last.Frame.Page], Last.Frame, Center + (Eye - Center) * (1 - K), Up,
                  Last.Frame.Size * (Last.PixelScale * K), 0, Tint, Last.Mirrored);
        }
        if (Age < 0)
            return;
        const auto& Sheet = Art.FindChecked(CloneSmoke);
        const int32 Frame = Age * 20 / FUnitDeath::DurationMs;
        const auto Puff = Sheet.Part(Frame % 5 * 192, Frame / 5 * 208, 192, 208);
        const double S = Last.Size * K;
        const FVector Foot = Last.Foot + (Eye - Last.Foot) * (1 - K) - Look * 2;
        Echo[Sheet.Page].Plate(Foot - Up * (9 * S), Right * (104 * S), Up * (113 * S), Puff,
                               FLinearColor::White, (Serial & 1) != 0);
        if (Neutral)
        {
            // The scythe and cloak fade intact. Soul lights rise out of the violet smoke.
            const float T = float(Age) / FUnitDeath::DurationMs;
            const FVector DissolveCenter = Center + (Eye - Center) * (1 - K) - Look * 4;
            for (int32 J = 0; J < (bReducedFX ? 4 : 9); ++J)
            {
                const float Phase = J * 2.4f + Serial * .37f;
                const float A = FMath::Clamp(T * 1.28f - .13f * (J % 3), 0.f, 1.f);
                const double Radius = S * FMath::Sin(PI * A);
                const FVector Pos = DissolveCenter + Right * (S * (22 - 12 * A) * FMath::Sin(Phase + A * 4)) +
                    Up * (S * (A * (40 + 19 * FMath::Cos(Phase)) - 14));
                Sparks.Disc(Pos, Right * (4 * Radius), Up * (8 * Radius),
                    FLinearColor(.06f, .86f, 1.f, .82f), FLinearColor::Transparent, 8);
            }
        }
    };
    for (const auto& Death : G.Deaths)
    {
        const int32 Age = NowMs - Death.ContactMs;
        if (Age >= Death.LifetimeMs())
            continue;
        const auto& U = Death.Unit;
        auto* Picture = Pictures.Find(U.Serial);
        if (!Picture)
        {
            // Born and killed between draws, or a preview opened midway through the battle.
            const auto& Card = G.Cards[U.Card].Spec(UseGMArt ? U.Form : EUnitForm::Base);
            const auto* Motion = G.Cards[U.Card].Motion(U.Side, U.Form);
            const auto& Rect = Art.FindChecked(Motion ? Motion->Poses[0][0].Key : Card.FrameKey(0, 0));
            const FVector Foot = Centers[U.Cell] + FMarchPose::StandingOffset(U.Side, U.Slot);
            const float ArtScale = FMarchPose::BaseSize * UnitFactor * G.Cards[U.Card].BattleScale(U.Side, U.Form);
            const float Size = ArtScale * Rect.EffectScale;
            const float Pivot = Card.Id == 2007 ? 52.f : 38.f;
            const float Lift = LiftOf(U, Card.Flying);
            const auto Offset = Rect.Offset.Get(Card.Offset[0]) * ArtScale;
            Picture = &Pictures.Add(U.Serial, FUnitPicture{Rect, Foot,
                {U.Side ? -Offset.X : Offset.X, Pivot * ArtScale + Lift + Offset.Y},
                Foot.Z, Pivot * Size + Lift, Size, ArtScale / Rect.Density, U.Side == 1, Death.RecordedTick});
        }
        // Continue the interrupted action until the weapon lands.
        // A slow draw may cross contact in one frame. Sample that instant, never the next pose.
        const auto Reaction = FDeathMotion::Sample(Death, NowMs, Picture->Mirrored);
        if (Reaction.ActionMs != INDEX_NONE && Picture->LastTick * BattleTime::Ms <= Death.ContactMs)
        {
            const auto& Card = G.Cards[U.Card].Spec(UseGMArt ? U.Form : EUnitForm::Base);
            const auto* Motion = G.Cards[U.Card].Motion(U.Side, U.Form);
            const int32 Elapsed = Reaction.ActionMs;
            const int32 Clock = U.MotionMs(Death.RecordedTick, Elapsed);
            const int32 Attack = VisualAttackMs(Card, Motion, U.Form, FMath::RoundToInt(U.AttackAge * 1000) + Elapsed);
            const auto& Run = Motion ? Motion->Ends[1] : Card.Frames[1];
            float Phase = 0.f;
            const bool Walking = Picture->FinalStride &&
                Picture->FinalStride->FinishStride(Centers, U, Card.Flying, Elapsed, Picture->Foot, Phase) && !Run.IsEmpty();
            const auto Frame = Card.Sample(U, Walking, Phase, Clock, Attack);
            const int32 LoopMs = Walking ? int32(Phase * Run.Last()) : Clock;
            const auto& Rect = Art.FindChecked(Motion ? Motion->Sample(Walking, Attack, LoopMs).Key
                                                      : Card.FrameKey(Frame.Track, Frame.Index));
            const float ArtScale = Picture->Size / Rect.EffectScale;
            const float Pivot = Card.Id == 2007 ? 52.f : 38.f;
            const float Lift = Picture->BodyHeight - Pivot * Picture->Size;
            auto Offset = Rect.Offset.Get(Card.Origin(Frame.Track));
            if (Frame.Track == 1 && !Card.Flying && !Motion)
                if (const auto* Heights = RunHeights.Find(Card.Dir))
                    Offset.Y += Heights->Offset(Phase, Frame.Index, Card.Frames[1]);
            Picture->Frame = Rect;
            Picture->PixelScale = ArtScale / Rect.Density;
            Picture->Offset = FVector2D((Picture->Mirrored ? -Offset.X : Offset.X) * ArtScale,
                                        (Pivot + Offset.Y) * ArtScale + Lift);
        }
        else if (Age >= 0)
            Picture->FinalStride.Reset();
        Picture->LastTick = G.Tick;
        // A lethal strike can remove the victim before the weapon or arrow arrives.
        if (Audible)
        {
            const auto UV = (ProjectAt(Picture->Foot + Up * Picture->BodyHeight) - FVector2D(0, FieldY.X)) / AudioArea;
            UnitAudio.SubmitHit(G.Cards[U.Card], U, UnitHits.FindRef(U.Serial), UV);
        }
        if (Death.Absorbed)
        {
            const int32 PullAge = HomeGate::SoldierAge(Age, U.Serial);
            if (PullAge < 350)
            {
                const auto From = Picture->Foot + Up * Picture->Offset.Y + Right * Picture->Offset.X;
                PullIntoGate(Picture->Frame, From, Centers[U.Cell] + Up * 34,
                             Picture->Frame.Size * Picture->PixelScale, Picture->Size, Picture->Mirrored,
                             U.Serial, PullAge, false, FMath::Max(Picture->Floor, Centers[U.Cell].Z));
            }
            continue;
        }
        if (U.Oni.Clone())
        {
            Picture->DissolveAtMs = INDEX_NONE;
            Dissolve(*Picture, Age, U.Serial);
            continue;
        }
        const auto Center = Picture->Foot + Up * Picture->Offset.Y + Right * Picture->Offset.X;
        const auto Base = Center - Up * (Picture->Frame.Size.Y * Picture->PixelScale * .5);
        const auto Scale = Clearance(Base, Picture->Floor);
        const int32 Page = Picture->Frame.Page;
        if (Death.ConvertedSerial >= 0)
        {
            const FVector From = Center + (Eye - Center) * (1 - Scale) - Look;
            FZombieTurn::Dissolve(Echo[Page], Outlines[Page], *Picture, From, Right, Up, Scale, Age, bReducedFX);
            if (const auto* NewBody = Pictures.Find(Death.ConvertedSerial); NewBody && NewBody->LastTick == G.Tick)
            {
                const auto Foot = NewBody->Foot;
                const double K = Clearance(Foot, NewBody->Floor + 9 * NewBody->Size);
                const double S = NewBody->Size * K;
                FZombieTurn{Accents, Sparks, Right * S, Up * S, bReducedFX}.Draw(
                    From - Look * 3, Foot + (Eye - Foot) * (1 - K) - Look * 4, U.Serial, Age);
            }
            continue;
        }
        if (G.Cards[U.Card].Spec(U.Form).Ghost.PossessRank && G.SpiritLinks.ContainsByPredicate(
            [&](const FSpiritLink& L) { return L.Possession && L.Source == U.Serial; }))
        {
            // The departing wraith evaporates into the stream.
            const float T = FMath::SmoothStep(0.f, 265.f, float(Age));
            if (T < 1)
            {
                const auto P = Center + (Eye - Center) * (1 - Scale) - Look + Up * (T * 14 * Picture->Size);
                const auto Tint = FMath::Lerp(FLinearColor::White, FLinearColor(.35f,.12f,.65f,0), T);
                Stamp(Echo[Page], Picture->Frame, P, Up, Picture->Frame.Size * (Picture->PixelScale * Scale),
                      0, Tint, Picture->Mirrored);
            }
            continue;
        }
        const auto Burst = FDeathBurst::ForRace(G.Race(U));
        if (Age < FDeathBurst::StartMs)
        {
            const auto Offset = Reaction.CropOffset(Picture->Offset, Picture->BodyHeight, Picture->Size);
            const FVector At = Picture->Foot + Up * Offset.Y + Right * Offset.X;
            const FVector P = At + (Eye - At) * (1 - Scale) - Look;
            const FVector2D Size = Picture->Frame.Size * (Picture->PixelScale * Scale);
            if (Age < 0 && !U.OnTower())
            {
                const FVector2f Bounds(Picture->Frame.Size * Picture->PixelScale);
                DrawShadow(Picture->Foot + PadOffset, {FMath::Min(Bounds.X, 1.2f * Bounds.Y), Bounds.Y},
                           G.Cards[U.Card].Spec(U.Form).Flying ? 1.f : 0.f);
            }
            Stamp(Echo[Page], Picture->Frame, P, Up, Size, Reaction.Tilt, FLinearColor::White, Picture->Mirrored);
            if (Age >= 0)
                Stamp(Outlines[Page], Picture->Frame, P - Look, Up, Size, Reaction.Tilt, Burst.FlashTint, Picture->Mirrored);
            continue;
        }
        // A raised weapon or wide wings can put the crop centre well outside the torso.
        const FVector Chest = Picture->Foot + Up * Picture->BodyHeight +
            (Right * Reaction.Kick.X + Up * Reaction.Kick.Y) * Picture->Size;
        if (Audible)
            UnitAudio.SubmitShatter(Death, Age, (ProjectAt(Chest) - FVector2D(0, FieldY.X)) / AudioArea);
        const double K = Picture->Size * Scale;
        Burst.Draw(Accents, Sparks, Chest + (Eye - Chest) * (1 - Scale) - Look * 4,
                   Right * K, Up * K, U.Serial, Age, bReducedFX);
    }
    // Follow the actual remains. A revival or replacement removes its own marker immediately.
    const auto& Grave = Art.FindChecked(UnitGrave);
    for (const auto& F : G.Fallen)
    {
        const auto V = FGraveVisual::Sample(F, NowMs);
        if (V.Remaining <= 0)
            continue;
        auto* Last = Pictures.Find(F.Serial);
        if (Last)
            Last->RetainTick = G.Tick;
        if (V.Opacity <= 0)
            continue;
        const FVector Foot = Last ? Last->Foot : Centers[F.Cell] + FMarchPose::StandingOffset(F.Side, F.Slot);
        const FVector2D Pixel = ProjectAt(Foot);
        const double Margin = 42 * ScaleAt(Foot);
        if (Pixel.X < -Margin || Pixel.Y < -Margin || Pixel.X > ScreenSize.X + Margin || Pixel.Y > ScreenSize.Y + Margin)
            continue;
        // Keep the stone behind troops crossing the same foot. Only lift the timer clear of the floor.
        Echo[Grave.Page].Plate(Foot + Look * 1.5 - Up, Right * 42, Up * 42, Grave, FLinearColor(1, 1, 1, V.Opacity));
        const FVector Dial = Foot - Up * 4;
        const double K = Clearance(Dial, (Last ? Last->Floor : Foot.Z) + 5);
        DrawGraveTimer(Accents, V, Dial + (Eye - Dial) * (1 - K), Right * K, Up * K);
    }
    // Explosions are drawing-only. The unit is already dead and cannot be picked or targeted.
    for (const auto& Event : G.TerminalAttacks)
    {
        const auto& U = Event.Unit;
        const auto& Card = G.Cards[U.Card].Spec(UseGMArt ? U.Form : EUnitForm::Base);
        const int32 Elapsed = NowMs - Event.Tick * BattleTime::Ms;
        const int32 F = FBomberVisual::BurstFrame(Card, Elapsed, Event.Delivered);
        if (F == INDEX_NONE)
            continue;
        auto* Last = Event.Delivered ? nullptr : Pictures.Find(U.Serial);
        if (Last)
            Last->LastTick = G.Tick;
        const bool Flip = Last ? Last->Mirrored : U.Side == 1;
        auto Burst = [&](FVector Foot, float Scale, int32 Frame)
        {
            const auto& R = Art.FindChecked(Card.FrameKey(2, Frame));
            const auto Offset = R.Offset.Get(Card.Offset[2]);
            const float W = R.Size.X * Scale / R.Density, H = R.Size.Y * Scale / R.Density;
            DrawShadow(Foot + PadOffset, {FMath::Min(W, 1.2f * H), H}, 0.f);
            Cast(Foot, W, H, R, FLinearColor::White, Flip,
                 {(Flip ? -1 : 1) * Offset.X * Scale, (38 + Offset.Y - R.Size.Y / R.Density * .5) * Scale});
        };
        const float ArtScale = FMarchPose::BaseSize * UnitFactor * G.Cards[U.Card].BattleScale(U.Side, U.Form);
        const auto OriginFoot = G.RTS() && !U.OnTower()
            ? FMarchPose::FreePoint(G, Centers, U.Cell, G.FeetXY(U))
            : Last ? Last->Foot : Centers[U.Cell] + FMarchPose::StandingOffset(U.Side, U.Slot);
        Burst(OriginFoot, ArtScale, F);
        if (Audible)
        {
            // Continue the same blast after removal. An upgraded splash shares its sound.
            const auto UV = (ProjectAt(OriginFoot + Up * (38 * ArtScale)) - FVector2D(0, FieldY.X)) / AudioArea;
            UnitAudio.SubmitBomberExplosion(Event, NowMs, UV);
        }
        if (Centers.IsValidIndex(Event.SplashCell))
            Burst(Centers[Event.SplashCell] + FVector(0, 0, 2), ArtScale * .75f,
                  FBomberVisual::BurstFrame(Card, Elapsed, true));
    }
    for (const auto& Soul : G.ReapedSouls)
    {
        // Use the same cropped frame centre as the fatal hit, including flight and recoil.
        // A death blast can remove a new unit before its first picture was drawn.
        auto* Last = Pictures.Find(Soul.Serial);
        if (Last) Last->RetainTick = G.Tick;
        const FVector Center = Last ? Last->Foot + Up * Last->Offset.Y + Right * Last->Offset.X :
            Centers[Soul.Cell] + FMarchPose::StandingOffset(Soul.Side, Soul.Slot) + Up * (28 * UnitFactor);
        const float Size = Last ? Last->Size : UnitFactor;
        const double K = Clearance(Center - Up * (Size * 16), Last ? Last->Floor : Centers[Soul.Cell].Z);
        const FVector Contact = Center + (Eye - Center) * (1 - K) - Look * 6;
        if (FearSkull)
            Spirits.Execution(Contact, Size * K, Soul, Echo[FearSkull->Page], *FearSkull);
        Spirits.ReapedSoul(Contact, Size * K, Soul);
    }
    for (auto It = Pictures.CreateIterator(); It; ++It)
    {
        const auto& Last = It.Value();
        if (Last.LastTick == G.Tick || Last.RetainTick == G.Tick)
            continue;
        // A soul may leave a fallen soldier after its original pose is no longer visible.
        if (G.TowerCues.ContainsByPredicate([&](const FTowerCue& E) { return E.Target == It.Key(); }))
            continue;
        // Hold the exact sacrifice origin for the three staggered streams.
        if (G.SoulTrails.ContainsByPredicate([&](const FSoulTrail& L) { return L.Donor == It.Key(); }))
            continue;
        const int32 Age = NowMs - Last.DissolveAtMs;
        if (Last.DissolveAtMs >= 0 && Age < FUnitDeath::DurationMs)
            Dissolve(Last, Age, It.Key());
        else
            It.RemoveCurrent();
    }
    if (!bReducedFX && !bSunkenPass)
    {
        const double FarRow = Span().Y * .5;
        for (int32 I = 0; I < 104; ++I)
        {
            const float T = FMath::Frac(I * .2354f + Time * .084f);
            const float Brightness = FMath::Sin(T * PI) * (.44f + .24f * FMath::Sin(Time * 2 + I));
            const FVector Pos(FarRow - 95 + FMath::Sin(I * 2.436f) * 170,
                              1340 * FMath::Cos(I * 3.028f) + T * 56, 7 + T * 179);
            const auto Dust = Pos.Y < -190 ? FLinearColor(1, .79, .51, Brightness)
                                           : FLinearColor(.54, .79, 1, Brightness);
            const double Radius = 1.8 + (I % 4) * .66;
            Sparks.Disc(Pos, Right * Radius, Up * Radius, Dust, FLinearColor::Transparent, 8);
        }
    }
    BlizzardPaint.Draw(G, Centers, NowMs);
    if (!G.GhostDomains.IsEmpty())
    {
        FVector Corners[6];
        for (int32 K = 0; K < 6; ++K) Corners[K] = Corner(K);
        FGhostDomainSurfaces DomainAirOut{Shadow, Sparks, &Accents, nullptr};
        for (const auto& Domain : G.GhostDomains)
            FGhostTamerPaint::DrawDomainAir(DomainAirOut, Centers, Corners, G, Domain, NowMs, bReducedFX, Right);
    }
    if (Audible)
        for (const auto& B : G.Blizzards)
            if (Centers.IsValidIndex(B.Cell))
                UnitAudio.SubmitBlizzard(B, NowMs, (ProjectAt(Centers[B.Cell] + FVector(0, 0, 3)) - FVector2D(0, FieldY.X)) / AudioArea);
    // Snapshot the departure point at release, while the charge and arrival follow the rendered feet.
    auto Portal = [&](FVector Base, int32 Age, int32 Duration, int32 First, int32 Count, bool IsFormation = false)
    {
        const double K = Clearance(Base, Base.Z + 28);
        const auto Front = Base + (Eye - Base) * (1 - K) - Look * 3;
        const float Scale = IsFormation ? 1.12f : .77f * UnitFactor;
        Magic.Vortex(Base + Look * 2, Front, Scale, Scale * K, Age, Duration, First, Count);
        if (IsFormation && First) Magic.FormationBurst(Front, K, Age, First == 24);
    };
    // Both circles are fixed to the chosen hexes while the armies keep moving.
    if (!G.LegacyRuleTargets())
        for (const auto& R : G.RuleEffects)
        {
            if (R.Effect != ESpecialEffect::FormationSwap) continue;
            const int32 Duration = R.Value * BattleTime::Ms;
            const int32 Age = NowMs - R.End * BattleTime::Ms + Duration;
            for (int32 Cell : {R.First, R.Second})
                Portal(Centers[Cell], Age, Duration, 0, 18, true);
        }
    // The windup and the explosion share the locked hex, independent of soldier formation and GM scale.
    const auto& PoisonSmoke = Art.FindChecked(TEXT("buildings/fx/smoke"));
    auto PoisonCloud = [&](int32 Cell, int32 Age)
    {
        const auto Foot = Centers[Cell] + FVector(0, 0, 3);
        const auto Screen = ProjectAt(Foot);
        const double Margin = ScaleAt(Foot) * StepX() * 1.65;
        if (Screen.X < -Margin || Screen.X > ScreenSize.X + Margin || Screen.Y < -Margin || Screen.Y > ScreenSize.Y + Margin)
            return;
        const double K = Clearance(Foot, Foot.Z + 65);
        const double Scale = K * StepX() / 112.;
        FNecromancerPaint{Accents, Sparks, Right * Scale, Up * Scale, bReducedFX}
            .PoisonBlast(Foot + (Eye - Foot) * (1 - K) - Look * 4, Age, FMath::Abs(Look.Z),
                         Echo[PoisonSmoke.Page], PoisonSmoke);
    };
    for (const auto& Burst : G.PoisonBursts)
        PoisonCloud(Burst.Cell, NowMs - Burst.StartMs);
    for (const auto& Burst : G.FearBursts)
    {
        const auto Foot = Centers[Burst.Cell] + FVector(0, 0, 3);
        const double Scale = G.RevisedSkillAreas() ? StepX() * float(G.SkillRadius(TEXT("3056"))) / 51. : StepX() / 112.;
        FDeathKnightPaint{Accents, Sparks, Right * Scale, Up * Scale, bReducedFX}.Field(Foot, NowMs - Burst.StartMs);
    }
    for (const auto& Caster : G.Army)
    {
        if (Caster.Necromancer.Cell >= 0 && Caster.SkillSlot == FNecromancerRules::Blast && !Caster.Frost.Frozen(G.Tick))
        {
            const int32 Release = Caster.CastingUntil - FNecromancerRules::CastTicks + FNecromancerRules::ReleaseTicks;
            PoisonCloud(Caster.Necromancer.Cell, FMath::Min(-1, NowMs - Release * BattleTime::Ms));
        }
        if (!Caster.Mage.Slot || Caster.Mage.Slot != G.Cards[Caster.Card].Spec(Caster.Form).Mage.TeleportSlot ||
            Caster.Frost.Frozen(G.Tick))
            continue;
        const auto* Target = Pictures.Find(Caster.Mage.Target);
        if (Target && Target->LastTick == G.Tick)
            Portal(Target->Foot, NowMs - Caster.Mage.Start * BattleTime::Ms,
                   G.Cards[Caster.Card].Spec(Caster.Form).Fireball.ReleaseTicks * BattleTime::Ms, 0, 18);
    }
    // One refractive entrance per cast. It outlives the victims and the source tower.
    for (const auto& Cue : G.TowerCues)
    {
        if (Cue.TowerId / 100 == 6 && Centers.IsValidIndex(Cue.From) && Centers.IsValidIndex(Cue.To))
        {
            const int32 Age = NowMs - Cue.StartMs;
            const bool Moved = Cue.Skill == 3082;
            if (Moved && Cue.From == Cue.To) continue; // Flash on the beacon itself.
            const double Scale = StepX()/112.;
            const FPortalPaint FX{Accents, Sparks, Right*Scale, Up*Scale, bReducedFX};
            if (Moved) FX.Exit(Centers[Cue.From]-Look*52, Age, Cue.TowerId, true, true);
            FX.Exit(Centers[Cue.To]-Look*52, Age, Cue.TowerId, Moved, false);
            continue;
        }
        if (Cue.Skill != 3071) continue;
        const FVector At = Centers[Cue.To] + Up * 34;
        const double K = GateDepth(At, Cue.To);
        // The hand portal covers seven cells. Keep this horizon inside a single hex.
        Magic.SpaceGate(Gates, At + (Eye - At) * (1 - K) - Look * 3, K * .56f, NowMs - Cue.StartMs, false, false);
    }
    TSet<FIntVector> DrawnGates;
    TSet<FIntVector> DrawnTransfers;
    for (const auto& Warp : G.Teleports)
    {
        if (Warp.BlinkSlot >= 0)
            continue;
        if (Warp.Formation)
        {
            // One departure flash and one arrival burst per group, even for a full 5v5.
            bool Drawn;
            DrawnTransfers.Add({Warp.From, Warp.To, Warp.Tick}, &Drawn);
            if (Drawn) continue;
            const int32 Age = NowMs - Warp.Tick * BattleTime::Ms;
            Portal(Centers[Warp.From], Age, 190, 18, 6, true);
            Portal(Centers[Warp.To], Age, 450, 24, 14, true);
            continue;
        }
        if (Warp.Gate >= 0)
        {
            // One sphere at each end, even when the group lands on several tiles.
            for (bool Arrival : {false, true})
            {
                const int32 Cell = Arrival ? Warp.GateHome : Warp.Gate;
                bool Drawn;
                DrawnGates.Add({Cell, Warp.Tick, int32(Warp.White) + 2 * int32(Arrival)}, &Drawn);
                if (Drawn) continue;
                const FVector At = GateCenter(Warp, Arrival);
                const double K = GateDepth(At, Cell);
                Magic.SpaceGate(Gates, At + (Eye - At) * (1 - K) - Look * 3, K, NowMs - Warp.Tick * BattleTime::Ms,
                                Warp.White, Arrival);
            }
            continue;
        }
        const auto Base = Warp.Next < 0 ? Centers[Warp.From] : FMath::Lerp(Centers[Warp.From], Centers[Warp.Next], float(Warp.Progress));
        const auto* Body = Pictures.Find(Warp.Target);
        const int32 Age = NowMs - Warp.Tick * BattleTime::Ms;
        Portal(Base, Age, 190, 18, 6);
        Portal(Body && Body->LastTick == G.Tick ? Body->Foot : Centers[Warp.To], Age, 450, 24, 14);
    }
    for (const auto& M : G.Meteors)
    {
        if (M.Launch > G.Tick) continue;
        FVector Landing = Centers[M.Cell] + FVector(0, 0, 2);
        if (M.FrostSerial)
        {
            // A stacked freeze still strikes one cell. Spread its overlapping rocks visually.
            const float Angle = M.FrostSerial * 2.39996f;
            Landing += FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * 17;
        }
        const auto Pixel = ProjectAt(Landing);
        const double PixelScale = ScaleAt(Landing);
        if (Pixel.X < -180 * PixelScale || Pixel.X > ScreenSize.X + 120 * PixelScale || Pixel.Y < -100 * PixelScale)
            continue;
        const double K = Clearance(Landing, Landing.Z + 48);
        const int32 ClampedNow = FMath::Min(NowMs, (G.Tick + 1) * BattleTime::Ms - 1);
        if (Audible)
            UnitAudio.SubmitMeteor(M, ClampedNow, (Pixel - FVector2D(0, FieldY.X)) / AudioArea);
        const float BlastRadius = G.RevisedSkillAreas() && !M.BombDamage && !M.FrostPower
            ? StepX() * float(G.SkillRadius(TEXT("1056_hit"))) : 0.f;
        Magic.Meteor(M, ClampedNow, Landing + (Eye - Landing) * (1 - K) - Look * 4,
                     Landing, K, Pixel.Y / PixelScale, (ScreenSize.X - Pixel.X) / PixelScale, BlastRadius);
    }
    // Draw once per spell, independently of the number of victims (including an empty tile).
    for (const auto& Shot : G.Fireballs)
    {
        const auto& Caster = Shot.Owner;
        const FVector Landing = Centers[Shot.TargetCell] + FVector(0, 0, 2);
        const auto A = ProjectAt(Centers[Caster.Cell]), B = ProjectAt(Landing);
        const double Margin = 150 * UnitFactor * FMath::Max(ScaleAt(Centers[Caster.Cell]), ScaleAt(Landing));
        if (FMath::Max(A.X, B.X) < -Margin || FMath::Min(A.X, B.X) > ScreenSize.X + Margin ||
            FMath::Max(A.Y, B.Y) < -Margin || FMath::Min(A.Y, B.Y) > ScreenSize.Y + Margin)
            continue;
        const auto& Body = G.Cards[Caster.Card].Spec(UseGMArt ? Caster.Form : EUnitForm::Base);
        const auto* Source = Pictures.Find(Caster.Serial);
        const float Size = Source ? Source->Size : .6f * UnitFactor;
        const auto Socket = Body.Fireball.Staff[Body.Fireball.ReleaseFrame];
        const auto Foot = Source ? Source->Foot : Centers[Caster.Cell];
        const bool Flip = Source ? Source->Mirrored : Caster.Side == 1;
        const FVector Staff = Foot + Right * ((Flip ? -1 : 1) * Socket.X * Size) + Up * (Socket.Y * Size);
        // Pull the base towards the eye along its ray to clear raised foreground tiles.
        const double K = Clearance(Landing, Landing.Z + 6 + 64 * FMath::Abs(Look.Z));
        const FVector Cell = Landing + (Eye - Landing) * (1 - K);
        const double Scale = K * .72 * UnitFactor;
        const FFireballPaint FX{Accents, Sparks, Right * Scale, Up * Scale, bReducedFX};
        // Rounding to the next simulation frame must not start the burst before the damage tick.
        const int32 ClampedNow = FMath::Min(NowMs, (G.Tick + 1) * BattleTime::Ms - 1);
        if (Audible)
            UnitAudio.SubmitFireball(Shot, ClampedNow, (ProjectAt(Staff) - FVector2D(0, FieldY.X)) / AudioArea);
        FX.Draw(Shot, ClampedNow, Staff - Look * 4, Cell - Look * 4, FMath::Abs(Look.Z));
    }
    if (Audible)
    {
        for (const auto& Pair : SiteHits)
            if (Centers.IsValidIndex(Pair.Key))
            {
                const FVector Foot = Centers[Pair.Key] + FVector(-32, 0, 1);
                UnitAudio.SubmitBuildingHit(Pair.Key, Pair.Value,
                    (ProjectAt(Foot) - FVector2D(0, FieldY.X)) / AudioArea,
                    G.Tiles[Pair.Key].Site == ESite::Castle);
            }
        const int32 ClampedNow = FMath::Min(NowMs, (G.Tick + 1) * BattleTime::Ms - 1);
        TSet<int32, DefaultKeyFuncs<int32>, TInlineSetAllocator<4>> SmittenAudioCells;
        for (int32 I = G.Impacts.Num() - 1; I >= 0; --I)
        {
            const auto& E = G.Impacts[I];
            if (!E.Smite || !Centers.IsValidIndex(E.To) || SmittenAudioCells.Contains(E.To))
                continue;
            const int32 Age = ClampedNow - E.ContactMs();
            if (Age >= 0 && Age < 480)
            {
                SmittenAudioCells.Add(E.To);
                UnitAudio.SubmitPriestSmite(E, ClampedNow, (ProjectAt(Centers[E.To]) - FVector2D(0, FieldY.X)) / AudioArea);
            }
        }
        UnitAudio.EndFrame(*this);
    }
    for (const auto& Absorb : G.GhostAbsorbs)
    {
        const auto* Target = Pictures.Find(Absorb.Receiver);
        if (!Target || Target->LastTick != G.Tick) continue;
        const int32 Age = NowMs - Absorb.StartMs;
        const FVector From = Centers[Absorb.Cell] + FMarchPose::StandingOffset(Absorb.Side, Absorb.Slot) + Up * 16;
        const FVector To = Target->Foot + Up * Target->BodyHeight;
        const FSoldier* Recv = G.Soldier(Absorb.Receiver);
        FGhostTamerPaint{Accents, Sparks, Right * Target->Size, Up * Target->Size, bReducedFX,
                         Recv && Recv->Form == EUnitForm::Advanced}
            .AbsorbSoul(From - Look * 6, To - Look * 6, Age, Absorb.JobId);
    }
    for (const auto& Soul : G.SoulTrails)
    {
        const auto* Target = Pictures.Find(Soul.Receiver);
        if (!Target || Target->LastTick != G.Tick) continue;
        const int32 Age = NowMs - Soul.StartMs;
        const auto* Donor = Soul.Pact ? Pictures.Find(Soul.Donor) : nullptr;
        const auto From = Donor ? Donor->Foot + Up * Donor->BodyHeight :
            Centers[Soul.Cell] + FMarchPose::StandingOffset(Soul.Side, Soul.Slot) + Up * 24;
        const auto To = Target->Foot + Up * Target->BodyHeight;
        const FDeathKnightPaint FX{Accents, Sparks, Right * Target->Size, Up * Target->Size, bReducedFX};
        if (Soul.Pact && KnightMist)
        {
            // The two soldiers often overlap. Project both endpoints onto a plane
            // just ahead of the nearest rank without moving them in screen space.
            const double Depth = (Centers[Soul.Cell] - Eye).Dot(Look) - 62;
            auto InFront = [&](FVector V)
            {
                return Eye + (V - Eye) * FMath::Clamp(Depth / FMath::Max(1., (V - Eye).Dot(Look)), .1, 1.);
            };
            FX.Sacrifice(InFront(From), InFront(To), Age, Echo[KnightMist->Page], *KnightMist);
        }
        else
            FX.Soul(From - Look * 6, To - Look * 6, Age);
    }
    for (const auto& Link : G.SpiritLinks)
    {
        const auto* Target = Pictures.Find(Link.Target);
        const auto* Victim = G.Soldier(Link.Target);
        if (!Target || !Victim || (!Link.Possession && !Victim->Sealed(G.Tick) && !Victim->Gear.Contract(G.Tick)))
            continue;
        const auto* Source = Pictures.Find(Link.Source);
        const auto Start = Source ? Source->Foot + Up * Source->BodyHeight : Centers[Link.From] + Up * 48;
        Spirits.Link(Start - Look * 6, Target->Foot + Up * Target->BodyHeight - Look * 6, Target->Size, Link);
    }
    FTowerPaint{Accents, Sparks, Right, Up, bReducedFX, &LaserWake}.Battlefield(G, *this, Pictures, Look, Eye, ColumnStep, NowMs);
    int32 Beams = 0, HolyBursts = 0;
    TSet<int32, DefaultKeyFuncs<int32>, TInlineSetAllocator<4>> SmittenCells;
    for (int32 I = G.Impacts.Num() - 1; I >= 0; --I)
    {
        const auto& E = G.Impacts[I];
        if (E.SpearSweep)
        {
            const int32 Age = NowMs - E.ContactMs();
            const auto* Source = Pictures.Find(E.Source);
            if (Source && Age >= 0 && Age < FSpearSweep::DurationMs)
            {
                const FVector Foot = Source->Foot;
                const double K = SweepDepth(Foot, E.From, Clearance(Foot, Source->Floor));
                const double Scale = Source->Size * K;
                FSpearSweep::Draw(BladeInk, BladeGlow, Foot + (Eye - Foot) * (1 - K) - Look * 3,
                    Right * (Source->Mirrored ? -Scale : Scale), Up * Scale, Age, bReducedFX);
            }
        }
        if (E.Tower || E.MageHit == EMageHit::GhostExecution)
        {
            // Snipe and 3074 share the reaper's skull without the scythe cuts.
            if (E.InstantDeath && FearSkull)
            {
                const auto* Last = Pictures.Find(E.Target);
                const FVector Center = Last ? Last->Foot + Up * Last->Offset.Y + Right * Last->Offset.X : ImpactPoint(E);
                const float Size = Last ? Last->Size : UnitFactor;
                const double K = Clearance(Center - Up * (Size * 16), Last ? Last->Floor : Centers[E.To].Z);
                Spirits.ExecutionSkull(Center + (Eye - Center) * (1 - K) - Look * 6, Size * K, E.ContactMs(),
                                       Echo[FearSkull->Page], *FearSkull);
            }
            continue; // Tower shots and soul absorption are drawn separately.
        }
        if (E.MageHit == EMageHit::GhostBlink)
        {
            const int32 Age = NowMs - E.ContactMs();
            if (Age < 0 || Age >= FGhostTamerPaint::BlinkSlashDurationMs)
                continue;
            const auto* Source = Pictures.Find(E.Source);
            const float Sign = Source && Source->Mirrored ? -1.f : 1.f;
            const FVector Target = ImpactPoint(E) - Look * 8;
            FGhostTamerPaint{BladeInk, BladeGlow, Right * (Sign * UnitFactor), Up * UnitFactor, bReducedFX,
                             E.SourceForm == EUnitForm::Advanced}
                .BlinkSlash(Target, Age, E.Target);
            continue;
        }
        if (E.MageHit == EMageHit::YomiBlast || E.MageHit == EMageHit::Awakening || E.MageHit == EMageHit::BlinkSlash)
        {
            const int32 Age = NowMs - E.ContactMs();
            if (Age < 0 || Age >= 680)
                continue;
            const auto* Source = Pictures.Find(E.Source);
            const float Sign = Source && Source->Mirrored ? -1.f : 1.f;
            const FOniPaint FX{BladeInk, BladeGlow, Right * (Sign * UnitFactor), Up * UnitFactor, bReducedFX};
            const FVector Target = ImpactPoint(E) - Look * 8;
            if (E.MageHit == EMageHit::BlinkSlash)
                FX.Cuts(Target, Age);
            else if (E.MageHit == EMageHit::Awakening)
            {
                const FVector Heart = Source ? Source->Foot + Up * Source->BodyHeight : Centers[E.From] + Up * 36;
                FX.Soul(Target, Heart - Look * 8, Age, E.Target);
                FX.Burst(Target, Age, false);
            }
            else
            {
                const double K = Clearance(Target - Up * (UnitFactor * 75), Centers[E.To].Z + 2);
                FOniPaint{BladeInk, BladeGlow, Right * (K * UnitFactor), Up * (K * UnitFactor), bReducedFX}
                    .Burst(Target + (Eye - Target) * (1 - K), Age, true);
            }
            continue;
        }
        if (E.Blizzard || E.MageHit != EMageHit::None)
            continue;
        if (E.Smite)
        {
            const int32 Age = NowMs - E.ContactMs();
            if (Age >= 0 && Age < 480 && !SmittenCells.Contains(E.To))
            {
                SmittenCells.Add(E.To);
                FMonkPaint{Accents, Sparks, Right, Up}.Smite(Centers[E.To] - Look * 5, Age);
            }
            continue;
        }
        if (E.Projectile == EAttackProjectile::Sonic)
        {
            const auto* Source = Pictures.Find(E.Source);
            const FVector Target = ImpactPoint(E);
            const float Size = Source ? Source->Size : .78f * UnitFactor;
            const FVector Body = Source ? Source->Foot + Up * Source->BodyHeight : Centers[E.From] + Up * 54;
            const float Dir = (Source ? Source->Mirrored : Target.Y < Body.Y) ? -1.f : 1.f;
            Gargoyles.Wave(Body + Right * (Dir * 17 * Size) - Look * 6, Target - Look * 6, E, Size);
            continue;
        }
        if (E.Projectile == EAttackProjectile::GhostFire)
        {
            const int32 Age = NowMs - E.ContactMs();
            if (Age >= (E.SoulDrain ? 700 : 330))
                continue;
            const auto* Source = Pictures.Find(E.Source);
            const float Size = Source ? Source->Size : .78f * UnitFactor;
            const FVector Target = ImpactPoint(E);
            const bool Flip = Source ? Source->Mirrored : Target.Y < Centers[E.From].Y;
            const FVector Body = Source ? Source->Foot + Up * Source->BodyHeight : Centers[E.From] + Up * 54;
            Spirits.Shot(Body - Look * 6, Target - Look * 6, Size, Flip,
                         G.Cards[E.SourceCard].Spec(UseGMArt ? E.SourceForm : EUnitForm::Base), E,
                         E.SoulDrain && G.Soldier(E.Source));
            continue;
        }
        if (E.Projectile == EAttackProjectile::SoulBolt)
        {
            if (NowMs < E.LaunchMs() - FNecromancerPaint::ChargeMs || NowMs >= E.ContactMs() + FNecromancerPaint::BurstMs)
                continue;
            const auto* Source = Pictures.Find(E.Source);
            const float Size = Source ? Source->Size : .78f * UnitFactor;
            const auto Target = ImpactPoint(E);
            const auto Foot = Source ? Source->Foot : Centers[E.From];
            const bool Flip = Source ? Source->Mirrored : Target.Y < Foot.Y;
            FNecromancerPaint{Accents, Sparks, Right * Size, Up * Size, bReducedFX}.Bolt(
                Foot - Look * 6, Target - Look * 6, Flip, E, NowMs);
            continue;
        }
        if (E.Projectile == EAttackProjectile::MageOrb)
        {
            if (NowMs < E.LaunchMs() || NowMs >= E.ContactMs() + 245)
                continue;
            const auto* Source = Pictures.Find(E.Source);
            const auto Target = ImpactPoint(E);
            const float Size = Source ? Source->Size : .6f * UnitFactor;
            const bool Flip = Source ? Source->Mirrored : Target.Y < Centers[E.From].Y;
            const bool Advanced = E.SourceForm == EUnitForm::Advanced;
            const FVector Staff = (Source ? Source->Foot : Centers[E.From]) +
                (Right * ((Flip ? -1 : 1) * (Advanced ? 27. : 22.)) + Up * (Advanced ? 39. : 35.5)) * Size;
            Magic.Orb(Staff - Look * 6, Target - Look * 6, Size, E, NowMs);
            continue;
        }
        if (E.Projectile == EAttackProjectile::HolyBolt)
        {
            const float Burst = HolyBoltBurst(E, NowMs);
            if (E.InFlight(NowMs))
            {
                // Pose 9 crystal centres, measured from the common foot anchor before mirroring.
                const auto* Source = Pictures.Find(E.Source);
                const float Size = Source ? Source->Size : UnitFactor;
                const FVector Target = ImpactPoint(E);
                const bool Flip = Source ? Source->Mirrored : Target.Y < Centers[E.From].Y;
                const double Height = E.SourceForm == EUnitForm::Advanced ? 33. : 29.;
                const FVector Staff = (Source ? Source->Foot : Centers[E.From]) +
                    (Right * (Flip ? -42 : 42) + Up * Height) * Size;
                const FVector Delta = Target - Staff;
                const FVector X = (Right * Delta.Y + Up * Delta.Dot(Up)).GetSafeNormal(UE_SMALL_NUMBER, Right);
                const FVector Y = Up * X.Y - Right * X.Dot(Up);
                const double T = double(NowMs - E.LaunchMs()) / E.FlightMs();
                DrawHolyBolt(Accents, Sparks, Staff + Delta * T - Look * 4, X * Size, Y * Size, 0);
            }
            else if (Burst > 0 && HolyBursts < FHitVisual::Limit)
            {
                const auto* Target = Pictures.Find(E.Target);
                const float Size = (Target ? Target->Size : UnitFactor) * (1.05f - .5f * Burst * Burst);
                DrawHolyBolt(Accents, Sparks, ImpactPoint(E) - Look * 4, Right * Size, Up * Size, Burst);
                ++HolyBursts;
            }
            continue;
        }
        if (E.Projectile != EAttackProjectile::None)
        {
            const bool Flying = E.InFlight(NowMs);
            const auto Pierce = FPierceVisual::Sample(E, NowMs);
            if (!Flying && !Pierce.Active())
                continue;
            const auto* Source = Pictures.Find(E.Source);
            const float Size = Source ? Source->Size : UnitFactor;
            const FVector Bow = Source ? Source->Foot + Up * Source->BodyHeight +
                Right * ((Source->Mirrored ? -21 : 21) * Size) : Centers[E.From] + Up * (38 * Size);
            const FVector Delta = ImpactPoint(E) - Bow;
            const double U = FMath::Clamp(double(NowMs - E.LaunchMs()) / E.FlightMs(), 0., 1.);
            // A single upright sprite follows the tangent. Flatten the arc for head-on shots.
            const double Lift = 4 * FMath::Min(30. * Size, .18 * FMath::Abs(Delta.Y));
            const FArrowPath Path{Bow - Look * 4, Delta, Up, Lift};
            if (Pierce.Active())
            {
                const float K = FMath::Clamp(1.f / (Size * ScaleAt(Bow)), 1.f, 1.3f);
                const FPiercePaint PaintFx{Accents, Sparks, Path, Size * K};
                if (Pierce.Bow > 0 && Source)
                    PaintFx.Release(Pierce.Bow);
                if (Pierce.Trail > 0)
                    PaintFx.Flight(U, Pierce.Trail, Flying);
                if (Pierce.Burst > 0)
                    PaintFx.Impact(Pierce.Burst);
            }
            else if (Flying)
            {
                const auto& Sprite = Art.FindChecked(E.Projectile == EAttackProjectile::IronArrow ? IronArrow : WoodArrow);
                // Match the long shaft held in the last draw frame on the 76-unit canvas.
                Stamp(Echo[Sprite.Page], Sprite, Path.At(U), Up, FVector2D(26, 40) * Size,
                      FMath::Atan2(-Delta.Y, Path.Vertical(U)), FLinearColor::White);
            }
            continue;
        }
        const float T = (NowMs - E.ContactMs()) * .001f;
        if (E.Melee || E.Blast || Beams >= (bReducedFX ? 12 : 36) || T < 0 || T >= .19f || E.From < 0 || E.From == E.To)
            continue;
        // A single ram or vortex already represents all victims of that cast.
        if (const auto* Caster = G.Soldier(E.Source); Caster && G.Cards[Caster->Card].Fleet)
            continue;
        ++Beams;
        const FVector A = ImpactPoint(E) - Look * 37;
        const auto Tint = E.Critical ? FLinearColor(1, .55, .06) : FLinearColor(.71, .2, 1);
        const auto* Source = Pictures.Find(E.Source);
        const FVector B = (Source ? Source->Foot + Up * Source->BodyHeight : Centers[E.From] + Up * 58) - Look * 35;
        const float Power = 1.f - T / .19f;
        const int32 Steps = bReducedFX ? 5 : 12;
        const double Lift = FMath::Min(65., (B - A).Size() * .19);
        const FLinearColor Core(1, .93, 1, Power), Aura(Tint.R, Tint.G, Tint.B, Power * .27f);
        const auto Perp = (A - B).Cross(Look).GetSafeNormal();
        FVector Previous = A;
        for (int32 J = 1; J <= Steps; ++J)
        {
            const double U = double(J) / Steps;
            const FVector Next = FMath::Lerp(A, B, U) + Up * (4 * U * (1 - U) * Lift);
            const auto Width = Perp * (1.1 + Power * .64);
            if (!bReducedFX)
                Sparks.Quad(Previous - Width * 4, Previous + Width * 4, Next + Width * 4, Next - Width * 4, Aura, Aura);
            Sparks.Quad(Previous - Width, Previous + Width, Next + Width, Next - Width, Core, Core);
            Previous = Next;
        }
    }
    for (int32 I = 0; I < Planes.Num(); ++I)
    {
        // Keep slot numbers stable when the advanced atlas pages are appended.
        // A vortex fan shares the building atlas but is not a list of four-vertex sprites.
        const auto* Previous = Figures->GetProcMeshSection(3 * I);
        // Also discard the irregular capacity on the first frame after a portal leaves this page.
        if (VortexPages.Contains(I) || (Previous && Previous->ProcVertexBuffer.Num() % 4))
            Planes[I].Send(Figures, 3 * I, Paint[I], true);
        else
            Planes[I].SendPlates(Figures, 3 * I, Paint[I]);
        if (UnitCore[I] && UnitEdge[I])
        {
            auto& Batch = Troops[I];
            Batch.SendPlates(Figures, 3 * I + 1, UnitCore[I]);
            // Reuse geometry and UVs. Moving the edge pass slightly away along
            // each view ray preserves its footprint and depth-tests out the lit core.
            for (auto& Point : Batch.P)
                Point += (Point - Eye) * .0001;
            Batch.SendPlates(Figures, 3 * I + 2, UnitEdge[I]);
        }
        // Ground hexes and reveal/reflect quads may have equal vertex counts and different indices.
        Echo[I].Send(Effects, I, Reflection[I], true);
        Outlines[I].SendPlates(Effects, Paint.Num() + 2 + I, Rim[I]);
    }
    // The pale trail is part of the unit's translucent edge pass. Keep the enchantment in
    // the same component, after all body pages, so camera sorting cannot put silver above it.
    BladeInk.SendEffects(Figures, 3 * Planes.Num(), Shade);
    BladeGlow.SendEffects(Figures, 3 * Planes.Num() + 1, Glow);
    Shadow.Send(Effects, Paint.Num(), Shade, true);
    Sparks.SendEffects(Effects, Paint.Num() + 1, Glow);
    Accents.SendEffects(Effects, Paint.Num() * 2 + 2, Shade);
    if (GateMaterial) Gates.Send(Effects, Paint.Num() * 2 + 3, GateMaterial, true);
    const int32 WakeSlot = Paint.Num() * 2 + 4;
    // Keep the temporary tessellation out of the persistent particle stream.
    TerrainFlash.Send(Effects, WakeSlot + 1, Glow, true);
    if (auto* Material = Effects->GetMaterial(WakeSlot))
        LaserWake.Send(Effects, WakeSlot, Material, true);
    if (DomainFloor && DomainMaterial)
        GhostDomainMesh.Send(DomainFloor, 0, DomainMaterial, true);
}
