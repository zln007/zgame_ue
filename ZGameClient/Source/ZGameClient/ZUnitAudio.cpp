#include "ZUnitAudio.h"
#include "ZBattleAudioRules.h"
#include "ZCombatVisual.h"
#include "ZMarch.h"
#include "ZRiderExit.h"
#include "ZTowerConstruction.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundWave.h"

namespace ZGame
{
static bool UnitAudioOption(const TCHAR* Name, const TCHAR* Help, int32 Default = 1)
{
    auto& Console = IConsoleManager::Get();
    auto* Option = Console.FindConsoleVariable(Name, false);
    if (!Option)
        Option = Console.RegisterConsoleVariable(Name, Default, Help);
    // Live Coding keeps previous defaults. Preserve explicit console and configuration overrides.
    if (Option->GetInt() != Default && (Option->GetFlags() & ECVF_SetByMask) == ECVF_SetByConstructor)
        Option->Set(Default, ECVF_SetByConstructor);
    return Option->GetInt() != 0;
}

static bool PlayUnitRunAudio()
{
    return UnitAudioOption(TEXT("z.UnitAudio.Run"),
        TEXT("0: silence unit movement. 1: play dedicated and fallback run sounds."));
}

static bool PlayMeleeAttacks()
{
    return UnitAudioOption(TEXT("z.UnitAudio.MeleeAttack"),
        TEXT("0: mute melee basic attacks and the melee crowd loop. 1: enable them."), 0);
}

static bool OptimizeUnitAudio()
{
    return UnitAudioOption(TEXT("z.UnitAudio.Optimize"),
        TEXT("0: play each unit action at its configured volume. 1: mix and limit crowded battles."));
}

static const FString& InfantrySoundDir()
{
    static const FString Dir(TEXT("shieldman"));
    return Dir;
}

// All decisions are local to the view. Stage the whole frame before allocating any audio components.
struct FUnitMixer
{
    enum class ELayer : uint8 { Idle, Ambience, Run, Hit, Attack, Hammer, LifeEvent, Skill, Trait, Voice, Count };
    enum class EGroup : uint8 { None, Light, Armor, Hooves, Wings, Large, Blade, Heavy, Arrow, Magic, Blast, Footsteps, Melee, LifeEvent, Spell, Heal, Shield, Blizzard, Count };
    enum class EShot : uint8 { Action, Hit, LifeEvent, Hammer, Spell, Heal, Shield, Voice };
    enum class ELifeSound : uint8 { Death, Deploy };
    enum class EDeployVoice : uint8 { Archmage, Angel, Count };
    enum class ESpellSound : uint8 { FireballRelease, MeteorRelease, MeteorImpact, BlizzardLoop, CavalryChargeStart, BomberExplosion, UnitHeal, UnitShield, PriestSmite, Count };
    enum class EBuildingSound : uint8
    {
        TowerPlace,
        TowerBuild1,
        TowerBuild2,
        TowerBuild3,
        TowerComplete,
        TowerUpgrade,
        MinePlace,
        MineUpgrade,
        BuildingHit,
        BuildingDestroy,
        CampSpawn,
        Count
    };
    struct FClipSlot
    {
        TStrongObjectPtr<USoundWave> Clip;
        float Volume = 1.f;
    };
    static EShot ShotFor(ELayer Layer, EGroup Group = EGroup::None)
    {
        if (Group == EGroup::Spell) return EShot::Spell;
        if (Group == EGroup::Heal) return EShot::Heal;
        if (Group == EGroup::Shield) return EShot::Shield;
        switch (Layer)
        {
        case ELayer::Hit: return EShot::Hit;
        case ELayer::LifeEvent: return EShot::LifeEvent;
        case ELayer::Hammer: return EShot::Hammer;
        case ELayer::Voice: return EShot::Voice;
        default: return EShot::Action;
        }
    }
    struct FLevel
    {
        int32 Limit;
        float Normal, Ducked, Distant;
    };
    static constexpr int32 Limit = 8;
    static constexpr FLevel Levels[] = {
        {1, .15f, 0.f, 0.f}, {2, .18f, .06f, 1.f}, {2, .25f, .08f, .25f},
        {2, .90f, .42f, .75f}, {3, .55f, .25f, .65f}, {2, .46f, .21f, .65f},
        {2, .74f, .36f, .75f}, {4, .8f, .8f, .9f}, {2, 1.f, 1.f, 1.f}, {2, 1.f, 1.f, .9f}
    };
    static_assert(UE_ARRAY_COUNT(Levels) == int32(ELayer::Count));

    struct FCue
    {
        USoundWave* Clip;
        int32 Serial, Ms;
        float Rate;
        ELayer Layer;
        EGroup Group;
        FVector2D UV;
        float Volume, Priority;
        int32 Previous = INDEX_NONE;
        int32 FromContact = 0;
        int32 HitTime = INDEX_NONE;

        // Short event sounds start with the full transient.
        // Keep Ms on the visual clock for grouping, preemption and expiry.
        int32 StartMs() const { return ShotFor(Layer, Group) == EShot::Action ? Ms : 0; }
    };
    struct FVoice
    {
        FCue Cue;
        float Gain;
        float RealAge = 0.f;
        TWeakObjectPtr<UAudioComponent> Player;
    };
    // A rejected strike stays rejected for the rest of that action, even if a slot opens.
    struct FShot
    {
        USoundWave* Clip = nullptr;
        int32 Ms = 0;
        bool Seen = false;
        int32 HitTime = INDEX_NONE;
    };
    struct FHitSound
    {
        TStrongObjectPtr<USoundWave> Clip;
        float Volume;
    };
    TMap<int32, FHitSound> HitClips[2];

    TArray<FCue> Candidates;
    TArray<FVoice, TInlineAllocator<Limit>> Voices;
    // The victim's attack, lethal hit and death burst can overlap.
    TMap<TPair<int32, EShot>, FShot> Shots;
    bool PlayRun = true, PlayMelee = false;
    int32 Visible = 0, Fighting = 0, Focus = INDEX_NONE;
    float Speed = 1, Zoom = 1, Duck = 0, Distance = 0, MeleeLevel = 0;
    static constexpr int32 SharedContactMs = 80;
    static constexpr int32 HitWindowMs = 100;
    FClipSlot Shared[int32(EGroup::Count)][2];
    FClipSlot BuildingClips[int32(EBuildingSound::Count)];
    FClipSlot SpellClips[int32(ESpellSound::Count)];
    FClipSlot DeployVoices[int32(EDeployVoice::Count)];
    uint8 NextTake[int32(EGroup::Count)] = {};

    void LoadHits()
    {
        HitClips[0].Reset();
        HitClips[1].Reset();
        FString Json;
        TArray<TSharedPtr<FJsonValue>> Entries;
        if (!FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("B/config/UnitHitAudio.rules"))) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Entries))
        {
            UE_LOG(LogTemp, Warning, TEXT("Missing or invalid UnitHitAudio.rules"));
            return;
        }
        for (const auto& Entry : Entries)
        {
            const TSharedPtr<FJsonObject>* Row;
            int32 Id, Volume;
            bool Advanced;
            FString Name;
            if (!Entry->TryGetObject(Row) || !(*Row)->TryGetNumberField(TEXT("id"), Id) ||
                !(*Row)->TryGetBoolField(TEXT("advanced"), Advanced) ||
                !(*Row)->TryGetNumberField(TEXT("volume"), Volume) || Volume <= 0 || Volume > 100 ||
                !(*Row)->TryGetStringField(TEXT("sound"), Name) || Name.IsEmpty())
                continue;
            const FString Path = TEXT("/Game/B/battle_sfx/") + Name + TEXT(".") + Name;
            auto* Wave = LoadObject<USoundWave>(nullptr, *Path);
            if (Wave && !Wave->bLooping && Wave->NumChannels == 1 && Wave->GetDuration() > 0)
                HitClips[Advanced].Add(Id, FHitSound{TStrongObjectPtr<USoundWave>(Wave), Volume * .01f});
            else
                UE_LOG(LogTemp, Warning, TEXT("Invalid hit sound for unit %d: %s"), Id, *Path);
        }
        UE_LOG(LogTemp, Display, TEXT("UnitHitAudio.rules loaded: %d base, %d advanced"),
               HitClips[0].Num(), HitClips[1].Num());
    }

    static USoundWave* LoadSharedSound(const FString& Name, bool Loop = false,
                                       const FString& Folder = TEXT("/Game/B/battle_sfx"))
    {
        const FString Path = (Folder / Name) + TEXT(".") + Name;
        auto* Wave = LoadObject<USoundWave>(nullptr, *Path);
        if (Wave && Wave->bLooping == Loop && Wave->NumChannels == 1 && Wave->GetDuration() > 0)
            return Wave;
        UE_LOG(LogTemp, Warning, TEXT("Invalid shared battle sound: %s"), *Path);
        return nullptr;
    }

    // Death and deployment are distinct one-shots sharing the same two-voice budget.
    FClipSlot& LifeSound(ELifeSound Sound)
    {
        return Shared[int32(EGroup::LifeEvent)][int32(Sound)];
    }

    static FClipSlot LoadConfiguredSlot(const TMap<FString, FBattleAudioEntry>& Rules,
                                        const TCHAR* EventKey, bool bExpectLoop = false)
    {
        const auto* Entry = Rules.Find(EventKey);
        if (!Entry)
        {
            UE_LOG(LogTemp, Warning, TEXT("Missing BattleAudio.rules event: %s"), EventKey);
            return {};
        }
        if (Entry->Sound.IsEmpty() || Entry->Volume <= 0.f)
            return {};
        return FClipSlot{TStrongObjectPtr<USoundWave>(LoadBattleAudioWave(*Entry, bExpectLoop, false)), Entry->Volume};
    }

    void LoadShared(const TMap<FString, FBattleAudioEntry>& Rules)
    {
        static constexpr struct { EGroup Group; const TCHAR* EventA; const TCHAR* EventB; } Strikes[] = {
            {EGroup::Blade, TEXT("blade_a"), TEXT("blade_b")},
            {EGroup::Heavy, TEXT("heavy_a"), TEXT("heavy_b")},
            {EGroup::Arrow, TEXT("arrow_a"), TEXT("arrow_b")},
            {EGroup::Magic, TEXT("magic_a"), TEXT("magic_b")},
            {EGroup::Blast, TEXT("blast_a"), TEXT("blast_b")},
        };
        for (const auto& Sound : Strikes)
        {
            Shared[int32(Sound.Group)][0] = LoadConfiguredSlot(Rules, Sound.EventA);
            Shared[int32(Sound.Group)][1] = LoadConfiguredSlot(Rules, Sound.EventB);
        }
        Shared[int32(EGroup::Melee)][0] = LoadConfiguredSlot(Rules, TEXT("melee_ambience"), true);
        LifeSound(ELifeSound::Death) = LoadConfiguredSlot(Rules, TEXT("unit_death"));
        LifeSound(ELifeSound::Deploy) = LoadConfiguredSlot(Rules, TEXT("unit_deploy"));

        static constexpr struct { EBuildingSound Slot; const TCHAR* EventKey; } Buildings[] = {
            {EBuildingSound::TowerPlace, TEXT("tower_place")},
            {EBuildingSound::TowerBuild1, TEXT("tower_build_1")},
            {EBuildingSound::TowerBuild2, TEXT("tower_build_2")},
            {EBuildingSound::TowerBuild3, TEXT("tower_build_3")},
            {EBuildingSound::TowerComplete, TEXT("tower_complete")},
            {EBuildingSound::TowerUpgrade, TEXT("tower_upgrade")},
            {EBuildingSound::MinePlace, TEXT("mine_place")},
            {EBuildingSound::MineUpgrade, TEXT("mine_upgrade")},
            {EBuildingSound::BuildingHit, TEXT("building_hit")},
            {EBuildingSound::BuildingDestroy, TEXT("building_destroy")},
            {EBuildingSound::CampSpawn, TEXT("camp_spawn")},
        };
        for (const auto& B : Buildings)
            BuildingClips[int32(B.Slot)] = LoadConfiguredSlot(Rules, B.EventKey);
        SpellClips[int32(ESpellSound::FireballRelease)] = LoadConfiguredSlot(Rules, TEXT("fireball_release"));
        SpellClips[int32(ESpellSound::MeteorRelease)] = LoadConfiguredSlot(Rules, TEXT("meteor_release"));
        SpellClips[int32(ESpellSound::MeteorImpact)] = LoadConfiguredSlot(Rules, TEXT("meteor_impact"));
        SpellClips[int32(ESpellSound::BlizzardLoop)] = LoadConfiguredSlot(Rules, TEXT("blizzard_loop"), true);
        SpellClips[int32(ESpellSound::CavalryChargeStart)] = LoadConfiguredSlot(Rules, TEXT("cavalry_charge_start"));
        SpellClips[int32(ESpellSound::BomberExplosion)] = LoadConfiguredSlot(Rules, TEXT("bomber_explosion"));
        SpellClips[int32(ESpellSound::UnitHeal)] = LoadConfiguredSlot(Rules, TEXT("unit_heal"));
        SpellClips[int32(ESpellSound::UnitShield)] = LoadConfiguredSlot(Rules, TEXT("unit_shield"));
        SpellClips[int32(ESpellSound::PriestSmite)] = LoadConfiguredSlot(Rules, TEXT("priest_smite"));
        DeployVoices[int32(EDeployVoice::Archmage)] = LoadConfiguredSlot(Rules, TEXT("archmage_deploy_voice"));
        DeployVoices[int32(EDeployVoice::Angel)] = LoadConfiguredSlot(Rules, TEXT("angel_deploy_voice"));
    }

    const FClipSlot* SharedClip(EGroup Group, int32 Serial, int32 Ms)
    {
        const auto& Pair = Shared[int32(Group)];
        if (!Pair[1].Clip.IsValid()) return Pair[0].Clip.IsValid() ? &Pair[0] : nullptr;
        if (!Pair[0].Clip.IsValid()) return &Pair[1];
        // Keep the variation fixed through hit stops and preemption. No simulation RNG.
        if (const auto* Last = Shots.Find(TPair<int32, EShot>(Serial, EShot::Action)); Last && Ms + 50 >= Last->Ms &&
            (Last->Clip == Pair[0].Clip.Get() || Last->Clip == Pair[1].Clip.Get()))
            return Last->Clip == Pair[0].Clip.Get() ? &Pair[0] : &Pair[1];
        auto& Take = NextTake[int32(Group)];
        Take ^= 1;
        return &Pair[1 - Take];
    }

    static EGroup GroupFor(const FUnitSpec& Spec, ELayer Layer, bool Common)
    {
        if (Layer == ELayer::Run)
        {
            if (Common || Spec.Id == 1001) return EGroup::Footsteps;
            if (Spec.Flying) return EGroup::Wings;
            if (FRiderExit::Mounted(Spec.Id)) return EGroup::Hooves;
            if (Spec.Id == 2002) return EGroup::Large;
            if (Spec.Id == 1002 || Spec.Id == 2010) return EGroup::Armor;
            return EGroup::Light;
        }
        if (Layer != ELayer::Attack) return EGroup::None;
        if (Spec.AttackType == EDamageKind::Siege) return EGroup::Blast;
        if (Spec.AttackType == EDamageKind::Magic) return EGroup::Magic;
        if (Spec.Range > 1) return EGroup::Arrow;
        if (FRiderExit::Mounted(Spec.Id) || Spec.Id == 2002 || Spec.Id == 2011) return EGroup::Heavy;
        return EGroup::Blade;
    }

    static int32 WindowMs(EGroup Group)
    {
        switch (Group)
        {
        case EGroup::Arrow: return 100;
        case EGroup::Magic: return 150;
        case EGroup::Heavy: return 180;
        case EGroup::Blast: return 250;
        default: return 120;
        }
    }

    void Begin(float Rate, float InZoom, int32 Selected)
    {
        Candidates.Reset();
        Visible = Fighting = 0;
        Speed = Rate;
        Zoom = InZoom;
        Focus = Selected;
    }

    static float ScreenWeight(FVector2D UV)
    {
        const float Edge = 2.f * float(FMath::Max(FMath::Abs(UV.X - .5), FMath::Abs(UV.Y - .5)));
        return FMath::Lerp(1.f, .4f, FMath::SmoothStep(0.f, 1.f, Edge));
    }

    void Queue(USoundWave* Clip, int32 Serial, int32 Ms, float Rate, ELayer Layer, EGroup Group,
               FVector2D UV, bool Loop, int32 ContactMs = 0, int32 StepMs = 0,
               int32 HitTime = INDEX_NONE, float Volume = 1.f, float PriorityBoost = 0.f)
    {
        // Brief hit stops can rewind the pose a few milliseconds without starting another action.
        const int32 Previous = Voices.IndexOfByPredicate([&](const FVoice& V) {
            return V.Cue.Serial == Serial && V.Cue.Layer == Layer && V.Cue.Clip == Clip &&
                V.Cue.HitTime == HitTime && Ms + 50 >= V.Cue.Ms &&
                (!StepMs || V.Cue.Ms / StepMs == Ms / StepMs);
        });
        // Returning to a victim after panning or resuming must not replay an old impact.
        if (!Loop)
        {
            const auto Shot = ShotFor(Layer, Group);
            if (Shot != EShot::Action && Previous == INDEX_NONE && Ms >= HitWindowMs) return;
            auto& Last = Shots.FindOrAdd(TPair<int32, EShot>(Serial, Shot));
            const bool Skipped = Last.Clip == Clip && Last.HitTime == HitTime && Ms + 50 >= Last.Ms && Previous == INDEX_NONE;
            Last = {Clip, Ms, true, HitTime};
            if (Skipped) return;
        }
        // Keep an audible hit intact. A moving group can hand over to a much closer representative.
        const float Keep = Previous == INDEX_NONE ? 0.f : Loop ? .2f : 1.f;
        const float Priority = ScreenWeight(UV) + Keep + (Serial == Focus ? 2.f : 0.f) + PriorityBoost;
        Candidates.Add({Clip, Serial, Ms, Rate, Layer, Group, UV, Volume, Priority, Previous, Ms - ContactMs, HitTime});
    }

    bool Merge(const FCue& A, const FCue& B) const
    {
        if (A.Layer == ELayer::Run && B.Layer == ELayer::Run)
            return A.Group == B.Group;
        if (A.Group == EGroup::Blizzard && B.Group == EGroup::Blizzard)
            return true;
        if (A.Layer == ELayer::Voice && B.Layer == ELayer::Voice)
            return A.Clip == B.Clip;
        if (A.Layer == B.Layer && ShotFor(A.Layer, A.Group) != EShot::Action)
            return A.Clip == B.Clip && FMath::Abs(A.Ms - B.Ms) < HitWindowMs;
        if (A.Layer >= ELayer::Skill && B.Layer >= ELayer::Skill)
            return A.Clip == B.Clip;
        return A.Layer == ELayer::Attack && B.Layer == ELayer::Attack && A.Group == B.Group &&
            FMath::Abs(A.FromContact - B.FromContact) < WindowMs(A.Group) &&
            (A.UV - B.UV).SizeSquared() < FMath::Square(.18f * Zoom);
    }

    void CrowdSounds(float Delta)
    {
        if (!PlayMelee)
        {
            MeleeLevel = 0;
            return;
        }
        // A crowd marching or standing still must not sound like a battle.
        const bool Clash = Visible >= 12 && Fighting >= 6;
        MeleeLevel = Visible ? FMath::FInterpConstantTo(MeleeLevel, Clash ? 1.f : 0.f, Delta, Clash ? 4.f : 1.f) : 0.f;
        const auto& MeleeSlot = Shared[int32(EGroup::Melee)][0];
        if (auto* Melee = MeleeSlot.Clip.Get(); Melee && MeleeLevel > 0)
            Queue(Melee, -3, 0, Speed, ELayer::Ambience, EGroup::Melee, FVector2D(.5, .5), true,
                  0, 0, INDEX_NONE, MeleeSlot.Volume);
    }

    void SelectOptimized(float Delta, TArray<FVoice, TInlineAllocator<Limit>>& Next)
    {
        CrowdSounds(Delta);
        Candidates.Sort([](const FCue& A, const FCue& B) {
            if (A.Layer != B.Layer) return A.Layer > B.Layer;
            if (A.Priority != B.Priority) return A.Priority > B.Priority;
            // For equally prominent hits, keep the stronger cue when merging a volley.
            if (A.Layer == ELayer::Hit && A.Volume != B.Volume) return A.Volume > B.Volume;
            return A.Serial < B.Serial;
        });
        // Blend continuously through solo, squad, formation and mass battle. Use real seconds
        // for the envelope even when a replay is sped up.
        const float Crowd = .3f * FMath::SmoothStep(8.f, 25.f, float(Visible)) +
                            .7f * FMath::SmoothStep(25.f, 60.f, float(Visible));
        const float Far = 1.f - FMath::SmoothStep(.5f, 1.f, Zoom);
        Distance = FMath::FInterpConstantTo(Distance, FMath::Max(Crowd, Far), Delta, 4.f);
        const bool Casting = !Candidates.IsEmpty() && Candidates[0].Layer >= ELayer::Skill;
        Duck = Casting ? 1.f : FMath::Max(0.f, Duck - Delta / .4f);

        int32 Counts[int32(ELayer::Count)] = {};
        for (const FCue& Cue : Candidates)
        {
            static constexpr FLevel BlizzardLevel{2, .68f, .42f, .85f};
            const auto& LayerLevel = Levels[int32(Cue.Layer)];
            const auto& Level = Cue.Group == EGroup::Blizzard ? BlizzardLevel : LayerLevel;
            auto& Count = Counts[int32(Cue.Layer)];
            if (Count >= LayerLevel.Limit) continue;
            float Gain = Cue.Volume * ScreenWeight(Cue.UV) * FMath::Lerp(Level.Normal, Level.Ducked, Duck) *
                         FMath::Lerp(1.f, Level.Distant, Distance);
            if (Cue.Group == EGroup::Melee) Gain *= MeleeLevel;
            if (Gain < .001f) continue;
            if (Next.ContainsByPredicate([&](const FVoice& V) { return Merge(Cue, V.Cue); })) continue;
            // Merge already rejects simultaneous hits. A previous victim's quiet tail
            // should not halve the next impact from a different soldier.
            if (Cue.Layer != ELayer::Hit)
                for (const auto& Other : Next)
                    if (Other.Cue.Clip == Cue.Clip)
                        Gain *= .5f;
            Next.Add({Cue, Gain, {}});
            ++Count;
            if (Next.Num() == Limit) break;
        }
    }

    void Resolve(float Delta, bool Optimize = true)
    {
        for (auto It = Shots.CreateIterator(); It; ++It)
        {
            if (It.Value().Seen) It.Value().Seen = false;
            else It.RemoveCurrent();
        }
        TArray<FVoice, TInlineAllocator<Limit>> Next;
        if (Optimize)
            SelectOptimized(Delta, Next);
        else
        {
            // Keep one player per action across frames. No extra melee bed or group budget.
            Duck = Distance = MeleeLevel = 0.f;
            Next.Reserve(Candidates.Num());
            for (const FCue& Cue : Candidates)
                Next.Add({Cue, Cue.Volume, {}});
        }
        for (auto& Voice : Next)
        {
            const auto& Cue = Voice.Cue;
            const float Gain = Voice.Gain;
            if (Cue.Previous != INDEX_NONE)
            {
                auto& Old = Voices[Cue.Previous];
                Voice.Player = Old.Player;
                Voice.RealAge = Old.RealAge + Delta;
                Old.Player.Reset();
                if (auto* Audio = Voice.Player.Get())
                {
                    if (!FMath::IsNearlyEqual(Old.Gain, Gain, .0001f))
                        Audio->SetVolumeMultiplier(Gain);
                    if (!FMath::IsNearlyEqual(Old.Cue.Rate, Cue.Rate, .001f))
                        Audio->SetPitchMultiplier(Cue.Rate);
                }
            }
        }
        // Stop finished actions before starting new players.
        for (auto& Old : Voices)
            if (auto* Audio = Old.Player.Get())
                Audio->Stop();
        Voices = MoveTemp(Next);
    }

    void Stop(bool Paused)
    {
        for (auto& V : Voices)
            if (auto* Audio = V.Player.Get())
                Audio->Stop();
        Voices.Reset();
        Candidates.Reset();
        if (Paused)
        {
            // A pause inside the 100 ms onset window must not retrigger an impact on resume.
            // Continuous actions can still restart at the current pose.
            for (auto It = Shots.CreateIterator(); It; ++It)
                if (It.Key().Value == EShot::Action) It.RemoveCurrent();
        }
        else
            Shots.Reset();
        FMemory::Memzero(NextTake);
        Duck = Distance = MeleeLevel = 0;
    }
};

FUnitAudio::FUnitAudio() : Mixer(MakeUnique<FUnitMixer>()) {}
FUnitAudio::~FUnitAudio() = default;

void FUnitAudio::Load(const FBattle& Game)
{
    Stop();
    Clips.Reset();
    const auto BattleRules = LoadBattleAudioRules();
    Mixer->LoadShared(BattleRules);
    UE_LOG(LogTemp, Display, TEXT("BattleAudio.rules loaded: %d events"), BattleRules.Num());
    Mixer->LoadHits();
    Mixer->PlayRun = PlayUnitRunAudio();
    Mixer->PlayMelee = PlayMeleeAttacks();
    UE_LOG(LogTemp, Display, TEXT("Unit audio mix: %s, run: %s, melee attacks: %s, deploy: %s"),
           OptimizeUnitAudio() ? TEXT("optimized") : TEXT("direct"), Mixer->PlayRun ? TEXT("on") : TEXT("off"),
           Mixer->PlayMelee ? TEXT("on") : TEXT("off"), *GetNameSafe(Mixer->LifeSound(FUnitMixer::ELifeSound::Deploy).Clip.Get()));
    for (int32 I = 0; I < Game.DeployCount(); ++I)
        for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
        {
            const auto& Spec = Game.DeployUnit(I).Spec(Form);
            if (Spec.Dir.IsEmpty() || Clips.Contains(Spec.Dir))
                continue;
            const FString Root = FString(TEXT("/Game/B/battleunits")) / Spec.Dir / TEXT("sfx");
            for (int32 K = 0; K < Spec.TrackCount(); ++K)
            {
                const FString Package = Root / (K == 2 && Spec.Dir == InfantrySoundDir()
                    ? TEXT("shieldman_attack") : Spec.Action(K));
                if (!FPackageName::DoesPackageExist(Package))
                    continue;
                const FString Path = Package + TEXT(".") + FPackageName::GetShortName(Package);
                auto* Wave = LoadObject<USoundWave>(nullptr, *Path);
                if (Wave && !Wave->bLooping && Wave->GetDuration() > 0)
                    Clips.FindOrAdd(Spec.Dir).Emplace(K, TStrongObjectPtr<USoundWave>(Wave));
                else
                    UE_LOG(LogTemp, Warning, TEXT("Invalid unit sound: %s"), *Path);
            }
        }
    // A limited roster can omit infantry. The shared stride must still be available.
    auto& Infantry = Clips.FindOrAdd(InfantrySoundDir());
    if (!Infantry.Contains(1))
    {
        auto* Wave = LoadObject<USoundWave>(nullptr, TEXT("/Game/B/battleunits/shieldman/sfx/run.run"));
        if (Wave && !Wave->bLooping && Wave->NumChannels == 1 && Wave->GetDuration() > 0)
            Infantry.Emplace(1, TStrongObjectPtr<USoundWave>(Wave));
        else
            UE_LOG(LogTemp, Warning, TEXT("Missing infantry footsteps for shared movement"));
    }
}

void FUnitAudio::Stop()
{
    Mixer->Stop(false);
}

bool FUnitAudio::BeginFrame(const AActor& Owner, float Rate, float Zoom, int32 SelectedSerial)
{
    const auto* World = Owner.GetWorld();
    if (Rate <= 0 || !World || !World->AllowAudioPlayback() || !World->GetAudioDeviceRaw())
    {
        Mixer->Stop(Rate <= 0);
        return false;
    }
    Mixer->PlayRun = PlayUnitRunAudio();
    Mixer->PlayMelee = PlayMeleeAttacks();
    Mixer->Begin(Rate, Zoom, SelectedSerial);
    return true;
}

void FUnitAudio::Submit(const FUnitSpec& Spec, const FSoldier& Unit, int32 Stars, const FMarchPose& Pose,
                        int32 Track, int32 ClockMs, int32 AttackMs, float Phase, FVector2D UV)
{
    if (UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    ++Mixer->Visible;
    if (Track == INDEX_NONE || (Track == 1 && !Mixer->PlayRun)) return;
    using ELayer = FUnitMixer::ELayer;
    const bool Skill = Spec.IsSkillTrack(Track);
    const ELayer Layer = Skill ? (Unit.SkillSlot >= 5 ? ELayer::Trait : ELayer::Skill) :
                         Track == 0 ? ELayer::Idle : Track == 1 ? ELayer::Run : ELayer::Attack;
    // Ground bombers play the dedicated bomber_explosion cue on detonation (SubmitBomberExplosion).
    if (Layer == ELayer::Attack && Spec.Bomber.Enabled() && !Unit.OnTower())
        return;
    // Match the battle's effective reach. Filter both swings before dedicated or shared sounds are selected.
    if (Layer == ELayer::Attack && !Mixer->PlayMelee && !Spec.Bomber.Enabled() &&
        Spec.AttackRange(Stars) + Unit.TowerBonus <= 0)
        return;
    const auto* Bank = Clips.Find(Spec.Dir);
    const auto* Asset = Bank ? Bank->Find(Track) : nullptr;
    auto* Clip = Asset ? Asset->Get() : nullptr;
    const bool Loop = Track < 2 || (Skill && Unit.LoopsSkill(Spec.SkillClips[Track - 3]));
    int32 Ms = Skill ? ClockMs - Unit.SkillStartMs : Track >= 2 ? AttackMs : ClockMs;
    const bool Common = !Clip;
    const auto Group = FUnitMixer::GroupFor(Spec, Layer, Common);
    int32 Contact = Spec.ImpactMs;
    float Volume = 1.f;
    if (Layer == ELayer::Attack) ++Mixer->Fighting;
    if (Common)
    {
        if (Layer == ELayer::Run)
        {
            const auto* Infantry = Clips.Find(InfantrySoundDir());
            const auto* Steps = Infantry ? Infantry->Find(1) : nullptr;
            Clip = Steps ? Steps->Get() : nullptr;
        }
        else if (Layer == ELayer::Attack)
        {
            Ms += FUnitMixer::SharedContactMs - Contact;
            if (Ms < 0) return;
            Contact = FUnitMixer::SharedContactMs;
            const auto* Slot = Mixer->SharedClip(Group, Unit.Serial, Ms);
            Clip = Slot ? Slot->Clip.Get() : nullptr;
            Volume = Slot ? Slot->Volume : 1.f;
        }
        if (!Clip) return;
    }
    float Rate = Mixer->Speed;
    int32 StepMs = 0;
    if (Loop)
    {
        if (Spec.Ends(Track).IsEmpty()) return;
        const int32 Duration = Spec.Ends(Track).Last();
        Ms = FMath::Max(0, Ms) % Duration;
        float Cadence = 1.f;
        if (Pose.Moving() && !Spec.Flying)
        {
            const float Cycle = Common ? Clip->GetDuration() : Duration * .001f;
            Ms = int32(Phase * Cycle * 1000);
            Cadence = FMath::Clamp(Pose.Cycles * BattleTime::Hz * Cycle, .5f, 2.f);
        }
        else if (Common)
        {
            Cadence = Clip->GetDuration() * 1000 / Duration;
            Ms = int32(Ms * Cadence);
        }
        if (Group == FUnitMixer::EGroup::Footsteps && Cadence > 1.f)
        {
            // Each half contains one footfall. Shorten the gaps at high cadence without
            // pitching up the boots. Seek relative to the contact in prepare_shieldman_audio.cjs.
            StepMs = FMath::RoundToInt(Clip->GetDuration() * 500.f);
            const int32 Lead = Common || Spec.Dir == InfantrySoundDir() ? 125 : 16;
            if (StepMs <= Lead) return;
            const int32 Footfall = Ms / StepMs * StepMs + Lead;
            Ms = Footfall + FMath::RoundToInt((Ms - Footfall) / Cadence);
        }
        else
            Rate *= Cadence;
    }
    if (Ms < 0 || Ms * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Unit.Serial, Ms, Rate, Layer, Group, UV, Loop, Contact, StepMs, INDEX_NONE, Volume);
}

void FUnitAudio::SubmitHit(const FCard& Card, const FSoldier& Unit, const FHitVisual& Hit, FVector2D UV)
{
    // Observe() already filters zero damage, periodic ticks and projectiles still in flight.
    if (!Hit.Event || Hit.AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    const bool Advanced = Card.BattleForm(Unit.Side, Unit.Form) == EUnitForm::Advanced;
    const auto* Sound = Mixer->HitClips[Advanced].Find(Card.Id);
    if (!Sound || Hit.AgeMs * .001f >= Sound->Clip->GetDuration()) return;
    // The visible reaction combines simultaneous hits, including any critical strike.
    constexpr float NormalHitScale = .85f;
    const float Volume = Sound->Volume * (Hit.Critical ? 1.f : NormalHitScale);
    Mixer->Queue(Sound->Clip.Get(), Unit.Serial, Hit.AgeMs, Mixer->Speed, FUnitMixer::ELayer::Hit,
                 FUnitMixer::EGroup::None, UV, false, 0, 0, Hit.Event->ContactMs(), Volume);
}

void FUnitAudio::SubmitDeploy(const FSoldier& Unit, int32 AgeMs, FVector2D UV)
{
    // Only a directly placed unit has a card arrival without a camp, tower or revival.
    if (Unit.HandStars < 0 || Unit.Home >= 0 || Unit.SpawnCamp >= 0 || Unit.OnTower() ||
        Unit.Raised() || Unit.AI.Revived || Unit.Oni.Clone() || AgeMs < 0 ||
        UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    const auto& Sound = Mixer->LifeSound(FUnitMixer::ELifeSound::Deploy);
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Unit.Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::LifeEvent,
                 FUnitMixer::EGroup::LifeEvent, UV, false, 0, 0, Unit.AI.Born * BattleTime::Ms, Sound.Volume);
}

void FUnitAudio::SubmitCampSpawn(const FSoldier& Unit, int32 AgeMs, FVector2D UV)
{
    // Only soldiers recruited from a camp (regular, temporary, or expired on its final wave).
    if ((Unit.Home < 0 && Unit.SpawnCamp < 0) || Unit.OnTower() ||
        Unit.Raised() || Unit.AI.Revived || Unit.Oni.Clone() || AgeMs < 0 ||
        UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    const auto& Sound = Mixer->BuildingClips[int32(FUnitMixer::EBuildingSound::CampSpawn)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Unit.Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::LifeEvent,
                 FUnitMixer::EGroup::LifeEvent, UV, false, 0, 0, Unit.AI.Born * BattleTime::Ms, Sound.Volume);
}

void FUnitAudio::SubmitDeployVoice(const FUnitSpec& Spec, const FSoldier& Unit, int32 AgeMs, FVector2D UV)
{
    using EV = FUnitMixer::EDeployVoice;
    // Both base and advanced forms share the entrance voice (Archmage/Astrologer 1007, Angel/Seraph 1008).
    const EV Slot = Spec.Id == 1007 ? EV::Archmage : Spec.Id == 1008 ? EV::Angel : EV::Count;
    if (Slot == EV::Count || Unit.OnTower() || Unit.Raised() || Unit.AI.Revived || Unit.Oni.Clone() ||
        AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    const auto& Sound = Mixer->DeployVoices[int32(Slot)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f) return;
    const int32 BornMs = Unit.AI.Born * BattleTime::Ms;
    const auto* Existing = Mixer->Voices.FindByPredicate([&](const FUnitMixer::FVoice& V) {
        return V.Cue.Serial == Unit.Serial && V.Cue.Layer == FUnitMixer::ELayer::Voice &&
               V.Cue.Clip == Clip && V.Cue.HitTime == BornMs;
    });
    if (Existing ? (Existing->RealAge >= Clip->GetDuration()) : (AgeMs * .001f >= Clip->GetDuration()))
        return;
    // Keep natural human voice pitch/speed regardless of battle speed multiplier.
    Mixer->Queue(Clip, Unit.Serial, AgeMs, 1.f, FUnitMixer::ELayer::Voice,
                 FUnitMixer::EGroup::None, UV, false, 0, 0, BornMs, Sound.Volume);
}

void FUnitAudio::SubmitBuildingUpgrade(const FTile& Site, int32 Serial, float UpgradeAge, FVector2D UV, bool IsTower)
{
    // Only the live level transition starts the effect. Loading an upgraded site has no upgrade age.
    if (UpgradeAge < 0.f) return;
    const auto Slot = IsTower ? FUnitMixer::EBuildingSound::TowerUpgrade : FUnitMixer::EBuildingSound::MineUpgrade;
    const auto& Entry = Mixer->BuildingClips[int32(Slot)];
    auto* Upgrade = Entry.Clip.Get();
    if (!Upgrade || Entry.Volume <= 0.f || UpgradeAge >= Upgrade->GetDuration()) return;
    const int32 UpgradeKey = FMath::Max(0, Site.BuiltTick) * 16 + Site.Level;
    Mixer->Queue(Upgrade, Serial, FMath::RoundToInt(UpgradeAge * 1000), Mixer->Speed,
                 FUnitMixer::ELayer::LifeEvent, FUnitMixer::EGroup::LifeEvent, UV, false, 0, 0, UpgradeKey, Entry.Volume);
}

void FUnitAudio::SubmitConstructionAudio(int32 Serial, int32 BuiltTick, float Age, float Progress,
                                         FVector2D UV, float CompletionAge)
{
    using ELayer = FUnitMixer::ELayer;
    using EGroup = FUnitMixer::EGroup;
    using EBS = FUnitMixer::EBuildingSound;
    const bool Completed = CompletionAge >= 0.f;
    const float LandingAge = Completed ? CompletionAge : Age;
    const auto& LandingSlot = Mixer->BuildingClips[int32(Completed ? EBS::TowerComplete : EBS::TowerPlace)];
    auto* Landing = LandingSlot.Clip.Get();
    if (Landing && LandingSlot.Volume > 0.f && LandingAge < Landing->GetDuration())
        Mixer->Queue(Landing, Serial, FMath::RoundToInt(LandingAge * 1000), Mixer->Speed, ELayer::LifeEvent,
                     EGroup::LifeEvent, UV, false, 0, 0, BuiltTick, LandingSlot.Volume);

    if (Progress >= 1.f) return;
    const auto Stroke = FTowerBuildStroke::Sample(Age, Progress);
    if (!Stroke.Index || Stroke.Opacity <= 0) return;
    // Keep the placement tail audible under the first taps.
    const int32 Take = (Stroke.Index - 1) % 3;
    const auto& HammerSlot = Mixer->BuildingClips[int32(EBS::TowerBuild1) + Take];
    auto* Hammer = HammerSlot.Clip.Get();
    if (Hammer && HammerSlot.Volume > 0.f && Stroke.Elapsed < Hammer->GetDuration())
        Mixer->Queue(Hammer, Serial, FMath::RoundToInt(Stroke.Elapsed * 1000), Mixer->Speed, ELayer::Hammer,
                     EGroup::None, UV, false, 0, 0, Stroke.Index, HammerSlot.Volume);
}

void FUnitAudio::SubmitTower(const FTile& Site, float Age, float Progress, FVector2D UV,
                             float CompletionAge, float UpgradeAge)
{
    if (Site.Site != ESite::Tower || Site.HP <= 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    // Relocation keeps the token. Negative IDs keep towers separate from soldiers and the crowd bed.
    const int32 Serial = Site.Garrisoned() ? Site.TowerState.GuardSerial : -4 - Site.TowerState.SaleToken;
    if (Site.Level >= 2)
        return SubmitBuildingUpgrade(Site, Serial, UpgradeAge, UV, true);
    if (Site.Level != 1 || Site.BuiltTick < 0 || Site.TowerState.GMPlaced || Age < 0) return;
    SubmitConstructionAudio(Serial, Site.BuiltTick, Age, Progress, UV, CompletionAge);
}

void FUnitAudio::SubmitCamp(const FTile& Site, int32 Cell, float Age, float Progress, FVector2D UV,
                            float CompletionAge)
{
    if (!Site.TemporaryCamp() || Site.CastleCamp() || Site.HP <= 0 || Cell < 0 ||
        Site.BuiltTick < 0 || Age < 0.f || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    // Separate from soldiers (>= 0), crowd (-3), towers (-4 - SaleToken), mines (-1000000 - Cell),
    // building hits (-1500000 - Cell) and destroys (-1600000 - Cell).
    constexpr int32 CampSerialBase = -1100000;
    SubmitConstructionAudio(CampSerialBase - Cell, Site.BuiltTick, Age, Progress, UV, CompletionAge);
}

void FUnitAudio::SubmitMine(const FTile& Site, int32 Cell, float Age, float UpgradeAge, FVector2D UV)
{
    if (Site.Site != ESite::Mine || Site.HP <= 0 || Cell < 0 ||
        UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1)
        return;
    // Keep mines separate from soldiers (>= 0), crowd ambience (-3), and towers (-4 - SaleToken).
    constexpr int32 MineSerialBase = -1000000;
    const int32 Serial = MineSerialBase - Cell;
    if (Site.Level >= 2)
        return SubmitBuildingUpgrade(Site, Serial, UpgradeAge, UV, false);
    if (Site.Level != 1 || Site.BuiltTick < 0 || Age < 0.f) return;
    const auto& PlacementSlot = Mixer->BuildingClips[int32(FUnitMixer::EBuildingSound::MinePlace)];
    auto* Placement = PlacementSlot.Clip.Get();
    if (Placement && PlacementSlot.Volume > 0.f && Age < Placement->GetDuration())
        Mixer->Queue(Placement, Serial, FMath::RoundToInt(Age * 1000), Mixer->Speed,
                     FUnitMixer::ELayer::LifeEvent, FUnitMixer::EGroup::LifeEvent, UV, false, 0, 0, Site.BuiltTick, PlacementSlot.Volume);
}

void FUnitAudio::SubmitFireball(const FFireballShot& Shot, int32 NowMs, FVector2D UV)
{
    const int32 AgeMs = NowMs - Shot.Launch * BattleTime::Ms;
    if (AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const auto& Sound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::FireballRelease)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Shot.Owner.Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                 FUnitMixer::EGroup::Spell, UV, false, 0, 0, Shot.Launch * BattleTime::Ms, Sound.Volume);
}

void FUnitAudio::SubmitMeteor(const FMeteorShot& Shot, int32 NowMs, FVector2D UV)
{
    if (Shot.Cell < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const int32 LaunchMs = Shot.Launch * BattleTime::Ms;
    const int32 ContactMs = Shot.Contact * BattleTime::Ms;
    // Each meteor in a volley or bombardment needs its own stable IDs outside soldiers, towers, and mines.
    const uint32 Key = uint32(Shot.Launch) * 2654435761u ^ uint32(Shot.Cell) * 2246822519u ^
                       uint32(Shot.FrostSerial) * 3266489917u ^ uint32(Shot.Owner.Serial + 17) * 668265263u;
    const int32 Offset = int32(Key % 500000000u);

    const int32 FallAgeMs = NowMs - LaunchMs;
    const auto& FallSound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::MeteorRelease)];
    if (auto* FallClip = FallSound.Clip.Get();
        FallClip && FallSound.Volume > 0.f && FallAgeMs >= 0 && NowMs < ContactMs + 20 &&
        FallAgeMs * .001f < FallClip->GetDuration())
    {
        const int32 FallSerial = -2000000 - Offset;
        Mixer->Queue(FallClip, FallSerial, FallAgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                     FUnitMixer::EGroup::Spell, UV, false, 0, 0, LaunchMs, FallSound.Volume);
    }

    const int32 ImpactAgeMs = NowMs - ContactMs;
    const auto& ImpactSound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::MeteorImpact)];
    if (auto* ImpactClip = ImpactSound.Clip.Get();
        ImpactClip && ImpactSound.Volume > 0.f && ImpactAgeMs >= 0 &&
        ImpactAgeMs * .001f < ImpactClip->GetDuration())
    {
        const int32 ImpactSerial = -502000000 - Offset;
        Mixer->Queue(ImpactClip, ImpactSerial, ImpactAgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                     FUnitMixer::EGroup::Spell, UV, false, 0, 0, ContactMs, ImpactSound.Volume);
    }
}

void FUnitAudio::SubmitBuildingHit(int32 Cell, const FHitVisual& Hit, FVector2D UV)
{
    SubmitBuildingHit(Cell, Hit, UV, false);
}

void FUnitAudio::SubmitBuildingHit(int32 Cell, const FHitVisual& Hit, FVector2D UV, bool IsCastle)
{
    if (Cell < 0 || !Hit.Event || Hit.AgeMs < 0)
        return;
    const double MinUV = IsCastle ? -.12 : 0.0;
    const double MaxUV = IsCastle ? 1.12 : 1.0;
    if (UV.X < MinUV || UV.X > MaxUV || UV.Y < MinUV || UV.Y > MaxUV)
        return;
    const FVector2D ClampedUV = IsCastle
        ? FVector2D(FMath::Clamp(UV.X, 0.0, 1.0), FMath::Clamp(UV.Y, 0.0, 1.0))
        : UV;
    const auto& Sound = Mixer->BuildingClips[int32(FUnitMixer::EBuildingSound::BuildingHit)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || Hit.AgeMs * .001f >= Clip->GetDuration()) return;
    constexpr float NormalHitScale = .85f;
    const float Volume = Sound.Volume * (Hit.Critical || IsCastle ? 1.f : NormalHitScale);
    const float PriorityBoost = IsCastle ? .7f : 0.f;
    const int32 Serial = -1500000 - Cell;
    Mixer->Queue(Clip, Serial, Hit.AgeMs, Mixer->Speed, FUnitMixer::ELayer::Hit,
                 FUnitMixer::EGroup::None, ClampedUV, false, 0, 0, Hit.Event->ContactMs(), Volume, PriorityBoost);
}

void FUnitAudio::SubmitBuildingDestroy(int32 Cell, float CollapseAge, int32 CollapseKey, FVector2D UV, bool IsCastle)
{
    if (Cell < 0 || CollapseAge < 0.f)
        return;
    const double MinUV = IsCastle ? -.12 : 0.0;
    const double MaxUV = IsCastle ? 1.12 : 1.0;
    if (UV.X < MinUV || UV.X > MaxUV || UV.Y < MinUV || UV.Y > MaxUV)
        return;
    const FVector2D ClampedUV = IsCastle
        ? FVector2D(FMath::Clamp(UV.X, 0.0, 1.0), FMath::Clamp(UV.Y, 0.0, 1.0))
        : UV;
    const auto& Sound = Mixer->BuildingClips[int32(FUnitMixer::EBuildingSound::BuildingDestroy)];
    auto* Clip = Sound.Clip.Get();
    const int32 AgeMs = FMath::RoundToInt(CollapseAge * 1000.f);
    if (!Clip || Sound.Volume <= 0.f || AgeMs < 0 || AgeMs * .001f >= Clip->GetDuration())
        return;
    constexpr int32 DestroySerialBase = -1600000;
    const int32 Serial = DestroySerialBase - Cell;
    const float PriorityBoost = IsCastle ? 1.5f : .8f;
    Mixer->Queue(Clip, Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::LifeEvent,
                 FUnitMixer::EGroup::LifeEvent, ClampedUV, false, 0, 0, CollapseKey, Sound.Volume, PriorityBoost);
}

void FUnitAudio::SubmitBlizzard(const FBlizzard& Storm, int32 NowMs, FVector2D UV)
{
    const int32 AgeMs = NowMs - Storm.Release * BattleTime::Ms;
    const int32 StopTick = Storm.Stopped == INDEX_NONE ? Storm.End : Storm.Stopped;
    if (AgeMs < 0 || StopTick <= Storm.Release || NowMs >= StopTick * BattleTime::Ms)
        return;
    if (UV.X < -.15 || UV.X > 1.15 || UV.Y < -.15 || UV.Y > 1.15)
        return;
    const auto& Sound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::BlizzardLoop)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f) return;
    const FVector2D ClampedUV(FMath::Clamp(UV.X, 0.0, 1.0), FMath::Clamp(UV.Y, 0.0, 1.0));
    constexpr int32 BlizzardSerial = -2;
    const int32 Existing = Mixer->Candidates.IndexOfByPredicate([](const FUnitMixer::FCue& C) {
        return C.Group == FUnitMixer::EGroup::Blizzard;
    });
    if (Existing != INDEX_NONE)
    {
        auto& Cue = Mixer->Candidates[Existing];
        if (FUnitMixer::ScreenWeight(ClampedUV) > FUnitMixer::ScreenWeight(Cue.UV))
            Cue.UV = ClampedUV;
        return;
    }
    Mixer->Queue(Clip, BlizzardSerial, 0, Mixer->Speed, FUnitMixer::ELayer::Ambience,
                 FUnitMixer::EGroup::Blizzard, ClampedUV, true, 0, 0, INDEX_NONE, Sound.Volume);
}

void FUnitAudio::SubmitCavalryCharge(const FUnitSpec& Spec, const FSoldier& Unit, int32 ClockMs, FVector2D UV)
{
    // Heavy Cavalry and Royal Cavalry (1006 base/advanced) both trigger charge via SkillSlot 5 with ChargeFinish == false.
    if (Spec.Id != 1006 || !Spec.Charged(Unit.ChargeTicks) || Unit.SkillSlot != 5 || Unit.ChargeFinish)
        return;
    const int32 AgeMs = ClockMs - Unit.SkillStartMs;
    if (AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const auto& Sound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::CavalryChargeStart)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Unit.Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                 FUnitMixer::EGroup::Spell, UV, false, 0, 0, Unit.SkillStartMs, Sound.Volume);
}

void FUnitAudio::SubmitHeal(const FSoldier& Unit, int32 NowMs, FVector2D UV)
{
    if (Unit.HealAudioAt < 0) return;
    const int32 HealMs = Unit.HealAudioAt * BattleTime::Ms;
    const int32 AgeMs = NowMs - HealMs;
    if (AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const auto& Sound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::UnitHeal)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Unit.Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                 FUnitMixer::EGroup::Heal, UV, false, 0, 0, HealMs, Sound.Volume);
}

void FUnitAudio::SubmitShield(const FSoldier& Unit, int32 NowMs, FVector2D UV)
{
    if (!Unit.WardEffectAt.IsSet()) return;
    const int32 WardMs = (*Unit.WardEffectAt) * BattleTime::Ms;
    const int32 AgeMs = NowMs - WardMs;
    if (AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const auto& Sound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::UnitShield)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Unit.Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                 FUnitMixer::EGroup::Shield, UV, false, 0, 0, WardMs, Sound.Volume);
}

void FUnitAudio::SubmitPriestSmite(const FImpact& Impact, int32 NowMs, FVector2D UV)
{
    if (!Impact.Smite || Impact.To < 0) return;
    const int32 ContactMs = Impact.ContactMs();
    const int32 AgeMs = NowMs - ContactMs;
    if (AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const auto& Sound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::PriestSmite)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    constexpr int32 SmiteSerialBase = -1700000;
    Mixer->Queue(Clip, SmiteSerialBase - Impact.To, AgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                 FUnitMixer::EGroup::Spell, UV, false, 0, 0, ContactMs, Sound.Volume);
}

void FUnitAudio::SubmitBomberExplosion(const FTerminalAttack& Event, int32 NowMs, FVector2D UV)
{
    const int32 DetonationMs = Event.Tick * BattleTime::Ms;
    const int32 AgeMs = NowMs - DetonationMs;
    if (AgeMs < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const auto& Sound = Mixer->SpellClips[int32(FUnitMixer::ESpellSound::BomberExplosion)];
    auto* Clip = Sound.Clip.Get();
    if (!Clip || Sound.Volume <= 0.f || AgeMs * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Event.Unit.Serial, AgeMs, Mixer->Speed, FUnitMixer::ELayer::Skill,
                 FUnitMixer::EGroup::Spell, UV, false, 0, 0, DetonationMs, Sound.Volume);
}

void FUnitAudio::SubmitShatter(const FUnitDeath& Death, int32 AgeMs, FVector2D UV)
{
    const int32 Ms = AgeMs - FDeathBurst::StartMs;
    if (Ms < 0 || UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1) return;
    const auto& DeathSlot = Mixer->LifeSound(FUnitMixer::ELifeSound::Death);
    auto* Clip = DeathSlot.Clip.Get();
    if (!Clip || DeathSlot.Volume <= 0.f || Ms * .001f >= Clip->GetDuration()) return;
    Mixer->Queue(Clip, Death.Unit.Serial, Ms, Mixer->Speed, FUnitMixer::ELayer::LifeEvent,
                 FUnitMixer::EGroup::LifeEvent, UV, false, 0, 0, Death.ContactMs + FDeathBurst::StartMs, DeathSlot.Volume);
}

void FUnitAudio::EndFrame(AActor& Owner)
{
    Mixer->Resolve(Owner.GetWorld()->GetDeltaSeconds(), OptimizeUnitAudio());
    for (auto& Voice : Mixer->Voices)
    {
        const auto& Cue = Voice.Cue;
        if (Cue.Previous != INDEX_NONE) continue;
        auto* Audio = NewObject<UAudioComponent>(&Owner);
        Audio->bAutoActivate = false;
        Audio->bAutoDestroy = true;
        Audio->bStopWhenOwnerDestroyed = true;
        Audio->bAllowSpatialization = false;
        Audio->SetSound(Cue.Clip);
        Audio->SetVolumeMultiplier(Voice.Gain);
        Audio->SetPitchMultiplier(Cue.Rate);
        Audio->RegisterComponent();
        if (Cue.Clip->bLooping)
            Audio->FadeIn(.08f);
        else
            Audio->Play(Cue.StartMs() * .001f);
        Voice.Player = Audio;
#if !UE_BUILD_SHIPPING
        if (Cue.Layer == FUnitMixer::ELayer::Hit)
        {
            static TWeakObjectPtr<AActor> LastTable;
            if (LastTable.Get() != &Owner)
            {
                LastTable = &Owner;
                UE_LOG(LogTemp, Display, TEXT("First unit hit sound %s serial=%d age=%d ms gain=%.3f"),
                       *Cue.Clip->GetName(), Cue.Serial, Cue.Ms, Voice.Gain);
            }
        }
#endif
        UE_LOG(LogTemp, Verbose, TEXT("Unit sound %s serial=%d offset=%d ms rate=%.2f gain=%.3f voices=%d visible=%d age=%d ms"),
               *Cue.Clip->GetPathName(), Cue.Serial, Cue.StartMs(), Cue.Rate, Voice.Gain, Mixer->Voices.Num(), Mixer->Visible, Cue.Ms);
    }
}
}

#if WITH_DEV_AUTOMATION_TESTS
namespace ZGame
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZUnitAudioTest, "ZGame.Landscape.UnitAudio",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZUnitAudioTest::RunTest(const FString&)
{
    FBattle Game;
    if (!Game.Load()) return false;
    const auto* Rider = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 2007; });
    if (!Rider || Rider->SkillClips.Num() != 1) return false;
    const auto& Spell = Rider->SkillClips[0];
    TestTrue(TEXT("Traits share the gesture"), Spell.Slots.Contains(5) && Spell.Slots.Contains(6) && !Spell.Loop);
    TestEqual(TEXT("Blade contact on first arc"), Rider->ImpactMs, 360);
    if (!TestTrue(TEXT("Release pose exists"), Spell.Ends.IsValidIndex(13))) return false;
    TestEqual(TEXT("Sword sparks"), Spell.Ends[12], 940);

    FUnitAudio Audio;
    Audio.Load(Game);
    const auto* Reaper = Game.NeutralUnits.FindByPredicate([](const FCard& C) { return C.Id == 2011; });
    if (!Reaper || !Reaper->Frames[1].IsValidIndex(7) || !Reaper->Frames[2].IsValidIndex(6)) return false;
    const auto* ReaperBank = Audio.Clips.Find(Reaper->Dir);
    if (!TestTrue(TEXT("Grim Reaper has glide and strike sounds"),
        ReaperBank && ReaperBank->Num() == 2 && ReaperBank->Contains(1) && ReaperBank->Contains(2))) return false;
    const auto* Glide = ReaperBank->FindChecked(1).Get();
    TestTrue(TEXT("Grim Reaper glide cue matches the shared run cycle"),
        Glide->GetName() == Reaper->Action(1) && Glide->NumChannels == 1 && !Glide->bLooping &&
        FMath::RoundToInt(Glide->GetDuration() * 1000) == Reaper->Frames[1].Last());
    const auto* Scythe = ReaperBank->FindChecked(2).Get();
    TestTrue(TEXT("Scythe contact and mono cue follow the shared attack"),
        Reaper->Spec(EUnitForm::Advanced).Dir == Reaper->Dir && Reaper->Frames[2][5] == Reaper->ImpactMs &&
        Reaper->ImpactMs == 300 && Scythe->NumChannels == 1 && !Scythe->bLooping &&
        FMath::RoundToInt(Scythe->GetDuration() * 1000) == Reaper->Frames[2].Last());
    const auto* Oni = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 2010; });
    if (!Oni || !Oni->Frames[2].IsValidIndex(6)) return false;
    const auto* OniBank = Audio.Clips.Find(Oni->Dir);
    if (!TestTrue(TEXT("Oni has a single attack cue"), OniBank && OniBank->Num() == 1 && OniBank->Contains(2)))
        return false;
    const auto* Slash = OniBank->FindChecked(2).Get();
    TestTrue(TEXT("Oni cue matches the first contact and the entire strike"),
        Oni->Frames[2][5] == Oni->ImpactMs && Oni->ImpactMs == 189 && Slash->NumChannels == 1 &&
        FMath::RoundToInt(Slash->GetDuration() * 1000) == Oni->Frames[2].Last());
    const auto& General = Oni->Spec(EUnitForm::Advanced);
    const auto* GeneralBank = Audio.Clips.Find(General.Dir);
    if (!TestTrue(TEXT("General has a stride and two different swings"),
        GeneralBank && GeneralBank->Num() == 3 && General.SteelOffset.IsSet())) return false;
    for (int32 K : {1, 2, General.SteelTrack()})
    {
        if (!TestTrue(*General.Action(K), GeneralBank->Contains(K))) return false;
        const auto* Sound = GeneralBank->FindChecked(K).Get();
        TestEqual(TEXT("Cue matches pose"), Sound->GetName(), General.Action(K));
        TestEqual(TEXT("General mono"), Sound->NumChannels, 1);
        TestEqual(TEXT("General cue duration"), FMath::RoundToInt(Sound->GetDuration() * 1000), General.Ends(K).Last());
    }
    auto* Bank = Audio.Clips.Find(Rider->Dir);
    if (!Bank || Bank->Num() != 4) return false;
    for (int32 K = 0; K < 4; ++K)
    {
        if (!TestTrue(*Rider->Action(K), Bank->Contains(K))) return false;
        const auto* Sound = Bank->FindChecked(K).Get();
        TestEqual(*Rider->Action(K), Sound->NumChannels, 1);
        const int32 Ms = FMath::RoundToInt(Sound->GetDuration() * 1000);
        TestEqual(*Rider->Action(K), Ms, K == 3 ? 1099 : Rider->Ends(K).Last());
    }
    const auto& Commander = Rider->Spec(EUnitForm::Advanced);
    TestEqual(TEXT("Dark commander has its own clips"), Commander.Dir, FString(TEXT("death_knight_v2")));
    TestEqual(TEXT("Forward blade contact"), Commander.ImpactMs, 200);
    if (Commander.SkillClips.Num() != 1) return false;
    const auto& Raise = Commander.SkillClips[0];
    TestTrue(TEXT("Both traits raise the sword"), Raise.Slots.Contains(5) && Raise.Slots.Contains(6) && !Raise.Loop);
    if (!TestTrue(TEXT("Raised sword pose exists"), Raise.Ends.IsValidIndex(12))) return false;
    TestEqual(TEXT("Sword upright"), Raise.Ends[11], 910);
    const auto* AdvancedBank = Audio.Clips.Find(Commander.Dir);
    if (!TestTrue(TEXT("Commander has gallop and slash audio"), AdvancedBank && AdvancedBank->Num() == 2))
        return false;
    for (int32 K : {1, 2})
    {
        if (!TestTrue(*Commander.Action(K), AdvancedBank->Contains(K))) return false;
        const auto* Sound = AdvancedBank->FindChecked(K).Get();
        TestEqual(*Commander.Action(K), Sound->NumChannels, 1);
        TestEqual(*Commander.Action(K), FMath::RoundToInt(Sound->GetDuration() * 1000), Commander.Ends(K).Last());
    }
    auto* Run = Bank->FindChecked(1).Get();
    auto* Hit = Bank->FindChecked(2).Get();
    auto* Trait = Bank->FindChecked(3).Get();
    auto& Mix = *Audio.Mixer;
    using ELayer = FUnitMixer::ELayer;
    using EGroup = FUnitMixer::EGroup;
    const FVector2D Center(.5, .5);
    auto Has = [&](int32 Serial) {
        return Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Serial == Serial; });
    };
    FSoldier Soldier{};
    FMarchPose Pose;
    auto Submit = [&](const FUnitSpec& Spec, int32 Serial, int32 Track, int32 Ms, FVector2D UV) {
        Soldier.Serial = Serial;
        Soldier.SkillSlot = Spec.IsSkillTrack(Track) ? 5 : 0;
        Audio.Submit(Spec, Soldier, 1, Pose, Track, Ms, Ms, 0, UV);
    };
    // Exercise enabled tracks without changing global console settings.
    Mix.PlayRun = true;
    Mix.PlayMelee = true;
    Mix.Begin(1, 1, 11);
    Submit(*Rider, 10, 1, 0, Center);
    Submit(Commander, 11, 1, 0, {.1, .5});
    Submit(General, 12, 1, 0, Center);
    Submit(*Rider, 13, 3, 0, {1.1, .5});
    Mix.Resolve(.03f);
    TestTrue(TEXT("Focus wins the shared hoof track, armor remains and offscreen spells do not duck"),
        Mix.Visible == 3 && Mix.Voices.Num() == 2 && Has(11) && Has(12) && Mix.Duck == 0);

    Mix.Begin(1, 1, INDEX_NONE);
    Submit(*Oni, 14, 2, 40, {.55, .5});
    Submit(General, 15, General.SteelTrack(), 80, Center);
    Submit(*Oni, 16, 2, 40, {.05, .5});
    Submit(*Oni, 17, 2, 200, Center);
    Mix.Resolve(.03f);
    TestTrue(TEXT("Merge nearby swords only, preserving distant and staggered hits and classifying attack2"),
        Mix.Voices.Num() == 3 && !Has(14) && Has(15) && Has(16) && Has(17) && Mix.Duck == 0);
    Mix.Begin(2, 1, INDEX_NONE);
    Submit(*Oni, 14, 2, 90, Center);
    Submit(General, 15, General.SteelTrack(), 60, Center);
    Mix.Resolve(.03f);
    TestTrue(TEXT("No late tail or hit-stop retrigger after compaction, update speed"),
        Mix.Voices.Num() == 1 && Has(15) && Mix.Voices[0].Cue.Previous != INDEX_NONE && Mix.Voices[0].Cue.Rate == 2);

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Submit(*Rider, 10, 0, 0, Center);
    Submit(*Rider, 11, 1, 0, Center);
    Submit(*Rider, 12, 2, 0, Center);
    // Stay at the solo mix threshold here. The saturated scene below tests crowd attenuation.
    for (int32 I = 0; I < 5; ++I)
        Submit(*Rider, 20 + I, 3, 0, Center);
    Mix.Resolve(.03f);
    if (!TestTrue(TEXT("A single trait mutes idle, stable tie break"),
        Mix.Voices.Num() == 3 && Has(20) && !Has(10) && Mix.Voices[0].Cue.Layer == ELayer::Trait)) return false;
    TestEqual(TEXT("Ducked strike"), Mix.Voices[1].Gain, .25f, .0001f);
    TestEqual(TEXT("Ducked stride"), Mix.Voices[2].Gain, .08f, .0001f);
    for (int32 Frame = 1; Frame <= 2; ++Frame)
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Submit(*Rider, 12, 2, Frame * 100, Center);
        Mix.Resolve(.2f);
        if (!TestTrue(TEXT("Strike continues during release"), Mix.Voices.Num() == 1 && Has(12))) return false;
        TestEqual(TEXT("Continuing attack recovers over 400 ms"), Mix.Voices[0].Gain, Frame == 1 ? .4f : .55f, .0001f);
    }

    // Synthetic skill assignments stress all budgets with the existing mono clips.
    Audio.Stop();
    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        Mix.Begin(1, 1, INDEX_NONE);
        const int32 Ms = Frame * 30;
        Mix.Queue(Run, 1, Ms, 1, ELayer::Run, EGroup::Hooves, Center, true);
        Mix.Queue(GeneralBank->FindChecked(1).Get(), 2, Ms, 1, ELayer::Run, EGroup::Armor, Center, true);
        for (int32 I = 0; I < 65; ++I)
            Submit(*Rider, 100 + I, 2, Ms, {.2 + (I % 3) * .3, .5});
        Mix.Queue(OniBank->FindChecked(2).Get(), 3, Ms, 1, ELayer::Skill, EGroup::None, Center, false);
        Mix.Queue(GeneralBank->FindChecked(2).Get(), 4, Ms, 1, ELayer::Skill, EGroup::None, Center, false);
        Mix.Queue(Trait, 5, Ms, 1, ELayer::Trait, EGroup::None, Center, false);
        if (Frame)
            Mix.Queue(ReaperBank->FindChecked(2).Get(), 6, 0, 1, ELayer::Trait, EGroup::None, Center, false);
        Mix.Resolve(.3f);
        TestTrue(TEXT("Eight slots, late trait replaces a running voice in the same frame"),
            Mix.Voices.Num() == 8 && Has(1) && Has(2) == !Frame && Has(6) == bool(Frame) &&
            Has(3) && Has(4) && Has(5) && Has(100) && Has(101) && Has(102) && Mix.Distance == 1.f);
    }
    Audio.Stop();
    TestTrue(TEXT("Stop clears voices, ducking and one-shot history"),
        Mix.Voices.IsEmpty() && Mix.Shots.IsEmpty() && Mix.Duck == 0);
    Mix.Begin(1, .5f, INDEX_NONE);
    Submit(*Rider, 100, 2, 160, {0, .5});
    Mix.Resolve(.3f);
    if (!TestTrue(TEXT("Resume from pose at the edge in overview"), Mix.Voices.Num() == 1 &&
        Mix.Voices[0].Cue.Clip == Hit && Mix.Voices[0].Cue.Ms == 160)) return false;
    TestEqual(TEXT("Edge and overview attenuation"), Mix.Voices[0].Gain, .55f * .4f * .65f, .0001f);
    Mix.Begin(1, 1, INDEX_NONE);
    Submit(*Rider, 100, 2, 0, Center);
    Mix.Resolve(.3f);
    TestTrue(TEXT("A fresh attack from the same soldier can start"), Mix.Voices.Num() == 1 &&
        Mix.Voices[0].Cue.Previous == INDEX_NONE && FMath::IsNearlyEqual(Mix.Voices[0].Gain, .55f));
    Mix.Begin(1, 1, INDEX_NONE);
    Mix.Resolve(.03f);
    TestTrue(TEXT("Removal releases every voice"), Mix.Voices.IsEmpty());

    Mix.Begin(1, 1, INDEX_NONE);
    Submit(*Reaper, 101, 1, 2000, Center);
    Mix.Resolve(.03f);
    TestTrue(TEXT("Grim Reaper glide uses authored track wrapped to run cycle"),
        Mix.Voices.Num() == 1 && Has(101) && Mix.Voices[0].Cue.Clip == Glide &&
        Mix.Voices[0].Cue.Layer == ELayer::Run && Mix.Voices[0].Cue.Group == EGroup::Wings &&
        Mix.Voices[0].Cue.Ms == 2000 % Reaper->Frames[1].Last() && Mix.Voices[0].Cue.Rate == 1.f);
    Audio.Stop();

    int32 Loaded = 0;
    for (const auto& Pair : Mix.Shared)
        for (const auto& Sound : Pair)
            if (Sound.Clip.IsValid()) ++Loaded;
    if (!TestEqual(TEXT("Ten strikes, melee, death and deployment loaded"), Loaded, 13)) return false;
    const auto* Shatter = Mix.LifeSound(FUnitMixer::ELifeSound::Death).Clip.Get();
    const auto* Deploy = Mix.LifeSound(FUnitMixer::ELifeSound::Deploy).Clip.Get();
    if (!TestTrue(TEXT("Death pop is a short mono one-shot"), Shatter &&
        !Shatter->bLooping && Shatter->NumChannels == 1 && Shatter->GetDuration() > 0.f))
        return false;
    if (!TestTrue(TEXT("Deployment is a configured mono one-shot"), Deploy &&
        !Deploy->bLooping && Deploy->NumChannels == 1 && Deploy->GetDuration() > 0.f))
        return false;
    {
        const auto Parsed = ParseBattleAudioRules(TEXT(R"({
            "ok_sfx":{"folder":"battle_sfx","sound":"unit_shatter","volume":80},
            "ok_bld":{"folder":"buildings/CommonWav","sound":"mine_place","volume":100},
            "ok_ui":{"folder":"ui/sfx","sound":"card_merge","volume":90},
            "ok_bgm":{"folder":"music","sound":"CastleSiege_Battle_Loop","volume":35},
            "mute_zero":{"folder":"battle_sfx","sound":"unit_shatter","volume":0},
            "mute_empty":{"folder":"battle_sfx","sound":"","volume":100},
            "bad_dir":{"folder":"preview_sfx","sound":"foo","volume":100},
            "bad_trav":{"folder":"../ui/sfx","sound":"foo","volume":100},
            "bad_name":{"folder":"battle_sfx","sound":"../unit_shatter","volume":100},
            "bad_vol":{"folder":"battle_sfx","sound":"unit_shatter","volume":101}
        })"));
        if (!TestTrue(TEXT("Valid battle audio folders accepted"),
            Parsed.Contains(TEXT("ok_sfx")) && Parsed.Contains(TEXT("ok_bld")) &&
            Parsed.Contains(TEXT("ok_ui")) && Parsed.Contains(TEXT("ok_bgm"))))
            return false;
        TestTrue(TEXT("Zero volume and empty sound are intentional mute rules"),
            Parsed.Contains(TEXT("mute_zero")) && Parsed[TEXT("mute_zero")].Sound.IsEmpty() &&
            Parsed.Contains(TEXT("mute_empty")) && Parsed[TEXT("mute_empty")].Sound.IsEmpty());
        TestFalse(TEXT("Unlisted folder rejected"), Parsed.Contains(TEXT("bad_dir")));
        TestFalse(TEXT("Traversal folder rejected"), Parsed.Contains(TEXT("bad_trav")));
        TestFalse(TEXT("Invalid sound name rejected"), Parsed.Contains(TEXT("bad_name")));
        TestFalse(TEXT("Out-of-range volume rejected"), Parsed.Contains(TEXT("bad_vol")));
    }
    const auto* Archer = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1003; });
    const auto* Pikeman = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1002; });
    const auto* Knight = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1006; });
    if (!Archer || !Pikeman || !Knight) return false;
    for (const auto* Unit : {Archer, Pikeman})
    {
        Audio.Stop();
        Mix.Begin(1, 1, INDEX_NONE);
        Submit(*Unit, 1, 2, Unit->ImpactMs, Center);
        Mix.Resolve(.03f);
        const FString Path = FString(TEXT("/Game/B/battleunits")) / Unit->Dir / TEXT("sfx/attack.attack");
        if (!TestTrue(*FString::Printf(TEXT("Dedicated attack at contact: %s"), *Path),
            Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip->GetPathName() == Path &&
            Mix.Voices[0].Cue.Ms == Unit->ImpactMs && Mix.Voices[0].Cue.Clip->NumChannels == 1 &&
            FMath::RoundToInt(Mix.Voices[0].Cue.Clip->GetDuration() * 1000) == Unit->Ends(2).Last()))
            return false;
        AddInfo(FString::Printf(TEXT("Attack id=%d %s impact=%d ms"), Unit->Id, *Path, Unit->ImpactMs));
    }
    // Exercise the shared arrow pair with a unit that has no authored audio.
    FUnitSpec FallbackBow = *Archer;
    FallbackBow.Dir = TEXT("unvoiced_bow_test");
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Submit(FallbackBow, 1, 2, Archer->ImpactMs - 90, Center);
    Mix.Resolve(.03f);
    TestTrue(TEXT("The bow stays silent through the early windup"), Mix.Voices.IsEmpty());
    auto* FirstArrow = Mix.Shared[int32(EGroup::Arrow)][0].Clip.Get();
    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Submit(FallbackBow, 1, 2, Archer->ImpactMs + Frame * 30, Center);
        Submit(*Rider, 2, 2, Rider->ImpactMs + Frame * 30, {.3, .5});
        Mix.Resolve(.03f);
        TestTrue(TEXT("Arrow contact aligned, take held, rider keeps authored track"), Mix.Voices.Num() == 2 &&
            Mix.Voices[0].Cue.Clip == FirstArrow && Mix.Voices[0].Cue.Ms == 80 + Frame * 30 &&
            Mix.Voices[1].Cue.Clip == Hit && Mix.Voices[1].Cue.Ms == Rider->ImpactMs + Frame * 30);
    }
    Mix.Begin(1, 1, INDEX_NONE);
    Submit(FallbackBow, 1, 2, Archer->ImpactMs - 80, Center);
    Mix.Resolve(.03f);
    TestTrue(TEXT("A new volley can use the alternate take"), Mix.Voices.Num() == 1 &&
        Mix.Voices[0].Cue.Clip == Mix.Shared[int32(EGroup::Arrow)][1].Clip.Get());

    Audio.Stop();
    const auto* Infantry = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (!Infantry) return false;
    const auto* Swing = Audio.Clips.FindChecked(Infantry->Dir).FindChecked(2).Get();
    if (!TestTrue(TEXT("Shieldman uses the original 374 ms swing at the 80 ms hit frame"),
        Swing && Swing->GetPathName() == TEXT("/Game/B/battleunits/shieldman/sfx/shieldman_attack.shieldman_attack") &&
        !Swing->bLooping && Swing->NumChannels == 1 && FMath::RoundToInt(Swing->GetDuration() * 1000) == 374 &&
        Infantry->ImpactMs == 80)) return false;
    for (bool Optimized : {true, false})
    {
        Audio.Stop();
        Mix.PlayMelee = false;
        Mix.Begin(1, 1, INDEX_NONE);
        int32 Serial = 0;
        for (const auto* Card : {Infantry, Pikeman, Knight, Rider, Oni, Reaper})
            for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
            {
                const auto& Body = Card->Spec(Form);
                Submit(Body, ++Serial, 2, Body.ImpactMs, Center);
            }
        Submit(General, ++Serial, General.SteelTrack(), General.ImpactMs, Center);
        Submit(*Archer, 30, 2, Archer->ImpactMs, Center);
        Submit(*Rider, 31, 3, 0, Center);
        Mix.Resolve(.25f, Optimized);
        TestTrue(TEXT("Muted melee removes both forms, fallback strikes and attack2 but preserves arrows and traits"),
            Mix.Visible == Serial + 2 && Mix.Fighting == 1 && Mix.Voices.Num() == 2 && Has(30) && Has(31));
        Mix.Begin(1, 1, INDEX_NONE);
        for (int32 I = 0; I < 12; ++I) Submit(*Archer, I, 2, Archer->ImpactMs, Center);
        Mix.Resolve(.25f, Optimized);
        TestTrue(TEXT("No melee crowd loop underneath arrows when melee is muted"),
            Mix.MeleeLevel == 0 && !Has(-3) && Mix.Voices.Num() == (Optimized ? 1 : 12));
        Audio.Stop();
        Mix.PlayMelee = true;
        Mix.Begin(1, 1, INDEX_NONE);
        Submit(*Infantry, 1, 2, Infantry->ImpactMs, Center);
        Mix.Resolve(.016f, Optimized);
        TestTrue(TEXT("Re-enabling melee restores the short dedicated swing"),
            Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == Swing && Mix.Voices[0].Cue.StartMs() == 80);
    }
    Audio.Stop();
    const auto& Heavy = Infantry->Spec(EUnitForm::Advanced);
    const auto* Boots = Audio.Clips.FindChecked(Infantry->Dir).FindChecked(1).Get();
    const auto* HeavyBoots = Audio.Clips.FindChecked(Heavy.Dir).FindChecked(1).Get();
    TestTrue(TEXT("Both infantry forms have their own stride"),
        Boots != HeavyBoots && Boots->GetPathName() == TEXT("/Game/B/battleunits/shieldman/sfx/run.run") &&
        HeavyBoots->GetPathName() == TEXT("/Game/B/battleunits/shieldman_v2/sfx/run.run") &&
        FMath::RoundToInt(Boots->GetDuration() * 1000) == Infantry->Ends(1).Last() &&
        FMath::RoundToInt(HeavyBoots->GetDuration() * 1000) == Heavy.Ends(1).Last());
    for (int32 Riders : {1, 6, 12})
    {
        Mix.Begin(1, 1, INDEX_NONE);
        for (int32 I = 0; I < Riders; ++I) Submit(*Knight, 100 + I, 1, 100, Center);
        Mix.Resolve(.03f);
        TestTrue(TEXT("A mounted group keeps the infantry fallback at every size"),
            Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == Boots);
    }
    Audio.Stop();
    Mix.Begin(1, 1, 3);
    Submit(*Archer, 1, 1, 100, Center);
    Submit(*Knight, 2, 1, 100, Center);
    Submit(Heavy, 3, 1, 100, Center);
    Submit(*Rider, 4, 1, 100, Center);
    Mix.Resolve(.03f);
    TestTrue(TEXT("Shared steps merge with focused heavy infantry, authored hooves stay separate"),
        Mix.Voices.Num() == 2 && Mix.Voices[0].Cue.Clip == HeavyBoots && Mix.Voices[1].Cue.Clip == Run);
    Audio.Stop();
    Pose.To = 1;
    Pose.Cycles = .15f;
    Soldier.Serial = 7;
    for (const float Phase : {0.f, .1f, .5f, .6f, 0.f})
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Audio.Submit(*Infantry, Soldier, 1, Pose, 1, 0, 0, Phase, Center);
        Mix.Resolve(.03f);
        if (!TestEqual(TEXT("One fast stride voice"), Mix.Voices.Num(), 1)) return false;
        const auto& Cue = Mix.Voices[0].Cue;
        TestTrue(TEXT("Fast boots preserve pitch and start only at half-stride boundaries"),
            Cue.Clip == Boots && Cue.Rate == 1.f && (Cue.Previous == INDEX_NONE) == (Phase == 0.f || Phase == .5f) &&
            (Cue.Ms >= 333) == (Phase >= .5f));
    }
    Pose = FMarchPose{};
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    for (int32 I = 0; I < 12; ++I) Submit(*Archer, I, 2, Archer->ImpactMs, Center);
    Mix.Resolve(.25f);
    TestTrue(TEXT("Clashing crowd adds one background loop and one combined shot"),
        Mix.Voices.Num() == 2 && Mix.Voices[1].Cue.Clip == Mix.Shared[int32(EGroup::Melee)][0].Clip.Get());
    Mix.Begin(1, 1, INDEX_NONE);
    for (int32 I = 0; I < 12; ++I) Submit(*Archer, I, 1, 100, Center);
    Mix.Resolve(1.f);
    TestTrue(TEXT("Marching alone releases the battle ambience"), Mix.Voices.Num() == 1 &&
        Mix.Voices[0].Cue.Clip == Boots);
    Mix.PlayRun = false;
    for (bool Optimized : {true, false})
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Submit(*Archer, 0, 1, 120, Center);
        Submit(*Infantry, 1, 1, 120, Center);
        Submit(*Rider, 2, 1, 120, Center);
        Submit(*Reaper, 3, 1, 120, Center);
        Submit(*Pikeman, 4, 2, Pikeman->ImpactMs, Center);
        Mix.Resolve(.03f, Optimized);
        TestTrue(TEXT("Disabling movement silences dedicated and fallback tracks while keeping attacks and crowd count"),
            Mix.Visible == 5 && Mix.Voices.Num() == 1 && Has(4) && Mix.Voices[0].Cue.Layer == ELayer::Attack);
    }

    Audio.Stop();
    Mix.PlayRun = true;
    FSoldier Placed{};
    Placed.Serial = 33;
    Placed.Home = INDEX_NONE;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitDeploy(Placed, 0, Center);
    Placed.HandStars = 0;
    Audio.SubmitDeploy(Placed, -1, Center);
    Audio.SubmitDeploy(Placed, 0, {.5, 1.2});
    Placed.Home = 7;
    Audio.SubmitDeploy(Placed, 0, Center);
    Placed.Home = INDEX_NONE;
    Placed.RaisedAt = 1;
    Audio.SubmitDeploy(Placed, 0, Center);
    Placed.RaisedAt = INDEX_NONE;
    Mix.Resolve(.016f);
    TestTrue(TEXT("Only visible, successful card deployments play the landing"), Mix.Voices.IsEmpty());
    for (const int32 Age : {0, 12, 28, 148})
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Submit(*Infantry, Placed.Serial, 1, Age, Center);
        Audio.SubmitDeploy(Placed, Age, Center);
        ++Placed.Serial;
        Audio.SubmitDeploy(Placed, Age, Center);
        --Placed.Serial;
        Mix.Resolve(.016f);
        TestTrue(TEXT("A formation gets one complete landing alongside its moving feet"),
            Mix.Voices.Num() == 2 && Mix.Voices[0].Cue.Clip == Deploy && Mix.Voices[0].Cue.StartMs() == 0 &&
            (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Age == 0) && Mix.Voices[1].Cue.Clip == Boots);
    }
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitDeploy(Placed, 150, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Panning or resuming never repeats an old landing"), Mix.Voices.IsEmpty());

    FTile Tower;
    Tower.Site = ESite::Tower;
    Tower.HP = 100;
    Tower.BuiltTick = 10;
    Tower.TowerState.SaleToken = 1;
    using EBS = FUnitMixer::EBuildingSound;
    auto* TowerPlace = Mix.BuildingClips[int32(EBS::TowerPlace)].Clip.Get();
    auto* TowerComplete = Mix.BuildingClips[int32(EBS::TowerComplete)].Clip.Get();
    auto* TowerUpgrade = Mix.BuildingClips[int32(EBS::TowerUpgrade)].Clip.Get();
    auto* MinePlace = Mix.BuildingClips[int32(EBS::MinePlace)].Clip.Get();
    auto* MineUpgrade = Mix.BuildingClips[int32(EBS::MineUpgrade)].Clip.Get();
    if (!TestTrue(TEXT("Tower and mine sound slots loaded from BattleAudio.rules"),
        TowerPlace && TowerComplete && TowerUpgrade && MinePlace && MineUpgrade &&
        Mix.BuildingClips[int32(EBS::TowerBuild1)].Clip.IsValid() &&
        Mix.BuildingClips[int32(EBS::TowerBuild2)].Clip.IsValid() &&
        Mix.BuildingClips[int32(EBS::TowerBuild3)].Clip.IsValid()))
        return false;

    for (int32 Rate : {1, 2})
    {
        Audio.Stop();
        int32 Landings = 0, Blows = 0, Completions = 0;
        for (int32 Frame = 0; Frame <= 168; Frame += Rate)
        {
            const float Age = Frame / 30.f;
            Mix.Begin(Rate, 1, INDEX_NONE);
            Audio.SubmitTower(Tower, Age, FMath::Min(Age / 5, 1.f), Center, Age - 5.f);
            Mix.Resolve(1.f / 30, Rate == 1);
            if (Frame == 6) TestEqual(TEXT("First tap overlaps the landing"), Mix.Voices.Num(), 2);
            for (const auto& Voice : Mix.Voices)
            {
                const auto& Cue = Voice.Cue;
                if (Frame >= 150)
                {
                    if (!TestTrue(TEXT("Completion uses the configured tower_complete clip once, starting on the final build tick"),
                        Cue.Layer == ELayer::LifeEvent && Cue.Clip == TowerComplete &&
                        Cue.Rate == Rate && Cue.StartMs() == 0 && (Cue.Previous == INDEX_NONE) == (Frame == 150)))
                        return false;
                    if (Cue.Previous == INDEX_NONE) ++Completions;
                    continue;
                }
                if (Cue.Previous != INDEX_NONE) continue;
                const bool Landing = Cue.Layer == ELayer::LifeEvent;
                auto* ExpectedClip = Landing ? TowerPlace : Mix.BuildingClips[int32(EBS::TowerBuild1) + (Blows % 3)].Clip.Get();
                if (!TestTrue(TEXT("Tower sounds follow the battle clock and cycle in configured hammer order"),
                    Cue.Clip == ExpectedClip && Cue.StartMs() == 0 && Cue.Rate == Rate &&
                    (Landing ? Frame == 0 : Cue.Layer == ELayer::Hammer && Cue.HitTime == Blows + 1))) return false;
                if (Landing) ++Landings;
                else ++Blows;
            }
        }
        TestEqual(TEXT("One placement per tower"), Landings, 1);
        TestEqual(TEXT("Five sets of three visible strikes"), Blows, 15);
        TestEqual(TEXT("One completion per timed build"), Completions, 1);
        TestTrue(TEXT("Tower goes silent after completion"), Mix.Voices.IsEmpty());
    }
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitTower(Tower, 0, 0, {-1., .5});
    Audio.SubmitTower(Tower, .16f, 1, Center);
    Tower.TowerState.GMPlaced = true;
    Audio.SubmitTower(Tower, 0, 1, Center);
    Tower.TowerState.GMPlaced = false;
    Tower.Site = ESite::Mine;
    Audio.SubmitTower(Tower, 0, 1, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("No offscreen, stale, GM or mine placement and no instant-build hammer"), Mix.Voices.IsEmpty());
    Tower.Site = ESite::Tower;
    for (const float Age : {0.f, .16f, 5.f})
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Audio.SubmitTower(Tower, Age, Age / 5, Center, Age - 5.f);
        Mix.Resolve(.016f);
        TestEqual(TEXT("New tower event before pausing"), Mix.Voices.Num(), 1);
        Mix.Stop(true);
        Mix.Begin(1, 1, INDEX_NONE);
        Audio.SubmitTower(Tower, Age, Age / 5, Center, Age - 5.f);
        Mix.Resolve(.016f);
        TestTrue(TEXT("Immediate resume never repeats placement, hammer or completion"), Mix.Voices.IsEmpty());
    }
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitTower(Tower, .16f, .032f, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Seeking to a strike does not repeat placement"), Mix.Voices.Num() == 1 &&
             Mix.Voices[0].Cue.Layer == ELayer::Hammer);
    Mix.Begin(1, 1, INDEX_NONE);
    Tower.HP = 0;
    Audio.SubmitTower(Tower, .18f, .036f, Center);
    Audio.SubmitTower(Tower, 5.f, 1.f, Center, 0.f);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Destruction stops the hammer and prevents completion"), Mix.Voices.IsEmpty());

    if (!TestTrue(TEXT("Mine placement is a mono one-shot"),
        MinePlace && !MinePlace->bLooping && MinePlace->NumChannels == 1 && MinePlace->GetDuration() > 0.f) ||
        !TestTrue(TEXT("Mine upgrade is a mono one-shot"),
        MineUpgrade && !MineUpgrade->bLooping && MineUpgrade->NumChannels == 1 && MineUpgrade->GetDuration() > 0.f))
        return false;

    Audio.Stop();
    Tower.HP = 100;
    for (int32 Level = 2; Level <= 4; ++Level)
    {
        Tower.Level = Level;
        ++Tower.TowerState.SaleToken;
        for (const float UpgradeAge : {0.f, .04f})
        {
            Mix.Begin(1, 1, INDEX_NONE);
            Audio.SubmitTower(Tower, 5.1f, 1.f, Center, .01f, UpgradeAge);
            Mix.Resolve(.04f);
            TestTrue(TEXT("Each tower upgrade plays the configured tower_upgrade once without another completion"),
                Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == TowerUpgrade &&
                (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (UpgradeAge == 0.f));
        }
    }
    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitTower(Tower, 6.f, 1.f, Center, 1.f, .04f);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Resuming a tower upgrade stays quiet"), Mix.Voices.IsEmpty());
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitTower(Tower, 5.f, 1.f, Center, 0.f, -1.f);
    Audio.SubmitTower(Tower, 6.f, 1.f, Center, 1.f, .16f);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Loaded or stale upgrades never retrigger a landing or upgrade"), Mix.Voices.IsEmpty());

    // Crafted temporary camps share the exact same construction sounds for both base and breakthrough forms.
    for (int32 CampLevel : {1, 2})
    {
        FTile Camp;
        Camp.Site = ESite::Camp;
        Camp.CampRule = 0;
        Camp.Level = CampLevel;
        Camp.HP = 100;
        Camp.BuiltTick = 20;
        for (int32 Rate : {1, 2})
        {
            Audio.Stop();
            int32 Landings = 0, Blows = 0, Completions = 0;
            for (int32 Frame = 0; Frame <= 168; Frame += Rate)
            {
                const float Age = Frame / 30.f;
                Mix.Begin(Rate, 1, INDEX_NONE);
                Audio.SubmitCamp(Camp, 7, Age, FMath::Min(Age / 5, 1.f), Center, Age - 5.f);
                Mix.Resolve(1.f / 30, Rate == 1);
                if (Frame == 6) TestEqual(TEXT("First camp tap overlaps the landing"), Mix.Voices.Num(), 2);
                for (const auto& Voice : Mix.Voices)
                {
                    const auto& Cue = Voice.Cue;
                    if (Frame >= 150)
                    {
                        if (!TestTrue(TEXT("Camp completion uses tower_complete once"),
                            Cue.Layer == ELayer::LifeEvent && Cue.Clip == TowerComplete &&
                            Cue.Rate == Rate && Cue.StartMs() == 0 && (Cue.Previous == INDEX_NONE) == (Frame == 150)))
                            return false;
                        if (Cue.Previous == INDEX_NONE) ++Completions;
                        continue;
                    }
                    if (Cue.Previous != INDEX_NONE) continue;
                    const bool Landing = Cue.Layer == ELayer::LifeEvent;
                    auto* ExpectedClip = Landing ? TowerPlace : Mix.BuildingClips[int32(EBS::TowerBuild1) + (Blows % 3)].Clip.Get();
                    if (!TestTrue(TEXT("Camp sounds follow the battle clock and cycle in hammer order"),
                        Cue.Clip == ExpectedClip && Cue.StartMs() == 0 && Cue.Rate == Rate &&
                        (Landing ? Frame == 0 : Cue.Layer == ELayer::Hammer && Cue.HitTime == Blows + 1))) return false;
                    if (Landing) ++Landings;
                    else ++Blows;
                }
            }
            TestEqual(TEXT("One placement per crafted camp"), Landings, 1);
            TestEqual(TEXT("Fifteen visible strikes per crafted camp"), Blows, 15);
            TestEqual(TEXT("One completion per timed crafted camp"), Completions, 1);
            TestTrue(TEXT("Crafted camp goes silent after completion"), Mix.Voices.IsEmpty());
        }
    }
    FTile Camp;
    Camp.Site = ESite::Camp;
    Camp.CampRule = 0;
    Camp.HP = 100;
    Camp.BuiltTick = 20;
    for (const float Age : {0.f, .16f, 5.f})
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Audio.SubmitCamp(Camp, 7, Age, Age / 5, Center, Age - 5.f);
        Mix.Resolve(.016f);
        TestEqual(TEXT("New camp event before pausing"), Mix.Voices.Num(), 1);
        Mix.Stop(true);
        Mix.Begin(1, 1, INDEX_NONE);
        Audio.SubmitCamp(Camp, 7, Age, Age / 5, Center, Age - 5.f);
        Mix.Resolve(.016f);
        TestTrue(TEXT("Immediate resume never repeats camp placement, hammer or completion"), Mix.Voices.IsEmpty());
    }
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCamp(Camp, 7, 0.f, 1.f, Center, -1.f);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Instant crafted camp plays placement only"), Mix.Voices.Num() == 1 &&
        Mix.Voices[0].Cue.Clip == TowerPlace);
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Camp.HP = 0;
    Audio.SubmitCamp(Camp, 7, .18f, .036f, Center);
    Audio.SubmitCamp(Camp, 7, 5.f, 1.f, Center, 0.f);
    Camp.HP = 100;
    Camp.CampRule = FTile::CastleCampRule;
    Audio.SubmitCamp(Camp, 7, 0.f, 0.f, Center);
    Camp.CampRule = INDEX_NONE;
    Audio.SubmitCamp(Camp, 7, 0.f, 0.f, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Destroyed, castle and permanent camps stay silent"), Mix.Voices.IsEmpty());
    Audio.Stop();
    Camp.CampRule = 0;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCamp(Camp, 7, 0.f, 0.f, Center);
    Audio.SubmitCamp(Camp, 8, 0.f, 0.f, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous camps on different cells do not collide"), Mix.Voices.Num(), 2);

    FTile Mine;
    Mine.Site = ESite::Mine;
    Mine.Level = 1;
    Mine.HP = 100;
    Mine.BuiltTick = 12;
    for (int32 Rate : {1, 2})
    {
        Audio.Stop();
        int32 Landings = 0;
        for (int32 Frame = 0; Frame <= 18; Frame += Rate)
        {
            const float Age = Frame / 30.f;
            Mix.Begin(Rate, 1, INDEX_NONE);
            Audio.SubmitMine(Mine, 7, Age, -1.f, Center);
            Mix.Resolve(1.f / 30, Rate == 1);
            for (const auto& Voice : Mix.Voices)
                if (Voice.Cue.Previous == INDEX_NONE)
                {
                    if (!TestTrue(TEXT("Mine landing plays mine_place once at battle speed"),
                        Voice.Cue.Clip == MinePlace && Voice.Cue.StartMs() == 0 && Voice.Cue.Rate == Rate && Frame == 0))
                        return false;
                    ++Landings;
                }
        }
        TestEqual(TEXT("One landing per mine"), Landings, 1);
    }
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMine(Mine, 7, 0.f, -1.f, {-1., .5});
    Audio.SubmitMine(Mine, 7, .16f, -1.f, Center);
    Mine.BuiltTick = INDEX_NONE;
    Audio.SubmitMine(Mine, 7, 0.f, -1.f, Center);
    Mine.BuiltTick = 12;
    Mine.HP = 0;
    Audio.SubmitMine(Mine, 7, 0.f, -1.f, Center);
    Mine.HP = 100;
    Mine.Site = ESite::Tower;
    Audio.SubmitMine(Mine, 7, 0.f, -1.f, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("No offscreen, stale, GM, destroyed or non-mine placement"), Mix.Voices.IsEmpty());

    Mine.Site = ESite::Mine;
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMine(Mine, 7, 0.f, -1.f, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("New mine placement before pausing"), Mix.Voices.Num(), 1);
    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMine(Mine, 7, 0.f, -1.f, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Immediate resume never repeats mine placement"), Mix.Voices.IsEmpty());

    Mine.Level = 2;
    for (int32 Rate : {1, 2})
    {
        Audio.Stop();
        int32 Upgrades = 0;
        for (int32 Frame = 0; Frame <= 18; Frame += Rate)
        {
            const float UAge = Frame / 30.f;
            Mix.Begin(Rate, 1, INDEX_NONE);
            Audio.SubmitMine(Mine, 7, 2.f, UAge, Center);
            Mix.Resolve(1.f / 30, Rate == 1);
            for (const auto& Voice : Mix.Voices)
                if (Voice.Cue.Previous == INDEX_NONE)
                {
                    if (!TestTrue(TEXT("Mine upgrade plays mine_upgrade once at battle speed"),
                        Voice.Cue.Clip == MineUpgrade && Voice.Cue.StartMs() == 0 && Voice.Cue.Rate == Rate && Frame == 0))
                        return false;
                    ++Upgrades;
                }
        }
        TestEqual(TEXT("One upgrade sound per mine upgrade"), Upgrades, 1);
    }
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMine(Mine, 7, 2.f, 0.f, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("New mine upgrade before pausing"), Mix.Voices.Num(), 1);
    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMine(Mine, 7, 2.f, 0.f, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Immediate resume never repeats mine upgrade"), Mix.Voices.IsEmpty());
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMine(Mine, 7, 2.f, .16f, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Stale seek never replays mine upgrade"), Mix.Voices.IsEmpty());

    FImpact Contact{2, 0, 1, 10, false, 7};
    Contact.DelayMs = 200;
    auto TakeHit = [&](const FCard& Victim, EUnitForm Form, int32 Offset, FVector2D UV) {
        FHitVisual Visual;
        Visual.Observe(Contact, Contact.ContactMs() + Offset);
        Soldier.Serial = Contact.Target;
        Soldier.Form = Form;
        Audio.SubmitHit(Victim, Soldier, Visual, UV);
    };
    for (const FCard& Victim : Game.Cards)
        for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
        {
            Audio.Stop();
            Mix.Begin(1, 1, INDEX_NONE);
            TakeHit(Victim, Form, 0, Center);
            Mix.Resolve(.03f);
            const auto* Rule = Mix.HitClips[Form == EUnitForm::Advanced].Find(Victim.Id);
            if (!Rule)
                TestTrue(TEXT("Unconfigured form stays silent"), Mix.Voices.IsEmpty());
            else
            {
                TestTrue(TEXT("Regular hits play at 85 percent of the original gain"), Mix.Voices.Num() == 1 &&
                    Mix.Voices[0].Cue.Clip == Rule->Clip.Get() && FMath::IsNearlyEqual(Mix.Voices[0].Gain, .765f * Rule->Volume));
                Audio.Stop();
                Mix.Begin(1, 1, INDEX_NONE);
                Contact.Critical = true;
                TakeHit(Victim, Form, 0, Center);
                Contact.Critical = false;
                Mix.Resolve(.03f);
                TestTrue(TEXT("Critical hits retain the original clip and gain"), Mix.Voices.Num() == 1 &&
                    Mix.Voices[0].Cue.Clip == Rule->Clip.Get() && FMath::IsNearlyEqual(Mix.Voices[0].Gain, .90f * Rule->Volume));
                AddInfo(FString::Printf(TEXT("Hit audio id=%d advanced=%d %s normal=%.3f critical=%.3f"),
                    Victim.Id, Form == EUnitForm::Advanced, *Rule->Clip->GetName(), .765f * Rule->Volume, .90f * Rule->Volume));
            }
        }
    Audio.Stop();
    auto* Damage = LoadObject<USoundWave>(nullptr, TEXT("/Game/B/battle_sfx/human_base_hit.human_base_hit"));
    if (!TestTrue(TEXT("Human hit is a mono one-shot"), Damage && !Damage->bLooping && Damage->NumChannels == 1 &&
        FMath::RoundToInt(Damage->GetDuration() * 1000) == 310)) return false;
    Mix.HitClips[0].Add(Archer->Id, FUnitMixer::FHitSound{TStrongObjectPtr<USoundWave>(Damage), .5f});
    Mix.Begin(1, 1, INDEX_NONE);
    TakeHit(*Archer, EUnitForm::Base, -1, Center);
    TakeHit(*Archer, EUnitForm::Base, 0, {1.2, .5});
    Contact.Amount = 0;
    TakeHit(*Archer, EUnitForm::Base, 0, Center);
    Contact.Amount = 10;
    Mix.Resolve(.03f);
    TestTrue(TEXT("No early, offscreen or zero-damage hits"), Mix.Voices.IsEmpty());
    Mix.HitClips[0].Add(Infantry->Id, FUnitMixer::FHitSound{TStrongObjectPtr<USoundWave>(Damage), 1.f});
    Mix.Begin(1, .5f, INDEX_NONE);
    Submit(*Archer, 1, 2, Archer->ImpactMs, Center);
    TakeHit(*Infantry, EUnitForm::Base, 33, Center);
    Mix.Resolve(.3f);
    TestTrue(TEXT("Infantry hit retains its onset and cuts through a simultaneous strike at overview zoom"),
        Mix.Voices.Num() == 2 && Mix.Voices[0].Cue.StartMs() == Archer->ImpactMs &&
        Mix.Voices[1].Cue.Clip == Damage && Mix.Voices[1].Cue.Ms == 33 && Mix.Voices[1].Cue.StartMs() == 0 &&
        Mix.Voices[1].Gain > Mix.Voices[0].Gain);
    Mix.Begin(1, 1, INDEX_NONE);
    TakeHit(*Infantry, EUnitForm::Base, 120, Center);
    Mix.Resolve(.1f);
    TestTrue(TEXT("The impact tail continues past the onset window"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Previous != INDEX_NONE);
    Mix.Begin(1, 1, INDEX_NONE);
    TakeHit(*Infantry, EUnitForm::Base, 140, Center);
    ++Contact.Target;
    TakeHit(*Infantry, EUnitForm::Base, 0, Center);
    --Contact.Target;
    Mix.Resolve(.02f);
    TestTrue(TEXT("An old impact tail does not attenuate the next victim's hit"),
        Mix.Voices.Num() == 2 && Mix.Voices[1].Cue.Previous == INDEX_NONE &&
        FMath::IsNearlyEqual(Mix.Voices[1].Gain, Mix.Voices[0].Gain));
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    TakeHit(*Infantry, EUnitForm::Base, 120, Center);
    Mix.Resolve(.1f);
    TestTrue(TEXT("Resume cannot restart an old impact"), Mix.Voices.IsEmpty());
    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        Mix.Begin(2, 1, INDEX_NONE);
        Submit(*Archer, 7, 2, Archer->ImpactMs + Frame * 30, Center);
        TakeHit(*Archer, EUnitForm::Base, Frame * 30, Center);
        Mix.Resolve(.03f);
        TestTrue(TEXT("Attacking and taking damage coexist without retriggering"),
            Mix.Voices.Num() == 2 && Mix.Voices[0].Cue.Layer == ELayer::Attack &&
            Mix.Voices[1].Cue.Clip == Damage && Mix.Voices[1].Cue.Rate == 2 &&
            FMath::IsNearlyEqual(Mix.Voices[1].Gain, .3825f) &&
            (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0) &&
            (Mix.Voices[1].Cue.Previous == INDEX_NONE) == (Frame == 0));
    }
    ++Contact.Tick;
    Mix.Begin(1, 1, INDEX_NONE);
    for (Contact.Target = 7; Contact.Target < 19; ++Contact.Target)
    {
        Contact.Critical = Contact.Target == 12;
        TakeHit(*Archer, EUnitForm::Base, 0, Center);
    }
    Mix.Resolve(.03f);
    TestTrue(TEXT("Simultaneous hits of equal priority merge at the critical level"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Previous == INDEX_NONE &&
        Mix.Voices[0].Cue.Serial == 12 && FMath::IsNearlyEqual(Mix.Voices[0].Gain, .45f));
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    FImpact Critical = Contact;
    Critical.Critical = true;
    FHitVisual Volley;
    Volley.Observe(Contact, Contact.ContactMs());
    Volley.Observe(Critical, Contact.ContactMs());
    Soldier.Serial = Contact.Target;
    Audio.SubmitHit(*Archer, Soldier, Volley, Center);
    Mix.Resolve(.03f);
    TestTrue(TEXT("One victim hit twice keeps the critical level even if the first impact was regular"),
        Volley.Event == &Contact && Mix.Voices.Num() == 1 && FMath::IsNearlyEqual(Mix.Voices[0].Gain, .45f));
    Audio.Stop();
    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        Mix.Begin(1, .5f, 1);
        for (int32 I = 0; I < 12; ++I)
        {
            Submit(*Archer, I, 2, Archer->ImpactMs + Frame * 16, {.05, .5});
            Contact.Target = I;
            Contact.Critical = I % 2 == 1;
            TakeHit(*Archer, EUnitForm::Base, Frame * 16, Center);
        }
        Submit(*Rider, 30, 3, Frame * 16, Center);
        Mix.Resolve(.03f, false);
        if (!TestEqual(TEXT("Direct playback keeps 12 attacks, 12 hits and one skill"), Mix.Voices.Num(), 25))
            return false;
        for (const auto& Voice : Mix.Voices)
        {
            const bool IsHit = Voice.Cue.Layer == ELayer::Hit;
            const float HitGain = Voice.Cue.Serial % 2 == 1 ? .5f : .425f;
            TestTrue(TEXT("Direct playback keeps configured gain and does not retrigger each frame"),
                Voice.Cue.Layer != ELayer::Ambience && FMath::IsNearlyEqual(Voice.Gain, IsHit ? HitGain : 1.f) &&
                (Voice.Cue.Previous == INDEX_NONE) == (Frame == 0));
        }
    }
    Audio.Stop();
    FUnitDeath Death{};
    Contact.Critical = false;
    Death.ContactMs = Contact.ContactMs();
    Contact.Target = Death.Unit.Serial = 7;
    constexpr int32 Start = FDeathBurst::StartMs;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitShatter(Death, Start - 1, Center);
    Audio.SubmitShatter(Death, Start, {-1., .5});
    Mix.Resolve(.016f);
    TestTrue(TEXT("Silent before the death burst or outside the field"), Mix.Voices.IsEmpty());
    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        const int32 Offset = 12 + Frame * 16;
        Mix.Begin(2, 1, INDEX_NONE);
        TakeHit(*Archer, EUnitForm::Base, Start + Offset, Center);
        for (Death.Unit.Serial = 7; Death.Unit.Serial < 19; ++Death.Unit.Serial)
            Audio.SubmitShatter(Death, Start + Offset, Center);
        Mix.Resolve(.016f);
        TestTrue(TEXT("Simultaneous deaths share one shatter without interrupting the lethal hit"),
            Mix.Voices.Num() == 2 && Mix.Voices[0].Cue.Clip == Shatter && Mix.Voices[0].Cue.Serial == Contact.Target &&
            Mix.Voices[0].Cue.Ms == Offset && Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.Rate == 2 &&
            Mix.Voices[1].Cue.Clip == Damage && (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0) &&
            (Mix.Voices[1].Cue.Previous == INDEX_NONE) == (Frame == 0));
    }
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitShatter(Death, Start + FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Resuming on an old burst does not replay a death"), Mix.Voices.IsEmpty());

    using ESS = FUnitMixer::ESpellSound;
    auto* FireballClip = Mix.SpellClips[int32(ESS::FireballRelease)].Clip.Get();
    auto* MeteorClip = Mix.SpellClips[int32(ESS::MeteorRelease)].Clip.Get();
    auto* MeteorImpactClip = Mix.SpellClips[int32(ESS::MeteorImpact)].Clip.Get();
    auto* BlizzardClip = Mix.SpellClips[int32(ESS::BlizzardLoop)].Clip.Get();
    auto* BuildingHitClip = Mix.BuildingClips[int32(EBS::BuildingHit)].Clip.Get();
    auto* BuildingDestroyClip = Mix.BuildingClips[int32(EBS::BuildingDestroy)].Clip.Get();
    if (!TestTrue(TEXT("Fireball, meteor, building hit, building destroy, and blizzard clips loaded from BattleAudio.rules"),
        FireballClip && !FireballClip->bLooping && FireballClip->NumChannels == 1 && FireballClip->GetDuration() > 0.f &&
        FireballClip->GetName() == TEXT("Lightning_Skill_Release_002") &&
        MeteorClip && !MeteorClip->bLooping && MeteorClip->NumChannels == 1 && MeteorClip->GetDuration() > 0.f &&
        MeteorClip->GetName() == TEXT("meteor_fall") &&
        MeteorImpactClip && !MeteorImpactClip->bLooping && MeteorImpactClip->NumChannels == 1 && MeteorImpactClip->GetDuration() > 0.f &&
        MeteorImpactClip->GetName() == TEXT("meteor_impact") &&
        BlizzardClip && BlizzardClip->bLooping && BlizzardClip->NumChannels == 1 && BlizzardClip->GetDuration() > 0.f &&
        BlizzardClip->GetName() == TEXT("blizzard_loop") &&
        BuildingHitClip && !BuildingHitClip->bLooping && BuildingHitClip->NumChannels == 1 && BuildingHitClip->GetDuration() > 0.f &&
        BuildingHitClip->GetName() == TEXT("building_hit") &&
        BuildingDestroyClip && !BuildingDestroyClip->bLooping && BuildingDestroyClip->NumChannels == 1 && BuildingDestroyClip->GetDuration() > 0.f &&
        BuildingDestroyClip->GetName() == TEXT("building_destroy")))
        return false;

    FFireballShot Ball{{77, 0, 0, 3, EUnitForm::Base}, 9, 10, 14};
    const int32 BallLaunchMs = Ball.Launch * BattleTime::Ms;
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitFireball(Ball, BallLaunchMs - 1, Center);
    Audio.SubmitFireball(Ball, BallLaunchMs, {-0.1, .5});
    Audio.SubmitFireball(Ball, BallLaunchMs + FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Silent before fireball launch, offscreen, or stale"), Mix.Voices.IsEmpty());

    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        const int32 Offset = Frame * 16;
        Mix.Begin(2, 1, INDEX_NONE);
        Audio.SubmitFireball(Ball, BallLaunchMs + Offset, Center);
        Mix.Resolve(.016f);
        if (!TestTrue(TEXT("Fireball plays once from start across frames at battle speed"),
            Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == FireballClip &&
            Mix.Voices[0].Cue.Layer == ELayer::Skill && Mix.Voices[0].Cue.Group == EGroup::Spell &&
            Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.Rate == 2 &&
            (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0)))
            return false;
    }
    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitFireball(Ball, BallLaunchMs + 20, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Pause and resume inside onset window never replays fireball"), Mix.Voices.IsEmpty());

    Audio.Stop();
    FFireballShot Ball2{{88, 0, 0, 4, EUnitForm::Base}, 10, 10, 14};
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitFireball(Ball, BallLaunchMs, Center);
    Audio.SubmitFireball(Ball2, BallLaunchMs, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous fireballs merge within onset window"), Mix.Voices.Num(), 1);

    Ball2.Launch = Ball.Launch + 3; // 300 ms later
    Ball2.Contact = Ball2.Launch + 4;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitFireball(Ball, Ball2.Launch * BattleTime::Ms, Center);
    Audio.SubmitFireball(Ball2, Ball2.Launch * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered fireballs coexist up to skill limit"), Mix.Voices.Num(), 2);

    FMeteorShot Met1{{99, 0, 0, 2, EUnitForm::Advanced}, 12, 20, 25};
    FMeteorShot Met2{{99, 0, 0, 2, EUnitForm::Advanced}, 13, 23, 28};
    FMeteorShot MetQueued{{INDEX_NONE, 0, INDEX_NONE, INDEX_NONE, EUnitForm::Standard}, INDEX_NONE, 20, 25, 100};
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(MetQueued, 20 * BattleTime::Ms, Center);
    Audio.SubmitMeteor(Met1, 20 * BattleTime::Ms - 1, Center);
    Audio.SubmitMeteor(Met1, 20 * BattleTime::Ms, {1.2, .5});
    Audio.SubmitMeteor(Met1, 20 * BattleTime::Ms + FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Silent for queued, early, offscreen, or stale meteors"), Mix.Voices.IsEmpty());

    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(Met1, 20 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Meteor launch plays once from start"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == MeteorClip &&
        Mix.Voices[0].Cue.Layer == ELayer::Skill && Mix.Voices[0].Cue.Group == EGroup::Spell &&
        Mix.Voices[0].Cue.StartMs() == 0))
        return false;

    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(Met1, 23 * BattleTime::Ms, Center);
    Audio.SubmitMeteor(Met2, 23 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered meteors in a volley each trigger release audio"), Mix.Voices.Num(), 2);

    Audio.Stop();
    FMeteorShot FrostA{{55, 0, 0, 1, EUnitForm::Base}, 15, 30, 33, 0, 10, 1};
    FMeteorShot FrostB{{55, 0, 0, 1, EUnitForm::Base}, 15, 30, 33, 0, 10, 2};
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(FrostA, 30 * BattleTime::Ms, Center);
    Audio.SubmitMeteor(FrostB, 30 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous frost meteors merge cleanly"), Mix.Voices.Num(), 1);

    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(FrostA, 33 * BattleTime::Ms, Center);
    Audio.SubmitMeteor(FrostB, 33 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Frost meteor contact plays impact once and merges simultaneous strikes"),
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == MeteorImpactClip && V.Cue.StartMs() == 0; }) &&
        Mix.Voices.FilterByPredicate([&](const auto& V) { return V.Cue.Clip == MeteorImpactClip; }).Num() == 1))
        return false;

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(Met1, 20 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(Met1, 23 * BattleTime::Ms, Center);
    Audio.SubmitMeteor(Met2, 23 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(Met1, 25 * BattleTime::Ms, Center);
    Audio.SubmitMeteor(Met2, 25 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Meteor triggers impact at contact time"),
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == MeteorImpactClip && V.Cue.StartMs() == 0; })))
        return false;

    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(Met1, 25 * BattleTime::Ms + 20, Center);
    Audio.SubmitMeteor(Met2, 25 * BattleTime::Ms + 20, Center);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Staggered meteor fall and impact coexist across volley"),
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == MeteorImpactClip; }) &&
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == MeteorClip; })))
        return false;

    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(Met1, 25 * BattleTime::Ms + 40, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Pause and resume never replays meteor impact"), Mix.Voices.IsEmpty());

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(FrostA, 30 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitMeteor(FrostA, 30 * BattleTime::Ms + 20, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Pause and resume never replays meteor release"), Mix.Voices.IsEmpty());

    // Building hit tests
    FImpact SiteImpact{};
    SiteImpact.To = 8;
    SiteImpact.Target = INDEX_NONE;
    SiteImpact.Tick = 10;
    SiteImpact.DelayMs = 0;
    SiteImpact.Amount = 15;
    SiteImpact.Critical = false;
    auto MakeSiteHit = [&](int32 Offset, bool bCrit) {
        SiteImpact.Critical = bCrit;
        FHitVisual V;
        V.Observe(SiteImpact, SiteImpact.ContactMs() + Offset);
        return V;
    };
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingHit(-1, MakeSiteHit(0, false), Center);
    Audio.SubmitBuildingHit(8, MakeSiteHit(FUnitMixer::HitWindowMs, false), Center);
    Audio.SubmitBuildingHit(8, MakeSiteHit(0, false), {-0.2, .5});
    Mix.Resolve(.016f);
    TestTrue(TEXT("Silent for invalid cell, stale, or offscreen building hits"), Mix.Voices.IsEmpty());

    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingHit(8, MakeSiteHit(0, false), Center);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Normal building hit plays from start at 0.85x gain"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == BuildingHitClip &&
        Mix.Voices[0].Cue.StartMs() == 0 && FMath::IsNearlyEqual(Mix.Voices[0].Gain, .85f * .9f, .001f)))
        return false;

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingHit(8, MakeSiteHit(0, true), Center);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Critical building hit plays at 1.0x gain"),
        Mix.Voices.Num() == 1 && FMath::IsNearlyEqual(Mix.Voices[0].Gain, .9f, .001f)))
        return false;

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingHit(8, MakeSiteHit(0, true), Center);
    Audio.SubmitBuildingHit(9, MakeSiteHit(0, false), Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous building hits merge within 100 ms"), Mix.Voices.Num(), 1);

    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingHit(8, MakeSiteHit(20, false), Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Pause and resume never replays building hit"), Mix.Voices.IsEmpty());

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingHit(0, MakeSiteHit(0, false), {-0.05, .5}, true);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Castle hit near screen edge plays at full castle gain"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == BuildingHitClip &&
        FMath::IsNearlyEqual(Mix.Voices[0].Gain, 1.f * FUnitMixer::ScreenWeight({0., .5}) * .9f, .001f)))
        return false;

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Mix.Queue(FireballClip, 501, 0, 1.f, FUnitMixer::ELayer::Hit, FUnitMixer::EGroup::None, Center, false, 0, 0, SiteImpact.ContactMs(), 1.f);
    Mix.Queue(MeteorImpactClip, 502, 0, 1.f, FUnitMixer::ELayer::Hit, FUnitMixer::EGroup::None, Center, false, 0, 0, SiteImpact.ContactMs(), 1.f);
    Audio.SubmitBuildingHit(0, MakeSiteHit(0, false), {0.05, .5}, true);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Castle hit priority beats one of two mid-screen unit hits"),
        Mix.Voices.Num() == 2 && Mix.Voices.ContainsByPredicate([&](const FUnitMixer::FVoice& V) {
            return V.Cue.Clip == BuildingHitClip;
        })))
        return false;

    // Building destroy tests
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingDestroy(-1, 0.f, 1000, Center);
    Audio.SubmitBuildingDestroy(8, -0.01f, 1000, Center);
    Audio.SubmitBuildingDestroy(8, 0.1f, 1000, Center);
    Audio.SubmitBuildingDestroy(8, 0.f, 1000, {-0.2, .5});
    Mix.Resolve(.016f);
    TestTrue(TEXT("Silent for invalid cell, negative/stale age, or offscreen building destroy"), Mix.Voices.IsEmpty());

    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        const float Age = Frame * .016f;
        Mix.Begin(2, 1, INDEX_NONE);
        Audio.SubmitBuildingDestroy(8, Age, 1000, Center);
        Mix.Resolve(.016f);
        if (!TestTrue(TEXT("Building destroy plays once from start across frames at battle speed"),
            Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == BuildingDestroyClip &&
            Mix.Voices[0].Cue.Layer == ELayer::LifeEvent && Mix.Voices[0].Cue.Group == EGroup::LifeEvent &&
            Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.Rate == 2 &&
            (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0)))
            return false;
    }

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingHit(8, MakeSiteHit(0, true), Center);
    Audio.SubmitBuildingDestroy(8, 0.f, 1000, Center);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Building destroy coexists with simultaneous building hit on the same cell"),
        Mix.Voices.Num() == 2 &&
        Mix.Voices.ContainsByPredicate([&](const FUnitMixer::FVoice& V) { return V.Cue.Clip == BuildingDestroyClip; }) &&
        Mix.Voices.ContainsByPredicate([&](const FUnitMixer::FVoice& V) { return V.Cue.Clip == BuildingHitClip; })))
        return false;

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingDestroy(8, 0.f, 1000, Center);
    Audio.SubmitBuildingDestroy(9, 0.02f, 1020, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous building collapses merge within 100 ms"), Mix.Voices.Num(), 1);

    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingDestroy(8, 0.02f, 1000, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Pause and resume never replays building destroy"), Mix.Voices.IsEmpty());

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBuildingDestroy(0, 0.f, 1000, {-0.05, .5}, true);
    Mix.Resolve(.016f);
    if (!TestTrue(TEXT("Castle collapse near screen edge plays with clamped UV"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == BuildingDestroyClip &&
        FMath::IsNearlyEqual(Mix.Voices[0].Cue.UV.X, 0.0, .001)))
        return false;

    // Blizzard loop tests
    FBlizzard Storm1{100, 12, 10, 60, INDEX_NONE, {}};
    FBlizzard Storm2{101, 13, 12, 62, INDEX_NONE, {}};
    Audio.Stop();
    Mix.PlayMelee = false;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBlizzard(Storm1, 10 * BattleTime::Ms - 1, Center);
    Audio.SubmitBlizzard(Storm1, 60 * BattleTime::Ms, Center);
    Audio.SubmitBlizzard(Storm1, 10 * BattleTime::Ms, {1.5, .5});
    Mix.Resolve(.016f);
    TestTrue(TEXT("Blizzard silent before release, at end, or offscreen"), Mix.Voices.IsEmpty());

    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        Mix.Begin(1, 1, INDEX_NONE);
        Audio.SubmitBlizzard(Storm1, 12 * BattleTime::Ms + Frame * 33, {.1, .5});
        Audio.SubmitBlizzard(Storm2, 12 * BattleTime::Ms + Frame * 33, Center);
        TakeHit(*Infantry, EUnitForm::Base, Frame * 16, Center);
        Mix.Resolve(.033f);
        if (!TestTrue(TEXT("Overlapping blizzards merge to one continuous loop and do not duck unit hits"),
            Mix.Voices.Num() == 2 &&
            Mix.Voices.ContainsByPredicate([&](const auto& V) {
                return V.Cue.Clip == BlizzardClip && V.Cue.Group == EGroup::Blizzard &&
                    (V.Cue.Previous == INDEX_NONE) == (Frame == 0) &&
                    FMath::IsNearlyEqual(V.Gain, .68f, .001f);
            }) &&
            Mix.Voices.ContainsByPredicate([&](const auto& V) {
                return V.Cue.Layer == ELayer::Hit && FMath::IsNearlyEqual(V.Gain, .85f * .9f, .001f);
            })))
            return false;
    }

    Storm1.Stopped = 15;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBlizzard(Storm1, 15 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Stopped blizzard silences its loop"), Mix.Voices.IsEmpty());

    // Cavalry charge start tests (1006 base Heavy Cavalry & advanced Royal Cavalry)
    auto* ChargeClip = Mix.SpellClips[int32(ESS::CavalryChargeStart)].Clip.Get();
    if (!TestTrue(TEXT("Cavalry charge start clip loaded from BattleAudio.rules"),
        ChargeClip && !ChargeClip->bLooping && ChargeClip->NumChannels == 1 &&
        ChargeClip->GetName() == TEXT("cavalry_charge_start") &&
        FMath::RoundToInt(ChargeClip->GetDuration() * 1000) == 620))
        return false;

    const auto& RoyalKnight = Knight->Spec(EUnitForm::Advanced);
    FSoldier Cav{};
    Cav.Serial = 201;
    Cav.SkillSlot = 5;
    Cav.ChargeFinish = false;
    Cav.SkillStartMs = 1000;
    const int32 BaseChargeTicks = FMath::DivideAndRoundUp(Knight->ChargeMs, BattleTime::Ms);
    const int32 RoyalChargeTicks = FMath::DivideAndRoundUp(RoyalKnight.ChargeMs, BattleTime::Ms);

    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Cav.ChargeTicks = BaseChargeTicks - 1;
    Audio.SubmitCavalryCharge(*Knight, Cav, 1000, Center);
    Cav.ChargeTicks = BaseChargeTicks;
    Cav.ChargeFinish = true;
    Audio.SubmitCavalryCharge(*Knight, Cav, 1000, Center);
    Cav.ChargeFinish = false;
    Audio.SubmitCavalryCharge(*Rider, Cav, 1000, Center);
    Audio.SubmitCavalryCharge(*Knight, Cav, 1000, {1.2, .5});
    Audio.SubmitCavalryCharge(*Knight, Cav, 1000 + FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Silent when uncharged, finishing, non-1006, offscreen, or stale"), Mix.Voices.IsEmpty());

    for (const auto* Spec : {static_cast<const FUnitSpec*>(Knight), &RoyalKnight})
    {
        Audio.Stop();
        Cav.ChargeTicks = Spec == Knight ? BaseChargeTicks : RoyalChargeTicks;
        Cav.ChargeFinish = false;
        Cav.SkillSlot = 5;
        Cav.SkillStartMs = 2000;
        for (int32 Frame = 0; Frame < 2; ++Frame)
        {
            Mix.Begin(2, 1, INDEX_NONE);
            Audio.SubmitCavalryCharge(*Spec, Cav, 2000 + Frame * 16, Center);
            Mix.Resolve(.016f);
            if (!TestTrue(TEXT("Heavy and Royal cavalry both play charge start once from start at battle speed"),
                Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == ChargeClip &&
                Mix.Voices[0].Cue.Layer == ELayer::Skill && Mix.Voices[0].Cue.Group == EGroup::Spell &&
                Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.Rate == 2 &&
                (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0)))
                return false;
        }
        Mix.Stop(true);
        Mix.Begin(1, 1, INDEX_NONE);
        Audio.SubmitCavalryCharge(*Spec, Cav, 2020, Center);
        Mix.Resolve(.016f);
        TestTrue(TEXT("Pause and resume inside onset window never replays cavalry charge"), Mix.Voices.IsEmpty());
    }

    Audio.Stop();
    FSoldier Cav2 = Cav;
    Cav.Serial = 201;
    Cav2.Serial = 202;
    Cav.ChargeTicks = BaseChargeTicks;
    Cav2.ChargeTicks = RoyalChargeTicks;
    Cav.SkillStartMs = Cav2.SkillStartMs = 3000;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCavalryCharge(*Knight, Cav, 3000, Center);
    Audio.SubmitCavalryCharge(RoyalKnight, Cav2, 3000, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous cavalry charges merge within 100 ms"), Mix.Voices.Num(), 1);

    Cav2.SkillStartMs = 3250;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCavalryCharge(*Knight, Cav, 3250, Center);
    Audio.SubmitCavalryCharge(RoyalKnight, Cav2, 3250, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered cavalry charges coexist cleanly"), Mix.Voices.Num(), 2);

    // Bomber explosion tests (1005 base & advanced via FTerminalAttack)
    const auto* BomberCard = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1005; });
    auto* BomberClip = Mix.SpellClips[int32(ESS::BomberExplosion)].Clip.Get();
    if (!TestTrue(TEXT("Bomber explosion clip loaded from BattleAudio.rules"),
        BomberCard && BomberClip && !BomberClip->bLooping && BomberClip->NumChannels == 1 &&
        BomberClip->GetName() == TEXT("bomber_explosion") &&
        FMath::RoundToInt(BomberClip->GetDuration() * 1000) == 660))
        return false;

    const auto& AdvBomber = BomberCard->Spec(EUnitForm::Advanced);
    // Ground bomber windup stays silent so legacy blast_a/blast_b never double-play before detonation.
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Submit(*BomberCard, 250, 2, BomberCard->ImpactMs, Center);
    Submit(AdvBomber, 251, 2, AdvBomber.ImpactMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Ground bomber windup stays silent instead of playing legacy blast fallback"), Mix.Voices.IsEmpty());

    FTerminalAttack Blast1{};
    Blast1.Tick = 20;
    Blast1.Unit.Serial = 260;
    const int32 Blast1Ms = Blast1.Tick * BattleTime::Ms;
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBomberExplosion(Blast1, Blast1Ms - 1, Center);
    Audio.SubmitBomberExplosion(Blast1, Blast1Ms, {-0.1, .5});
    Audio.SubmitBomberExplosion(Blast1, Blast1Ms + FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Silent before detonation, offscreen, or stale bomber explosion"), Mix.Voices.IsEmpty());

    for (int32 Frame = 0; Frame < 2; ++Frame)
    {
        Mix.Begin(2, 1, INDEX_NONE);
        Audio.SubmitBomberExplosion(Blast1, Blast1Ms + Frame * 16, Center);
        Mix.Resolve(.016f);
        if (!TestTrue(TEXT("Bomber explosion plays once from start at battle speed"),
            Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == BomberClip &&
            Mix.Voices[0].Cue.Layer == ELayer::Skill && Mix.Voices[0].Cue.Group == EGroup::Spell &&
            Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.Rate == 2 &&
            (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0)))
            return false;
    }
    Mix.Stop(true);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBomberExplosion(Blast1, Blast1Ms + 20, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Pause and resume inside onset window never replays bomber explosion"), Mix.Voices.IsEmpty());

    Audio.Stop();
    FTerminalAttack Blast2 = Blast1;
    Blast2.Unit.Serial = 261;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBomberExplosion(Blast1, Blast1Ms, Center);
    Audio.SubmitBomberExplosion(Blast2, Blast1Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous bomber explosions merge within 100 ms"), Mix.Voices.Num(), 1);

    Blast2.Tick = Blast1.Tick + 3; // 300 ms later
    const int32 Blast2Ms = Blast2.Tick * BattleTime::Ms;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitBomberExplosion(Blast1, Blast2Ms, Center);
    Audio.SubmitBomberExplosion(Blast2, Blast2Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered bomber explosions coexist cleanly"), Mix.Voices.Num(), 2);

    // Entrance voiceover tests: Archmage (1007) & Astrologer share archmage_deploy_voice;
    // Angel (1008) & Seraph share angel_deploy_voice.
    using EV = FUnitMixer::EDeployVoice;
    const auto* ArchmageCard = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1007; });
    const auto* AngelCard = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1008; });
    auto* ArchmageVoice = Mix.DeployVoices[int32(EV::Archmage)].Clip.Get();
    auto* AngelVoice = Mix.DeployVoices[int32(EV::Angel)].Clip.Get();
    if (!TestTrue(TEXT("Deploy voice clips loaded from BattleAudio.rules"),
        ArchmageCard && AngelCard &&
        ArchmageVoice && !ArchmageVoice->bLooping && ArchmageVoice->NumChannels == 1 &&
        ArchmageVoice->GetName() == TEXT("archmage_deploy_voice") && ArchmageVoice->GetDuration() > 1.f &&
        AngelVoice && !AngelVoice->bLooping && AngelVoice->NumChannels == 1 &&
        AngelVoice->GetName() == TEXT("angel_deploy_voice") && AngelVoice->GetDuration() > 1.f))
        return false;

    const auto& Astrologer = ArchmageCard->Spec(EUnitForm::Advanced);
    const auto& Seraph = AngelCard->Spec(EUnitForm::Advanced);

    // Rejection cases: non-1007/1008, tower guard, raised, revived, clone, offscreen, stale
    Audio.Stop();
    FSoldier Hero{};
    Hero.Serial = 301;
    Hero.HandStars = 0;
    Hero.Home = INDEX_NONE;
    Hero.AI.Born = 20;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitDeployVoice(*Infantry, Hero, 0, Center);
    Hero.TowerBonus = 1;
    Audio.SubmitDeployVoice(*ArchmageCard, Hero, 0, Center);
    Hero.TowerBonus = 0;
    Hero.RaisedAt = 1;
    Audio.SubmitDeployVoice(*ArchmageCard, Hero, 0, Center);
    Hero.RaisedAt = INDEX_NONE;
    Hero.AI.Revived = true;
    Audio.SubmitDeployVoice(*AngelCard, Hero, 0, Center);
    Hero.AI.Revived = false;
    Hero.Oni.Owner = 99;
    Audio.SubmitDeployVoice(*AngelCard, Hero, 0, Center);
    Hero.Oni.Owner = INDEX_NONE;
    Audio.SubmitDeployVoice(*ArchmageCard, Hero, 0, {1.2, .5});
    Audio.SubmitDeployVoice(*ArchmageCard, Hero, FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Deploy voice stays silent for ineligible units, offscreen, or stale onset"), Mix.Voices.IsEmpty());

    // Base & advanced share clip, coexist with unit_deploy, play at 1x under 2x battle speed,
    // persist beyond SpawnDurationMs (540 ms), and stop when RealAge reaches clip duration.
    const struct { const FUnitSpec* Spec; USoundWave* Expected; } VoiceCases[] = {
        {ArchmageCard, ArchmageVoice},
        {&Astrologer, ArchmageVoice},
        {AngelCard, AngelVoice},
        {&Seraph, AngelVoice},
    };
    for (const auto& Case : VoiceCases)
    {
        Audio.Stop();
        Hero.Serial = 310;
        Hero.HandStars = 0;
        Hero.Home = INDEX_NONE;
        Hero.AI.Born = 10;
        Mix.Begin(2, 1, INDEX_NONE);
        Audio.SubmitDeploy(Hero, 0, Center);
        Audio.SubmitDeployVoice(*Case.Spec, Hero, 0, Center);
        Mix.Resolve(.016f);
        if (!TestTrue(TEXT("Deploy voice and unit_deploy coexist without Shots collision at 1x rate"),
            Mix.Voices.Num() == 2 &&
            Mix.Voices.ContainsByPredicate([&](const FUnitMixer::FVoice& V) {
                return V.Cue.Layer == ELayer::Voice && V.Cue.Clip == Case.Expected &&
                       V.Cue.Rate == 1.f && V.Cue.StartMs() == 0 && V.Cue.Previous == INDEX_NONE;
            }) &&
            Mix.Voices.ContainsByPredicate([&](const FUnitMixer::FVoice& V) {
                return V.Cue.Layer == ELayer::LifeEvent && V.Cue.Clip == Deploy;
            })))
            return false;

        // Well past FMarchPose::SpawnDurationMs (540 ms) under 2x game speed.
        Mix.Begin(2, 1, INDEX_NONE);
        Audio.SubmitDeployVoice(*Case.Spec, Hero, 2000, Center);
        Mix.Resolve(.5f);
        if (!TestTrue(TEXT("Deploy voice continues past SpawnDurationMs at natural 1x speed"),
            Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == Case.Expected &&
            Mix.Voices[0].Cue.Rate == 1.f && Mix.Voices[0].Cue.Previous != INDEX_NONE))
            return false;

        // Advance RealAge past clip duration.
        Mix.Begin(2, 1, INDEX_NONE);
        Audio.SubmitDeployVoice(*Case.Spec, Hero, 2000, Center);
        Mix.Resolve(Case.Expected->GetDuration());
        Mix.Begin(2, 1, INDEX_NONE);
        Audio.SubmitDeployVoice(*Case.Spec, Hero, 2000, Center);
        Mix.Resolve(.016f);
        TestTrue(TEXT("Deploy voice stops once RealAge reaches clip duration"), Mix.Voices.IsEmpty());
    }

    // Two staggered Archmages merge into one voice; Archmage + Angel play together.
    Audio.Stop();
    FSoldier Hero2 = Hero;
    Hero.Serial = 321;
    Hero2.Serial = 322;
    Hero.AI.Born = 40;
    Hero2.AI.Born = 50; // 500 ms later, well past 100 ms HitWindowMs
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitDeployVoice(*ArchmageCard, Hero, 0, Center);
    Mix.Resolve(.5f);
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitDeployVoice(*ArchmageCard, Hero, 500, Center);
    Audio.SubmitDeployVoice(Astrologer, Hero2, 0, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered duplicate Archmage voices merge to one"), Mix.Voices.Num(), 1);

    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitDeployVoice(*ArchmageCard, Hero, 520, Center);
    Audio.SubmitDeployVoice(*AngelCard, Hero2, 20, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Archmage and Angel entrance voices play together"), Mix.Voices.Num(), 2);

    // Universal heal & shield audio tests
    auto* HealClip = Mix.SpellClips[int32(ESS::UnitHeal)].Clip.Get();
    auto* ShieldClip = Mix.SpellClips[int32(ESS::UnitShield)].Clip.Get();
    if (!TestTrue(TEXT("Unit heal and shield clips loaded from BattleAudio.rules"),
        HealClip && !HealClip->bLooping && HealClip->NumChannels == 1 &&
        HealClip->GetName() == TEXT("unit_heal_v4") && FMath::RoundToInt(HealClip->GetDuration() * 1000) == 580 &&
        ShieldClip && !ShieldClip->bLooping && ShieldClip->NumChannels == 1 &&
        ShieldClip->GetName() == TEXT("unit_shield_v2") && FMath::RoundToInt(ShieldClip->GetDuration() * 1000) == 540))
        return false;

    FSoldier Patient{};
    Patient.Serial = 401;
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitHeal(Patient, 1000, Center);
    Audio.SubmitShield(Patient, 1000, Center);
    Patient.HealEffectAt = 20;
    Audio.SubmitHeal(Patient, 20 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Lifesteal visual (HealEffectAt without HealAudioAt) stays silent"), Mix.Voices.IsEmpty());

    Mix.Begin(1, 1, INDEX_NONE);
    Patient.HealAudioAt = 20;
    Patient.WardEffectAt = 20;
    Audio.SubmitHeal(Patient, 20 * BattleTime::Ms - 1, Center);
    Audio.SubmitShield(Patient, 20 * BattleTime::Ms - 1, Center);
    Audio.SubmitHeal(Patient, 20 * BattleTime::Ms, {1.2, .5});
    Audio.SubmitShield(Patient, 20 * BattleTime::Ms, {-0.1, .5});
    Audio.SubmitHeal(Patient, 20 * BattleTime::Ms + FUnitMixer::HitWindowMs, Center);
    Audio.SubmitShield(Patient, 20 * BattleTime::Ms + FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Heal and shield stay silent when unset, early, offscreen, or stale"), Mix.Voices.IsEmpty());

    // A later lifesteal tick updating HealEffectAt must not interrupt or re-trigger HealAudioAt
    Audio.Stop();
    Patient.HealAudioAt = 30;
    Patient.HealEffectAt = 30;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitHeal(Patient, 30 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("True heal starts audio"), Mix.Voices.Num(), 1);
    Patient.HealEffectAt = 32;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitHeal(Patient, 32 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Subsequent lifesteal visual tick leaves heal audio tail uninterrupted"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Previous != INDEX_NONE &&
        Mix.Voices[0].Cue.HitTime == 30 * BattleTime::Ms);

    // Negative countdown tick for WardEffectAt (e.g. entry shield placed during countdown)
    Audio.Stop();
    Patient.WardEffectAt = -1;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitShield(Patient, -1 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Shield plays properly on negative countdown tick -1"),
        Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == ShieldClip &&
        Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.HitTime == -BattleTime::Ms);

    // 1x/2x playback, pause/resume non-replay, and re-trigger on a newer tick
    for (int32 Rate : {1, 2})
    {
        Audio.Stop();
        Patient.HealAudioAt = 40;
        Patient.WardEffectAt = 40;
        const int32 BaseMs = 40 * BattleTime::Ms;
        for (int32 Frame = 0; Frame < 2; ++Frame)
        {
            Mix.Begin(Rate, 1, INDEX_NONE);
            Audio.SubmitHeal(Patient, BaseMs + Frame * 16, Center);
            Audio.SubmitShield(Patient, BaseMs + Frame * 16, Center);
            Mix.Resolve(.016f);
            if (!TestTrue(TEXT("Heal and shield coexist on the same soldier and continue across frames at battle speed"),
                Mix.Voices.Num() == 2 &&
                Mix.Voices.ContainsByPredicate([&](const FUnitMixer::FVoice& V) {
                    return V.Cue.Clip == HealClip && V.Cue.Group == EGroup::Heal &&
                           V.Cue.Rate == Rate && V.Cue.StartMs() == 0 &&
                           (V.Cue.Previous == INDEX_NONE) == (Frame == 0);
                }) &&
                Mix.Voices.ContainsByPredicate([&](const FUnitMixer::FVoice& V) {
                    return V.Cue.Clip == ShieldClip && V.Cue.Group == EGroup::Shield &&
                           V.Cue.Rate == Rate && V.Cue.StartMs() == 0 &&
                           (V.Cue.Previous == INDEX_NONE) == (Frame == 0);
                })))
                return false;
        }
        Mix.Stop(true);
        Mix.Begin(Rate, 1, INDEX_NONE);
        Audio.SubmitHeal(Patient, BaseMs + 32, Center);
        Audio.SubmitShield(Patient, BaseMs + 32, Center);
        Mix.Resolve(.016f);
        TestTrue(TEXT("Pause and resume inside onset window never replays heal or shield"), Mix.Voices.IsEmpty());

        Patient.HealAudioAt = 45;
        Patient.WardEffectAt = 45;
        Mix.Begin(Rate, 1, INDEX_NONE);
        Audio.SubmitHeal(Patient, 45 * BattleTime::Ms, Center);
        Audio.SubmitShield(Patient, 45 * BattleTime::Ms, Center);
        Mix.Resolve(.016f);
        TestEqual(TEXT("Newer tick re-triggers both heal and shield"), Mix.Voices.Num(), 2);
    }

    // Multi-target merge within 100 ms & staggered coexistence
    Audio.Stop();
    FSoldier Patient2 = Patient;
    Patient2.Serial = 402;
    Patient.HealAudioAt = Patient2.HealAudioAt = 60;
    Patient.WardEffectAt = Patient2.WardEffectAt = 60;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitHeal(Patient, 60 * BattleTime::Ms, Center);
    Audio.SubmitHeal(Patient2, 60 * BattleTime::Ms, Center);
    Audio.SubmitShield(Patient, 60 * BattleTime::Ms, Center);
    Audio.SubmitShield(Patient2, 60 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous multi-target heals and shields merge to one voice each"), Mix.Voices.Num(), 2);

    Patient2.HealAudioAt = 63; // 150 ms later
    Patient2.WardEffectAt = 63;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitHeal(Patient, 63 * BattleTime::Ms, Center);
    Audio.SubmitHeal(Patient2, 63 * BattleTime::Ms, Center);
    Audio.SubmitShield(Patient, 63 * BattleTime::Ms, Center);
    Audio.SubmitShield(Patient2, 63 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered heals and shields coexist up to the 4-voice skill budget"), Mix.Voices.Num(), 4);

    // Coexistence of Charge + Heal + Shield on the same Unit.Serial
    Audio.Stop();
    FSoldier ChargingPatient = Cav;
    ChargingPatient.Serial = 403;
    ChargingPatient.ChargeTicks = BaseChargeTicks;
    ChargingPatient.ChargeFinish = false;
    ChargingPatient.SkillSlot = 5;
    ChargingPatient.SkillStartMs = 3000;
    ChargingPatient.HealAudioAt = 3000 / BattleTime::Ms;
    ChargingPatient.WardEffectAt = 3000 / BattleTime::Ms;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCavalryCharge(*Knight, ChargingPatient, 3000, Center);
    Audio.SubmitHeal(ChargingPatient, 3000, Center);
    Audio.SubmitShield(ChargingPatient, 3000, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Cavalry charge, heal, and shield coexist on the same serial without Shots collision"),
        Mix.Voices.Num() == 3 &&
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == ChargeClip; }) &&
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == HealClip; }) &&
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == ShieldClip; }));

    // Priest holy light (Smite) tests
    auto* SmiteClip = Mix.SpellClips[int32(ESS::PriestSmite)].Clip.Get();
    if (!TestTrue(TEXT("Priest smite clip loaded from BattleAudio.rules"),
        SmiteClip && !SmiteClip->bLooping && SmiteClip->NumChannels == 1 &&
        SmiteClip->GetName() == TEXT("priest_smite") && FMath::RoundToInt(SmiteClip->GetDuration() * 1000) == 620))
        return false;

    FImpact SmiteHit{};
    SmiteHit.To = 14;
    SmiteHit.Tick = 50;
    SmiteHit.DelayMs = 0;
    SmiteHit.Smite = false;
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitPriestSmite(SmiteHit, 50 * BattleTime::Ms, Center);
    SmiteHit.Smite = true;
    SmiteHit.To = -1;
    Audio.SubmitPriestSmite(SmiteHit, 50 * BattleTime::Ms, Center);
    SmiteHit.To = 14;
    Audio.SubmitPriestSmite(SmiteHit, 50 * BattleTime::Ms - 1, Center);
    Audio.SubmitPriestSmite(SmiteHit, 50 * BattleTime::Ms, {1.2, .5});
    Audio.SubmitPriestSmite(SmiteHit, 50 * BattleTime::Ms + FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Priest smite stays silent for non-smite, invalid cell, early, offscreen, or stale"), Mix.Voices.IsEmpty());

    for (int32 Rate : {1, 2})
    {
        Audio.Stop();
        const int32 SmiteMs = 50 * BattleTime::Ms;
        for (int32 Frame = 0; Frame < 2; ++Frame)
        {
            Mix.Begin(Rate, 1, INDEX_NONE);
            Audio.SubmitPriestSmite(SmiteHit, SmiteMs + Frame * 16, Center);
            Mix.Resolve(.016f);
            if (!TestTrue(TEXT("Priest smite plays once from start at battle speed"),
                Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == SmiteClip &&
                Mix.Voices[0].Cue.Layer == ELayer::Skill && Mix.Voices[0].Cue.Group == EGroup::Spell &&
                Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.Rate == Rate &&
                (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0)))
                return false;
        }
        Mix.Stop(true);
        Mix.Begin(Rate, 1, INDEX_NONE);
        Audio.SubmitPriestSmite(SmiteHit, SmiteMs + 32, Center);
        Mix.Resolve(.016f);
        TestTrue(TEXT("Pause and resume inside onset window never replays priest smite"), Mix.Voices.IsEmpty());
    }

    Audio.Stop();
    FImpact SmiteHit2 = SmiteHit;
    SmiteHit2.To = 13; // Serial -1700013 > SmiteHit's -1700014, so SmiteHit wins the tie-break at tick 50.
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitPriestSmite(SmiteHit, 50 * BattleTime::Ms, Center);
    Audio.SubmitPriestSmite(SmiteHit2, 50 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous priest smites merge within 100 ms"), Mix.Voices.Num(), 1);

    SmiteHit2.Tick = 54; // 200 ms later
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitPriestSmite(SmiteHit, 54 * BattleTime::Ms, Center);
    Audio.SubmitPriestSmite(SmiteHit2, 54 * BattleTime::Ms, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered priest smites coexist cleanly"), Mix.Voices.Num(), 2);

    // Camp spawn audio tests
    auto* CampSpawnClip = Mix.BuildingClips[int32(EBS::CampSpawn)].Clip.Get();
    if (!TestTrue(TEXT("Camp spawn clip loaded from BattleAudio.rules"),
        CampSpawnClip && !CampSpawnClip->bLooping && CampSpawnClip->NumChannels == 1 &&
        CampSpawnClip->GetName() == TEXT("camp_spawn") && FMath::RoundToInt(CampSpawnClip->GetDuration() * 1000) == 320))
        return false;

    FSoldier Recruit{};
    Recruit.Serial = 501;
    Recruit.Home = INDEX_NONE;
    Recruit.SpawnCamp = INDEX_NONE;
    Recruit.AI.Born = 70;
    Audio.Stop();
    Mix.Begin(1, 1, INDEX_NONE);
    // Direct card placement (no camp)
    Audio.SubmitCampSpawn(Recruit, 0, Center);
    // Tower guard, raised, revived, clone, negative age, offscreen, late (> HitWindowMs)
    Recruit.Home = 5;
    Recruit.TowerBonus = 1;
    Audio.SubmitCampSpawn(Recruit, 0, Center);
    Recruit.TowerBonus = 0;
    Recruit.RaisedAt = 1;
    Audio.SubmitCampSpawn(Recruit, 0, Center);
    Recruit.RaisedAt = INDEX_NONE;
    Recruit.AI.Revived = true;
    Audio.SubmitCampSpawn(Recruit, 0, Center);
    Recruit.AI.Revived = false;
    Recruit.Oni.Owner = 99;
    Audio.SubmitCampSpawn(Recruit, 0, Center);
    Recruit.Oni.Owner = INDEX_NONE;
    Audio.SubmitCampSpawn(Recruit, -1, Center);
    Audio.SubmitCampSpawn(Recruit, 0, {1.2, .5});
    Audio.SubmitCampSpawn(Recruit, FUnitMixer::HitWindowMs, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Camp spawn stays silent for non-camp, ineligible, early, offscreen, or stale onset"),
        Mix.Voices.IsEmpty());

    // Eligible camp origins: regular camp (Home only), temporary camp (Home + SpawnCamp), final wave (SpawnCamp only)
    const struct { int16 Home; int16 SpawnCamp; } CampCases[] = {
        {5, INDEX_NONE},
        {5, 5},
        {INDEX_NONE, 5},
    };
    for (int32 Rate : {1, 2})
    {
        for (const auto& Case : CampCases)
        {
            Audio.Stop();
            Recruit.Serial = 510;
            Recruit.Home = Case.Home;
            Recruit.SpawnCamp = Case.SpawnCamp;
            Recruit.AI.Born = 70;
            for (int32 Frame = 0; Frame < 2; ++Frame)
            {
                Mix.Begin(Rate, 1, INDEX_NONE);
                Audio.SubmitCampSpawn(Recruit, Frame * 16, Center);
                Mix.Resolve(.016f);
                if (!TestTrue(TEXT("Camp spawn plays once from start at battle speed"),
                    Mix.Voices.Num() == 1 && Mix.Voices[0].Cue.Clip == CampSpawnClip &&
                    Mix.Voices[0].Cue.Layer == ELayer::LifeEvent && Mix.Voices[0].Cue.Group == EGroup::LifeEvent &&
                    Mix.Voices[0].Cue.StartMs() == 0 && Mix.Voices[0].Cue.Rate == Rate &&
                    (Mix.Voices[0].Cue.Previous == INDEX_NONE) == (Frame == 0)))
                    return false;
            }
            Mix.Stop(true);
            Mix.Begin(Rate, 1, INDEX_NONE);
            Audio.SubmitCampSpawn(Recruit, 32, Center);
            Mix.Resolve(.016f);
            TestTrue(TEXT("Pause and resume inside onset window never replays camp spawn"), Mix.Voices.IsEmpty());
        }
    }

    // Simultaneous camp spawns merge within 100 ms; staggered spawns (150 ms apart) coexist.
    Audio.Stop();
    FSoldier Recruit2 = Recruit;
    Recruit.Serial = 521;
    Recruit2.Serial = 522;
    Recruit.Home = 5;
    Recruit.SpawnCamp = 5;
    Recruit2.Home = 6;
    Recruit2.SpawnCamp = 6;
    Recruit.AI.Born = 80;
    Recruit2.AI.Born = 80;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCampSpawn(Recruit, 0, Center);
    Audio.SubmitCampSpawn(Recruit2, 0, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Simultaneous camp spawns merge within 100 ms"), Mix.Voices.Num(), 1);

    Recruit2.AI.Born = 83; // 150 ms later
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCampSpawn(Recruit, 150, Center);
    Audio.SubmitCampSpawn(Recruit2, 0, Center);
    Mix.Resolve(.016f);
    TestEqual(TEXT("Staggered camp spawns coexist up to the 2-voice LifeEvent budget"), Mix.Voices.Num(), 2);

    // Coexistence with SubmitDeployVoice (camp-spawned Archmage/Angel) and SubmitCamp (just completed)
    Audio.Stop();
    FTile FinishedCamp;
    FinishedCamp.Site = ESite::Camp;
    FinishedCamp.CampRule = 0;
    FinishedCamp.Level = 1;
    FinishedCamp.HP = 100;
    FinishedCamp.BuiltTick = 1;
    Recruit.Serial = 530;
    Recruit.Home = 7;
    Recruit.SpawnCamp = 7;
    Recruit.AI.Born = 102;
    Mix.Begin(1, 1, INDEX_NONE);
    Audio.SubmitCamp(FinishedCamp, 7, 5.f, 1.f, Center, 0.f);
    Audio.SubmitCampSpawn(Recruit, 0, Center);
    Audio.SubmitDeployVoice(*ArchmageCard, Recruit, 0, Center);
    Mix.Resolve(.016f);
    TestTrue(TEXT("Camp spawn coexists with camp completion and deploy voice without Shots collision"),
        Mix.Voices.Num() == 3 &&
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == TowerComplete; }) &&
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == CampSpawnClip; }) &&
        Mix.Voices.ContainsByPredicate([&](const auto& V) { return V.Cue.Clip == ArchmageVoice; }));
    return true;
}
}
#endif
