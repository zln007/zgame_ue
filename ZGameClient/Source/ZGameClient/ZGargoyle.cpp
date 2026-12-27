#include "ZBattle.h"

namespace ZGame
{
bool FGargoyleRules::Load(const FRow& Row)
{
    const FRow* Rules = nullptr;
    if (!Row->TryGetObjectField(TEXT("gargoyle"), Rules))
        return false;
    const auto& R = **Rules;
    Trigger = R.GetNumberField(TEXT("triggerHpPercent"));
    HealPercent = R.GetNumberField(TEXT("healMaxHpPercent"));
    Armor = R.GetNumberField(TEXT("defenseBonus"));
    Duration = BattleTime::FromSeconds(R.GetNumberField(TEXT("duration")));
    Cooldown = BattleTime::FromSeconds(R.GetNumberField(TEXT("cooldown")));
    MagicTaken = R.GetNumberField(TEXT("magic"));
    RangeBonus = R.GetNumberField(TEXT("rangeBonus"));
    ReleaseMs = R.GetIntegerField(TEXT("releaseMs"));
    return Trigger > 0 && Trigger <= 100 && HealPercent > 0 && HealPercent <= 100 && Armor >= 0 &&
        Duration > 0 && Cooldown >= Duration && MagicTaken > 0 && MagicTaken <= 1 && RangeBonus > 0 && ReleaseMs > 0;
}

bool FBattle::CanLand(const FSoldier& U) const
{
    const auto& Tile = Tiles[U.Cell];
    return U.HP > 0 && !U.Petrified(Tick) && !U.Frost.Disabled(Tick) &&
        (U.OnTower() || Tile.Site == ESite::Empty) && Tile.Terrain != 102;
}
}
