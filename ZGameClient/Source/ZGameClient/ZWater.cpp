#include "ZCourtyard.h"
#include "ZBoardSurface.h"
#include "Misc/AutomationTest.h"

using namespace ZGame;

namespace
{
constexpr int32 Pieces = 12;
constexpr int32 Perimeter = 6 * Pieces;
constexpr double Shelf = 28.;

struct FWaterCell
{
    FVector Center;
    FVector Boundary[Perimeter];
};

struct FBankSegment
{
    FVector A, B;
    enum EView { Far, Side, Near } View;
};

// A section through a chipped limestone rim. Keep the top and the dark wet
// foot on the same profile so changing the camera reveals a real rock face.
struct FRock
{
    FVector Base, Cap, Lip, Face, Toe;
    FRock(FVector P, FVector Inset, float Cut, float Height)
    {
        // The stone rim stays embedded in the paving as the water level changes.
        Base = FVector(P.X, P.Y, -2.);
        Cap = Base + Inset * (.28 + .15 * Cut) + FVector::UpVector * Height;
        Lip = Base + Inset * (.45 + .15 * Cut) + FVector::UpVector * (Height - .6);
        Face = P + Inset * (.80 + .1 * Cut) + FVector::UpVector * ((Cap.Z - P.Z) * .32);
        Toe = P + Inset;
    }
};

void RockFace(FSurface& Banks, const FRock& A, const FRock& B, float Light)
{
    const int32 First = Banks.P.Num();
    // Match the cartoon paving: a pale cap, one narrow warm bevel, a slate
    // face and an ink line at the wet foot. Shared sections keep the water sealed.
    const auto Top = FLinearColor(.55, .46, .39) * Light;
    const auto Edge = FLinearColor(.89, .77, .60) * Light;
    const auto Wall = FLinearColor(.21, .19, .24) * Light;
    const FLinearColor Ink(.034, .042, .079);
    Banks.Quad(A.Base, B.Base, B.Cap, A.Cap, Top, Top);
    Banks.Quad(A.Cap, B.Cap, B.Lip, A.Lip, Edge, Edge);
    Banks.Quad(A.Lip, B.Lip, B.Face, A.Face, Wall, Wall);
    Banks.Quad(A.Face, B.Face, B.Toe, A.Toe, Ink, Ink);
    for (int32 I = First; I < Banks.P.Num(); ++I)
    {
        const auto& P = Banks.P[I];
        Banks.UV[I] = FVector2D(P.Y + P.Z * .6, -P.X - P.Z) / 290.;
        Banks.Colors[I].A = 1; // M_Water uses alpha to distinguish static rock from the water field.
    }
}

// Only non-water neighbours contribute a shore. Use the rendered corners so
// the same construction handles both odd rows and the rotated legacy maps.
void Outline(const FBattle& Game, int32 Cell, TConstArrayView<FVector> Centers, TConstArrayView<FVector> V,
             FWaterCell& Shape, TArray<FBankSegment>& Coast, FSurface& Banks)
{
    const auto C = Centers[Cell];
    Shape.Center = C;
    const int32 Sides = Game.Tiles[Cell].Square ? 4 : 6;
    bool Land[6];
    for (int32 K = 0; K < Sides; ++K)
    {
        const FVector Across = C + V[K] + V[(K + 1) % Sides];
        Land[K] = Game.Tiles[Cell].Adjacent.ContainsByPredicate([&](int32 N) {
            return Game.Tiles[N].Terrain != 102 && (Centers[N] - Across).SizeSquared2D() < 1;
        });
    }

    // At a corner with two water cells, inset along their common edge.
    // Both cells then have exactly the same endpoint, including at a notch.
    FVector Inset[6];
    for (int32 K = 0; K < Sides; ++K)
    {
        const int32 Prev = (K + Sides - 1) % Sides, Next = (K + 1) % Sides;
        const auto Direction = (Land[Prev] ? V[Prev] : FVector::ZeroVector) +
                               (Land[K] ? V[Next] : FVector::ZeroVector);
        Inset[K] = -Direction.GetSafeNormal() * 11.5;
        if (Sides==4)
            Inset[K] = -((Land[Prev] ? V[Prev]+V[K] : FVector::ZeroVector) +
                         (Land[K] ? V[Next]+V[K] : FVector::ZeroVector)) * (11.5/112.);
    }
    for (int32 K = 0; K < Sides; ++K)
    {
        const int32 Next = (K + 1) % Sides;
        const FVector A = C + V[K], B = C + V[Next];
        const auto Normal = (V[K] + V[Next]).GetSafeNormal();
        const auto View = Normal.X > .2 ? FBankSegment::Far : Normal.X < -.2 ? FBankSegment::Near : FBankSegment::Side;
        FRandomStream Chips(Cell * 31 + K);
        float Depth = 0, Light = 1, Height = 5;
        FRock Previous(A, Inset[K], .5f, 5.f);
        for (int32 J = 0; J <= Pieces; ++J)
        {
            const double T = double(J) / Pieces;
            const auto Point = FMath::Lerp(A, B, T);
            auto Offset = FMath::Lerp(Inset[K], Inset[Next], T);
            const bool Chip = Land[K] && J > 0 && J < Pieces;
            if (Chip)
            {
                // Three broad blocks per shore edge share the same contour samples.
                if ((J - 1) % (Pieces / 3) == 0)
                {
                    Depth = Chips.FRandRange(-2.4f, 2.3f);
                    Light = Chips.FRandRange(.72f, 1.f);
                    Height = Chips.FRandRange(4.5f, 7.5f);
                }
                Offset += Normal * (Depth + Chips.FRandRange(-.25f, .25f));
            }
            if (J < Pieces)
                Shape.Boundary[K * Pieces + J] = Point + Offset;
            if (!Land[K] || !J)
                continue;
            const float Cut = Chip ? Chips.FRand() : .5f;
            const FRock Rock(Point, Offset, Cut, Chip ? Height + Cut - .5f : 5.f);
            RockFace(Banks, Previous, Rock, Light * float(.91 + .09 * Normal.X));
            Coast.Add({Previous.Toe, Rock.Toe, View});
            Previous = Rock;
        }
    }
}

// Bake distance and visibility once. Search beyond cell boundaries so a
// shared edge never cuts off a shallow shelf or restarts the foam pulse.
FLinearColor ShoreData(FVector P, TConstArrayView<FBankSegment> Coast)
{
    constexpr double Beyond = (Shelf + 6.) * (Shelf + 6.);
    double Dist[3] = {Beyond, Beyond, Beyond};
    for (const auto& S : Coast)
    {
        const double D = FMath::PointDistToSegmentSquared(P, S.A, S.B);
        Dist[S.View] = FMath::Min(Dist[S.View], D);
    }
    const double Nearest = FMath::Sqrt(FMath::Min3(Dist[0], Dist[1], Dist[2]));
    if (Nearest >= Shelf)
        return {1, 0, 0, 0};
    for (double& Value : Dist)
        Value = 1. - FMath::SmoothStep(0., 6., FMath::Sqrt(Value) - Nearest);
    const auto Total = Dist[0] + Dist[1] + Dist[2];
    return {float(Nearest / Shelf), float(Dist[FBankSegment::Far] / Total), float(Dist[FBankSegment::Side] / Total), 0};
}
}

void ZGame::BuildWater(const FBattle& Game, TConstArrayView<FVector> Centers, TConstArrayView<FVector> Corners,
                       FSurface& Pool)
{
    TArray<FWaterCell> Water;
    TArray<FBankSegment> Coast;
    for (int32 I = 0; I < Centers.Num(); ++I)
        if (Game.Tiles[I].Terrain == 102)
            Outline(Game, I, Centers, Corners, Water.AddDefaulted_GetRef(), Coast, Pool);

    TArray<FBankSegment> Local;
    for (const auto& Cell : Water)
    {
        const int32 OutlineSize = (!Game.Tiles.IsEmpty() && Game.Tiles[0].Square) ? 4*Pieces : Perimeter;
        Local.Reset();
        for (const auto& S : Coast)
            if ((S.A - Cell.Center).SizeSquared2D() < 112. * 112.)
                Local.Add(S);
        auto Vertex = [&](FVector P)
        {
            Pool.Add(P, ShoreData(P, Local), FVector2D(P.Y, -P.X) / 282. + FVector2D(.41, .54));
        };
        const int32 Center = Pool.P.Num();
        Vertex(Cell.Center);
        // Concentrate samples in the shallow band. The interior is flat and
        // shares one world-space wave field with every other water tile.
        for (double Radius : {.5, .76, .9, 1.})
        {
            const int32 Start = Pool.P.Num();
            for (int32 I = 0; I < OutlineSize; ++I)
            {
                Vertex(FMath::Lerp(Cell.Center, Cell.Boundary[I], Radius));
                const int32 A = Start + I, B = Start + (I + 1) % OutlineSize;
                if (Start == Center + 1)
                    Pool.Face(Center, A, B);
                else
                {
                    Pool.Face(A - OutlineSize, A, B);
                    Pool.Face(A - OutlineSize, B, B - OutlineSize);
                }
            }
        }
    }
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZWaterTest, "ZGame.Landscape.Water",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZWaterTest::RunTest(const FString&)
{
    // A lower pool exposes more rock without pulling the rim down with it.
    const FVector Inset(0, 11.5, 0);
    const FRock Bank({0, 0, WaterHeight}, Inset, .5f, 5.f);
    TestEqual(TEXT("Rim stays at the original paving height"), Bank.Cap.Z, 3.);
    TestEqual(TEXT("Wet toe touches the water"), Bank.Toe.Z, WaterHeight);
    TestTrue(TEXT("Exposed face reaches down to the wet foot"),
             Bank.Lip.Z > Bank.Face.Z && Bank.Face.Z > Bank.Toe.Z && Bank.Cap.Z - Bank.Toe.Z >= 10.);

    // A seven-cell patch has all possible land/water joins, including
    // two water cells meeting a single piece of land across the seam.
    FBattle Game;
    Game.Tiles.SetNum(7);
    Game.Tiles[0].Terrain = 102;
    for (int32 K = 0; K < 6; ++K)
    {
        Game.Tiles[0].Adjacent.Add(K + 1);
        Game.Tiles[K + 1].Adjacent = {0, (K + 1) % 6 + 1, (K + 5) % 6 + 1};
    }
    for (bool Legacy : {false, true})
    {
        FVector V[6], Centers[7];
        Centers[0] = FVector(0, 0, WaterHeight);
        for (int32 K = 0; K < 6; ++K)
        {
            const auto P = GetDefault<AZTable>()->Corner(K);
            V[K] = Legacy ? FVector(-P.Y, P.X, 0) : P;
        }
        for (int32 K = 0; K < 6; ++K)
            Centers[K + 1] = Centers[0] + V[K] + V[(K + 1) % 6];
        for (int32 Mask = 0; Mask < 64; ++Mask)
        {
            for (int32 K = 0; K < 6; ++K)
                Game.Tiles[K + 1].Terrain = (Mask & (1 << K)) ? (K % 2 ? 104 : 0) : 102;
            FSurface Banks;
            FWaterCell Main;
            TArray<FBankSegment> Coast;
            Outline(Game, 0, Centers, V, Main, Coast, Banks);
            TestEqual(TEXT("Only land edges have banks"), Coast.Num(), FMath::CountBits(uint32(Mask)) * Pieces);
            for (int32 I = 0; I < Perimeter; ++I)
            {
                const auto& P = Main.Boundary[I];
                const auto& Q = Main.Boundary[(I + 1) % Perimeter];
                if (!TestTrue(TEXT("Chips cannot fold the surface over itself"), P.Cross(Q).Z > 0.))
                    return false;
            }
            for (int32 K = 0; K < 6; ++K)
            {
                if (Mask & (1 << K))
                    continue;
                FWaterCell Other;
                Outline(Game, K + 1, Centers, V, Other, Coast, Banks);
                for (int32 J = 0; J <= Pieces; ++J)
                {
                    const auto& A = Main.Boundary[(K * Pieces + J) % Perimeter];
                    const auto& B = Other.Boundary[((K + 4) * Pieces - J) % Perimeter];
                    if (!A.Equals(B, .0001))
                    {
                        AddError(FString::Printf(TEXT("Broken water seam at mask %d, edge %d, sample %d"), Mask, K, J));
                        return false;
                    }
                }
            }
            TestEqual(TEXT("Open water has no foam"), ShoreData(Centers[0], Coast), FLinearColor(1, 0, 0, 0));
            if (Mask == 63)
            {
                for (int32 I = 0; I < Coast.Num(); ++I)
                {
                    const auto& S = Coast[I];
                    const auto Data = ShoreData((S.A + S.B) * .5, Coast);
                    TestTrue(TEXT("Foam follows the actual waterline"), Data.R < .001f);
                    if (I % Pieces == Pieces / 2)
                        TestEqual(TEXT("Near lip occludes foam"), Data.G + Data.B > .5f, S.View != FBankSegment::Near);
                }
            }
        }
    }
    return true;
}
#endif
