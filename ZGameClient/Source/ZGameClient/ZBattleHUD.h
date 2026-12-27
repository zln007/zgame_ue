#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "InputCoreTypes.h"
#include "ZMatchWorld.h"
#include "ZAIEditor.h"
#include "ZBattleMusic.h"
#include "ZUIAudio.h"
#include "ZBattleHUD.generated.h"

class AZTable;
class UZLandscapeUI;

enum class EZTitleArt : uint8
{
    Classic,
    Dusk,
    Siege,
    Breach,
    Sortie,
    Clash,
    Legion,
    Count
};

enum class EZGMPanel : uint8
{
    Closed,
    Menu,
    Deploy,
    Hand,
    ConfirmReset
};

enum class EZAction : uint8
{
    None,
    ToggleGM,
    GMUnitScale,
    GMResetStars,
    GMConfirmReset,
    GMBack,
    GMBase,
    GMAdvanced,
    GMBuildings,
    GMTowers,
    GMSide,
    GMCard,
    GMMine,
    GMTower,
    GMUpgrade,
    GMPlace,
    GMSpawnDeck,
    GMAddGold,
    GMHandTroops,
    GMHandSpecials,
    GMHandCamps,
    GMHandLevel,
    GMHandPage,
    GMHandMine,
    GMHandAdd,
    Play,
    Replay,
    Home,
    Slot,
    Troop,
    Choose,
    Roster,
    RaceMenu,
    Race,
    Rank,
    More,
    Promote,
    Preset,
    CastleMenu,
    CastleRace,
    SetActive,
    Tip,
    TipLink,
    TipBack,
    ConfirmSwap,
    CancelSwap,
    AddCard,
    RemoveCard,
    SelectMap,
    TowerList,
    Detail,
    Pause,
    ToggleAutoPlacementView,
    Speed,
    Auto,
    Reset,
    Center,
    Minimap,
    Report,
    Odds,
    Select,
    Soldier,
    LocateSoldier,
    ToggleReport,
    BuildMode,
    Build,
    TowerChoice,
    Improve,
    SellTower,
    Cast,
    Follow,
    Close,
    Dismiss,
    ZoomIn,
    ZoomOut,
    CommandMenu,
    ToggleCommand,
    PortalCommand,
    ViewMode,
    ToggleCardForm,
    EditAI,
    BattleDeck,
    SpecialPool,
    Recruit,
    Chest,
    ChooseChest,
    ConfirmMarket,
    DiscardSpecial,
    HandCard,
    TowerSlot,
    ApplyTower,
    RemoveTower,
    InspectTower,
    LobbyTowerSlot,
    TowerPage,
    CardOdds,
    CloseEquipment,
    EquipmentSlot,
    PreviewRank,
    GMEquipmentRank,
    GMApplyEquipmentRank,
    SetLink,
    InspectEquipment,
    FilterEquipment,
    Equip,
    InspectSpecial, ReplayPick, ReplayDismiss, ReplayScrub, ReplayJump, ReplayHold, ReplayRestart
};
struct FZHit
{
    FVector2D Min, Max;
    EZAction Action = EZAction::None;
    int32 Index = 0;
    int32 InlineLink = INDEX_NONE;
    bool Contains(FVector2D P) const { return P.X >= Min.X && P.Y >= Min.Y && P.X < Max.X && P.Y < Max.Y; }
};

// Resolved for the current frame. Never keep pointers across hand or army updates.
struct FZUnitInspection
{
    int32 Card = INDEX_NONE;
    ZGame::EUnitForm Form = ZGame::EUnitForm::Standard;
    int32 Stars = INDEX_NONE;
    const ZGame::FSoldier* Soldier = nullptr;
    const ZGame::FHandCard* HandCard = nullptr;
};

struct FZBuildMarker
{
    int32 Cell, Type, Price;
    FVector2D Screen;
    bool Folded, Highlighted;
};

struct FZScroll
{
    FZHit Bounds;
    float Offset = 0, MaxOffset = 0, Step = 0;
    EOrientation Orientation = Orient_Vertical;
    void Move(float Delta) { Offset = FMath::Clamp(Offset + Delta, 0.f, MaxOffset); }
};

struct FZCritClip
{
    struct FFrame
    {
        FBox2d UV;
        FVector2D Pivot, Size;
        float EndMs;
    };
    TArray<FFrame> Frames;
    static const FString Directory;
    bool Load(FVector2D SheetSize);
    const FFrame* Sample(float Age) const;
    static float Pop(float Age);
};

UCLASS()
class AZBattleHUD : public AHUD
{
    GENERATED_BODY()
  public:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(Transient) TObjectPtr<AZTable> Table;
    UPROPERTY(Transient) TObjectPtr<UZLandscapeUI> Interface;
    ZGame::FBattle Game;
    TSharedPtr<ZGame::FMatchWorld> Match;
    bool Online() const { return Match && Match->Link.IsValid(); }
    bool Watching() const { return Match && Match->Playback; }
    int32 MySide() const { return Online() ? Match->Link->Side() : 0; }
    float ResultAge() const { return Clock - ResultShownAt; }
    bool PressingResult(EZAction Action) const
    {
        return Down && !Dragging && !IgnoreClick && First.Action == Action && First.Contains(Pointer);
    }
    int32 PickedToken = INDEX_NONE;
    ZGame::FTowerLoadout TowerPresets[3];
    ZGame::ECastleRace CastlePresets[3] = {ZGame::ECastleRace::Human, ZGame::ECastleRace::Human, ZGame::ECastleRace::Human};
    bool CastleMenuOpen = false;
    FZScroll CastleOptions;
    int32 TowerPage = 0;
    // Reading a form's skills must not change the pending loadout destination.
    int32 ChosenTowerSlot = INDEX_NONE, TowerForm = INDEX_NONE;
    static constexpr int32 SpecialPane = 8, TitlePane = 9;
    bool PressingTitleButton() const
    {
        return Down && !Dragging && !IgnoreClick && First.Action == EZAction::Roster && First.Contains(Pointer);
    }
    int32 SpecialFocus = 0;
    FZScroll SpecialGrid;
    bool ShowCardOdds = false;
    EZTitleArt TitleArt = EZTitleArt::Clash;
    // One batch per roster slot, then maps, loadout and shared controls.
    int32 LobbyBatches() const { return EditingDeck().Num() + 3; }
    bool LoadingLobby() const { return Pane == TitlePane && LobbyBatch < LobbyBatches(); }
    bool StartingBattle() const;
    float LobbyProgress() const { return float(LobbyBatch) / LobbyBatches(); }
    static constexpr int32 BattleLobby = 4, EquipmentPane = 7;
    static constexpr int32 DualFilter = 3, SetFilter = 4;
    int32 EquipmentRank = 1, PendingEquipmentRank = 1, SetTip = 0;
    bool AimDeathBook = false;
    int8 PassiveSlot = INDEX_NONE;
    int32 InspectedEquipmentSlot() const;
    // The catalog only previews. Only a slot click in BattleLobby opens the picker.
    int32 EquipmentFocus = 0, EquipmentFilter = 0, ChosenSlot = INDEX_NONE;
    FZScroll EquipmentGrid;
    bool RevealEquipment = false;
    ZGame::Equipment::FLoadout EquipmentSets[3];
    bool MatchesEquipment(int32 Id) const
    {
        using namespace ZGame;
        if (!Equipment::IsCard(Id)) return false;
        const auto& Card = Equipment::Cards[Id];
        if (ChosenSlot != INDEX_NONE && (!Card.Allows(ChosenSlot) || EquipmentSets[Preset].SlotOf(Id) != INDEX_NONE))
            return false;
        if (EquipmentFilter == DualFilter) return Card.Active() && Card.Passive;
        if (EquipmentFilter == SetFilter) return Game.HandConfig.EquipmentRules[Id].Set != 0;
        return !EquipmentFilter || Card.Allows(EquipmentFilter - 1);
    }
    bool DraggingHand() const
    {
        return Down && Dragging && !IgnoreClick && First.Action == EZAction::HandCard;
    }
    FBox2D HandDragBounds() const;
    int32 ActiveToken() const;
    void PortalCommand(int32 Cell);
    void PortalTarget(const FZHit& Target);
    int32 HandDropCell() const;
    bool ReplayLibrary = false, ReplayHeld = false;
    TArray<ZGame::FReplayEntry> Recordings;
    FZScroll ReplayScroll;
    TOptional<int32> ScrubTick;
    bool ReplayBusy() const { return Watching() && (ScrubTick.IsSet() || Match->Seeking()); }
    ZGame::FAIEditor AIEditor;
    const FZHit* AIDragSource() const
    {
        return Down && Dragging && !DragList && !IgnoreClick && First.Action == EZAction::EditAI ? &First : nullptr;
    }
    FZCritClip CritClip;
    TArray<FZHit> Hits;
    TArray<FZBuildMarker> BuildMarkers;
    EZGMPanel GMPanel = EZGMPanel::Closed;
    static constexpr int32 GMGoldAmount = 999;
    EZAction GMTab = EZAction::GMBase, GMTool = EZAction::None;
    int32 GMSide = 0, GMIndex = INDEX_NONE, GMLastCell = INDEX_NONE;
    FZScroll GMList;
    bool Deploying() const { return GMPanel == EZGMPanel::Deploy; }
    bool GMPausesMatch() const { return GMPanel == EZGMPanel::ConfirmReset || GMPanel == EZGMPanel::Hand; }
    int32 GMHandLevel = 1, GMHandPage = 0;
    static constexpr int32 GMHandColumns = 8, GMHandPageSize = 2 * GMHandColumns;
    TArray<ZGame::FHandCard> GMHandOptions() const;
    float GMBoardWidth() const
    {
        if (GMTab == EZAction::GMTowers) return Mobile ? 840.f : 1360.f;
        return Mobile ? 974.f : 1559.f;
    }
    FZScroll UnitDetails, Ranks[2], Abilities, Candidates, Troops, AIChain, AIGrid, AITemplates;
    int32 AbilityCard = INDEX_NONE;
    bool RevealUnlock = false;
    bool ChoosingSite = false;
    int32 TowerCell = INDEX_NONE;
    int32 SelectedSoldier = INDEX_NONE;
    ZGame::EUnitForm InspectForm = ZGame::EUnitForm::Standard;
    bool InspectingCard() const { return InBattle && Pane == 5; }
    FZUnitInspection UnitInspection() const;
    bool ReportOpen = false;
    float SpecialPoolShownAt = -1, SpecialPoolExitAt = -1;
    int32 ChestToken = INDEX_NONE, MarketMask = 0;
    int32 PairSource = INDEX_NONE, PairTarget = INDEX_NONE;
    int32 FirstChoice(int32 Token) const { return Token == PairSource ? PairTarget : INDEX_NONE; }
    FVector2D Screen, Origin, Pointer, StartPoint, Last;
    float Ratio = 1, Speed = 1, Accumulator = 0, NoticeTime = 0, Clock = 0;
    int32 MapIndex = 0, Hovered = -1, Selected = -1, Slot = 0, Inspect = 0, Wins = 0, Games = 0;
    static constexpr int32 AllCardsPane = 6, AddCardPane = 10;
    TMap<int32, FString> CandidateRaces;
    FZScroll RaceOptions;
    bool RaceMenuOpen = false;
    int32 Preset = 0, ActivePreset = 0, FilterRace = 0, FilterRank = 0, Pane = 0, Report = 0, DragCard = -1;
    // Retain the lower selection when Inspect follows a click on a deck slot.
    int32 SwapCandidate = INDEX_NONE;
    int32 Tip = 0, TipInlineLink = INDEX_NONE, PromotedCard = -1;
    TArray<int32> TipPath;
    static constexpr float PromoteDuration = 2.2f, BreakDuration = 3.35f, SwapDuration = .7f;
    static float PromotionDuration(const ZGame::FCard& C) { return C.Advanced ? BreakDuration : PromoteDuration; }
    float PromoteTime = 0, SwapTime = 0;
    int32 SwapSlot = INDEX_NONE;
    bool Comparing = false;
    FString DeckLimitText() const;
    const TArray<int32>& EditingDeck() const { return Decks[Preset]; }
    FIntPoint CandidatePageSize() const
    {
        return Mobile ? FIntPoint(4, 2) : FIntPoint(6, Pane == AllCardsPane || Pane == AddCardPane ? 3 : 2);
    }
    TArray<int32> CandidateCards() const;
    TArray<int32> ProposedDeck() const { return ProposedDeck(Slot, Inspect); }
    bool Mobile = false, InBattle = false, Paused = false;
    bool CommandMenuOpen = false;
    bool AutoPlacementView = false;
    EZAction BattlePopup = EZAction::None;
    bool Overview = false, Loaded = false, TowerNotice = false;
    FString Notice;
    UTexture2D* Image(const FString& Path, bool Grayscale = false);
    void Activate(EZAction Action, int32 Index = 0, int32 InlineLink = INDEX_NONE);
    void ClearTip();
    void Start(bool bAutoBattle = false);
    void Message(FString Value);
    UFUNCTION(Exec)
    void GMSpawnDeck();

  private:
    UPROPERTY(Transient) TMap<FString, TObjectPtr<UTexture2D>> Images;
    int32 LobbyBatch = 0;
    void PreloadLobbyBatch();
    TArray<FString> DetailBackgrounds;
    TArray<int32> Decks[3];
    friend class UZLandscapeUI;
    ZGame::FUIAudio UIAudio;
    ZGame::FBattleMusic BattleMusic;
    int32 ActivateDepth = 0;
    bool SuppressUIAudio = false;
    bool PlayUISound(ZGame::EUISound Cue);
    bool ShouldDeferBattleEntry(bool bSoundStarted) const;
    void QueueBattleEntry(const FString& ReplayPath = FString());
    void ExecutePlayStart();
    void AdvancePendingBattleEntry();
    bool IgnoreClick = false;
    void CancelPointer();
    void Pinch(FVector2D From, FVector2D To, FVector2D Other);
    void ZoomAt(int32 Steps, FVector2D Pixel);
    float PinchTarget = 0;
    bool Down = false, Dragging = false, Panning = false, Preview = false;
    float PressTime = 0;
    bool CanInspectHand() const;
    bool HoldingCard(EZAction Action) const;
    FZHit First;
    FZScroll* DragList = nullptr;
    FZScroll* ScrollAt(FVector2D Point);
    void PointerInput(bool Press, const FKey& Button = EKeys::Invalid);
    void DropHand(int32 Token, const FZHit& Target);
    void Wheel(float Direction);
    bool Save();
    FVector2D SavedPan = FVector2D::ZeroVector, BuildPan = FVector2D::ZeroVector;
    float SavedZoom = 1;
    bool SavedOverview = false;
    bool WantsPlacementView() const;
    void UpdatePlacementView(bool Enabled, float Dt);
    void BeginConstruction();
    void CloseConstruction(bool Immediate = false);
    void UpdateConstruction(float Dt);
    void Purchase(int32 Cell, int32 Tower = 0);
    void SendOrder(ZGame::FMatchInput Input);
    void OrderResult(const ZGame::FMatchCommand& Order, const FString& Result);
    void ShowBattle();
    void LeaveMatch();
    void StartReplay(const FString& Path = ZGame::FMatchTape::LastPath());
    void SeekReplay(int32 Tick);
    void ReplayRate();
    void ObserveMatch(float Seconds);
    void OpenMatchClock();
    TSharedPtr<ZGame::FBattle> LobbyState;
    int32 LobbyMap = INDEX_NONE;
    float ResultShownAt = -1;
    bool CanPickSite() const;
    bool HasMarker(int32 Cell) const;
    int32 MinTowerPrice = MAX_int32;
    int32 MarkerPrice(int32 Marker) const { return Marker == 1 ? MinTowerPrice : Game.Prices[Marker]; }
    bool CanAffordAnotherBuild() const;
    void ResetAllStars();
    void HandleGM(EZAction Action, int32 Index);
    void PlaceGM(int32 Cell);
    void Restore();
    void RestoreAI();
    TSharedPtr<class SEditableTextBox> AINameInput;
    TSharedPtr<SWidget> AINameOverlay;
    void CloseAINameInput();
    void EditAI(ZGame::EAIEdit Op, int32 Index);
    bool SaveAI(ZGame::FAILibrary&& Copy);
    FString EncodeProfile() const;
    void DecodeProfile(const FString& Text);
    void CompareCard(int32 To, int32 Card);
    TArray<int32> ProposedDeck(int32 To, int32 Card) const;
    void ApplySwap(int32 To, int32 Card);
    void ApplyDeck(TArray<int32> Proposed, int32 ChangedSlot, bool Removed = false);
    void FocusEquipment(int32 Id);
    bool SelectFirstEquipment();
    void ResetSelection(int32 NewPane = 0);
    void ResetCandidates();
    void RefreshSoldierSelection();
    void HandleInput(float Dt);
#if WITH_DEV_AUTOMATION_TESTS
    int32 TestStep = -1;
    FVector2D TestPlacementPan = FVector2D::ZeroVector;
    int32 GMCheckTick = 0;
    FString GMCheckProfile;
    bool CapturedPromotion = false;
    int32 BuildCaptureFrame = 0;
    void CheckControls();
    // Capture scripts sample a 30 FPS movie independently of the simulation step.
    void SamplePreview(int32 Frame, int32 OpeningTick = 1);
    void CheckFireballFX();
    void CheckMageFX();
    void CheckCombatFX();
    void CheckTowerFX();
    void CheckBlizzardFX();
    void CheckMonkFX();
    void CheckAngelFX();
    void CheckOniFX();
    void CheckIceFX();
    void CheckTerrainFX();
    void CheckInfectionFX();
    void CheckVampireFX();
    void CheckDeathKnightFX();
    void CheckNecromancerFX();
    void CheckGhostFX();
    void CheckGhostTamerFX();
    void CheckReapedSoul();
    void CheckGargoyleFX();
#endif
    void Configure();
    void FrameTable();
    FZHit HitAt(FVector2D P) const;
};
