#include "ZBattleHUD.h"
#include "Algo/AnyOf.h"
#include "ZEquipment.h"
#include "ZLandscapeUI.h"
#include "ZTable.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "ZBoardTexture.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/ObjectKey.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Rendering/SlateRenderer.h"
#endif

using namespace ZGame;

const FString FZCritClip::Directory = TEXT("fx/pvfx/impacts/crit-hit_lit");

bool FZCritClip::Load(FVector2D SheetSize)
{
    Frames.Reset();
    FString Json;
    FRow Manifest;
    if (!FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("B") / Directory / TEXT("manifest.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))
        return false;
    const auto& Rows = Manifest->GetArrayField(TEXT("frames"));
    TArray<FFrame> Loaded;
    float End = 0;
    // The last PVFX frame is a transparent sentinel, never drawn.
    for (int32 I = 0; I + 1 < Rows.Num(); ++I)
    {
        const auto& Row = Rows[I]->AsObject();
        const FVector2D Min(Row->GetNumberField(TEXT("x")), Row->GetNumberField(TEXT("y")));
        const FVector2D Size(Row->GetNumberField(TEXT("w")), Row->GetNumberField(TEXT("h")));
        const FVector2D Pivot(Row->GetNumberField(TEXT("px")), Row->GetNumberField(TEXT("py")));
        const float Duration = Row->GetNumberField(TEXT("ms"));
        if (Duration <= 0 || Size.GetMin() <= 0 || Min.GetMin() < 0 || (SheetSize - Min - Size).GetMin() < 0)
            return false;
        End += Duration;
        Loaded.Add({FBox2d(Min / SheetSize, (Min + Size) / SheetSize), Pivot, Size, End});
    }
    Frames = MoveTemp(Loaded);
    return !Frames.IsEmpty();
}

const FZCritClip::FFrame* FZCritClip::Sample(float Age) const
{
    return Frames.FindByPredicate([Age](const FFrame& Frame) { return Age * 1000 < Frame.EndMs; });
}

float FZCritClip::Pop(float Age)
{
    if (Age < .09f) return .3f + 1.4f * Age / .09f;
    if (Age < .19f) return 1.7f - .8f * (Age - .09f) / .1f;
    if (Age < .29f) return .9f + .2f * (Age - .19f) / .1f;
    if (Age < .39f) return 1.1f - .1f * (Age - .29f) / .1f;
    return 1;
}

namespace
{
constexpr TCHAR BattleSettings[] = TEXT("ZGame.Battle");
constexpr TCHAR AutoPlacementViewKey[] = TEXT("AutoTroopView");
constexpr float PlacementViewDuration = .16f;

struct FPendingBattleEntry
{
    enum class EKind : uint8 { Play, Replay };
    EKind Kind = EKind::Play;
    FString ReplayPath;
    ZGame::FBattleEntryDelay Delay;
};

TMap<FObjectKey, FPendingBattleEntry> PendingBattleEntries;

FZHit HandField(bool Mobile)
{
    return Mobile ? FZHit{{0, 53}, {1334, 633}} : FZHit{{0, 58}, {1559, 898}};
}

FString ProfilePath()
{
    return FPaths::ProjectSavedDir() / TEXT("Landscape.ini");
}

bool IsConstructionTarget(const FBattle& Game, int32 Cell, int32 Side)
{
    if (!Game.Tiles.IsValidIndex(Cell))
        return false;
    const auto& T = Game.Tiles[Cell];
    return T.Side == Side && (T.Site == ESite::Mine || T.Site == ESite::Camp || T.Site == ESite::Tower);
}

} // namespace

void AZBattleHUD::BeginPlay()
{
    Super::BeginPlay();
#if WITH_EDITOR
    if (GetWorld()->WorldType == EWorldType::PIE)
    {
        // Slate caches the font face by filename across PIE runs. The table exporter
        // replaces the subset in place, so a new composite font alone can reuse old glyphs.
        static FDateTime LoadedFontTime;
        const FString Fonts=FPaths::ProjectContentDir()/TEXT("B/fonts");
        const FDateTime FontTime=FMath::Max(IFileManager::Get().GetTimeStamp(*(Fonts/TEXT("landscape-sc.ttf"))),
                                            IFileManager::Get().GetTimeStamp(*(Fonts/TEXT("lobby-sc.ttf"))));
        if (LoadedFontTime != FontTime && FSlateApplication::IsInitialized())
        {
            FSlateApplication::Get().GetRenderer()->FlushFontCache(TEXT("ZGameClient landscape font refresh"));
            LoadedFontTime = FontTime;
        }

        // Possessing after simulation can reset the view target to the controller (no default pawn).
        FEditorDelegates::OnSwitchBeginPIEAndSIE.AddWeakLambda(this, [this](bool Simulating)
        {
            if (!Simulating && InBattle && PlayerOwner && IsValid(Table) && GEditor && GEditor->PlayWorld == GetWorld())
                PlayerOwner->SetViewTarget(Table);
        });
    }
#endif
    PlayerOwner->bShowMouseCursor = true;
    PlayerOwner->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(
        EMouseLockMode::DoNotLock));
    Loaded = Game.Load();
    Mobile = PLATFORM_IOS || PLATFORM_ANDROID;
#if !UE_BUILD_SHIPPING
    Mobile |= FParse::Param(FCommandLine::Get(), TEXT("ZMobile"));
    if (FParse::Param(FCommandLine::Get(), TEXT("ZTitleClassic")))
        TitleArt = EZTitleArt::Classic;
    else if (FParse::Param(FCommandLine::Get(), TEXT("ZTitleDusk")))
        TitleArt = EZTitleArt::Dusk;
    else if (FParse::Param(FCommandLine::Get(), TEXT("ZTitleSiege")))
        TitleArt = EZTitleArt::Siege;
    else if (FParse::Param(FCommandLine::Get(), TEXT("ZTitleBreach")))
        TitleArt = EZTitleArt::Breach;
    else if (FParse::Param(FCommandLine::Get(), TEXT("ZTitleSortie")))
        TitleArt = EZTitleArt::Sortie;
    else if (FParse::Param(FCommandLine::Get(), TEXT("ZTitleClash")))
        TitleArt = EZTitleArt::Clash;
    else if (FParse::Param(FCommandLine::Get(), TEXT("ZTitleLegion")))
        TitleArt = EZTitleArt::Legion;
    Preview = FParse::Param(FCommandLine::Get(), TEXT("ZAutoBattle"));
#endif
    if (Loaded)
    {
        for (const auto& Tower : Game.Towers)
            if (Tower->GetIntegerField(TEXT("level")) == 1)
                MinTowerPrice = FMath::Min(MinTowerPrice, Tower->GetIntegerField(TEXT("price")));
        MapIndex = Game.MapFor(Mobile);
        // Use the complete enabled roster so a rank filter never hides a race.
        for (const auto& Card : Game.Cards)
            if (Card.RaceId > 0)
                CandidateRaces.FindOrAdd(Card.RaceId, Card.Race);
        CandidateRaces.KeySort(TLess<int32>());
        for (auto& Deck : Decks)
            Deck = Game.Deck[0];
        Decks[1] = Game.Deck[1];
        // Rendered control tests use the demo roster, independent of the player's save.
        if (!(Preview && FParse::Param(FCommandLine::Get(), TEXT("ZCheckUI"))))
        {
            GConfig->GetBool(BattleSettings, AutoPlacementViewKey, AutoPlacementView, GGameUserSettingsIni);
            Restore();
            RestoreAI();
        }
        ResetSelection(BattleLobby);
        UIAudio.Load();
    }
    Interface = CreateWidget<UZLandscapeUI>(PlayerOwner, UZLandscapeUI::StaticClass());
    Interface->HUD = this;
    Interface->AddToViewport();
    Interface->SetVisibility(ESlateVisibility::Visible);
    Interface->SetIsFocusable(false);
    Interface->ForceVolatile(true);
    Configure();
    if (Loaded)
    {
        OpenMatchClock();
        // A replay or direct connection owns the screen, including its error notice.
        if (!Preview && !Online() && !InBattle && NoticeTime <= 0)
            Pane = TitlePane;
#if WITH_DEV_AUTOMATION_TESTS
        if (Pane == TitlePane && FParse::Param(FCommandLine::Get(), TEXT("ZCheckTitle")))
            TestStep = 0;
#endif
    }
    if (Loaded && Preview && !Online() && !Watching())
    {
#if !UE_BUILD_SHIPPING
        int32 PreviewId = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("ZMap="), PreviewId))
        {
            const int32 Index =
                Game.Maps.IndexOfByPredicate([=](auto M) { return M->GetIntegerField(TEXT("id")) == PreviewId; });
            if (Index >= 0)
                MapIndex = Index;
        }
#endif
        Start(true);
#if WITH_DEV_AUTOMATION_TESTS
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckUI")))
        {
            TestStep = 0;
            Match->Manual = true;
        }
#endif
#if !UE_BUILD_SHIPPING
        if (FParse::Param(FCommandLine::Get(), TEXT("ZInspect")))
        {
            if (Mobile)
                ReportOpen = true;
            else
                Selected =
                    Game.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Site == ESite::Camp && T.Side == 0; });
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ZManual")))
            SendOrder({EMatchOp::Auto, 0});
        if (InBattle && FParse::Param(FCommandLine::Get(), TEXT("ZCheckView")))
        {
            const auto& L = Table->Centers[Game.Castle[0]];
            const auto& R = Table->Centers[Game.Castle[1]];
            const auto InitialPan = Table->Pan;
            const float InitialZoom = Table->Zoom;
            int32 Failures = L.Y >= R.Y, Picks = 0;
            for (int32 Step = AZTable::MinZoomStep; Step <= AZTable::MaxZoomStep; ++Step)
            {
                Table->Zoom = Step / 10.f;
                Table->Focus({94, -48});
                Configure();
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                {
                    const auto& C = Table->Centers[I];
                    auto CheckPick = [&](FVector Point)
                    {
                        ++Picks;
                        Failures += Table->Pick(Table->ProjectAt(Point)) != I;
                    };
                    CheckPick(C);
                    for (int32 K = 0; K < 6; ++K)
                    {
                        const auto Across = Table->Corner(K) + Table->Corner(K + 1);
                        CheckPick(C + Across * .2);
                        // A point on a visible front step must pick the raised tile.
                        if (Across.X < -50 && Game.Tiles[I].Adjacent.ContainsByPredicate([&](int32 N)
                            {
                                return (Table->Centers[N] - C - Across).SizeSquared2D() < 1. &&
                                       Table->Centers[N].Z < C.Z - 6;
                            }))
                            CheckPick(C + Across * .48 - FVector::UpVector * 4);
                    }
                }
            }
            if (Failures)
            {
                UE_LOG(LogTemp, Error, TEXT("Board projection failed for %d points"), Failures);
            }
            else
            {
                UE_LOG(LogTemp, Display, TEXT("Board projection OK, %d picks"), Picks);
            }
            Table->Zoom = InitialZoom;
            Table->Pan = InitialPan;
            Configure();
        }
#endif
    }
}

void AZBattleHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    PendingBattleEntries.Remove(FObjectKey(this));
    BattleMusic.Stop();
    UIAudio.Stop();
    Match.Reset();
    CloseAINameInput();
#if WITH_EDITOR
    FEditorDelegates::OnSwitchBeginPIEAndSIE.RemoveAll(this);
#endif
    if (Interface)
        Interface->RemoveFromParent();
    if (IsValid(Table))
        Table->Destroy();
    Super::EndPlay(Reason);
}

void AZBattleHUD::Restore()
{
    FString Text;
    if (FFileHelper::LoadFileToString(Text, *ProfilePath()))
        DecodeProfile(Text);
}

// decks-v2 and decks-v3 reserve ten fields per preset before the progression data.
static constexpr int32 SavedDeckSlots = 10;

void AZBattleHUD::DecodeProfile(const FString& Text)
{
    TArray<FString> Parts;
    Text.ParseIntoArrayWS(Parts);
    constexpr int32 LegacySize = 8;
    if (Parts.Num() < 3 + LegacySize) return;
    const bool SingleDeck = Parts.Num() == 3 + LegacySize;
    const bool VariableDecks = !SingleDeck && Parts[4] == TEXT("decks-v3");
    const bool NewDecks = VariableDecks || (!SingleDeck && Parts[4] == TEXT("decks-v2"));
    const int32 FirstDeck = NewDecks ? 5 : 4;
    const int32 SavedSize = NewDecks ? SavedDeckSlots : LegacySize;
    const int32 CardsAt = FirstDeck + UE_ARRAY_COUNT(Decks) * SavedSize;
    if (!SingleDeck && Parts.Num() < CardsAt) return;
    const int32 CastlesAt = Parts.IndexOfByKey(TEXT("castles-v1"));
    for (int32 I = 0; I < UE_ARRAY_COUNT(CastlePresets); ++I)
    {
        int32 Id = 0;
        const int32 At = CastlesAt + 1 + I;
        CastlePresets[I] = CastlesAt > CardsAt && Parts.IsValidIndex(At) && LexTryParseString(Id, *Parts[At]) &&
            CastleTraits::Valid(ECastleRace(Id)) ? ECastleRace(Id) : ECastleRace::Human;
    }
    if (CastlesAt > CardsAt) Parts.SetNum(CastlesAt);
    for (auto& Set : TowerPresets) Set = {};
    const int32 TowersAt = Parts.IndexOfByKey(TEXT("towers-v1"));
    if (TowersAt > CardsAt)
    {
        int32 P = TowersAt + 1;
        for (auto& Set : TowerPresets)
        {
            FTowerLoadout Saved;
            bool Complete = true;
            for (int32& Kind : Saved.Kinds)
            {
                Complete &= Parts.IsValidIndex(P) && LexTryParseString(Kind, *Parts[P]);
                ++P;
            }
            if (Complete && Game.ValidTowers(Saved)) Set = Saved;
        }
        Parts.SetNum(TowersAt);
    }
    // Keep the original slots even when an older profile mixed tower races.
    for (int32 I = 0; I < UE_ARRAY_COUNT(TowerPresets); ++I)
        Game.RemoveForeignTowers(TowerPresets[I], CastlePresets[I]);
    for (auto& Set : EquipmentSets) Set = {};
    int32 EquipmentAt = Parts.IndexOfByKey(TEXT("equipment-v2"));
    const bool LegacySlots = EquipmentAt == INDEX_NONE;
    if (LegacySlots) EquipmentAt = Parts.IndexOfByKey(TEXT("equipment-v1"));
    if (EquipmentAt > CardsAt)
    {
        int32 P = EquipmentAt + 1;
        const int32 RankMarker = P + UE_ARRAY_COUNT(EquipmentSets) * Equipment::EquippedCount;
        const bool HasRanks = !LegacySlots && Parts.IsValidIndex(RankMarker) &&
            Parts[RankMarker] == TEXT("equipment-ranks-v1");
        for (auto& Set : EquipmentSets)
        {
            Equipment::FLoadout Saved;
            bool Complete = true;
            for (int32 I = 0; I < (LegacySlots ? 3 : Equipment::EquippedCount); ++I)
            {
                Complete &= Parts.IsValidIndex(P) && LexTryParseString(Saved.Ids[I], *Parts[P]);
                if (Saved.Ids[I] == int32(Equipment::EEffect::Retired)) Saved.Ids[I] = INDEX_NONE;
                const int32 RankIndex = RankMarker + P - EquipmentAt;
                int32 Rank = 0;
                if (HasRanks && Parts.IsValidIndex(RankIndex) && LexTryParseString(Rank, *Parts[RankIndex]))
                    Saved.SetRank(I, Rank);
                ++P;
            }
            if (Complete && Saved.Valid()) Set = Saved;
        }
        Parts.SetNum(EquipmentAt);
    }
    auto Read = [&](int32 I) { return FCString::Atoi(*Parts[I]); };
    Wins = Read(0);
    Games = Read(1);
    auto DeckAt = [&](int32 K)
    {
        TArray<int32> Out;
        for (int32 I = 0; I < SavedSize; ++I)
        {
            const int32 Id = Read(K + I);
            if (VariableDecks && Id == 0) continue;
            Out.Add(Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; }));
        }
        if (!VariableDecks || !Game.ValidDeck(Out)) Game.CompleteDeck(Out);
        return Out;
    };
    if (SingleDeck)
    {
        auto Old = DeckAt(3);
        if (Game.ValidDeck(Old))
            Decks[0] = Old;
    }
    else
    {
        if (Game.Maps.IsValidIndex(Read(2)))
            MapIndex = Read(2);
        ActivePreset = FMath::Clamp(Read(3), 0, 2);
        for (int32 I = 0; I < 3; ++I)
        {
            auto Saved = DeckAt(FirstDeck + I * SavedSize);
            if (Game.ValidDeck(Saved))
                Decks[I] = Saved;
        }
        // Old profiles contain only id/stars/shards. Keep the demo material balance on migration.
        const bool HasProgress = Parts.IsValidIndex(CardsAt) && Parts[CardsAt] == TEXT("cards-v2");
        const int32 Stride = HasProgress ? 5 : 3;
        for (int32 I = CardsAt + int32(HasProgress); I + Stride <= Parts.Num(); I += Stride)
            for (auto& Card : Game.Cards)
                if (Card.Id == Read(I))
                {
                    Card.Stars = FMath::Clamp(Read(I + 1), 1, 4);
                    Card.Shards = FMath::Max(0, Read(I + 2));
                    if (HasProgress)
                        Card.AdvMats = FMath::Max(0, Read(I + 3));
                    Card.Advanced = HasProgress && Card.Stars == 4 && Read(I + 4) == 1;
                    break;
                }
    }
    Preset = ActivePreset;
    Game.Deck[0] = Decks[ActivePreset];
    Game.CastleRaces[0] = CastlePresets[ActivePreset];
    Game.TowerSets[0] = TowerPresets[ActivePreset];
}

bool AZBattleHUD::Save()
{
    if (Preview || FFileHelper::SaveStringToFile(EncodeProfile(), *ProfilePath()))
        return true;
    Message(TEXT("存档写入失败"));
    return false;
}

void AZBattleHUD::ResetAllStars()
{
    // Refund each card's own costs once, including cards outside the three decks.
    auto Previous = Game.Cards;
    for (auto& C : Game.Cards)
    {
        C.Shards = FMath::Min<int64>(MAX_int32, C.Shards + C.RefundShards());
        C.AdvMats = FMath::Min<int64>(MAX_int32, int64(C.AdvMats) + C.RefundMaterials());
        C.Stars = 1;
        C.Advanced = false;
    }
    GMPanel = EZGMPanel::Closed;
    if (!Save())
    {
        Game.Cards = MoveTemp(Previous);
        return;
    }
    ClearTip();
    if (!InBattle)
        InspectForm = EUnitForm::Standard;
    PromotedCard = SwapSlot = INDEX_NONE;
    PromoteTime = SwapTime = 0;
    if (InBattle)
        Game.GMUsed = true;
    Message(TEXT("所有兵种已重置为 1 星，材料已返还"));
}

FString AZBattleHUD::EncodeProfile() const
{
    // Keep the fixed offsets for progression and loadouts. Zero is an intentionally vacant slot.
    FString Text = FString::Printf(TEXT("%d %d %d %d decks-v3"), Wins, Games, MapIndex, ActivePreset);
    for (const auto& D : Decks)
        for (int32 I = 0; I < SavedDeckSlots; ++I)
            Text += FString::Printf(TEXT(" %d"), D.IsValidIndex(I) ? Game.Cards[D[I]].Id : 0);
    Text += TEXT(" cards-v2");
    for (const auto& C : MakeConstArrayView(Game.Cards).Left(Game.PlayerCardCount))
        Text += FString::Printf(TEXT(" %d %d %d %d %d"), C.Id, C.Stars, C.Shards, C.AdvMats, int32(C.Advanced));
    Text += TEXT(" equipment-v2");
    for (const auto& Set : EquipmentSets)
        for (int32 Id : Set.Ids)
            Text += FString::Printf(TEXT(" %d"), Id);
    if (Algo::AnyOf(EquipmentSets, [](const auto& Set) { return Set.HasGMRanks(); }))
    {
        Text += TEXT(" equipment-ranks-v1");
        for (const auto& Set : EquipmentSets)
            for (int32 Rank : Set.GMRanks)
                Text += FString::Printf(TEXT(" %d"), Rank);
    }
    Text += TEXT(" towers-v1");
    for (const auto& Set : TowerPresets)
        for (int32 Kind : Set.Kinds)
            Text += FString::Printf(TEXT(" %d"), Kind);
    Text += TEXT(" castles-v1");
    for (const auto Race : CastlePresets)
        Text += FString::Printf(TEXT(" %d"), int32(Race));
    return Text;
}

void AZBattleHUD::Start(bool bAutoBattle)
{
    if (const FString Error = Game.DeckError(Decks[ActivePreset]); !Error.IsEmpty())
        return Message(Error);
    Match->Running = false;
    int32 Seed = Preview ? 456 : FMath::Rand();
#if !UE_BUILD_SHIPPING
    if (Preview)
        FParse::Value(FCommandLine::Get(), TEXT("ZSeed="), Seed);
#endif
    bool UseHand = HandRules::Enabled;
#if WITH_DEV_AUTOMATION_TESTS
    // Historic art and UI fixtures set up construction lots, even in a card build.
    if (Preview && FParse::Param(FCommandLine::Get(), TEXT("ZCheckUI")))
        UseHand = FParse::Param(FCommandLine::Get(), TEXT("ZCheckHand")) ||
                  FParse::Param(FCommandLine::Get(), TEXT("ZInfectionTurn"));
#endif
    Game.Deck[0] = Decks[ActivePreset];
    // Solo only. Start deals both opening hands before the replay records the decks.
    if (UseHand)
    {
        Game.RemoveForeignTowers(TowerPresets[ActivePreset], CastlePresets[ActivePreset]);
        Game.Deck[1] = Game.Deck[0];
        Game.CastleRaces[0] = CastlePresets[ActivePreset];
        Game.CastleRaces[1] = Game.CastleRaces[0] == ECastleRace::Human ? ECastleRace::Undead : ECastleRace::Human;
    }
    Game.Loadouts[0] = EquipmentSets[ActivePreset];
    Game.TowerSets[0] = TowerPresets[ActivePreset];
    Game.Start(MapIndex, Seed, UseHand);
    // Release the lobby preview before the table loads the mipmapped skyline.
    Images.Remove(TEXT("textures/sunken_pass/vista"));
    Game.Auto = bAutoBattle;
    Match->Begin(Game, Seed);
#if !UE_BUILD_SHIPPING
    // Establish the preview's initial tile colors before the first frame, without replaying old captures.
    int32 Advance = 0;
    if (bAutoBattle && FParse::Value(FCommandLine::Get(), TEXT("ZTicks="), Advance))
    {
        // Existing preview commands specify elapsed tenths, including the countdown.
        const int32 Steps = BattleTime::FromTenths(FMath::Clamp(Advance, 0, 1800));
        for (int32 I = 0; I < Steps && Game.Winner == -2; ++I)
            Match->Step(Game);
    }
#endif
    ShowBattle();
}

void AZBattleHUD::ShowBattle()
{
    MapIndex = Game.Maps.IndexOfByPredicate([this](const FRow& R) { return R->GetIntegerField(TEXT("id")) == Game.MapId; });
    if (CritClip.Frames.IsEmpty())
    {
        const auto* Sheet = Image(FZCritClip::Directory / TEXT("sheet"));
        if (!Sheet || !CritClip.Load({double(Sheet->GetSizeX()), double(Sheet->GetSizeY())}))
            UE_LOG(LogTemp, Warning, TEXT("Critical sprite unavailable, using animated numbers only"));
    }
    if (!Table)
        Table = GetWorld()->SpawnActor<AZTable>();
    if (Table)
    {
        Table->bTopDown = false;
        Table->bPlacementView = false;
        Table->PlacementBlend = 0;
        Table->BuildBlend = 0;
#if !UE_BUILD_SHIPPING
        Table->bTopDown = Preview && FParse::Param(FCommandLine::Get(), TEXT("ZClassicView"));
#endif
    }
    if (!Table || !Table->Setup(Game, Mobile))
    {
        LeaveMatch();
        Message(TEXT("战场资源加载失败"));
        return;
    }
    Table->Scenic = false;
#if !UE_BUILD_SHIPPING
    Table->Scenic = Preview && !Mobile && FParse::Param(FCommandLine::Get(), TEXT("ZScenic"));
#endif
    Paused = Overview = false;
    CommandMenuOpen = false;
    BattlePopup = EZAction::None;
    SpecialFocus = INDEX_NONE;
    SpecialPoolShownAt = SpecialPoolExitAt = -1;
    PairSource = PairTarget = INDEX_NONE;
    GMPanel = EZGMPanel::Closed;
    GMSide = 0;
    ChoosingSite = false;
    TowerCell = Hovered = INDEX_NONE;
    if (!Preview || FParse::Param(FCommandLine::Get(), TEXT("ZCheckUI")))
        Table->Focus({Table->Span().X * (MySide() ? .25 : -.25), 0});
    ReportOpen = !Mobile;
    UnitDetails = Ranks[0] = Ranks[1] = Troops = {};
    DragList = nullptr;
    SelectedSoldier = INDEX_NONE;
    Selected = -1;
    DragCard = -1;
    PickedToken = INDEX_NONE;
    Report = 0;
    Preset = ActivePreset;
    ResetSelection();
    Speed = 1;
    Accumulator = NoticeTime = 0;
    TowerNotice = false;
    ResultShownAt = -1;
    BattleMusic.Stop();
    Match->Running = InBattle = true;
    Match->Rate = 1;
    Table->SetActorHiddenInGame(false);
    Configure();
    FrameTable();
    PlayerOwner->SetViewTarget(Table);
    UE_LOG(LogTemp, Display, TEXT("ZGame landscape %dx%d, compact %d"), Game.Cols, Game.Rows, Mobile);
}

void AZBattleHUD::Message(FString Value)
{
    TowerNotice = false;
    Notice = MoveTemp(Value);
    NoticeTime = Notice.IsEmpty() ? 0 : 2;
}

UTexture2D* AZBattleHUD::Image(const FString& Path, bool Grayscale)
{
    const FString GrayKey = Grayscale ? TEXT("gray:") + Path : FString();
    const FString& Key = Grayscale ? GrayKey : Path;
    if (auto Found = Images.Find(Key))
        return Found->Get();
    // Don't pin a 1024² texture and its mip chain for every visited card.
    if (Path.StartsWith(TEXT("card_hd/cardsbg/")))
    {
        if (DetailBackgrounds.Num() == 2)
        {
            Images.Remove(DetailBackgrounds[0]);
            DetailBackgrounds.RemoveAt(0);
        }
        DetailBackgrounds.Add(Key);
    }
    TArray<uint8> Bytes;
    UTexture2D* Tex = nullptr;
    if (FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectContentDir() / TEXT("B") / (Path + TEXT(".png")))))
    {
        const bool Mipmapped = Path.StartsWith(TEXT("card_hd/")) || Path.StartsWith(TEXT("tower/")) ||
                               Path.StartsWith(TEXT("common/title/")) || Path.StartsWith(TEXT("common/results/")) ||
                               Path.StartsWith(TEXT("common/lobby/")) ||
                               (Path.StartsWith(TEXT("cardsbg/")) && Path.EndsWith(TEXT("-hd"))) ||
                               Path.StartsWith(TEXT("buildings/abbey/")) ||
                               Path.StartsWith(TEXT("common/buttons/")) || Path.StartsWith(TEXT("common/cards/card-frame-"));
        Tex = Mipmapped || Grayscale ? ZGame::BoardTexture(Bytes, false, false, Grayscale)
                                     : FImageUtils::ImportBufferAsTexture2D(Bytes);
    }
    if (!Tex)
        UE_LOG(LogTemp, Warning, TEXT("Missing sprite %s"), *Path);
    Images.Add(Key, Tex);
    return Tex;
}

void AZBattleHUD::Configure()
{
    int32 W, H;
    PlayerOwner->GetViewportSize(W, H);
    if (W <= 0 || H <= 0)
    {
        W = 1280;
        H = 720;
    }
    Screen = FVector2D(W, H);
    FMargin Safe(0);
    if (Mobile)
        FSlateApplication::Get().GetSafeZoneSize(Safe, Screen);
    FVector2D Design = Mobile ? FVector2D(1334, 750) : FVector2D(1920, 1080);
    Ratio =
        FMath::Max(.01, FMath::Min((W - Safe.Left - Safe.Right) / Design.X, (H - Safe.Top - Safe.Bottom) / Design.Y));
    Origin = (Screen - Design * Ratio + FVector2D(Safe.Left - Safe.Right, Safe.Top - Safe.Bottom)) / 2;
    if (InBattle)
    {
        // The far view recentres the board without introducing a per-map zoom fraction.
        const bool Scenic = Table->Scenic || Game.Winner != -2;
        const FVector2D Board = Deploying() ? FVector2D(GMBoardWidth(), Design.Y - 60)
                                             : Mobile ? FVector2D(1334, 580) : FVector2D(1559, 840);
        const FVector2D Area = Scenic ? Screen : Board * Ratio;
        const double ScenicY = Table->bTopDown ? FMath::Min(Screen.X * .236, Screen.Y * .505) : Screen.Y * .653;
        const double Top = Table->TopDownAmount();
        const double Height = Overview ? .5 : FMath::Lerp(.65, .5, Top);
        const FVector2D Center = Scenic ? FVector2D(Screen.X * .5, Overview ? Screen.Y * .5 : ScenicY)
                                 : Origin + FVector2D(Board.X * .5, (Deploying() ? 60 : Mobile ? 50 : 58) +
                                                                   Board.Y * Height) * Ratio;
        // The pass has fourteen rows on both platforms. Leave the gateway above the back rank.
        const double PlayScale = Game.MapId == SunkenPassId ? (Mobile ? .91 : 1.16) : 1.32;
        const float Scale = !Scenic ? FMath::Lerp(PlayScale, 1.13, Top) * Ratio
                           : Table->bTopDown ? FMath::Min(Screen.X / 1850., Screen.Y / 900.)
                                             : FMath::Min(Screen.X / 1360., Screen.Y / 630.);
        Table->Layout(Screen, Center, Area, Scale, Overview);
    }
}

void AZBattleHUD::ClearTip()
{
    Tip = 0;
    TipInlineLink = INDEX_NONE;
    TipPath.Reset();
}

FZUnitInspection AZBattleHUD::UnitInspection() const
{
    if (!InBattle) return {};
    const int32 Side = MySide();
    // Each deal has its own stars, even if another soldier of this type is already on the field.
    if (const int32 Token = DraggingHand() ? INDEX_NONE : ActiveToken(); Token != INDEX_NONE)
    {
        if (const auto* Item = Game.Hands[Side].Find(Token); Item && (Item->IsTroop() || Item->IsBuilding()))
            return {Item->Card, Item->Advanced() ? EUnitForm::Advanced : EUnitForm::Base,
                    FMath::Min(4, Item->Level), nullptr, Item};
        return {};
    }
    const auto* U = Game.Soldier(SelectedSoldier);
    if (!U && Game.Tiles.IsValidIndex(Selected))
        U = Game.TowerGuard(Game.Tiles[Selected]);
    if (U)
        return {U->Card, U->Form, U->Stars(Game.Cards[U->Card]), U};
    if (InspectingCard())
        return {Inspect, InspectForm, Game.Cards[Inspect].BattleStars(Side, InspectForm)};
    return {};
}

void AZBattleHUD::RefreshSoldierSelection()
{
    // The report groups all forms. A troop selection follows only the displayed form.
    const auto* Unit = Game.Soldier(SelectedSoldier);
    if (InspectingCard())
    {
        auto Matches = [this](const FSoldier& U)
        {
            return U.Side == MySide() && U.Card == Inspect && U.HP > 0 &&
                   (InspectForm == EUnitForm::Standard || Game.Cards[Inspect].BattleForm(MySide(), U.Form) == InspectForm);
        };
        if (!Unit || !Matches(*Unit))
            Unit = Game.Army.FindByPredicate(Matches);
    }
    if (!Unit && SelectedSoldier != INDEX_NONE && !InspectingCard())
        ClearTip();
    SelectedSoldier = Unit ? Unit->Serial : INDEX_NONE;
}

void AZBattleHUD::FocusEquipment(int32 Id)
{
    EquipmentFocus = Id;
    EquipmentRank = ChosenSlot == INDEX_NONE ? Equipment::Cards[Id].DefaultRank : PendingEquipmentRank;
    RevealEquipment = true;
}

bool AZBattleHUD::SelectFirstEquipment()
{
    for (int32 Id = 0; Id < Equipment::CardCount; ++Id)
        if (MatchesEquipment(Id))
        {
            FocusEquipment(Id);
            return true;
        }
    return false;
}

void AZBattleHUD::ResetSelection(int32 NewPane)
{
    if (Pane == TitlePane && NewPane != TitlePane)
    {
        // Keep the warmed lobby images, release the title-only art.
        for (auto It = Images.CreateIterator(); It; ++It)
            if (It.Key().StartsWith(TEXT("common/title/")))
                It.RemoveCurrent();
        Hits.Reset();
    }
    RaceMenuOpen = false;
    CastleMenuOpen = false;
    if (NewPane == SpecialPane && Pane != SpecialPane)
    {
        SpecialFocus = 0;
        SpecialGrid = {};
    }
    ChosenSlot = INDEX_NONE;
    if (NewPane == EquipmentPane && Pane != EquipmentPane)
    {
        EquipmentGrid = {};
        EquipmentFilter = 0;
        SelectFirstEquipment();
    }
    ShowCardOdds = false;
    SetTip = 0;
    AimDeathBook = false;
    PassiveSlot = INDEX_NONE;
    PromoteTime = SwapTime = 0;
    ClearTip();
    if (TowerNotice) Message({});
    Pane = NewPane;
    if (Pane == 2) Candidates = {};
    TowerPage = 0;
    ChosenTowerSlot = TowerForm = INDEX_NONE;
    Comparing = false;
    SwapCandidate = INDEX_NONE;
    Slot = FMath::Clamp(Slot, 0, EditingDeck().Num() - 1);
    Inspect = EditingDeck()[Slot];
    InspectForm = EUnitForm::Standard;
}

TArray<int32> AZBattleHUD::CandidateCards() const
{
    // Browsing keeps the configured order across presets. Replacement lists put unused cards first.
    TArray<int32> Ordered;
    Ordered.Reserve(Game.PlayerCardCount);
    TArray<int32, TInlineAllocator<DeckSize>> InGroup;
    for (int32 I = 0; I < Game.PlayerCardCount; ++I)
    {
        const auto& C = Game.Cards[I];
        if ((FilterRace && C.RaceId != FilterRace) || (FilterRank && C.Rank != FilterRank))
            continue;
        if (Pane != AllCardsPane && EditingDeck().Contains(I))
        {
            if (Pane != AddCardPane) InGroup.Add(I);
        }
        else
            Ordered.Add(I);
    }
    Ordered.Append(InGroup);
    return Ordered;
}

void AZBattleHUD::ResetCandidates()
{
    Candidates.Offset = 0;
    if (Pane != AllCardsPane && Pane != AddCardPane)
        return;
    // Keep the inspected card if visible on the first page after a preset or filter change.
    const auto Cards = CandidateCards();
    if (Pane == AddCardPane && Cards.IsEmpty())
        Inspect = EditingDeck()[Slot];
    const auto Page = CandidatePageSize();
    if (!Cards.IsEmpty() && !MakeConstArrayView(Cards).Left(Page.X * Page.Y).Contains(Inspect))
    {
        TGuardValue<bool> Silent(SuppressUIAudio, true);
        Activate(EZAction::Choose, Cards[0]);
    }
}

void AZBattleHUD::CompareCard(int32 To, int32 Card)
{
    Slot = To;
    Inspect = Card;
    InspectForm = EUnitForm::Standard;
    PromoteTime = SwapTime = 0;
    ClearTip();
    Comparing = EditingDeck()[Slot] != Inspect;
    NoticeTime = 0;
}

TArray<int32> AZBattleHUD::ProposedDeck(int32 To, int32 Card) const
{
    auto Deck = EditingDeck();
    const int32 Old = Deck.Find(Card);
    if (Old >= 0)
        Deck.Swap(Old, To);
    else
        Deck[To] = Card;
    return Deck;
}

FString AZBattleHUD::DeckLimitText() const
{
    const auto Limits = Game.DeckLimits();
    return FString::Printf(TEXT("已上阵 %d/%d   ·   至少 %d 张，普通、稀有、史诗各至少 1 张   ·   史诗最多 %d 张，传说最多 %d 张"),
                           EditingDeck().Num(), Limits.Size, MinDeckSize, Limits.MaxEpics, Limits.MaxLegendaries);
}

void AZBattleHUD::ApplySwap(int32 To, int32 Card)
{
    if (To == EditingDeck().Num())
    {
        if (EditingDeck().Contains(Card)) return;
        auto Proposed = EditingDeck();
        Proposed.Add(Card);
        return ApplyDeck(MoveTemp(Proposed), To);
    }
    if (!EditingDeck().IsValidIndex(To) || EditingDeck()[To] == Card)
        return;
    ApplyDeck(ProposedDeck(To, Card), To);
}

void AZBattleHUD::ApplyDeck(TArray<int32> Proposed, int32 ChangedSlot, bool Removed)
{
    if (const FString Error = Game.DeckError(Proposed); !Error.IsEmpty())
        return Message(Error);
    Swap(Decks[Preset], Proposed);
    if (!Save())
    {
        Swap(Decks[Preset], Proposed);
        return;
    }
    if (ActivePreset == Preset)
        Game.Deck[0] = EditingDeck();
    Slot = ChangedSlot;
    NoticeTime = 0;
    const bool KeepCard = Removed && Pane == AllCardsPane;
    const int32 PreviousCard = Inspect;
    ResetSelection(KeepCard ? AllCardsPane : 0);
    if (KeepCard)
    {
        TGuardValue<bool> Silent(SuppressUIAudio, true);
        Activate(EZAction::Choose, PreviousCard);
    }
    if (!Removed)
    {
        SwapSlot = Slot;
        SwapTime = SwapDuration;
    }
}

void AZBattleHUD::PlaceGM(int32 Cell)
{
    using A = EZAction;
    FString Error;
    switch (GMTool)
    {
    case A::GMCard:
        if (GMTab == A::GMBuildings)
            Error = Game.GMBuild(GMSide, Cell, ESite::Camp, GMIndex);
        else
        {
            Error = Game.GMSpawn(GMSide, Cell, GMIndex, GMTab == A::GMAdvanced);
            if (Error.IsEmpty())
                Cell = Game.Army.Last().Cell;
        }
        break;
    case A::GMMine:
        Error = Game.GMBuild(GMSide, Cell, ESite::Mine);
        break;
    case A::GMTower:
        Error = Game.GMBuild(GMSide, Cell, ESite::Tower, GMIndex);
        break;
    case A::GMUpgrade:
        Error = Game.GMUpgradeCamp(Cell);
        break;
    default:
        Error = TEXT("请先从右侧选择兵种或建筑");
        break;
    }
    GMLastCell = Error.IsEmpty() ? Cell : INDEX_NONE;
    Message(MoveTemp(Error));
}

void AZBattleHUD::GMSpawnDeck()
{
    if (!InBattle || Watching() || Online())
    {
        Message(TEXT("请在单机战场使用"));
        return;
    }
    if (GMPausesMatch())
        return;
    FString Error = Game.GMSpawnDeck();
    if (!Error.IsEmpty())
    {
        Message(MoveTemp(Error));
        return;
    }
    if (GMPanel == EZGMPanel::Menu)
        HandleGM(EZAction::ToggleGM, 0);
    Message(FString::Printf(TEXT("双方各出兵 %d 名，本局不计战绩"), Game.Deck[0].Num()));
}

TArray<FHandCard> AZBattleHUD::GMHandOptions() const
{
    using A = EZAction;
    TArray<FHandCard> Options;
    if (GMTab == A::GMHandTroops)
    {
        for (int32 Card = 0; Card < Game.PlayerCardCount; ++Card)
            Options.Add({INDEX_NONE, Card, GMHandLevel});
        return Options;
    }
    for (int32 I = 0; I < Game.HandConfig.Specials.Num(); ++I)
    {
        const FHandCard Special{INDEX_NONE, INDEX_NONE, 0, INDEX_NONE, false, I};
        if (GMTab == A::GMHandSpecials)
            Options.Add(Special);
        else if (Game.HandConfig.Specials[I].Effect == ESpecialEffect::Camp)
        {
            for (int32 Card = 0; Card < Game.PlayerCardCount; ++Card)
            {
                if (!Game.CanMakeBuilding(Special, {INDEX_NONE, Card, GMHandLevel})) continue;
                // Overlapping kits can produce identical ready-made camps.
                if (Options.ContainsByPredicate([Card](const FHandCard& C) { return C.Card == Card; }))
                    continue;
                Options.Add({INDEX_NONE, Card, GMHandLevel, INDEX_NONE, false, I});
            }
        }
    }
    return Options;
}

void AZBattleHUD::HandleGM(EZAction Action, int32 I)
{
    using A = EZAction;
    if (Action == A::ToggleGM || Action == A::GMBack)
    {
        GMPanel = GMPanel == EZGMPanel::Closed || (Action == A::GMBack && GMPanel != EZGMPanel::Menu)
                      ? EZGMPanel::Menu : EZGMPanel::Closed;
        GMTool = A::None;
        Hovered = GMLastCell = INDEX_NONE;
        NoticeTime = 0;
        return;
    }
    if (InBattle && Game.HandMode && Game.Winner == -2 && !Online() && !Watching() &&
        (GMPanel == EZGMPanel::Hand || (GMPanel == EZGMPanel::Menu && Action == A::GMHandTroops)))
    {
        if (Action == A::GMHandTroops || Action == A::GMHandSpecials || Action == A::GMHandCamps)
        {
            GMPanel = EZGMPanel::Hand;
            GMTab = Action;
            GMHandPage = 0;
            NoticeTime = 0;
        }
        else if (Action == A::GMHandLevel && I >= 0 && I <= HandRules::Breakthrough)
            GMHandLevel = I;
        else if (Action == A::GMHandPage && I >= 0 && I < FMath::DivideAndRoundUp(GMHandOptions().Num(), GMHandPageSize))
            GMHandPage = I;
        else if (Action == A::GMHandMine)
        {
            const FString Error = Game.GMAddHandCard({INDEX_NONE, FHandCard::MineId});
            Message(Error.IsEmpty() ? FString::Printf(TEXT("已加入金矿，现有 %d 张"), Game.Hands[0].Mines(Game.Tick)) : Error);
        }
        else if (Action == A::GMHandAdd)
        {
            const auto Options = GMHandOptions();
            if (!Options.IsValidIndex(I)) return;
            const auto& Choice = Options[I];
            const FString Error = Game.GMAddHandCard(Choice);
            if (!Error.IsEmpty()) return Message(Error);
            FString Label;
            if (Choice.IsSpecial()) Label = Game.HandConfig.Specials[Choice.Special].Name;
            else
            {
                Label = Game.Cards[Choice.Card].BattleName(0, Choice.Advanced() ? EUnitForm::Advanced : EUnitForm::Base);
                if (Choice.IsBuilding()) Label += TEXT("营");
                Label += Choice.Advanced() ? TEXT("  ·  突破") : FString::Printf(TEXT("  ·  %d 星"), Choice.Level);
            }
            Message(TEXT("已加入  ") + Label);
        }
        return;
    }
    if (Action == A::GMResetStars && GMPanel == EZGMPanel::Menu &&
        Game.Cards.ContainsByPredicate([](const FCard& C) { return C.Stars > 1 || C.Advanced; }))
        GMPanel = EZGMPanel::ConfirmReset;
    else if (Action == A::GMConfirmReset && GMPanel == EZGMPanel::ConfirmReset)
        ResetAllStars();
    else if (InBattle && Game.Winner == -2 && (GMPanel == EZGMPanel::Menu || Deploying()))
    {
        if (Action == A::GMAddGold && GMPanel == EZGMPanel::Menu && !Online() && !Watching())
        {
            int32& Balance = Game.Gold[MySide()];
            if (Balance > MAX_int32 - GMGoldAmount) return Message(TEXT("金币已达上限"));
            // A GM grant must reach the player in full even with an outstanding war loan.
            Balance += GMGoldAmount;
            Game.GMUsed = true;
            return;
        }
        if (Action == A::GMSpawnDeck && GMPanel == EZGMPanel::Menu)
        {
            GMSpawnDeck();
            return;
        }
        if (Action == A::GMUnitScale && GMPanel == EZGMPanel::Menu)
        {
            Table->UnitPercent = I == 0 ? 100 : FMath::Clamp(Table->UnitPercent + I, 50, 150);
            return;
        }
        if (Action == A::GMBase || Action == A::GMAdvanced || Action == A::GMBuildings || Action == A::GMTowers)
        {
            if (Deploying() && GMTab == Action)
                return;
            GMPanel = EZGMPanel::Deploy;
            GMTab = Action;
            GMTool = A::None;
            GMList.Offset = 0;
            GMLastCell = INDEX_NONE;
            Selected = SelectedSoldier = INDEX_NONE;
            Pane = 0;
            NoticeTime = 0;
            return;
        }
        if (!Deploying())
            return;
        if (Action == A::GMPlace)
        {
            PlaceGM(I);
            return;
        }
        if (Action == A::GMSide && (I == 0 || I == 1))
            GMSide = I;
        else if (Action == A::Reset)
        {
            Overview = !Overview;
            Table->ResetView(Overview);
        }
        else if ((Action == A::GMCard && GMTab != A::GMTowers && I >= 0 &&
                  I < (GMTab == A::GMBuildings ? Game.PlayerCardCount : Game.DeployCount())) ||
                 (GMTab == A::GMBuildings && (Action == A::GMMine || Action == A::GMUpgrade)) ||
                 (Action == A::GMTower && (GMTab == A::GMTowers || GMTab == A::GMBuildings) && Game.Towers.IsValidIndex(I)))
        {
            GMTool = GMTool == Action && GMIndex == I ? A::None : Action;
            GMIndex = I;
        }
        GMLastCell = INDEX_NONE;
        NoticeTime = 0;
    }
}

bool AZBattleHUD::HasMarker(int32 Cell) const
{
    if (!Game.Tiles.IsValidIndex(Cell))
        return false;
    const auto& Tile = Game.Tiles[Cell];
    return Tile.Side == MySide() && Tile.Site == ESite::Empty && Tile.Marker >= 0;
}

bool AZBattleHUD::CanPickSite() const
{
    return InBattle && !Game.HandMode && !Watching() && !Table->Scenic && !Deploying() &&
           (Table->bTopDown || (ChoosingSite && Table->BuildBlend >= 1.f));
}

void AZBattleHUD::BeginConstruction()
{
    if (!InBattle || Table->bTopDown || Table->Scenic || ChoosingSite)
        return;
    CloseConstruction(true);
    SavedPan = Table->Pan;
    SavedZoom = Table->Zoom;
    SavedOverview = Overview;
    Overview = false;
    ChoosingSite = true;
    Selected = SelectedSoldier = Hovered = INDEX_NONE;
    Pane = 0;
    BattlePopup = EZAction::None;
    NoticeTime = 0;
    // A player watching the front line may have no available lots on screen.
    // Find the closest one in the destination view without changing the return position.
    Table->BuildBlend = 1;
    Table->Zoom = 1.f;
    Configure();
    double Nearest = DBL_MAX;
    FVector2D Target = Table->Pan;
    for (int32 I = 0; I < Game.Tiles.Num(); ++I)
    {
        if (!HasMarker(I))
            continue;
        const FVector C = Table->Centers[I];
        const auto P = (Table->ProjectAt(C) - Origin) / Ratio;
        if (P.X > 60 && P.X < (Mobile ? 1274 : 1499) && P.Y > 135 && P.Y < (Mobile ? 590 : 811))
        {
            Target = Table->Pan;
            break;
        }
        const FVector2D At(C.Y, C.X);
        const double D = (At - SavedPan).SizeSquared();
        if (D < Nearest)
        {
            Nearest = D;
            Target = At;
        }
    }
    BuildPan = Target;
    Table->BuildBlend = 0;
    Table->Zoom = SavedZoom;
    Table->Pan = SavedPan;
    Configure();
}

void AZBattleHUD::CloseConstruction(bool Immediate)
{
    TowerCell = INDEX_NONE;
    if (!ChoosingSite && (!Immediate || !Table || Table->BuildBlend <= 0))
        return;
    if (ChoosingSite)
        Selected = INDEX_NONE;
    ChoosingSite = false;
    Hovered = INDEX_NONE;
    if (Immediate || Table->BuildBlend <= 0)
    {
        Table->BuildBlend = 0;
        Table->Pan = SavedPan;
        Table->Zoom = SavedZoom;
        Overview = SavedOverview;
        Configure();
    }
}

void AZBattleHUD::UpdateConstruction(float Dt)
{
    if (TowerCell != INDEX_NONE && (!HasMarker(TowerCell) || Game.Tiles[TowerCell].Marker != 1))
        TowerCell = INDEX_NONE;
    if (ChoosingSite && Selected != INDEX_NONE && !IsConstructionTarget(Game, Selected, MySide()))
        Selected = INDEX_NONE;
    if (Game.Winner != -2)
        CloseConstruction(true);
    if ((ChoosingSite && Table->BuildBlend >= 1) || (!ChoosingSite && Table->BuildBlend <= 0))
        return;
    const float Before = Table->BuildAmount();
    Table->BuildBlend = FMath::FInterpConstantTo(Table->BuildBlend, ChoosingSite ? 1.f : 0.f, Dt, 1.f / .18f);
    if (ChoosingSite)
    {
        Table->Pan = FMath::Lerp(SavedPan, BuildPan, double(Table->BuildAmount()));
        Table->Zoom = 1.f;
    }
    else
    {
        const float Remaining = Before > 0 ? Table->BuildAmount() / Before : 0;
        Table->Zoom = SavedZoom;
        Table->Pan = FMath::Lerp(SavedPan, Table->Pan, double(Remaining));
        if (Table->BuildBlend == 0)
            Overview = SavedOverview;
    }
}

bool AZBattleHUD::CanAffordAnotherBuild() const
{
    // Build may have just revealed more lots. The last painted markers only cover the viewport.
    for (int32 I = 0; I < Game.Tiles.Num(); ++I)
        if (HasMarker(I) && Game.Gold[MySide()] >= MarkerPrice(Game.Tiles[I].Marker))
            return true;
    return false;
}

void AZBattleHUD::Purchase(int32 Cell, int32 Tower)
{
    if (!CanPickSite() || !HasMarker(Cell))
        return;
    SendOrder({EMatchOp::Build, Cell, Tower});
}

void AZBattleHUD::OrderResult(const FMatchCommand& Order, const FString& Result)
{
    if (Order.Side != MySide())
        return;
    Message(Result);
    if (Order.Input.Op == EMatchOp::SellTower && Result.IsEmpty())
    {
        if (Selected == Order.Input.A) Selected = INDEX_NONE;
        Message(FString::Printf(TEXT("已出售防御塔  ·  实收 %d 金"), Game.Tiles[Order.Input.A].PaidGold));
    }
    if (Order.Input.Op == EMatchOp::Recruit && Result.IsEmpty())
    {
        const auto& Hand = Game.Hands[MySide()];
        if (const auto* C = Hand.Find(Hand.NextToken - 1))
            Message(FString::Printf(TEXT("招募成功  %s    出兵 %d 金"), *Game.Cards[C->Card].BattleName(MySide(),
                C->Advanced() ? EUnitForm::Advanced : EUnitForm::Base), Game.HandCost(MySide(), C->Token)));
    }
    if (Order.Input.Op == EMatchOp::MergeCards && Result.IsEmpty())
    {
        if (!Watching())
            PlayUISound(EUISound::CardMerge);
        const auto& Hand = Game.Hands[MySide()];
        if (const auto* C = Hand.Find(Hand.NextToken - 1))
        {
            if (Game.IsArrowTower(*C))
            {
                const auto Form = C->Advanced() ? EUnitForm::Advanced : EUnitForm::Base;
                Message(FString::Printf(TEXT("%s箭塔  ·  射程+%d  ·  免疫异常状态"),
                    *Game.Cards[C->Card].BattleName(MySide(), Form), Game.HandConfig.Specials[C->Special].Params[0]));
            }
            else if (C->IsBuilding())
            {
                const auto& Card = Game.Cards[C->Card];
                const auto Form = C->Advanced() ? EUnitForm::Advanced : EUnitForm::Base;
                const auto& Spec = Card.Spec(Form);
                const FString Level = C->Advanced() ? FString(TEXT("突破")) : FString::Printf(TEXT("%d 星"), C->Level);
                Message(FString::Printf(TEXT("%s营  %s  ·  %g秒内每%g秒出兵"),
                    *Card.BattleName(MySide(), Form), *Level, Spec.CampDuration * BattleTime::Step,
                    Spec.SpawnTicks() * BattleTime::Step));
            }
            else
                Message(Game.Cards[C->Card].Name + (C->Advanced() ? FString(TEXT("  ·  突破成功"))
                        : FString::Printf(TEXT("  ·  合成 %d 星"), C->Level)));
            if (C->RefundGold > 0)
                Notice += FString::Printf(TEXT("  ·  返还 %d 金"), C->RefundGold);
            NoticeTime = C->IsBuilding() || C->RefundGold > 0 ? 1.6f : .85f;
        }
    }
    if (Order.Input.Op != EMatchOp::Build)
        return;
    const int32 Cell = Order.Input.A;
    // A mystery draw may consume the marker but yield a ruin. A rejected purchase keeps it.
    if (!HasMarker(Cell))
    {
        Selected = SelectedSoldier = TowerCell = INDEX_NONE;
        Pane = 0;
        if (ChoosingSite && !CanAffordAnotherBuild())
            CloseConstruction();
    }
}

bool AZBattleHUD::StartingBattle() const
{
    return PendingBattleEntries.Contains(FObjectKey(this));
}

bool AZBattleHUD::PlayUISound(EUISound Cue)
{
    return !SuppressUIAudio && Cue != EUISound::None && UIAudio.Play(*this, Cue);
}

bool AZBattleHUD::ShouldDeferBattleEntry(bool bSoundStarted) const
{
    if (!bSoundStarted)
        return false;
#if WITH_DEV_AUTOMATION_TESTS
    if (TestStep >= 0)
        return false;
#endif
    return true;
}

void AZBattleHUD::QueueBattleEntry(const FString& ReplayPath)
{
    FPendingBattleEntry& Entry = PendingBattleEntries.FindOrAdd(FObjectKey(this));
    Entry.Kind = ReplayPath.IsEmpty() ? FPendingBattleEntry::EKind::Play : FPendingBattleEntry::EKind::Replay;
    Entry.ReplayPath = ReplayPath;
    Entry.Delay.Begin(FPlatformTime::Seconds());
    CancelPointer();
}

void AZBattleHUD::ExecutePlayStart()
{
    Start();
#if WITH_EDITOR
    // The lobby is clickable in Simulate, but its editor viewport ignores the game's camera.
    // Switch only on a Play click, so F8 can still detach the camera for inspection.
    if (InBattle && GEditor && GEditor->PlayWorld == GetWorld())
    {
        const auto* Viewport = GetWorld()->GetGameViewport();
        if (Viewport && Viewport->IsSimulateInEditorViewport())
            GEditor->RequestToggleBetweenPIEandSIE();
    }
#endif
}

void AZBattleHUD::AdvancePendingBattleEntry()
{
    FPendingBattleEntry* Entry = PendingBattleEntries.Find(FObjectKey(this));
    if (!Entry || !Entry->Delay.Advance(FPlatformTime::Seconds()))
        return;
    FPendingBattleEntry Work = MoveTemp(*Entry);
    PendingBattleEntries.Remove(FObjectKey(this));
    if (Work.Kind == FPendingBattleEntry::EKind::Play)
        ExecutePlayStart();
    else
        StartReplay(Work.ReplayPath);
}

void AZBattleHUD::Activate(EZAction Action, int32 I, int32 InlineLink)
{
    using A = EZAction;
    if (!Loaded || LoadingLobby() || StartingBattle())
        return;
    const bool FromTitle = Pane == TitlePane;
    const int32 Depth = ActivateDepth;
    TGuardValue<int32> DepthGuard(ActivateDepth, ActivateDepth + 1);
    auto PlayCue = [&](EUISound Cue) -> bool
    {
        return Depth == 0 && PlayUISound(Cue);
    };
    auto PlayAction = [&]() -> bool { return PlayCue(FUIAudio::CueForAction(Action, I, FromTitle)); };
    if (ReplayLibrary)
    {
        if (Action == A::ReplayDismiss)
        {
            PlayAction();
            ReplayLibrary = false;
            Recordings.Reset();
        }
        else if (Action == A::ReplayPick && Recordings.IsValidIndex(I))
        {
            const bool bPlayed = PlayCue(Recordings[I].Supported ? EUISound::Confirm : EUISound::Click);
            if (Recordings[I].Supported)
            {
                if (ShouldDeferBattleEntry(bPlayed))
                    QueueBattleEntry(Recordings[I].Path);
                else
                    StartReplay(Recordings[I].Path);
            }
            else
                Message(TEXT("这份录像需要原版本客户端"));
        }
        return;
    }
    if (Watching() && InBattle)
    {
        if (Action == A::ReplayRestart)
        {
            PlayAction();
            ReplayHeld = false;
            SeekReplay(-BattleTime::Countdown);
            return;
        }
        if (Action == A::ReplayHold)
        {
            PlayAction();
            ReplayHeld = !ReplayHeld;
            ReplayRate();
            return;
        }
        if (Action == A::ReplayJump)
        {
            PlayAction();
            SeekReplay(Match->DisplayTick(Game) + I * BattleTime::Hz);
            return;
        }
    }
    if (Online() && !InBattle && Action != A::Home)
        return;
    if (InBattle && BattlePopup == A::Chest)
    {
        const auto* Held = Game.Hands[MySide()].Find(ChestToken);
        const bool Market = Held && Held->IsSpecial() &&
            Game.HandConfig.Specials[Held->Special].Effect == ESpecialEffect::Market;
        if (Market && Action == A::ChooseChest && I >= 0 && I < HandRules::ChestChoices)
        {
            const int32 Mask = MarketMask ^ (1 << I);
            if (Mask != 7)
            {
                PlayAction();
                MarketMask = Mask;
            }
            return;
        }
        if (Market && Action == A::ConfirmMarket && FMath::CountBits(uint32(MarketMask)) == 2)
        {
            PlayAction();
            SendOrder({EMatchOp::ChooseChest, ChestToken, int32(FMath::CountTrailingZeros(uint32(7 ^ MarketMask)))});
        }
        else if (!Market && Action == A::ChooseChest)
        {
            PlayAction();
            SendOrder({EMatchOp::ChooseChest, ChestToken, I});
        }
        else if (Action != A::Chest) return;
        else PlayCue(EUISound::Cancel);
        BattlePopup = A::None;
        return;
    }
    const bool TipAction = Action == A::Tip || Action == A::TipLink || Action == A::TipBack;
    if ((SetTip && !TipAction) || Action == A::SetLink)
    {
        ClearTip();
        if (Action == A::SetLink && !InBattle)
        {
            PlayAction();
            SetTip = !SetTip && Game.EquipmentBuffs.Contains(I) ? I : 0;
        }
        else if (SetTip && Action == A::InspectEquipment && Game.EquipmentBuffs[SetTip].Members.Contains(I))
        {
            PlayAction();
            // Always follow a set link in the read-only catalog, even from the replacement dialog.
            ResetSelection(EquipmentPane);
            if (!MatchesEquipment(I)) EquipmentFilter = 0;
            FocusEquipment(I);
        }
        else
            PlayCue(EUISound::Cancel);
        return;
    }
    if (!InBattle && (Pane == EquipmentPane || ChosenSlot != INDEX_NONE))
    {
        if (Action == A::FilterEquipment)
        {
            if (I < 0 || I > SetFilter || I == EquipmentFilter) return;
            if (ChosenSlot != INDEX_NONE && I != 0 && I != SetFilter) return;
            PlayAction();
            EquipmentFilter = I;
            EquipmentGrid.Offset = 0;
            if (!MatchesEquipment(EquipmentFocus) && !SelectFirstEquipment()) EquipmentFocus = INDEX_NONE;
            RevealEquipment = true;
            return;
        }
        if (Action == A::PreviewRank)
        {
            if (I >= 1 && I <= Equipment::RankCount)
            {
                PlayAction();
                EquipmentRank = I;
            }
            return;
        }
        if (Action == A::InspectEquipment)
        {
            if (MatchesEquipment(I))
            {
                PlayAction();
                FocusEquipment(I);
            }
            return;
        }
    }
    if (ChosenSlot != INDEX_NONE && !TipAction)
    {
        if (Action == A::CloseEquipment)
        {
            PlayAction();
            ChosenSlot = INDEX_NONE;
        }
        else if (!InBattle && Pane == BattleLobby && !Online() && !Watching())
        {
            if (Action == A::GMEquipmentRank)
            {
                if (I >= 1 && I <= Equipment::RankCount)
                {
                    PlayAction();
                    PendingEquipmentRank = EquipmentRank = I;
                }
                return;
            }
            auto& Set = EquipmentSets[Preset];
            auto Next = Set;
            if (Action == A::Equip)
            {
                if (I != EquipmentFocus || !MatchesEquipment(I) || !Next.Equip(ChosenSlot, I)) return;
            }
            else if (Action != A::GMApplyEquipmentRank || I != Set.Ids[ChosenSlot]) return;
            if (!Next.SetRank(ChosenSlot, PendingEquipmentRank) || !Next.Valid()) return;
            Swap(Set, Next);
            if (Save())
            {
                PlayAction();
                ChosenSlot = INDEX_NONE;
            }
            else Swap(Set, Next);
        }
        return;
    }
    if (Action == A::CardOdds)
    {
        if (!InBattle && !Comparing && GMPanel == EZGMPanel::Closed && Game.Cards.IsValidIndex(Inspect))
        {
            ClearTip();
            ShowCardOdds = !ShowCardOdds;
            PlayCue(ShowCardOdds ? EUISound::Click : EUISound::Cancel);
        }
        return;
    }
    if (ShowCardOdds) return;
    if (Action != A::HandCard && Action != A::None && !TipAction)
    {
        PickedToken = INDEX_NONE;
        if (InBattle && Action != A::InspectSpecial && Action != A::ToggleReport && Action != A::Report)
            SpecialFocus = INDEX_NONE;
        // Explicit camera commands own their destination. Other cancellations ease back normally.
        if (InBattle && Table->PlacementBlend > 0 &&
            (Action == A::ViewMode || Action == A::Reset || Action == A::ZoomIn || Action == A::ZoomOut ||
             Action == A::Center || Action == A::Follow || Action == A::LocateSoldier))
        {
            UpdatePlacementView(false, PlacementViewDuration);
            Configure();
        }
        if (Action != A::EquipmentSlot) PassiveSlot = INDEX_NONE;
    }
    if ((Watching() || Online()) && (Action == A::ToggleGM || Action == A::Play))
        return;
    if (Watching() && (Action == A::BuildMode || Action == A::Build || Action == A::TowerChoice ||
        Action == A::Cast || Action == A::Improve || Action == A::SellTower || Action == A::Auto || Action == A::Recruit))
        return;
    if (AIEditor.Open || Action == A::EditAI)
    {
        if (!InBattle && Action == A::EditAI && GMPanel == EZGMPanel::Closed && !Comparing)
        {
            PlayAction();
            EditAI(EAIEdit(I), InlineLink);
        }
        return;
    }
    if (Action == A::ToggleGM || GMPanel != EZGMPanel::Closed)
    {
        if (InBattle && Action == A::ToggleGM)
        {
            ClearTip();
            BattlePopup = A::None;
            CloseConstruction(true);
        }
        PlayAction();
        HandleGM(Action, I);
        Match->Rate = Paused || GMPausesMatch() ? 0 : Speed;
        return;
    }
    if (Comparing && !TipAction && Action != A::ConfirmSwap && Action != A::CancelSwap)
        return;
    if (!TipAction)
        ClearTip();
    if (Action == A::ToggleAutoPlacementView)
    {
        if (!InBattle || !Paused || !Game.HandMode || Watching() || Game.Winner != -2) return;
        PlayAction();
        AutoPlacementView = !AutoPlacementView;
        if (!Preview)
        {
            GConfig->SetBool(BattleSettings, AutoPlacementViewKey, AutoPlacementView, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
        }
        return;
    }
    if (InBattle && (Paused || Game.Winner != -2) && Action != A::Home && Action != A::Play && Action != A::Pause)
        return;
    if (AimDeathBook && Action != A::Cast)
    {
        AimDeathBook = false;
        if (Action == A::Select || Action == A::Soldier)
        {
            const auto* Target = Action == A::Soldier ? Game.Soldier(I) : nullptr;
            const int32 Cell = Target ? Target->Cell : Action == A::Select ? I : INDEX_NONE;
            if (Game.Tiles.IsValidIndex(Cell))
            {
                PlayCue(EUISound::Cast);
                SendOrder({EMatchOp::Cast, 0, Cell + 1});
            }
            else
                PlayCue(EUISound::Cancel);
            NoticeTime = 0;
            return;
        }
    }
    if (InBattle && Action != A::TowerChoice && Action != A::Build)
        TowerCell = INDEX_NONE;
    switch (Action)
    {
    case A::Replay:
        if (!InBattle)
        {
            PlayAction();
            Recordings = FMatchTape::History(FPaths::GetPath(FMatchTape::LastPath()));
            ReplayScroll = {};
            ReplayLibrary = true;
        }
        break;
    case A::Play:
    {
        const bool bPlayed = PlayAction();
        if (Game.DeckError(Decks[ActivePreset]).IsEmpty() && ShouldDeferBattleEntry(bPlayed))
            QueueBattleEntry();
        else
            ExecutePlayStart();
        break;
    }
    case A::Home:
        PlayAction();
        LeaveMatch();
        break;
    case A::Troop:
    case A::Slot:
        PlayAction();
        if (InBattle)
        {
            CloseConstruction(true);
            const bool BySlot = Action == A::Slot;
            const int32 Card = BySlot ? Game.Deck[MySide()][I] : I;
            const EUnitForm Form = BySlot ? EUnitForm::Standard : EUnitForm(InlineLink);
            if (!InspectingCard() || Inspect != Card || InspectForm != Form)
                UnitDetails.Offset = 0;
            Inspect = Card;
            InspectForm = Form;
            Pane = 5;
            Selected = INDEX_NONE;
            RefreshSoldierSelection();
            break;
        }
        if (Inspect != EditingDeck()[I])
            InspectForm = EUnitForm::Standard;
        Slot = I;
        Inspect = EditingDeck()[I];
        if (SwapCandidate == Inspect)
            SwapCandidate = INDEX_NONE;
        if (SwapCandidate == INDEX_NONE)
            Pane = 0;
        Selected = INDEX_NONE;
        break;
    case A::Choose:
        PlayAction();
        if (Inspect != I)
            InspectForm = EUnitForm::Standard;
        Inspect = I;
        // In the replacement list, another deck card is a candidate for a slot swap.
        if (const int32 From = EditingDeck().Find(I); Pane != 1 && From != INDEX_NONE)
            Slot = From;
        SwapCandidate = Pane != AddCardPane && I != EditingDeck()[Slot] ? I : INDEX_NONE;
        break;
    case A::Roster:
        PlayAction();
        ResetSelection(I);
        FilterRace = FilterRank = 0;
        ResetCandidates();
        break;
    case A::InspectSpecial:
        if (!InBattle && Pane == SpecialPane && Game.HandConfig.Specials.IsValidIndex(I))
        {
            PlayAction();
            SpecialFocus = I;
        }
        else if (InBattle && (BattlePopup == A::SpecialPool || (BattlePopup == A::None && Game.Tick < 0)) &&
                 Game.SpecialPool.Contains(I))
        {
            PlayAction();
            SpecialFocus = SpecialFocus == I ? INDEX_NONE : I;
            Selected = SelectedSoldier = INDEX_NONE;
            Pane = 0;
        }
        break;
    case A::EquipmentSlot:
        if (InBattle)
        {
            if (!CanInspectHand() || I <= 0 || I >= Equipment::EquippedCount || !Game.Loadouts[MySide()].RankAt(I))
                break;
            PlayAction();
            PassiveSlot = PassiveSlot == I ? INDEX_NONE : I;
            Selected = SelectedSoldier = INDEX_NONE;
            Pane = 0;
            NoticeTime = 0;
        }
        else if (HandRules::Enabled && Pane == BattleLobby && I >= 0 && I < Equipment::EquippedCount)
        {
            PlayAction();
            ChosenSlot = I;
            PendingEquipmentRank = FMath::Max(1, EquipmentSets[Preset].RankAt(I));
            EquipmentFilter = 0;
            EquipmentGrid = {};
            if (!SelectFirstEquipment())
            {
                ChosenSlot = INDEX_NONE;
                Message(TEXT("没有可选装备"));
            }
        }
        break;
    case A::RaceMenu:
        PlayAction();
        RaceMenuOpen = !RaceMenuOpen;
        if (RaceMenuOpen)
            RaceOptions = {};
        break;
    case A::Race:
        if (!RaceMenuOpen || (I && !CandidateRaces.Contains(I)))
            break;
        PlayAction();
        RaceMenuOpen = false;
        FilterRace = I;
        ResetCandidates();
        break;
    case A::Rank:
        PlayAction();
        FilterRank = FilterRank == I ? 0 : I;
        ResetCandidates();
        break;
    case A::More:
        PlayAction();
        Candidates.Offset = FMath::Min(float(I), Candidates.MaxOffset);
        break;
    case A::ToggleCardForm:
        if (!InBattle && !Game.Cards[Inspect].AdvName.IsEmpty())
        {
            PlayAction();
            const auto& C = Game.Cards[Inspect];
            InspectForm = InspectForm != EUnitForm::Standard ? EUnitForm::Standard
                        : C.Advanced ? EUnitForm::Base : EUnitForm::Advanced;
        }
        break;
    case A::Detail:
        PlayAction();
        if (SwapCandidate != INDEX_NONE)
            CompareCard(Slot, SwapCandidate);
        else if (Pane == 1 || Pane == AddCardPane)
            ResetSelection();
        else
            Activate(A::Roster, 1);
        break;
    case A::CancelSwap:
        PlayAction();
        Comparing = false;
        if (Pane != AllCardsPane)
        {
            SwapCandidate = INDEX_NONE;
            Inspect = EditingDeck()[Slot];
        }
        break;
    case A::ConfirmSwap:
        if (Comparing)
        {
            PlayAction();
            ApplySwap(Slot, Inspect);
        }
        break;
    case A::RemoveCard:
    case A::AddCard:
    {
        if (InBattle || !Game.IsPlayerCard(Inspect)) break;
        const int32 At = EditingDeck().Find(Inspect);
        if (Action == A::RemoveCard && At != INDEX_NONE)
        {
            PlayAction();
            auto Proposed = EditingDeck();
            Proposed.RemoveAt(At);
            ApplyDeck(MoveTemp(Proposed), At, true);
        }
        else if (Action == A::AddCard && At == INDEX_NONE)
        {
            PlayAction();
            ApplySwap(EditingDeck().Num(), Inspect);
        }
        break;
    }
    case A::Tip:
        PlayAction();
        if (Tip == I && TipInlineLink == InlineLink)
            ClearTip();
        else
        {
            // Inline words are roots. Dismissing one must not open the containing skill.
            Tip = I;
            TipInlineLink = InlineLink;
            TipPath.Reset();
        }
        break;
    case A::TipLink:
        PlayAction();
        if (Tip)
            TipPath.Add(I);
        break;
    case A::TipBack:
        PlayAction();
        if (TipPath.IsEmpty())
            ClearTip();
        else
            TipPath.Pop();
        break;
    case A::TowerPage:
        if (!InBattle && Pane == 2 && I >= 0 && I < Game.TowerRoutes.Num())
        {
            PlayAction();
            TowerPage = I;
            TowerForm = INDEX_NONE;
            // Reveal a tapped partial row without moving other fully visible selections.
            if (Candidates.MaxOffset > 0)
            {
                const float Height = Candidates.Bounds.Max.Y - Candidates.Bounds.Min.Y;
                Candidates.Offset = FMath::Clamp(Candidates.Offset, (I+1)*Candidates.Step - Height, I*Candidates.Step);
            }
        }
        break;
    case A::LobbyTowerSlot:
        if (!InBattle && Pane == BattleLobby && HandRules::Enabled && I >= 0 && I < HandRules::MaxTowerSlots)
        {
            PlayAction();
            Activate(A::Roster, 2);
            ChosenTowerSlot = I;
            const int32 Kind = TowerPresets[Preset].Kinds[I];
            const int32 Route = Game.TowerRoutes.IndexOfByPredicate([&](const FTowerRoute& R) { return R.Kind == Kind; });
            if (Route >= 0) Activate(A::TowerPage, Route);
        }
        break;
    case A::InspectTower:
        if (!InBattle && Pane == 2 && Game.TowerRoutes.IsValidIndex(TowerPage) && Game.Towers.IsValidIndex(I) &&
            Game.Towers[I]->GetIntegerField(TEXT("kind")) == Game.TowerRoutes[TowerPage].Kind)
        {
            PlayAction();
            TowerForm = I;
            NoticeTime = 0;
        }
        break;
    case A::TowerSlot:
        if (!InBattle && Pane == 2 && HandRules::Enabled && I >= 0 && I < HandRules::MaxTowerSlots)
        {
            PlayAction();
            ChosenTowerSlot = ChosenTowerSlot == I ? INDEX_NONE : I;
        }
        break;
    case A::RemoveTower:
    case A::ApplyTower:
    {
        if (InBattle || Pane != 2 || !HandRules::Enabled || !Game.TowerRoutes.IsValidIndex(TowerPage) ||
            I != Game.TowerRoutes[TowerPage].Kind) break;
        if (Action == A::ApplyTower && !Game.TowerAllowed(I, CastlePresets[Preset]))
        {
            Message(TEXT("需要选择同种族主城"));
            break;
        }
        auto& Set = TowerPresets[Preset];
        const int32 At = Set.Find(I);
        const int32 Destination = ChosenTowerSlot == INDEX_NONE ? Set.Find(0) : ChosenTowerSlot;
        if (Destination < 0 || Destination >= HandRules::MaxTowerSlots) break;
        const auto Previous = Set;
        if (Action == A::RemoveTower)
        {
            if (At != ChosenTowerSlot || At != Destination) break;
            Set.Kinds[Destination] = 0;
        }
        else if (At == INDEX_NONE)
            Set.Kinds[Destination] = I;
        else if (ChosenTowerSlot != INDEX_NONE && At != Destination)
            Swap(Set.Kinds[Destination], Set.Kinds[At]);
        else
            break;
        // Replace in one write. A failed save keeps both the old lineup and the pending choice.
        if (!Game.ValidTowers(Set, CastlePresets[Preset]) || !Save()) Set = Previous;
        else
        {
            PlayAction();
            if (Preset == ActivePreset) Game.TowerSets[0] = Set;
            ChosenTowerSlot = INDEX_NONE;
        }
        break;
    }
    case A::CastleMenu:
        if (!InBattle && Pane == BattleLobby && HandRules::Enabled)
        {
            PlayCue(I == INDEX_NONE ? EUISound::Cancel : FUIAudio::CueForAction(Action, I, FromTitle));
            CastleMenuOpen = !CastleMenuOpen && I != INDEX_NONE;
            if (CastleMenuOpen) CastleOptions = {};
        }
        break;
    case A::CastleRace:
        if (CastleMenuOpen && !InBattle && Pane == BattleLobby && HandRules::Enabled && CastleTraits::Valid(ECastleRace(I)))
        {
            PlayAction();
            CastleMenuOpen = false;
            if (CastlePresets[Preset] == ECastleRace(I)) break;
            if (TowerNotice) Message({});
            const auto Previous = CastlePresets[Preset];
            const auto OldTowers = TowerPresets[Preset];
            CastlePresets[Preset] = ECastleRace(I);
            const int32 Removed = Game.RemoveForeignTowers(TowerPresets[Preset], CastlePresets[Preset]);
            if (!Save())
            {
                CastlePresets[Preset] = Previous;
                TowerPresets[Preset] = OldTowers;
                break;
            }
            if (Preset == ActivePreset)
            {
                Game.CastleRaces[0] = CastlePresets[Preset];
                Game.TowerSets[0] = TowerPresets[Preset];
            }
            ChosenTowerSlot = INDEX_NONE;
            Tip = I; // Lobby-only tip IDs are the castle races. Reading a trait never selects a castle.
            if (Removed)
            {
                TArray<FString> Names;
                for (const int32 Kind : OldTowers.Kinds)
                    if (const int32 Root=Game.TowerRoot(Kind); Game.Towers.IsValidIndex(Root) && TowerPresets[Preset].Find(Kind)<0)
                        Names.Add(Game.Towers[Root]->GetStringField(TEXT("name")));
                Message(TEXT("已自动卸下") + FString::Join(Names, TEXT("、")));
                TowerNotice = true;
            }
        }
        break;
    case A::Preset:
        if (I < 0 || I >= UE_ARRAY_COUNT(TowerPresets)) break;
        PlayAction();
        Preset = I;
        Game.RemoveForeignTowers(TowerPresets[Preset], CastlePresets[Preset]);
        ResetSelection(Pane == BattleLobby || Pane == AllCardsPane || Pane == EquipmentPane || Pane == SpecialPane || Pane == 2 ? Pane : 0);
        ResetCandidates();
        break;
    case A::SetActive:
        if (const FString Error = Game.DeckError(EditingDeck()); !Error.IsEmpty())
            return Message(Error);
        PlayAction();
        Game.RemoveForeignTowers(TowerPresets[Preset], CastlePresets[Preset]);
        ActivePreset = Preset;
        Game.Deck[0] = EditingDeck();
        Game.CastleRaces[0] = CastlePresets[ActivePreset];
        Game.TowerSets[0] = TowerPresets[ActivePreset];
        Message(FString::Printf(TEXT("已设卡组 %d 出战"), ActivePreset + 1));
        Save();
        break;
    case A::Promote:
    {
        auto& C = Game.Cards[Inspect];
        if (C.Advanced)
        {
            Message(TEXT("已完成突破"));
            break;
        }
        if (C.Stars == 4)
        {
            if (!C.CanAdvance())
            {
                Message(FString::Printf(TEXT("突破材料还差 %d 个"), C.AdvCost - C.AdvMats));
                break;
            }
            C.AdvMats -= C.AdvCost;
            C.Advanced = true;
            InspectForm = EUnitForm::Standard;
        }
        else
        {
            const int32 Cost = C.Costs[C.Stars - 1];
            if (C.Shards < Cost)
            {
                Message(FString::Printf(TEXT("碎片还差 %d 个"), Cost - C.Shards));
                break;
            }
            C.Shards -= Cost;
            ++C.Stars;
        }
        if (C.Advanced)
            PlayCue(EUISound::Breakthrough);
        else
            PlayAction();
        PromotedCard = Inspect;
        RevealUnlock = true;
        SwapTime = 0;
        PromoteTime = PromotionDuration(C);
        NoticeTime = 0;
        Save();
        break;
    }
    case A::SelectMap:
        if (!Game.Maps.IsValidIndex(I))
            break;
        PlayAction();
        MapIndex = I;
        Pane = BattleLobby;
        Save();
        break;
    case A::TowerList:
        PlayAction();
        Activate(A::Roster, 2);
        break;
    case A::Pause:
        PlayAction();
        CancelPointer();
        BattlePopup = A::None;
        CloseConstruction(true);
        if (Game.Winner == -2)
            Paused = !Paused;
        Match->Rate = Paused || ReplayHeld ? 0 : Speed;
        break;
    case A::Speed:
        if (Online())
            break;
        PlayAction();
        Speed = Speed == 1 ? (Mobile ? 2 : 1.5f) : Speed == 1.5f ? 2 : 1;
        Match->Rate = ReplayHeld ? 0 : Speed;
        break;
    case A::Auto:
        PlayAction();
        SendOrder({EMatchOp::Auto, !Game.Automatic(MySide())});
        break;
    case A::CommandMenu:
        if (InBattle)
        {
            PlayAction();
            CommandMenuOpen = !CommandMenuOpen;
            if (!CommandMenuOpen) Match->PortalPick = {};
        }
        break;
    case A::PortalCommand:
        if (CommandMenuOpen && !Watching()) PortalCommand(I);
        break;
    case A::ToggleCommand:
        if (CommandMenuOpen && !Watching() && Game.Commands[MySide()].IsValidIndex(I))
        {
            PlayAction();
            SendOrder({EMatchOp::ToggleCommand, I});
        }
        break;
    case A::ViewMode:
        PlayAction();
        if (ChoosingSite)
        {
            CloseConstruction();
            break;
        }
        CloseConstruction(true);
        Table->bTopDown = !Table->bTopDown;
        Configure();
        break;
    case A::Reset:
        if (ChoosingSite)
            break;
        PlayAction();
        Overview = !Overview;
        Table->ResetView(Overview);
        break;
    case A::ZoomIn:
    case A::ZoomOut:
        PlayAction();
        ZoomAt(Action == A::ZoomIn ? 1 : -1, Table->ProjectAt(FVector(Table->Pan.Y, Table->Pan.X, 0)));
        break;
    case A::Center:
    case A::Follow:
    {
        CloseConstruction(true);
        if (Action == A::Center)
            I = Game.Castle[I == 1 ? 1 - MySide() : MySide()];
        if (!Table->Centers.IsValidIndex(I))
            break;
        PlayAction();
        if (Overview)
        {
            Overview = false;
            Table->ResetView();
            Configure();
        }
        const auto& C = Table->Centers[I];
        Table->Focus({C.Y, C.X});
        SelectedSoldier = INDEX_NONE;
        Pane = 0;
        Selected = I;
        break;
    }
    case A::Report:
        PlayAction();
        if (Report != I)
            Ranks[0].Offset = Ranks[1].Offset = 0;
        Report = I;
        break;
    case A::Odds:
    case A::BattleDeck:
    case A::SpecialPool:
        if (Game.Tick < 0)
            break;
        PlayAction();
        BattlePopup = BattlePopup == Action ? A::None : Action;
        break;
    case A::DiscardSpecial:
        PlayAction();
        SendOrder({EMatchOp::DiscardSpecial, I});
        break;
    case A::Recruit:
        if (InBattle && Game.HandMode)
        {
            PlayAction();
            SendOrder({EMatchOp::Recruit});
        }
        break;
    case A::ToggleReport:
        PlayAction();
        ReportOpen = !ReportOpen;
        break;
    case A::Soldier:
    case A::LocateSoldier:
        CloseConstruction(true);
        if (const auto* U = Game.Soldier(I))
        {
            PlayAction();
            Selected = INDEX_NONE;
            if (SelectedSoldier != I)
                UnitDetails.Offset = 0;
            SelectedSoldier = I;
            Pane = 0;
            if (Action == A::LocateSoldier)
            {
                if (Overview)
                {
                    Overview = false;
                    Table->ResetView();
                    Configure();
                }
                const auto& From = Table->Centers[U->Cell];
                const auto P = U->Next < 0 ? From : FMath::Lerp(From, Table->Centers[U->Next], double(U->Progress));
                Table->Focus({P.Y, P.X});
            }
        }
        break;
    case A::Select:
        SelectedSoldier = INDEX_NONE;
        UnitDetails.Offset = 0;
        Selected = Game.Tiles.IsValidIndex(I) && (Game.Tiles[I].Site != ESite::Empty || Game.Tiles[I].Terrain)
                       ? I : INDEX_NONE;
        if (ChoosingSite && Selected != INDEX_NONE)
            NoticeTime = 0;
        Pane = 0;
        break;
    case A::BuildMode:
        if (Game.HandMode) break;
        PlayAction();
        if (ChoosingSite)
            CloseConstruction();
        else
            BeginConstruction();
        break;
    case A::TowerChoice:
        if (TowerCell == InlineLink && HasMarker(TowerCell) && Game.Tiles[TowerCell].Marker == 1)
        {
            PlayAction();
            Purchase(TowerCell, I);
        }
        break;
    case A::Build:
        if (!CanPickSite() || !HasMarker(I))
            break;
        if (Game.Tick < 0 || Game.Tiles[I].Marker != 0 || Game.Gold[MySide()] < Game.Prices[0])
            PlayAction();
        if (Game.Tiles[I].Marker == 1)
        {
            TowerCell = I;
            Selected = SelectedSoldier = INDEX_NONE;
            Pane = 0;
        }
        else
            Purchase(I);
        break;
    case A::Improve:
        if (Game.Tick < 0 || !Game.Tiles.IsValidIndex(Selected) || Game.Tiles[Selected].Site != ESite::Mine ||
            Game.Tiles[Selected].Level != 1 || Game.Tiles[Selected].Side != MySide() ||
            Game.Gold[MySide()] < Game.MineUpgradePrice())
            PlayAction();
        SendOrder({EMatchOp::Upgrade, Selected, I});
        break;
    case A::SellTower:
        PlayAction();
        SendOrder({EMatchOp::SellTower, Selected, I});
        break;
    case A::Cast:
        if (Game.HandMode && I == 0 && Game.Loadouts[MySide()].Active() == Equipment::EEffect::DeathBook)
        {
            if (Game.Tick < 0 || Game.Tick < (MySide() ? Game.RedReady : Game.Ready)[0])
                return Message(Game.Tick < 0 ? TEXT("尚未开战") : TEXT("冷却中"));
            PlayAction();
            BattlePopup = A::None;
            AimDeathBook = !AimDeathBook;
            if (AimDeathBook) Message(TEXT("选择目标格，攻击该格和六个邻格"));
            else NoticeTime = 0;
            break;
        }
        PlayAction();
        SendOrder({EMatchOp::Cast, I});
        break;
    case A::Close:
        PlayAction();
        SelectedSoldier = INDEX_NONE;
        Selected = -1;
        Pane = 0;
        break;
    case A::Dismiss:
        PlayAction();
        Pane = 0;
        break;
    default:
        break;
    }
}

FZHit AZBattleHUD::HitAt(FVector2D P) const
{
    const FZHit* Hit = nullptr;
    for (int32 I = Hits.Num() - 1; I >= 0; --I)
        if (Hits[I].Contains(P))
        {
            Hit = &Hits[I];
            break;
        }
    if (Hit && Hit->Action != EZAction::Select)
        return *Hit;
    if (Deploying())
    {
        if (P.X < 0 || P.X >= GMBoardWidth() || P.Y < 60 || P.Y >= (Mobile ? 750 : 1080))
            return {};
        const int32 Cell = Hit && GMTool == EZAction::GMUpgrade ? Hit->Index : Table->Pick(Origin + P * Ratio);
        return {P, P, EZAction::GMPlace, Cell};
    }
    if (InBattle && Table->Scenic)
        return {P, P, EZAction::Select, -1};
    if (InBattle && P.X >= 0 && P.X < (Mobile ? 1334 : 1559) && P.Y > (Mobile ? 53 : 58) && P.Y < (Mobile ? 633 : 898))
    {
        const auto Pixel = Origin + P * Ratio;
        // In the temporary view the whole visible hex is the target. In normal play,
        // retain direct access to units and buildings outside the purchase icons.
        if (ChoosingSite)
        {
            const int32 Cell = CanPickSite() ? Table->Pick(Pixel) : INDEX_NONE;
            if (IsConstructionTarget(Game, Cell, MySide()))
                return {P, P, EZAction::Select, Cell};
            if (BuildMarkers.ContainsByPredicate([Cell](const FZBuildMarker& M) { return M.Cell == Cell; }))
                return {P, P, EZAction::Build, Cell};
            return {P, P, EZAction::Select, INDEX_NONE};
        }
        const int32 Id = Table->PickUnit(Pixel, Ratio * (Mobile ? 19 : 11));
        if (Game.Army.IsValidIndex(Id))
            return {P, P, EZAction::Soldier, Game.Army[Id].Serial};
        if (!Hit)
        {
            const int32 Cell = Table->Pick(Pixel);
            const bool Build = CanPickSite() && BuildMarkers.ContainsByPredicate(
                [Cell](const FZBuildMarker& M) { return M.Cell == Cell && !M.Folded; });
            return {P, P, Build ? EZAction::Build : EZAction::Select, Cell};
        }
    }
    return Hit ? *Hit : FZHit{};
}

FZScroll* AZBattleHUD::ScrollAt(FVector2D Point)
{
    if (ReplayLibrary) return ReplayScroll.Bounds.Contains(Point) ? &ReplayScroll : nullptr;
    if (CastleMenuOpen)
        return CastleOptions.Bounds.Contains(Point) ? &CastleOptions : nullptr;
    if (RaceMenuOpen)
        return RaceOptions.Bounds.Contains(Point) ? &RaceOptions : nullptr;
    if (ShowCardOdds || SetTip || BattlePopup == EZAction::Chest) return nullptr;
    if (ChosenSlot != INDEX_NONE)
        return EquipmentGrid.Bounds.Contains(Point) ? &EquipmentGrid : nullptr;
    if (AIEditor.Open)
    {
        if (AIEditor.TowerKind) return nullptr;
        if ((AIEditor.Panel == EAIPanel::Library || AIEditor.Panel == EAIPanel::Save || AIEditor.Panel == EAIPanel::Sandbox) &&
            AITemplates.Bounds.Contains(Point))
            return &AITemplates;
        if (AIEditor.Panel == EAIPanel::Blocks && !AIEditor.Help)
            for (auto* Region : {&AIChain, &AIGrid})
                if (Region->Bounds.Contains(Point))
                    return Region;
        return nullptr;
    }
    if (Deploying() && GMList.MaxOffset > 0 && GMList.Bounds.Contains(Point))
        return &GMList;
    if (!InBattle && GMPanel == EZGMPanel::Closed && !Comparing && !Tip)
        for (auto* List : {&Abilities, &Candidates, &EquipmentGrid, &SpecialGrid})
            if (List->MaxOffset > 0 && List->Bounds.Contains(Point))
                return List;
    if (GMPanel == EZGMPanel::Closed && InBattle && !Paused && !Table->Scenic && Game.Winner == -2)
        for (auto* List : {&UnitDetails, &Ranks[0], &Ranks[1], &Troops})
            if (List->Bounds.Contains(Point))
                return List;
    return nullptr;
}

void AZBattleHUD::ZoomAt(int32 Steps, FVector2D Pixel)
{
    const int32 Step = FMath::Clamp(Table->ZoomStep() + Steps, AZTable::MinZoomStep, AZTable::MaxZoomStep);
    if (Step == Table->ZoomStep())
        return;
    const auto Before = Table->GroundAt(Pixel);
    Table->Zoom = Step / 10.f;
    Overview = !ChoosingSite && Step == AZTable::MinZoomStep;
    Configure();
    Table->Focus(Table->Pan + Before - Table->GroundAt(Pixel));
}

void AZBattleHUD::Wheel(float Direction)
{
    if (StartingBattle())
        return;
    if (BattlePopup == EZAction::Chest) return;
    if (GMPanel != EZGMPanel::Closed && !Deploying())
        return;
    if (auto* List = ScrollAt(Pointer))
        List->Move((List == &Candidates || List == &RaceOptions || List == &CastleOptions || List == &EquipmentGrid || List == &SpecialGrid ||
                    AIEditor.Open
                        ? Direction : FMath::Sign(Direction)) * List->Step);
    else if (Deploying() ? HitAt(Pointer).Action == EZAction::GMPlace : InBattle && !Paused && Game.Winner == -2)
        ZoomAt(Direction < 0 ? 1 : -1, Origin + Pointer * Ratio);
}

bool AZBattleHUD::CanInspectHand() const
{
    return InBattle && Game.HandMode && !Paused && !Watching() && Game.Winner == -2 &&
           GMPanel == EZGMPanel::Closed && BattlePopup == EZAction::None && !Table->Scenic;
}

bool AZBattleHUD::HoldingCard(EZAction Action) const
{
    return Down && !Dragging && !IgnoreClick && First.Action == Action && Clock - PressTime >= .4f;
}

int32 AZBattleHUD::InspectedEquipmentSlot() const
{
    if (!CanInspectHand()) return INDEX_NONE;
    return HoldingCard(EZAction::Cast) ? 0 : PassiveSlot;
}

int32 AZBattleHUD::ActiveToken() const
{
    if (!CanInspectHand() || HoldingCard(EZAction::Cast)) return INDEX_NONE;
    // Holding a special previews it until release. A short tap keeps it selected.
    if (HoldingCard(EZAction::HandCard))
    {
        const auto* Held = Game.Hands[MySide()].Find(First.Index);
        if (Held && Held->IsSpecial())
            return First.Index;
    }
    const int32 Token = DraggingHand() ? First.Index : PickedToken;
    return Token >= 0 && Game.HandCost(MySide(), Token) >= 0 ? Token : INDEX_NONE;
}

bool AZBattleHUD::WantsPlacementView() const
{
    if (!AutoPlacementView || Table->bTopDown || Game.Tick < 0) return false;
    const int32 Token = ActiveToken();
    if (Token == INDEX_NONE) return false;
    // Permanent towers have a synthetic token. Mines and garrison towers are dealt cards.
    if (const int32 Kind = HandRules::TowerKind(Token))
    {
        if (!Game.TowerStatus(MySide(), Kind).CanBuild()) return false;
    }
    else
    {
        const auto* Card = Game.Hands[MySide()].Find(Token);
        if (!Card || !(Card->IsTroop() || Card->IsMine() || Game.IsArrowTower(*Card))) return false;
    }
    // A horizontal drag between cards is a merge. Once aiming, stay steady over HUD elements.
    if (!DraggingHand() || Table->bPlacementView) return true;
    const auto Target = HitAt(Pointer).Action;
    return Target == EZAction::Select || Target == EZAction::Soldier;
}

void AZBattleHUD::UpdatePlacementView(bool Enabled, float Dt)
{
    Table->bPlacementView = Enabled;
    float& Blend = Table->PlacementBlend;
    if (Blend == (Enabled ? 1.f : 0.f)) return;
    // Keep the saved zoom and latest scroll position when reversing a transition.
    if (Blend == 0)
    {
        SavedPan = Table->Pan;
        SavedZoom = Table->Zoom;
        SavedOverview = Overview;
    }
    const float Before = Table->PlacementAmount();
    Blend = FMath::FInterpConstantTo(Blend, Enabled ? 1.f : 0.f, Dt, 1.f / PlacementViewDuration);
    if (!Enabled)
    {
        const float Remaining = Before > 0 ? Table->PlacementAmount() / Before : 0;
        Table->Pan = FMath::Lerp(SavedPan, Table->Pan, double(Remaining));
        Table->Zoom = FMath::Lerp(SavedZoom, Table->Zoom, Remaining);
        if (Blend == 0) Overview = SavedOverview;
    }
}

FBox2D AZBattleHUD::HandDragBounds() const
{
    const FVector2D Size(92, 116);
    const auto Corner = Pointer - FVector2D(Size.X * .5, Size.Y + 26);
    return {Corner, Corner + Size};
}

int32 AZBattleHUD::HandDropCell() const
{
    const auto Target = HitAt(Pointer);
    if (Target.Action != EZAction::Select && Target.Action != EZAction::Soldier) return INDEX_NONE;
    if (!HandField(Mobile).Contains(Pointer)) return INDEX_NONE;
    return Table->Pick(Origin + Pointer * Ratio);
}

void AZBattleHUD::DropHand(int32 Token, const FZHit& Target)
{
    PickedToken = INDEX_NONE;
    if (Paused || Watching() || Game.Winner != -2 || GMPanel != EZGMPanel::Closed ||
        BattlePopup != EZAction::None || Table->Scenic) return;
    if (Game.Tick < 0)
        return Message(TEXT("尚未开战"));
    // Returning a drag to its own slot cancels it, including chests and instant effects.
    if (Target.Action == EZAction::HandCard && Target.Index == Token) return;
    const bool OnBoard = Target.Action == EZAction::Select || Target.Action == EZAction::Soldier;
    const auto& Hand = Game.Hands[MySide()];
    const auto* Card = Hand.Find(Token);
    const auto* ActiveRule = Card && Card->IsSpecial() ? &Game.HandConfig.Specials[Card->Special] : nullptr;
    // A summon dragged onto a kit is a merge. Only a drop on the board should aim the summon.
    const auto* Other = Target.Action == EZAction::HandCard ? Hand.Find(Target.Index) : nullptr;
    if (Card && Other && Game.CanMakeBuilding(*Card, *Other))
    {
        SendOrder({EMatchOp::MergeCards, Token, Target.Index});
        return;
    }
    if (ActiveRule && ActiveRule->IsChoice())
    {
        if (OnBoard)
        {
            ChestToken = Token;
            MarketMask = 0;
            BattlePopup = EZAction::Chest;
            NoticeTime = 0;
        }
        return;
    }
    if (ActiveRule && (ActiveRule->TargetsCell() || ActiveRule->TargetsUnit()))
    {
        if (!OnBoard) return;
        PickedToken = Token;
        const auto* HitUnit = Target.Action == EZAction::Soldier ? Game.Soldier(Target.Index) : nullptr;
        const int32 Cell = HitUnit ? HitUnit->Cell : Target.Action == EZAction::Select ? Target.Index : HandDropCell();
        if (!Game.Tiles.IsValidIndex(Cell)) return;
        if (ActiveRule->Effect == ESpecialEffect::FormationSwap)
        {
            const int32 From = FirstChoice(Token);
            if (From == Cell) { PairSource = INDEX_NONE; return; }
            if (From < 0)
            {
                PairSource = Token;
                PairTarget = Cell;
                NoticeTime = 0;
                return;
            }
            if (!Game.CanRuleCell(MySide(), *ActiveRule, From, Cell)) return Message(TEXT("请选择传送终点"));
            SendOrder(FMatchInput::Pair(Token, From, Cell));
        }
        else if (ActiveRule->TargetsUnit())
        {
            if (!HitUnit && Target.Action == EZAction::Select)
                for (const auto& U : Game.Army)
                    if (U.Cell == Cell && Game.CanAimUnit(MySide(), ActiveRule->Effect, U))
                    {
                        if (HitUnit) return Message(TEXT("请点选具体士兵"));
                        HitUnit = &U;
                    }
            if (!HitUnit || !Game.CanAimUnit(MySide(), ActiveRule->Effect, *HitUnit))
                return Message(ActiveRule->Effect == ESpecialEffect::Learn ? TEXT("请选择敌方士兵") : TEXT("请选择己方士兵"));
            SendOrder({EMatchOp::AimSpecial, Token, HitUnit->Serial});
        }
        else if (ActiveRule->Effect == ESpecialEffect::MoveSite)
        {
            const int32 From = FirstChoice(Token);
            if (From < 0 || Game.CanMoveSite(MySide(), Cell, INDEX_NONE))
            {
                if (!Game.CanMoveSite(MySide(), Cell, INDEX_NONE)) return Message(TEXT("请选择可搬迁的己方建筑"));
                PairSource = Token;
                PairTarget = Cell;
                NoticeTime = 0;
                return;
            }
            if (!Game.CanMoveSite(MySide(), From, Cell)) return Message(TEXT("请选择高亮空地"));
            SendOrder(FMatchInput::Pair(Token, From, Cell));
        }
        else
        {
            if (ActiveRule->RuleCard() && !Game.CanRuleCell(MySide(), *ActiveRule, Cell))
                return Message(ActiveRule->Effect == ESpecialEffect::ChangeTerrain ?
                    TEXT("范围内没有可改变的地块") : TEXT("请选择高亮的合法地块"));
            if (ActiveRule->Effect == ESpecialEffect::SummonNeutral && !Game.CanSummonNeutral(MySide(), *ActiveRule, Cell))
                return Message(TEXT("请选择高亮的无建筑地块"));
            SendOrder({EMatchOp::AimSpecial, Token, Cell});
        }
        PairSource = PickedToken = INDEX_NONE;
        return;
    }
    if (Target.Action == EZAction::HandCard)
    {
        // Explicit drag-and-drop works in either direction.
        const bool Reverse = Card && Card->IsTroop() && Other && Other->IsSpecial();
        const auto* Special = Reverse ? Other : Card;
        const auto* Troop = Reverse ? Card : Other;
        if (Special && Special->IsSpecial() && !Game.IsBuildingKit(*Special))
        {
            const auto& Rule = Game.HandConfig.Specials[Special->Special];
            if (!Rule.SelectsTroop()) return;
            if (!Troop || !Game.CanTargetTroop(Rule, *Troop))
            {
                PickedToken = Special->Token;
                return Message(Rule.CanTargetAdvanced() ? TEXT("请选择符合品阶的兵牌") : TEXT("请选择符合品阶的未突破兵牌"));
            }
            if (Rule.Effect == ESpecialEffect::Swap)
            {
                const int32 Prev = FirstChoice(Special->Token);
                if (!Hand.Find(Prev) || Prev == Troop->Token)
                {
                    PickedToken = PairSource = Special->Token;
                    PairTarget = Prev == Troop->Token ? INDEX_NONE : Troop->Token;
                    NoticeTime = 0;
                }
                else
                {
                    SendOrder(FMatchInput::Pair(Special->Token, Prev, Troop->Token));
                    PairSource = INDEX_NONE;
                }
                return;
            }
            SendOrder({EMatchOp::UseSpecial, Special->Token, Troop->Token});
            return;
        }
        if (HandRules::TowerKind(Token) || HandRules::TowerKind(Target.Index))
            return Message(TEXT("防御塔建成后才能升级"));
        if ((Other && Other->IsMine()) || (Card && Card->IsMine()))
            return Message(TEXT("金矿不参与合成"));
        SendOrder({EMatchOp::MergeCards, Token, Target.Index});
        return;
    }
    if (Card && Card->IsSpecial())
    {
        if (!OnBoard) return;
        const auto& Rule = Game.HandConfig.Specials[Card->Special];
        if (Rule.SelectsTroop())
        {
            for (const auto& C : Hand.Slots)
                if (Game.CanTargetTroop(Rule, C))
                {
                    PickedToken = Token;
                    return Message(TEXT("请选择高亮兵牌"));
                }
        }
        SendOrder({EMatchOp::UseSpecial, Token});
        return;
    }
    const int32 Cell = HandDropCell();
    if (Cell < 0) return;
    SendOrder({EMatchOp::PlayCard, Token, Cell});
}

void AZBattleHUD::PortalCommand(int32 Cell)
{
    if (Paused || Watching() || Game.Tick < 0 || Game.Winner != -2 || !Game.IsPortal(MySide(), Cell)) return;
    const auto& T = Game.Tiles[Cell];
    const auto& Stats = Game.TowerStats[T.Tower];
    auto& Pick = Match->PortalPick;
    const auto* Beacon = Stats.Skill(3082);
    const int32 Slots = Game.PortalSlots(MySide(), Cell);
    if (!Slots || (Beacon && Slots < int32(Beacon->Param[0]))) return Message(TEXT("传送名额不足"));
    if (T.TowerState.SaleToken != Pick.Gate)
    {
        Pick = {};
        Pick.Gate = T.TowerState.SaleToken;
        PickedToken = Selected = SelectedSoldier = INDEX_NONE;
        PlayUISound(EUISound::Click);
        return Message(Beacon ? TEXT("点选己方已建成的防御塔") : TEXT("点选兵牌，再点传送确认"));
    }
    if (Beacon || Pick.Cards.IsEmpty())
    {
        Pick = {};
        return;
    }
    const auto& Hand = Game.Hands[MySide()];
    int32 Mask = 0;
    for (int32 Token : Pick.Cards)
    {
        const int32 CardSlot = Hand.Index(Token);
        if (CardSlot < 0)
        {
            Pick.Cards.Reset();
            return Message(TEXT("手牌已变化，请重新选择"));
        }
        Mask |= 1 << CardSlot;
    }
    SendOrder(FMatchInput::Batch(Pick.Gate, Mask, Hand.NextToken));
    Pick = {};
    CommandMenuOpen = false;
}

void AZBattleHUD::PortalTarget(const FZHit& Target)
{
    if (Paused || Watching() || Game.Winner != -2) return;
    auto& Pick = Match->PortalPick;
    const int32 Side = MySide(), Gate = Game.TowerByToken(Side, Pick.Gate);
    if (!Game.IsPortal(Side, Gate)) { Pick = {}; return; }
    if (Game.TowerStats[Game.Tiles[Gate].Tower].Skill(3081))
    {
        const auto* Card = Target.Action == EZAction::HandCard ? Game.Hands[Side].Find(Target.Index) : nullptr;
        if (!Card || !Card->IsTroop()) return Message(TEXT("请选择兵牌"));
        if (!Pick.Cards.RemoveSingle(Card->Token))
        {
            if (Pick.Cards.Num() >= Game.PortalSlots(Side, Gate)) return Message(TEXT("已选满，再点传送确认"));
            Pick.Cards.Add(Card->Token);
        }
        PlayUISound(EUISound::Card);
        return;
    }
    const int32 Cell = Target.Action == EZAction::Select ? Target.Index : HandDropCell();
    if (Cell < 0) return;
    if (Game.BeaconTarget(Side, Gate, Cell, INDEX_NONE, Game.Tick))
    {
        Pick.Tower = Game.Tiles[Cell].TowerState.SaleToken;
        return Message(TEXT("请选择信标范围内的敌方空地"));
    }
    const int32 From = Game.TowerByToken(Side, Pick.Tower);
    if (From < 0) return Message(TEXT("请先选择己方已建成的防御塔"));
    if (!Game.BeaconTarget(Side, Gate, From, Cell, Game.Tick)) return Message(TEXT("请选择高亮的敌方空地"));
    SendOrder(FMatchInput::Beacon(Pick.Gate, Pick.Tower, Cell));
    Pick = {};
    CommandMenuOpen = false;
}

void AZBattleHUD::PointerInput(bool Press, const FKey& Button)
{
    using A = EZAction;
    if (StartingBattle())
    {
        Down = false;
        return;
    }
    if (Press && !Down)
    {
        const bool RightMouse = Button == EKeys::RightMouseButton;
        const bool MiddleMouse = Button == EKeys::MiddleMouseButton;
        First = HitAt(Pointer);
        const bool Picking = InBattle && Match && Match->PortalPick.Gate &&
            (First.Action == A::HandCard || First.Action == A::Select || First.Action == A::Soldier);
        if (RightMouse || (!Picking && First.Action != A::CommandMenu && First.Action != A::ToggleCommand &&
                           First.Action != A::PortalCommand))
        {
            CommandMenuOpen = false;
            if (Match) Match->PortalPick = {};
        }
        Panning = InBattle && (First.Action == A::Select || First.Action == A::Build || First.Action == A::Soldier ||
                               First.Action == A::GMPlace);
        // Middle click is reserved for grabbing the field. Leave cards and UI controls alone.
        if (MiddleMouse && (!Panning || ScrollAt(Pointer)))
            return;
        if (RightMouse && BattlePopup == A::Chest) BattlePopup = A::None;
        if (First.Action == A::HandCard || (InBattle && Game.HandMode &&
            (First.Action == A::Cast || First.Action == A::EquipmentSlot)))
        {
            BattlePopup = A::None;
            SpecialFocus = INDEX_NONE;
            ClearTip();
        }
        if (RightMouse || First.Action == A::HandCard)
        {
            AimDeathBook = false;
            PassiveSlot = INDEX_NONE;
        }
        if (RightMouse) PickedToken = INDEX_NONE;
        DragList = ScrollAt(Pointer);
        PressTime = Clock;
        StartPoint = Last = Pointer;
        Dragging = false;
        IgnoreClick = RightMouse || MiddleMouse;
        if (!IgnoreClick && First.Action == A::HandCard && Game.Tick >= 0)
        {
            const int32 Kind = HandRules::TowerKind(First.Index);
            if (Kind && !Game.TowerStatus(MySide(), Kind).CanBuild())
            {
                PickedToken = INDEX_NONE;
                IgnoreClick = true;
                Message(Game.TowerLimitMessage(MySide(), Kind));
            }
        }
    }
    if ((Press || Down) && First.Action == A::ReplayScrub && Watching() && !IgnoreClick)
    {
        const double F = FMath::Clamp((Pointer.X - First.Min.X) / FMath::Max(1., First.Max.X - First.Min.X), 0., 1.);
        ScrubTick = FMath::RoundToInt(F * Match->Tape.Hashes.Num()) - BattleTime::Countdown;
        Down = Press;
        ReplayRate();
        if (!Press) SeekReplay(ScrubTick.GetValue());
        return;
    }
    // The collection has no deck slots to drop onto. Its cards only support browsing.
    const bool CanDragCandidate = First.Action == A::Choose && !Mobile && Pane != AllCardsPane && Pane != AddCardPane;
    const bool MousePan = Panning && Button.IsValid();
    // A quick swipe may deliver its final (or only) displacement on release.
    if (Press || (Down && (DragList || MousePan || (!InBattle && First.Action == A::Slot))))
    {
        const auto Delta = (Dragging ? Last : StartPoint) - Pointer;
        if (!Dragging && Delta.Size() > 8)
        {
            Dragging = true;
            if (InBattle && Game.HandMode && !IgnoreClick && First.Action == A::HandCard)
                PlayUISound(EUISound::CardDrag);
            // Commit once. A vertical swipe must never turn into a drop after crossing the deck.
            if (DragList == &Candidates && CanDragCandidate && !IgnoreClick &&
                (FMath::Abs(Delta.X) > FMath::Abs(Delta.Y) || Clock - PressTime >= .25f))
                DragList = nullptr;
            if (First.Action == A::EditAI && (First.Index == int32(EAIEdit::Grip) ||
                (First.Index == int32(EAIEdit::Install) && (FMath::Abs(Delta.X) > FMath::Abs(Delta.Y) || Clock - PressTime >= .3f))))
                DragList = nullptr;
        }
        if (Dragging && DragList && (!InBattle || Deploying() || (!Paused && Game.Winner == -2)))
            DragList->Move(DragList->Orientation == Orient_Horizontal ? Delta.X : Delta.Y);
        else if (Dragging && Panning && (!Paused || Deploying()) && Game.Winner == -2)
        {
            // Keep the grabbed ground point under the pointer at either camera pitch.
            const auto To = Origin + Pointer * Ratio;
            Table->Focus(Table->Pan + Table->GroundAt(To + Delta * Ratio) - Table->GroundAt(To));
        }
        if (Dragging && !DragList && !IgnoreClick && !InBattle && (First.Action == A::Slot || CanDragCandidate))
        {
            if (DragCard < 0)
                PlayUISound(EUISound::CardDrag);
            DragCard = First.Action == A::Slot ? EditingDeck()[First.Index] : First.Index;
        }
        if (First.Action == A::Minimap && !Paused)
        {
            auto UV = (Pointer - First.Min) / (First.Max - First.Min);
            if (Overview)
            {
                Overview = false;
                Table->ResetView();
                Configure();
            }
            Table->Focus(FVector2D(UV.X - .5, .5 - UV.Y) * Table->Span());
        }
        Last = Pointer;
    }
    if (!Press && Down)
    {
        // Mouse-up can be the first frame with a different position during a quick swipe.
        if ((Pointer - StartPoint).Size() > 8)
            Dragging = true;
        const auto Target = HitAt(Pointer);
        // Consume the release even if the timer crossed the threshold since the last paint.
        if (InBattle && Game.HandMode && HoldingCard(A::Cast)) IgnoreClick = true;
        if (!IgnoreClick && InBattle && CommandMenuOpen && Match->PortalPick.Gate &&
            (First.Action == A::HandCard || First.Action == A::Select || First.Action == A::Soldier))
        {
            if (!Dragging) PortalTarget(Target);
        }
        else if (!IgnoreClick && InBattle && Game.HandMode && First.Action == A::HandCard)
        {
            if (Dragging)
                DropHand(First.Index, Target);
            else if (Target.Action == A::HandCard && Target.Index == First.Index)
            {
                const auto* Card = Game.Hands[MySide()].Find(First.Index);
                const int32 Active = ActiveToken();
                const auto* From = Game.Hands[MySide()].Find(Active);
                const bool Unit = Card && (Card->IsTroop() || Card->IsBuilding());
                const auto* HeldRule = From && From->IsSpecial() ? &Game.HandConfig.Specials[From->Special] : nullptr;
                if (Active == First.Index)
                {
                    PlayUISound(EUISound::Cancel);
                    CancelPointer();
                }
                // A tap picks the special, even if a suitable troop was already selected.
                // Only a previously selected special can apply to a tapped target.
                else if ((HeldRule && Card && Game.CanMakeBuilding(*From, *Card)) ||
                         (HeldRule && HeldRule->SelectsTroop() && Card && Card->IsTroop()) ||
                         (Game.Tick >= 0 && Unit && From && From->CanMerge(*Card)))
                {
                    const bool Merging = (HeldRule && Card && Game.CanMakeBuilding(*From, *Card)) ||
                                         (Game.Tick >= 0 && Unit && From && From->CanMerge(*Card));
                    if (!Merging)
                        PlayUISound(EUISound::Confirm);
                    DropHand(PickedToken, Target);
                }
                else if (Game.Tick < 0 && !Unit) Message(TEXT("尚未开战"));
                else
                {
                    PickedToken = First.Index;
                    PairSource = PairTarget = INDEX_NONE;
                    Selected = SelectedSoldier = TowerCell = INDEX_NONE;
                    UnitDetails.Offset = 0;
                    Pane = 0;
                    NoticeTime = 0;
                    PlayUISound(EUISound::Card);
                }
            }
        }
        else if (!Dragging && !IgnoreClick && ActiveToken() >= 0 &&
                 (First.Action == A::Select || First.Action == A::Soldier))
        {
            if (Tip) Activate(A::TipBack);
            else
            {
                const auto* Held = Game.Hands[MySide()].Find(PickedToken);
                const bool UnitTarget = Held && Held->IsSpecial() && Game.HandConfig.Specials[Held->Special].TargetsUnit();
                DropHand(PickedToken, UnitTarget && First.Action == A::Soldier ? First : Target);
            }
        }
        else if (Dragging && !IgnoreClick && !DragList && First.Action == A::EditAI && Target.Action == A::EditAI)
        {
            if (First.Index == int32(EAIEdit::Install))
            {
                // The inline parameter and clear buttons sit over the block's hit region.
                for (const auto& Zone : Hits)
                    if (Zone.Action == A::EditAI && Zone.Index == int32(EAIEdit::Socket) && Zone.Contains(Pointer) &&
                        Zone.InlineLink / 16 == int32(AIEditor.Block))
                    {
                        EditAI(EAIEdit::Socket, Zone.InlineLink);
                        EditAI(EAIEdit::Install, First.InlineLink);
                        break;
                    }
            }
            else if (First.Index == int32(EAIEdit::Grip))
                for (const auto& Zone : Hits)
                    if (Zone.Action == A::EditAI && Zone.Index == int32(EAIEdit::Select) && Zone.Contains(Pointer))
                    {
                        EditAI(EAIEdit::MoveTo, FAIProgram::MaxRules * First.InlineLink + Zone.InlineLink);
                        break;
                    }
        }
        else if (DragCard >= 0 && Target.Action == A::Slot)
            ApplySwap(Target.Index, DragCard);
        else if (DragCard >= 0 && Target.Action == A::Roster && Target.Index == AddCardPane)
            ApplySwap(EditingDeck().Num(), DragCard);
        else if (DragCard >= 0 && First.Action == A::Slot && Target.Action == A::Choose)
            ApplySwap(First.Index, Target.Index);
        // A moving soldier can walk out from under a stationary finger before release.
        else if (!Dragging && !IgnoreClick &&
                 (First.Action == A::Soldier || (Target.Action == First.Action && Target.Index == First.Index &&
                                                Target.InlineLink == First.InlineLink)))
            Activate(First.Action, First.Index, First.InlineLink);
        DragCard = -1;
        DragList = nullptr;
    }
    Down = Press;
}

void AZBattleHUD::CancelPointer()
{
    if (ScrubTick.IsSet())
    {
        ScrubTick.Reset();
        ReplayRate();
    }
    PinchTarget = 0;
    AimDeathBook = false;
    Down = Dragging = Panning = false;
    PickedToken = INDEX_NONE;
    PassiveSlot = INDEX_NONE;
    DragList = nullptr;
    DragCard = INDEX_NONE;
}

void AZBattleHUD::Pinch(FVector2D From, FVector2D To, FVector2D Other)
{
    if (StartingBattle())
        return;
    if (!InBattle || BattlePopup == EZAction::Chest || Game.Winner != -2 ||
        (!Deploying() && (GMPanel != EZGMPanel::Closed || Paused)))
        return;
    const double Distance = FMath::Max(1., (From - Other).Size());
    // Accumulate small touch deltas and use a dead band to avoid switching
    // repeatedly when fingers hover near the midpoint between two steps.
    if (PinchTarget == 0)
        PinchTarget = Table->Zoom;
    PinchTarget = FMath::Clamp(float(PinchTarget * FMath::Max(1., (To - Other).Size()) / Distance),
                               AZTable::MinZoomStep / 10.f, AZTable::MaxZoomStep / 10.f);
    if (FMath::Abs(PinchTarget - Table->Zoom) >= .06f)
        ZoomAt(FMath::RoundToInt(PinchTarget * 10) - Table->ZoomStep(), (From + Other) * .5);
    Table->Focus(Table->Pan + Table->GroundAt((From + Other) * .5) - Table->GroundAt((To + Other) * .5));
}

void AZBattleHUD::HandleInput(float Dt)
{
    using A = EZAction;
    if (StartingBattle())
        return;
    auto* PC = PlayerOwner.Get();
    // Mouse hover remains live while the GM overlay owns the keyboard.
    float X = 0, Y = 0;
    const bool Mouse = !Mobile && !Down && PC->GetMousePosition(X, Y);
    if (Mouse)
        Pointer = (FVector2D(X, Y) - Origin) / Ratio;
    if (Pane == TitlePane)
    {
        if (LoadingLobby())
            return;
#if !UE_BUILD_SHIPPING
        if (!Down && PC->WasInputKeyJustPressed(EKeys::Tab))
        {
            TitleArt = EZTitleArt((int32(TitleArt) + 1) % int32(EZTitleArt::Count));
            Hits.Reset();
        }
#endif
        if (!Down && (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::SpaceBar)))
            Activate(A::Roster, BattleLobby);
        return;
    }
    if (InBattle && CommandMenuOpen && PC->WasInputKeyJustPressed(EKeys::Escape))
    {
        PlayUISound(EUISound::Cancel);
        CommandMenuOpen = false;
        Match->PortalPick = {};
        return;
    }
    if (InBattle && BattlePopup == A::Chest)
    {
        if (PC->WasInputKeyJustPressed(EKeys::Escape))
        {
            PlayUISound(EUISound::Cancel);
            BattlePopup = A::None;
        }
        return;
    }
    if (AIEditor.Open)
    {
        if (PC->WasInputKeyJustPressed(EKeys::Escape))
        {
            PlayUISound(EUISound::Cancel);
            EditAI(EAIEdit::Back, 0);
        }
        return;
    }
    if (GMPanel != EZGMPanel::Closed)
    {
        if (Deploying() && Mouse)
        {
            const auto Over = HitAt(Pointer);
            Hovered = Over.Action == A::GMPlace ? Over.Index : INDEX_NONE;
        }
        if (PC->WasInputKeyJustPressed(EKeys::Escape))
            Activate(A::GMBack);
        return;
    }
#if !UE_BUILD_SHIPPING
    // GM-only art check. Do not turn UI inspection or commander spells into unit casts.
    if (InBattle && Game.GMUsed && !Paused && Game.Winner == -2 && SelectedSoldier != INDEX_NONE &&
        PC->WasInputKeyJustPressed(EKeys::K))
    {
        for (auto& U : Game.Army)
            if (U.Serial == SelectedSoldier && !U.Frost.Disabled(Game.Tick) && !U.Monk.Slot && !U.Angel.Slot && U.BlizzardCell == INDEX_NONE)
            {
                const auto& Clips = Game.Cards[U.Card].Spec(U.Form).SkillClips;
                // Preview the one-shot track without changing the simulation recovery timer.
                if (const auto* Clip = Clips.FindByPredicate([](const FSkillClip& C) { return !C.Loop && !C.Slots.IsEmpty(); }))
                {
                    U.PlaySkill(Clip->Slots[0], Game.Tick + 1, Clip->Finish);
                }
                break;
            }
    }
#endif
    if (InBattle && !Mobile && !Paused && Game.Winner == -2 && PC->WasInputKeyJustPressed(EKeys::H))
    {
        CloseConstruction(true);
        BattlePopup = A::None;
        Table->Scenic = !Table->Scenic;
        Hits.Reset();
        Activate(A::Close);
        Configure();
    }
    if (!InBattle && PC->WasInputKeyJustPressed(EKeys::Escape))
    {
        if (ReplayLibrary) Activate(A::ReplayDismiss);
        else if (Game.Buffs.Contains(Tip))
            Activate(A::TipBack);
        else if (CastleMenuOpen)
            Activate(A::CastleMenu, INDEX_NONE);
        else if (ChosenTowerSlot != INDEX_NONE)
        {
            PlayUISound(EUISound::Cancel);
            ChosenTowerSlot = INDEX_NONE;
        }
        else if (SetTip)
        {
            PlayUISound(EUISound::Cancel);
            SetTip = 0;
        }
        else if (RaceMenuOpen)
        {
            PlayUISound(EUISound::Cancel);
            RaceMenuOpen = false;
        }
        else if (ChosenSlot != INDEX_NONE)
        {
            PlayUISound(EUISound::Cancel);
            ChosenSlot = INDEX_NONE;
        }
        else if (ShowCardOdds)
        {
            PlayUISound(EUISound::Cancel);
            ShowCardOdds = false;
        }
        else if (Tip)
            Activate(A::TipBack);
        else if (Comparing)
            Activate(A::CancelSwap);
        else
        {
            PlayUISound(EUISound::Cancel);
            ResetSelection(Pane == 1 || Pane == AddCardPane ? 0 : BattleLobby);
        }
    }
    if (!InBattle || Game.Winner != -2)
        return;
    Hovered = -1;
    if (Mouse)
    {
        auto Over = HitAt(Pointer);
        if (Over.Action == A::Select || Over.Action == A::Build)
            Hovered = Over.Index;
    }
    if (Tip && PC->WasInputKeyJustPressed(EKeys::Escape))
        Activate(A::TipBack);
    else if ((AimDeathBook || ActiveToken() >= 0 || InspectedEquipmentSlot() >= 0) && PC->WasInputKeyJustPressed(EKeys::Escape))
    {
        PlayUISound(EUISound::Cancel);
        CancelPointer();
    }
    else if (BattlePopup != A::None && PC->WasInputKeyJustPressed(EKeys::Escape))
        Activate(BattlePopup);
    else if (PC->WasInputKeyJustPressed(EKeys::Escape) && (ChoosingSite || TowerCell != INDEX_NONE))
    {
        PlayUISound(EUISound::Cancel);
        if (TowerCell != INDEX_NONE)
            TowerCell = INDEX_NONE;
        else
            CloseConstruction();
    }
    else if (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::P))
        Activate(A::Pause);
    if (Paused)
        return;
    if (PC->WasInputKeyJustPressed(EKeys::SpaceBar))
        Activate(A::Center, 0);
    else if (PC->WasInputKeyJustPressed(EKeys::Tab))
        Activate(A::Center, 1);
    if (PC->WasInputKeyJustPressed(EKeys::R))
        Activate(A::Reset);
    if (!Mobile && PC->WasInputKeyJustPressed(EKeys::V))
        Activate(A::ViewMode);
    if (PC->WasInputKeyJustPressed(EKeys::Q))
        Activate(A::Cast, 0);
    if (!Game.HandMode && PC->WasInputKeyJustPressed(EKeys::W))
        Activate(A::Cast, 1);
    if (!Game.HandMode && PC->WasInputKeyJustPressed(EKeys::E))
        Activate(A::Cast, 2);
    FVector2D Delta = FVector2D::ZeroVector;
    // Slate keeps Pointer current during capture. Keep scrolling even when no new move events arrive.
    const bool DraggingCard = DraggingHand() && Interface->IsMouseGesture() && Game.Tick >= 0 && ActiveToken() >= 0;
    const auto Field = HandField(Mobile);
    if (DraggingCard && Pointer.Y < Field.Max.Y)
    {
        // The card rides above the cursor. Use its leading edges and the drop point below it.
        const auto Card = HandDragBounds();
        constexpr double Margin = 12;
        if (Card.Min.X <= Field.Min.X + Margin) Delta.X += 1;
        else if (Card.Max.X >= Field.Max.X - Margin) Delta.X -= 1;
        if (Card.Min.Y <= Field.Min.Y + Margin) Delta.Y += 1;
        else if (Pointer.Y >= Field.Max.Y - Margin)
        {
            const auto Action = HitAt(Pointer).Action;
            if (Action == A::Select || Action == A::Soldier) Delta.Y -= 1;
        }
    }
    else if ((!Preview && Mouse && !Overview) || DraggingCard)
    {
        const auto Pixel = (Pointer * Ratio + Origin) / Screen;
        if (Pixel.X >= 0 && Pixel.X <= 1 && Pixel.Y >= 0 && Pixel.Y <= 1)
        {
            // Preserve ordinary viewport scrolling and the bottom edge below the deck.
            const auto Edge = [](double V) { return V < .008 ? 1. : V > .992 ? -1. : 0.; };
            Delta += FVector2D(Edge(Pixel.X), Edge(Pixel.Y));
        }
    }
    const bool CardScroll = DraggingCard && !Delta.IsZero();
    Delta += FVector2D(PC->IsInputKeyDown(EKeys::Left) - PC->IsInputKeyDown(EKeys::Right),
                       PC->IsInputKeyDown(EKeys::Up) - PC->IsInputKeyDown(EKeys::Down));
    if (!Delta.IsZero())
    {
        const float PanSpeed = CardScroll ? 1300.f : 650.f;
        Table->Move(Delta.GetSafeNormal() * Dt * Ratio * PanSpeed);
        // The placement view restores its pitch and zoom around the point reached by scrolling.
        if (CardScroll && Table->PlacementBlend > 0)
            SavedPan = Table->Pan;
    }
}

void AZBattleHUD::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Loaded || !PlayerOwner)
        return;
    Configure();
    // Charge elapsed time to the previous frame, before input can start a new effect.
    PromoteTime = FMath::Max(0.f, PromoteTime - DeltaSeconds);
    SwapTime = FMath::Max(0.f, SwapTime - DeltaSeconds);
    AdvancePendingBattleEntry();
#if WITH_DEV_AUTOMATION_TESTS
    if (TestStep >= 0 && Clock > .4f && !LoadingLobby())
        CheckControls();
#endif
    HandleInput(DeltaSeconds);
    if (LoadingLobby())
    {
        PreloadLobbyBatch();
#if !UE_BUILD_SHIPPING
        if (LobbyBatch == LobbyBatches() / 2 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureLoading")))
            FScreenshotRequest::RequestScreenshot(TEXT("Title-Loading"), true, false);
#endif
    }
    if (AIEditor.Sandbox && !AIEditor.Paused)
    {
        AIEditor.Clock += DeltaSeconds;
        for (int32 Budget = 8; Budget > 0 && AIEditor.Clock >= BattleTime::Seconds && !AIEditor.Paused; --Budget)
        {
            AIEditor.Clock -= BattleTime::Seconds;
            AIEditor.Advance();
        }
    }
    NoticeTime -= DeltaSeconds;
    Clock += DeltaSeconds;
    ObserveMatch(DeltaSeconds);
    if (InBattle)
    {
        // Auto-play or a replacement deal can remove the inspected card without a local pointer event.
        if (HandRules::Drawn(PickedToken) && !Game.Hands[MySide()].Find(PickedToken))
        {
            PickedToken = INDEX_NONE;
            ClearTip();
        }
        if (PairSource != PickedToken) PairSource = PairTarget = INDEX_NONE;
        // Automatic play may spend the chest while its local preview is open.
        if (BattlePopup == EZAction::Chest && (Game.Winner != -2 || !Game.Hands[MySide()].Find(ChestToken)))
            BattlePopup = EZAction::None;
        if (SelectedSoldier != INDEX_NONE || InspectingCard())
            RefreshSoldierSelection();
        if (Paused || Game.Winner != -2)
            Table->Scenic = false;
        // Resolve releases against the last visible projection, then update the next frame.
        if (Game.HandMode) UpdatePlacementView(WantsPlacementView(), DeltaSeconds);
        UpdateConstruction(DeltaSeconds);
        Configure();
        FrameTable();
    }
    else
    {
        const bool bSuppressMenuBgm = Preview || Online() || Watching() || StartingBattle();
        const TCHAR* MenuTrack = bSuppressMenuBgm ? nullptr : (Pane == TitlePane ? TEXT("title_bgm") : TEXT("lobby_bgm"));
        BattleMusic.UpdateTrack(*this, MenuTrack, false);
    }
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCapture")) && Clock >= 2 && Clock - DeltaSeconds < 2)
        FScreenshotRequest::RequestScreenshot(true);
#endif
}
