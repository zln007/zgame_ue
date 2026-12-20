#include "ZUnitAudio.h"
#include "ZMarch.h"
#include "Algo/Count.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Sound/SoundWave.h"

namespace ZGame
{
void FUnitAudio::Load(const FBattle& Game)
{
    Stop();
    Clips.Reset();
    for (int32 I = 0; I < Game.DeployCount(); ++I)
        for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
        {
            const auto& Spec = Game.DeployUnit(I).Spec(Form);
            if (Spec.Dir.IsEmpty() || Clips.Contains(Spec.Dir))
                continue;
            const FString Root = FString(TEXT("/Game/B/battleunits")) / Spec.Dir / TEXT("sfx");
            for (int32 K = 0; K < Spec.TrackCount(); ++K)
            {
                const FString Package = Root / Spec.Action(K);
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
}

void FUnitAudio::FVoice::Silence()
{
    if (auto* Audio = Player.Get())
        Audio->Stop();
    Player.Reset();
}

void FUnitAudio::Stop()
{
    for (auto& Voice : Voices)
        Voice.Silence();
    Voices.Reset();
}

FUnitAudio::FVoice* FUnitAudio::Claim(USoundWave* Clip, int32 Serial, bool Loop)
{
    // One shared ambience / hoof cycle per appearance. Several simultaneous
    // strikes may be audible, but keep a bound on crowded formations.
    int32 Playing = 0;
    FVoice* Voice = nullptr;
    for (auto& V : Voices)
    {
        if (V.Clip == Clip && V.Seen && ++Playing >= (Loop ? 1 : 3))
            return nullptr;
        if (V.Serial == Serial)
            Voice = &V;
    }
    if (!Voice)
    {
        if (Voices.Num() >= 8)
            return nullptr;
        Voice = &Voices.AddDefaulted_GetRef();
        Voice->Serial = Serial;
    }
    Voice->Seen = true;
    return Voice;
}

void FUnitAudio::Sync(AActor& Owner, const FUnitSpec& Spec, const FSoldier& Unit, const FMarchPose& Pose,
                      int32 Track, int32 ClockMs, int32 AttackMs, float Phase, float Rate)
{
    const auto* Bank = Clips.Find(Spec.Dir);
    const auto* Asset = Bank ? Bank->Find(Track) : nullptr;
    auto* Clip = Asset ? Asset->Get() : nullptr;
    if (!Clip || Rate <= 0 || !Owner.GetWorld()->AllowAudioPlayback() || !Owner.GetWorld()->GetAudioDeviceRaw())
        return;
    const int32 Duration = Spec.Ends(Track).Last();
    const bool Skill = Spec.IsSkillTrack(Track);
    const bool Loop = Track < 2 || (Skill && Unit.LoopsSkill(Spec.SkillClips[Track - 3]));
    int32 Ms = Skill ? ClockMs - Unit.SkillStartMs : Track >= 2 ? AttackMs : ClockMs;
    if (Loop)
    {
        Ms = FMath::Max(0, Ms) % Duration;
        if (Pose.Moving() && !Spec.Flying)
        {
            Ms = int32(Phase * Duration);
            Rate *= FMath::Clamp(Pose.Cycles * BattleTime::Hz * Duration / 1000.f, .5f, 2.f);
        }
    }
    FVoice* Voice = Claim(Clip, Unit.Serial, Loop);
    if (!Voice)
        return;
    // A short hit stop can move the sampled pose slightly back. Only a
    // real wrap or a new action should start another sound.
    const bool Start = Voice->Clip != Clip || Ms + 50 < Voice->PositionMs;
    Voice->PositionMs = Ms;
    if (!Start)
    {
        if (auto* Audio = Voice->Player.Get(); Audio && !FMath::IsNearlyEqual(Voice->Pitch, Rate, .01f))
        {
            Audio->SetPitchMultiplier(Rate);
            Voice->Pitch = Rate;
        }
        return;
    }
    Voice->Silence();
    Voice->Clip = Clip;
    Voice->Pitch = Rate;
    // Enter mid-clip after pause, frame skip or a partial first stride.
    const float Offset = FMath::Max(0, Ms) * .001f;
    if (Offset >= Clip->GetDuration())
        return;
    auto* Audio = NewObject<UAudioComponent>(&Owner);
    Audio->bAutoActivate = false;
    Audio->bAutoDestroy = true;
    Audio->bStopWhenOwnerDestroyed = true;
    Audio->bAllowSpatialization = false;
    Audio->SetSound(Clip);
    // Unison strikes add coherently. Leave headroom for the second and third attacker.
    const int32 Other = Algo::CountIf(Voices, [&](const FVoice& V) {
        return &V != Voice && V.Seen && V.Clip == Clip && V.Player.IsValid();
    });
    Audio->SetVolumeMultiplier(1.f / (1 + Other));
    Audio->SetPitchMultiplier(Rate);
    Audio->RegisterComponent();
    Audio->Play(Offset);
    Voice->Player = Audio;
    UE_LOG(LogTemp, Verbose, TEXT("Unit sound %s/%s serial=%d offset=%d ms rate=%.2f"),
           *Spec.Dir, *Spec.Action(Track), Unit.Serial, Ms, Rate);
}

void FUnitAudio::EndFrame()
{
    // This also stops playback when the unit dies, is frozen,
    // switches to a silent action, or the battle is paused / over.
    for (int32 I = Voices.Num() - 1; I >= 0; --I)
    {
        if (Voices[I].Seen)
            Voices[I].Seen = false;
        else
        {
            Voices[I].Silence();
            Voices.RemoveAtSwap(I);
        }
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
    if (!Reaper || !Reaper->Frames[2].IsValidIndex(6)) return false;
    const auto* ReaperBank = Audio.Clips.Find(Reaper->Dir);
    if (!TestTrue(TEXT("Grim Reaper only has a single strike sound"),
        ReaperBank && ReaperBank->Num() == 1 && ReaperBank->Contains(2))) return false;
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
    auto* Voice = Audio.Claim(Run, 10, true);
    if (!Voice) return false;
    Voice->Clip = Run;
    TestNull(TEXT("No doubled gallop"), Audio.Claim(Run, 11, true));
    Audio.EndFrame();
    TestTrue(TEXT("Keep the voice through array compaction"), Audio.Claim(Hit, 10, false) == Voice);
    Voice->Clip = Hit;
    for (int32 I : {11,12})
    {
        auto* Extra = Audio.Claim(Hit, I, false);
        if (!Extra) return false;
        Extra->Clip = Hit;
    }
    TestNull(TEXT("Limit simultaneous strikes"), Audio.Claim(Hit, 13, false));
    Audio.EndFrame();
    Audio.EndFrame();
    TestTrue(TEXT("Pause or removal releases every voice"), Audio.Voices.IsEmpty());
    return true;
}
}
#endif
