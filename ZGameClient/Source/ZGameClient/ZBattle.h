#pragma once

#include "CoreMinimal.h"
#include "ZUnitAI.h"
#include "ZBattleTime.h"
#include "ZHand.h"
#include "ZEquipment.h"
#include "Dom/JsonObject.h"

namespace ZGame
{
using FRow = TSharedPtr<FJsonObject>;

inline bool TryReadFixed(const FJsonObject& Row, const TCHAR* Key, FFixed& Out)
{
    double N;
    if (!Row.TryGetNumberField(Key, N) || !FMath::IsFinite(N)) return false;
    Out = N;
    return true;
}

inline constexpr int32 SunkenPassId = 103;
struct FDeckLimits
{
    int32 Size, MaxEpics, MaxLegendaries;
};
inline constexpr FDeckLimits DefaultDeckLimits{8, 2, 2}, PreviousDeckLimits{10, 3, 3};
inline constexpr int32 MinDeckSize = 4, DeckSize = DefaultDeckLimits.Size;
inline constexpr int32 CommonRank = 1, RareRank = 2, EpicRank = 3, LegendaryRank = 4;
// Neutrals reserve their own slots. Only sides 0 and 1 have a castle, hand or loadout.
inline constexpr int32 NeutralSide = 2, CombatSides = NeutralSide + 1;

struct FBuildOdds
{
    int32 Weights[5] = {}; // Four ranks, then the chance of a ruin.
    int32 Total = 0;
    float Percent(int32 Index) const { return 100.f * Weights[Index] / Total; }
};

enum class ESite : uint8
{
    Empty,
    Castle,
    Mine,
    Camp,
    Tower
};

// Ranges are local to one tooltip body. A value has no link or hit target.
struct FCardSpan
{
    int32 Start, End;
    int32 LinkIndex = INDEX_NONE;
};

enum class ESkillArea : uint8 { None, Circle, Feet, Square, Ring, Single, Line, Rays, Global };

struct FCardLink
{
    bool Buff = false;
    ESkillArea Shape = ESkillArea::None;
    bool Self = false;
    float Radius = 0;
    FString Title, Body;
    TArray<FCardLink> Children;
    TArray<FCardSpan> BodySpans;
    float ImpactRadius = 0; // Optional inner example for a single hit within a scatter area.
};

struct FCardAbility
{
    FString Name, Detail;
    float BaseCooldown = 0;
    TArray<FCardLink> Links;
    TArray<FCardSpan> Spans;
};

struct FCardIdle
{
    FString Dir;
    FString CardDir;
    FString Background;
    float DetailCenterY = .55f;
    FString DetailBackground() const { return TEXT("card_hd") / Background; }
    TArray<FVector> GroundContacts; // X, Y from the foot anchor, and contact width in portrait pixels.
    float Overhang = 0;
    void UsePortrait(const FRow& Catalog);
    FVector2D IdleSize;
    float FootX, FootWidth;
    TArray<FVector2D> IdleOffsets;
    TArray<int32> Ends;
    bool Load(const FRow& Row, const FRow& Catalog);
    int32 IdleFrame(float Seconds) const;
};

struct FMotionFrame
{
    FString Key;
    FIntRect Box;
    FVector2D Pivot;
    float Density;
    float EffectScale = 1.f;
};

// The atlas, Slate and alternate skins all address the same tightly trimmed PNGs.
struct FBattleFrames
{
    static FString Folder(const FString& Unit) { return TEXT("battleunits") / Unit / TEXT("frames137"); }
    bool Load(const FString& Unit);
    bool Read(const FString& Action, TArray<FMotionFrame>& Poses, TArray<int32>& Ends, int32* Impact = nullptr) const;

private:
    FString Dir;
    FRow Actions;
    FVector2D Foot;
    float Density = 0, EffectScale = 0;
};

struct FBodyMotion
{
    TArray<FMotionFrame> Poses[3];
    TArray<int32> Ends[3];
    int32 ImpactMs = 0;
    bool Load(const FString& UnitDir, const FString& Skin);
    bool Attacking(int32 AgeMs) const;
    const FMotionFrame& Sample(bool Moving, int32 AgeMs, int32 LoopMs) const;
};

// GM choices belong to the soldier or camp, independently of the saved card.
enum class EUnitForm : uint8 { Standard, Base, Advanced };

struct FSkillClip
{
    FString Action;
    TArray<int32> Slots, Ends;
    FVector2D Offset;
    bool Loop, Finish;
    int32 ReleaseMs = 0;
};

struct FUnitFrame
{
    int32 Track, Index;
    bool Strike;
};

// Slots match the skill table. The base and advanced rosters are compiled separately.
struct FFireballRules
{
    static constexpr int32 Slot = 5;
    bool Active = false;
    int32 ReleaseTicks = 0, CastTicks = 0, FlightTicks = 0, Cooldown = 0, BurnTicks = 0;
    FFixed Range = 0, Damage = 0, Burn = 0;
    TArray<FVector2D> Staff;
    int32 ReleaseFrame = 0;
    bool Load(const FRow& Stats, const FRow& Art);
    bool Enabled() const { return FlightTicks > 0; }
};

struct FMageRules
{
    static constexpr int32 Meteor = 6;
    int32 TeleportSlot = 0, AuraSlot = 0, MarkSlot = 0;
    bool TeleportActive = false, MeteorActive = false;
    int32 TeleportCD = 0, MeteorCD = 0, MarkTicks = 0, MaxMarks = 0;
    int32 Count = 0, Guaranteed = 0, Fall = 0, Spacing = 0;
    FFixed Aura = 0, PerMark = 0, Range = 0, Damage = 0;
    bool Load(const FRow& Stats, bool Advanced);
};

struct FMonkSpell
{
    static constexpr int32 Ward = 4, Heal = 5, Smite = 6;
    int32 Slot = 0, Cooldown = 0, Duration = 0, Count = 1;
    FFixed Range = 0, Amount = 0;
    bool Active = false, Self = false, Cleanse = false;
};

struct FMonkRules
{
    FFixed HPMul = 1, DefenseMul = 1;
    int32 ReleaseTicks = 0, CastTicks = 0;
    TArray<FMonkSpell> Spells;
    bool Load(const FRow& Row, bool Advanced);
};

struct FAngelSpell
{
    static constexpr int32 Shield = 1, Light = 3, Mass = 4, Revive = 5, Sword = 6;
    int32 Slot = 0, Cooldown = 0, Duration = 0;
    FFixed Range = 0;
    bool Active = false;
    bool Resurrection() const { return Slot == Revive || Slot == Mass; }
    bool Unlocked(int32 Stars) const { return Slot == Revive ? Stars < Mass : Slot > 4 || Stars >= Slot; }
};

struct FAngelRules
{
    int32 ReleaseTicks = 0, CastTicks = 0;
    FFixed HPMul = 1, DefenseMul = 1, Heal = 0, Damage = 0, Lifesteal = 0, UndeadMul = 1;
    TArray<FAngelSpell> Spells;
    bool Load(const FRow& Row, bool Advanced);
    bool Enabled() const { return CastTicks > 0; }
};

struct FZombieRules
{
    int32 InfectTicks = 0, AuraTicks = 0, DiseaseTicks = 0, DiseaseSlot = 0, RegenSlot = 0;
    FFixed InfectFlat = 0, InfectFraction = 0, AttackMul = 1, RegenFlat = 0, RegenFraction = 0;
    bool Load(const FRow& Row, bool Advanced);
    FFixed Damage(FFixed MaxHP) const { return InfectFlat + MaxHP * InfectFraction; }
    FFixed Regeneration(int32 Stars, FFixed MaxHP) const
    {
        return RegenSlot && Stars >= RegenSlot ? RegenFlat + MaxHP * RegenFraction : 0;
    }
};

struct FDeathKnightRules
{
    static constexpr int32 Army = 5; // 1044 enhances the base trait in place.
    int32 Souls = 0, Fear = 0, Aura = 0, Pact = 0; // Star slots from faction.xlsx.
    int32 Lifetime = 0, ArmyCD = 0, Invulnerable = 0, Refund = 0, FearTicks = 0, FearCD = 0;
    int32 PactTicks = 0, PactCD = 0, PactRange = 0, ReleaseTicks = 0, CastTicks = 0;
    FFixed FearChance = 0, DarkAura = 0, Heal = 0, Attack = 0;
    bool Load(const FRow& Row);
    bool Enabled() const { return ArmyCD > 0; }
};

struct FNecromancerRules
{
    static constexpr int32 Curse = 3, Blast = 4, Raise = 5, King = 6;
    static constexpr int32 ReleaseTicks = BattleTime::FromTenths(5), CastTicks = BattleTime::FromTenths(10);
    int32 RaiseCooldown = 0, CurseCooldown = 0, BlastCooldown = 0, KingCooldown = 0;
    int32 Duration = 0, PoisonTicks = 0;
    FFixed Range = 0, DefenseDown = 0, BlastMultiplier = 0, PoisonFraction = 0;
    bool Promoted = false;
    bool Load(const FRow& Row);
    bool Enabled() const { return RaiseCooldown > 0; }
};

struct FGargoyleRules
{
    FFixed Trigger = 0, HealPercent = 0, Armor = 0, MagicTaken = 1, RangeBonus = 0;
    int32 Duration = 0, Cooldown = 0, ReleaseMs = 0;
    bool Load(const FRow& Row);
};

struct FVampireRules
{
    FFixed Drain = 0, Aura = 0, DamageMul = 0, SwarmHeal = 0, Revive = 0;
    int32 AuraSlot = 0, Slot = 0, Range = 0, Duration = 0, Cooldown = 0, CastTicks = 0, ReviveCooldown = 0;
    bool Load(const FRow& Row, bool Advanced);
    bool GivesAura(int32 Stars) const { return AuraSlot > 0 && Stars >= AuraSlot; }
};

struct FGhostRules
{
    static constexpr int32 PossessSlot = 6;
    int32 SealRange = 0, PossessRange = 0;
    int32 SealSlot = 0, Duration = 0, Cooldown = 0, DrainSlot = 0, Drain = 0, PossessRank = 0;
    bool ImmunePhysical = false;
    FFixed NonPhysical = 1;
    bool Load(const FRow& Row, bool Advanced);
};

// faction.xlsx uses 1..3 for basic attacks. Skills and towers use property.xlsx damage tags.
enum class EDamageKind : uint8 { Physical = 1, Magic = 2, Siege = 3, NonPhysical, Untyped };

inline EDamageKind DamageKindFromTag(int32 Tag)
{
    switch (Tag)
    {
    case 101: return EDamageKind::Physical;
    case 102: return EDamageKind::Magic;
    case 111: return EDamageKind::Siege;
    default: return EDamageKind::NonPhysical;
    }
}

inline FFixed DefenseScaleFor(EDamageKind Kind)
{
    return Kind == EDamageKind::Magic ? FFixed::Percent(80) :
           Kind == EDamageKind::Physical ? FFixed(1) : FFixed(0);
}

struct FBomberRules
{
    EDamageKind Kind = EDamageKind::Siege;
    static constexpr int32 Upgrade = 4, Blast = 5, OnDeath = 6;
    FFixed HPMul = 1, MoveMul = 1, ChargeBonus = 0;
    FFixed AttackMul = 0, FlatDamage = 0, UpgradeMul = 0;
    FFixed SplashFraction = 0, DecayFraction = 0;
    int32 ChargeTicks = 0, ImpactTicks = 0;
    bool DeathBlast = false;
    bool BlastActive = false, UpgradeActive = false, DeathBlastActive = false;
    int32 LiveSlot(int32 Stars) const { return Stars >= Upgrade && UpgradeMul > 0 ? Upgrade : Blast; }
    bool Load(const FRow& Row);
    bool Enabled() const { return ImpactTicks > 0; }
    bool Charging(int32 Stars, int32 RunTicks) const
    {
        return Stars >= 3 && ChargeTicks > 0 && RunTicks >= ChargeTicks;
    }
    FFixed MoveScale(int32 Stars, int32 RunTicks) const
    {
        if (Stars < 2)
            return 1;
        return MoveMul * (Charging(Stars, RunTicks) ? 1 + ChargeBonus : 1);
    }
};

struct FRaiseShieldRules
{
    static constexpr int32 Slot = 5;
    int32 Duration = 0, Cooldown = 0;
    FFixed MoveMul = 1, RangedTakenMul = 1;
    bool Enabled() const { return Duration > 0; }
    bool Load(const FRow& Row);
};

struct FCavalryRules
{
    int32 Slot = 0;
    bool Active = false;
    FFixed AttackMul = 1, SpeedMul = 1, DefenseMul = 1, InfantryStrikeMul = 1;
    FFixed ChargeMoveMul = 1, ChargeAttackMul = 1;
    int32 FinishImpactMs = INDEX_NONE;
};

struct FBlizzardRules
{
    bool Active = false;
    int32 Slot = 0, ReleaseTicks = 0, Cooldown = 0, Waves = 0, ChillTicks = 0, FreezeAfter = 0, FreezeTicks = 0;
    FFixed Range = 0, Damage = 0, MoveMul = 1, AttackMul = 1;
    bool Load(const FRow& Row);
};

// Each caster owns an independent streak, even when storms cover the same units.
struct FBlizzard
{
    int32 Source, Cell, Release, End;
    int32 Stopped = INDEX_NONE;
    EDamageKind Kind = EDamageKind::Magic;
    TMap<int32, int32> Hits;
};

struct FStarStats
{
    FFixed HP = 1, Attack = 1, Defense = 1, Speed = 1, Knowledge = 1;
    FFixed CritBonus = 0, RangeBonus = 0, PhysicalTaken = 1, CavalryTaken = 1, JobMul = 1;
    int32 TargetJob = 0;
};

enum class ECastMode : uint8 { Unavailable, Automatic, AI };

struct FOniRules
{
    static constexpr int32 Cleave = 1, Blink = 2, Curse = 3, Split = 4, Blade = 5, Mask = 6;
    int32 BladeDuration = 0, BladeCD = 0, YomiDuration = 0, MaxStacks = 0;
    int32 BlinkRange = 0, BlinkCD = 0, CurseTicks = 0;
    int32 CloneDuration = 0, SplitCD = 0;
    FFixed AttackPerStack = 0, BlastAttackMul = 0, Chance = 0, CloneAttack = 0, BlinkPower = 0;
    int32 MaskDuration = 0, MaskCD = 0, MaskRadius = 0, ExtraTicks = 0;
    FFixed MaskDamage = 0, Drain = 0, AttackBonus = 0, Move = 0, Bonus = 0;
    bool Enabled() const { return BladeDuration > 0; }
    bool Load(const FRow& Row);
    bool LoadMask(const FRow& Stats);
};

struct FGhostTamerRules
{
    static constexpr int32 Trait = 5, Domain = 6;
    int32 AbsorbRadius = 0, BlinkSlot = 0, LifeSlot = 0, KillSlot = 0, EnhanceSlot = 0;
    int32 BlinkRange = 0, BlinkCD = 0;
    bool BlinkActive = false, DomainActive = false;
    FFixed HPPercent = 0, DrainPercent = 0, ExecutePercent = 0, BlinkPower = 0;
    FFixed RegenPercent = 0, CDReducePercent = 0;
    FFixed AttackPercent = 0, CritPercent = 0, AttackSpeedPercent = 0;
    FFixed StarEnhance = 0, RankEnhance[4] = {};
    int32 DomainBaseRadius = 0, DomainRangePerSoul = 0, DomainCD = 0, DomainDuration = 0;
    FFixed DomainSlowPercent = 0, DomainHealReducePercent = 0;
    bool Enabled() const { return BlinkSlot > 0; }
    bool HasDomain() const { return DomainDuration > 0; }
    bool Load(const FRow& Row, bool Advanced, bool Archive);
};

struct FShipLevel
{
    int32 XP = 0;
    FFixed HP, Attack, Defense, Rate, Crit, PowerShare, SpeedShare;
};

struct FGhostFleetRules
{
    FShipLevel Levels[5];
    FFixed Ram, Tide, StarBonus, RankBonus, Laser;
    int32 RamCD, RamRange, RamRadius, TideCD, TideRange, TideRadius;
    int32 Cap1, Cap3, Cap4, Cap5, XP, PerStar, PerRank, Range;
    int32 AuraLevel, ReviveLevel, ReviveCD, Rays, Duration, Charge, Cooldown;
    uint16 RamStun = 0;
    uint8 SailTicks = 7, ShellRadius = 0;
    bool Load(const FRow& Row);
    int32 Cap(int32 Stars, bool Advanced) const
    {
        return Advanced ? Cap5 : Stars >= 4 ? Cap4 : Stars >= 3 ? Cap3 : Stars >= 1 ? Cap1 : 0;
    }
};

struct FUnitSpec
{
    FFixed CollisionRadius = .15;
    FString Dir;
    FVector2D Offset[3];
    TArray<int32> Frames[3];
    TArray<FSkillClip> SkillClips;
    // The unenchanted strike shares the attack timeline. Append it after the numbered spells.
    TOptional<FVector2D> SteelOffset;
    int32 SteelTrack() const { return SteelOffset.IsSet() ? 3 + SkillClips.Num() : INDEX_NONE; }
    int32 TrackCount() const { return 3 + SkillClips.Num() + int32(SteelOffset.IsSet()); }
    bool IsSkillTrack(int32 Track) const { return SkillClips.IsValidIndex(Track - 3); }
    int32 ImpactMs = 0, ChargeMs = 0;
    FString Action(int32 Track) const;
    FString FrameKey(int32 Track, int32 Index) const
    {
        return FBattleFrames::Folder(Dir) / Action(Track) / FString::FromInt(Index + 1);
    }
    const TArray<int32>& Ends(int32 Track) const { return Track == SteelTrack() ? Frames[2] : Track < 3 ? Frames[Track] : SkillClips[Track - 3].Ends; }
    FVector2D Origin(int32 Track) const { return Track == SteelTrack() ? SteelOffset.GetValue() : Track < 3 ? Offset[Track] : SkillClips[Track - 3].Offset; }
    int32 ActionTrack(const struct FSoldier& Unit, bool Moving, int32 ClockMs, int32 AttackMs) const;
    FUnitFrame Sample(const struct FSoldier& Unit, bool Moving, float Phase, int32 ClockMs, int32 AttackMs) const;
    int32 Id, Knowledge;
    FFixed HP, Attack, Defense, Crit, Interval, Range, Speed, Spawn;
    int32 CampDuration = 0; // Battle ticks, only for temporary camps of this form.
    bool LoadCampTiming(const FRow& Row);
    int32 SpawnTicks() const
    {
        // Recover faction.xlsx's decimal seconds before rounding up to a full battle tick.
        const int32 Ms = (Spawn * 1000).Round();
        return FMath::Max(1, FMath::DivideAndRoundUp(Ms, BattleTime::Ms));
    }
    bool Flying;
    EDamageKind AttackType = EDamageKind::Physical;
    FOniRules Oni;
    FGhostTamerRules GhostTamer;
    TSharedPtr<FGhostFleetRules> Fleet;
    FFixed PierceChance = 0;
    int32 BuildingDamageMask = 0;
    bool CanDamageBuildings(int32 Slot) const
    {
        return Slot >= 1 && Slot <= 6 && (BuildingDamageMask & (1 << (Slot - 1))) != 0;
    }
    FFireballRules Fireball;
    FMageRules Mage;
    FBlizzardRules Blizzard;
    FMonkRules Monk;
    FAngelRules Angel;
    FZombieRules Zombie;
    FNecromancerRules Necromancer;
    FDeathKnightRules Knight;
    FVampireRules Vampire;
    FGhostRules Ghost;
    TArray<FVector2D> GhostSockets; // Relative to the flying body's centre, through the release pose.
    FBomberRules Bomber;
    FRaiseShieldRules RaiseShield;
    FCavalryRules Cavalry;
    FGargoyleRules Gargoyle;
    bool Sonic(int32 Stars) const { return Gargoyle.RangeBonus > 0 && Stars >= 4; }
    EDamageKind BasicAttackKind(int32 Stars) const
    {
        return Sonic(Stars) ? EDamageKind::Magic : AttackType;
    }
    FFixed AttackRange(int32 Stars) const { return Range + Multipliers(Stars).RangeBonus + (Sonic(Stars) ? Gargoyle.RangeBonus : 0); }
    FFixed CritChance(int32 Stars) const { return FMath::Clamp(Crit + Multipliers(Stars).CritBonus, FFixed(0), FFixed(1)); }
    ECastMode CastMode(int32 Slot, int32 Stars) const;
    bool AllowsCast(int32 Slot, int32 Stars, const FAIOrder& Order) const;
    TArray<FStarStats> StarStats;
    bool LoadStarStats(const FRow& Row);
    FStarStats Multipliers(int32 Stars) const
    {
        return StarStats.IsValidIndex(Stars) ? StarStats[Stars] : FStarStats{};
    }
    bool Fortified = false; // 1030 blocks both cavalry bonuses.
    bool LoadCavalry(const FRow& Row);
    bool Charged(int32 RunTicks) const { return ChargeMs > 0 && RunTicks * BattleTime::Ms >= ChargeMs; }
    FFixed AttackPower(int32 Stars, bool ChargeHit = false, int32 TargetJob = 0, bool TargetFlying = false, bool TargetFortified = false) const
    {
        // 1054 checks movement as well as job; 1030 blocks both charge and 1054. Other job counters (e.g. 3039) ignore movement.
        const bool Infantry = !TargetFlying && !TargetFortified && (TargetJob == 1 || TargetJob == 2);
        const auto Stats = Multipliers(Stars);
        return Attack * Stats.Attack * (Stats.TargetJob == TargetJob ? Stats.JobMul : 1) *
               (Stars >= 1 ? Cavalry.AttackMul : 1) *
               (ChargeHit && !TargetFortified ? Cavalry.ChargeAttackMul : 1) *
               (Stars >= 4 && Infantry ? Cavalry.InfantryStrikeMul : 1);
    }
    FFixed MoveScale(int32 Stars, int32 BomberRunTicks = 0, int32 ChargeTicks = 0) const
    {
        return Multipliers(Stars).Speed * Bomber.MoveScale(Stars, BomberRunTicks) *
               (Stars >= 2 ? Cavalry.SpeedMul : 1) * (Charged(ChargeTicks) ? Cavalry.ChargeMoveMul : 1);
    }
    FFixed MaxHP(int32 Stars) const
    {
        return HP * Multipliers(Stars).HP * (Stars >= 1 ? Monk.HPMul * Bomber.HPMul : 1) * (Stars >= 2 ? Angel.HPMul : 1);
    }
    FFixed Armor(int32 Stars) const
    {
        return Defense * Multipliers(Stars).Defense * (Stars >= 2 ? Monk.DefenseMul * Angel.DefenseMul : 1) *
               (Stars >= 3 ? Cavalry.DefenseMul : 1);
    }
    FFixed KnowledgeAt(int32 Stars) const { return Knowledge * Multipliers(Stars).Knowledge; }
    void LoadClips(const FRow& Row);
    int32 RecoveryTicks(EUnitForm Form, bool Finisher = false) const;
};

struct FJudgmentRules
{
    int32 Radius = 0, First = 0, Interval = 0, Windup = 0;
    int32 ReplayGap = 0; // Only read from archived pre-105 matches.
    bool Enabled() const { return Radius > 0; }
};

struct FScaleTrial
{
    int32 Caster = INDEX_NONE, Release = INDEX_NONE;
    int32 Targets[2] = {INDEX_NONE, INDEX_NONE}; // Lowest, highest. Old recordings store blue, red.
    TArray<int32> Judged; // Per caster. Do not swap the same survivors straight back.
    int32 LastExchange = INDEX_NONE; // Visual cue only. Cancelled trials produce no gem flash.
};

struct FCard : FUnitSpec
{
    FJudgmentRules Judgment;
    bool ReapSoul = false, VoidBody = false;
    FFixed ReapChance = 0;
    int32 ReapRadius = 0; // 3057 search distance in hexes. The swing remains melee.
    FString Name, Body, AdvBody, Shadow, Race, Job, Bio, AdvName;
    TArray<FCardAbility> Traits, StarSkills;
    FCardIdle Idle, AdvIdle;
    TSharedPtr<FBodyMotion> AdvancedMotion;
    // Progress belongs to the player. An enemy of the same type must keep its own appearance.
    FUnitSpec AdvancedSpec;
    const FUnitSpec& Spec(EUnitForm Form) const { return Form == EUnitForm::Advanced ? AdvancedSpec : *this; }
    const FBodyMotion* Motion(int32 Side = 0, EUnitForm Form = EUnitForm::Standard) const
    {
        return Form == EUnitForm::Advanced || (Form == EUnitForm::Standard && Side == 0 && Advanced)
                   ? AdvancedMotion.Get() : nullptr;
    }
    bool LeavesCorpse = false;
    FFixed BattleHP(int32 Side, EUnitForm Form) const { return Spec(Form).MaxHP(BattleStars(Side, Form)); }
    bool UsesPromotion() const
    {
        return !StarStats.IsEmpty() || Knight.Enabled() || Oni.Enabled() || GhostTamer.Enabled() || Angel.Enabled() || Fireball.Enabled() || Id == 1004 || Blizzard.Slot ||
               Bomber.Enabled() || ChargeMs > 0;
    }
    EUnitForm BattleForm(int32 Side, EUnitForm Form) const
    {
        const bool Promoted = UsesPromotion() && Side == 0 && Form == EUnitForm::Standard && Advanced;
        return Form == EUnitForm::Advanced || Promoted ? EUnitForm::Advanced : EUnitForm::Base;
    }
    float BaseScale = 1.f, AdvScale = 1.f;
    void LoadBattleScales(const FRow& Row);
    // The soldier keeps its form even when a missing advanced clip falls back to base art.
    float BattleScale(int32 Side, EUnitForm Form) const
    {
        return BattleForm(Side, Form) == EUnitForm::Advanced ? AdvScale : BaseScale;
    }
    int32 BattleStars(int32 Side, EUnitForm Form) const { return Side || Form == EUnitForm::Advanced ? 4 : Stars; }
    int32 DrawTier(int32 Side) const
    {
        // The red roster has its own fixed four-star profile, even when it shares a unit with blue.
        return Side ? 4 : Advanced ? HandRules::Breakthrough : Stars;
    }
    const FString& BattleName(int32 Side = 0, EUnitForm Form = EUnitForm::Standard) const
    {
        return BattleForm(Side, Form) == EUnitForm::Advanced ? AdvName : Name;
    }
    int32 AdvCost, AdvMats;
    bool Advanced;
    // In the lobby, Standard follows the saved breakthrough. A preview only overrides the displayed form.
    EUnitForm LobbyForm(EUnitForm Form = EUnitForm::Standard) const
    {
        if (Form != EUnitForm::Standard)
            return Form;
        return Advanced ? EUnitForm::Advanced : EUnitForm::Base;
    }
    const FString& DisplayName(EUnitForm Form = EUnitForm::Standard) const
    {
        return LobbyForm(Form) == EUnitForm::Advanced ? AdvName : Name;
    }
    bool CanAdvance() const { return Stars == 4 && !Advanced && AdvMats >= AdvCost; }
    const FCardIdle& Portrait(bool Lobby, int32 Side = 0, EUnitForm Form = EUnitForm::Standard) const
    {
        const bool Adv = (Lobby ? LobbyForm(Form) : BattleForm(Side, Form)) == EUnitForm::Advanced;
        return Adv && !AdvIdle.Ends.IsEmpty() ? AdvIdle : Idle;
    }
    int32 JobId, RaceId, Stars, Shards;
    TArray<int32> Costs;
    int64 RefundShards() const
    {
        int64 Total = 0;
        for (int32 Level = 1; Level < Stars; ++Level)
            Total += Costs[Level - 1];
        return Total;
    }
    int32 RefundMaterials() const { return Advanced ? AdvCost : 0; }
    int32 Rank, Cap, BuildingHP;
    int32 CampUpgradePrice = 0;
    float FootRatio, AdvFootRatio;
};

struct FCampUpgrade
{
    int32 Price = 0;
    const TCHAR* LockedReason = nullptr;
};

enum class ETowerPhase : uint8 { Idle, Charging, Firing, Cooling };

struct FTowerAbility
{
    int32 Id = 0, Cooldown = 0, TargetJob = 0, Scope = 0;
    FFixed Param[7] = {}, Buff[5] = {};
    TArray<FCardLink> Links;
    TArray<FCardSpan> Spans;
    int32 Ticks(int32 Slot) const { return BattleTime::FromSeconds(Param[Slot]); }
    int32 CastRange(int32 AttackRange) const { return Id == 3013 ? int32(Param[3]) : AttackRange; }
};

struct FTowerStats
{
    FTowerAbility Trait, Skills[2];
    const FTowerAbility& AbilityAt(int32 Slot) const { return Slot ? Skills[Slot - 1] : Trait; }
    bool Portal() const { return Trait.Id == 3080; }
    int32 PortalCapacity() const { return int32(Trait.Param[1]); }
    int32 PortalRadius() const { return int32(Trait.Param[3]); }
    int32 AuraRadius() const
    {
        return Trait.Id == 3003 || Trait.Id == 3060 ? int32(Trait.Param[0]) : INDEX_NONE;
    }
    bool Load(const FRow& Row);
    const FTowerAbility* Skill(int32 Id) const
    {
        for (const auto& S : Skills)
            if (S.Id == Id) return &S;
        return nullptr;
    }
};

// Only effects targeting the building itself may grant this bonus. Soldier haste is separate.
struct FTowerHaste
{
    int32 Percent = 0, Until = 0;
    int32 BonusAt(int32 Tick) const { return Tick >= 0 && Tick < Until ? FMath::Max(0, Percent) : 0; }
};

struct FShipSoul
{
    int32 Card, Stars;
    EUnitForm Form;
};

struct FGhostShip
{
    int32 Owner = INDEX_NONE, Card = INDEX_NONE, Stars = 0, Cap = 0, XP = 0, ReviveAt = 0;
    bool Advanced = false;
    FFixed CaptainPower, CaptainRate, Attack, Rate, RateFactor, ChargeWork;
    ETowerPhase Phase = ETowerPhase::Idle;
    int32 PhaseAt = 0;
    TArray<FShipSoul> Souls;
    bool Active() const { return Cap > 0; }
};

struct FTowerState
{
    FGhostShip Ship;
    int32 GuardSerial = INDEX_NONE; // Stable even when Army is compacted.
    int32 SpentGold = 0, SaleToken = 0; // A new quote on every build and upgrade, preserved by relocation.
    int32 Souls = 0, ReadyAt[2] = {}, LaserStart = INDEX_NONE;
    FTowerHaste AttackSpeed;
    int32 LaserAdvance = 0; // Extra time earned since LaserStart, in hundredths of a tick.
    bool GMPlaced = false; // Appears instantly and never occupies a regular tower slot.
    uint8 PortalUsed = 0; // ReadyAt[0] is the end of the shared cooldown.
};

struct FTile
{
    static constexpr int32 CapacityPerTeam = 5;
    bool Square = false;
    FIntVector Cube; // XY grid coordinates for current games, cube for archived hex matches.
    TArray<int32> Adjacent, Occupants;
    int32 Count[CombatSides] = {};
    int32 SpellDropReady[2] = {}; // Through hand 106, the earring granted a ward per tile.
    bool Occupied() const { return Count[0] || Count[1] || Count[NeutralSide]; }
    bool DestroyedByNeutral = false;
    int32 Side = -1, Terrain = 0, Variant = 0, Marker = -1;
    ESite Site = ESite::Empty;
    int32 Card = -1, Tower = 0, Level = 1, Income = 0;
    FFixed HP = 0, MaxHP = 0, Timer = 0, Cooldown = 0;
    int32 BuiltTick = INDEX_NONE;
    FAITarget TowerFocus; // Keep by serial or construction tick, never by an Army index.
    FTowerState TowerState;
    void ClearSite();
    bool Garrisoned() const { return Site == ESite::Tower && TowerState.GuardSerial != INDEX_NONE; }
    bool Ship() const { return Site == ESite::Tower && TowerState.Ship.Active(); }
    // Card camps store a special-rule index. The castle needs no kit in the card pool.
    static constexpr int32 CastleCampRule = -2;
    int32 CampRule = INDEX_NONE, CampStars = INDEX_NONE;
    // BuiltTick identifies the building and anchors its waves even after a lifetime refresh.
    int32 CampRefreshedUntil = INDEX_NONE;
    bool TemporaryCamp() const { return Site == ESite::Camp && CampRule != INDEX_NONE; }
    bool CastleCamp() const { return Site == ESite::Camp && CampRule == CastleCampRule; }
    static constexpr int32 IncomeTicks = BattleTime::Hz;
    int32 PaidTick = INDEX_NONE, PaidGold = 0;
    bool Ruin = false;
    bool CampExpired = false; // Visual cue only. Expiry leaves an ordinary, reusable cell.
    EUnitForm CampForm() const { return Level > 1 ? EUnitForm::Advanced : EUnitForm::Base; }
    bool IsEnemyBuilding(int32 AttackerSide) const
    {
        return Site != ESite::Empty && HP > 0 && Side == 1 - AttackerSide;
    }
    bool IsEnemySkillBuilding(int32 AttackerSide) const
    {
        return Site != ESite::Castle && IsEnemyBuilding(AttackerSide);
    }
    bool CanStand(int32 ForSide, bool Flying, int32 Reserved = 0) const
    {
        return Site == ESite::Empty && (Square || Count[ForSide] + Reserved < CapacityPerTeam) && (Flying || Terrain != 102);
    }
    int32 InitialSide = INDEX_NONE; // Opening territory, independent of later captures or camera resets.
    // Visual cue only. Repainting a cell replaces its previous flash without touching the match digest.
    int32 TerrainCastTick = INDEX_NONE, TerrainCastCenter = INDEX_NONE;
};

// Ice residency follows the logical cell, including the outgoing edge. A freeze can outlast residency.
struct FUnitFrost
{
    int32 Entered = INDEX_NONE, Left = INDEX_NONE, NextFreeze = INDEX_NONE;
    int32 FrozenAt = INDEX_NONE, Until = INDEX_NONE, PausedTicks = 0;
    int32 ChillUntil = INDEX_NONE;
    // Stun and ice pause the same action clock but retain independent expiry and visuals.
    int32 StunUntil = 0;
    bool Stunned(int32 Tick) const { return StunUntil > 0 && Tick < StunUntil; }
    bool Disabled(int32 Tick) const { return Stunned(Tick) || Frozen(Tick); }
    FFixed ChillMove = 1, ChillAttack = 1;
    bool Chilled(int32 Tick) const { return ChillUntil != INDEX_NONE && Tick < ChillUntil; }
    bool OnIce() const { return Entered != INDEX_NONE; }
    bool Frozen(int32 Tick) const { return Until != INDEX_NONE && Tick < Until; }
};

// A stay and its residual damage are one effect, even across adjacent tiles or a quick return.
struct FTerrainDot
{
    int32 NextHit = INDEX_NONE, Until = INDEX_NONE;
    bool Active(int32 Tick) const { return Until != INDEX_NONE && Tick < Until; }
    bool Occupying() const { return Until == MAX_int32; }
};

struct FMonkCast
{
    int32 ReadyAt[3] = {}; // Ward, heal and smite, measured from the start of each cast.
    int32 Slot = 0, Start = 0;
    TArray<int32> Targets; // Stable soldier serials for support, one cell for smite.
    int32& Ready(int32 Index) { return ReadyAt[Index - FMonkSpell::Ward]; }
    int32 Remaining(int32 Index, int32 Tick) const
    {
        return Index >= FMonkSpell::Ward && Index <= FMonkSpell::Smite
            ? FMath::Max(0, ReadyAt[Index - FMonkSpell::Ward] - FMath::Max(0, Tick)) : 0;
    }
};

struct FUnitWard
{
    FFixed Amount = 0, Maximum = 0;
    int32 Until = 0;
    bool Active(int32 Tick) const { return Amount > 0 && Until > Tick; }
    // The dome and HUD must disappear on the same battle tick, even before state cleanup.
    FFixed Fraction(int32 Tick) const
    {
        return Active(Tick) && Maximum > 0 ? FMath::Clamp(Amount / Maximum, FFixed(0), FFixed(1)) : 0;
    }
    FFixed Absorb(FFixed Raw, int32 Tick)
    {
        const FFixed Blocked = Active(Tick) ? FMath::Min(Amount, Raw) : 0;
        Amount -= Blocked;
        return Raw - Blocked;
    }
};

struct FFireballCast
{
    int32 Cell = INDEX_NONE, Start = 0, ReadyAt = 0;
};

// A released spell keeps its owner even if Army compacts before contact or a later burn tick.
struct FMageSource
{
    int32 Serial, Side, Card, Cell;
    EUnitForm Form;
    EDamageKind Kind = EDamageKind::Untyped;
};

struct FFireballShot
{
    static constexpr int32 BurstMs = 760;
    FMageSource Owner;
    int32 TargetCell, Launch, Contact;
};

struct FSpellBurn
{
    FMageSource Owner;
    int32 NextHit, Until;
    FFixed TowerPower = 0; // 3021 damage per second. Owner.Card is INDEX_NONE.
};

// A shell owns its landing hex after launch, even if the mortar is destroyed.
struct FMortarFire
{
    static constexpr int32 FlightTicks(int32 Skill) { return Skill == 3022 ? 8 : 7; }
    int32 Source, Side, Cell, Start, End;
    FFixed Power;
    bool Active(int32 Now) const { return Start <= Now && Now < End; }
};

enum class EMageHit : uint8 { None, Fireball, Burn, Meteor, HolyLight, Infection, BatSwarm, Yomi, YomiBlast, Awakening, BlinkSlash, GhostBlink, PoisonBlast, Poison, GhostExecution };

struct FSpellPoison
{
    FMageSource Owner{};
    int32 NextHit = INDEX_NONE, Until = INDEX_NONE;
    bool Active(int32 Tick) const { return Until >= 0 && Tick <= Until; }
};

struct FInfection
{
    FMageSource Owner{};
    int32 Start = INDEX_NONE, NextHit = INDEX_NONE, Until = INDEX_NONE, AuraAt = INDEX_NONE;
    // The final pulse resolves before removal, including a conversion on lethal damage.
    bool Active(int32 Now) const { return Start >= 0 && Now <= Until; }
};

struct FMageCast
{
    int32 Slot = 0, Start = 0, Cell = INDEX_NONE, Target = INDEX_NONE;
    int32 MeteorReady = 0, TeleportReady = 0;
    int32 Stacks = 0, Until = 0;
    int32 Marks(int32 Tick) const { return Tick < Until ? Stacks : 0; }
};

struct FMeteorVolley
{
    FMageSource Owner;
    int32 Center, Next, Launched = 0;
};
struct FMeteorShot
{
    static constexpr int32 BurstMs = 680;
    FMageSource Owner;
    int32 Cell, Launch, Contact; // Queued hand shots have no cell until launch.
    int32 BombDamage = 0; // Special-card bombardment has no unit caster and hits both sides.
    FFixed FrostPower = 0; // A frozen soldier calls one unit-only strike, independent of 1056.
    int32 FrostSerial = 0; // Presentation offset for simultaneous impacts on one hex.
};
struct FTeleport
{
    int32 Target, From, Next, To, Tick;
    FFixed Progress;
    int32 BlinkSlot = INDEX_NONE; // 3047 departure formation slot. Mage portals have no blink slot.
    // Hand portals share the cast center and castle, but land on individual tiles.
    int32 Gate = INDEX_NONE, FromSlot = 0;
    bool White = false;
    int32 GateHome = INDEX_NONE;
    bool Formation = false; // Share the two portals among all arrivals from the same cast.
    static constexpr int32 GateMs = 1000; // Includes the last landing sparks. Presentation only.
};

struct FBomberState
{
    int32 RunTicks = 0, DecayAt = INDEX_NONE, BlastAt = INDEX_NONE;
};

struct FAngelCast
{
    int32 Slot = 0, Start = 0, Cell = INDEX_NONE, Target = INDEX_NONE;
    int32 ReadyAt[7] = {};
    int32 SwordUntil = 0;
    bool Sword(int32 Tick) const { return SwordUntil > 0 && Tick < SwordUntil; }
};

struct FReviveLight
{
    int32 Cell, Tick, Side;
};

struct FHaloField
{
    FMageSource Owner;
    int32 Cell, Start, End;
};

// Logical remains outlive the short, capped death animation. A reservation belongs to one caster.
struct FFallenUnit
{
    int32 Side, Card, Cell, Home;
    EUnitForm Form;
    int32 ReservedBy = INDEX_NONE;
    int32 PossessedAt = INDEX_NONE;
    int32 HandStars = INDEX_NONE;
    // Presentation only. A grave can fade without consuming this revival target.
    int32 Serial = INDEX_NONE, ContactMs = INDEX_NONE, Slot = 0;
    bool Direct = false;
    int32 FallenAt = INDEX_NONE;
};

struct FBatSwarm
{
    FMageSource Owner{};
    int32 Start = INDEX_NONE, Next = 0, Until = 0;
    FFixed Damage = 0;
    bool Active(int32 Tick) const { return Start >= 0 && Tick < Until; }
};

struct FDeathKnightCast
{
    int32 ArmyReady = 0, FearReady = 0, PactReady = 0;
    int32 Cell = INDEX_NONE, Victim = INDEX_NONE;
    struct FStack { int32 Until; FFixed Attack; };
    TArray<FStack> Pacts;
    FFixed Bonus(int32 Tick) const
    {
        FFixed Amount = 0;
        for (const auto& Stack : Pacts)
            if (Tick < Stack.Until) Amount += Stack.Attack;
        return Amount;
    }
    int32 ReadyAt(const FDeathKnightRules& Rules, int32 Slot) const
    {
        return Slot == Rules.Army ? ArmyReady : Slot == Rules.Fear ? FearReady : Slot == Rules.Pact ? PactReady : 0;
    }
};

struct FFear
{
    int32 Until = 0;
    FFixed Chance = 0;
    int32 SourceSide = INDEX_NONE; // The caster owns the roll even after leaving the field.
    int32 StartMs = INDEX_NONE; // Visual only. The skull travels with this victim, including on refresh.
    int32 MissedAt = INDEX_NONE; // Visual feedback for a lost attack.
    bool FromAura() const { return Until == INDEX_NONE; }
    bool Active(int32 Now) const { return FromAura() || (Until > 0 && Now < Until); }
};

struct FNecromancerCast
{
    int32 Cell = INDEX_NONE, RaiseReady = 0, CurseReady = 0, BlastReady = 0, KingReady = 0;
    int32 ReadyAt(int32 Slot) const
    {
        switch (Slot)
        {
        case FNecromancerRules::Raise: return RaiseReady;
        case FNecromancerRules::Curse: return CurseReady;
        case FNecromancerRules::Blast: return BlastReady;
        case FNecromancerRules::King: return KingReady;
        default: return 0;
        }
    }
};

struct FPainCurse
{
    int32 Start = INDEX_NONE, Until = 0;
    FFixed DefenseDown = 0;
    bool Active(int32 Tick) const { return Start >= 0 && Tick < Until; }
};

struct FYomiFire
{
    FMageSource Owner{};
    int32 Stacks = 0, Next = 0, Until = 0;
    FFixed Damage = 0;
    int32 CurseTicks = 0; // Snapshot of 3048 for damage pulses after the source leaves play.
    int32 FirstContactMs = 0; // Presentation only.
    bool Active(int32 Tick) const { return Stacks > 0 && Tick < Until; }
};

struct FOniMarks
{
    int32 Stacks = 0;
    bool Cursed = false;
    int32 ContactMs = 0;
};

struct FOniState
{
    int32 BladeReady = 0, BladeUntil = 0;
    int32 BlinkReady = 0, MaskReady = 0, MaskUntil = 0, Hits = 0;
    int32 SplitReady = 0, CloneUntil = 0; // Caster cooldown and independent summon expiry.
    int32 Owner = INDEX_NONE; // A clone uses its own serial for damage and its parent's for the pair limit.
    FFixed Attack = 1;
    int32 BladeStartMs = INDEX_NONE, SplitAt = INDEX_NONE; // Presentation only.
    bool Cleaved = false; // Widen the trail on this swing only.
    bool EnchantedSwing = false; // Keep the same picture and sound if the buff expires during recovery.
    bool Clone() const { return Owner != INDEX_NONE; }
    bool BladeActive(int32 Tick) const { return BladeUntil > 0 && Tick < BladeUntil; }
    int32 Stacks(int32 Tick) const { return Tick < MaskUntil ? Hits : 0; }
};

struct FGhostTamerState
{
    int32 Souls = 0;
    int32 JobCounts[6] = {}; // 1=warrior, 2=assassin, 3=cavalry, 4=mage, 5=healer
    int32 RankCounts[6] = {}; // Presentation only: souls by rank (1..5), excluded from ZBattleHash.
    FFixed EnhanceBonus = 0;
    int32 PulseAt = INDEX_NONE;
    int32 BlinkReady = 0, DomainReady = 0;
    FFixed EnhanceMul(int32 Stars, const FGhostTamerRules& Rules) const
    {
        return Rules.EnhanceSlot && Stars >= Rules.EnhanceSlot ? FFixed(1) + EnhanceBonus : FFixed(1);
    }
    int32 ReadyAt(const FGhostTamerRules& Rules, int32 Slot) const
    {
        return Slot == Rules.BlinkSlot ? BlinkReady : Slot == FGhostTamerRules::Domain ? DomainReady : 0;
    }
};

struct FGhostDomain
{
    int32 Caster = INDEX_NONE, Side = 0, Cell = INDEX_NONE, Radius = 2;
    int32 Start = 0, End = 0;
    FFixed SlowFraction = 0, HealReduceFraction = 0;
    int32 OriginSlot = INDEX_NONE; // Presentation only: caster foot standing slot; excluded from ZBattleHash.
    bool Active(int32 Tick) const { return Tick >= Start && Tick < End; }
};

struct FGhostDomainEffect
{
    FFixed SlowFraction = 0, HealReduceFraction = 0;
    bool Active() const { return SlowFraction > 0 || HealReduceFraction > 0; }
};

// Presentation only: aggregated absorbed-soul totals & boosts for inspector display.
struct FGhostTamerSummary
{
    int32 Souls = 0;
    int32 DomainRadius = 0;
    FFixed HPBonusPercent = 0;
    FFixed DrainPercent = 0;
    FFixed RegenPercent = 0;
    FFixed CDReducePercent = 0;
    FFixed AttackBonusPercent = 0;
    FFixed CritBonusPercent = 0;
    FFixed AttackSpeedPercent = 0;
    FFixed EnhanceBonusPercent = 0;
    FFixed DomainSlowPercent = 0;
    FFixed DomainHealReducePercent = 0;
    bool Empowered = false;
    bool HasDomain = false;
};

// Presentation only: soul ribbon from a corpse or dying undead unit to the GhostTamer.
struct FGhostAbsorb
{
    static constexpr int32 LifetimeMs = 680;
    int32 StartMs = 0, Cell = INDEX_NONE, Side = 0, Slot = 0, Receiver = INDEX_NONE, JobId = 0;
};

struct FTowerDebuffs
{
    int32 RootUntil = 0, FrogUntil = 0, SlowUntil = 0, AgeUntil = 0;
    FFixed SlowMul = 1, AgeMul = 1, AgeAttackMul = 1, FrogMove = FFixed::Percent(50);
    int32 RootStart = 0; // Presentation only. Reapplying 3012 extends the hold without restarting growth.
    int32 SealFxUntil = 0; // Presentation only. A ghost may extend the shared seal beyond the spire's mark.
    TArray<int32> AgeEnds; // 106 stacks, each with its own expiry.
    bool Rooted(int32 Tick) const { return RootUntil > 0 && Tick < RootUntil; }
    bool Frog(int32 Tick) const { return FrogUntil > 0 && Tick < FrogUntil; }
    FFixed Slow(int32 Tick) const { return SlowUntil > 0 && Tick < SlowUntil ? SlowMul : 1; }
    bool Aged(int32 Tick) const { return AgeUntil > 0 && Tick < AgeUntil; }
    FFixed AgeScale(int32 Tick, FFixed PerStack) const
    {
        if (!Aged(Tick)) return 1;
        FFixed Factor = 1;
        for (int32 End : AgeEnds)
            if (Tick < End) Factor *= PerStack;
        return Factor;
    }
};

// Equipment timers belong to the actual soldier, never its roster entry or current array index.
struct FUnitGear
{
    bool Direct = false, FuseUsed = false, SpellDropPending = false;
    int32 SoulUntil = 0, FluteUntil = 0;
    FFallenUnit Soul{};
    bool CarryingSoul(int32 Now) const { return SoulUntil > 0 && Now < SoulUntil; }
    struct FCharge
    {
        int32 Serial = INDEX_NONE, Card = INDEX_NONE, Side = INDEX_NONE, Stars = 0;
        EUnitForm Form = EUnitForm::Base;
        FFixed Attack = 0;
    } Charge;
    int32 ContractUntil = 0, ContractBrokenAt = INDEX_NONE, WaxUntil = 0;
    FFixed WaxSlow = 0;
    bool Contract(int32 Now) const { return ContractUntil > 0 && Now < ContractUntil; }
    int32 LegacyContractImmunityUntil() const
    {
        return ContractBrokenAt == INDEX_NONE ? 0 : ContractBrokenAt + 8 * BattleTime::Hz;
    }
    int32 MuramasaUntil = 0;
    int32 HelmUntil = 0;
    // Snapshot the lethal hit before death triggers can remove or transfer its source.
    int32 BladeCard = INDEX_NONE;
    EUnitForm BladeForm = EUnitForm::Base;
    FUnitWard Feather, Guard, Earring, Entry;
    int32 SpearHits = 0, BrokenSlot = 0;
    static bool Grant(FUnitWard& Shield, FFixed Amount, int32 Now, int32 Until)
    {
        if (Amount <= 0) return false;
        if (Shield.Active(Now)) Amount = FMath::Max(Amount, Shield.Amount);
        Shield = {Amount, Amount, Until};
        return true;
    }
};

struct FSoldier
{
    int32 Side, Card, Cell, Home;
    FFixed HP;
    int32 Next = -1, Slot = 0;
    FFixed Progress = 0, Cooldown = 0;
    // Absolute feet in 1/10000 of a cell. A warp invalidates the old anchor.
    FIntPoint Feet{0,0}, PreviousFeet{0,0}, Waypoint{0,0};
    int32 FeetCell = INDEX_NONE, PathGoal = INDEX_NONE, PathUntil = 0;
    // Short-lived route around moving bodies, independent of the terrain path.
    struct FFlank
    {
        int32 Target = INDEX_NONE, Until = 0;
        FIntPoint Anchor{0,0}, Corner{0,0};
        bool Blocked = false;
    } Flank;
    bool Walking = false;
    float AttackAge = 10; // Animation only. Recovery and Cooldown govern combat.
    int32 Serial = INDEX_NONE; // Stable across Army compaction after casualties.
    int32 TowerBonus = 0; // Positive only while stationed on an open arrow tower.
    bool OnTower() const { return TowerBonus > 0; }
    EUnitForm Form = EUnitForm::Standard;
    int32 HealthBarUntil = INDEX_NONE;
    int32 AimCell = INDEX_NONE; // Presentation only. The target may die before the next rendered frame.
    int32 DeathContactMs = INDEX_NONE; // Survives eviction from the capped shatter queue until cleanup.
    // Remaining unfrozen logic ticks. Animation sampling never extends this timer.
    int32 Recovery = 0;
    // Slots 1..6. AI percentages must use the duration at cast, even after leaving an aura.
    int32 CastDuration[7] = {};
    // A ready tick includes any wait before the actual cooldown. No second timer is needed.
    int32 CooldownWait(int32 SlotIndex, int32 Remaining) const
    {
        return CastDuration[SlotIndex] > 0 ? FMath::Max(0, Remaining - CastDuration[SlotIndex]) : 0;
    }
    int32 SkillSlot = 0, SkillStartMs = 0, ChargeTicks = 0;
    bool ChargeFinish = false;
    FUnitFrost Frost;
    FTowerDebuffs TowerDebuffs;
    FTerrainDot Burn, Poison;
    FSpellPoison SpellPoison;
    bool Poisoned(int32 Tick) const { return Poison.Active(Tick) || SpellPoison.Active(Tick); }
    FBatSwarm Bats;
    int32 SwarmReady = 0, CastingUntil = 0, ReviveReady = 0, RevivedMs = INDEX_NONE;
    FInfection Infection;
    FPainCurse Curse;
    FNecromancerCast Necromancer;
    FDeathKnightCast Knight;
    FFear Fear;
    int32 RaisedAt = INDEX_NONE, ExpiresAt = INDEX_NONE;
    int32 RallyEnd = 0, RallyPercent = 0;
    int32 DeathWardUntil = INDEX_NONE; // Visual distinction from later angel shields.
    bool Consumed = false;
    bool Raised() const { return RaisedAt >= 0; }
    int32 KingSummoner = INDEX_NONE; // Stable serial, independent of team, camp and card.
    int32 SummonedAt = INDEX_NONE; // Presentation only.
    int32 ConvertedAt = INDEX_NONE;
    int32 DiseaseUntil = INDEX_NONE;
    int32 StoneStart = INDEX_NONE, StoneUntil = 0, StoneReady = 0;
    bool Petrified(int32 Tick) const { return StoneStart >= 0 && Tick < StoneUntil; }
    int32 SealReady = 0, SealUntil = 0, PossessedAt = INDEX_NONE;
    bool Sealed(int32 Tick) const { return SealUntil > 0 && Tick < SealUntil; }
    void ClearSeal() { SealUntil = TowerDebuffs.SealFxUntil = Gear.ContractUntil = 0; }
    // A side change transfers control, not the soldier's unlocked stars or stat multipliers.
    int32 RosterSide() const { return PossessedAt >= 0 ? 1 - Side : Side; }
    // INDEX_NONE keeps the legacy camp / sandbox progression rules.
    int32 HandStars = INDEX_NONE;
    int32 Stars(const FCard& Type) const { return HandStars >= 0 ? HandStars : Type.BattleStars(RosterSide(), Form); }
    FFixed DiseaseMul = 1;
    bool Diseased(int32 Tick) const { return DiseaseUntil >= 0 && Tick < DiseaseUntil; }
    FFixed AttackMul(int32 Tick) const { return Oni.Attack * (Diseased(Tick) ? DiseaseMul : 1); }
    FFireballCast Fireball;
    FMageCast Mage;
    int32 TeleportedAt = INDEX_NONE;
    TArray<FSpellBurn> SpellBurns;
    int32 BlizzardReady = 0, BlizzardCell = INDEX_NONE;
    FMonkCast Monk;
    FAngelCast Angel;
    int32 NoHealUntil = 0; // Buff 110 is independent of 111 and survives a five-stack detonation.
    bool BlocksHeal(int32 Tick) const { return NoHealUntil > 0 && Tick < NoHealUntil; }
    FYomiFire Yomi;
    FOniMarks BeforeOniHit; // Visual snapshot only. The rules already resolved the contact.
    FOniMarks VisibleMarks(int32 Tick, int32 Ms) const
    {
        return Ms < BeforeOniHit.ContactMs ? BeforeOniHit : FOniMarks{Yomi.Active(Tick) ? Yomi.Stacks : 0, BlocksHeal(Tick)};
    }
    FOniState Oni;
    FGhostTamerState GhostTamer;
    int32 RamReady = 0, TideReady = 0, FleetRelease = INDEX_NONE, FleetTarget = INDEX_NONE;
    bool LeavingCamp = false; // Moving from the camp to the reserved first cell.
    // The final wave keeps the departure cell after an expiring camp clears Home.
    int16 SpawnCamp = INDEX_NONE;
    int32 ShieldUntil = 0;
    bool VoidBody = false;
    bool Shielded(int32 Tick) const { return ShieldUntil > 0 && Tick < ShieldUntil; }
    bool Invincible(int32 Tick) const { return OnTower() || VoidBody || Shielded(Tick); }
    // Infantry's raised shield (109) is independent of angel invincibility (116) and wards.
    int32 GuardUntil = 0, GuardReady = 0;
    bool Guarding(int32 Tick) const { return GuardUntil > 0 && Tick < GuardUntil; }
    bool CanRaiseShield(int32 Tick) const { return HP > 0 && !Guarding(Tick) && !Frost.Disabled(Tick) && !Sealed(Tick); }
    // The actual guard replaces a walking stride. A GM preview still plays one authored clip.
    bool LoopsSkill(const FSkillClip& Clip) const { return Clip.Loop || (GuardUntil > 0 && SkillSlot == FRaiseShieldRules::Slot); }
    FBomberState Bomber;
    FUnitWard Ward;
    FUnitGear Gear;
    FFixed Absorb(FFixed Raw, int32 Now)
    {
        for (auto* W : {&Gear.Guard, &Gear.Feather, &Gear.Earring, &Gear.Entry, &Ward})
            Raw = W->Absorb(Raw, Now);
        return Raw;
    }
    FFixed WardFraction(int32 Now) const
    {
        FFixed Current = 0, Total = 0;
        for (auto* W : {&Gear.Guard, &Gear.Feather, &Gear.Earring, &Gear.Entry, &Ward})
            if (W->Active(Now)) { Current += W->Amount; Total += W->Maximum; }
        return Total > 0 ? Current / Total : 0;
    }
    FAIState AI;
    bool HoldEdge = false;
    int32 HealedAt = INDEX_NONE, HealEffectAt = INDEX_NONE, HealAudioAt = INDEX_NONE; // HealAudioAt is presentation only, not hashed.
    TOptional<int32> WardEffectAt; // Presentation only. Not hashed in match digest.
    FFixed Healed = 0;
    int32 MotionMs(int32 Tick, int32 SubMs = 0) const
    {
        // The simulation already counted this frozen tick. Hold at its opening boundary.
        return (Tick + BattleTime::Countdown - Frost.PausedTicks) * BattleTime::Ms + (Frost.Disabled(Tick) ? BattleTime::Ms : SubMs);
    }
    void InterruptCharge()
    {
        Bomber.RunTicks = 0;
        if (ChargeTicks <= 0) // INDEX_NONE means the rider already spent the one charge.
            return;
        ChargeTicks = 0;
        if (SkillSlot == 5 && !ChargeFinish)
            SkillSlot = 0;
    }
    void PlaySkill(int32 InSkillSlot, int32 Tick, bool Finish = false)
    {
        if (Frost.Disabled(Tick))
            return;
        SkillSlot = InSkillSlot;
        SkillStartMs = MotionMs(Tick);
        ChargeFinish = Finish;
    }
    void RevealHealth(int32 Tick) { HealthBarUntil = Tick + 3 * BattleTime::Hz; }
    bool ShowHealth(int32 Tick) const { return HealthBarUntil != INDEX_NONE && Tick < HealthBarUntil; }
};

enum class EAttackProjectile : uint8 { None, WoodArrow, IronArrow, HolyBolt, MageOrb, GhostFire, Sonic, SoulBolt };

struct FSoulTrail
{
    int32 StartMs, Cell, Side, Slot, Receiver;
    bool Pact;
    int32 Donor = INDEX_NONE; // Last rendered pose, even after army compaction.
    int32 LifetimeMs() const { return Pact ? 1160 : 800; }
};

// One ground ring per struck hex. The skull and mist belong to each affected soldier.
struct FFearBurst
{
    static constexpr int32 LifetimeMs = 2100;
    int32 Cell, StartMs;
};

// A reaped soul outlives the shatter, even for a unit that leaves no corpse.
struct FReapedSoul
{
    static constexpr int32 LifetimeMs = 2000;
    int32 StartMs, Serial, Cell, Side, Slot;
    bool InstantDeath = false; // Snapshot of this victim's actual 3057 roll.
};

struct FSpiritLink
{
    int32 StartMs, Source, Target, From, To;
    bool Possession;
};

// One visual per completed cast, even when the locked cell has emptied.
struct FPoisonBurst
{
    static constexpr int32 LifetimeMs = 800;
    int32 Cell, StartMs;
};

struct FFleetCue
{
    int32 At, From, Cell, Slot, Side, Radius;
};

struct FTowerCue
{
    int32 StartMs, TowerId, Skill, From, To, Target = INDEX_NONE, Side = 0;
    int32 FlightMs() const;
};

// Visual only. The sale stays at the original cell even if it is immediately rebuilt or captured.
struct FTowerSale
{
    static constexpr int32 LifetimeMs = 1100;
    int32 StartMs, Cell, Side, Gold;
};

struct FImpact
{
    int32 Tick, From, To;
    FFixed Amount;
    bool Critical;
    int32 Target = INDEX_NONE;
    int32 Lane = 0;
    int32 Source = INDEX_NONE, DelayMs = 0;
    int32 Terrain = 0; // Environmental damage has a number, but no attacker or melee reaction.
    EAttackProjectile Projectile = EAttackProjectile::None;
    bool PierceShot = false;
    EUnitForm SourceForm = EUnitForm::Standard;
    EMageHit MageHit = EMageHit::None;
    bool Blizzard = false;
    bool Smite = false;
    bool Decay = false, Blast = false;
    bool Melee = false;
    bool SoulDrain = false;
    int32 SourceCard = INDEX_NONE;
    bool EnchantedBlade = false; // Snapshot at damage resolution, before the visible contact.
    bool InstantDeath = false; // 3057, 3013 and 3074 replace the damage number with a skull.
    bool Tower = false;
    bool SpearSweep = false; // One trail per Courage Spear swing, shared by all victims.
    bool HasDamageNumber() const { return Amount > 0 && !InstantDeath; }
    int32 ContactMs() const { return Tick * BattleTime::Ms + DelayMs; }
    int32 FlightMs() const
    {
        // CONFIG.combat.projectileFlightByCareer. Clip timing supplies the windup separately.
        switch (Projectile)
        {
        case EAttackProjectile::WoodArrow:
        case EAttackProjectile::IronArrow: return 200;
        case EAttackProjectile::HolyBolt: return 120;
        case EAttackProjectile::MageOrb: return 150;
        case EAttackProjectile::SoulBolt:
        case EAttackProjectile::Sonic:
        case EAttackProjectile::GhostFire: return 200;
        default: return 0;
        }
    }
    int32 LaunchMs() const { return ContactMs() - FlightMs(); }
    bool InFlight(int32 NowMs) const { return NowMs >= LaunchMs() && NowMs < ContactMs(); }
};
struct FUnitDeath
{
    static constexpr int32 DurationMs = 650, ConversionMs = 850, Limit = 24;
    int32 ContactMs;
    FSoldier Unit;
    int32 ConvertedSerial = INDEX_NONE; // Presentation only. Match the exact pair after Army compaction.
    int32 RecordedTick = INDEX_NONE;
    bool Absorbed = false; // 3071 draws the last visible pose into the gate instead of shattering it.
    int32 PendingMs(int32 NowMs) const
    {
        return FMath::Max(0, FMath::Min(NowMs, ContactMs) - RecordedTick * BattleTime::Ms);
    }
    int32 LifetimeMs() const { return ConvertedSerial == INDEX_NONE ? DurationMs : ConversionMs; }
};
struct FTerminalAttack
{
    int32 Tick;
    FSoldier Unit;
    int32 SplashCell = INDEX_NONE;
    bool Delivered = false;
};
struct FReport
{
    FFixed Damage = 0, Taken = 0;
    FFixed Window[5 * BattleTime::Hz] = {};
    void Record(int32 Tick, FFixed Amount)
    {
        Damage += Amount;
        Window[Tick % UE_ARRAY_COUNT(Window)] += Amount;
    }
    FFixed DPS() const
    {
        FFixed V = 0;
        for (FFixed X : Window)
            V += X;
        return V / 5;
    }
};

struct FBuffDisplay
{
    FString Name, Sprite, Detail;
};

struct FStrikeResult
{
    FFixed Amount;
    bool Revived = false;
};

// Immutable bytes read at game load, shared by the match and its replay checkpoints.
struct FBattleSources
{
    FString Landscape, Hand, Equipment;
    TArray<uint8> AI;
    bool Read(const FString& Folder = TEXT("B/config"));
};

enum class EReplayRules : uint8 { Current, Hand99Building56, Hand98Building55, Hand102, Hand103, Hand105, Hand106, Hand107, Hand109, Hand113, Hand114, Hand115, Hand116, Hand117Building57, Hand118, Hand119Building58, Hand120Building59, Hand121Building60, Hand122Building61, Hand123Building62, Hand124Building63, Hand126, Hand127Building65, Hand128, Hand129Building66, Hand130Building67, Hand131Building68, Hand132Building69, Hand133Building70, Hand134Building71, Hand135Building72, Hand136Building73, Hand137Building74, Hand138Building75 };

struct FBattle
{
    TSharedPtr<const FBattleSources> Sources;
    bool WithArtLoaded = false;
    EReplayRules ReplayRules = EReplayRules::Current;
    static bool MeteorPriority(EReplayRules Rules) { return Rules == EReplayRules::Current || Rules == EReplayRules::Hand138Building75; }
    static bool RevisedSkillAreas(EReplayRules Rules) { return MeteorPriority(Rules) || Rules == EReplayRules::Hand137Building74; }
    bool RevisedSkillAreas() const { return RevisedSkillAreas(ReplayRules); }
    static bool BomberContact(EReplayRules Rules) { return RevisedSkillAreas(Rules) || Rules == EReplayRules::Hand136Building73; }
    static bool FlankMovement(EReplayRules Rules) { return BomberContact(Rules) || Rules == EReplayRules::Hand135Building72; }
    bool RTS() const { return FlankMovement(ReplayRules) || ReplayRules == EReplayRules::Hand134Building71 || ReplayRules == EReplayRules::Hand133Building70 || ReplayRules == EReplayRules::Hand132Building69; }
    bool HasExecutions() const { return RTS() || ReplayRules == EReplayRules::Hand131Building68; }
    bool LegacyReplay() const { return ReplayRules == EReplayRules::Hand98Building55; }
    bool LegacyBracers() const { return ReplayRules == EReplayRules::Hand102 || ReplayRules == EReplayRules::Hand103; }
    static bool CrossCommandReservation(EReplayRules Rules) { return FlankMovement(Rules) || Rules == EReplayRules::Hand134Building71 || Rules == EReplayRules::Hand133Building70 || Rules == EReplayRules::Hand132Building69 || Rules == EReplayRules::Hand131Building68 || Rules == EReplayRules::Hand130Building67 || Rules == EReplayRules::Hand129Building66 || Rules == EReplayRules::Hand128 || Rules == EReplayRules::Hand127Building65 || Rules == EReplayRules::Hand126; }
    static bool CommandInterception(EReplayRules Rules) { return CrossCommandReservation(Rules) || Rules == EReplayRules::Hand124Building63; }
    static FDeckLimits DeckLimits(EReplayRules Rules = EReplayRules::Current)
    {
        return CommandInterception(Rules) || Rules == EReplayRules::Hand123Building62 ? DefaultDeckLimits : PreviousDeckLimits;
    }
    static bool NamedCommands(EReplayRules Rules) { return CommandInterception(Rules) ||
        Rules == EReplayRules::Hand123Building62 || Rules == EReplayRules::Hand122Building61; }
    static bool ReservedSkills(EReplayRules Rules) { return NamedCommands(Rules) || Rules == EReplayRules::Hand121Building60; }
    static bool RankedSkills(EReplayRules Rules) { return ReservedSkills(Rules) || Rules == EReplayRules::Hand120Building59; }
    bool RankedSkills() const { return RankedSkills(ReplayRules); }
    static bool ExtendedBanner(EReplayRules Rules) { return RankedSkills(Rules) || Rules == EReplayRules::Hand119Building58; }
    static bool FlexibleDeck(EReplayRules Rules) { return ExtendedBanner(Rules) || Rules == EReplayRules::Hand118; }
    bool TimedCamps() const { return RTS() || ReplayRules == EReplayRules::Hand131Building68 || ReplayRules == EReplayRules::Hand130Building67 || ReplayRules == EReplayRules::Hand129Building66 || ReplayRules == EReplayRules::Hand128 || ReplayRules == EReplayRules::Hand127Building65; }
    bool TypedSkillDamage() const { return RTS() || ReplayRules == EReplayRules::Hand131Building68 || ReplayRules == EReplayRules::Hand130Building67 || ReplayRules == EReplayRules::Hand129Building66 || ReplayRules == EReplayRules::Hand128; }
    bool LegacyMergeOverflow() const { return !RTS() && ReplayRules != EReplayRules::Hand131Building68 && ReplayRules != EReplayRules::Hand130Building67 && ReplayRules != EReplayRules::Hand129Building66; }
    bool TimedTowers() const { return FlexibleDeck(ReplayRules) || ReplayRules == EReplayRules::Hand117Building57 ||
                                     ReplayRules == EReplayRules::Hand116; }
    bool LegacyCourageBow() const { return !TimedTowers() && ReplayRules != EReplayRules::Hand115; }
    bool LegacyWorkshop() const { return LegacyCourageBow() && ReplayRules != EReplayRules::Hand114; }
    bool LegacyRuleTargets() const { return LegacyWorkshop() && ReplayRules != EReplayRules::Hand113; }
    bool LegacyContract() const { return LegacyRuleTargets() && ReplayRules != EReplayRules::Hand109; }
    bool LegacySpellDrop() const { return LegacyContract() && ReplayRules != EReplayRules::Hand107; }
    bool LegacyEquipment() const { return HandMode && LegacySpellDrop() && ReplayRules != EReplayRules::Hand106; }
    FRow Data;
    TArray<FFireballShot> Fireballs;
    TArray<FMeteorVolley> Volleys;
    TArray<FMeteorShot> Meteors;
    TArray<FTeleport> Teleports;
    struct FAuras
    {
        FFixed Arcane = 0, Dark = 0, Blood = 0, MagicAttack = 0, Defense = 0, Gravity = 0;
        FFear BellFear;
        // Buff 120 does not stack. A timed cast keeps its own duration and can be cleansed independently.
        FFear FearOn(const FSoldier& Unit, int32 Now) const
        {
            return Unit.Fear.Active(Now) ? Unit.Fear : BellFear;
        }
        FFixed AttackMultiplier() const { return (1 + Dark) * (1 + MagicAttack); }
    };
    FAuras AurasAt(const FSoldier& Unit) const;
    FAuras Auras(const FSoldier& Unit) const;
    FFixed ArcaneAura(const FSoldier& Unit) const { return Auras(Unit).Arcane; }
    FFixed BloodAura(const FSoldier& Unit) const { return Auras(Unit).Blood; }
    FFixed EffectiveAttack(const FSoldier& U, const FAuras& Bonuses, bool Charged, const FSoldier* Target = nullptr) const;
    FFixed EffectiveAttack(const FSoldier& U, bool Charged = false, const FSoldier* Target = nullptr) const
    {
        return EffectiveAttack(U, Auras(U), Charged, Target);
    }
    int32 Race(const FSoldier& U) const { return U.Raised() ? 2 : Cards[U.Card].RaceId; }
    TArray<FSoulTrail> SoulTrails;
    TArray<FFearBurst> FearBursts;
    struct FRaisedArmy { int32 Caster, Side, Card; EUnitForm Form; int32 Cell = INDEX_NONE; };
    struct FArmyBanner { FRaisedArmy Owner; int32 End; };
    struct FArmyBannerRules { int32 Radius, Seconds; };
    FArmyBannerRules ArmyBannerRules() const
    {
        return ExtendedBanner(ReplayRules) ? FArmyBannerRules{2, 10} : FArmyBannerRules{1, 8};
    }
    TArray<FArmyBanner> ArmyBanners;
    int32 SkillCooldown(const FSoldier& Unit, int32 Ticks, int32 Slot = INDEX_NONE) const;
    int32 SpendCooldown(FSoldier& Unit, int32 Slot, int32 Ticks) const
    {
        Unit.CastDuration[Slot] = SkillCooldown(Unit, Ticks, Slot);
        return Tick + Unit.CastDuration[Slot];
    }
    int32 ApplySpellDrop(FSoldier& Unit) const;
    int32 StartCooldown(FSoldier& Unit, int32 Slot, int32 Ticks) const
    {
        // Only committed casts trigger the earring. Reductions apply to the skill, never to the seal.
        const int32 ReadyTick = SpendCooldown(Unit, Slot, Ticks);
        return ReadyTick + ApplySpellDrop(Unit);
    }
    TArray<FBlizzard> Blizzards;
    TArray<FGhostDomain> GhostDomains;
    TArray<FGhostAbsorb> GhostAbsorbs;
    TArray<FHaloField> HolyFields;
    TArray<FReviveLight> Revivals;
    TArray<FFallenUnit> Fallen;
    FFixed MaxHP(const FSoldier& U) const
    {
        if (U.OnTower()) return Tiles[U.Cell].MaxHP;
        const FFixed Base = Cards[U.Card].Spec(U.Form).MaxHP(U.Stars(Cards[U.Card])) * HealthScale(U.Side, Race(U)) *
                            GhostTamerHealthMul(U);
        return FMath::Max(FFixed(1), Base * U.TowerDebuffs.AgeScale(Tick, U.TowerDebuffs.AgeMul));
    }
    FFixed EquippedArmor(const FUnitSpec& Body, int32 Side, int32 Stars) const
    {
        const FFixed Base = Body.Armor(Stars);
        if (!HandMode || (Side != 0 && Side != 1)) return Base;
        const auto& Kit = Loadouts[Side];
        const int32 Slot = Kit.SlotOf(int32(Equipment::EEffect::HeavyArmor));
        const int32 Bonus = Slot > 0 ? HandConfig.HeavyArmorByRank[Kit.RankAt(Slot) - 1] : Hands[Side].LegacyArmyDefense;
        return Base + Bonus + (Body.Oni.Enabled() ? Passive(Side, Equipment::EEffect::YomiArmor, 1) : 0);
    }
    FFixed Armor(const FSoldier& U) const
    {
        if (U.OnTower()) return HandConfig.GuardDefense;
        if (U.Oni.Clone())
            return 0;
        const auto& Card = Cards[U.Card];
        const auto& Body = Card.Spec(U.Form);
        const FFixed Base = EquippedArmor(Body, U.Side, U.Stars(Card)) + (U.Petrified(Tick) ? Body.Gargoyle.Armor : 0);
        const FFixed Value = Base * (1 + TowerAuras(U).Defense);
        return U.Curse.Active(Tick) ? Value * (1 - U.Curse.DefenseDown) : Value;
    }
    bool HasLivingKing(int32 Caster) const;
    TArray<FSpiritLink> SpiritLinks;
    TArray<FReapedSoul> ReapedSouls;
    TArray<FPoisonBurst> PoisonBursts;
    FFixed AttackRange(const FSoldier& U) const
    {
        const auto& C = Cards[U.Card];
        return C.Spec(U.Form).AttackRange(U.Stars(C)) + U.TowerBonus;
    }
    EDamageKind AttackKind(const FSoldier& U) const;
    bool CanAttack(const FSoldier& U, const FSoldier& Target) const;
    bool CanBasicAttack(const FSoldier& U, const FSoldier& Target) const
    {
        return CanAttack(U, Target) &&
            (RuleEffects.IsEmpty() || Cards[U.Card].Spec(U.Form).Bomber.Enabled() || !RankProtected(U, Target));
    }
    TArray<FImpact> Impacts;
    TArray<FTowerCue> TowerCues;
    TArray<FFleetCue> FleetCues;
    const FGhostFleetRules& ShipRules(const FTile& T) const { return *Cards[T.TowerState.Ship.Card].Fleet; }
    bool ShipAura(const FTile& T) const;
    bool ShipRevives(const FTile& T) const;
    bool Gunship(const FTile& T) const;
    int32 ShipRayEnd(int32 From, int32 Direction) const;
    FFixed ShipBonus(const FSoldier& Ally, const FSoldier& Target) const;
    TArray<FTowerSale> TowerSales;
    TArray<FMortarFire> MortarFires;
    TArray<FUnitDeath> Deaths;
    TArray<FTerminalAttack> TerminalAttacks;
    TArray<FReport> Reports[CombatSides]; // Neutral damage is never credited to either player.
    bool Horizontal = false;
    int32 MapId = INDEX_NONE;
    int32 Population(int32 Side) const;
    bool MovementLocked(const FSoldier& Unit) const;
    FFixed MoveRate(const FSoldier& Unit) const;
    FFixed HornMove = 1, HornAttack = 1, FrostMove = 1;
    FFixed HornAttackRate(int32 Side) const
    {
        if (Tick < 0 || Tick >= HasteEnd(Side)) return 1;
        return HandMode ? 1 + ActiveParam(Side, Equipment::EEffect::Haste, 1) / 100 : HornAttack;
    }
    FFixed AttackRate(const FSoldier& Unit) const
    {
        return HornAttackRate(Unit.Side) *
               (Unit.Gear.MuramasaUntil > 0 && Tick < Unit.Gear.MuramasaUntil ?
                    1 + ActiveParam(Unit.Side, Equipment::EEffect::Muramasa, 0) / 100 : 1) *
               (Unit.RallyEnd > Tick && Tick >= 0 ? 1 + FFixed::Percent(Unit.RallyPercent) : 1) *
               (Unit.Frost.Chilled(Tick) ? Unit.Frost.ChillAttack : 1) * Unit.TowerDebuffs.Slow(Tick) *
               Unit.TowerDebuffs.AgeScale(Tick, Unit.TowerDebuffs.AgeAttackMul) *
               GhostTamerAttackSpeedMul(Unit) * (1 - GhostDomainDebuff(Unit).SlowFraction);
    }
    FFixed CritChance(const FSoldier& U) const;
    FFixed GhostTamerHealthMul(const FSoldier& U) const;
    FFixed GhostTamerAttackMul(const FSoldier& U) const;
    FFixed GhostTamerAttackSpeedMul(const FSoldier& U) const;
    int32 GhostDomainRadius(const FSoldier& U) const;
    bool InGhostDomainOf(int32 CasterSerial, int32 Cell) const;
    FGhostDomainEffect GhostDomainDebuff(const FSoldier& U) const;
    FGhostTamerSummary GhostTamerSummary(const FSoldier& U) const;
    bool GhostTamerBlinkTarget(const FSoldier& U, const FSoldier& T) const;
    void Heal(FSoldier& Target, FFixed Amount, bool ShowEffect = true, bool PlaySound = true);
    const FSoldier* Soldier(int32 Serial) const;
    int32 MapFor(bool Mobile) const;
    int32 NextMap(int32 Current) const;
    TArray<FRow> Maps, Towers, Skills, Mines;
    TArray<FTowerStats> TowerStats;
    ETowerPhase LaserPhase(int32 Cell) const;
    int32 LaserRemaining(int32 Cell) const;
    int32 LaserDuration(int32 Cell) const;
    float LaserProgress(int32 Cell, float SubTick = 0.f) const;
    int32 LaserEndCell(int32 Cell) const;
    bool LaserCovers(int32 Source, int32 Cell) const;
    int32 TowerAuraRadius(const FTile& Tile) const;
    FAuras TowerAuras(const FSoldier& Unit) const;
    TMap<int32, FRow> Terrain;
    TMap<int32, FBuffDisplay> Buffs;
    using FBuffIcons = TArray<const FBuffDisplay*, TInlineAllocator<4>>;
    FBuffIcons BuffIcons(const FSoldier& Unit, int32 AtMs = MAX_int32) const;
    TMap<int32, FRow> Properties;
    FCardAbility Flight, MagicAttackTip, SiegeAttackTip;
    TArray<FCard> Cards;
    // Combat-only entries are appended on first summon or camp merge and never part of a profile.
    TArray<FCard> NeutralUnits;
    int32 PlayerCardCount = 0;
    bool IsPlayerCard(int32 I) const { return I >= 0 && I < PlayerCardCount; }
    int32 DeployCount() const { return PlayerCardCount + NeutralUnits.Num(); }
    const FCard& DeployUnit(int32 I) const { return IsPlayerCard(I) ? Cards[I] : NeutralUnits[I - PlayerCardCount]; }
    void ClearNeutralUnits();
    void DefaultDeck(int32 Side);
    void CompleteDeck(TArray<int32>& List, int32 PreferredFaction = INDEX_NONE) const;
    TArray<int32> Deck[2], Prices, Weights;
    FAICatalog AI;
    TMap<int32, FAIProgram> Programs[2]; // Keyed by career id, shared by the two forms.
    TArray<FString> Commands[2]; // Stable deck and rule order, shared by the HUD and recorded input indices.
    TSet<FString> ActiveCommands[2];
    bool ToggleCommand(int32 Side, int32 Index);
    TMap<int32, FAIRef> TowerTargets[2]; // One optional target per tower.xlsx kind, shared by all upgrades.
    bool ValidTowerTargets(const TMap<int32, FAIRef>& Targets) const;
    const FAIProgram& ProgramFor(int32 Side, int32 Card) const;
    int32 EngageCell(const FSoldier& U) const;
    static constexpr int32 GridScale = int32(FFixed::Scale), Subdivisions = 10;
    FFixed TargetRadius = .5;
    FIntPoint CenterXY(int32 Cell) const { return {Cell % Cols * GridScale, Cell / Cols * GridScale}; }
    FIntPoint FeetXY(const FSoldier& U) const { return U.Cell == U.FeetCell ? U.Feet : CenterXY(U.Cell); }
    int32 BodyRadius(const FSoldier& U) const { return int32(Cards[U.Card].Spec(U.Form).CollisionRadius.Raw()); }
    FFixed ToCell(const FSoldier& U, int32 Cell) const;
    TArray<int32> InTarget(int32 Cell, FFixed Radius = 0) const;
    // Old replays have no skillRadii. Retain the original per-spell defaults.
    FFixed SkillRadius(const TCHAR* Skill, FFixed Fallback = 1) const;
    TArray<int32> SkillTargets(int32 Center, const TCHAR* Skill) const;
    bool CellInCircle(int32 Cell, int32 Center, FFixed Radius) const;
    void VisitCircleCells(int32 Center, FFixed Radius, TFunctionRef<void(int32)> Visit) const;
    void VisitSkillCells(int32 Center, int32 Radius, TFunctionRef<void(int32)> Visit) const;
    bool InArea(const FSoldier& U, int32 Cell, FFixed Radius = 0) const;
    bool SiteClear(int32 Cell) const;
    bool FreeFoot(FIntPoint Point, int32 Radius, bool Air, int32 Ignore, bool CheckArmy = true) const;
    bool FindFoot(int32 Cell, const FUnitSpec& Spec, FIntPoint& Result, int32 Ignore = -1, bool Spread = false) const;
    void ResetFoot(FSoldier& U);
    bool HasMeleeOpening(const FSoldier& U, const FSoldier& Enemy) const;
    EAIOutcome WalkTo(FSoldier& U, const FAIOrder& Order, int32 Goal);
    FBattlePosition UnitPosition(const FSoldier& U) const;
    FFixed Reach(const FSoldier& U, const FSoldier& Target) const;
    TArray<TArray<int32>> Draw;
    TArray<FTile> Tiles;
    TArray<FSoldier> Army;
    FRandomStream Random;
    int32 Cols = 0, Rows = 0, Castle[2] = {}, Gold[2] = {}, Kills[2] = {};
    int32 Tick = -BattleTime::Countdown, Winner = -2, Uses[3] = {}, Ready[3] = {};
    int32 Haste = 0, Slow = 0;
    bool Auto = false, GMUsed = false;
    bool RedAuto = true;
    int32 RedHaste = 0, BlueSlow = 0, RedUses[3] = {}, RedReady[3] = {};
    int32 HasteEnd(int32 Side) const { return Side == NeutralSide ? 0 : Side ? RedHaste : Haste; }
    int32 SlowEnd(int32 Side) const { return Side == NeutralSide ? 0 : Side ? Slow : BlueSlow; }
    bool Automatic(int32 Side) const { return Side ? RedAuto : Auto; }
    uint32 ConfigHash = 0;
    uint32 StateHash() const;
    static uint32 RulesHash(const FRow& Root, uint32 AIHash);

    bool Load(bool WithArt = true);
    bool LoadSources(TSharedPtr<const FBattleSources> InSources, bool WithArt, bool Archive = false);
    FString DeckError(const TArray<int32>& List, EReplayRules Rules = EReplayRules::Current) const;
    bool ValidDeck(const TArray<int32>& List, EReplayRules Rules = EReplayRules::Current) const
    {
        return DeckError(List, Rules).IsEmpty();
    }
    FBuildOdds BuildOdds(int32 Side, int32 Marker) const;
    FHandConfig HandConfig;
    uint32 MatchHash(bool WithHand) const { return WithHand ? HashCombineFast(ConfigHash, HandConfig.Hash) : ConfigHash; }
    bool HandMode = false;
    ECastleRace CastleRaces[2] = {ECastleRace::Human, ECastleRace::Human};
    Equipment::FLoadout Loadouts[2];
    Equipment::FCardText EquipmentText[Equipment::CardCount];
    TMap<int32, Equipment::FSet> EquipmentBuffs;
    bool LoadEquipmentText(const TArray<FRow>& UnitRows);
    void BrotherhoodLoss(const FSoldier& Unit);
    bool HasSet(int32 Side, int32 Set) const
    {
        const auto* Bonus = EquipmentBuffs.Find(Set);
        return HandMode && Side >= 0 && Side < 2 && Bonus && Bonus->Complete(Loadouts[Side]);
    }
    FFixed ActiveParam(int32 Side, Equipment::EEffect Effect, int32 Param) const
    {
        return HandConfig.EquipmentRules[int32(Effect)].At(Param, Loadouts[Side].RankAt(0));
    }
    FFixed Passive(int32 Side, Equipment::EEffect Effect, int32 Param = 0) const
    {
        if (!HandMode || Side < 0 || Side >= 2) return 0;
        const int32 Rank = Loadouts[Side].PassiveRank(Effect);
        return Rank ? HandConfig.EquipmentRules[int32(Effect)].At(Param, Rank) : 0;
    }
    FFixed HealthScale(int32 Side, int32 Race) const
    {
        using E = Equipment::EEffect;
        return 1 + (Passive(Side, E::Breastplate) + (Race == 2 ? Passive(Side, E::Crown) : 0)) / 100;
    }
    FFixed PowerScale(int32 Side, int32 Race, bool Oni = false) const
    {
        using E = Equipment::EEffect;
        const FFixed Bracers = Oni && !LegacyBracers() ? Passive(Side, E::YomiBracers) : 0;
        return 1 + (Passive(Side, E::Blade) + (Race == 2 ? Passive(Side, E::Ring) : 0) + Bracers) / 100;
    }
    FFixed EquipmentDamage(FFixed Power, int32 Side, int32 Card) const
    {
        if (Cards[Card].Id == 1003 && !LegacyCourageBow())
            Power *= 1 + Passive(Side, Equipment::EEffect::CourageBow) / 100;
        return Power;
    }
    FFixed EquipmentMove(int32 Side, int32 Race, FFixed Speed) const
    {
        return (1 + Passive(Side, Equipment::EEffect::Boots) / 100) *
               (Race == 2 && Speed > 0 ? 1 + Passive(Side, Equipment::EEffect::Cloak) / Speed : 1);
    }
    void DrawTroop(int32 Side);
    FString CastDeathBook(int32 Side, int32 Cell);
    int32 ZombieStars(int32 Side, int32 Card) const;
    int32 DrawInterval(int32 Side) const
    {
        constexpr auto Reinforcement = Equipment::EEffect::Draw;
        const int32 Rank = Loadouts[Side].PassiveRank(Reinforcement);
        const int32 Opening = HandConfig.Interval + (Rank ? 0 : HandConfig.DrawBonus);
        const int32 Extra = BattleTime::FromSeconds(HandConfig.EquipmentRules[int32(Reinforcement)].Bonus(1, Rank));
        return FMath::Max(1, Opening - Extra - HandConfig.DrawReduction(Tick));
    }
    FBattleHand Hands[2];
    int32 FortuneTicks(int32 Side) const;
    TArray<FHandZone> HandZones;
    TArray<FHandRuleEffect> RuleEffects;
    TArray<FScaleTrial> ScaleTrials;
    int32 FieldLevel(const FSoldier& U) const
    {
        return U.Form == EUnitForm::Advanced ? HandRules::Breakthrough : U.Stars(Cards[U.Card]);
    }
    using FTerrainCells = TArray<int32, TInlineAllocator<7>>;
    FTerrainCells TerrainTargets(int32 Center, int32 Ground) const;
    bool CanRuleCell(int32 Side, const FSpecialCard& Rule, int32 Cell, int32 Other = INDEX_NONE) const;
    bool DropLocked(int32 Cell, int32 At) const;
    bool RankProtected(const FSoldier& U, const FSoldier& Target) const;
    TArray<FFallenUnit> RecentLosses[2];
    bool CanMoveSite(int32 Side, int32 From, int32 To) const;
    bool CanSummonNeutral(int32 Side, const FSpecialCard& Rule, int32 Cell) const;
    bool CanAimUnit(int32 Side, ESpecialEffect Effect, const FSoldier& U) const;
    FString AimSpecial(int32 Side, int32 Token, int32 Target, int32 Other = INDEX_NONE, int32 CommandTick = INDEX_NONE);
    FString DiscardSpecial(int32 Side, int32 Token);
    int32 CreditGold(int32 Side, int32 Amount);
    TArray<int32> SpecialPool; // Shared by both sides, selected once from the match seed.
    int32 SnowStart = INDEX_NONE, SnowEnd = INDEX_NONE; // Visual only, actual freeze lives on each soldier.
    int32 SpecialWeight() const;
    int32 SpecialAtRoll(int32 Roll) const;
    TArray<FHandCard> ChestOptions(int32 Side, int32 Token) const;
    FString ChooseChest(int32 Side, int32 Token, int32 Choice, int32 CommandTick = INDEX_NONE);
    int32 BuiltMines(int32 Side) const;
    int32 MineRoom(int32 Side) const;
    void RefreshBuildQuotas(int32 Side);
    int32 MineUpgradePrice() const
    {
        return HandMode ? HandConfig.MineUpgradeCost : Mines[1]->GetIntegerField(TEXT("price"));
    }
    FString Recruit(int32 Side);
    FHandOdds HandOdds(int32 Side) const;
    TArray<FTowerRoute> TowerRoutes;
    FTowerLoadout TowerSets[2];
    bool LoadTowerRoutes();
    int32 TowerRoot(int32 Kind) const;
    // BuiltTick is also the building identity. Relocation preserves it and replay hashes include it.
    int32 TowerBuildDuration(const FTile& T) const
    {
        if (T.Site != ESite::Tower || !HandMode || !TimedTowers() || T.TowerState.GMPlaced ||
            T.Garrisoned() || T.BuiltTick < 0) return 0;
        return TowerStats.IsValidIndex(T.Tower) && TowerStats[T.Tower].Portal()
            ? TowerStats[T.Tower].Trait.Ticks(0) : HandConfig.TowerBuildTicks;
    }
    bool TowerBuilding(const FTile& T) const
    {
        const int32 Duration = TowerBuildDuration(T);
        return Duration > 0 && Tick - T.BuiltTick < Duration;
    }
    float TowerBuildProgress(const FTile& T, float Fraction) const
    {
        const int32 Duration = TowerBuildDuration(T);
        return Duration ? FMath::Clamp((Tick - T.BuiltTick + Fraction * BattleTime::Hz) / Duration, 0.f, 1.f) : 1.f;
    }
    int32 CampBuildDuration(const FTile& T) const
    {
        return T.TemporaryCamp() && !T.CastleCamp() && HandMode && TimedCamps() &&
               T.BuiltTick >= 0 ? HandConfig.CampBuildTicks : 0;
    }
    bool CampBuilding(const FTile& T) const
    {
        const int32 Duration = CampBuildDuration(T);
        return Duration > 0 && Tick - T.BuiltTick < Duration;
    }
    int32 CampStart(const FTile& T) const
    {
        return T.BuiltTick + CampBuildDuration(T);
    }
    int32 CampEnd(const FTile& T, const FUnitSpec& Spec) const
    {
        return FMath::Max(CampStart(T) + Spec.CampDuration, T.CampRefreshedUntil);
    }
    int32 SiteBuildDuration(const FTile& T) const
    {
        return T.Site == ESite::Tower ? TowerBuildDuration(T) : CampBuildDuration(T);
    }
    bool SiteBuilding(const FTile& T) const
    {
        const int32 Duration = SiteBuildDuration(T);
        return Duration > 0 && Tick - T.BuiltTick < Duration;
    }
    float SiteBuildProgress(const FTile& T, float Fraction) const
    {
        const int32 Duration = SiteBuildDuration(T);
        return Duration ? FMath::Clamp((Tick - T.BuiltTick + Fraction * BattleTime::Hz) / Duration, 0.f, 1.f) : 1.f;
    }
    FTowerStatus TowerStatus(int32 Side, int32 Kind = 0) const;
    FString TowerLimitMessage(int32 Side, int32 Kind) const;
    // Replays validate structure only. New and edited loadouts also validate the chosen castle.
    bool ValidTowers(const FTowerLoadout& Set, TOptional<ECastleRace> Race = {}) const;
    bool TowerAllowed(int32 Kind, ECastleRace Race) const;
    int32 RemoveForeignTowers(FTowerLoadout& Set, ECastleRace Race) const;
    int32 HandCost(int32 Side, int32 Token) const;
    int32 MineBuildPrice(int32 Side, int32 Built) const
    {
        return CastleTraits::BuildPrice(CastleRaces[Side], HandConfig.MineCost(Built), LegacyWorkshop());
    }
    int32 CastleCampCell(int32 Side) const;
    bool IsBuildingKit(const FHandCard& C) const
    {
        return C.IsSpecial() && HandConfig.Specials[C.Special].BuildingKit();
    }
    bool IsArrowTower(const FHandCard& C) const
    {
        return C.IsBuilding() && HandConfig.Specials[C.Special].Effect == ESpecialEffect::ArrowTower;
    }
    const FSoldier* TowerGuard(const FTile& T) const
    {
        return T.Garrisoned() ? Soldier(T.TowerState.GuardSerial) : nullptr;
    }
    bool CanTargetTroop(const FSpecialCard& Rule, const FHandCard& Troop) const;
    bool CanMakeBuilding(const FHandCard& A, const FHandCard& B) const;
    bool IsPortal(int32 Side, int32 Cell) const;
    int32 PortalSlots(int32 Side, int32 Cell) const;
    int32 TowerByToken(int32 Side, int32 Token) const;
    bool BeaconTarget(int32 Side, int32 Gate, int32 From, int32 To, int32 At) const;
    FString BeaconMove(int32 Side, int32 GateToken, int32 TowerToken, int32 To, int32 At);
    FString PortalBatch(int32 Side, int32 GateToken, int32 Mask, int32 NextToken, int32 At);
    bool CanDrop(int32 Side, int32 Token, int32 Cell, int32 CommandTick = INDEX_NONE) const;
    bool RollMirror(int32 Side);
    FString PlayCard(int32 Side, int32 Token, int32 Cell, int32 CommandTick = INDEX_NONE);
    FString MergeCards(int32 Side, int32 From, int32 To);
    FString UseSpecial(int32 Side, int32 Token, int32 TargetToken = 0, int32 CommandTick = INDEX_NONE);
    void Start(int32 Map, int32 Seed, bool UseHand = false, EReplayRules Rules = EReplayRules::Current);
    void Step();
    int32 Distance(int32 A, int32 B) const;
    int32 Area(int32 Side) const;
    FString Build(int32 Side, int32 Cell, int32 Tower = 0);
    FString GMSpawn(int32 Side, int32 Cell, int32 Card, bool Advanced);
    FString GMSpawnDeck();
    FString GMAddHandCard(const FHandCard& Choice);
    FString GMBuild(int32 Side, int32 Cell, ESite Site, int32 Option = 0);
    FString GMUpgradeCamp(int32 Cell);
    FCampUpgrade CampUpgrade(const FTile& T) const;
    FString Upgrade(int32 Side, int32 Cell, int32 Branch = 0);
    int32 TowerRefund(int32 Side, int32 Cell) const;
    FString SellTower(int32 Side, int32 Cell, int32 SaleToken);
    FString Cast(int32 Index, int32 Side = 0, int32 Cell = INDEX_NONE);
    int32 NextTower(int32 Tower, int32 Branch) const;
    void Capture(int32 Cell, int32 Side);
    void IndexArmy();

  private:
    int32 NextSerial = 0;
    int32 NextTowerToken = 1;
    int32 Roll(TConstArrayView<int32> Odds);
    bool RollSkill(int32 SourceSide, FFixed Chance);
    void Expand(int32 Cell);
    void CreateSite(int32 Side, int32 Cell, ESite Site, int32 Option, bool GM, int32 GuardSerial = INDEX_NONE);
    void CreateTemporaryCamp(int32 Side, int32 Cell, int32 Card, int32 Level, int32 Rule);
    void TickCastle(int32 Side);
    bool CanSpawn(int32 Side, int32 Cell, int32 Card) const;
    void RegisterNeutralUnits();
    void Place(int32 Side, int32 Cell, int32 Card, int32 Home, EUnitForm Form, int32 HandStars = INDEX_NONE);
    void RefillHand(int32 Side);
    int32 RollTroop(int32 Side);
    int32 GrantReward(int32 Side, FHandCard Item, int32 Preferred = INDEX_NONE, bool QueueOverflow = false);
    int32 SpecialPlays(int32 Side, bool CanMirror = true);
    int32 PickBombardCell(int32 Side);
    void TickHandEffects();
    void UpdateFlags(int32 Cell, int32 Side);
    void ResolveFlags();
    void TickRuleCards();
    TPair<const FSoldier*, const FSoldier*> JudgmentExtremes(int32 Cell, const FJudgmentRules& Rules,
                                                           const FScaleTrial* Trial = nullptr) const;
    void ResolveJudgments();
    struct FLinkCandidates
    {
        TArray<int32, TInlineAllocator<FTile::CapacityPerTeam>> Indices[2];
        bool Valid() const { return !Indices[0].IsEmpty() && !Indices[1].IsEmpty(); }
    };
    bool LinkEligible(const FSoldier& U) const;
    bool CanLinkLegacy(const FSoldier& U, int32 Other = INDEX_NONE) const;
    FLinkCandidates LinkCandidates(int32 Cell) const;
    void CheckLinks();
    void BreakLink(const FSoldier& Unit, int32 DeathMs = INDEX_NONE);
    void CollectPact(int32 Side, int32 Index, int32 At);
    void TransferFormation(int32 From, int32 To);
    bool AutoRuleCard(int32 Side, const FHandCard& Card, bool Full);
    bool AttackDecoy(FSoldier& U);
    bool AutoTactic(int32 Side, const FHandCard& C);
    bool ResolveDrop(int32 Side, int32 Token, int32 Cell, int32 At, int32& Gate, int32& Landing) const;
    bool PortalLanding(int32 Gate, int32 Cell, const FHandCard& Card, int32 At) const;
    void SpendPortal(int32 Gate, int32 Count);
    void DeployHandTroop(int32 Side, const FHandCard& Card, int32 Cell, int32 At);
    void MoveSite(int32 From, int32 To);
    void PushEnemies(int32 Side, int32 Center);
    bool TeleportHome(int32 Side, int32 Center, bool White, int32 Start);
    void RememberLoss(const FSoldier& U);
    int32 ReturnFallen(int32 Side, const FSpecialCard& Rule, int32 Start, bool Preview);
    FString ApplyTactic(int32 Side, int32 Source, int32 Target, int32 Other, int32 Start);
    FFixed DamageBuilding(FTile& Tile, FFixed Power, EDamageKind Kind);
    void SkillBuildings(const FSoldier& U, FAIAbility& Spell) const;
    void StrikeSkillBuilding(const FMageSource& Owner, int32 Slot, int32 Cell, FFixed Power,
                             EDamageKind Kind, EMageHit Hit = EMageHit::None);
    void PlayComputerHand(int32 Side);
    void Computer(int32 Side);
    FAITarget PickTowerTarget(int32 Cell, TConstArrayView<int32> HostileTowers, int32 Range, bool Physical, bool GroundOnly);
    void TickBuildings();
    bool TryCaptainCast(FSoldier& U, const FAIOrder& Order);
    void ReleaseFleet(FSoldier& U);
    void RefreshShip(FTile& T);
    void TickShip(int32 Cell);
    bool ClaimSoul(const FSoldier& Dead);
    void FireShipLaser(int32 Cell);
    void GatherTowerSouls(const FSoldier& FallenUnit);
    friend struct FTowerCombat;
    void Spawn(int32 Home, bool Bonus = false);
    int32 SpawnCell(int32 Home) const;
    friend struct FUnitBrain;
#if WITH_DEV_AUTOMATION_TESTS
    friend class FZEquipmentCombatTest;
    friend class FZHeroEquipmentTest;
#endif
    FRandomStream UnitRandom;
    TArray<int32> Queue, Depth, LoadCost, FirstStep;
    int32 Route(const FSoldier& Unit, int32 Destination, FFixed Range, bool AllowPartial);
    EAIOutcome AdvanceLeg(FSoldier& Unit, const FAIOrder& Order);
    EAIOutcome Execute(FSoldier& Unit, const FAIOrder& Order, bool NewDecision);
    void SyncTerrain(FSoldier& Unit, bool Entered = true);
    void TouchMortarFire(FSoldier& Unit, bool Entered);
    bool BlinkTarget(const FSoldier& U, const FSoldier& T) const;
    void Relocate(FSoldier& U, int32 Dest);
    FIntPoint CloneCells(const FSoldier& U) const;
    FIntPoint PendingClones{INDEX_NONE, INDEX_NONE}; // Consumed immediately after the caster's AI returns.
    void SpawnClones(int32 Parent);
    using FOniTargets = TArray<int32, TInlineAllocator<10>>;
    FOniTargets MaskTargets(const FSoldier& U) const;
    bool TryOniCast(FSoldier& U, const FAIOrder& Order);
    void OniHit(FSoldier& U, int32 Target, FStrikeResult Hit, FFixed Attack, bool Awakening = false);
    void TickYomi(FSoldier& U);
    void AbsorbGhostCorpses();
    void ResolveGhostExecutions();
    void GatherUndeadSouls(const FFallenUnit& Dead);
    void GrantGhostSoul(FSoldier& Receiver, const FFallenUnit& Dead);
    void TickGhostTamer(FSoldier& U);
    bool TryGhostTamerCast(FSoldier& U, const FAIOrder& Order);
    bool TrySwarm(FSoldier& U);
    void ResolveSwarms();
    bool TryImmortal(FSoldier& U, int32 ContactMs);
    void TickTerrainDamage(FSoldier& Unit);
    void ApplyPlagueAuras();
    void ZombieHit(const FSoldier& Source, FSoldier& Target);
    void TickZombieEffects(FSoldier& Unit);
    bool CanLand(const FSoldier& U) const;
    bool SealTarget(const FSoldier& U, const FSoldier& Target) const;
    bool TrySeal(FSoldier& U, const FAIOrder& Order);
    bool BlockedByContract(FSoldier& U, int32 Slot, int32 Cooldown, int32& ReadyTick);
    void ReleaseSoulReservations(int32 Serial);
    bool PossessionTarget(const FSoldier& Ghost, const FSoldier& Target) const;
    void Possess(const FSoldier& FallenGhost, const FAITarget& Request = {});
    int32 ConversionCell(const FSoldier& Unit) const;
    void TickBomberDecay(FSoldier& Unit);
    bool RequiresBuildingContact(const FSoldier& U) const
    {
        return ReplayRules == EReplayRules::Current && !U.OnTower() && Cards[U.Card].Spec(U.Form).Bomber.Enabled();
    }
    bool TouchesBuilding(const FSoldier& U, int32 Cell) const;
    bool BlastBuilding(const FSoldier& U, int32 Cell) const;
    int32 BlastTarget(const FSoldier& Unit) const;
    bool StartBlast(FSoldier& Unit, const FAIOrder& Order);
    void ResolveBlasts();
    void Detonate(const FSoldier& Unit, FFixed Attack, bool Delivered = false);
    void Fight(FSoldier& Unit);
    FRandomStream MeteorRandom;
    bool MeteorPriority() const { return MeteorPriority(ReplayRules); }
    bool PreferMeteorTargets(const FSoldier& U, FAIAbility& Spell) const;
    void MageTargets(const FSoldier& U, FAIAbility& Spell) const;
    bool TryMageCast(FSoldier& Unit, const FAIOrder& Order);
    void AddMageMark(FSoldier& Unit);
    int32 TeleportLanding(const FSoldier& Mage, const FSoldier& Ally) const;
    bool ReleaseTeleport(const FSoldier& Mage);
    void ResolveMageCasts();
    bool TryFireball(FSoldier& Unit, int32 TargetCell);
    void ResolveFireballs();
    void TickSpellBurns(FSoldier& Unit);
    bool TryBlizzard(FSoldier& Unit, int32 TargetCell);
    void TickBlizzards();
    int32 AngelCooldown(const FSoldier& U, const FAngelSpell& Spell) const;
    void AngelTargets(const FSoldier& U, const FAngelSpell& Spell, FAIAbility& Out) const;
    bool TryAngelCast(FSoldier& U, const FAIOrder& Order);
    TArray<int32> PendingRevives;
    void ResolveAngels();
    void ReleaseAngelCast(FSoldier& U);
    void ReviveAllies(int32 Serial);
    void OnRevived(FSoldier& U);
    struct FSummon { int32 Caster, Side, Cell, Slot; };
    TArray<FSummon> PendingSummons;
    int32 SummonCell(int32 Side, int32 Cell) const;
    int32 NecromancerAutoSlot(const FSoldier& U, const FAIOrder& Order, int32& Cell) const;
    void RaiseTargets(const FSoldier& U, FAIAbility& Options) const;
    bool TryNecromancerCast(FSoldier& U, const FAIOrder& Order);
    void ReleasePoisonBlast(const FSoldier& U, int32 Center);
    void TickSpellPoison(FSoldier& U);
    void ResolveNecromancers();
    void SpawnSummons();
    TArray<FRaisedArmy> PendingArmies;
    bool RaiseSoldier(const FRaisedArmy& Cast, const FFallenUnit& F, FFixed Life);
    int32 RaiseCell(int32 Side, const FFallenUnit& F) const;
    void KnightTargets(const FSoldier& U, FAIAbility& Options) const;
    bool TryKnightCast(FSoldier& U, const FAIOrder& Order);
    void ReleaseKnightCast(FSoldier& U);
    void ResolveKnights();
    void GatherSouls(const FSoldier& FallenUnit);
    void SpawnArmies();
    void ExpireSummons();
    void TickHolyFields();
    bool TryMonkCast(FSoldier& Unit, const FAIOrder& Order);
    bool MonkTarget(const FSoldier& Caster, const FSoldier& Target, const FMonkSpell& Spell, bool CheckRange = true) const;
    void ReleaseMonkCast(FSoldier& Unit);
    void Impact(FImpact Event, const FSoldier* Attacker);
    void RecordDeath(FSoldier& Unit, int32 ContactMs, bool Absorbed = false);
    FStrikeResult Strike(int32 Target, FFixed Power, FFixed DefenseScale = 1, const FSoldier* Attacker = nullptr,
                bool Critical = false, int32 Source = -1, bool Smite = false,
                const FMageSource* Spell = nullptr, EMageHit Hit = EMageHit::None,
                EDamageKind Kind = EDamageKind::NonPhysical, int32 DelayMs = 0, int32 TowerSkill = INDEX_NONE);
};
} // namespace ZGame
