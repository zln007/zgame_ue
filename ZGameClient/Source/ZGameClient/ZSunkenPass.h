#pragma once
#include "CoreMinimal.h"

namespace ZGame { struct FSurface; }

namespace ZGame::SunkenPass
{
inline constexpr double FloorZ = -5.;
inline FLinearColor SandMargin(bool Mobile)
{
    return FLinearColor(.46f, .44f, .41f) * (Mobile ? 1.15f : 1.f);
}
void BuildVerge(FSurface& Decor, FSurface& Shadows, double Rear);
void DrawWind(FSurface& Wind, double Rear, float BattleSeconds, bool Mobile);

inline constexpr const TCHAR* SkyMaterial = TEXT("/Game/B/materials/M_SunkenPassSky.M_SunkenPassSky");

// Match the water clock: pausing, speed changes and replays share the same timeline.
inline float CloudPhase(float BattleSeconds)
{
    return FMath::Frac(BattleSeconds / 180.f);
}

// Store a continuous horizontal coordinate across the reflected wings in unused
// vertex alpha. Values at +/-0.50, +/-0.66 and +/-1.66 fit exactly in one byte.
inline float WindCoordinate(double Y)
{
    return float((128. + 50. * Y) / 255.);
}

// Identical UVs on both sides of every border, including the off-board apron.
inline FVector2D UV(FVector World)
{
    // Stagger the wind streaks in consecutive repeats. Keep the mapping
    // affine so the large apron triangles interpolate exactly like the cells.
    return FVector2D(World.Y - .31 * World.X, -World.X - .11 * World.Y) / 960. + FVector2D(.35, .6);
}

FLinearColor Light(FVector Point, FVector2D Span, int32 Owner, bool Mobile);

struct FVista
{
    double Width, Height, Shift;
};
FVista Frame(FVector2D Screen, FVector2D Area, double RearLine, double PanFraction, double Zoom);
}
