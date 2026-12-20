#pragma once
#include "CoreMinimal.h"

namespace ZGame::Equipment
{
// Ordinals are persistent profile/replay IDs. SheetId is the key in equipcard.xlsx.
enum class EEffect : uint8
{
    Haste, Income, Draw, Heal, Frost, Fortify, Retired, Mirror,
    DeathBook, Crown, Cloak, Ring, Purse, Pick, Breastplate, Emblem, Blade, Boots
};
inline constexpr int32 EquippedCount = 4, RankCount = 5;
inline constexpr int32 ZombieParty = 101, FrostGuard = 102, Dawn = 103;

struct FDefinition
{
    int32 SheetId;
    const TCHAR* Icon;
    int32 SkillSlot; // Cooldown/charge counter. The new cooldown-only actives share Q's counter.
    bool Passive = true;
    int32 DefaultRank = 1;
    constexpr bool Active() const { return SkillSlot != INDEX_NONE; }
    constexpr bool Allows(int32 Slot) const { return Slot == 0 ? Active() : Passive; }
    const TCHAR* Type() const { return Active() ? (Passive ? TEXT("双效") : TEXT("主动")) : TEXT("被动"); }
};
inline constexpr FDefinition Cards[] = {
    {6, TEXT("card_hd/icons/skill_charge_horn"), 0, false},
    {7, TEXT("card_hd/icons/skill_tax"), INDEX_NONE},
    {5, TEXT("card_hd/icons/skill_reinforcement"), 0},
    {8, TEXT("card_hd/icons/skill_light_codex"), 1, false},
    {9, TEXT("card_hd/icons/skill_frost_staff"), 2, false},
    {10, TEXT("card_hd/icons/skill_castle_shield"), INDEX_NONE},
    {0, nullptr, INDEX_NONE, false}, // Keep the deleted card's profile index vacant.
    {12, TEXT("card_hd/icons/skill_mirror"), INDEX_NONE},
    {1, TEXT("card_hd/icons/skill_death_book"), 0, false},
    {2, TEXT("card_hd/icons/skill_death_crown"), INDEX_NONE},
    {3, TEXT("card_hd/icons/skill_death_cloak"), INDEX_NONE},
    {4, TEXT("card_hd/icons/skill_death_ring"), INDEX_NONE},
    {13, TEXT("card_hd/icons/skill_war_purse"), 0},
    {14, TEXT("card_hd/icons/skill_mine_hammer"), INDEX_NONE},
    {15, TEXT("card_hd/icons/skill_frost_plate"), INDEX_NONE},
    {16, TEXT("card_hd/icons/skill_ice_crest"), INDEX_NONE},
    {17, TEXT("card_hd/icons/skill_dawn_blade"), INDEX_NONE},
    {18, TEXT("card_hd/icons/skill_march_boot"), INDEX_NONE},
};
inline constexpr int32 CardCount = UE_ARRAY_COUNT(Cards);
static_assert(CardCount == int32(EEffect::Boots) + 1);

inline constexpr bool IsCard(int32 Id)
{
    return Id >= 0 && Id < CardCount && Cards[Id].SheetId != 0;
}

struct FLoadout
{
    // Leave the additional passive free on a new profile or a v1 migration.
    int32 Ids[EquippedCount] = {0, 1, 2, INDEX_NONE};

    // Catalog previews never affect the loadout. Rank zero denotes an empty slot.
    int32 RankAt(int32 Slot) const
    {
        const int32 Id = Ids[Slot];
        return IsCard(Id) ? FMath::Clamp(Cards[Id].DefaultRank, 1, RankCount) : 0;
    }
    int32 SlotOf(int32 Id) const
    {
        if (Id >= 0)
            for (int32 I = 0; I < EquippedCount; ++I)
                if (Ids[I] == Id) return I;
        return INDEX_NONE;
    }
    bool Valid() const
    {
        for (int32 I = 0; I < EquippedCount; ++I)
        {
            const int32 Id = Ids[I];
            if (I && Id == INDEX_NONE) continue;
            if (!IsCard(Id) || !Cards[Id].Allows(I) || SlotOf(Id) != I) return false;
        }
        return true;
    }
    int32 Skill() const { return Cards[Ids[0]].SkillSlot; }
    EEffect Active() const { return EEffect(Ids[0]); }
    bool Has(EEffect Effect) const { return SlotOf(int32(Effect)) > 0; } // Passive slots only.
    bool CanReplace(int32 Out, int32 In) const
    {
        const int32 Slot = SlotOf(Out);
        return Slot >= 0 && IsCard(In) && SlotOf(In) == INDEX_NONE && Cards[In].Allows(Slot);
    }
    bool Equip(int32 Slot, int32 Id)
    {
        if (Slot < 0 || Slot >= EquippedCount || !IsCard(Id) ||
            !Cards[Id].Allows(Slot) || Ids[Slot] == Id) return false;
        const int32 Old = SlotOf(Id);
        if (Old >= 0)
        {
            // Swap when possible. Otherwise clear the vacated passive or restore the default horn.
            const int32 Out = Ids[Slot];
            Ids[Old] = Out >= 0 && Cards[Out].Allows(Old) ? Out : Old == 0 ? int32(EEffect::Haste) : INDEX_NONE;
        }
        Ids[Slot] = Id;
        return true;
    }
};

struct FRule
{
    int32 Set = 0;
    float Params[4] = {};
};
struct FCardText
{
    FString Name, Active, Passive;
    struct FRank { FString Active, Passive; };
    FRank Ranks[RankCount];
    const FString& Summary(int32 Slot) const { return Slot == 0 ? Active : Passive; }
};
struct FSet
{
    FString Name, Detail;
    TArray<int32> Members;
    int32 Count(const FLoadout& Loadout) const
    {
        int32 Equipped = 0;
        for (int32 Id : Members) Equipped += Loadout.SlotOf(Id) >= 0;
        return Equipped;
    }
    bool Complete(const FLoadout& Loadout) const { return !Members.IsEmpty() && Count(Loadout) == Members.Num(); }
};
}
