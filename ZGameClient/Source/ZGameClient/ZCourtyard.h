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
// The deployment surface sits behind the front stone ledge, on row 52 of the registered 256 px sprite.
inline constexpr auto GuardTowerArt = TEXT("buildings/abbey/guard_tower");
inline constexpr auto GhostShipArt = TEXT("battleunits/ghost_captain/effect/ship/ghost_ship");
inline constexpr auto DreadnoughtArt = TEXT("battleunits/ghost_captain/effect/ship/dreadnought");
inline constexpr float GuardDeck = (248.f - 52.f) / 256.f;
// Ruby and sapphire centres on the registered altar, shared by light and label placement.
inline const FVector2f ArbiterHearts[] = {{39, 118}, {217, 85}};
inline constexpr auto Barracks = TEXT("buildings/abbey/barracks");
inline constexpr auto HeavyBarracks = TEXT("buildings/abbey/barracks_lv2");
inline constexpr const TCHAR* BrazierMaterial = TEXT("/Game/B/materials/M_Brazier.M_Brazier");
inline float BrazierPhase(float Seconds) { return FMath::Frac(Seconds / 12.f); }
// Quantize to exact 8-bit steps so ProceduralMesh vertex alpha round-trips cleanly.
inline float BrazierSeed(int32 Index)
{
    return FMath::RoundToFloat(FMath::Frac(.19f + (Index + 64) * .381966f) * 255.f) / 255.f;
}
FString AbbeyCamp(int32 CardId, int32 Level = 1);
FString AbbeyTower(const FRow& Tower);
FString AbbeySite(const FBattle& Game, const FTile& Tile);
// The square canvas stays centred on the cell for both teams.
struct FAbbeyLayout
{
    float Width, Canvas;
};
float AbbeyBodyFraction(const FColor* Pixels, int32 Width, int32 Height);
float AbbeyRestFraction(ESite Site);
FAbbeyLayout AbbeyLayout(const FTile& Tile, float ColumnStep, float BodyFraction, float Pulse = 1.f, bool Portal = false);
}
