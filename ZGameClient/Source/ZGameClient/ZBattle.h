#pragma once

#include "CoreMinimal.h"
#include "ZUnitAI.h"
#include "ZBattleTime.h"
#include "Dom/JsonObject.h"

namespace ZGame
{
using FRow = TSharedPtr<FJsonObject>;
inline constexpr int32 SunkenPassId = 103;
inline constexpr int32 LegendaryRank = 4;
inline constexpr int32 MaxLegendaries = 2;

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

struct FCardLink
{
    bool Buff;
    FString Title, Body;
    TArray<FCardLink> Children;
    TArray<FCardSpan> BodySpans;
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
    TArray<FVector> Hooves; // X, Y from the foot anchor, and contact width in portrait pixels.
    float Overhang = 0;
    void UsePortrait(const FRow& Catalog);
    bool HDIdle = false;
    FVector2D IdleSize;
    float FootX, FootWidth;
    TArray<FVector2D> IdleOffsets;
    TArray<int32> Ends;
    bool Load(const FRow& Row);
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
    float Range = 0, Damage = 0, Burn = 0;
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
    float Aura = 0, PerMark = 0, Range = 0, Damage = 0;
    bool Load(const FRow& Stats, bool Advanced);
};

struct FMonkSpell
{
    static constexpr int32 Ward = 4, Heal = 5, Smite = 6;
    int32 Slot = 0, Cooldown = 0, Duration = 0, Count = 1;
    float Range = 0, Amount = 0;
    bool Active = false, Self = false, Cleanse = false;
};

struct FMonkRules
{
    float HPMul = 1, DefenseMul = 1;
    int32 ReleaseTicks = 0, CastTicks = 0;
    TArray<FMonkSpell> Spells;
    bool Load(const FRow& Row, bool Advanced);
};

struct FAngelSpell
{
    static constexpr int32 Shield = 1, Light = 3, Mass = 4, Revive = 5, Sword = 6;
    int32 Slot = 0, Cooldown = 0, Duration = 0;
    float Range = 0;
    bool Active = false;
    bool Resurrection() const { return Slot == Revive || Slot == Mass; }
    bool Unlocked(int32 Stars) const { return Slot == Revive ? Stars < Mass : Slot > 4 || Stars >= Slot; }
};

struct FAngelRules
{
    int32 ReleaseTicks = 0, CastTicks = 0;
    float HPMul = 1, DefenseMul = 1, Heal = 0, Damage = 0, Lifesteal = 0, UndeadMul = 1;
    TArray<FAngelSpell> Spells;
    bool Load(const FRow& Row, bool Advanced);
    bool Enabled() const { return CastTicks > 0; }
};

struct FZombieRules
{
    int32 InfectTicks = 0, AuraTicks = 0, DiseaseTicks = 0, DiseaseSlot = 0, RegenSlot = 0;
    float InfectFlat = 0, InfectFraction = 0, AttackMul = 1, RegenFlat = 0, RegenFraction = 0;
    bool Load(const FRow& Row, bool Advanced);
    float Damage(float MaxHP) const { return InfectFlat + MaxHP * InfectFraction; }
    float Regeneration(int32 Stars, float MaxHP) const
    {
        return RegenSlot && Stars >= RegenSlot ? RegenFlat + MaxHP * RegenFraction : 0;
    }
};

struct FGargoyleRules
{
    float Trigger = 0, HealPercent = 0, Armor = 0, MagicTaken = 1, RangeBonus = 0;
    int32 Duration = 0, Cooldown = 0, ReleaseMs = 0;
    bool Load(const FRow& Row);
};

struct FVampireRules
{
    float Drain = 0, Aura = 0, DamageMul = 0, SwarmHeal = 0, Revive = 0;
    int32 AuraSlot = 0, Slot = 0, Range = 0, Duration = 0, Cooldown = 0, CastTicks = 0, ReviveCooldown = 0;
    bool Load(const FRow& Row, bool Advanced);
};

struct FGhostRules
{
    int32 SealSlot = 0, Duration = 0, Cooldown = 0, DrainSlot = 0, Drain = 0, PossessRank = 0;
    bool ImmunePhysical = false;
    float NonPhysical = 1;
    bool Load(const FRow& Row, bool Advanced);
};

struct FBomberRules
{
    static constexpr int32 Upgrade = 4, Blast = 5, OnDeath = 6;
    float HPMul = 1, MoveMul = 1, ChargeBonus = 0;
    float Damage = 0, Damage4 = 0, SplashFraction = 0, DecayFraction = 0;
    int32 ChargeTicks = 0, ImpactTicks = 0;
    bool DeathBlast = false;
    bool BlastActive = false, UpgradeActive = false, DeathBlastActive = false;
    int32 LiveSlot(int32 Stars) const { return Stars >= Upgrade && Damage4 > 0 ? Upgrade : Blast; }
    bool Load(const FRow& Row);
    bool Enabled() const { return ImpactTicks > 0; }
    bool Charging(int32 Stars, int32 RunTicks) const
    {
        return Stars >= 3 && ChargeTicks > 0 && RunTicks >= ChargeTicks;
    }
    float MoveScale(int32 Stars, int32 RunTicks) const
    {
        if (Stars < 2)
            return 1;
        return MoveMul * (Charging(Stars, RunTicks) ? 1 + ChargeBonus : 1);
    }
};

struct FCavalryRules
{
    int32 Slot = 0;
    bool Active = false;
    float AttackMul = 1, SpeedMul = 1, DefenseMul = 1, InfantryStrikeMul = 1;
    float ChargeMoveMul = 1, ChargeAttackMul = 1;
    int32 FinishImpactMs = INDEX_NONE;
};

struct FBlizzardRules
{
    bool Active = false;
    int32 Slot = 0, ReleaseTicks = 0, Cooldown = 0, Waves = 0, ChillTicks = 0, FreezeAfter = 0, FreezeTicks = 0;
    float Range = 0, Damage = 0, MoveMul = 1, AttackMul = 1;
    bool Load(const FRow& Row);
};

// Each caster owns an independent streak, even when storms cover the same units.
struct FBlizzard
{
    int32 Source, Cell, Release, End;
    int32 Stopped = INDEX_NONE;
    TMap<int32, int32> Hits;
};

struct FStarStats
{
    float HP = 1, Attack = 1, Defense = 1, Speed = 1;
};

enum class ECastMode : uint8 { Unavailable, Automatic, AI };

struct FUnitSpec
{
    FString Dir;
    FVector2D Offset[3];
    TArray<int32> Frames[3];
    TArray<FSkillClip> SkillClips;
    int32 ImpactMs = 0, ChargeMs = 0;
    FString Action(int32 Track) const;
    const TArray<int32>& Ends(int32 Track) const { return Track < 3 ? Frames[Track] : SkillClips[Track - 3].Ends; }
    FVector2D Origin(int32 Track) const { return Track < 3 ? Offset[Track] : SkillClips[Track - 3].Offset; }
    int32 ActionTrack(const struct FSoldier& Unit, bool Moving, int32 ClockMs, int32 AttackMs) const;
    FUnitFrame Sample(const struct FSoldier& Unit, bool Moving, float Phase, int32 ClockMs, int32 AttackMs) const;
    int32 Id, Knowledge;
    float HP, Attack, Defense, Crit, Interval, Range, Speed, Spawn;
    bool Flying;
    float PierceChance = 0;
    FFireballRules Fireball;
    FMageRules Mage;
    FBlizzardRules Blizzard;
    FMonkRules Monk;
    FAngelRules Angel;
    FZombieRules Zombie;
    FVampireRules Vampire;
    FGhostRules Ghost;
    TArray<FVector2D> GhostSockets; // Relative to the flying body's centre, through the release pose.
    FBomberRules Bomber;
    FCavalryRules Cavalry;
    FGargoyleRules Gargoyle;
    bool Sonic(int32 Stars) const { return Gargoyle.RangeBonus > 0 && Stars >= 4; }
    float AttackRange(int32 Stars) const { return Range + (Sonic(Stars) ? Gargoyle.RangeBonus : 0); }
    ECastMode CastMode(int32 Slot, int32 Stars) const;
    bool AllowsCast(int32 Slot, int32 Stars, const FAIOrder& Order) const;
    TArray<FStarStats> StarStats;
    bool LoadStarStats(const FRow& Row);
    FStarStats Multipliers(int32 Stars) const
    {
        return StarStats.IsValidIndex(Stars - 1) ? StarStats[Stars - 1] : FStarStats{};
    }
    bool Fortified = false; // 1030 blocks both cavalry bonuses.
    bool LoadCavalry(const FRow& Row);
    bool Charged(int32 RunTicks) const { return ChargeMs > 0 && RunTicks * BattleTime::Ms >= ChargeMs; }
    float AttackPower(int32 Stars, bool ChargeHit = false, int32 TargetJob = 0) const
    {
        const bool Infantry = TargetJob == 1 || TargetJob == 2; // Warrior or assassin, never a building.
        return Attack * Multipliers(Stars).Attack * (Stars >= 1 ? Cavalry.AttackMul : 1) *
               (ChargeHit ? Cavalry.ChargeAttackMul : 1) *
               (Stars >= 4 && Infantry ? Cavalry.InfantryStrikeMul : 1);
    }
    float MoveScale(int32 Stars, int32 BomberRunTicks = 0, int32 ChargeTicks = 0) const
    {
        return Multipliers(Stars).Speed * Bomber.MoveScale(Stars, BomberRunTicks) *
               (Stars >= 2 ? Cavalry.SpeedMul : 1) * (Charged(ChargeTicks) ? Cavalry.ChargeMoveMul : 1);
    }
    float MaxHP(int32 Stars) const
    {
        return HP * Multipliers(Stars).HP * Monk.HPMul * Bomber.HPMul * (Stars >= 2 ? Angel.HPMul : 1);
    }
    float Armor(int32 Stars) const
    {
        return Defense * Multipliers(Stars).Defense * (Stars >= 2 ? Monk.DefenseMul * Angel.DefenseMul : 1) *
               (Stars >= 3 ? Cavalry.DefenseMul : 1);
    }
    void LoadClips(const FRow& Row);
    int32 RecoveryTicks(EUnitForm Form, bool Finisher = false) const;
};

struct FCard : FUnitSpec
{
    FString Name, Body, AdvBody, Background, Shadow, Race, Job, Bio, AdvName;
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
    float BattleHP(int32 Side, EUnitForm Form) const { return Spec(Form).MaxHP(BattleStars(Side, Form)); }
    bool UsesPromotion() const
    {
        return !StarStats.IsEmpty() || Angel.Enabled() || Fireball.Enabled() || Id == 1004 || Blizzard.Slot ||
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
    const FString& BattleName(int32 Side = 0, EUnitForm Form = EUnitForm::Standard) const
    {
        return BattleForm(Side, Form) == EUnitForm::Advanced ? AdvName : Name;
    }
    int32 AdvCost, AdvMats;
    bool Advanced;
    float DetailCenterY = .55f;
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
    FString DetailBackground() const { return TEXT("card_hd") / Background; }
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

struct FTile
{
    FIntVector Cube;
    TArray<int32> Adjacent, Occupants;
    int32 Count[2] = {};
    int32 Side = -1, Terrain = 0, Variant = 0, Marker = -1;
    ESite Site = ESite::Empty;
    int32 Card = -1, Tower = 0, Level = 1, Income = 0;
    float HP = 0, MaxHP = 0, Timer = 0, Cooldown = 0;
    int32 BuiltTick = INDEX_NONE;
    static constexpr int32 IncomeTicks = BattleTime::Hz;
    int32 PaidTick = INDEX_NONE, PaidGold = 0;
    bool Ruin = false;
    EUnitForm CampForm() const { return Level > 1 ? EUnitForm::Advanced : EUnitForm::Base; }
    int32 InitialSide = INDEX_NONE; // Opening territory, independent of later captures or camera resets.
};

// Ice residency follows the logical cell, including the outgoing edge. A freeze can outlast residency.
struct FUnitFrost
{
    int32 Entered = INDEX_NONE, Left = INDEX_NONE, NextFreeze = INDEX_NONE;
    int32 FrozenAt = INDEX_NONE, Until = INDEX_NONE, PausedTicks = 0;
    int32 ChillUntil = INDEX_NONE;
    float ChillMove = 1, ChillAttack = 1;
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
    float Amount = 0, Maximum = 0;
    int32 Until = 0;
    bool Active(int32 Tick) const { return Amount > 0 && Until > Tick; }
    // The dome and HUD must disappear on the same battle tick, even before state cleanup.
    float Fraction(int32 Tick) const
    {
        return Active(Tick) && Maximum > 0 ? FMath::Clamp(Amount / Maximum, 0.f, 1.f) : 0.f;
    }
    float Absorb(float Raw, int32 Tick)
    {
        const float Blocked = Active(Tick) ? FMath::Min(Amount, Raw) : 0;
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
};

enum class EMageHit : uint8 { None, Fireball, Burn, Meteor, HolyLight, Infection, BatSwarm };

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
    int32 Cell, Launch, Contact;
};
struct FTeleport
{
    int32 Target, From, Next, To, Tick;
    float Progress;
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
};

struct FBatSwarm
{
    FMageSource Owner{};
    int32 Start = INDEX_NONE, Next = 0, Until = 0;
    float Damage = 0;
    bool Active(int32 Tick) const { return Start >= 0 && Tick < Until; }
};

struct FSoldier
{
    int32 Side, Card, Cell, Home;
    float HP;
    int32 Next = -1, Slot = 0;
    float Progress = 0, Cooldown = 0, AttackAge = 10;
    int32 Serial = INDEX_NONE; // Stable across Army compaction after casualties.
    EUnitForm Form = EUnitForm::Standard;
    int32 HealthBarUntil = INDEX_NONE;
    int32 AimCell = INDEX_NONE; // Presentation only. The target may die before the next rendered frame.
    // Remaining unfrozen logic ticks. Animation sampling never extends this timer.
    int32 Recovery = 0;
    int32 SkillSlot = 0, SkillStartMs = 0, ChargeTicks = 0;
    bool ChargeFinish = false;
    FUnitFrost Frost;
    FTerrainDot Burn, Poison;
    FBatSwarm Bats;
    int32 SwarmReady = 0, CastingUntil = 0, ReviveReady = 0, RevivedMs = INDEX_NONE;
    FInfection Infection;
    int32 ConvertedAt = INDEX_NONE;
    int32 DiseaseUntil = INDEX_NONE;
    int32 StoneStart = INDEX_NONE, StoneUntil = 0, StoneReady = 0;
    bool Petrified(int32 Tick) const { return StoneStart >= 0 && Tick < StoneUntil; }
    int32 SealReady = 0, SealUntil = 0, PossessedAt = INDEX_NONE;
    bool Sealed(int32 Tick) const { return SealUntil > 0 && Tick < SealUntil; }
    // A side change transfers control, not the soldier's unlocked stars or stat multipliers.
    int32 RosterSide() const { return PossessedAt >= 0 ? 1 - Side : Side; }
    float DiseaseMul = 1;
    bool Diseased(int32 Tick) const { return DiseaseUntil >= 0 && Tick < DiseaseUntil; }
    float AttackMul(int32 Tick) const { return Diseased(Tick) ? DiseaseMul : 1.f; }
    FFireballCast Fireball;
    FMageCast Mage;
    int32 TeleportedAt = INDEX_NONE;
    TArray<FSpellBurn> SpellBurns;
    int32 BlizzardReady = 0, BlizzardCell = INDEX_NONE;
    FMonkCast Monk;
    FAngelCast Angel;
    int32 ShieldUntil = 0;
    bool Invincible(int32 Tick) const { return ShieldUntil > 0 && Tick < ShieldUntil; }
    FBomberState Bomber;
    FUnitWard Ward;
    FAIState AI;
    bool HoldEdge = false;
    int32 HealedAt = INDEX_NONE, HealEffectAt = INDEX_NONE;
    float Healed = 0;
    int32 MotionMs(int32 Tick, int32 SubMs = 0) const
    {
        // The simulation already counted this frozen tick. Hold at its opening boundary.
        return (Tick + BattleTime::Countdown - Frost.PausedTicks) * BattleTime::Ms + (Frost.Frozen(Tick) ? BattleTime::Ms : SubMs);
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
        if (Frost.Frozen(Tick))
            return;
        SkillSlot = InSkillSlot;
        SkillStartMs = MotionMs(Tick);
        ChargeFinish = Finish;
    }
    void RevealHealth(int32 Tick) { HealthBarUntil = Tick + 3 * BattleTime::Hz; }
    bool ShowHealth(int32 Tick) const { return HealthBarUntil != INDEX_NONE && Tick < HealthBarUntil; }
};

enum class EAttackProjectile : uint8 { None, WoodArrow, IronArrow, HolyBolt, MageOrb, GhostFire, Sonic };
enum class EDamageKind : uint8 { Physical, NonPhysical, Magic, Untyped };

struct FSpiritLink
{
    int32 StartMs, Source, Target, From, To;
    bool Possession;
};

struct FImpact
{
    int32 Tick, From, To;
    float Amount;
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
    int32 LifetimeMs() const { return ConvertedSerial == INDEX_NONE ? DurationMs : ConversionMs; }
};
struct FTerminalAttack
{
    int32 Tick;
    FSoldier Unit;
    int32 SplashCell = INDEX_NONE;
};
struct FReport
{
    float Damage = 0, Taken = 0;
    float Window[5 * BattleTime::Hz] = {};
    void Record(int32 Tick, float Amount)
    {
        Damage += Amount;
        Window[Tick % UE_ARRAY_COUNT(Window)] += Amount;
    }
    float DPS() const
    {
        float V = 0;
        for (float X : Window)
            V += X;
        return V / 5;
    }
};

struct FBuffDisplay
{
    FString Name, Sprite;
};

struct FBattle
{
    FRow Data;
    TArray<FFireballShot> Fireballs;
    TArray<FMeteorVolley> Volleys;
    TArray<FMeteorShot> Meteors;
    TArray<FTeleport> Teleports;
    float BloodAura(const FSoldier& U) const;
    float ArcaneAura(const FSoldier& Unit) const;
    int32 MageCooldown(const FSoldier& Unit, int32 Ticks) const;
    TArray<FBlizzard> Blizzards;
    TArray<FHaloField> HolyFields;
    TArray<FReviveLight> Revivals;
    TArray<FFallenUnit> Fallen;
    float MaxHP(const FSoldier& U) const { return Cards[U.Card].BattleHP(U.RosterSide(), U.Form); }
    TArray<FSpiritLink> SpiritLinks;
    float AttackRange(const FSoldier& U) const
    {
        const auto& C = Cards[U.Card];
        return C.Spec(U.Form).AttackRange(C.BattleStars(U.RosterSide(), U.Form));
    }
    EDamageKind AttackKind(const FSoldier& U) const;
    bool CanAttack(const FSoldier& U, const FSoldier& Target) const;
    TArray<FImpact> Impacts;
    TArray<FUnitDeath> Deaths;
    TArray<FTerminalAttack> TerminalAttacks;
    TArray<FReport> Reports[2]; // Side, then card. The two decks can share a unit type.
    bool Horizontal = false;
    int32 MapId = INDEX_NONE;
    int32 Population(int32 Side) const;
    bool MovementLocked(const FSoldier& Unit) const;
    float MoveRate(const FSoldier& Unit) const;
    float AttackRate(const FSoldier& Unit) const
    {
        return (Tick >= 0 && Tick < HasteEnd(Unit.Side) ? 1.2f : 1.f) *
               (Unit.Frost.Chilled(Tick) ? Unit.Frost.ChillAttack : 1.f);
    }
    const FSoldier* Soldier(int32 Serial) const;
    int32 MapFor(bool Mobile) const;
    bool CanSelectMap(int32 Index, bool Mobile) const;
    int32 NextMap(int32 Current, bool Mobile) const;
    TArray<FRow> Maps, Towers, Skills, Mines;
    TMap<int32, FRow> Terrain;
    TMap<int32, FBuffDisplay> Buffs;
    using FBuffIcons = TArray<const FBuffDisplay*, TInlineAllocator<4>>;
    FBuffIcons BuffIcons(const FSoldier& Unit) const;
    TMap<int32, FRow> Properties;
    FCardAbility Flight;
    TArray<FCard> Cards;
    TArray<int32> Deck[2], Prices, Weights;
    FAICatalog AI;
    TMap<int32, FAIProgram> Programs[2]; // Keyed by career id, shared by the two forms.
    const FAIProgram& ProgramFor(int32 Side, int32 Card) const;
    int32 EngageCell(const FSoldier& U) const;
    FVector UnitPosition(const FSoldier& U) const;
    float Reach(const FSoldier& U, const FSoldier& Target) const;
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
    int32 HasteEnd(int32 Side) const { return Side ? RedHaste : Haste; }
    int32 SlowEnd(int32 Side) const { return Side ? Slow : BlueSlow; }
    bool Automatic(int32 Side) const { return Side ? RedAuto : Auto; }
    uint32 ConfigHash = 0;
    uint32 StateHash() const;
    static uint32 RulesHash(const FRow& Root, uint32 AIHash);

    bool Load(bool WithArt = true);
    bool ValidDeck(const TArray<int32>& List) const;
    FBuildOdds BuildOdds(int32 Side, int32 Marker) const;
    void Start(int32 Map, int32 Seed);
    void Step();
    int32 Distance(int32 A, int32 B) const;
    int32 Area(int32 Side) const;
    FString Build(int32 Side, int32 Cell, int32 Tower = 0);
    FString GMSpawn(int32 Side, int32 Cell, int32 Card, bool Advanced);
    FString GMBuild(int32 Side, int32 Cell, ESite Site, int32 Option = 0);
    FString GMUpgradeCamp(int32 Cell);
    FCampUpgrade CampUpgrade(const FTile& T) const;
    FString Upgrade(int32 Side, int32 Cell, int32 Branch = 0);
    FString Cast(int32 Index, int32 Side = 0);
    int32 NextTower(int32 Tower, int32 Branch) const;
    void Capture(int32 Cell, int32 Side);
    void IndexArmy();

  private:
    int32 NextSerial = 0;
    int32 Roll(TConstArrayView<int32> Odds);
    void Expand(int32 Cell);
    void CreateSite(int32 Side, int32 Cell, ESite Site, int32 Option, bool GM);
    bool CanSpawn(int32 Side, int32 Cell, int32 Card) const;
    void Place(int32 Side, int32 Cell, int32 Card, int32 Home, EUnitForm Form);
    void Computer(int32 Side);
    void Spawn(int32 Home);
    friend struct FUnitBrain;
    FRandomStream UnitRandom;
    TArray<int32> Queue, Depth, LoadCost, FirstStep;
    int32 Route(const FSoldier& Unit, int32 Destination, float Range, bool AllowPartial);
    EAIOutcome Execute(FSoldier& Unit, const FAIOrder& Order, bool NewDecision);
    void SyncTerrain(FSoldier& Unit);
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
    void Possess(const FSoldier& FallenGhost);
    int32 ConversionCell(const FSoldier& Unit) const;
    void TickBomberDecay(FSoldier& Unit);
    int32 BlastTarget(const FSoldier& Unit) const;
    bool StartBlast(FSoldier& Unit, const FAIOrder& Order);
    void ResolveBlasts();
    void Detonate(const FSoldier& Unit);
    void Fight(FSoldier& Unit);
    FRandomStream MeteorRandom;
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
    void AngelTargets(const FSoldier& U, const FAngelSpell& Spell, FAIAbility& Out) const;
    bool TryAngelCast(FSoldier& U, const FAIOrder& Order);
    TArray<int32> PendingRevives;
    void ResolveAngels();
    void ReleaseAngelCast(FSoldier& U);
    void ReviveAllies(int32 Serial);
    void TickHolyFields();
    void Heal(FSoldier& Target, float Amount, bool ShowEffect = true);
    bool TryMonkCast(FSoldier& Unit, const FAIOrder& Order);
    bool MonkTarget(const FSoldier& Caster, const FSoldier& Target, const FMonkSpell& Spell) const;
    void ReleaseMonkCast(FSoldier& Unit);
    void Impact(FImpact Event, const FSoldier* Attacker);
    void RecordDeath(FSoldier& Unit, int32 ContactMs);
    float Strike(int32 Target, float Power, float DefenseScale = 1, const FSoldier* Attacker = nullptr,
                bool Critical = false, int32 Source = -1, bool Smite = false,
                const FMageSource* Spell = nullptr, EMageHit Hit = EMageHit::None,
                EDamageKind Kind = EDamageKind::NonPhysical);
};
} // namespace ZGame
