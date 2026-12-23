#include "ZSunkenPass.h"
#include "ZBoardSurface.h"

namespace ZGame::SunkenPass
{
constexpr double RearMargin = 82.;
constexpr double SkylineHeight = 380.;
constexpr double SkylineWidth = 1672.;

FLinearColor Light(FVector Point, FVector2D Span, int32 Owner, bool Mobile)
{
    const double U = Point.Y / Span.X, V = Point.X / Span.Y;
    const double Sun = .62 - .27 * (U*U + V*V) + .038 * FMath::Sin(.008 * Point.Y - .009 * Point.X);
    const auto Tint = Owner == 0 ? FLinearColor(.83f, .925f, 1.f) : FLinearColor(1.f, .84f, .72f);
    return Tint * float(Sun * (Mobile ? 1.15 : 1.));
}

FVista Frame(FVector2D Screen, FVector2D Area, double RearLine, double PanFraction, double Zoom)
{
    // Follow the projected back of the board, not a fixed screen-space horizon.
    // The central panorama is unique. Its side margins travel slower than the ruins.
    const double Travel = FMath::Clamp(PanFraction, -1., 1.);
    const double Width = FMath::Max(Area.X * (1.09 + .12 * (Zoom - 1.)), Screen.X * .81);
    const double ArtHeight = FMath::Max(Area.Y * .395, Area.X * .18);
    const double Height = FMath::Max(ArtHeight * (1. + .09 * (Zoom - 1.)), RearLine * .5 + 2.);
    return {Width, Height, -.075 * Travel * Area.X};
}
}

void AZTable::BuildSunkenPass(UMaterialInterface* Sand, UMaterialInterface* Vista,
                              UMaterialInterface* Ruins, UMaterialInterface* Relics)
{
    using namespace ZGame;
    const FVector Y = FVector::RightVector, Z = FVector::UpVector;
    const double Rear = Span().Y * .5, Half = Span().X * .5;
    FSurface Horizon, Apron, Fragments, Salvage;
    // Clamp above the sky for overscan so the painted ruins keep their size while panning.
    constexpr double Sky = SunkenPass::SkylineHeight;
    constexpr double Strip = 2. * Sky + 24.;
    const FAtlasRect Panorama{0, {0,-Sky}, {SunkenPass::SkylineWidth, Strip}, {1./1672, 1./941}};
    const FLinearColor Day(.88f, .92f, 1.f);
    // 24 rows of bare sand meet the ground below the horizon. Narrow reflected
    // margins are only for the far sides of wide displays and the area behind UI.
    const FVector Floor = -Z * (24. / SunkenPass::SkylineHeight);
    const FVector Rise = Z * 2. - Floor;
    Horizon.Plate(Floor, Y, Rise, Panorama, Day);
    Horizon.Plate(Floor - Y*.58, Y*.16, Rise, Panorama.Part(0,0,115,Strip), Day, true);
    Horizon.Plate(Floor + Y*.58, Y*.16, Rise, Panorama.Part(1452,0,220,Strip), Day, true);
    Horizon.Plate(Floor - Y*1.16, Y, Rise, Panorama.Part(114,0,2,Strip), Day);
    Horizon.Plate(Floor + Y*1.16, Y, Rise, Panorama.Part(1452,0,2,Strip), Day);
    for (int32 I = 0; I < Horizon.P.Num(); ++I)
        Horizon.Colors[I].A = SunkenPass::WindCoordinate(Horizon.P[I].Y);
    Horizon.Send(Skyline, 0, Vista);

    // This surface continues underneath the hexes into the empty margins of the overview.
    // It is never queried by picking. Its far edge is the anchor for FrameSunkenPass.
    const double End = Rear + SunkenPass::RearMargin;
    const double Width = Half + 7000.;
    const FLinearColor Dust = SunkenPass::SandMargin(Mobile);
    for (const auto& CornerPoint : {FVector(End,-Width,SunkenPass::FloorZ), FVector(End,Width,SunkenPass::FloorZ),
                                    FVector(-Rear-7000,Width,SunkenPass::FloorZ), FVector(-Rear-7000,-Width,SunkenPass::FloorZ)})
        Apron.Add(CornerPoint, Dust, SunkenPass::UV(CornerPoint));
    Apron.Face(0,1,2);
    Apron.Face(0,2,3);
    Apron.Send(Parapet, 0, Sand);

    const FVector2D Texel(1./2172, 1./724);
    const FAtlasRect Wall{0,{6,202},{1038,460},Texel}, Rock{0,{1110,68},{1034,598},Texel};
    const FAtlasRect Shield{0,{10,114},{918,532},Texel}, Banner{0,{1184,150},{983,516},Texel};
    auto Place = [&](FSurface& Layer, const FAtlasRect& Sprite, double X, double Lateral,
                     double Size, bool Mirror = false)
    {
        const FVector Foot(X, Lateral, SunkenPass::FloorZ - 1.);
        Layer.Plate(Foot, Y * Size, Z * (Size * Sprite.Size.Y / Sprite.Size.X), Sprite, Day, Mirror);
    };
    // The central sight line is left open to the distant city. These objects move
    // with the actual board and stay outside all buildable cells in either view.
    Place(Fragments, Rock, Rear+52, -1160, 236, true);
    Place(Fragments, Wall, Rear+34, -849, 174);
    Place(Fragments, Rock, Rear+38, 865, 168);
    Place(Fragments, Wall, Rear+56, 1170, 248, true);
    Place(Fragments, Rock, 322, -Half-235, 330);
    Place(Fragments, Wall, -266, -Half-168, 226, true);
    Place(Fragments, Wall, 409, Half+210, 318);
    Place(Fragments, Rock, -156, Half+197, 269, true);
    Fragments.Send(Parapet, 1, Ruins);
    Place(Salvage, Shield, -Rear-73, -422, 127);
    Place(Salvage, Banner, -Rear-85, 394, 154);
    Place(Salvage, Banner, -Rear-117, -1105, 117, true);
    Place(Salvage, Shield, -Rear-98, 1048, 97, true);
    Salvage.Send(Parapet, 2, Relics);
    FSurface Decor, Shadows;
    SunkenPass::BuildVerge(Decor, Shadows, Rear);
    Decor.Send(Parapet, 3, Solid);
    Shadows.Send(Parapet, 4, Shade);
}

void AZTable::FrameSunkenPass(FVector2D Area)
{
    using namespace ZGame;
    const double Depth = Range + Span().Y * 1.3 + 540.;
    const double Pixel = Depth / Focal;
    const double RearLine = ProjectAt({Span().Y*.5 + SunkenPass::RearMargin, Aim.Y, SunkenPass::FloorZ}).Y;
    const auto View = SunkenPass::Frame(ScreenSize, Area, RearLine, Pan.X / (Span().X * .5), Zoom);
    const FVector Center = Aim + Look * (Depth - Range) + FVector::RightVector * (View.Shift * Pixel)
                         + Up * ((Origin.Y - RearLine) * Pixel);
    Skyline->SetRelativeTransform(FTransform(Tilt, Center, FVector(1., View.Width * Pixel, View.Height * Pixel)));
    // The sand can cover the entire screen at full tilt. Extend only the panorama's
    // occlusion bounds to the eye so a stale query cannot hide the returning horizon.
    Skyline->UpdateOcclusionBoundsSlack(float(Depth));
}
