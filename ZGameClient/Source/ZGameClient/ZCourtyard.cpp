#include "ZCourtyard.h"
#include "ZBoardSurface.h"
#include "ZSunkenPass.h"
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "ZBoardTexture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/AutomationTest.h"

using namespace ZGame;

FString ZGame::AbbeyCamp(int32 CardId, int32 Level)
{
    switch (CardId)
    {
    case 1001:
    case 1002: return Level >= 2 ? HeavyBarracks : Barracks;
    case 1003: return AbbeyAsset(Level >= 2 ? TEXT("archery_lv2") : TEXT("archery"));
    case 1004: return AbbeyAsset(Level >= 2 ? TEXT("sanctum_lv2") : TEXT("sanctum"));
    case 1005: return AbbeyAsset(Level >= 2 ? TEXT("foundry_lv2") : TEXT("foundry"));
    case 1006: return AbbeyAsset(Level >= 2 ? TEXT("stables_lv2") : TEXT("stables"));
    case 1007: return AbbeyAsset(Level >= 2 ? TEXT("spire_lv2") : TEXT("spire"));
    case 1008: return AbbeyAsset(Level >= 2 ? TEXT("cathedral_lv2") : TEXT("cathedral"));
    case 2001: return AbbeyAsset(Level >= 2 ? TEXT("crypt_lv2") : TEXT("crypt"));
    case 2002: return AbbeyAsset(Level >= 2 ? TEXT("ossuary_lv2") : TEXT("ossuary"));
    case 2003: return AbbeyAsset(Level >= 2 ? TEXT("belfry_ghost_graveyard_lv2") : TEXT("belfry_ghost_graveyard"));
    case 2004: return AbbeyAsset(Level >= 2 ? TEXT("roost_lv2") : TEXT("roost"));
    case 2005: return AbbeyAsset(Level >= 2 ? TEXT("blood_manor_lv2") : TEXT("blood_manor"));
    case 2006: return AbbeyAsset(Level >= 2 ? TEXT("necromancer_lv2") : TEXT("necromancer"));
    case 2007: return AbbeyAsset(Level >= 2 ? TEXT("nighthall_lv2") : TEXT("nighthall"));
    case 2010: return AbbeyAsset(Level >= 2 ? TEXT("pagoda_lv2") : TEXT("pagoda"));
    case 2011: return AbbeyAsset(TEXT("grim_reaper"));
    case 2012: return AbbeyAsset(TEXT("scales_arbiter"));
    case 2013: return AbbeyAsset(Level >= 2 ? TEXT("ghost_tamer_lv2") : TEXT("ghost_tamer"));
    case 2014: return AbbeyAsset(Level >= 2 ? TEXT("ghost_captain_lv2") : TEXT("ghost_captain"));
    default: return Barracks;
    }
}

FString ZGame::AbbeyTower(const FRow& Tower)
{
    const int32 Kind = Tower->GetIntegerField(TEXT("kind"));
    // Each authored level, including the two forks, has its own registered sprite.
    // Known routes are drawn every frame. Only check the disk for additional custom towers.
    if (Kind >= 1 && Kind <= 6)
        return AbbeyAsset(*FPaths::GetCleanFilename(Tower->GetStringField(TEXT("sprite"))));
    if (Kind > 6)
    {
        // New families may have individual visuals or share the level-one building.
        const auto Sprite = FPaths::GetCleanFilename(Tower->GetStringField(TEXT("sprite")));
        for (const auto& Name : {Sprite, FString::Printf(TEXT("tower_%d10"), Kind)})
        {
            const auto Path = AbbeyAsset(*Name);
            if (!Name.IsEmpty() && FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("B") / (Path + TEXT(".png"))))
                return Path;
        }
        return AbbeyAsset(TEXT("watch"));
    }
    return AbbeyAsset(TEXT("watch"));
}

FString ZGame::AbbeySite(const FBattle& Game, const FTile& Tile)
{
    switch (Tile.Site)
    {
    case ESite::Castle:
    {
        // Players can select either race in hand battles, including a red human keep.
        const bool Undead = Game.HandMode ? Game.CastleRaces[Tile.Side] == ECastleRace::Undead : Tile.Side != 0;
        return AbbeyAsset(Undead ? TEXT("citadel") : TEXT("keep"));
    }
    case ESite::Camp: return AbbeyCamp(Game.Cards[Tile.Card].Id, Tile.Level);
    case ESite::Tower:
        if (Tile.Ship()) return Game.Gunship(Tile) ? DreadnoughtArt : GhostShipArt;
        return Tile.Garrisoned() ? FString(GuardTowerArt) : AbbeyTower(Game.Towers[Tile.Tower]);
    case ESite::Mine: return AbbeyAsset(Tile.Level >= 2 ? TEXT("mine_lv2") : TEXT("mine"));
    default: return AbbeyAsset(TEXT("mine"));
    }
}

float ZGame::AbbeyBodyFraction(const FColor* Pixels, int32 Width, int32 Height)
{
    // Measure once while the PNG is decoded. Use the same alpha cutoff as the picking masks.
    int32 Left = Width, Right = -1;
    for (int32 Y = 0; Y < Height; ++Y)
    {
        const FColor* Row = Pixels + Y * Width;
        for (int32 X = 0; X < Width; ++X)
            if (Row[X].A >= 64)
            {
                Left = FMath::Min(Left, X);
                Right = FMath::Max(Right, X);
            }
    }
    return Right >= Left ? float(Right - Left + 1) / Width : 1.f;
}

float ZGame::AbbeyRestFraction(ESite Site)
{
    switch (Site)
    {
    case ESite::Castle: return .94f;
    case ESite::Mine: return .81f;
    case ESite::Tower: return .72f;
    default: return .90f;
    }
}

FAbbeyLayout ZGame::AbbeyLayout(const FTile& Tile, float ColumnStep, float BodyFraction, float Pulse, bool Portal)
{
    // Ease the overshoot and keep even simultaneous build/upgrade peaks inside the cell.
    const float Rest = Portal ? .90f : AbbeyRestFraction(Tile.Site);
    const float Scale = Pulse > 1 ? 1 + (Pulse - 1) * .4f : Pulse;
    const float Width = ColumnStep * FMath::Min(.95f, Rest * Scale);
    // Limit narrow towers to 1.25 columns of canvas at rest.
    return {Width, Width / FMath::Max(.72f, BodyFraction)};
}

namespace
{
enum EStone { Paving, Marsh, Water, Lava, Ice, Distance, Pier, Brazier, Rubble, MaterialCount };

// The shared floor shader is a separate slot so its mask never maps onto the parapet.
constexpr int32 BlendedFloor = MaterialCount;
constexpr double PavingRepeat = 574.;
const FVector YAxis(0, 1, 0), ZAxis(0, 0, 1);
const FAtlasRect Whole{0, {0, 0}, {1024, 1024}, {1./1024, 1./1024}};

constexpr double LowestWater = -10.;
constexpr double StoneFloorZ = -5.;
const FLinearColor StoneMargin(.17f, .19f, .24f);

FSurface WaterSurface(const AZTable& Table, const FBattle& Game)
{
    FVector Corners[6];
    for (int32 K = 0; K < 6; ++K)
        Corners[K] = Table.Corner(K);
    FSurface Pool;
    BuildWater(Game, Table.Centers, Corners, Pool);
    return Pool;
}

int32 SurfaceOf(int32 Terrain)
{
    return Terrain >= 101 && Terrain <= 104 ? Terrain - 100 : Paving;
}

FLinearColor StoneLight(FVector Point, FVector2D Span, int32 Owner, bool Mobile)
{
    const double U = Point.Y / Span.X, V = Point.X / Span.Y;
    const double Focus = FMath::Clamp(1. - 3.5 * U * U - 3.2 * (V - .035) * (V - .035), 0., 1.);
    const double Light = (.23 + .44 * Focus + .052 * FMath::Sin(Point.Y * .015 - Point.X * .007)) * (Mobile ? 1.31 : 1.);
    const FLinearColor Tint = Owner ? FLinearColor(.98, .72, .68) : FLinearColor(.7, .87, 1);
    return Tint * float(Light);
}

// The floor texture uses world UVs. The stonework stays in place during captures.
FVector2D StoneUV(FVector P, int32 Kind)
{
    const double Period = Kind == Paving ? PavingRepeat : Kind == Lava ? 216. : 282.;
    return FVector2D(P.Y, -P.X) / Period + FVector2D(.41, .54);
}

// The two visible facets share a shoulder with the glint animation. A narrow
// dark rim follows the actual silhouette at both camera pitches.
FIceFacet IceShard(FSurface& Mesh, FVector Foot, FVector Rise, double Radius, const FRandomStream& Shape)
{
    const FVector Width = YAxis * Radius, Depth = FVector::ForwardVector * (.68 * Radius);
    const FVector Ridge = Width * Shape.FRandRange(-.28, .14) - Depth;
    const FVector Tip = Foot + Rise;
    const FVector Left = Foot - Width * .78, Right = Foot + Width * .78;
    const FVector Root = Foot + Ridge, Rear = Foot + Depth;
    const FVector L = Foot + Rise * .60 - Width;
    const FVector F = Foot + Rise * .42 + Ridge;
    const FVector R = Foot + Rise * .64 + Width;
    const FVector B = Foot + Rise * .64 + Depth;
    const FLinearColor Ink(.012, .065, .16), Shade(.043, .28, .59),
                       Blue(.045, .52, .87), Clear(.25, .8, 1.), Frost(.86, .99, 1.);
    auto Flat = [&](FVector A, FVector Mid, FVector End, FLinearColor Color)
    {
        const int32 Start = Mesh.Add(A, Color);
        Mesh.Add(Mid, Color);
        Mesh.Add(End, Color);
        Mesh.Face(Start, Start + 1, Start + 2);
    };
    // Inset the colour inside the side edges, avoiding a coplanar outline overlay.
    const FVector LL = FMath::Lerp(L, F, .14), RR = FMath::Lerp(R, F, .14);
    const FVector LowL = FMath::Lerp(Left, Root, .14), LowR = FMath::Lerp(Right, Root, .14);
    const FVector Crown = FMath::Lerp(Tip, F, .13);
    Mesh.Quad(Left, L, LL, LowL, Ink, Ink);
    Mesh.Quad(Right, R, RR, LowR, Ink, Ink);
    Mesh.Quad(L, Tip, Crown, LL, Ink, Ink);
    Mesh.Quad(R, Tip, Crown, RR, Ink, Ink);
    Flat(LL, F, Crown, Frost);
    Flat(F, RR, Crown, Clear);
    Flat(R, B, Tip, Blue);
    Flat(B, L, Tip, Shade);
    Mesh.Quad(Right, R, B, Rear, Shade, Shade);
    Mesh.Quad(Rear, B, L, Left, Blue, Blue);

    // White cut and ridge are geometry so the ice reads without particles.
    const FVector Edge = FMath::Lerp(Root, LowL, .11);
    const FVector Bevel = FMath::Lerp(F, LL, .11);
    const FVector From = FMath::Lerp(LowL, LL, .45), To = FMath::Lerp(Edge, Bevel, .88);
    const FVector Lower = FMath::Lerp(LowL, LL, .29), End = FMath::Lerp(Edge, Bevel, .68);
    Mesh.Quad(LL, Bevel, To, From, Clear, Clear);
    Mesh.Quad(From, To, End, Lower, Frost, Frost);
    Mesh.Quad(Lower, End, Edge, LowL, Clear, Clear);
    Mesh.Quad(Edge, Bevel, F, Root, Frost, Frost);
    Mesh.Quad(Root, F, RR, LowR, Blue, Blue);
    return {Root, LowR, F, RR, Crown};
}

FIceFacet AddIceCluster(FSurface& Mesh, FSurface& Sheet, FLinearColor Tint, FVector Center,
                        double Side, bool Tall, const FRandomStream& Shape)
{
    const FVector Out = YAxis * Side, Back = FVector::ForwardVector;
    const double Offset = Shape.FRandRange(29, 34);
    const FVector Base = Center + Out * Offset + Back * Shape.FRandRange(-16, 16);
    const double H = Tall ? Shape.FRandRange(31, 37) : Shape.FRandRange(15, 21);
    const double Radius = Tall ? Shape.FRandRange(9.5, 11.) : Shape.FRandRange(6., 7.);

    // Darken the actual ice texture beneath the shards, with matching UVs at the rim.
    const int32 First = Sheet.P.Num();
    Sheet.Disc(Base + ZAxis * .25, Back * (Radius + 9), YAxis * (Radius + 13),
               FLinearColor(.02, .06, .12), Tint, 10);
    for (int32 I = First; I < Sheet.P.Num(); ++I)
        Sheet.UV[I] = StoneUV(Sheet.P[I], Ice);

    const double Lean = Shape.FRandRange(.07, .26);
    const auto Face = IceShard(Mesh, Base, ZAxis * H + Out * (H * Lean) + Back * Shape.FRandRange(-4, 5), Radius, Shape);
    if (Tall)
    {
        const FVector Foot = Base + Out * (Radius * .87) - Back * 4;
        const double Height = H * Shape.FRandRange(.43, .58);
        IceShard(Mesh, Foot, ZAxis * Height + Out * 5, Radius * .61, Shape);
    }

    // Flat broken flakes sit half buried along the front of the outcrop.
    const FLinearColor Lip(.57, .87, 1), Cut(.10, .32, .52);
    for (int32 I = 0; I < 3; ++I)
    {
        const double Angle = I * .93 - .93 + Shape.FRandRange(-.18, .18);
        const auto Dir = Out * FMath::Sin(Angle) - Back * FMath::Cos(Angle);
        const auto P = Base + Dir * (Radius + Shape.FRandRange(-1, 5));
        const auto W = Dir.Cross(ZAxis) * Shape.FRandRange(1.7, 4.4);
        const auto Edge = P + Dir * Shape.FRandRange(2, 5) + ZAxis * .4;
        const auto Peak = P + ZAxis * Shape.FRandRange(1.4, 4.7);
        Mesh.Quad(Peak, P + W, Edge, P - W, Lip, Cut);
        Mesh.Quad(Peak, P - W, P - Dir * 4, P + W, Lip, Cut);
    }
    return Face;
}

#include "ZTerrainBlend.inl"

struct FGroundMesh
{
    FSurface Layers[Ice + 1], Details;
    TArray<FIceFacet> IceFacets;

    void Build(const FBattle& G, TConstArrayView<FVector> Centers, TConstArrayView<FVector> Corners,
               FVector2D Extent, bool Mobile, bool Blend = false);
};

void FGroundMesh::Build(const FBattle& G, TConstArrayView<FVector> Centers, TConstArrayView<FVector> Corners,
                        FVector2D Extent, bool Mobile, bool Blend)
{
    const bool Desert = G.MapId == SunkenPassId;
    const auto Margin = Desert ? SunkenPass::SandMargin(Mobile) : StoneMargin;
    const FLinearColor Tint[] = {FLinearColor::White, {.73,.94,.67}, {.70,.93,1}, {1,.76,.6}, {.58,.77,.92}};
    const auto Substrate = [Blend](int32 TerrainId)
    {
        const int32 Surface = SurfaceOf(TerrainId);
        return Blend && (Surface == Ice || Surface == Lava || Surface == Marsh) ? int32(Paving) : Surface;
    };
    TArray<FLinearColor> Light;
    Light.Reserve(Centers.Num());
    for (int32 I = 0; I < Centers.Num(); ++I)
    {
        const auto& Tile = G.Tiles[I];
        const int32 Kind = Substrate(Tile.Terrain);
        Light.Add(Kind != Paving ? Tint[Kind] : Desert ? SunkenPass::Light(Centers[I], Extent, Tile.Side, Mobile)
                                                      : StoneLight(Centers[I], Extent, Tile.Side, Mobile));
    }

    for (int32 I = 0; I < Centers.Num(); ++I)
    {
        const auto& C = Centers[I];
        const auto& Tile = G.Tiles[I];
        const int32 Kind = Substrate(Tile.Terrain);
        if (Kind == Water)
            continue;
        if (Tile.Terrain == 104 && Tile.Variant == 1)
        {
            // Local seed keeps the same silhouette across captures and ground rebuilds.
            FRandomStream Shape(7919 + I * 421);
            const double Side = Shape.FRand() < .5f ? -1. : 1.;
            IceFacets.Add(AddIceCluster(Details, Layers[Ice], Tint[Ice], C, Side, true, Shape));
            IceFacets.Add(AddIceCluster(Details, Layers[Ice], Tint[Ice], C, -Side, false, Shape));
        }

        const int32 Sides = Tile.Square ? 4 : 6;
        int32 Neighbor[6];
        for (int32 K = 0; K < Sides; ++K)
        {
            const auto Across = C + Corners[K] + Corners[(K + 1) % Sides];
            const auto* N = Tile.Adjacent.FindByPredicate([&](int32 Id)
                { return (Centers[Id] - Across).SizeSquared2D() < 1; });
            Neighbor[K] = N ? *N : INDEX_NONE;
        }

        auto& Top = Layers[Kind];
        const auto UV = [=](FVector P) { return Desert && Kind == Paving ? SunkenPass::UV(P) : StoneUV(P, Kind); };
        const int32 Middle = Top.Add(C, Light[I], UV(C));
        int32 Vertex[6], Outer[6];
        for (int32 K = 0; K < Sides; ++K)
        {
            // The same three cells meet at a corner regardless of which one draws it.
            // Share their heights and tints, keeping the exact owner colour at the centre.
            FVector P = C + Corners[K];
            FLinearColor Color = Light[I];
            int32 Count = 1;
            const int32 Prev = (K + Sides - 1) % Sides;
            for (int32 N : {Neighbor[Prev], Neighbor[K]})
            {
                if (N != INDEX_NONE && Substrate(G.Tiles[N].Terrain) == Kind)
                {
                    P.Z += Centers[N].Z;
                    Color += Light[N];
                    ++Count;
                }
            }
            if (Tile.Square && Neighbor[K] >= 0 && Neighbor[Prev] >= 0)
            {
                const int32 Diagonal = Neighbor[K]+Neighbor[Prev]-I;
                if (G.Tiles.IsValidIndex(Diagonal) && Substrate(G.Tiles[Diagonal].Terrain)==Kind)
                {
                    P.Z += Centers[Diagonal].Z;
                    Color += Light[Diagonal];
                    ++Count;
                }
            }
            P.Z /= Count;
            Vertex[K] = Top.Add(P, Color / float(Count), UV(P));
            Outer[K] = INDEX_NONE;
            if (Kind == Paving && (Neighbor[Prev] == INDEX_NONE || Neighbor[K] == INDEX_NONE))
            {
                // Continue the texture past the playable edge into the non-pickable apron.
                FVector End = P;
                if (Neighbor[Prev] == INDEX_NONE)
                    End += Corners[Prev] * .8;
                if (Neighbor[K] == INDEX_NONE)
                    End += Corners[(K + 1) % Sides] * .8;
                End.Z = Desert ? SunkenPass::FloorZ : StoneFloorZ;
                Outer[K] = Top.Add(End, Margin, UV(End));
            }
        }

        for (int32 K = 0; K < Sides; ++K)
        {
            const int32 Next = (K + 1) % Sides, N = Neighbor[K];
            const int32 A = Vertex[K], B = Vertex[Next];
            Top.Face(Middle, A, B);
            if (N == INDEX_NONE && Kind == Paving)
            {
                Top.Face(A, Outer[K], Outer[Next]);
                Top.Face(A, Outer[Next], B);
            }
            else if (N == INDEX_NONE || Substrate(G.Tiles[N].Terrain) != Kind)
            {
                // With a continuous floor only the waterline needs a vertical cut.
                const auto& Left = Top.P[A];
                const auto& Right = Top.P[B];
                Details.Quad(Left, Right, Right - ZAxis*20, Left - ZAxis*20,
                             FLinearColor(.06,.066,.08), FLinearColor(.009,.011,.016));
            }
        }
    }
}

void Block(FSurface& S, FVector C, double Length, double Depth, double H, float Brightness)
{
    const auto X = FVector::ForwardVector * Depth * .5;
    const auto Y = YAxis * Length * .5;
    const FVector Corners[] = {C-X-Y, C-X+Y, C+X+Y, C+X-Y};
    const FLinearColor Key = FLinearColor(.56, .62, .71) * Brightness;
    const FVector Rise = ZAxis * H;
    for (int32 K = 0; K < 4; ++K)
    {
        const auto A = Corners[K], B = Corners[(K+1)%4];
        const auto U = FVector2D((A.X + A.Y) / 180., C.Z / 180.);
        const auto V = FVector2D((B.X + B.Y) / 180., C.Z / 180.);
        const auto Top = Key * (K == 0 ? .8f : .53f);
        const FVector2D Lift(0, H/180.);
        int32 I = S.Add(A, Top * .53f, U);
        S.Add(B, Top * .53f, V);
        S.Add(B+Rise, Top, V+Lift);
        S.Add(A+Rise, Top, U+Lift);
        S.Face(I, I+2, I+1);
        S.Face(I, I+3, I+2);
    }
    int32 Start = S.P.Num();
    for (auto A : Corners)
        S.Add(A+Rise, Key, StoneUV(A, Paving));
    S.Face(Start,Start+2,Start+1);
    S.Face(Start,Start+3,Start+2);
}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCourtyardArtTest, "ZGame.Landscape.CourtyardArt",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCourtyardArtTest::RunTest(const FString&)
{
    FBattle Game;
    FTile Home;
    Home.Site = ESite::Castle;
    for (int32 Side : {0, 1})
    {
        Home.Side = Side;
        Game.HandMode = true;
        Game.CastleRaces[Side] = ECastleRace::Human;
        TestEqual(TEXT("Human keep on either side"), AbbeySite(Game, Home), AbbeyAsset(TEXT("keep")));
        Game.CastleRaces[Side] = ECastleRace::Undead;
        TestEqual(TEXT("Undead keep on either side"), AbbeySite(Game, Home), AbbeyAsset(TEXT("citadel")));
        Game.HandMode = false;
        TestEqual(TEXT("Construction mode retains its original sides"), AbbeySite(Game, Home),
                  AbbeyAsset(Side ? TEXT("citadel") : TEXT("keep")));
    }
    // A rebuild after a change of ownership must not relocate any shard or sparkle.
    for (bool Tall : {false, true})
    {
        FSurface IceA, IceB, FloorA, FloorB;
        const FRandomStream Seed(7919);
        const auto Face = AddIceCluster(IceA, FloorA, FLinearColor::White, FVector::ZeroVector, 1., Tall, Seed);
        Seed.Reset();
        AddIceCluster(IceB, FloorB, FLinearColor::White, FVector::ZeroVector, 1., Tall, Seed);
        TestTrue(TEXT("Repeatable ice"), IceA.P == IceB.P && IceA.Colors == IceB.Colors && FloorA.UV == FloorB.UV);
        TestTrue(TEXT("Glint sits on the blue face"), IceA.P.Contains(Face.Root) && IceA.P.Contains(Face.Edge) &&
                 IceA.P.Contains(Face.Ridge) && IceA.P.Contains(Face.Shoulder) && IceA.P.Contains(Face.Tip));
        TestTrue(TEXT("Small crystals use the reduced sparkle path"), (Face.Tip.Z >= 26.) == Tall);
        TestFalse(TEXT("Keep the cell centre clear"), IceA.P.ContainsByPredicate(
            [](FVector P) { return P.ContainsNaN() || P.Y < 12 || P.Y > 56; }));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZContinuousGroundTest, "ZGame.Landscape.ContinuousGround",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZContinuousGroundTest::RunTest(const FString&)
{
    FBattle Game;
    Game.Tiles.SetNum(7);
    FVector V[6], Centers[7];
    Centers[0] = FVector::ZeroVector;
    for (int32 K = 0; K < 6; ++K)
        V[K] = GetDefault<AZTable>()->Corner(K);
    for (int32 K = 0; K < 6; ++K)
    {
        Centers[K + 1] = V[K] + V[(K + 1) % 6] + ZAxis * (K * .3 - .8);
        Game.Tiles[0].Adjacent.Add(K + 1);
        Game.Tiles[K + 1].Adjacent = {0, (K + 1) % 6 + 1, (K + 5) % 6 + 1};
        Game.Tiles[K + 1].Side = K % 2;
    }
    for (int32 Map : {101, SunkenPassId})
    {
        Game.MapId = Map;
        FGroundMesh Before, After;
        Game.Tiles[0].Side = 0;
        Before.Build(Game, Centers, V, {1600, 900}, false);
        Game.Tiles[0].Side = 1;
        After.Build(Game, Centers, V, {1600, 900}, false);
        const auto& A = Before.Layers[Paving];
        const auto& B = After.Layers[Paving];
        TestTrue(TEXT("No grid or team border geometry"), Before.Details.P.IsEmpty() && After.Details.P.IsEmpty());
        TestTrue(TEXT("Capture only changes the tint"),
                 A.P == B.P && A.UV == B.UV && A.Indices == B.Indices && A.Colors != B.Colors);
        for (const auto& Corner : V)
        {
            int32 First = INDEX_NONE, Count = 0;
            for (int32 I = 0; I < B.P.Num(); ++I)
            {
                if ((B.P[I] - Corner).SizeSquared2D() > .0001)
                    continue;
                if (First == INDEX_NONE)
                    First = I;
                ++Count;
                TestTrue(TEXT("Shared corner has continuous height, UV and light"),
                         B.P[I].Equals(B.P[First]) && B.UV[I].Equals(B.UV[First]) &&
                         B.Colors[I].Equals(B.Colors[First], .00001f));
            }
            TestEqual(TEXT("Three faces reach each full corner"), Count, 3);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTerrainBlendTest, "ZGame.Landscape.TerrainBlend",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZTerrainBlendTest::RunTest(const FString&)
{
    FBattle Game;
    Game.Tiles.SetNum(7);
    Game.MapId = 101;
    FVector V[6], Centers[7];
    Centers[0] = FVector::ZeroVector;
    for (int32 K = 0; K < 6; ++K)
        V[K] = GetDefault<AZTable>()->Corner(K);
    for (int32 K = 0; K < 6; ++K)
    {
        Centers[K + 1] = V[K] + V[(K + 1) % 6];
        Game.Tiles[0].Adjacent.Add(K + 1);
        Game.Tiles[K + 1].Adjacent = {0, (K + 1) % 6 + 1, (K + 5) % 6 + 1};
    }
    TArray<FVector4f> Bands, Captured;
    int32 Side = 0;
    const auto At = [&](FVector P)
    {
        const int32 X = FMath::FloorToInt(Side * .5 + P.Y / ShoreSpacing);
        const int32 Y = FMath::FloorToInt(Side * .5 - P.X / ShoreSpacing);
        return Bands[Y * Side + X];
    };
    for (int32 Id : {104, 103, 101})
    {
        for (FTile& Tile : Game.Tiles) Tile.Terrain = Id;
        Side = GatherShoreDistances(Game, Centers, Bands);
        for (int32 K = 0; K < 6; ++K)
        {
            TestTrue(TEXT("Shared edge remains inside patch"), At(Centers[K + 1] * .5)[ShoreChannel(Id)] > 0);
            TestTrue(TEXT("No hole where three cells meet"), At(V[K])[ShoreChannel(Id)] > 0);
        }
    }
    const int32 Types[] = {104, 103, 101, 102, 0, 0, 0};
    for (int32 I = 0; I < 7; ++I) Game.Tiles[I].Terrain = Types[I];
    Side = GatherShoreDistances(Game, Centers, Bands);
    for (int32 I = 0; I < 7; ++I)
        for (int32 K = 0; K < 4; ++K)
            TestTrue(TEXT("Centre retains exactly its own material"), I == K ? At(Centers[I])[K] > 40 : At(Centers[I])[K] < -40);
    Game.Tiles[6].Side = 1;
    GatherShoreDistances(Game, Centers, Captured);
    TestTrue(TEXT("Ownership does not move boundaries"), Captured == Bands);
    for (int32 Map : {101, SunkenPassId})
    {
        Game.MapId = Map;
        FGroundMesh Mesh;
        Mesh.Build(Game, Centers, V, {1600, 900}, false, true);
        const auto& Floor = Mesh.Layers[Paving];
        TestTrue(TEXT("Dry terrain shares the floor, water stays separate"), Floor.P.Num() >= 6 * 7 &&
            Mesh.Layers[Water].P.IsEmpty() && Mesh.Layers[Lava].P.IsEmpty() &&
            Mesh.Layers[Marsh].P.IsEmpty() && Mesh.Layers[Ice].P.IsEmpty());
        for (int32 I = 0; I < Floor.P.Num(); ++I)
            if (!Floor.UV[I].Equals(Map == SunkenPassId ? SunkenPass::UV(Floor.P[I]) : StoneUV(Floor.P[I], Paving)))
                return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCourtyardBrazierTest, "ZGame.Landscape.CourtyardBrazier",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCourtyardBrazierTest::RunTest(const FString&)
{
    const auto* Material = LoadObject<UMaterialInterface>(nullptr, BrazierMaterial);
    if (!TestNotNull(TEXT("Animated brazier material"), Material))
        return false;
    float InitialPhase = -1.f;
    TestTrue(TEXT("FlamePhase parameter exposed"), Material->GetScalarParameterValue(
        FHashedMaterialParameterInfo(FName(TEXT("FlamePhase"))), InitialPhase));
    TestEqual(TEXT("Default flame phase"), InitialPhase, 0.f);
    TestEqual(TEXT("Seamless 12s loop"), BrazierPhase(12.f), BrazierPhase(0.f));
    TestEqual(TEXT("Half cycle"), BrazierPhase(6.f), .5f);
    TestTrue(TEXT("Sub-tick advance"), BrazierPhase(1.05f) > BrazierPhase(1.f));
    TSet<int32> SeenSeeds;
    for (int32 I = 0; I < 16; ++I)
    {
        const float Seed = BrazierSeed(I);
        const int32 Byte = FMath::RoundToInt(Seed * 255.f);
        TestTrue(TEXT("Seed inside [0,1] and exact 8-bit step"),
                 Byte >= 0 && Byte <= 255 && FMath::IsNearlyEqual(Byte / 255.f, Seed, .00001f));
        SeenSeeds.Add(Byte);
    }
    TestEqual(TEXT("Adjacent braziers stay out of phase"), SeenSeeds.Num(), 16);
    for (const auto* Name : {TEXT("lantern_body.png"), TEXT("lantern_front.png")})
    {
        const auto File = FPaths::ProjectContentDir() / TEXT("B/buildings/abbey") / Name;
        TestTrue(File, FPaths::FileExists(File));
    }
    return true;
}
#endif

bool AZTable::LoadCourtyard(bool Desert)
{
    if (Courtyard.Num() == MaterialCount + 1 && bSunkenPass == Desert)
        return true;
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Next;
    Next.SetNum(MaterialCount + 1);
    const auto Root = FPaths::ProjectContentDir() / TEXT("B");
    const TCHAR* Files[] = {TEXT("textures/abbey/paving"), TEXT("textures/abbey/marsh"),
        TEXT("textures/abbey/water"), TEXT("textures/abbey/lava"), TEXT("textures/abbey/ice"),
        TEXT("textures/abbey/cloister"), TEXT("textures/abbey/column"), TEXT("buildings/abbey/lantern"),
        TEXT("textures/abbey/rubble")};
    static_assert(UE_ARRAY_COUNT(Files) == MaterialCount);
    if (Desert)
    {
        Files[Paving] = TEXT("textures/sunken_pass/sand");
        Files[Distance] = TEXT("textures/sunken_pass/vista");
        Files[Pier] = TEXT("textures/sunken_pass/ruins");
        Files[Rubble] = TEXT("textures/sunken_pass/relics");
        Files[Brazier] = nullptr;
    }
    auto Unlit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Mobile.M_Mobile"));
    auto Lit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Painted.M_Painted"));
    auto Flow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_Water.M_Water"));
    auto* DesertSky = Desert ? LoadObject<UMaterialInterface>(nullptr, SunkenPass::SkyMaterial) : nullptr;
    if (Desert && !DesertSky)
        UE_LOG(LogTemp, Warning, TEXT("Sunken Pass cloud material missing, using the static panorama"));
    if (!Lit || !Unlit || !Flow)
        return false;
    UMaterialInstanceDynamic* Mixed = nullptr;
    auto* Surface = LoadObject<UMaterialInterface>(nullptr, Mobile
        ? TEXT("/Game/B/materials/M_SoftTerrainMobile.M_SoftTerrainMobile")
        : TEXT("/Game/B/materials/M_SoftTerrain.M_SoftTerrain"));
    if (Surface)
    {
        Mixed = UMaterialInstanceDynamic::Create(Surface, this);
        Next[BlendedFloor] = Mixed;
    }
    else
        UE_LOG(LogTemp, Warning, TEXT("Terrain blend material missing. Using unblended ground."));
    UTexture2D* Stone = nullptr;
    for (int32 I = 0; I < MaterialCount; ++I)
    {
        if (!Files[I])
            continue;
        const FString Path = Root / (FString(Files[I]) + TEXT(".png"));
        TArray<uint8> Bytes;
        auto Texture = FFileHelper::LoadFileToArray(Bytes, *Path)
                           ? BoardTexture(Bytes, I < Distance) : nullptr;
        if (!Texture)
        {
            UE_LOG(LogTemp, Error, TEXT("Missing battlefield art %s"), *Path);
            return false;
        }
        if (I == Paving)
            Stone = Texture;
        if (Mixed)
        {
            if (I == Paving) Mixed->SetTextureParameterValue(TEXT("Art"), Texture);
            if (I == Marsh) Mixed->SetTextureParameterValue(TEXT("MireMap"), Texture);
            if (I == Lava) Mixed->SetTextureParameterValue(TEXT("CoalMap"), Texture);
            if (I == Ice) Mixed->SetTextureParameterValue(TEXT("FrostMap"), Texture);
        }
        auto* Parent = I == Water ? Flow : (!Mobile && I < Distance ? Lit : Unlit);
        if (I == Distance && DesertSky)
            Parent = DesertSky;
        auto Instance = UMaterialInstanceDynamic::Create(Parent, this);
        Instance->SetTextureParameterValue(TEXT("Art"), Texture);
        if (I == Water)
            Instance->SetTextureParameterValue(TEXT("Stone"), Stone);
        Next[I] = Instance;
    }
    if (!Desert)
    {
        auto* FireMat = LoadObject<UMaterialInterface>(nullptr, BrazierMaterial);
#if WITH_EDITOR
        if (FireMat) FireMat->EnsureIsComplete();
#endif
        const auto LoadAbbeyTex = [&](const TCHAR* Name) -> UTexture2D*
        {
            const FString FilePath = Root / TEXT("buildings/abbey") / Name;
            TArray<uint8> Bytes;
            return FFileHelper::LoadFileToArray(Bytes, *FilePath) ? BoardTexture(Bytes, false) : nullptr;
        };
        UTexture2D* BodyTex = FireMat ? LoadAbbeyTex(TEXT("lantern_body.png")) : nullptr;
        UTexture2D* FrontTex = FireMat ? LoadAbbeyTex(TEXT("lantern_front.png")) : nullptr;
        if (FireMat && BodyTex && FrontTex)
        {
            auto* Animated = UMaterialInstanceDynamic::Create(FireMat, this);
            Animated->SetTextureParameterValue(TEXT("Art"), BodyTex);
            Animated->SetTextureParameterValue(TEXT("Front"), FrontTex);
            Animated->SetScalarParameterValue(TEXT("FlamePhase"), 0.f);
            Next[Brazier] = Animated;
        }
        else
            UE_LOG(LogTemp, Warning, TEXT("Animated brazier assets incomplete; falling back to static lantern.png"));
    }
    // The HUD reuses this actor across matches. Drop old geometry and material references together.
    for (auto* Mesh : {Skyline.Get(), Parapet.Get(), Terrain.Get()})
    {
        Mesh->ClearAllMeshSections();
        Mesh->EmptyOverrideMaterials();
    }
    Braziers.Reset();
    Courtyard = MoveTemp(Next);
    bSunkenPass = Desert;
    return true;
}

void AZTable::UpdateTerrainBlend(const FBattle& Game)
{
    if (auto* Mixed = Courtyard[BlendedFloor].Get())
    {
        auto* Field = BuildShoreField(Game, Centers);
        Mixed->SetTextureParameterValue(TEXT("Distances"), Field);
        Mixed->SetScalarParameterValue(TEXT("WorldSize"), Field->GetSizeX() * ShoreSpacing);
    }
}

void AZTable::Landscape(const FBattle& Game)
{
    // Water topology and the stone banks stay fixed through captures.
    auto Pool = WaterSurface(*this, Game);
    Pool.Send(Terrain, Water, Courtyard[Water]);
    UpdateTerrainBlend(Game);
    if (bSunkenPass)
    {
        BuildSunkenPass(Courtyard[Paving], Courtyard[Distance], Courtyard[Pier], Courtyard[Rubble]);
        return;
    }

    // A separate distant plane is re-framed on camera motion. The nearer, physical
    // piers, stone coping and brazier row stay fixed in the world.
    FSurface Back, Base, Columns, Fires, Mist, Shafts, Ruins;
    Back.Plate(FVector::ZeroVector, YAxis * 3, ZAxis, Whole, FLinearColor(.49, .54, .63));
    Back.Send(Skyline, 0, Courtyard[Distance]);
    Mist.Quad({-.001,-1.5,1},{-.001,1.5,1},{-.001,1.5,0},{-.001,-1.5,0},
              FLinearColor(.025,.039,.066,.12), FLinearColor(.065,.108,.164,.48));
    Mist.Send(Skyline, 1, Shade);
    const double Rear = Span().Y * .5, Half = Span().X * .5;
    const double Wall = Rear + 46.;
    const double SpanY = Half + 1800;
    // Recess the backing stone beneath the pool. Keep the exposed courtyard
    // margins at their original height so the foreground rubble stays grounded.
    auto FloorRing = [&](double BackX, double FrontX, double Width, double FloorHeight)
    {
        const int32 Start = Base.P.Num();
        for (const auto& P : {FVector(BackX, -Width, FloorHeight), FVector(BackX, Width, FloorHeight),
                              FVector(FrontX, Width, FloorHeight), FVector(FrontX, -Width, FloorHeight)})
            Base.Add(P, StoneMargin, StoneUV(P, Paving));
        if (Start)
            for (int32 K = 0; K < 4; ++K)
            {
                const int32 A = Start + K, B = Start + (K + 1) % 4;
                Base.Face(A - 4, B - 4, B);
                Base.Face(A - 4, B, A);
            }
        return Start;
    };
    int32 Floor = FloorRing(Wall + 130, -Rear - 1700, SpanY, StoneFloorZ);
    if (!Pool.P.IsEmpty())
    {
        const FBox Bounds(Pool.P);
        const double Width = FMath::Max(-Bounds.Min.Y, Bounds.Max.Y);
        FloorRing(Bounds.Max.X + 12, Bounds.Min.X - 12, Width + 12, StoneFloorZ);
        Floor = FloorRing(Bounds.Max.X, Bounds.Min.X, Width, LowestWater - 3);
    }
    Base.Face(Floor, Floor + 1, Floor + 2);
    Base.Face(Floor, Floor + 2, Floor + 3);
    Braziers.Reset();
    const double Spacing = 692;
    const int32 Count = FMath::CeilToInt((Half + 1160) / Spacing);
    for (int32 N = -Count; N <= Count; ++N)
    {
        const double Y = (N + .5)*Spacing;
        const FVector PierFoot(Wall+34, Y, -19);
        Columns.Plate(PierFoot, YAxis * 155, ZAxis * 465, Whole, FLinearColor(.38,.47,.58), N % 2 != 0);
        // Stepped plinth and moulded coping on top of the open gallery.
        const FVector C(Wall, Y, -19);
        Block(Base, C, Spacing, 54, 25, .78f);
        Block(Base, C + ZAxis * 25, Spacing, 59, 6, 1);
        Block(Base, C + ZAxis * 31, 65, 60, 37, .78f);
        Block(Base, C + ZAxis * 68, 74, 68, 7, 1.12f);
        Block(Base, C + ZAxis * 57, Spacing, 18, 10, 1.03f);
        for (int32 J = -9; J <= 9; ++J)
        {
            const auto Baluster = C + YAxis * (J * Spacing/19.) + ZAxis * 31;
            Block(Base, Baluster, 11, 12, 26, .84f);
            Block(Base, Baluster + ZAxis * 20, 18, 14, 6, .94f);
        }
        const auto Foot = FVector(Rear + 13, Y + (N%2 ? -72 : 72), 1);
        const float Seed = BrazierSeed(Braziers.Num());
        Fires.Plate(Foot, YAxis * 88, ZAxis * 88, Whole, FLinearColor(1.f, 1.f, 1.f, Seed));
        Braziers.Add(Foot);
    }
    Base.Send(Parapet, 0, Courtyard[Paving]);
    Columns.Send(Parapet, 1, Courtyard[Pier]);
    Fires.Send(Parapet, 2, Courtyard[Brazier]);

    // Broken masonry sits outside the pickable hexes. Leave gaps along the
    // near edge so a player can still read a unit in the frontmost row.
    for (int32 I=-6; I<=6; ++I)
    {
        const double Size = 161 + 61 * FMath::Sin(13.9 * I);
        const FVector Foot(-Rear - 134 + 32 * FMath::Sin(I*7.6), I*298 + 73*FMath::Sin(3.5*I), -7);
        Ruins.Plate(Foot, YAxis*Size, ZAxis*(Size*.28), Whole, FLinearColor(.24,.27,.35), I%2 != 0);
        if (I%2)
            Ruins.Plate({Rear+17,I*342.,0}, YAxis*134, ZAxis*41, Whole, FLinearColor(.45,.48,.52), I>0);
    }
    Ruins.Send(Parapet, 3, Courtyard[Rubble]);

    // Soft moon shafts pass behind the actors. Taper and fade each band at both ends.
    auto Ray = [&](double Y, double Width, double Strength)
    {
        constexpr int32 Strips = 10, RowsOfLight = 6;
        for (int32 Row=0; Row<=RowsOfLight; ++Row)
        {
            const double T = double(Row) / RowsOfLight;
            for (int32 K=0; K<=Strips; ++K)
            {
                const double U = 2.*K/Strips-1;
                const double Power = Strength * FMath::Square(1-U*U) * FMath::Sin(PI*T);
                const FVector Spot(Rear - 143 + 260*T, Y - 430*T + U*Width*(1.-T*.52), 6+T*550);
                const int32 I = Shafts.Add(Spot,FLinearColor(.48,.71,1, Power));
                if (Row && K)
                {
                    Shafts.Face(I,I-1,I-Strips-2);
                    Shafts.Face(I,I-Strips-2,I-Strips-1);
                }
            }
        }
    };
    for (int32 K=-1; K<=1; ++K)
    {
        const double Y = -138 + K*1120;
        Ray(Y,167,.042);
        Ray(Y-42,52,.031);
        Ray(Y+88,25,.018);
    }
    Shafts.Send(Parapet, 4, Glow);
}

void AZTable::FrameBackdrop(FVector2D Area)
{
    if (bSunkenPass)
    {
        FrameSunkenPass(Area);
        return;
    }
    // Horizontal parallax is gentler in the distance than at the railing. Keep the
    // painted terrace just below the physical coping through zoom and aspect changes.
    const double Depth = Range + Span().Y * 1.3 + 540.;
    const double Pixel = Depth / Focal;
    const double Height = FMath::Max(ScreenSize.Y * .94, ScreenSize.X * .53);
    const double Top = ProjectAt({Span().Y * .5, Aim.Y, 0}).Y;
    const double Baseline = FMath::Clamp(Top, .12 * Area.Y, Height * .72);
    const double Shift = -.19 * ScreenSize.X * Pan.X / (Span().X * .5);
    const FVector Center = Aim + Look * (Depth - Range) + YAxis * (Shift * Pixel)
                           + Up * ((Origin.Y - Baseline - .26 * Height) * Pixel);
    Skyline->SetRelativeTransform(FTransform(Tilt, Center, FVector(Height * Pixel)));
}

void AZTable::Ground(const FBattle& G, double Now, float BattleTime)
{
    // A cast or a replay seek can change even a neutral tile without changing its owner.
    for (int32 I = 0; I < Centers.Num(); ++I)
    {
        if (TileVisuals[I].TerrainId == G.Tiles[I].Terrain) continue;
        UpdateTerrainCenters(G);
        UpdateTerrainBlend(G);
        WaterSurface(*this, G).Send(Terrain, Water, Courtyard[Water], true);
        break;
    }
    static const FName Phase(TEXT("WaterPhase"));
    Courtyard[Water]->SetScalarParameterValue(Phase, FMath::Frac(BattleTime / 8.f));
    if (!bSunkenPass && Courtyard.IsValidIndex(Brazier) && Courtyard[Brazier])
    {
        static const FName FlamePhase(TEXT("FlamePhase"));
        Courtyard[Brazier]->SetScalarParameterValue(FlamePhase, BrazierPhase(BattleTime));
    }
    // Update before the static terrain early-out. Camera motion never restarts the wind.
    if (bSunkenPass)
    {
        static const FName CloudParameter(TEXT("CloudPhase"));
        Courtyard[Distance]->SetScalarParameterValue(CloudParameter, SunkenPass::CloudPhase(BattleTime));
        FSurface Wind;
        SunkenPass::DrawWind(Wind, Span().Y * .5, BattleTime, UseReducedEffects());
        Wind.Send(Parapet, 5, Shade, true);
    }
#if WITH_EDITOR
    // A reload can replace the underlying variable. Never cache its address across frames.
    const auto* Preview = IConsoleManager::Get().FindConsoleVariable(WaterHeightCVar, false);
    const double Level = Preview ? FMath::Clamp(double(Preview->GetFloat()), LowestWater, -2.) : WaterHeight;
    double WaterShift = 0;
#endif
    for (int32 I = 0; I < Centers.Num(); ++I)
    {
#if WITH_EDITOR
        if (G.Tiles[I].Terrain == 102 && Centers[I].Z != Level)
        {
            WaterShift = Level - Centers[I].Z;
            Centers[I].Z = Level;
        }
#endif
        if (TileVisuals[I].Update(G.Tiles[I].Side, Now))
            bGroundDirty = true;
    }
#if WITH_EDITOR
    if (WaterShift != 0)
    {
        // Rebuild just the water section. Keep the camera, units and battle clock intact.
        WaterSurface(*this, G).Send(Terrain, Water, Courtyard[Water], true);
        Lights[Water - 1]->AddRelativeLocation(ZAxis * WaterShift);
        UE_LOG(LogTemp, Display, TEXT("Water surface Z=%g at battle tick %d"), Level, G.Tick);
    }
#endif
    if (!bGroundDirty) return;
    bGroundDirty = false;
    FVector Corners[6];
    for (int32 K = 0; K < 6; ++K)
        Corners[K] = Corner(K);
    FGroundMesh GroundMesh;
    const bool Blend = Courtyard.IsValidIndex(BlendedFloor) && Courtyard[BlendedFloor] != nullptr;
    GroundMesh.Build(G, Centers, Corners, Span(), Mobile, Blend);
    IceFacets = MoveTemp(GroundMesh.IceFacets);
    for (int32 K = 0; K <= Ice; ++K)
        if (K != Water)
            GroundMesh.Layers[K].Send(Terrain, K, Courtyard[K == Paving && Blend ? BlendedFloor : K], true);
    GroundMesh.Details.Send(Terrain, Ice + 1, Solid, true);
}

void AZTable::DrawIceGlints(FSurface& Light, float Time) const
{
    for (int32 I = 0; I < IceFacets.Num(); ++I)
    {
        const auto& Face = IceFacets[I];
        const double Height = Face.Tip.Z - Face.Root.Z;
        const bool Small = Height < 26;
        if (Small && UseReducedEffects())
            continue;
        // Stagger the clusters independently of the simulation's random stream.
        const float Age = FMath::Frac(Time / 4.8f + I * .618034f) * 4.8f;
        if (Age >= .84f)
            continue;
        const float Sweep = FMath::SmoothStep(0.f, .18f, Age) * (1 - FMath::SmoothStep(.44f, .68f, Age));
        if (Sweep > 0)
        {
            // Follow the crease, then narrow the band to the point of the crown.
            const auto At = [&](double T, double Across)
            {
                const auto Mid = FMath::Lerp(Face.Ridge, Face.Shoulder, Across);
                return (T < .5 ? FMath::Lerp(FMath::Lerp(Face.Root, Face.Edge, Across), Mid, FMath::Max(0., T * 2))
                               : FMath::Lerp(Mid, Face.Tip, FMath::Min(1., T * 2 - 1))) - Look * .65;
            };
            const double T = Age * 1.5;
            const auto Head = At(T, 0), End = At(T + .09, .96);
            const FLinearColor Cold(.57, .89, 1, Sweep * (Small ? .35f : .56f));
            Light.Quad(Head, End, At(T - .09, .96), At(T - .20, 0), Cold, FLinearColor::Transparent);
            Light.Quad(Head, End, At(T + .14, .96), At(T + .06, 0), Cold, FLinearColor::Transparent);
        }

        const float Flash = FMath::SmoothStep(.34f, .55f, Age) * (1 - FMath::SmoothStep(.55f, .84f, Age));
        if (Flash <= 0)
            continue;
        const auto Spot = FMath::Lerp(Face.Ridge, Face.Tip, .79) - Look * 1.2;
        const double Size = (.42 + .58 * Flash) * Height * .32;
        const auto X = YAxis * Size, Y = Up * Size;
        const FLinearColor White(.86, .98, 1, Flash * (Small ? .62f : .92f));
        Light.Disc(Spot, X * 1.3, Y, FLinearColor(.29, .78, 1, .33f * Flash), FLinearColor::Transparent, 10);
        Light.Quad(Spot - X, Spot + Y * .11, Spot + X, Spot - Y * .11, White, White);
        Light.Quad(Spot - Y * .72, Spot + X * .09, Spot + Y * .72, Spot - X * .09, White, White);
    }
}

void AZTable::DrawBraziers(FSurface& Light, float Time) const
{
    const FLinearColor Fire(1.f, .38f, .075f);
    for (int32 I = 0; I < Braziers.Num(); ++I)
    {
        const FVector& P = Braziers[I];
        const float Seed = BrazierSeed(I);
        const float BasePhase = FMath::Frac(BrazierPhase(Time) + Seed);
        const float T = BasePhase * 2.f * PI;
        const float Pulse = .86f + .10f * FMath::Sin(14.f * T) + .06f * FMath::Sin(23.f * T + .9f);
        const float Breath = .5f + .5f * FMath::Sin(7.f * T + .4f);
        const FVector Flame = P + ZAxis * 68.f - Look * 12.f;
        // Soft ambient glow behind/around the flame without washing out the cartoon outline or middle spear.
        Light.Disc(Flame, YAxis * 62.f, Up * 74.f,
                   Fire.CopyWithNewOpacity(Pulse * (.13f + .05f * Breath)), FLinearColor::Transparent, 16);
        Light.Disc(Flame - ZAxis * 2.f, YAxis * 16.f, Up * (Pulse * 24.f),
                   FLinearColor(1.f, .62f, .16f, .16f * Pulse), FLinearColor(1.f, .24f, .02f, 0.f), 10);
        Light.Disc(P - FVector::ForwardVector * 28.f + ZAxis * 6.f, YAxis * 128.f, FVector::ForwardVector * 147.f,
                   Fire.CopyWithNewOpacity(Pulse * .20f), FLinearColor::Transparent, 16);
        if (UseReducedEffects()) continue;
        for (int32 J = 0; J < 8; ++J)
        {
            const float Rate = .36f + .035f * (J % 4);
            const float Life = FMath::Frac(Time * Rate + Seed * 3.1f + J * .37f);
            const float Fade = FMath::Sin(PI * Life);
            const float Sway = FMath::Sin(Time * (2.6f + .35f * J) + Seed * 17.f + J * 2.4f) * (10.f + 9.f * Life);
            const FVector Ember = Flame + ZAxis * (10.f + Life * 96.f)
                                + YAxis * (Sway + (J % 2 ? 1.f : -1.f) * Life * 14.f);
            const float R = (1.5f + .45f * (J % 3)) * (.55f + .55f * Fade);
            Light.Disc(Ember, YAxis * (R * 3.f), Up * (R * 3.4f),
                       Fire.CopyWithNewOpacity(.22f * Fade), FLinearColor::Transparent, 6);
            Light.Disc(Ember, YAxis * R, Up * (R * 1.35f),
                       FLinearColor(1.f, .78f, .24f, .92f * Fade), Fire.CopyWithNewOpacity(0.f), 5);
        }
    }
}

void AZTable::DrawBuildingLight(FSurface& Light, FVector Foot, float Height, float Time, float Alpha) const
{
    const auto Door = Foot + Up * (.2 * Height) - Look * 9;
    const float Power = Alpha*(.105f+.018f*FMath::Sin(Time*5+Foot.Y));
    Light.Disc(Door, YAxis*27, Up*27, FLinearColor(1,.48,.11,Power), FLinearColor::Transparent);
    Light.Disc(Foot - FVector::ForwardVector*10 + ZAxis*2, YAxis*45, FVector::ForwardVector*61,
               FLinearColor(1,.47,.11,Power), FLinearColor::Transparent);
}
