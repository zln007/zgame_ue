#include "ZBattleHUD.h"
#include "ZLandscapeUI.h"
#include "ZTable.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "ZBoardTexture.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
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
FString ProfilePath()
{
    return FPaths::ProjectSavedDir() / TEXT("Landscape.ini");
}

bool IsConstructionTarget(const FBattle& Game, int32 Cell, int32 Side)
{
    if (!Game.Tiles.IsValidIndex(Cell))
        return false;
    const auto& T = Game.Tiles[Cell];
    return T.Side == Side && (T.Site == ESite::Mine || T.Site == ESite::Camp);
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
        const FDateTime FontTime = IFileManager::Get().GetTimeStamp(
            *(FPaths::ProjectContentDir() / TEXT("B/fonts/landscape-sc.ttf")));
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
    Preview = FParse::Param(FCommandLine::Get(), TEXT("ZAutoBattle"));
#endif
    if (Loaded)
    {
        for (const auto& Tower : Game.Towers)
            if (Tower->GetIntegerField(TEXT("level")) == 1)
                MinTowerPrice = FMath::Min(MinTowerPrice, Tower->GetIntegerField(TEXT("price")));
        MapIndex = Game.MapFor(Mobile);
        for (auto& Deck : Decks)
            Deck = Game.Deck[0];
        Decks[1] = Game.Deck[1];
        // Rendered control tests use the demo roster, independent of the player's save.
        if (!(Preview && FParse::Param(FCommandLine::Get(), TEXT("ZCheckUI"))))
        {
            Restore();
            RestoreAI();
        }
        ResetSelection();
    }
    Interface = CreateWidget<UZLandscapeUI>(PlayerOwner, UZLandscapeUI::StaticClass());
    Interface->HUD = this;
    Interface->AddToViewport();
    Interface->SetVisibility(ESlateVisibility::Visible);
    Interface->SetIsFocusable(false);
    Interface->ForceVolatile(true);
    Configure();
    if (Loaded)
        OpenMatchClock();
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

void AZBattleHUD::DecodeProfile(const FString& Text)
{
    TArray<FString> Parts;
    Text.ParseIntoArrayWS(Parts);
    if (Parts.Num() < 11)
        return;
    auto Read = [&](int32 I) { return FCString::Atoi(*Parts[I]); };
    Wins = Read(0);
    Games = Read(1);
    auto DeckAt = [&](int32 K)
    {
        TArray<int32> Out;
        for (int32 I = 0; I < 8; ++I)
        {
            const int32 Id = Read(K + I);
            Out.Add(Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; }));
        }
        // Older saves allowed more legendaries. Keep the first two and all unaffected slots.
        int32 Legendaries = 0;
        for (int32& Card : Out)
            if (Game.Cards.IsValidIndex(Card) && Game.Cards[Card].Rank == LegendaryRank &&
                ++Legendaries > MaxLegendaries)
            {
                for (int32 I = 0; I < Game.Cards.Num(); ++I)
                    if (Game.Cards[I].Rank != LegendaryRank && !Out.Contains(I))
                    {
                        Card = I;
                        break;
                    }
            }
        return Out;
    };
    if (Parts.Num() == 11)
    {
        auto Old = DeckAt(3);
        if (Game.ValidDeck(Old))
            Decks[0] = Old;
    }
    else if (Parts.Num() >= 28)
    {
        if (Game.CanSelectMap(Read(2), Mobile))
            MapIndex = Read(2);
        ActivePreset = FMath::Clamp(Read(3), 0, 2);
        for (int32 I = 0; I < 3; ++I)
        {
            auto Saved = DeckAt(4 + I * 8);
            if (Game.ValidDeck(Saved))
                Decks[I] = Saved;
        }
        // Old profiles contain only id/stars/shards. Keep the demo material balance on migration.
        const bool HasProgress = Parts.IsValidIndex(28) && Parts[28] == TEXT("cards-v2");
        const int32 Stride = HasProgress ? 5 : 3;
        for (int32 I = HasProgress ? 29 : 28; I + Stride <= Parts.Num(); I += Stride)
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
    FString Text = FString::Printf(TEXT("%d %d %d %d"), Wins, Games, MapIndex, ActivePreset);
    for (const auto& D : Decks)
        for (int32 I : D)
            Text += FString::Printf(TEXT(" %d"), Game.Cards[I].Id);
    Text += TEXT(" cards-v2");
    for (const auto& C : Game.Cards)
        Text += FString::Printf(TEXT(" %d %d %d %d %d"), C.Id, C.Stars, C.Shards, C.AdvMats, int32(C.Advanced));
    return Text;
}

void AZBattleHUD::Start(bool bAutoBattle)
{
    Match->Running = false;
    Game.Deck[0] = Decks[ActivePreset];
    int32 Seed = Preview ? 456 : FMath::Rand();
#if !UE_BUILD_SHIPPING
    if (Preview)
        FParse::Value(FCommandLine::Get(), TEXT("ZSeed="), Seed);
#endif
    Game.Start(MapIndex, Seed);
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
    BattlePopup = EZAction::None;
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
    Report = 0;
    Preset = ActivePreset;
    ResetSelection();
    Speed = 1;
    Accumulator = NoticeTime = 0;
    Finished = false;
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
        const bool Scenic = Table->Scenic;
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

void AZBattleHUD::ResetSelection(int32 NewPane)
{
    PromoteTime = SwapTime = 0;
    ClearTip();
    Pane = NewPane;
    Comparing = false;
    Inspect = EditingDeck()[Slot];
    InspectForm = EUnitForm::Standard;
}

TArray<int32> AZBattleHUD::CandidateCards() const
{
    // Browsing keeps the configured order across presets. Replacement lists put unused cards first.
    TArray<int32> Ordered;
    Ordered.Reserve(Game.Cards.Num());
    TArray<int32, TInlineAllocator<8>> InGroup;
    for (int32 I = 0; I < Game.Cards.Num(); ++I)
    {
        const auto& C = Game.Cards[I];
        if ((FilterRace && C.RaceId != FilterRace) || (FilterRank && C.Rank != FilterRank))
            continue;
        if (Pane != AllCardsPane && EditingDeck().Contains(I))
            InGroup.Add(I);
        else
            Ordered.Add(I);
    }
    Ordered.Append(InGroup);
    return Ordered;
}

void AZBattleHUD::ResetCandidates()
{
    Candidates.Offset = 0;
    if (Pane != AllCardsPane)
        return;
    // Keep the inspected card if visible in the first two rows after a preset or filter change.
    const auto Cards = CandidateCards();
    if (!Cards.IsEmpty() && !MakeConstArrayView(Cards).Left(MobileCardColumns * 2).Contains(Inspect))
        Activate(EZAction::Choose, Cards[0]);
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

FString AZBattleHUD::LegendaryLimitText()
{
    return FString::Printf(TEXT("传说卡最多上阵 %d 张"), MaxLegendaries);
}

void AZBattleHUD::ApplySwap(int32 To, int32 Card)
{
    if (EditingDeck()[To] == Card)
        return;
    auto Proposed = ProposedDeck(To, Card);
    if (!Game.ValidDeck(Proposed))
    {
        Message(LegendaryLimitText());
        return;
    }
    Decks[Preset] = MoveTemp(Proposed);
    if (ActivePreset == Preset)
        Game.Deck[0] = EditingDeck();
    Slot = To;
    NoticeTime = 0;
    ResetSelection();
    SwapSlot = To;
    SwapTime = SwapDuration;
    Save();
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
    if (Action == A::GMResetStars && GMPanel == EZGMPanel::Menu &&
        Game.Cards.ContainsByPredicate([](const FCard& C) { return C.Stars > 1 || C.Advanced; }))
        GMPanel = EZGMPanel::ConfirmReset;
    else if (Action == A::GMConfirmReset && GMPanel == EZGMPanel::ConfirmReset)
        ResetAllStars();
    else if (InBattle && Game.Winner == -2 && (GMPanel == EZGMPanel::Menu || Deploying()))
    {
        if (Action == A::GMUnitScale && GMPanel == EZGMPanel::Menu)
        {
            Table->UnitPercent = I == 0 ? 100 : FMath::Clamp(Table->UnitPercent + I, 50, 150);
            return;
        }
        if (Action == A::GMBase || Action == A::GMAdvanced || Action == A::GMBuildings)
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
        else if ((Action == A::GMCard && Game.Cards.IsValidIndex(I)) ||
                 (GMTab == A::GMBuildings && (Action == A::GMMine || Action == A::GMUpgrade ||
                  (Action == A::GMTower && Game.Towers.IsValidIndex(I) && Game.Towers[I]->GetIntegerField(TEXT("level")) == 1))))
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
    return InBattle && !Watching() && !Table->Scenic && !Deploying() &&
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

void AZBattleHUD::Activate(EZAction Action, int32 I, int32 InlineLink)
{
    using A = EZAction;
    if (!Loaded)
        return;
    if (Online() && !InBattle && Action != A::Home)
        return;
    if ((Watching() || Online()) && (Action == A::ToggleGM || Action == A::Play))
        return;
    if (Watching() && (Action == A::BuildMode || Action == A::Build || Action == A::TowerChoice ||
        Action == A::Cast || Action == A::Improve || Action == A::Auto))
        return;
    if (AIEditor.Open || Action == A::EditAI)
    {
        if (!InBattle && Action == A::EditAI && GMPanel == EZGMPanel::Closed && !Comparing)
            EditAI(EAIEdit(I), InlineLink);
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
        HandleGM(Action, I);
        Match->Rate = Paused || GMPanel == EZGMPanel::ConfirmReset ? 0 : Speed;
        return;
    }
    const bool TipAction = Action == A::Tip || Action == A::TipLink || Action == A::TipBack;
    if (Comparing && !TipAction && Action != A::ConfirmSwap && Action != A::CancelSwap)
        return;
    if (!TipAction)
        ClearTip();
    if (InBattle && (Paused || Game.Winner != -2) && Action != A::Home && Action != A::Play && Action != A::Pause)
        return;
    if (InBattle && Action != A::TowerChoice && Action != A::Build)
        TowerCell = INDEX_NONE;
    switch (Action)
    {
    case A::Replay:
        if (!InBattle)
            StartReplay();
        break;
    case A::Play:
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
        break;
    case A::Home:
        LeaveMatch();
        break;
    case A::Troop:
    case A::Slot:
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
        if (!EditingDeck().Contains(Inspect))
        {
            CompareCard(I, Inspect);
            break;
        }
        if (Inspect != EditingDeck()[I])
            InspectForm = EUnitForm::Standard;
        Slot = I;
        Inspect = EditingDeck()[I];
        Pane = 0;
        Selected = INDEX_NONE;
        break;
    case A::Choose:
        if (Pane == 1 && EditingDeck()[Slot] != I)
            CompareCard(Slot, I);
        else
        {
            if (Inspect != I)
                InspectForm = EUnitForm::Standard;
            Inspect = I;
            if (EditingDeck().Contains(I))
                Slot = EditingDeck().Find(I);
        }
        break;
    case A::Roster:
        ResetSelection(I);
        FilterRace = FilterRank = 0;
        ResetCandidates();
        break;
    case A::Race:
        FilterRace = I;
        ResetCandidates();
        break;
    case A::Rank:
        FilterRank = FilterRank == I ? 0 : I;
        ResetCandidates();
        break;
    case A::More:
        Candidates.Offset = FMath::Min(float(I), Candidates.MaxOffset);
        break;
    case A::ToggleCardForm:
        if (!InBattle && !Game.Cards[Inspect].AdvName.IsEmpty())
        {
            const auto& C = Game.Cards[Inspect];
            InspectForm = InspectForm != EUnitForm::Standard ? EUnitForm::Standard
                        : C.Advanced ? EUnitForm::Base : EUnitForm::Advanced;
        }
        break;
    case A::Detail:
        if (Inspect != EditingDeck()[Slot])
            CompareCard(Slot, Inspect);
        else if (Pane == 1)
            ResetSelection();
        else
            Activate(A::Roster, 1);
        break;
    case A::CancelSwap:
        Comparing = false;
        if (Pane != AllCardsPane)
            Inspect = EditingDeck()[Slot];
        break;
    case A::ConfirmSwap:
        if (Comparing)
            ApplySwap(Slot, Inspect);
        break;
    case A::Tip:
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
        if (Tip)
            TipPath.Add(I);
        break;
    case A::TipBack:
        if (TipPath.IsEmpty())
            ClearTip();
        else
            TipPath.Pop();
        break;
    case A::Preset:
        Preset = I;
        ResetSelection(Pane == AllCardsPane ? AllCardsPane : 0);
        ResetCandidates();
        break;
    case A::SetActive:
        ActivePreset = Preset;
        Game.Deck[0] = EditingDeck();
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
        PromotedCard = Inspect;
        RevealUnlock = true;
        SwapTime = 0;
        PromoteTime = PromotionDuration(C);
        NoticeTime = 0;
        Save();
        break;
    }
    case A::SelectMap:
        if (!Game.CanSelectMap(I, Mobile))
            break;
        MapIndex = I;
        Pane = 0;
        Save();
        break;
    case A::TowerList:
        Activate(A::Roster, 2);
        break;
    case A::Bonds:
        Activate(A::Roster, 3);
        break;
    case A::Pause:
        BattlePopup = A::None;
        CloseConstruction(true);
        if (Game.Winner == -2)
            Paused = !Paused;
        Match->Rate = Paused ? 0 : Speed;
        break;
    case A::Speed:
        if (Online())
            break;
        Speed = Speed == 1 ? (Mobile ? 2 : 1.5f) : Speed == 1.5f ? 2 : 1;
        Match->Rate = Speed;
        break;
    case A::Auto:
        SendOrder({EMatchOp::Auto, !Game.Automatic(MySide())});
        break;
    case A::ViewMode:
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
        Overview = !Overview;
        Table->ResetView(Overview);
        break;
    case A::ZoomIn:
    case A::ZoomOut:
        ZoomAt(Action == A::ZoomIn ? 1 : -1, Table->ProjectAt(FVector(Table->Pan.Y, Table->Pan.X, 0)));
        break;
    case A::Center:
    case A::Follow:
    {
        CloseConstruction(true);
        if (Action == A::Center)
            I = Game.Castle[MySide()];
        if (!Table->Centers.IsValidIndex(I))
            break;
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
        if (Report != I)
            Ranks[0].Offset = Ranks[1].Offset = 0;
        Report = I;
        break;
    case A::Odds:
    case A::BattleDeck:
        BattlePopup = BattlePopup == Action ? A::None : Action;
        break;
    case A::ToggleReport:
        ReportOpen = !ReportOpen;
        break;
    case A::Soldier:
    case A::LocateSoldier:
        CloseConstruction(true);
        if (const auto* U = Game.Soldier(I))
        {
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
        Selected = Game.Tiles.IsValidIndex(I) && (Game.Tiles[I].Site != ESite::Empty || Game.Tiles[I].Terrain)
                       ? I : INDEX_NONE;
        if (ChoosingSite && Selected != INDEX_NONE)
            NoticeTime = 0;
        Pane = 0;
        break;
    case A::BuildMode:
        if (ChoosingSite)
            CloseConstruction();
        else
            BeginConstruction();
        break;
    case A::TowerChoice:
        if (TowerCell == InlineLink && HasMarker(TowerCell) && Game.Tiles[TowerCell].Marker == 1)
            Purchase(TowerCell, I);
        break;
    case A::Build:
        if (!CanPickSite() || !HasMarker(I))
            break;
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
        SendOrder({EMatchOp::Upgrade, Selected, I});
        break;
    case A::Cast:
        SendOrder({EMatchOp::Cast, I});
        break;
    case A::Close:
        SelectedSoldier = INDEX_NONE;
        Selected = -1;
        Pane = 0;
        break;
    case A::Dismiss:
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
    if (AIEditor.Open)
    {
        if ((AIEditor.Panel == EAIPanel::Library || AIEditor.Panel == EAIPanel::Save) &&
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
        for (auto* List : {&Abilities, &Candidates})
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
    if (GMPanel != EZGMPanel::Closed && !Deploying())
        return;
    if (auto* List = ScrollAt(Pointer))
        List->Move((List == &Candidates || AIEditor.Open ? Direction : FMath::Sign(Direction)) * List->Step);
    else if (Deploying() ? HitAt(Pointer).Action == EZAction::GMPlace : InBattle && !Paused && Game.Winner == -2)
        ZoomAt(Direction < 0 ? 1 : -1, Origin + Pointer * Ratio);
}

void AZBattleHUD::PointerInput(bool Press, bool RightMouse)
{
    using A = EZAction;
    if (Press && !Down)
    {
        First = HitAt(Pointer);
        DragList = ScrollAt(Pointer);
        PressTime = Clock;
        StartPoint = Last = Pointer;
        Dragging = false;
        IgnoreClick = RightMouse;
        Panning = InBattle && (First.Action == A::Select || First.Action == A::Build || First.Action == A::Soldier ||
                               First.Action == A::GMPlace);
    }
    // A quick swipe may deliver its final (or only) displacement on release.
    if (Press || (Down && (DragList || (!InBattle && First.Action == A::Slot))))
    {
        const auto Delta = (Dragging ? Last : StartPoint) - Pointer;
        if (!Dragging && Delta.Size() > 8)
        {
            Dragging = true;
            // Commit once. A vertical swipe must never turn into a drop after crossing the deck.
            if (DragList == &Candidates && First.Action == A::Choose && !Mobile && !IgnoreClick &&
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
            const auto To = Origin + Pointer * Ratio;
            Table->Focus(Table->Pan + Table->GroundAt(To + Delta * Ratio) - Table->GroundAt(To));
        }
        if (Dragging && !DragList && !IgnoreClick && !InBattle &&
            (First.Action == A::Slot || (!Mobile && First.Action == A::Choose)))
            DragCard = First.Action == A::Slot ? EditingDeck()[First.Index] : First.Index;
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
        if (Dragging && !IgnoreClick && !DragList && First.Action == A::EditAI && Target.Action == A::EditAI)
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
                        EditAI(EAIEdit::MoveTo, 16*First.InlineLink + Zone.InlineLink);
                        break;
                    }
        }
        else if (DragCard >= 0 && Target.Action == A::Slot)
            ApplySwap(Target.Index, DragCard);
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
    PinchTarget = 0;
    Down = Dragging = Panning = false;
    DragList = nullptr;
    DragCard = INDEX_NONE;
}

void AZBattleHUD::Pinch(FVector2D From, FVector2D To, FVector2D Other)
{
    if (!InBattle || Game.Winner != -2 || (!Deploying() && (GMPanel != EZGMPanel::Closed || Paused)))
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
    auto* PC = PlayerOwner.Get();
    // Mouse hover remains live while the GM overlay owns the keyboard.
    float X = 0, Y = 0;
    const bool Mouse = !Mobile && !Down && PC->GetMousePosition(X, Y);
    if (Mouse)
        Pointer = (FVector2D(X, Y) - Origin) / Ratio;
    if (AIEditor.Open)
    {
        if (PC->WasInputKeyJustPressed(EKeys::Escape))
            EditAI(EAIEdit::Back, 0);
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
            if (U.Serial == SelectedSoldier && !U.Frost.Frozen(Game.Tick) && !U.Monk.Slot && !U.Angel.Slot && U.BlizzardCell == INDEX_NONE)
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
        if (Tip)
            Activate(A::TipBack);
        else if (Comparing)
            Activate(A::CancelSwap);
        else
            ResetSelection();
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
    else if (BattlePopup != A::None && PC->WasInputKeyJustPressed(EKeys::Escape))
        Activate(BattlePopup);
    else if (PC->WasInputKeyJustPressed(EKeys::Escape) && (ChoosingSite || TowerCell != INDEX_NONE))
    {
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
        Activate(A::Center);
    if (PC->WasInputKeyJustPressed(EKeys::R))
        Activate(A::Reset);
    if (!Mobile && PC->WasInputKeyJustPressed(EKeys::V))
        Activate(A::ViewMode);
    if (PC->WasInputKeyJustPressed(EKeys::Q))
        Activate(A::Cast, 0);
    if (PC->WasInputKeyJustPressed(EKeys::W))
        Activate(A::Cast, 1);
    if (PC->WasInputKeyJustPressed(EKeys::E))
        Activate(A::Cast, 2);
    FVector2D Delta(PC->IsInputKeyDown(EKeys::Left) - PC->IsInputKeyDown(EKeys::Right),
                    PC->IsInputKeyDown(EKeys::Up) - PC->IsInputKeyDown(EKeys::Down));
    if (!Preview && Mouse && !Overview)
    {
        const auto Pixel = (Pointer * Ratio + Origin) / Screen;
        if (Pixel.X >= 0 && Pixel.X <= 1 && Pixel.Y >= 0 && Pixel.Y <= 1)
        {
            // Only the outer edge of the actual viewport scrolls, never the HUD divider.
            const auto Edge = [](double V) { return V < .008 ? 1. : V > .992 ? -1. : 0.; };
            Delta += FVector2D(Edge(Pixel.X), Edge(Pixel.Y));
        }
    }
    if (!Delta.IsZero())
        Table->Move(Delta.GetSafeNormal() * Dt * Ratio * 650);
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
#if WITH_DEV_AUTOMATION_TESTS
    if (TestStep >= 0 && Clock > .4f)
        CheckControls();
#endif
    HandleInput(DeltaSeconds);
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
        if (SelectedSoldier != INDEX_NONE || InspectingCard())
            RefreshSoldierSelection();
        if (Paused || Game.Winner != -2)
            Table->Scenic = false;
        UpdateConstruction(DeltaSeconds);
        Configure();
        FrameTable();
    }
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCapture")) && Clock >= 2 && Clock - DeltaSeconds < 2)
        FScreenshotRequest::RequestScreenshot(true);
#endif
}
