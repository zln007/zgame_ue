#pragma once
#include "CoreMinimal.h"
#include "ZBattleFixed.h"

namespace ZGame::Equipment
{
// Ordinals are persistent profile/replay IDs. SheetId is the key in equipcard.xlsx.
enum class EEffect : uint8
{
    Haste, Income, Draw, Heal, Frost, Fortify, Retired, Mirror,
    DeathBook, Crown, Cloak, Ring, Purse, Pick, Breastplate, Emblem, Blade, Boots,
    SoulFlute, FeatherRobe, HollowShield, DryFuse, WaxSeal, SpellDrop,
    CourageSword, CourageBow, CourageSpear, PrayerCup, RevivalCrown,
    Muramasa, YomiMask, YomiArmor, YomiBracers, HeavyArmor,
    SoulHelm, BloodBlade, NightBanner, StarCompass, FrostMoon, StarSand, DawnBell, WingAegis, GraceHarp
};
inline constexpr int32 EquippedCount = 4, RankCount = 5;
inline constexpr int32 ZombieParty = 101, FrostGuard = 102, Dawn = 103;
inline constexpr int32 ContractBuff = 122;

inline constexpr int32 SoulFerry = 104, ShieldCharge = 108, SilenceWager = 109, Brotherhood = 114,
                       AngelGrace = 115, DemonCourt = 116, UndeadCourt = 117, FrostJudgment = 118, DawnHymn = 119;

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
    {19, TEXT("card_hd/icons/skill_soul_flute"), INDEX_NONE},
    {20, TEXT("card_hd/icons/skill_feather_robe"), INDEX_NONE},
    {28, TEXT("card_hd/icons/skill_hollow_shield"), INDEX_NONE},
    {29, TEXT("card_hd/icons/skill_dry_fuse"), INDEX_NONE},
    {30, TEXT("card_hd/icons/skill_wax_seal"), INDEX_NONE},
    {31, TEXT("card_hd/icons/skill_spell_drop"), INDEX_NONE},
    {43, TEXT("card_hd/icons/skill_courage_sword"), INDEX_NONE},
    {44, TEXT("card_hd/icons/skill_courage_bow"), INDEX_NONE},
    {45, TEXT("card_hd/icons/skill_courage_spear"), INDEX_NONE},
    {46, TEXT("card_hd/icons/skill_prayer_cup"), INDEX_NONE},
    {47, TEXT("card_hd/icons/skill_revival_crown"), INDEX_NONE},
    {48, TEXT("card_hd/icons/skill_muramasa"), 0, false},
    {49, TEXT("card_hd/icons/skill_yomi_mask"), INDEX_NONE},
    {50, TEXT("card_hd/icons/skill_yomi_armor"), INDEX_NONE},
    {51, TEXT("card_hd/icons/skill_yomi_bracers"), INDEX_NONE},
    {52, TEXT("card_hd/icons/skill_heavyarmor"), INDEX_NONE},
    {53, TEXT("card_hd/icons/skill_soul_helm"), INDEX_NONE},
    {54, TEXT("card_hd/icons/skill_blood_blade"), INDEX_NONE},
    {55, TEXT("card_hd/icons/skill_night_banner"), INDEX_NONE},
    {56, TEXT("card_hd/icons/skill_star_compass"), INDEX_NONE},
    {57, TEXT("card_hd/icons/skill_frost_moon"), INDEX_NONE},
    {58, TEXT("card_hd/icons/skill_star_sand"), INDEX_NONE},
    {59, TEXT("card_hd/icons/skill_dawn_bell"), INDEX_NONE},
    {60, TEXT("card_hd/icons/skill_wing_aegis"), INDEX_NONE},
    {61, TEXT("card_hd/icons/skill_grace_harp"), INDEX_NONE},
};
inline constexpr int32 CardCount = UE_ARRAY_COUNT(Cards);
static_assert(CardCount == int32(EEffect::GraceHarp) + 1);

inline constexpr bool IsCard(int32 Id)
{
    return Id >= 0 && Id < CardCount && Cards[Id].SheetId != 0;
}

struct FLoadout
{
    // Leave the additional passive free on a new profile or a v1 migration.
    int32 Ids[EquippedCount] = {0, 1, 2, INDEX_NONE};

    // Zero means no GM override. Previews never write to the loadout.
    int32 GMRanks[EquippedCount] = {};
    int32 RankAt(int32 Slot) const
    {
        const int32 Id = Ids[Slot];
        if (!IsCard(Id)) return 0;
        return GMRanks[Slot] ? GMRanks[Slot] : Cards[Id].DefaultRank;
    }
    bool SetRank(int32 Slot, int32 Rank)
    {
        if (Slot < 0 || Slot >= EquippedCount || !IsCard(Ids[Slot]) || Rank < 1 || Rank > RankCount) return false;
        GMRanks[Slot] = Rank == Cards[Ids[Slot]].DefaultRank ? 0 : Rank;
        return true;
    }
    bool HasGMRanks() const
    {
        for (int32 Rank : GMRanks)
            if (Rank) return true;
        return false;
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
            if (GMRanks[I] < 0 || GMRanks[I] > RankCount) return false;
            if (I && Id == INDEX_NONE && !GMRanks[I]) continue;
            if (!IsCard(Id) || !Cards[Id].Allows(I) || SlotOf(Id) != I) return false;
        }
        return true;
    }
    int32 Skill() const { return Cards[Ids[0]].SkillSlot; }
    EEffect Active() const { return EEffect(Ids[0]); }
    int32 PassiveRank(EEffect Effect) const
    {
        const int32 Slot = SlotOf(int32(Effect));
        return Slot > 0 ? RankAt(Slot) : 0;
    }
    bool Has(EEffect Effect) const { return PassiveRank(Effect) > 0; }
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
        const int32 IncomingRank = Old >= 0 ? GMRanks[Old] : 0;
        if (Old >= 0)
        {
            // Swap when possible. Otherwise clear the vacated passive or restore the default horn.
            const int32 Out = Ids[Slot];
            const bool Swap = IsCard(Out) && Cards[Out].Allows(Old);
            Ids[Old] = Swap ? Out : Old == 0 ? int32(EEffect::Haste) : INDEX_NONE;
            GMRanks[Old] = Swap ? GMRanks[Slot] : 0;
        }
        Ids[Slot] = Id;
        GMRanks[Slot] = IncomingRank;
        return true;
    }
};

struct FRule
{
    int32 Set = 0;
    FFixed Params[4] = {};
    FFixed Growth[4] = {};
    FFixed Bonus(int32 Param, int32 Rank) const
    {
        return Rank > 1 ? Growth[Param] * (Rank - 1) : FFixed(0);
    }
    FFixed At(int32 Param, int32 Rank) const
    {
        return Params[Param] + Bonus(Param, Rank);
    }
};
// Equipment can use a skill name (e.g. Holy Shield) for a buff with a different name.
struct FBuffTip
{
    int32 Id = 0;
    FString Word, Detail;
};
struct FCardText
{
    FString Name, Active, Passive;
    TArray<int32> BoundUnitIds;
    FString ExclusiveLabel;
    struct FRank
    {
        FString Active, Passive;
        FString ActiveSummary, PassiveSummary;
        FBuffTip PassiveTip;
    };
    FRank Ranks[RankCount];
    const FString& Summary(int32 Slot, int32 Rank) const
    {
        const auto& Tier = Ranks[Rank - 1];
        const auto& Label = Slot == 0 ? Tier.ActiveSummary : Tier.PassiveSummary;
        return Label.IsEmpty() ? (Slot == 0 ? Active : Passive) : Label;
    }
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
