#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZBattle.h"
#include "ZMarch.h"
#include "ZUnitAudio.h"
#include "ZTable.generated.h"

class UProceduralMeshComponent;
class UDirectionalLightComponent;
class UPointLightComponent;
namespace ZGame { struct FSurface; }

// Keep UVs by value across army compaction and GM atlas loads. The picking masks stay in Art.
struct FAtlasRect
{
    int32 Page = 0;
    FVector2D Pixel, Size, Texel;
    FVector2D UV(FVector2D Local) const { return (Pixel + Size * Local) * Texel; }
    FAtlasRect Part(double X, double Y, double W, double H) const
    {
        return {Page, Pixel + FVector2D(X, Y), {W, H}, Texel};
    }
};
struct FArtRegion : FAtlasRect
{
    TBitArray<> Opaque;
    float Density = 1;
    TOptional<FVector2D> Offset;
    float BuildingBodyFraction = 1;
    TArray<FIntPoint> WallEdges; // First and last solid pixel on each row of an abbey facade.
    float EffectScale = 1.f;
};
struct FUnitPicture
{
    FAtlasRect Frame;
    FVector Foot;
    FVector2D Offset; // Centre of the actual cropped sprite, relative to Foot.
    double Floor;
    float BodyHeight, Size, PixelScale;
    bool Mirrored;
    int32 LastTick;
    bool Frozen = false;
    int32 RetainTick = INDEX_NONE; // Keep the pose for a grave or soul without marking the soldier as present.
    int32 DissolveAtMs = INDEX_NONE; // Timed removal has no death event. Retain only its last pose.
    bool NeutralDissolve = false;
    TSharedPtr<const ZGame::FMarchPose> FinalStride; // Only while waiting for a lethal impact.
};
struct FIceShatter
{
    FVector Foot;
    double Floor;
    float Lift, Size;
    int32 StartMs;
    static constexpr int32 DurationMs = 420;
};
// World-space corners of the blue face, saved when the ice terrain is built.
struct FIceFacet
{
    FVector Root, Edge, Ridge, Shoulder, Tip;
};
struct FBoardLabel
{
    FVector Foot, Head;
    int32 Id;
    float PendingDamage = 0;
};
struct FBuildingLabel : FBoardLabel
{
    // Keep status bars at full height while shots follow the exposed masonry.
    float BuiltFraction = 1;
    FVector HitPoint() const { return FMath::Lerp(Foot, Head, .49 * BuiltFraction); }
};
struct FUnitLabel : FBoardLabel
{
    const FArtRegion* Sprite;
    float Scale;
    bool Mirrored;
    FVector StatusHead; // Bars and icons. Head remains the exact sprite picking anchor.
    FVector2f ShadowSize;
};

enum class ECellCue : uint8 { Target, Build, Highlight, Capture };
struct FCellOutline
{
    int32 Cell;
    FLinearColor Color;
    float WidthPixels;
    double Radius = .975;
    ECellCue Cue = ECellCue::Target;
};

// Cocos BuildingVisual.buildingUpgradeImpact. Opacities are normalized for mesh vertex colors.
struct FBuildingImpact
{
    static constexpr float Duration = .82f;
    float Pulse = 1, Hit = 0, Surface = 0, Lift = 0, Column = 0;
    float SealScale = 0, MainScale = 0, MainAlpha = 0, EchoScale = 0, EchoAlpha = 0;
    static FBuildingImpact Sample(float Age);
};

struct FCaptureMark
{
    FLinearColor Tint, Edge, Glint;
    float FillScale, Flash;
};

struct FTileVisual
{
    int32 Side = INDEX_NONE;
    int32 TerrainId = INDEX_NONE;
    double CapturedAt = -1.;
    ZGame::ESite Site = ZGame::ESite::Empty;
    int32 Level = 0;
    double UpgradedAt = -1.;
    FAtlasRect Facade{};
    float CanvasRatio = 0;
    bool Mirror = false;
    ZGame::ESite FacadeSite = ZGame::ESite::Empty; // The tile may already be empty during collapse.
    double FellAt = -1.;

    float CollapseAge(const ZGame::FTile& Tile, double Clock)
    {
        // Lethal damage can precede cleanup. A timed camp collapses without leaving a ruin.
        if (Tile.HP > 0 || (Tile.Site == ZGame::ESite::Empty && !Tile.Ruin && !Tile.CampExpired))
        {
            FellAt = -1.;
            CanvasRatio = 0;
            return -1.f;
        }
        if (!CanvasRatio)
            return -1.f;
        if (FellAt < 0.)
            FellAt = Clock;
        const float Age = Clock - FellAt;
        if (Age >= 0 && Age < 1.15f)
            return Age;
        CanvasRatio = 0;
        return -1.f;
    }
    static constexpr float MineUpgradeDuration = 1.05f;

    bool Update(int32 NewSide, double Now)
    {
        if (Side == NewSide)
            return false;
        // Initial coloring and neutral terrain are not captures.
        CapturedAt = Side >= 0 && NewSide >= 0 ? Now : -1.;
        Side = NewSide;
        Site = ZGame::ESite::Empty;
        Level = 0;
        UpgradedAt = -1.;
        return true;
    }
    float CaptureOpacity(double Now) const
    {
        constexpr double Duration = .3;
        if (CapturedAt < 0. || Now >= CapturedAt + Duration)
            return 0.f;
        return 1. - (Now - CapturedAt) / Duration;
    }
    TOptional<FCaptureMark> CaptureMark(double Now, bool Sand, int32 InitialSide) const;

    static float BuildingOpacity(const ZGame::FTile& Tile, TConstArrayView<ZGame::FSoldier> Army, float BuildPhase)
    {
        // Recruits are drawn in front of their own doorway. Only other live
        // occupants need a transparent facade.
        const bool Occupied = Tile.Occupants.ContainsByPredicate([Army](int32 I)
            { return Army[I].HP > 0 && !Army[I].OnTower() && !Army[I].LeavingCamp; });
        return (Occupied ? 135.f / 255.f : 1.f) * FMath::Min(1.f, BuildPhase / .35f);
    }

    // Only live transitions count. A paused GM upgrade still plays, while ore follows battle time.
    float UpgradeAge(const ZGame::FTile& Tile, double Now, float BattleTime)
    {
        using ZGame::ESite;
        const ESite Current = Tile.HP > 0 ? Tile.Site : ESite::Empty;
        const bool Mine = Current == ESite::Mine;
        const double Clock = Mine ? BattleTime : Now;
        if (Current != Site || Tile.Level != Level)
        {
            const bool Upgradable = Mine || Current == ESite::Tower || Current == ESite::Camp;
            UpgradedAt = Upgradable && Current == Site && Tile.Level > Level ? Clock : -1.;
            Site = Current;
            Level = Tile.Level;
        }
        if (UpgradedAt < 0.)
            return -1.f;
        const float Age = Clock - UpgradedAt;
        if (Age >= 0.f && Age < (Mine ? MineUpgradeDuration : FBuildingImpact::Duration))
            return Age;
        UpgradedAt = -1.;
        return -1.f;
    }
};

UCLASS()
class AZTable : public AActor
{
    GENERATED_BODY()
  public:
    AZTable();
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    bool Setup(const ZGame::FBattle& Game, bool Compact);
    void Frame(const ZGame::FBattle& Game, float Fraction, int32 Selected, TConstArrayView<FCellOutline> CellOutlines,
               float AudioRate, FVector2D FieldY, int32 SelectedSerial);
    ZGame::FUnitAudio UnitAudio;
    ZGame::FMarch March;
    void ResetReplayView(const ZGame::FBattle& Game);
    void AdvanceMarch(const ZGame::FBattle& Game);
    void Layout(FVector2D Screen, FVector2D Center, FVector2D Area, float PixelsPerUnit, bool Overview);
    FVector2D ProjectAt(FVector World) const;
    int32 Pick(FVector2D Screen) const;
    int32 PickUnit(FVector2D Screen, float Padding) const;
    void Move(FVector2D Shift);
    void Focus(FVector2D CellWorld);
    void ResetView(bool Overview = false);
    FVector2D Pan = FVector2D::ZeroVector;
    FVector2D GroundAt(FVector2D Pixel) const;
    int32 UnitPercent = 100;
    // Player zoom is stored in exact tenths. Offline art checks can set a custom lens directly.
    static constexpr int32 MinZoomStep = 5, DefaultZoomStep = 10, MaxZoomStep = 12;
    int32 ZoomStep() const { return FMath::RoundToInt(Zoom * 10.f); }
    float Zoom = DefaultZoomStep / 10.f;
    FVector2D MaxPan = FVector2D::ZeroVector;
    TArray<FVector> Centers;
    TArray<FBuildingLabel> Buildings;
    TArray<FUnitLabel> Units;
#if WITH_DEV_AUTOMATION_TESTS
    const FArtRegion* BattleFrame(const FString& Key) const { return Art.Find(Key); }
#endif
    FVector ImpactPoint(const ZGame::FImpact& Event) const;
    bool LifeLinkPoint(int32 Serial, int32 Tick, FVector& Out) const;
    float ScaleAt(FVector World) const;
    // Distance from the board centre to the farthest visible edge over all horizontal pans.
    double ViewReach(double Depth, bool Left) const
    {
        return MaxPan.X + (Left ? Origin.X : ScreenSize.X - Origin.X) * Depth / Focal;
    }
    FVector2D Span() const
    {
        if (SquareGrid) return bLegacy ? FVector2D(Rows*112,Cols*112) : FVector2D(Cols*112,Rows*112);
        return bLegacy ? FVector2D((Rows + .33) * 98, (Cols + .5) * 112)
                       : FVector2D((Cols + .5) * 112, (Rows + .33) * 98);
    }
    FVector Corner(int32 Index) const;
    bool SquareGrid = false;
    int32 SideCount() const { return SquareGrid ? 4 : 6; }
    bool bLegacy = false, Scenic = false, bTopDown = false;
    // Temporary placement views leave the player's V toggle alone.
    bool bPlacementView = false;
    float PlacementBlend = 0, BuildBlend = 0;
    float PlacementAmount() const { return FMath::SmoothStep(0.f, 1.f, PlacementBlend); }
    float BuildAmount() const { return FMath::SmoothStep(0.f, 1.f, BuildBlend); }
    float TopDownAmount() const { return bTopDown ? 1.f : FMath::Max(PlacementAmount(), BuildAmount()); }
    float StepX() const { return 112; }
    float StepY() const { return SquareGrid ? 112 : 98; }

  private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Terrain;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Figures;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Effects;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> DomainFloor;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Skyline;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Parapet;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Courtyard;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Paint;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> UnitCore;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> UnitEdge;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Reflection;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Rim;
    UPROPERTY() TObjectPtr<UMaterialInterface> Solid;
    UPROPERTY() TObjectPtr<UMaterialInterface> Glow;
    UPROPERTY() TObjectPtr<UMaterialInterface> Shade;
    UPROPERTY() TObjectPtr<UMaterialInterface> GateMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DomainMaterial;
    TMap<FString, FArtRegion> Art;
    TMap<int32, FUnitPicture> Pictures;
    TArray<FIceShatter> IceShatters;
    TMap<FString, ZGame::FRunHeights> RunHeights;
    bool Mobile = false;
    // iOS and its Mac mobile preview keep mobile lighting but use desktop particle counts.
    bool UseReducedEffects() const { return Mobile && !PLATFORM_IOS && !PLATFORM_MAC; }
    float BattleBloom() const { return UseReducedEffects() ? 0.f : .68f; }
    FRotator Tilt = FRotator::ZeroRotator;
    FVector Look = FVector::ForwardVector, Up = FVector::UpVector;
    float Focal = 3200, Range = 4600, FieldOfView = 32;
    int32 Cols = 0, Rows = 0;
    FVector2D ScreenSize = {1920, 1080}, Origin = {780, 440};
    FVector Aim = FVector::ZeroVector;
    TArray<FTileVisual> TileVisuals;
    bool bGroundDirty = true;
    TArray<FVector> Braziers;
    bool bSunkenPass = false;
    bool LoadCourtyard(bool Desert);
    void BuildSunkenPass(UMaterialInterface* Sand, UMaterialInterface* Vista,
                         UMaterialInterface* Ruins, UMaterialInterface* Relics);
    void FrameSunkenPass(FVector2D Area);
    void FrameBackdrop(FVector2D Area);
    void DrawBraziers(ZGame::FSurface& Light, float Time) const;
    void DrawIceGlints(ZGame::FSurface& Light, float Time) const;
    void DrawBuildingLight(ZGame::FSurface& Light, FVector Foot, float Height, float Time, float Alpha) const;
    void Landscape(const ZGame::FBattle& Game);
    void UpdateTerrainCenters(const ZGame::FBattle& Game);
    void UpdateTerrainBlend(const ZGame::FBattle& Game);
    TOptional<bool> GMArtReady;
    bool LoadArt(const ZGame::FBattle& Game, bool GMOnly = false);
    void LoadAdvancedArt(const ZGame::FBattle& Game);
    void Ground(const ZGame::FBattle& Game, double Now, float BattleTime);
    void DrawCellOutline(ZGame::FSurface& Layer, const FCellOutline& Outline) const;
    void DrawCaptureMark(ZGame::FSurface& Layer, ZGame::FSurface& Sparks, int32 Cell, const FCaptureMark& Mark) const;
    TArray<FIceFacet> IceFacets;
};
