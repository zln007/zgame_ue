#include "ZUIAudio.h"
#include "ZAIEditor.h"
#include "ZBattleHUD.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundWave.h"
#if WITH_EDITOR
#include "Containers/Ticker.h"
#include "Editor.h"
#include "EditorReimportHandler.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"
#endif

namespace ZGame
{
namespace
{
constexpr EUISound StockCues[] = {EUISound::Click, EUISound::Confirm, EUISound::Cancel, EUISound::Card};
constexpr float SubtlePitches[] = {0.985f, 1.0f, 1.015f, 0.992f, 1.008f};

struct FUIEvent
{
    const TCHAR* Key;
    EUISound Default;
};

// The fallback also defines the original pitch variation and 30 ms debounce group.
constexpr FUIEvent UIEvent(EUISound Cue)
{
    using S = EUISound;
    switch (Cue)
    {
    case S::Click: return {TEXT("button_click"), S::Click};
    case S::Confirm: return {TEXT("confirm"), S::Confirm};
    case S::Cancel: return {TEXT("cancel"), S::Cancel};
    case S::Card: return {TEXT("card_click"), S::Card};
    case S::StarUp: return {TEXT("star_up"), S::Confirm};
    case S::Breakthrough: return {TEXT("breakthrough"), S::Confirm};
    case S::CardDrag: return {TEXT("card_drag"), S::Card};
    case S::CardForm: return {TEXT("card_form"), S::Card};
    case S::AddCard: return {TEXT("add_card"), S::Confirm};
    case S::RemoveCard: return {TEXT("remove_card"), S::Cancel};
    case S::SwapCard: return {TEXT("swap_card"), S::Confirm};
    case S::SetDeck: return {TEXT("set_deck"), S::Confirm};
    case S::Equip: return {TEXT("equip"), S::Confirm};
    case S::EnterGame: return {TEXT("enter_game"), S::Confirm};
    case S::BattleStart: return {TEXT("battle_start"), S::Confirm};
    case S::Recruit: return {TEXT("recruit"), S::Confirm};
    case S::Build: return {TEXT("build"), S::Confirm};
    case S::Upgrade: return {TEXT("upgrade"), S::Confirm};
    case S::SellTower: return {TEXT("sell_tower"), S::Confirm};
    case S::Cast: return {TEXT("cast"), S::Confirm};
    case S::ChooseChest: return {TEXT("choose_chest"), S::Card};
    case S::CardMerge: return {TEXT("card_merge"), S::Confirm};
    default: return {TEXT(""), S::None};
    }
}

int32 CueIndex(EUISound Cue)
{
    return int32(UIEvent(Cue).Default) - 1;
}
} // namespace

const TCHAR* FUIAudio::AssetName(EUISound Cue)
{
    switch (UIEvent(Cue).Default)
    {
    case EUISound::Click: return TEXT("click");
    case EUISound::Confirm: return TEXT("confirm");
    case EUISound::Cancel: return TEXT("cancel");
    case EUISound::Card: return TEXT("card");
    default: return TEXT("");
    }
}

EUISound FUIAudio::CueForAction(EZAction Action, int32 Index, bool FromTitle)
{
    using A = EZAction;
    if (Action == A::Roster && FromTitle)
        return EUISound::EnterGame;

    switch (Action)
    {
    case A::None:
    case A::Select:
    case A::Soldier:
    case A::GMPlace:
    case A::Minimap:
    case A::ReplayScrub:
        return EUISound::None;

    case A::Play: return EUISound::BattleStart;
    case A::ConfirmSwap: return EUISound::SwapCard;
    case A::AddCard: return EUISound::AddCard;
    case A::RemoveCard: return EUISound::RemoveCard;
    case A::SetActive: return EUISound::SetDeck;
    case A::Promote: return EUISound::StarUp;
    case A::ToggleCardForm: return EUISound::CardForm;
    case A::Equip: return EUISound::Equip;
    case A::Recruit: return EUISound::Recruit;
    case A::Build:
    case A::TowerChoice: return EUISound::Build;
    case A::Improve: return EUISound::Upgrade;
    case A::SellTower: return EUISound::SellTower;
    case A::Cast: return EUISound::Cast;
    case A::ChooseChest: return EUISound::ChooseChest;

    case A::ApplyTower:
    case A::GMApplyEquipmentRank:
    case A::ConfirmMarket:
    case A::GMConfirmReset:
        return EUISound::Confirm;

    case A::Close:
    case A::Dismiss:
    case A::CloseEquipment:
    case A::CancelSwap:
    case A::TipBack:
    case A::ReplayDismiss:
    case A::GMBack:
    case A::RemoveTower:
    case A::DiscardSpecial:
    case A::Home:
        return EUISound::Cancel;

    case A::Slot:
    case A::Choose:
    case A::Troop:
    case A::InspectSpecial:
    case A::InspectEquipment:
    case A::InspectTower:
    case A::EquipmentSlot:
    case A::LobbyTowerSlot:
    case A::TowerSlot:
    case A::HandCard:
        return EUISound::Card;

    case A::EditAI:
        switch (static_cast<EAIEdit>(Index))
        {
        case EAIEdit::Grip:
            return EUISound::None;
        case EAIEdit::Back:
        case EAIEdit::Dismiss:
        case EAIEdit::ConfirmBack:
        case EAIEdit::ConfirmRemove:
        case EAIEdit::ConfirmDeleteCommand:
        case EAIEdit::Clear:
        case EAIEdit::ClearSlot:
        case EAIEdit::Remove:
        case EAIEdit::ResetSearch:
            return EUISound::Cancel;
        case EAIEdit::Save:
        case EAIEdit::Equip:
        case EAIEdit::SaveName:
        case EAIEdit::ConfirmTemplate:
        case EAIEdit::NewTemplate:
        case EAIEdit::NewCommand:
        case EAIEdit::Default:
        case EAIEdit::Install:
            return EUISound::Confirm;
        default:
            return EUISound::Click;
        }

    default:
        return EUISound::Click;
    }
}

namespace
{
USoundWave* LoadUIClip(const FString& Name)
{
    if (Name.IsEmpty() || Name.Len() > 64)
        return nullptr;
    for (TCHAR Ch : Name)
        if (!FChar::IsAlnum(Ch) && Ch != TEXT('_'))
            return nullptr;
    const FString Package = TEXT("/Game/B/ui/sfx/") + Name;
    if (!FPackageName::DoesPackageExist(Package))
        return nullptr;
    auto* Wave = LoadObject<USoundWave>(nullptr, *(Package + TEXT(".") + Name));
    if (!Wave || Wave->bLooping || Wave->NumChannels != 1 || Wave->GetDuration() <= 0)
        return nullptr;
    UGameplayStatics::PrimeSound(Wave);
    return Wave;
}
} // namespace

FUIAudio::FRules FUIAudio::ReadRules(const FString& Json, TMap<FString, USoundWave*>& Loaded)
{
    FRules Result;
    TSharedPtr<FJsonObject> Root;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root)
        return Result;
    for (int32 I = 1; I < int32(EUISound::Count); ++I)
    {
        const auto Cue = EUISound(I);
        const TCHAR* Key = UIEvent(Cue).Key;
        const TSharedPtr<FJsonObject>* Row;
        FString Name;
        double Volume;
        if (!Root->TryGetObjectField(Key, Row) || !(*Row)->TryGetStringField(TEXT("sound"), Name) ||
            !(*Row)->TryGetNumberField(TEXT("volume"), Volume) || !FMath::IsFinite(Volume) ||
            Volume < 0 || Volume > 100 || Volume != int32(Volume))
            continue;
        // A present, silent rule must not fall back to the stock sound.
        if (Name.IsEmpty() || Volume == 0)
        {
            Result.Add(Cue);
            continue;
        }
        if (!Loaded.Contains(Name))
            Loaded.Add(Name, LoadUIClip(Name));
        if (auto* Wave = Loaded.FindRef(Name))
            Result.Add(Cue, FRule{TStrongObjectPtr<USoundWave>(Wave), float(Volume / 100.0)});
        else
            UE_LOG(LogTemp, Warning, TEXT("Invalid UI sound for %s: %s"), Key, *Name);
    }
    return Result;
}

void FUIAudio::Load()
{
    Stop();
#if WITH_EDITOR
    ReimportStaleUIAudio(true);
#endif
    TMap<FString, USoundWave*> Loaded;
    for (const EUISound Cue : StockCues)
    {
        const int32 Idx = CueIndex(Cue);
        const TCHAR* Name = AssetName(Cue);
        Clips[Idx].Reset(LoadUIClip(Name));
        Loaded.Add(Name, Clips[Idx].Get());
        LastPlayedSeconds[Idx] = -1.0;
    }
    FString Json;
    FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("B/config/UIAudio.rules")));
    Rules = ReadRules(Json, Loaded);
    if (Rules.Num() != int32(EUISound::Count) - 1)
        UE_LOG(LogTemp, Warning, TEXT("UIAudio.rules missing or invalid entries, using stock sounds for those events"));
    UE_LOG(LogTemp, Display, TEXT("UIAudio.rules loaded: %d events"), Rules.Num());
}

bool FUIAudio::ShouldDebounce(EUISound Cue, double NowSeconds) const
{
    const int32 Idx = CueIndex(Cue);
    if (Idx == INDEX_NONE)
        return true;
    const double Last = LastPlayedSeconds[Idx];
    return Last >= 0.0 && NowSeconds >= Last && (NowSeconds - Last) < DebounceSeconds;
}

void FUIAudio::RecordPlayed(EUISound Cue, double NowSeconds)
{
    const int32 Idx = CueIndex(Cue);
    if (Idx != INDEX_NONE)
        LastPlayedSeconds[Idx] = NowSeconds;
}

bool FUIAudio::Play(AActor& Owner, EUISound Cue, double NowSeconds)
{
    const int32 Idx = CueIndex(Cue);
    if (Idx == INDEX_NONE)
        return false;
    const auto* Rule = Rules.Find(Cue);
    auto* Clip = Rule ? Rule->Clip.Get() : Clips[Idx].Get();
    UWorld* World = Owner.GetWorld();
    if (!Clip || !World || !World->AllowAudioPlayback() || !World->GetAudioDeviceRaw())
        return false;

    const double Now = NowSeconds >= 0.0 ? NowSeconds : FPlatformTime::Seconds();
    if (ShouldDebounce(Cue, Now))
        return false;

    for (int32 I = Voices.Num() - 1; I >= 0; --I)
    {
        auto* Audio = Voices[I].Get();
        if (!Audio || !Audio->IsPlaying())
            Voices.RemoveAt(I);
    }
    while (Voices.Num() >= MaxVoices)
    {
        if (auto* Oldest = Voices[0].Get())
            Oldest->Stop();
        Voices.RemoveAt(0);
    }

    const float Volume = (Rule ? Rule->Gain : 1.f) / FMath::Sqrt(float(1 + Voices.Num()));
    const EUISound Group = UIEvent(Cue).Default;
    const bool VaryPitch = Group == EUISound::Click || Group == EUISound::Card;
    const float Pitch = VaryPitch ? SubtlePitches[PitchStep++ % UE_ARRAY_COUNT(SubtlePitches)] : 1.0f;

    auto* Audio = NewObject<UAudioComponent>(&Owner);
    Audio->bAutoActivate = false;
    Audio->bAutoDestroy = true;
    Audio->bStopWhenOwnerDestroyed = true;
    Audio->bAllowSpatialization = false;
    Audio->bIsUISound = true;
    Audio->SetSound(Clip);
    Audio->SetVolumeMultiplier(Volume);
    Audio->SetPitchMultiplier(Pitch);
    Audio->RegisterComponent();
    Audio->Play(0.f);
    Voices.Add(Audio);
    RecordPlayed(Cue, Now);

    UE_LOG(LogTemp, Verbose, TEXT("UI sound %s event=%s volume=%.3f pitch=%.3f"),
           *Clip->GetName(), UIEvent(Cue).Key, Volume, Pitch);
    return true;
}

void FUIAudio::Stop()
{
    for (auto& Voice : Voices)
        if (auto* Audio = Voice.Get())
            Audio->Stop();
    Voices.Reset();
}

#if WITH_EDITOR
void ReimportStaleUIAudio(bool bAllowSave)
{
    if (!GIsEditor || IsRunningCommandlet() || IsRunningGame() || GIsAutomationTesting ||
        FApp::IsUnattended() || !FReimportManager::Instance())
        return;

    static bool bRunning = false;
    if (bRunning)
        return;
    TGuardValue<bool> ReentryGuard(bRunning, true);

    static FDateTime LastAttempted[4];
    const FString SourceDir = FPaths::ConvertRelativePathToFull(
        FPaths::ProjectDir() / TEXT("../../../SrcTexture/ui/sfx/registered"));
    const FString PackageRoot(TEXT("/Game/B/ui/sfx"));
    TArray<UPackage*> DirtyPackages;

    for (const EUISound Cue : StockCues)
    {
        const int32 Idx = CueIndex(Cue);
        if (Idx == INDEX_NONE)
            continue;
        const FString Name = FUIAudio::AssetName(Cue);
        const FString SourceWav = SourceDir / (Name + TEXT(".wav"));
        const FString PackageName = PackageRoot / Name;
        const FString AssetFile =
            FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());

        if (!IFileManager::Get().FileExists(*SourceWav) || !IFileManager::Get().FileExists(*AssetFile))
            continue;

        const FDateTime SourceTime = IFileManager::Get().GetTimeStamp(*SourceWav);
        const FDateTime AssetTime = IFileManager::Get().GetTimeStamp(*AssetFile);
        if (SourceTime <= AssetTime || SourceTime == LastAttempted[Idx])
            continue;

        LastAttempted[Idx] = SourceTime;
        const FString ObjectPath = PackageName + TEXT(".") + Name;
        auto* Wave = LoadObject<USoundWave>(nullptr, *ObjectPath);
        if (!Wave)
        {
            UE_LOG(LogTemp, Warning, TEXT("Auto-reimport skipped (missing asset): %s"), *ObjectPath);
            continue;
        }

        if (FReimportManager::Instance()->Reimport(
                Wave, false, false, SourceWav, nullptr, INDEX_NONE, false, true))
        {
            UE_LOG(LogTemp, Display, TEXT("Auto-reimported UI sound: %s from %s"), *PackageName, *SourceWav);
            DirtyPackages.AddUnique(Wave->GetOutermost());
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Auto-reimport failed for UI sound: %s from %s"), *PackageName, *SourceWav);
        }
    }

    if (!DirtyPackages.IsEmpty() && bAllowSave)
    {
        if (!GEditor || !GEditor->IsPlaySessionInProgress())
        {
            UEditorLoadingAndSavingUtils::SavePackages(DirtyPackages, false);
            UE_LOG(LogTemp, Display, TEXT("Saved auto-reimported UI sound packages (%d)"), DirtyPackages.Num());
        }
        else
        {
            TArray<TWeakObjectPtr<UPackage>> Pending;
            Pending.Reserve(DirtyPackages.Num());
            for (UPackage* Pkg : DirtyPackages)
                Pending.Add(Pkg);
            UE_LOG(LogTemp, Display, TEXT("Deferred saving %d auto-reimported UI sound package(s) until PIE ends"), Pending.Num());
            FTSTicker::GetCoreTicker().AddTicker(
                FTickerDelegate::CreateLambda([Pending = MoveTemp(Pending)](float) mutable
                {
                    if (GEditor && GEditor->IsPlaySessionInProgress())
                        return true;
                    TArray<UPackage*> ToSave;
                    for (const auto& WeakPkg : Pending)
                        if (UPackage* Pkg = WeakPkg.Get())
                            ToSave.AddUnique(Pkg);
                    if (!ToSave.IsEmpty())
                    {
                        UEditorLoadingAndSavingUtils::SavePackages(ToSave, false);
                        UE_LOG(LogTemp, Display, TEXT("Saved deferred auto-reimported UI sound packages (%d)"), ToSave.Num());
                    }
                    return false;
                }),
                0.5f);
        }
    }
}

namespace
{
FDelayedAutoRegisterHelper GAutoReimportUIAudio(
    EDelayedRegisterRunPhase::EndOfEngineInit,
    []()
    {
        FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateLambda([](float)
            {
                ZGame::ReimportStaleUIAudio(true);
                return false;
            }),
            0.2f);
    },
    /*bRerunOnLiveCodingReload=*/true);

FAutoConsoleCommand GReimportUIAudioCmd(
    TEXT("z.ReimportUIAudio"),
    TEXT("Reimport modified UI sound WAV files from SrcTexture/ui/sfx/registered."),
    FConsoleCommandDelegate::CreateStatic([]() { ZGame::ReimportStaleUIAudio(true); }));
} // namespace
#endif
} // namespace ZGame

#if WITH_DEV_AUTOMATION_TESTS
namespace ZGame
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZUIAudioTest, "ZGame.Landscape.UIAudio",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZUIAudioTest::RunTest(const FString&)
{
    FUIAudio Audio;
    Audio.Load();

    struct FExpectation
    {
        EUISound Cue;
        int32 DurationMs;
    };
    const FExpectation Expected[] = {
        {EUISound::Click, 90},
        {EUISound::Confirm, 200},
        {EUISound::Cancel, 120},
        {EUISound::Card, 120},
    };
    for (const auto& E : Expected)
    {
        const int32 Idx = static_cast<int32>(E.Cue) - 1;
        auto* Wave = Audio.Clips[Idx].Get();
        if (!TestNotNull(FUIAudio::AssetName(E.Cue), Wave))
            return false;
        TestEqual(TEXT("UI sound mono"), Wave->NumChannels, 1);
        TestFalse(TEXT("UI sound non-looping"), Wave->bLooping);
        const int32 ActualMs = FMath::RoundToInt(Wave->GetDuration() * 1000.f);
        TestTrue(FString::Printf(TEXT("%s duration %d ms ~= %d ms"), FUIAudio::AssetName(E.Cue), ActualMs, E.DurationMs),
                 FMath::Abs(ActualMs - E.DurationMs) <= 2);
    }

    TestEqual(TEXT("All UI audio events loaded from UIAudio.rules"), Audio.Rules.Num(), int32(EUISound::Count) - 1);
    if (!TestTrue(TEXT("card_merge rule present"), Audio.Rules.Contains(EUISound::CardMerge)))
        return false;
    if (auto* MergeWave = Audio.Rules[EUISound::CardMerge].Clip.Get())
    {
        TestEqual(TEXT("card_merge mono"), MergeWave->NumChannels, 1);
        TestFalse(TEXT("card_merge non-looping"), MergeWave->bLooping);
        TestTrue(TEXT("card_merge positive duration"), MergeWave->GetDuration() > 0.f);
    }
    TMap<FString, USoundWave*> Loaded;
    const auto Custom = FUIAudio::ReadRules(TEXT(R"({
        "button_click":{"sound":"click","volume":0},
        "card_click":{"sound":"","volume":100},
        "star_up":{"sound":"card","volume":60},
        "breakthrough":{"sound":"card","volume":90},
        "confirm":{"sound":"cancel","volume":101},
        "cancel":{"sound":"click","volume":0.5}
    })"), Loaded);
    if (!TestEqual(TEXT("Invalid volume and absent entries use stock fallback"), Custom.Num(), 4) ||
        !TestTrue(TEXT("Button zero volume mutes"), Custom.Contains(EUISound::Click) && !Custom[EUISound::Click].Clip) ||
        !TestTrue(TEXT("Blank card asset mutes"), Custom.Contains(EUISound::Card) && !Custom[EUISound::Card].Clip) ||
        !TestTrue(TEXT("Separate promotion events"), Custom.Contains(EUISound::StarUp) && Custom.Contains(EUISound::Breakthrough)))
        return false;
    TestEqual(TEXT("Shared clip preloaded once"), Loaded.Num(), 1);
    TestTrue(TEXT("Star up uses remapped card clip"), Custom[EUISound::StarUp].Clip.Get() == Audio.Clips[CueIndex(EUISound::Card)].Get());
    TestEqual(TEXT("Independent star volume"), Custom[EUISound::StarUp].Gain, .6f);
    TestEqual(TEXT("Independent breakthrough volume"), Custom[EUISound::Breakthrough].Gain, .9f);
    TestFalse(TEXT("Invalid row falls back"), Custom.Contains(EUISound::Confirm));
    TestFalse(TEXT("Asset path rejected"), LoadUIClip(TEXT("../click")) != nullptr);

    using A = EZAction;
    TestEqual(TEXT("None"), FUIAudio::CueForAction(A::None), EUISound::None);
    TestEqual(TEXT("Select"), FUIAudio::CueForAction(A::Select), EUISound::None);
    TestEqual(TEXT("Soldier"), FUIAudio::CueForAction(A::Soldier), EUISound::None);
    TestEqual(TEXT("GMPlace"), FUIAudio::CueForAction(A::GMPlace), EUISound::None);
    TestEqual(TEXT("Minimap"), FUIAudio::CueForAction(A::Minimap), EUISound::None);
    TestEqual(TEXT("ReplayScrub"), FUIAudio::CueForAction(A::ReplayScrub), EUISound::None);

    TestEqual(TEXT("Play"), FUIAudio::CueForAction(A::Play), EUISound::BattleStart);
    TestEqual(TEXT("Title Enter"), FUIAudio::CueForAction(A::Roster, 4, true), EUISound::EnterGame);
    TestEqual(TEXT("Nav Roster"), FUIAudio::CueForAction(A::Roster, 1, false), EUISound::Click);
    TestEqual(TEXT("Equip"), FUIAudio::CueForAction(A::Equip), EUISound::Equip);
    TestEqual(TEXT("Promote"), FUIAudio::CueForAction(A::Promote), EUISound::StarUp);
    TestEqual(TEXT("Build"), FUIAudio::CueForAction(A::Build), EUISound::Build);
    TestEqual(TEXT("Cast"), FUIAudio::CueForAction(A::Cast), EUISound::Cast);
    TestEqual(TEXT("Tower choice"), FUIAudio::CueForAction(A::TowerChoice), EUISound::Build);
    TestEqual(TEXT("Improve"), FUIAudio::CueForAction(A::Improve), EUISound::Upgrade);
    TestEqual(TEXT("Sell"), FUIAudio::CueForAction(A::SellTower), EUISound::SellTower);
    TestEqual(TEXT("Recruit"), FUIAudio::CueForAction(A::Recruit), EUISound::Recruit);
    TestEqual(TEXT("Add card"), FUIAudio::CueForAction(A::AddCard), EUISound::AddCard);
    TestEqual(TEXT("Remove card"), FUIAudio::CueForAction(A::RemoveCard), EUISound::RemoveCard);
    TestEqual(TEXT("Swap card"), FUIAudio::CueForAction(A::ConfirmSwap), EUISound::SwapCard);
    TestEqual(TEXT("Set deck"), FUIAudio::CueForAction(A::SetActive), EUISound::SetDeck);

    TestEqual(TEXT("Close"), FUIAudio::CueForAction(A::Close), EUISound::Cancel);
    TestEqual(TEXT("Home"), FUIAudio::CueForAction(A::Home), EUISound::Cancel);
    TestEqual(TEXT("CancelSwap"), FUIAudio::CueForAction(A::CancelSwap), EUISound::Cancel);
    TestEqual(TEXT("RemoveTower"), FUIAudio::CueForAction(A::RemoveTower), EUISound::Cancel);

    TestEqual(TEXT("HandCard"), FUIAudio::CueForAction(A::HandCard), EUISound::Card);
    TestEqual(TEXT("Slot"), FUIAudio::CueForAction(A::Slot), EUISound::Card);
    TestEqual(TEXT("EquipmentSlot"), FUIAudio::CueForAction(A::EquipmentSlot), EUISound::Card);
    TestEqual(TEXT("LobbyTowerSlot"), FUIAudio::CueForAction(A::LobbyTowerSlot), EUISound::Card);
    TestEqual(TEXT("TowerSlot"), FUIAudio::CueForAction(A::TowerSlot), EUISound::Card);
    TestEqual(TEXT("ToggleCardForm"), FUIAudio::CueForAction(A::ToggleCardForm), EUISound::CardForm);
    TestEqual(TEXT("InspectSpecial"), FUIAudio::CueForAction(A::InspectSpecial), EUISound::Card);
    TestEqual(TEXT("ChooseChest"), FUIAudio::CueForAction(A::ChooseChest), EUISound::ChooseChest);

    TestEqual(TEXT("EditAI Grip"), FUIAudio::CueForAction(A::EditAI, int32(EAIEdit::Grip)), EUISound::None);
    TestEqual(TEXT("EditAI Back"), FUIAudio::CueForAction(A::EditAI, int32(EAIEdit::Back)), EUISound::Cancel);
    TestEqual(TEXT("EditAI Clear"), FUIAudio::CueForAction(A::EditAI, int32(EAIEdit::Clear)), EUISound::Cancel);
    TestEqual(TEXT("EditAI Save"), FUIAudio::CueForAction(A::EditAI, int32(EAIEdit::Save)), EUISound::Confirm);
    TestEqual(TEXT("EditAI Install"), FUIAudio::CueForAction(A::EditAI, int32(EAIEdit::Install)), EUISound::Confirm);
    TestEqual(TEXT("EditAI Open"), FUIAudio::CueForAction(A::EditAI, int32(EAIEdit::Open)), EUISound::Click);

    TestEqual(TEXT("Pause"), FUIAudio::CueForAction(A::Pause), EUISound::Click);
    TestEqual(TEXT("Speed"), FUIAudio::CueForAction(A::Speed), EUISound::Click);

    TestFalse(TEXT("First click not debounced"), Audio.ShouldDebounce(EUISound::Click, 10.0));
    Audio.RecordPlayed(EUISound::Click, 10.0);
    TestTrue(TEXT("Within 30 ms debounced"), Audio.ShouldDebounce(EUISound::Click, 10.015));
    TestFalse(TEXT("Different cue not debounced"), Audio.ShouldDebounce(EUISound::Confirm, 10.015));
    TestFalse(TEXT("After 30 ms allowed"), Audio.ShouldDebounce(EUISound::Click, 10.031));

    FBattleEntryDelay Delay;
    TestFalse(TEXT("Inactive delay does not advance"), Delay.Advance(10.0));
    Delay.Begin(10.0);
    TestFalse(TEXT("Rapid tick 1 waits"), Delay.Advance(10.004));
    TestFalse(TEXT("Rapid tick 2 waits"), Delay.Advance(10.008));
    TestFalse(TEXT("Rapid tick 3 waits"), Delay.Advance(10.012));
    TestFalse(TEXT("Rapid tick 4 still waits for MinDelaySeconds"), Delay.Advance(10.016));
    Delay.Begin(20.0);
    TestFalse(TEXT("Slow tick 1 waits for MinTicks"), Delay.Advance(20.20));
    TestFalse(TEXT("Slow tick 2 waits for MinTicks"), Delay.Advance(20.40));
    TestFalse(TEXT("Slow tick 3 waits for MinTicks"), Delay.Advance(20.60));
    TestTrue(TEXT("Slow tick 4 releases battle entry"), Delay.Advance(20.65));
    Delay.Reset();
    TestFalse(TEXT("Reset clears Active"), Delay.Active);
    TestFalse(TEXT("Reset delay does not advance"), Delay.Advance(30.0));

    return true;
}
} // namespace ZGame
#endif
