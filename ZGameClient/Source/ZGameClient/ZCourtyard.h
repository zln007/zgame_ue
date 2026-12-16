#pragma once
#include "ZBattle.h"

namespace ZGame
{
struct FSurface;
inline constexpr double WaterHeight = -8.;
#if WITH_EDITOR
inline constexpr auto WaterHeightCVar = TEXT("z.WaterHeight");
#endif
void BuildWater(const FBattle& Game, TConstArrayView<FVector> Centers, TConstArrayView<FVector> Corners, FSurface& Pool);

// Inset the transient effects and picking tolerances independently of the continuous ground.
inline constexpr double FaceRadius = .981;
inline constexpr double RimRadius = .997;
inline FString AbbeyAsset(const TCHAR* Name)
{
    return FString(TEXT("buildings/abbey")) / Name;
}
inline constexpr auto Barracks = TEXT("buildings/abbey/barracks");
inline constexpr auto HeavyBarracks = TEXT("buildings/abbey/barracks_lv2");
FString AbbeyCamp(int32 CardId, int32 Level = 1);
FString AbbeyTower(const FRow& Tower);
FString AbbeySite(const FBattle& Game, const FTile& Tile);
// The square canvas stays centred on the cell for both teams.
struct FAbbeyLayout
{
    float Width, Canvas;
};
float AbbeyBodyFraction(const FColor* Pixels, int32 Width, int32 Height);
FAbbeyLayout AbbeyLayout(const FTile& Tile, float ColumnStep, float BodyFraction, float Pulse = 1.f);
}
