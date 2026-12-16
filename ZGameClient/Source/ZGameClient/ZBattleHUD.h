#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ZMatchWorld.h"
#include "ZAIEditor.h"
#include "ZBattleHUD.generated.h"

class AZTable;
class UZLandscapeUI;

enum class EZGMPanel : uint8
{
    Closed,
    Menu,
    Deploy,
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
    GMSide,
    GMCard,
    GMMine,
    GMTower,
    GMUpgrade,
    GMPlace,
    Play,
    Replay,
    Home,
    Slot,
    Troop,
    Choose,
    Roster,
    Race,
    Rank,
    More,
    Promote,
    Preset,
    SetActive,
    Tip,
    TipLink,
    TipBack,
    ConfirmSwap,
    CancelSwap,
    SelectMap,
    TowerList,
    Bonds,
    Detail,
    Pause,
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
    Cast,
    Follow,
    Close,
    Dismiss,
    ZoomIn,
    ZoomOut,
    ViewMode,
    ToggleCardForm,
    EditAI,
    BattleDeck
};
struct FZHit
{
    FVector2D Min, Max;
    EZAction Action = EZAction::None;
    int32 Index = 0;
    int32 InlineLink = INDEX_NONE;
    bool Contains(FVector2D P) const { return P.X >= Min.X && P.Y >= Min.Y && P.X < Max.X && P.Y < Max.Y; }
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
    bool HasReplay = false;
    ZGame::FAIEditor AIEditor;
    const FZHit* AIDragSource() const
    {
        return Down && Dragging && !DragList && !IgnoreClick && First.Action == EZAction::EditAI ? &First : nullptr;
    }
    FZCritClip CritClip;
    TArray<FZHit> Hits;
    TArray<FZBuildMarker> BuildMarkers;
    EZGMPanel GMPanel = EZGMPanel::Closed;
    EZAction GMTab = EZAction::GMBase, GMTool = EZAction::None;
    int32 GMSide = 0, GMIndex = INDEX_NONE, GMLastCell = INDEX_NONE;
    FZScroll GMList;
    bool Deploying() const { return GMPanel == EZGMPanel::Deploy; }
    float GMBoardWidth() const { return Mobile ? 974.f : 1559.f; }
    FZScroll UnitDetails, Ranks[2], Abilities, Candidates, Troops, AIChain, AIGrid, AITemplates;
    int32 AbilityCard = INDEX_NONE;
    bool RevealUnlock = false;
    bool ChoosingSite = false;
    int32 TowerCell = INDEX_NONE;
    int32 SelectedSoldier = INDEX_NONE;
    ZGame::EUnitForm InspectForm = ZGame::EUnitForm::Standard;
    bool InspectingCard() const { return InBattle && Pane == 5; }
    bool ReportOpen = false;
    FVector2D Screen, Origin, Pointer, StartPoint, Last;
    float Ratio = 1, Speed = 1, Accumulator = 0, NoticeTime = 0, Clock = 0;
    int32 MapIndex = 0, Hovered = -1, Selected = -1, Slot = 0, Inspect = 0, Wins = 0, Games = 0;
    static constexpr int32 AllCardsPane = 6;
    static constexpr int32 MobileCardColumns = 4;
    int32 Preset = 0, ActivePreset = 0, FilterRace = 0, FilterRank = 0, Pane = 0, Report = 0, DragCard = -1;
    int32 Tip = 0, TipInlineLink = INDEX_NONE, PromotedCard = -1;
    TArray<int32> TipPath;
    static constexpr float PromoteDuration = 2.2f, BreakDuration = 3.35f, SwapDuration = .7f;
    static float PromotionDuration(const ZGame::FCard& C) { return C.Advanced ? BreakDuration : PromoteDuration; }
    float PromoteTime = 0, SwapTime = 0;
    int32 SwapSlot = INDEX_NONE;
    bool Comparing = false;
    static FString LegendaryLimitText();
    const TArray<int32>& EditingDeck() const { return Decks[Preset]; }
    TArray<int32> CandidateCards() const;
    TArray<int32> ProposedDeck() const { return ProposedDeck(Slot, Inspect); }
    bool Mobile = false, InBattle = false, Paused = false;
    EZAction BattlePopup = EZAction::None;
    bool Overview = false, Loaded = false;
    FString Notice;
    UTexture2D* Image(const FString& Path, bool Grayscale = false);
    void Activate(EZAction Action, int32 Index = 0, int32 InlineLink = INDEX_NONE);
    void ClearTip();
    void Start(bool bAutoBattle = false);
    void Message(FString Value);

  private:
    UPROPERTY(Transient) TMap<FString, TObjectPtr<UTexture2D>> Images;
    TArray<FString> DetailBackgrounds;
    TArray<int32> Decks[3];
    friend class UZLandscapeUI;
    bool IgnoreClick = false;
    void CancelPointer();
    void Pinch(FVector2D From, FVector2D To, FVector2D Other);
    void ZoomAt(int32 Steps, FVector2D Pixel);
    float PinchTarget = 0;
    bool Down = false, Dragging = false, Panning = false, Preview = false;
    float PressTime = 0;
    FZHit First;
    FZScroll* DragList = nullptr;
    FZScroll* ScrollAt(FVector2D Point);
    void PointerInput(bool Press, bool RightMouse);
    void Wheel(float Direction);
    bool Save();
    FVector2D SavedPan = FVector2D::ZeroVector, BuildPan = FVector2D::ZeroVector;
    float SavedZoom = 1;
    bool SavedOverview = false;
    void BeginConstruction();
    void CloseConstruction(bool Immediate = false);
    void UpdateConstruction(float Dt);
    void Purchase(int32 Cell, int32 Tower = 0);
    void SendOrder(ZGame::FMatchInput Input);
    void OrderResult(const ZGame::FMatchCommand& Order, const FString& Result);
    void ShowBattle();
    void LeaveMatch();
    void StartReplay();
    void ObserveMatch(float Seconds);
    void OpenMatchClock();
    TSharedPtr<ZGame::FBattle> LobbyState;
    int32 LobbyMap = INDEX_NONE;
    bool Finished = false;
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
    FString EncodeProfile() const;
    void DecodeProfile(const FString& Text);
    void CompareCard(int32 To, int32 Card);
    TArray<int32> ProposedDeck(int32 To, int32 Card) const;
    void ApplySwap(int32 To, int32 Card);
    void ResetSelection(int32 NewPane = 0);
    void ResetCandidates();
    void RefreshSoldierSelection();
    void HandleInput(float Dt);
#if WITH_DEV_AUTOMATION_TESTS
    int32 TestStep = -1;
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
    void CheckBlizzardFX();
    void CheckMonkFX();
    void CheckAngelFX();
    void CheckIceFX();
    void CheckTerrainFX();
    void CheckInfectionFX();
    void CheckVampireFX();
    void CheckGhostFX();
    void CheckGargoyleFX();
#endif
    void Configure();
    void FrameTable();
    FZHit HitAt(FVector2D P) const;
};
