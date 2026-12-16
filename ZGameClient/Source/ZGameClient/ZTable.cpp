#include "ZTable.h"
#include "ZBoardSurface.h"
#include "ZGoldOreLight.h"
#include "ZArcheryLight.h"
#include "ZCavalryLight.h"
#include "ZCryptLight.h"
#include "ZGraveyardLight.h"
#include "ZManorLight.h"
#include "ZFoundryLight.h"
#include "ZObservatoryLight.h"
#include "ZOssuaryMist.h"
#include "ZRoostLight.h"
#include "ZSanctumLight.h"
#include "ZSeraphLight.h"
#include "ZCourtyard.h"
#include "ZCombatVisual.h"
#include "ZFrostVisual.h"
#include "ZInfectionVisual.h"
#include "ZZombieTurn.h"
#include "ZGhostVisual.h"
#include "ZGargoyleVisual.h"
#include "ZPlagueVisual.h"
#include "ZZombieSlam.h"
#include "ZBlizzardVisual.h"
#include "ZMonkVisual.h"
#include "ZAngelVisual.h"
#include "ZFireballVisual.h"
#include "ZMageVisual.h"
#include "ProceduralMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Serialization/JsonSerializer.h"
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
constexpr auto MarshSkull = TEXT("textures/abbey/marsh_skull");
constexpr auto SunkenSkull = TEXT("textures/abbey/marsh_skull_sunk");
constexpr auto BurnFlameA = TEXT("textures/status/unit_burn_flame_a");
constexpr auto BurnFlameB = TEXT("textures/status/unit_burn_flame_b");
const FVector Right(0, 1, 0);
constexpr double ClassicPitch = 42., HDPitch = 16.5;
constexpr double IceHeight = 2.4;
constexpr double ThirdRow = 98. / 3.;
const FVector2D Hex[] = {{0, -2*ThirdRow}, {56, -ThirdRow}, {56, ThirdRow},
                         {0, 2*ThirdRow}, {-56, ThirdRow}, {-56, -ThirdRow}};

constexpr float DesktopFov = 32.f, MobileFov = 24.f;

// The two lamps and the door gap are registered in the 256px barracks sprite.
// Head already includes the hit offset and the build/upgrade bounce.
void DrawBarracksLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Flip,
                       int32 Cell, float Time, float Alpha, bool Mobile)
{
    const float Pixel = Size / 256.f;
    const FVector X = Right * (Flip ? -Pixel : Pixel), Y = Up * Pixel;
    const FVector Door = Head - X * 13 - Y * 248;
    const float Phase = Cell * 2.39996f;
    const float Spill = Alpha * (.092f + .021f * FMath::Sin(3.1f * Time + Phase));
    Light.Disc(Door + Y * 43, X * 34, Y * 54, FLinearColor(1, .43, .085, Spill), FLinearColor::Transparent);
    Light.Disc(Door - FVector::ForwardVector * 10 + FVector::UpVector * 2, X * 89, FVector::ForwardVector * (121 * Pixel),
               FLinearColor(1, .46, .11, Spill), FLinearColor::Transparent);

    for (int32 J = 0; J < 2; ++J)
    {
        const FVector Lamp = Head + X * (J ? 30 : -72) - Y * 178;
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
        // The graveyard and manor light their own arches in facade coordinates.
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

// Project the bottom strip onto the tile. Sprite alpha follows each boot, hoof or foundation edge.
void DrawSpriteContact(FSurface& Layer, const FAtlasRect& R, FVector Base, FVector Eye, FVector Up,
                       double GroundZ, float W, float H, float Band, float SpreadWidth, float Alpha, bool Mirror)
{
    if (Alpha <= 0 || Eye.Z <= Base.Z + Band)
        return;
    const double Crop = (R.Size.Y - 1) * (1 - Band / H);
    const auto Strip = R.Part(0, Crop, R.Size.X, R.Size.Y - Crop);
    auto Contact = [&](float Spread, float Opacity)
    {
        const int32 First = Layer.P.Num();
        Layer.Plate(Base - Up * Spread, Right * (W + 2 * Spread), Up * Band, Strip, FLinearColor::Transparent,
                    Mirror, FLinearColor(.004f, .002f, .009f, Alpha * Opacity));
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

// Rotating about the centre keeps cropped fragments registered with their source pixels.
void Stamp(FSurface& Surface, const FAtlasRect& Rect, FVector Center, FVector Up, FVector2D Size,
           float Radians, FLinearColor Tint, bool Flip = false)
{
    float Sin, Cos;
    FMath::SinCos(&Sin, &Cos, Radians);
    const FVector Axis = (Right * Cos + Up * Sin) * Size.X;
    const FVector Height = (Up * Cos - Right * Sin) * Size.Y;
    Surface.Plate(Center - Height * .5, Axis, Height, Rect, Tint, Flip);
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

void DrawShatter(FSurface& Ink, FSurface& Mask, FSurface& Glow, const FUnitPicture& Picture,
                 FVector Center, FVector Up, FVector Look, float Scale, int32 Serial, int32 AgeMs)
{
    const auto& Frame = Picture.Frame;
    const float Pixel = Picture.PixelScale * Scale, Size = Picture.Size * Scale;
    if (AgeMs < 100)
    {
        // Hold the last visible frame until melee contact, without bringing the soldier back into Army.
        Stamp(Ink, Frame, Center, Up, Frame.Size * Pixel, 0, FLinearColor::White, Picture.Mirrored);
        if (AgeMs < 0)
            return;
        Stamp(Mask, Frame, Center - Look, Up, Frame.Size * Pixel, 0, FLinearColor(1, 1, 1, .9), Picture.Mirrored);
        if (AgeMs < 90)
        {
            static const FVector2D Points[] = {{-7, 29}, {2, 18}, {12, 23}, {4, 8}, {15, -10},
                                               {1, -3}, {-9, -27}, {-5, -4}, {-19, 5}, {-6, 10}};
            const FLinearColor White(.92, .96, .91, .92);
            const int32 First = Glow.Add(Center, White);
            for (const auto& P : Points)
                Glow.Add(Center + (Right * P.X + Up * P.Y) * Size, White);
            for (int32 J = 0; J < UE_ARRAY_COUNT(Points); ++J)
                Glow.Face(First, First + 1 + J, First + 1 + (J + 1) % UE_ARRAY_COUNT(Points));
        }
    }
    for (int32 I = 0; I < 6; ++I)
    {
        FDeathShard Piece;
        if (!Piece.Sample(Serial, I, Frame.Size.IntPoint(), Picture.Mirrored, AgeMs))
            continue;
        const auto& Box = Piece.Crop;
        const auto Part = Frame.Part(Box.Min.X, Box.Min.Y, Box.Width(), Box.Height());
        const FVector2D Local = FVector2D(Box.Min) + Part.Size * .5 - Frame.Size * .5;
        const FVector2D Offset = Piece.Travel * Size +
            FVector2D(Picture.Mirrored ? -Local.X : Local.X, -Local.Y) * Pixel;
        const float Dim = Piece.Brightness;
        Stamp(Ink, Part, Center + Right * Offset.X + Up * Offset.Y, Up, Part.Size * Pixel, Piece.Radians,
              FLinearColor(Dim, Dim, Dim, Piece.Opacity), Picture.Mirrored);
    }
}

// Work in units of the visible building width. Keep the last atlas frame through
// the ownership change so the roof can fall behind the fire and dust.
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
        const float H = Size * (1 - Drop);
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
                     FVector Foot, FVector Up, float Scale, const FHitVisual& Hit, float ArtOpacity)
{
    FRandomStream Stream(uint32(Hit.Event->To) + uint32(Hit.Event->Tick) * 7919u);
    const float X = (Stream.FRand() < .5f ? -1 : 1) * Stream.FRandRange(35, 58);
    const float Height = Stream.FRandRange(72, 112);
    static const FColor Colors[] = {{190, 186, 208}, {144, 138, 166}, {104, 96, 130}, {174, 168, 194}};
    for (int32 I = 0; I < 7; ++I)
    {
        const bool Dust = I >= 5;
        const float Delay = Dust ? (I - 5) * .025f : Stream.FRandRange(0, .025f);
        const float Life = Dust ? Stream.FRandRange(.45f, .58f) : Stream.FRandRange(.54f, .62f);
        const float X0 = X + Stream.FRandRange(-20, 20);
        const float Y0 = Height + Stream.FRandRange(-18, 18) - (Dust ? 18 : 0);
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
                     FVector Ground, FVector Top, FVector Eye, FVector Up, FVector Look, float Width, float ArtOpacity)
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
    const auto Point = [&](double X, double Y) { return Top + (Right * (X - 128) - Up * Y) * Scale; };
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
    Polish(.01f, Point(54, 183), Point(75, 163), Point(86, 191), Point(105, 172));
    Polish(.09f, Point(62, 154), Point(143, 176), Point(55, 70), Point(125, 110));
    Polish(.18f, Point(135, 109), Point(176, 87), Point(147, 151), Point(195, 140));
    Polish(.26f, Point(178, 163), Point(208, 159), Point(199, 183), Point(231, 176));
    Polish(.36f, Point(62, 64), Point(129, 103), Point(91, 51), Point(174, 81));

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
    Glint(.24f, .34f, 76, 162, 34);
    Glint(.40f, .36f, 205, 157, 30);
    Glint(.52f, FTileVisual::MineUpgradeDuration - .52f, 129, 106, 55);
}

FString Key(const FUnitSpec& Card, int32 Action, int32 Frame)
{
    return FString::Printf(TEXT("battleunits/%s/%s/%d"), *Card.Dir, *Card.Action(Action), Frame + 1);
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
    // Fresh editor shader maps can otherwise draw the whole sprite quad with
    // the default checker material. Cooked builds already include these maps.
#if WITH_EDITOR
    if (Core && Coverage)
    {
        Core->EnsureIsComplete();
        Coverage->EnsureIsComplete();
    }
#endif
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
        Names = {WoodArrow, IronArrow, PoisonBubble, MarshSkull, SunkenSkull, BurnFlameA, BurnFlameB,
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
        FAngelPaint::AddArt(Names);
    TMap<FString, FVector2D> Offsets;
    TMap<FString, FString> HighResolution;
    TMap<FString, FMotionFrame> MotionFrames;
    auto AddClips = [&](const FUnitSpec& C, const FBodyMotion* Skin = nullptr)
    {
        const auto Dir = FString(TEXT("battleunits")) / C.Dir;
        FString Info;
        // A registered set has its own foot pivot. Never mix these frames with the
        // older tightly cropped tracks, even if just one skill frame is missing.
        const FString Registered = Dir / TEXT("frames137");
        const auto AddRegisteredSet = [&]() -> bool
        {
            FRow Set;
            float Density = 0, EffectScale = 0;
            const FRow* Actions = nullptr;
            const TArray<TSharedPtr<FJsonValue>>* Pivot = nullptr;
            if (!FFileHelper::LoadFileToString(Info, *(Root / Registered / TEXT("animation.json"))) ||
                !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Info), Set) || !Set ||
                !Set->TryGetNumberField(TEXT("density"), Density) || !(Density > 0) ||
                !Set->TryGetNumberField(TEXT("effectScale"), EffectScale) || !(EffectScale > 0) ||
                !Set->TryGetObjectField(TEXT("actions"), Actions) ||
                !Set->TryGetArrayField(TEXT("pivot"), Pivot) || Pivot->Num() != 2)
                return false;
            const FVector2D Foot((*Pivot)[0]->AsNumber(), (*Pivot)[1]->AsNumber());
            TMap<FString, FMotionFrame> Frames;
            for (int32 K = 0; K < 3 + C.SkillClips.Num(); ++K)
            {
                const FString Action = C.Action(K);
                const FRow* Track = nullptr;
                const TArray<TSharedPtr<FJsonValue>> *Boxes = nullptr, *Times = nullptr;
                if (C.Ends(K).IsEmpty())
                    continue;
                if (!(*Actions)->TryGetObjectField(Action, Track) ||
                    !(*Track)->TryGetArrayField(TEXT("frameCropBoxes"), Boxes) || Boxes->Num() != C.Ends(K).Num() ||
                    !(*Track)->TryGetArrayField(TEXT("durationMs"), Times) || Times->Num() != C.Ends(K).Num())
                    return false;
                // Some charge trails extend behind the rider and finish in front.
                // A clip may shift its registration window without shifting the feet.
                FVector2D ClipFoot = Foot;
                const TArray<TSharedPtr<FJsonValue>>* OriginPx = nullptr;
                if ((*Track)->TryGetArrayField(TEXT("canvasOrigin"), OriginPx))
                {
                    if (OriginPx->Num() != 2)
                        return false;
                    ClipFoot -= FVector2D((*OriginPx)[0]->AsNumber(), (*OriginPx)[1]->AsNumber());
                }
                // The pivot and action offset are in 137-unit design space. A
                // whole action uses one texel density, capped by its source art.
                float ClipDensity = Density;
                if ((*Track)->HasField(TEXT("density")) &&
                    !(*Track)->TryGetNumberField(TEXT("density"), ClipDensity))
                    return false;
                if (!FMath::IsFinite(ClipDensity) || ClipDensity <= 0 || ClipDensity > 4.f)
                    return false;
                const int32 RasterSize = FMath::RoundToInt(137.f * ClipDensity);
                const FVector2D PixelFoot = ClipFoot * ClipDensity;
                int32 End = 0;
                for (int32 F = 0; F < Times->Num(); ++F)
                {
                    const auto& Box = (*Boxes)[F]->AsArray();
                    if (Box.Num() != 4)
                        return false;
                    const FIntRect Bounds(Box[0]->AsNumber(), Box[1]->AsNumber(), Box[2]->AsNumber(), Box[3]->AsNumber());
                    if (Bounds.Min.X < 0 || Bounds.Min.Y < 0 || Bounds.Max.X > RasterSize || Bounds.Max.Y > RasterSize ||
                        Bounds.Width() <= 0 || Bounds.Height() <= 0)
                        return false;
                    const FString File = Registered / Action / FString::FromInt(F + 1);
                    End += (*Times)[F]->AsNumber();
                    if (End != C.Ends(K)[F] || !FPaths::FileExists(Root / (File + TEXT(".png"))))
                        return false;
                    // The PNG is already tight. Translate the common foot pivot into
                    // file coordinates without recentering the pose or cropping twice.
                    Frames.Add(Key(C, K, F), FMotionFrame{File, FIntRect(0, 0, Bounds.Width(), Bounds.Height()),
                               PixelFoot - FVector2D(Bounds.Min), ClipDensity, EffectScale});
                }
            }
            float MinDensity = 4.f, MaxDensity = 0.f;
            for (const auto& Frame : Frames)
            {
                MinDensity = FMath::Min(MinDensity, Frame.Value.Density);
                MaxDensity = FMath::Max(MaxDensity, Frame.Value.Density);
            }
            UE_LOG(LogTemp, Display, TEXT("Battle art %s: %d trimmed frames, density %.3f-%.3f, FX scale %.3f"),
                   *C.Dir, Frames.Num(), MinDensity, MaxDensity, EffectScale);
            for (const auto& Frame : Frames)
                Names.Add(Frame.Key);
            MotionFrames.Append(MoveTemp(Frames));
            return true;
        };
        if (FPaths::FileExists(Root / Registered / TEXT("animation.json")))
        {
            if (AddRegisteredSet())
                return;
            UE_LOG(LogTemp, Warning, TEXT("Incomplete 137x137 set for %s, using previous art"), *C.Dir);
        }
        if (Skin)
        {
            for (const auto& Track : Skin->Poses)
                for (const auto& Pose : Track)
                {
                    Names.Add(Pose.Key);
                    MotionFrames.Add(Pose.Key, Pose);
                }
            return;
        }
        TSharedPtr<FJsonObject> Clip;
        if (FFileHelper::LoadFileToString(Info, *(Root / Dir / TEXT("animation.json"))))
            FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Info), Clip);
        for (int32 K = 0; K < 3 + C.SkillClips.Num(); ++K)
        {
            const FString Action = C.Action(K);
            const int32 Count = C.Ends(K).Num();
            const TArray<TSharedPtr<FJsonValue>>*Boxes = nullptr, *OriginPx = nullptr;
            FRow Spec;
            if (K >= 3)
            {
                FRow Sidecar;
                if (FFileHelper::LoadFileToString(Info, *(Root / Dir / Action / TEXT("animation.json"))) &&
                    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Info), Sidecar))
                    Spec = Sidecar->GetObjectField(TEXT("clip"));
            }
            else if (Clip && Clip->HasField(TEXT("actions")) && Clip->GetObjectField(TEXT("actions"))->HasField(Action))
                Spec = Clip->GetObjectField(TEXT("actions"))->GetObjectField(Action);
            if (Spec)
            {
                Spec->TryGetArrayField(TEXT("frameCropBoxes"), Boxes);
                Spec->TryGetArrayField(TEXT("canvasOrigin"), OriginPx);
            }
            // Switch a whole action at once, so a missing frame cannot change scale mid-run.
            FString HD;
            for (const TCHAR* Tier : {TEXT("hd3"), TEXT("hd")})
            {
                const FString Candidate = Dir / Tier / Action;
                int32 Found = 0;
                while (Found < Count &&
                       FPaths::FileExists(Root / Candidate / FString::Printf(TEXT("%d.png"), Found + 1)))
                    ++Found;
                if (Found > 0 && Found == Count)
                {
                    HD = Candidate;
                    break;
                }
            }
            for (int32 F = 0; F < Count; ++F)
            {
                const FString Name = Key(C, K, F);
                Names.Add(Name);
                if (!HD.IsEmpty())
                    HighResolution.Add(Name, HD / FString::FromInt(F + 1));
                if (Boxes && Boxes->IsValidIndex(F))
                {
                    const auto& Box = (*Boxes)[F]->AsArray();
                    const double OX = OriginPx ? (*OriginPx)[0]->AsNumber() : 0;
                    const double OY = OriginPx ? (*OriginPx)[1]->AsNumber() : 0;
                    Offsets.Emplace(Name, FVector2D(OX + (Box[0]->AsNumber() + Box[2]->AsNumber()) * .5 - 38,
                                                    38 - OY - (Box[1]->AsNumber() + Box[3]->AsNumber()) * .5));
                }
            }
        }
    };
    for (const auto& C : G.Cards)
    {
        if (GMOnly)
        {
            if (C.AdvancedSpec.Dir != C.Dir)
                AddClips(C.AdvancedSpec);
            continue;
        }
        Names.Add(AbbeyCamp(C.Id));
        Names.Add(AbbeyCamp(C.Id, 2));
        AddClips(C);
        if (C.AdvancedMotion)
        {
            // Keep the original motion keys and timing for the HUD and simulation.
            FUnitSpec Skin{};
            Skin.Dir = C.AdvIdle.Dir / TEXT("decay");
            for (int32 K = 0; K < 3; ++K)
                Skin.Frames[K] = C.AdvancedMotion->Ends[K];
            AddClips(Skin, C.AdvancedMotion.Get());
        }
    }
    if (GMOnly && Names.IsEmpty())
        return true;
    if (!GMOnly)
    {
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
        const auto* HD = HighResolution.Find(Path);
        Src.Pose = MotionFrames.Find(Path);
        const FString& File = Src.Pose ? Src.Pose->Key : HD ? *HD : Path;
        auto& Bytes = Src.Encoded;
        if (!FFileHelper::LoadFileToArray(Bytes, *(Root / (File + TEXT(".png")))) || Bytes.Num() < 24 ||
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
        if (Src.Pose)
        {
            // Trim only transparent margins when packing. The authored ground pivot stays fixed.
            if (Src.Pose->Box.Max.X > int32(W) || Src.Pose->Box.Max.Y > int32(H))
                return false;
            Src.Width = Src.Pose->Box.Width();
            Src.Height = Src.Pose->Box.Height();
        }
        if (Path == TEXT("battleunits/gargoyle/idle/1") || Path == TEXT("battleunits/gargoyle_v2/idle/1"))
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
        const FIntPoint Crop = S.Pose ? S.Pose->Box.Min : FIntPoint::ZeroValue;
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
            if (const auto* HD = HighResolution.Find(S.Name))
                Region.Density = HD->Contains(TEXT("/hd3/")) ? 3.f : 2.f;
            if (auto* Offset = Offsets.Find(S.Name))
                Region.Offset = *Offset;
            if (S.Pose)
            {
                Region.Density = S.Pose->Density;
                Region.EffectScale = S.Pose->EffectScale;
                const auto Pivot = S.Pose->Pivot - FVector2D(Crop.X, Crop.Y);
                const double BodyCenter = S.Name.StartsWith(TEXT("battleunits/death_knight/")) ? 52. : 38.;
                Region.Offset = FVector2D((S.Width * .5 - Pivot.X) / Region.Density,
                                          (Pivot.Y - S.Height * .5) / Region.Density - BodyCenter);
            }
            Region.Opaque.SetNumUninitialized(S.Width * S.Height);
        }
        else if (S.Name.StartsWith(TEXT("buildings/abbey/")))
            Region.BuildingBodyFraction = AbbeyBodyFraction(Img.AsBGRA8().GetData(), Img.SizeX, Img.SizeY);
        for (int32 Line = 0; Line < S.Height; ++Line)
        {
            const uint8* Row = Img.RawData.GetData() + ((Line + Crop.Y) * Img.SizeX + Crop.X) * 4;
            FMemory::Memcpy(Pixels.GetData() + ((Y + Line) * AtlasSize + X) * 4, Row, S.Width * 4);
            if (Region.Opaque.Num())
                for (int32 I = 0; I < S.Width; ++I)
                    Region.Opaque[Line * S.Width + I] = Row[I * 4 + 3] >= 64;
        }
        if (S.Statue)
            FGargoylePaint::Carve(reinterpret_cast<FColor*>(Pixels.GetData()) + Y * AtlasSize + X,
                AtlasSize, S.Width, S.Height, S.Name.Contains(TEXT("gargoyle_v2/")));
    }
    Flush();
    // Use the already decoded pick masks once per run clip. Include the individual crop and anchor
    // of each pose so neither the choice of HD tier nor the transparent padding affects its height.
    for (const auto& Card : G.Cards)
    {
        const auto& C = Card.Spec(GMOnly ? EUnitForm::Advanced : EUnitForm::Base);
        if (C.Flying || C.Frames[1].IsEmpty() || (GMOnly && C.Dir == Card.Dir))
            continue;
        TArray<FVector2D> Heights;
        for (int32 F = 0; F < C.Frames[1].Num(); ++F)
        {
            const auto& R = Regions.FindChecked(Key(C, 1, F));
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
            const double Top = 38 + R.Offset.Get(C.Offset[1]).Y + R.Size.Y * .5 / R.Density;
            Heights.Emplace(Top - Sum / Count / R.Density, Top - Bottom / R.Density);
        }
        if (Heights.Num() == C.Frames[1].Num())
            RunHeights.FindOrAdd(C.Dir).Measure(Heights);
    }
    Art.Append(MoveTemp(Regions));
    UE_LOG(LogTemp, Display, TEXT("%s: %d sprites in %d pages, %d native HD frames, %.2f MiB"),
           GMOnly ? TEXT("GM") : TEXT("Board"), Sources.Num(), NextY.Num(),
           HighResolution.Num() + MotionFrames.Num(), AtlasBytes / 1048576.);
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
    if (Mobile && !GMArtReady.IsSet() && Game.Deck[0].ContainsByPredicate([&Game](int32 Card)
        {
            return Game.Cards.IsValidIndex(Card) &&
                   Game.Cards[Card].BattleForm(0, EUnitForm::Standard) == EUnitForm::Advanced;
        }))
        LoadAdvancedArt(Game);
    if (!LoadCourtyard(Game.MapId == SunkenPassId))
        return false;
    Sun->SetVisibility(!Mobile);
    Sun->SetIntensity(2.65f);
    Sun->SetLightColor(bSunkenPass ? FLinearColor(1, .96, .90) : FLinearColor(.82, .89, 1));
    Figures->SetCastShadow(!Mobile);
    Cols = Game.Cols;
    Rows = Game.Rows;
    bLegacy = !Game.Horizontal;
    Centers.Reset();
    March.Reset();
    Pictures.Reset();
    IceShatters.Reset();
    TileVisuals.Init(FTileVisual{}, Game.Tiles.Num());
    bGroundDirty = true;
    TMap<int32, FVector> LightPos;
    TMap<int32, int32> Count;
    for (int32 I = 0; I < Game.Tiles.Num(); ++I)
    {
        int32 R = I / Cols, C = I % Cols;
        const auto& Tile = Game.Tiles[I];
        // Keep the risers low enough for the camera to see the row behind them.
        const double Z = Tile.Terrain == 104 ? IceHeight : Tile.Terrain == 102 ? WaterHeight : Tile.Terrain ? -.6 :
                         .65 * FMath::Sin(C * 1.13 + R * .52) + .45 * FMath::Cos(R * 1.58 - C * .46);
        FVector Point(((Rows - 1) * .5 - R) * StepY(), (C - (Cols - 1) * .5 + (R % 2) * .5 - .25) * StepX(), Z);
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
    MaxPan = Span() * .5;
    ResetView();
    Landscape(Game);
    return true;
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
    Post.BloomIntensity = Mobile ? 0 : .68f;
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
    constexpr double Slope = 98. / 168.;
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
            FMath::Abs(Local.X) > 65.334 + FMath::Abs(Direction.X) * Depth)
            continue;
        if (T < SeamDistance && FMath::Abs(Local.Y) <= 56 &&
            FMath::Abs(Local.X) + FMath::Abs(Local.Y) * Slope <= 65.334)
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
            Clip(Local.X + Local.Y * Slope, Direction.X + Direction.Y * Slope, 65.334 * RimRadius) &&
            Clip(Local.X - Local.Y * Slope, Direction.X - Direction.Y * Slope, 65.334 * RimRadius) &&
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
    auto P = Hex[Index % 6];
    return bLegacy ? FVector(-P.X, -P.Y, 0) : FVector(-P.Y, P.X, 0);
}

FVector AZTable::ImpactPoint(const FImpact& Event) const
{
    if (const auto* Picture = Pictures.Find(Event.Target))
        return Picture->Foot + Up * Picture->BodyHeight;
    return Centers[Event.To] + Up * 38;
}

void AZTable::DrawCellOutline(FSurface& Layer, const FCellOutline& Outline) const
{
    // Keep the stroke on the tile plane so the masked building and unit pixels occlude it.
    const FVector Center = Centers[Outline.Cell] + FVector::UpVector;
    if (Outline.Cue == ECellCue::Highlight)
    {
        const auto Fill = Outline.Color.CopyWithNewOpacity(.36f);
        const int32 Mid = Layer.Add(Center, Fill);
        for (int32 K = 0; K < 6; ++K)
            Layer.Add(Center + Corner(K) * Outline.Radius, Fill);
        for (int32 K = 0; K < 6; ++K)
            Layer.Face(Mid, Mid + K + 1, Mid + (K + 1) % 6 + 1);
    }
    const FVector Eye = Aim - Look * Range;
    // Selection and GM placement use a round footprint, distinct from a buildable lot.
    constexpr int32 CircleSegments = 32;
    const bool Round = Outline.Cue == ECellCue::Target;
    const int32 Count = Round ? CircleSegments : 6;
    FVector Points[CircleSegments];
    FVector2D Pixels[CircleSegments], Normals[CircleSegments];
    for (int32 I = 0; I < Count; ++I)
    {
        const double Angle = I * UE_TWO_PI / CircleSegments;
        const FVector Offset = Round ? FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * 54. : Corner(I);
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

void AZTable::Frame(const FBattle& G, float Fraction, int32 Selected, TConstArrayView<FCellOutline> CellOutlines)
{
    // Desktop, GM overrides and replay units can still request this atlas on demand.
    if (!GMArtReady.IsSet() && (G.GMUsed || G.Army.ContainsByPredicate(
        [](const FSoldier& U) { return U.Form == EUnitForm::Advanced; }) || G.TerminalAttacks.ContainsByPredicate(
        [](const FTerminalAttack& E) { return E.Unit.Form == EUnitForm::Advanced; })))
    {
        LoadAdvancedArt(G);
    }
    const bool UseGMArt = GMArtReady.Get(false);
    March.Advance(G, Centers);
    const float AlphaStep = FMath::Clamp(Fraction * BattleTime::Hz, 0.f, 1.f);
    // GM placement can change a tile while the simulation clock is stopped.
    const double Now = GetWorld()->GetTimeSeconds();
    const float Time = (G.Tick + BattleTime::Countdown) * BattleTime::Seconds + Fraction;
    Ground(G, Now, Time);
    const int32 NowMs = G.Tick * BattleTime::Ms + FMath::RoundToInt(Fraction * 1000);
    TMap<int32, FHitVisual> UnitHits, SiteHits;
    for (const auto& E : G.Impacts)
    {
        if (E.Target != INDEX_NONE)
            UnitHits.FindOrAdd(E.Target).Observe(E, NowMs);
        else if (E.Tick >= G.Tiles[E.To].BuiltTick)
            SiteHits.FindOrAdd(E.To).Observe(E, NowMs);
    }
    FSurface Shadow, Sparks, Accents;
    // Draw ownership first so the interactive gold outlines stay readable.
    for (int32 I = 0; I < TileVisuals.Num(); ++I)
    {
        if (G.Tiles[I].Terrain)
            continue;
        if (const auto Mark = TileVisuals[I].CaptureMark(Now, bSunkenPass, G.Tiles[I].InitialSide))
            DrawCaptureMark(Shadow, Sparks, I, *Mark);
    }
    for (const auto& Outline : CellOutlines)
        DrawCellOutline(Shadow, Outline);
    TArray<FSurface> Planes, Echo, Outlines, Troops;
    Troops.SetNum(Paint.Num());
    Outlines.SetNum(Rim.Num());
    Planes.SetNum(Paint.Num());
    Echo.SetNum(Paint.Num());
    const FVector Eye = Aim - Look * Range;
    // A large sprite can reach across a terrace. Pull its plane up the view
    // rays so an adjacent tile cannot slice the hand off. Matching the size
    // to depth preserves the projected pivot, motion and alpha hit mask.
    auto Clearance = [&](FVector Point, double Floor)
    {
        return Floor <= Point.Z || Floor >= Eye.Z ? 1. : (Eye.Z - Floor) / (Eye.Z - Point.Z);
    };
    const int32 SubMs = NowMs - G.Tick * BattleTime::Ms;
    auto LiftOf = [&](const FSoldier& U, bool Flying)
    {
        return Flying ? 18 + 4 * FMath::Sin(U.MotionMs(G.Tick, SubMs) * .003f + U.Serial * 2.4f) : 0.f;
    };
    auto Cast = [&](FVector Foot, float W, float H, const FArtRegion& Rect, FLinearColor Color, bool Flip,
                    FVector2D Offset, double Floor = -1.e6, float Flash = 0.f, bool Building = false)
    {
        auto Base = Foot + Up * Offset.Y + Right * Offset.X;
        const bool Opaque = Color.A >= 1;
        const double Scale = Clearance(Base, Floor);
        const FVector VisibleBase = Base + (Eye - Base) * (1. - Scale);
        if (Building)
            DrawSpriteContact(Echo[Rect.Page], Rect, Base, Eye, Up, Foot.Z - .5, W, H,
                              FMath::Min(H * .45f, W * .38f), W, Color.A, Flip);
        const auto Lower = (Color * (Building ? .54f : .85f)).CopyWithNewOpacity(Color.A);
        const bool Unit = Opaque && !Building && UnitCore[Rect.Page];
        auto& Layer = Unit ? Troops : (Opaque ? Planes : Echo);
        Layer[Rect.Page].Plate(VisibleBase, Right * W * Scale, Up * H * Scale, Rect, Color, Flip, Lower);
        if (Flash > 0)
            Outlines[Rect.Page].Plate(VisibleBase - Look, Right * W * Scale, Up * H * Scale, Rect,
                                      FLinearColor(1, .94, .82, Flash), Flip);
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
    // Only a successful spawn has a live arrival pose. Full and blocked camps stay idle.
    TMap<int32, int32, TInlineSetAllocator<4>> CampArrivals;
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        const int32 Age = March[I].SpawnAgeMs(NowMs);
        if (Age < 0 || Age >= FMarchPose::SpawnDurationMs)
            continue;
        const auto& U = G.Army[I];
        if (U.HP <= 0 || !G.Tiles.IsValidIndex(U.Home))
            continue;
        const auto& Home = G.Tiles[U.Home];
        if (Home.Site == ESite::Camp && Home.Side == U.Side && Home.Card == U.Card)
            CampArrivals.Add(U.Home, Age);
    }
    DrawBraziers(Sparks, Time);
    const auto& Skull = Art.FindChecked(MarshSkull);
    const auto& Sunken = Art.FindChecked(SunkenSkull);
    for (int32 I = 0; I < Centers.Num(); ++I)
    {
        auto& T = G.Tiles[I];
        FVector P = Centers[I];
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
            if (!Mobile && T.Terrain)
            {
                // Reflected light spills onto the neighbouring stone.
                const float Spill = (T.Terrain == 103 ? .055f : .012f) * (1 + .21f * FMath::Sin(Time * 2 + I));
                Sparks.Disc(P + FVector(0, 0, 29), Right * 162, FVector::ForwardVector * 162,
                            FLinearColor(Tint.R, Tint.G, Tint.B, Spill), FLinearColor::Transparent, 16);
            }
            if (T.Terrain == 104)
            {
                for (int32 J = 0; J < (Mobile ? 5 : 12); ++J)
                {
                    float Phase = Time * (1.3f + J * .17f) + I * 64 + J * 37;
                    float Alpha = FMath::Pow(FMath::Max(0.f, FMath::Sin(Phase)), 2.f);
                    FVector Spot =
                        P + FVector(FMath::Sin(float(I + 13 * J)) * 33, FMath::Cos(float(I * 2 + J)) * 39, 6.);
                    Sparks.Disc(Spot, Right * 4.3, Up * 1.3, FLinearColor(.6, .95, 1, Alpha * .54f), FLinearColor(.1, .5, .9, 0),
                                6);
                }
            }
            if (!Mobile && (T.Terrain == 103 || T.Terrain == 101))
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
        const float ColumnStep = (bLegacy ? StepY() : StepX()) * FMath::Lerp(1.f, .64f, BuildAmount());
        auto& Visual = TileVisuals[I];
        const float UpgradeAge = Visual.UpgradeAge(T, Now, Time);
        // A castle defeat stops simulation ticks immediately.
        const float Fall = Visual.CollapseAge(T, G.Winner == -2 ? Time : Now);
        if (Fall >= 0)
            DrawCollapse(Visual, Echo, Sparks, Shadow, Art.FindChecked(TEXT("buildings/fx/debris")),
                         Art.FindChecked(TEXT("buildings/fx/smoke")), P + FVector(-32,0,1), Up,
                         ColumnStep * (T.Site == ESite::Castle ? .94f : .90f), Fall, I, Mobile);
        if (T.Site == ESite::Empty || T.HP <= 0)
            continue;
        const FString SiteArt = AbbeySite(G, T);
        const auto& Rect = Art.FindChecked(SiteArt);
        // Cocos BuildingVisual: base anchored, fade in, cubic overshoot, quadratic settle.
        const float Age = T.BuiltTick < 0 ? 10.f : (G.Tick - T.BuiltTick) * BattleTime::Seconds + Fraction;
        const bool Legendary = T.Site == ESite::Camp && G.Cards[T.Card].Rank == 4;
        const float Phase = FMath::Clamp(Age / .48f, 0.f, 1.f);
        const float Grow = Phase < .65f ? 1.12f - .5f * FMath::Pow(1 - Phase / .65f, 3.f)
                                        : 1.f + .12f * FMath::Square((1 - Phase) / .35f);
        const float Alpha = FTileVisual::BuildingOpacity(T, G.Army, Phase);
        if (Age < (Legendary ? 1.28f : .48f))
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
        const bool AngelColumn = T.Site == ESite::Camp && T.HP > 0 && T.Level >= 2 && G.Cards[T.Card].Id == 1008;
        const bool Impact = UpgradeAge >= 0 && T.Site != ESite::Mine && !AngelColumn;
        const auto Upgrade = Impact ? FBuildingImpact::Sample(UpgradeAge) : FBuildingImpact{};
        // Keep the anchor and building proportions while exposing the row behind.
        const auto Layout = AbbeyLayout(T, ColumnStep, Rect.BuildingBodyFraction, Grow * Upgrade.Pulse);
        Visual.Facade = Rect;
        Visual.CanvasRatio = Layout.Canvas / Layout.Width;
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
        auto Head = Cast(Foot, W, H, Rect, Hue, T.Side != 0,
                         {Hit.BuildingShake() * Layout.Width / 256, H * (FootRatio - 1)}, -1.e6, Flash, /*Building=*/true);
        // Keep labels and health bars stationary during the short scale bounce.
        const float BaseHeight = AbbeyLayout(T, ColumnStep, Rect.BuildingBodyFraction, Grow).Canvas;
        Buildings.Add({Foot, Foot + Up * (BaseHeight * FootRatio), I, Hit.Pending});
        if (T.Site == ESite::Mine)
        {
            // Let the existing upgrade burst play alone. Ease the glints back in during its tail.
            const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.87f, FTileVisual::MineUpgradeDuration, UpgradeAge);
            if (T.HP > 0 && Fade > 0)
                DrawGoldOreLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2,
                                 I, Time, Alpha * Fade * FMath::SmoothStep(.36f,.65f,Age), Mobile);
        }
        else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1003 && T.HP > 0)
        {
            const int32* Arrival = CampArrivals.Find(I);
            DrawArcheryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, Time, I,
                             Alpha, Arrival ? *Arrival : INDEX_NONE, Mobile, T.Level >= 2);
        }
        else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1005)
        {
            // Let the construction and upgrade flashes clear before relighting the furnace.
            const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.2f, .52f, UpgradeAge);
            const int32* Arrival = CampArrivals.Find(I);
            if (T.HP > 0)
                DrawFoundryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2, I,
                                 Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age),
                                 Arrival ? *Arrival : INDEX_NONE, Mobile);
        }
        else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1006 && T.HP > 0)
        {
            if (const int32* Arrival = CampArrivals.Find(I))
                DrawCavalryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, Alpha, *Arrival, Mobile, T.Level >= 2);
        }
        else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1007 && T.Level >= 2 && T.HP > 0)
        {
            const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.22f, .56f, UpgradeAge);
            const int32* Arrival = CampArrivals.Find(I);
            DrawObservatoryLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, I, Time, Alpha * Fade,
                                 Arrival ? *Arrival : INDEX_NONE, Mobile);
        }
        else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 1004)
        {
            // Leave the first flash of an upgrade clear of the ambient window light.
            const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.20f, .55f, UpgradeAge);
            if (T.HP > 0)
                DrawSanctumLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2,
                                  I, Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age), Mobile);
        }
        else if (T.Site == ESite::Camp && (G.Cards[T.Card].Id == 2001 || G.Cards[T.Card].Id == 2002 ||
                                          G.Cards[T.Card].Id == 2003))
        {
            if (T.HP > 0)
            {
                const auto& Smoke = Art.FindChecked(TEXT("buildings/fx/smoke"));
                const int32* Arrival = CampArrivals.Find(I);
                const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.20f, .52f, UpgradeAge);
                const auto Draw = G.Cards[T.Card].Id == 2003 ? DrawGraveyardLight :
                                  G.Cards[T.Card].Id == 2002 ? DrawOssuaryMist : DrawCryptLight;
                Draw(Sparks, Echo[Smoke.Page], Smoke, Head - Look * 1.5, Up, H, T.Side != 0,
                     T.Level >= 2, I, Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age),
                     Arrival ? *Arrival : INDEX_NONE, Mobile);
            }
        }
        else if (T.Site == ESite::Camp && G.Cards[T.Card].Id == 2004)
        {
            if (T.HP > 0)
            {
                const int32* Arrival = CampArrivals.Find(I);
                const float Fade = UpgradeAge < 0 ? 1.f : FMath::SmoothStep(.20f, .52f, UpgradeAge);
                DrawRoostLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, T.Level >= 2,
                               I, Time, Alpha * Fade * FMath::SmoothStep(.25f, .48f, Age),
                               Arrival ? *Arrival : INDEX_NONE, Mobile);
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
                               Arrival ? *Arrival : INDEX_NONE, Mobile);
            }
        }
        else if (SiteArt == Barracks || SiteArt == HeavyBarracks)
            DrawBarracksLight(Sparks, Head - Look * 1.5, Up, H, T.Side != 0, I, Time, Alpha, Mobile);
        else
            DrawBuildingLight(Sparks, Foot, H, Time, Alpha);
        if (Hit.AgeMs < 650 && T.HP > 0)
            DrawBuildingHit(Echo, Art.FindChecked(TEXT("buildings/fx/debris")), Art.FindChecked(TEXT("buildings/fx/smoke")),
                            Foot - Look * 4, Up, W / 256, Hit, Alpha);
        if (AngelColumn)
        {
            const auto& Atlas = Art.FindChecked(TEXT("buildings/angel_cloud/upgrade_column"));
            DrawAngelColumn(Echo[Atlas.Page], Atlas, Time, Head, Up, Look, W, T.Side != 0, Alpha);
            const int32* Arrival = CampArrivals.Find(I);
            DrawSeraphLight(Sparks, Head - Look * 2.5, Up, H, T.Side != 0, I, Time, Alpha, UpgradeAge,
                            Arrival ? *Arrival : INDEX_NONE, Mobile);
        }
        else if (Impact)
        {
            // Lift the wave above neighboring terraces along the view rays. Its projected hex stays fixed.
            double Floor = P.Z;
            for (int32 Neighbor : T.Adjacent)
                Floor = FMath::Max(Floor, Centers[Neighbor].Z);
            const double Scale = Clearance(P, Floor + 1.);
            DrawUpgradeWave(Art, Echo, Upgrade, P + (Eye - P) * (1. - Scale),
                            (Corner(1) - Corner(5)) * (FaceRadius * Scale), Corner(0) * (2 * FaceRadius * Scale));
            DrawUpgradeLight(Art, Echo, I, UpgradeAge, Upgrade, Head, Up, Look, W, H, Alpha);
        }
        else if (T.Site == ESite::Mine && UpgradeAge >= 0)
        {
            const auto& Ring = Art.FindChecked(TEXT("buildings/fx/spawn_ring"));
            DrawMineUpgrade(Sparks, Shadow, Echo[Ring.Page], Ring, UpgradeAge, P, Head, Eye, Up, Look, W, Alpha);
        }
    }
    const auto& HitSheet = Art.FindChecked(TEXT("textures/unit_hit/unit_hit_atlas"));
    const FGargoylePaint Gargoyles{Accents, Sparks, Right, Up, NowMs};
    const FGhostPaint Spirits{Accents, Sparks, Right, Up, NowMs, Mobile};
    const FAngelPaint Angels{Accents, Sparks, Echo, Art, Right, Up, Look, NowMs};
    for (const auto& F : G.HolyFields)
        Angels.Field(Centers[F.Cell] + FVector(0, 0, 2), NowMs - F.Start * BattleTime::Ms, F.End * BattleTime::Ms - NowMs);
    auto RevivePoint = [&](int32 Cell, int32 Side)
    {
        return Centers[Cell] + FVector(-6, Side ? 27 : -27, 3);
    };
    for (const auto& L : G.Revivals)
        Angels.Revive(RevivePoint(L.Cell, L.Side), NowMs - L.Tick * BattleTime::Ms);
    const FBlizzardPaint BlizzardPaint{Accents, Sparks, Right, Up, Mobile};
    const FMagePaint Magic{Accents, Sparks, Echo, Art.FindChecked(TEXT("battleunits/archmage_v2/effect/meteor")),
        Art.FindChecked(TEXT("textures/mage_fx/teleport_vortex")), Art.FindChecked(TEXT("textures/mage_fx/arcane_aura_ring_source")),
        Right, Up, Mobile};
    int32 Bursts = 0;
    const float UnitFactor = UnitPercent / 100.f;
    const FArtRegion* CavalryIdle[2] = {};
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
        const auto P = Pose.Foot(Centers, U, AlphaStep, Card.Flying) - Look * (Card.Angel.Enabled() ? .7 : 0.);
        const auto* Motion = G.Cards[U.Card].Motion(U.Side, U.Form);
        const auto Hit = UnitHits.FindRef(U.Serial);
        const bool Frozen = U.Frost.Frozen(G.Tick);
        // A hit pause must not rewind a new stride into the action that just finished.
        const int32 Hold = Frozen ? 0 : Pose.Moving() ? FMath::Min(Hit.HoldMs(), SubMs) : Hit.HoldMs();
        int32 AgeMs = U.Bomber.BlastAt != INDEX_NONE
            ? FMath::Clamp(Card.ImpactMs + NowMs - U.Bomber.BlastAt * BattleTime::Ms, 0, FMath::Max(0, Card.ImpactMs - 1))
            : FMath::Max(0, FMath::RoundToInt((U.AttackAge + (Frozen ? BattleTime::Seconds : Fraction)) * 1000) - Hold);
        // Preserve the visible contact and fit an extended recovery into the fixed attack window.
        // Shorter clips already end before the unit can resume travel.
        const auto& Attack = Motion ? Motion->Ends[2] : Card.Frames[2];
        const int32 Window = Card.RecoveryTicks(U.Form) * BattleTime::Ms;
        if (U.Bomber.BlastAt == INDEX_NONE && Window > 0 && !Attack.IsEmpty() && Attack.Last() > Window)
        {
            const int32 Contact = FMath::Clamp(Motion ? Motion->ImpactMs : Card.ImpactMs, 0, Window - 1);
            if (AgeMs >= Contact)
                AgeMs = AgeMs >= Window ? FMath::Max(AgeMs, Attack.Last()) :
                    Contact + int32(int64(AgeMs - Contact) * (Attack.Last() - Contact) / (Window - Contact));
        }
        const float Phase = Pose.RunPhase(FMath::Max(0.f, AlphaStep - float(Hold) / BattleTime::Ms));
        const int32 ClockMs = U.MotionMs(G.Tick, SubMs) - Hold;
        auto Frame = Card.Sample(U, Pose.Moving(), Phase, ClockMs, AgeMs);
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
        const auto* Statue = U.Petrified(G.Tick) ? Art.Find(Key(Card, 0, 0) + TEXT("_stone")) : nullptr;
        const auto& Rect = Statue ? *Statue : Art.FindChecked(Motion ? Motion->Sample(Pose.Moving(), AgeMs,
            Pose.Moving() ? int32(Phase * Motion->Ends[1].Last()) : ClockMs).Key : Key(Card, Frame.Track, Frame.Index));
        // Body size depends only on the form and the GM setting. EffectScale converts old canvas coordinates.
        const float ArtScale = Pose.Size() * UnitFactor;
        const float Size = ArtScale * Rect.EffectScale;
        const int32 SpawnAge = Pose.SpawnAgeMs(NowMs);
        if (SpawnAge >= 0 && SpawnAge < FMarchPose::SpawnDurationMs &&
            G.Tiles.IsValidIndex(U.Home) && G.Tiles[U.Home].Site == ESite::Camp)
        {
            const FVector Gate = Centers[U.Home] + FVector(-32, 0, 1) + Up * 20 - Look * 3;
            TOptional<FLinearColor> Soul;
            if (G.Cards[U.Card].Id == 2003)
                Soul = GraveyardTint(U.Form == EUnitForm::Advanced);
            else if (G.Cards[U.Card].Id == 2005)
                Soul = ManorTint(U.Form == EUnitForm::Advanced);
            DrawCampSpawn(Sparks, Echo, Art.FindChecked(TEXT("buildings/fx/spawn_ring")), Gate, Pose.SpawnPoint,
                          Up, U.Side, SpawnAge, FMath::Clamp(Size, .7f, 1.12f), Mobile, Soul);
        }
        const float PixelScale = ArtScale / Rect.Density;
        float W = Rect.Size.X * PixelScale, H = Rect.Size.Y * PixelScale;
        auto Offset = Rect.Offset.Get(Card.Origin(Frame.Track));
        if (Frame.Track == 1 && !Card.Flying && !Motion)
            if (const auto* Heights = RunHeights.Find(Card.Dir))
                Offset.Y += Heights->Offset(Phase, Frame.Index, Card.Frames[1]);
        // The death knight currently has only a mounted idle. Give it a small canter above its ground shadow.
        if (Pose.Moving() && !Card.Flying && Frame.Track == 0 && !Motion)
            Offset.Y += 1.5f * FMath::Square(FMath::Sin(PI * Phase));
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
        const float Airborne = Card.Flying ? (1.f - Pose.Angel.GroundFraction(ClockMs)) * (1 - Stone) : 0.f;
        const float Lift = LiftOf(U, Card.Flying) * Airborne;
        const float Pivot = Card.Id == 2007 ? 52.f : 38.f;
        const float BodyHeight = Pivot * Size + Lift;
        // Atlas origins are relative to the 76px foot pivot, before per-layer trimming.
        const float Aura = G.BloodAura(U);
        if (Aura > 0)
        {
            const bool Source = Card.Vampire.AuraSlot &&
                G.Cards[U.Card].BattleStars(U.RosterSide(), U.Form) >= Card.Vampire.AuraSlot;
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
        if (G.ArcaneAura(U) > 0)
            Magic.Aura(P + Up * 3 + Look * 2, Size, Time, U.Serial, Card.Id == 1007);
        const float Recoil = Frozen || U.Petrified(G.Tick) ? 0.f : Away * Hit.Recoil();
        const FVector2D Center(Direction * Offset.X * ArtScale + Recoil * Size,
            FMath::Lerp(float((Pivot + Offset.Y) * ArtScale), H * .5f, Stone) + Lift);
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
        if (Pose.Moving() && Card.Bomber.Charging(G.Cards[U.Card].BattleStars(U.RosterSide(), U.Form), U.Bomber.RunTicks))
        {
            const auto Backward = (Centers[Pose.From] - Centers[Pose.To]).GetSafeNormal();
            for (int32 J = 0; J < 3; ++J)
            {
                const float T = FMath::Frac(Time * 3.4f + J / 3.f);
                const auto Trail = P + Backward * ((10 + T * 27) * Size) + Up * (Size * (6 + J * 6));
                Sparks.Disc(Trail, Backward * (Size * 16), Up * (Size * 2.6),
                            FLinearColor(1, .54, .09, .85f * (1 - T)), FLinearColor::Transparent, 8);
            }
        }
        const bool Burning = U.Burn.Active(G.Tick) || !U.SpellBurns.IsEmpty(), Poisoned = U.Poison.Active(G.Tick);
        const auto Infection = FInfectionVisual::Sample(U.Infection, NowMs);
        auto BodyTint = Frost.BodyTint();
        if (Burning || Poisoned)
        {
            const FLinearColor Tint = Burning ? FLinearColor(1.f, .49f, .20f) : FLinearColor(.48f, .92f, .36f);
            BodyTint = FMath::Lerp(BodyTint, Tint, Frozen ? .25f : .85f);
        }
        if (Infection.Strength > 0)
            BodyTint = Infection.Tint(BodyTint, Frozen);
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
        if (Card.Id == 1006)
        {
            auto*& Idle = CavalryIdle[UseGMArt && U.Form == EUnitForm::Advanced ? 1 : 0];
            if (!Idle)
                Idle = &Art.FindChecked(Key(Card, 0, 0));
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
        if (G.Cards[U.Card].Spec(U.Form).Zombie.AuraTicks > 0)
        {
            const double K = Clearance(P, Floor);
            FPlagueVisual::Draw(Shadow, Sparks, P + (Eye - P) * (1 - K), Eye, Right, Up, Size * K, NowMs, U.Serial, Mobile);
        }
        // Clamp only the drawn portion. The full sprite remains the picking and HUD reference.
        const auto* Turn = U.ConvertedAt < 0 || U.Serial < 0 ? nullptr : G.Deaths.FindByPredicate(
            [&](const FUnitDeath& D) { return D.ConvertedSerial == U.Serial; });
        const int32 TurnAge = Turn ? NowMs - Turn->ContactMs : FUnitDeath::ConversionMs;
        const float Reveal = FZombieTurn::Reveal(TurnAge);
        if (Reveal > 0)
            DrawShadow(Pad, Footprint * FMath::Sqrt(Reveal), Airborne, ShadowAxis);
        const FVector2D BaseOffset = Center - FVector2D(0, H * .5);
        // The rear hooves sit higher in the painted pose than the front pair. Keep their
        // contact tied to the silhouette, fade it on airborne strides and skip charge trails.
        if ((Card.Id == 1005 || Card.Id == 1006) && Frame.Track < 3 && !Card.Flying)
        {
            const FVector Base = P + Up * BaseOffset.Y + Right * BaseOffset.X;
            const float Contact = 1.f - FMath::SmoothStep(0.f, 2.f * ArtScale, float(BaseOffset.Y));
            DrawSpriteContact(Echo[Rect.Page], Rect, Base, Eye, Up, Pad.Z, W, H,
                              FMath::Min(H, 9.f * ArtScale), Footprint.X, Contact, Flip);
        }
        const FVector BodyBase = P + Up * BaseOffset.Y + Right * BaseOffset.X;
        const FVector Head = BodyBase + Up * H;
        if (Reveal >= 1)
            Cast(P, W, H, Rect, BodyTint, Flip, BaseOffset, Floor, Hit.Flash() * (1 - SoulFlash));
        else if (Reveal > 0)
        {
            const double K = Clearance(BodyBase, Floor);
            FZombieTurn::Emerge(Echo[Rect.Page], Outlines[Rect.Page], Rect,
                BodyBase + (Eye - BodyBase) * (1 - K) - Look, Right * (W * K), Up * (H * K), Flip, BodyTint, Reveal);
        }
        const auto StatusHead = RiderTop > 0 ? P + Up * (RiderTop + Lift) : Head;
        Units.Add({{P, Head, I, Hit.Pending}, &Rect, PixelScale, Flip, StatusHead, Footprint});
        if (Infection.Strength > 0)
        {
            const FVector Base = Head - Up * H;
            const double K = Clearance(Base, Floor);
            const FVector Anchor = P + Up * Lift + Right * (Recoil * Size);
            Infection.Wash(Outlines[Rect.Page], Rect, Base + (Eye - Base) * (1 - K) - Look * 1.2,
                           Right * (W * K), Up * (H * K), Flip, Frozen);
            Infection.Draw(Accents, Sparks, Anchor + (Eye - Anchor) * (1 - K) - Look * 4,
                           Right * (Size * K), Up * (Size * K), U.Serial, Mobile);
        }
        if (Frost.Chill > 0)
        {
            const auto Base = Head - Up * H;
            const double Scale = Clearance(Base, Floor);
            DrawFrostLight(Outlines[Rect.Page], Rect, Base + (Eye - Base) * (1 - Scale) - Look * .5, Up,
                           W * Scale, H * Scale, Flip, Frost, Time);
            if (Frozen)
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
        if (Burning || Poisoned)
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
        Pictures.Add(U.Serial, FUnitPicture{Rect, P, Center, Floor, BodyHeight, Size, PixelScale, Flip, G.Tick, Frozen});
        if (U.Fireball.Cell != INDEX_NONE && Frame.Track >= 3 && Card.Fireball.Staff.IsValidIndex(Frame.Index))
        {
            const int32 Age = NowMs - U.Fireball.Start * BattleTime::Ms, Windup = Card.Fireball.ReleaseTicks * BattleTime::Ms;
            if (Age >= 0 && Age < Windup && !Frozen)
            {
                const auto Socket = Card.Fireball.Staff[Frame.Index];
                const FVector Tip = P + (Right * (Direction * Socket.X + Recoil) + Up * Socket.Y) * Size;
                const double K = Clearance(Head - Up * H, Floor);
                const FVector Staff = Tip + (Eye - Tip) * (1 - K) - Look * 4;
                FFireballPaint{Accents, Sparks, Right * (Size * K), Up * (Size * K), Mobile}.Charge(Staff, float(Age) / Windup);
            }
        }
        if (U.Invincible(G.Tick) || Card.Angel.Enabled())
        {
            const double K = Clearance(Head - Up * H, Floor);
            const FVector Foot = P + Up * Lift;
            const FVector Anchor = Foot + (Eye - Foot) * (1 - K) - Look * 4;
            const float Scale = Size * K;
            if (U.Invincible(G.Tick))
            {
                const float Shell = Scale * (Card.Id == 2007 ? 1.3f : 1.f);
                const FVector Ground = P + (Eye - P) * (1 - K);
                Angels.Shield(Ground, Eye, Shell, Lift * K, U.ShieldUntil * BattleTime::Ms - NowMs);
                Units.Last().StatusHead += Up * FMath::Max(0., 92. * Shell + Lift - (StatusHead - P).Dot(Up));
            }
            const int32 BornAge = NowMs - U.AI.Born * BattleTime::Ms;
            if (Card.Angel.Enabled() && G.Cards[U.Card].BattleStars(U.RosterSide(), U.Form) >= 2 &&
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
                Angels.Sword(Anchor + Right * (Recoil * Scale), P + Right * (Recoil * Size), Eye,
                             Scale, Card, Frame, Flip, U.Angel, AgeMs);
        }
        const int32 HealAge = NowMs - U.HealEffectAt * BattleTime::Ms;
        const bool StonePulse = U.StoneStart >= 0 && U.HealEffectAt >= U.StoneStart && U.HealEffectAt < U.StoneUntil;
        const bool Healing = !StonePulse && U.HealEffectAt >= 0 && HealAge >= 0 && HealAge < FMonkPaint::HealMs;
        const float WardFraction = U.Ward.Fraction(G.Tick);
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
        if (Hit.Event && Hit.Event->Projectile != EAttackProjectile::GhostFire &&
            !Hit.Event->Blizzard && Hit.Event->MageHit == EMageHit::None && !Hit.Event->Blast && !Hit.Event->PierceShot &&
            Hit.Event->Projectile != EAttackProjectile::HolyBolt && Hit.Event->Projectile != EAttackProjectile::MageOrb &&
            Hit.AgeMs < FHitVisual::DurationMs && Bursts < FHitVisual::Limit)
        {
            const auto Contact = P + Up * BodyHeight - Right * (Away * 5 * Size);
            const double Scale = Clearance(Head - Up * H, Floor);
            const bool Heavy = Hit.Event->Amount >= G.MaxHP(U) * .2f && !Hit.Critical;
            DrawImpact(Echo[HitSheet.Page], Accents, HitSheet, Contact + (Eye - Contact) * (1 - Scale) - Look * 4,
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
            const auto& Rect = Art.FindChecked(Motion ? Motion->Poses[0][0].Key : Key(Card, 0, 0));
            const FVector Foot = Centers[U.Cell] + FVector(-6, U.Side ? 27 : -27, 2);
            const float ArtScale = UnitFactor * G.Cards[U.Card].BattleScale(U.Side, U.Form);
            const float Size = ArtScale * Rect.EffectScale;
            const float Pivot = Card.Id == 2007 ? 52.f : 38.f;
            const float Lift = LiftOf(U, Card.Flying);
            const auto Offset = Rect.Offset.Get(Card.Offset[0]) * ArtScale;
            Picture = &Pictures.Add(U.Serial, FUnitPicture{Rect, Foot,
                {U.Side ? -Offset.X : Offset.X, Pivot * ArtScale + Lift + Offset.Y},
                Foot.Z, Pivot * Size + Lift, Size, ArtScale / Rect.Density, U.Side == 1, G.Tick});
        }
        Picture->LastTick = G.Tick;
        const auto Center = Picture->Foot + Up * Picture->Offset.Y + Right * Picture->Offset.X;
        const auto Base = Center - Up * (Picture->Frame.Size.Y * Picture->PixelScale * .5);
        const auto Scale = Clearance(Base, Picture->Floor);
        const int32 Page = Picture->Frame.Page;
        if (Death.ConvertedSerial >= 0)
        {
            const FVector From = Center + (Eye - Center) * (1 - Scale) - Look;
            FZombieTurn::Dissolve(Echo[Page], Outlines[Page], *Picture, From, Right, Up, Scale, Age, Mobile);
            if (const auto* NewBody = Pictures.Find(Death.ConvertedSerial); NewBody && NewBody->LastTick == G.Tick)
            {
                const auto Foot = NewBody->Foot;
                const double K = Clearance(Foot, NewBody->Floor + 9 * NewBody->Size);
                const double S = NewBody->Size * K;
                FZombieTurn{Accents, Sparks, Right * S, Up * S, Mobile}.Draw(
                    From - Look * 3, Foot + (Eye - Foot) * (1 - K) - Look * 4, U.Serial, Age);
            }
            continue;
        }
        if (G.Cards[U.Card].Spec(U.Form).Ghost.PossessRank && G.SpiritLinks.ContainsByPredicate(
            [&](const FSpiritLink& L) { return L.Possession && L.Source == U.Serial; }))
        {
            // The departing wraith evaporates into the stream instead of scattering body fragments.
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
        DrawShatter(Echo[Page], Outlines[Page], Sparks, *Picture, Center + (Eye - Center) * (1 - Scale) - Look,
                    Up, Look, Scale, U.Serial, Age);
    }
    // Explosions are drawing-only. The unit is already dead and cannot be picked or targeted.
    for (const auto& Event : G.TerminalAttacks)
    {
        const auto& U = Event.Unit;
        const auto& Card = G.Cards[U.Card].Spec(UseGMArt ? U.Form : EUnitForm::Base);
        const int32 Age = Card.ImpactMs + NowMs - Event.Tick * BattleTime::Ms;
        const int32 F = Card.Frames[2].IndexOfByPredicate([Age](int32 End) { return Age < End; });
        if (F == INDEX_NONE)
            continue;
        const auto& R = Art.FindChecked(Key(Card, 2, F));
        auto* Last = Pictures.Find(U.Serial);
        if (Last)
            Last->LastTick = G.Tick;
        const bool Flip = Last ? Last->Mirrored : U.Side == 1;
        const auto Offset = R.Offset.Get(Card.Offset[2]);
        auto Burst = [&](FVector Foot, float Scale)
        {
            const float W = R.Size.X * Scale / R.Density, H = R.Size.Y * Scale / R.Density;
            DrawShadow(Foot + PadOffset, {FMath::Min(W, 1.2f * H), H}, 0.f);
            Cast(Foot, W, H, R, FLinearColor::White, Flip,
                 {(Flip ? -1 : 1) * Offset.X * Scale, (38 + Offset.Y - R.Size.Y / R.Density * .5) * Scale});
        };
        const float ArtScale = UnitFactor * G.Cards[U.Card].BattleScale(U.Side, U.Form);
        Burst(Last ? Last->Foot : Centers[U.Cell] + FVector(-6, U.Side ? 27 : -27, 2), ArtScale);
        if (Centers.IsValidIndex(Event.SplashCell))
            Burst(Centers[Event.SplashCell] + FVector(0, 0, 2), ArtScale * .75f);
    }
    for (auto It = Pictures.CreateIterator(); It; ++It)
        if (It.Value().LastTick != G.Tick)
            It.RemoveCurrent();
    if (!Mobile && !bSunkenPass)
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
    // Snapshot the departure point at release, while the charge and arrival follow the rendered feet.
    auto Portal = [&](FVector Base, int32 Age, int32 Duration, int32 First, int32 Count)
    {
        const double K = Clearance(Base, Base.Z + 28);
        Magic.Vortex(Base + Look * 2, Base + (Eye - Base) * (1 - K) - Look * 3,
                     .77f * UnitFactor, .77f * UnitFactor * K, Age, Duration, First, Count);
    };
    for (const auto& Caster : G.Army)
    {
        if (!Caster.Mage.Slot || Caster.Mage.Slot != G.Cards[Caster.Card].Spec(Caster.Form).Mage.TeleportSlot ||
            Caster.Frost.Frozen(G.Tick))
            continue;
        const auto* Target = Pictures.Find(Caster.Mage.Target);
        if (Target && Target->LastTick == G.Tick)
            Portal(Target->Foot, NowMs - Caster.Mage.Start * BattleTime::Ms,
                   G.Cards[Caster.Card].Spec(Caster.Form).Fireball.ReleaseTicks * BattleTime::Ms, 0, 18);
    }
    for (const auto& Warp : G.Teleports)
    {
        const auto Base = Warp.Next < 0 ? Centers[Warp.From] : FMath::Lerp(Centers[Warp.From], Centers[Warp.Next], Warp.Progress);
        const auto* Body = Pictures.Find(Warp.Target);
        const int32 Age = NowMs - Warp.Tick * BattleTime::Ms;
        Portal(Base, Age, 190, 18, 6);
        Portal(Body && Body->LastTick == G.Tick ? Body->Foot : Centers[Warp.To], Age, 450, 24, 14);
    }
    for (const auto& M : G.Meteors)
    {
        const FVector Landing = Centers[M.Cell] + FVector(0, 0, 2);
        const auto Pixel = ProjectAt(Landing);
        const double PixelScale = ScaleAt(Landing);
        if (Pixel.X < -180 * PixelScale || Pixel.X > ScreenSize.X + 120 * PixelScale || Pixel.Y < -100 * PixelScale)
            continue;
        const double K = Clearance(Landing, Landing.Z + 48);
        Magic.Meteor(M, FMath::Min(NowMs, (G.Tick + 1) * BattleTime::Ms - 1), Landing + (Eye - Landing) * (1 - K) - Look * 4,
                     Landing, K, Pixel.Y / PixelScale, (ScreenSize.X - Pixel.X) / PixelScale);
    }
    // Draw once per spell, independently of the number of victims (including an empty tile).
    for (const auto& Shot : G.Fireballs)
    {
        const auto& Owner = Shot.Owner;
        const FVector Landing = Centers[Shot.TargetCell] + FVector(0, 0, 2);
        const auto A = ProjectAt(Centers[Owner.Cell]), B = ProjectAt(Landing);
        const double Margin = 150 * UnitFactor * FMath::Max(ScaleAt(Centers[Owner.Cell]), ScaleAt(Landing));
        if (FMath::Max(A.X, B.X) < -Margin || FMath::Min(A.X, B.X) > ScreenSize.X + Margin ||
            FMath::Max(A.Y, B.Y) < -Margin || FMath::Min(A.Y, B.Y) > ScreenSize.Y + Margin)
            continue;
        const auto& Body = G.Cards[Owner.Card].Spec(UseGMArt ? Owner.Form : EUnitForm::Base);
        const auto* Source = Pictures.Find(Owner.Serial);
        const float Size = Source ? Source->Size : .6f * UnitFactor;
        const auto Socket = Body.Fireball.Staff[Body.Fireball.ReleaseFrame];
        const auto Foot = Source ? Source->Foot : Centers[Owner.Cell];
        const bool Flip = Source ? Source->Mirrored : Owner.Side == 1;
        const FVector Staff = Foot + Right * ((Flip ? -1 : 1) * Socket.X * Size) + Up * (Socket.Y * Size);
        // Pull the base towards the eye along its ray to clear raised foreground tiles.
        const double K = Clearance(Landing, Landing.Z + 6 + 64 * FMath::Abs(Look.Z));
        const FVector Cell = Landing + (Eye - Landing) * (1 - K);
        const double Scale = K * .72 * UnitFactor;
        const FFireballPaint FX{Accents, Sparks, Right * Scale, Up * Scale, Mobile};
        // Rounding to the next simulation frame must not start the burst before the damage tick.
        FX.Draw(Shot, FMath::Min(NowMs, (G.Tick + 1) * BattleTime::Ms - 1), Staff - Look * 4, Cell - Look * 4, FMath::Abs(Look.Z));
    }
    for (const auto& Link : G.SpiritLinks)
    {
        const auto* Target = Pictures.Find(Link.Target);
        const auto* Victim = G.Soldier(Link.Target);
        if (!Target || !Victim || (!Link.Possession && !Victim->Sealed(G.Tick)))
            continue;
        const auto* Source = Pictures.Find(Link.Source);
        const auto Start = Source ? Source->Foot + Up * Source->BodyHeight : Centers[Link.From] + Up * 48;
        Spirits.Link(Start - Look * 6, Target->Foot + Up * Target->BodyHeight - Look * 6, Target->Size, Link);
    }
    int32 Beams = 0, HolyBursts = 0;
    TSet<int32, DefaultKeyFuncs<int32>, TInlineSetAllocator<4>> SmittenCells;
    for (int32 I = G.Impacts.Num() - 1; I >= 0; --I)
    {
        const auto& E = G.Impacts[I];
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
        if (E.Melee || E.Blast || Beams >= (Mobile ? 12 : 36) || T < 0 || T >= .19f || E.From < 0 || E.From == E.To)
            continue;
        ++Beams;
        const FVector A = ImpactPoint(E) - Look * 37;
        const auto Tint = E.Critical ? FLinearColor(1, .55, .06) : FLinearColor(.71, .2, 1);
        const auto* Source = Pictures.Find(E.Source);
        const FVector B = (Source ? Source->Foot + Up * Source->BodyHeight : Centers[E.From] + Up * 58) - Look * 35;
        const float Power = 1.f - T / .19f;
        const int32 Steps = Mobile ? 5 : 12;
        const double Lift = FMath::Min(65., (B - A).Size() * .19);
        const FLinearColor Core(1, .93, 1, Power), Aura(Tint.R, Tint.G, Tint.B, Power * .27f);
        const auto Perp = (A - B).Cross(Look).GetSafeNormal();
        FVector Previous = A;
        for (int32 J = 1; J <= Steps; ++J)
        {
            const double U = double(J) / Steps;
            const FVector Next = FMath::Lerp(A, B, U) + Up * (4 * U * (1 - U) * Lift);
            const auto Width = Perp * (1.1 + Power * .64);
            if (!Mobile)
                Sparks.Quad(Previous - Width * 4, Previous + Width * 4, Next + Width * 4, Next - Width * 4, Aura, Aura);
            Sparks.Quad(Previous - Width, Previous + Width, Next + Width, Next - Width, Core, Core);
            Previous = Next;
        }
    }
    for (int32 I = 0; I < Planes.Num(); ++I)
    {
        // Keep slot numbers stable when the advanced atlas pages are appended.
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
    Shadow.Send(Effects, Paint.Num(), Shade, true);
    Sparks.SendEffects(Effects, Paint.Num() + 1, Glow);
    Accents.SendEffects(Effects, Paint.Num() * 2 + 2, Shade);
}
