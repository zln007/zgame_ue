#include "ZBattle.h"

namespace ZGame
{
namespace Ground
{
constexpr int32 Cell = FBattle::GridScale, Half = Cell/2, Step = Cell/FBattle::Subdivisions;
static int64 Square(int32 X) { return int64(X) * X; }
static int64 Norm2(FIntPoint A) { return Square(A.X) + Square(A.Y); }
static int32 Length(FIntPoint A) { return GroundLength(A.X,A.Y); }
static FIntPoint ToEdge(FIntPoint D)
{
    return D-FIntPoint(FMath::Clamp(D.X,-Half,Half),FMath::Clamp(D.Y,-Half,Half));
}
static int64 BoxDistance2(FIntPoint D)
{
    return Norm2(ToEdge(D));
}
static FIntPoint ScaleTo(FIntPoint D, int32 LengthWanted)
{
    const int32 L = FMath::Max(1, Length(D));
    return {int32(int64(D.X)*LengthWanted/L), int32(int64(D.Y)*LengthWanted/L)};
}
static FIntPoint Grid(FIntPoint A) { return {(A.X+Half)/Cell,(A.Y+Half)/Cell}; }

// Test swept segments at half a navigation step. The final short step is
// always tested too, including when a fast unit changes cells in one tick.
static bool ClearSegment(const FBattle& G, FIntPoint A, FIntPoint B, int32 Radius, bool Air, int32 Self, bool Bodies)
{
    const auto D = B-A;
    const int32 N = FMath::Max(1,(Length(D)+Step/2-1)/(Step/2));
    for (int32 K=1; K<=N; ++K)
        if (!G.FreeFoot(A + FIntPoint(D.X*K/N,D.Y*K/N),Radius,Air,Self,Bodies)) return false;
    return true;
}

// Soft separation is only a steering cost. Hard circles, sweep tests and
// range checks continue to use the actual radii from the battle tables.
struct FTraffic
{
    struct FNeighbor { FIntPoint Foot; int32 Space; };
    TArray<FNeighbor,TInlineAllocator<12>> Ahead;
    bool Horizontal = false;
    bool FrontFighting = false;
    bool BehindFighter = false;

    void Gather(const FBattle& G, const FSoldier& U, const FSoldier* Enemy, FIntPoint Forward, bool Air,
                const FSoldier* Ring=nullptr)
    {
        Horizontal = G.Horizontal;
        const FIntPoint A = G.FeetXY(U);
        const int32 R = G.BodyRadius(U);
        auto Visit = [&](int32 At)
        {
            for (int32 J : G.Tiles[At].Occupants)
            {
                const auto& V = G.Army[J];
                if (&U == &V || V.Side != U.Side || V.HP <= 0 || V.OnTower() ||
                    G.Cards[V.Card].Spec(V.Form).Flying != Air) continue;
                const FIntPoint B = G.FeetXY(V), D = B-A;
                const int32 Space = FMath::Max(4200,R+G.BodyRadius(V)+1200);
                if (Ring)
                {
                    // Evaluate positions around the enemy against allies
                    // already in contact or about to arrive, on every side.
                    if (Norm2(G.FeetXY(*Ring)-B)<=Square(G.BodyRadius(*Ring)+G.BodyRadius(V)+1600))
                        Ahead.Add({B,Space});
                    continue;
                }
                // A second rank may be beyond the steering horizon of the
                // actual fighter. Let it wait behind the first follower too.
                const bool Fighting = Enemy &&
                    Norm2(G.FeetXY(*Enemy)-B) <= Square(G.BodyRadius(V)+G.BodyRadius(*Enemy)+800) &&
                    G.AttackRange(V)<=0;
                FrontFighting |= Fighting;
                if (Norm2(D) > Square(Space*4/3+3*Step)) continue;
                // The leading unit never swerves to dodge a follower. Break
                // side-by-side ties by serial, independent of array compaction.
                const int64 Along = int64(D.X)*Forward.X + int64(D.Y)*Forward.Y;
                if (Along < 0 || (Along == 0 && U.Serial < V.Serial)) continue;
                Ahead.Add({B,Space});
                BehindFighter |= Fighting;
            }
        };
        const int32 CellIndex=Ring ? Ring->Cell : U.Cell;
        Visit(CellIndex);
        for (int32 At : G.Tiles[CellIndex].Adjacent) Visit(At);
        if (Ahead.IsEmpty()) FrontFighting=false;
    }

    int32 Cost(FIntPoint Point) const
    {
        int32 Worst = 0, Sum = 0;
        for (const auto& Ally : Ahead)
        {
            FIntPoint D = Point-Ally.Foot;
            // Stagger the files: the camera foreshortens the depth axis.
            int32& Depth = Horizontal ? D.Y : D.X;
            Depth = Depth*3/4;
            if (Norm2(D) >= Square(Ally.Space)) continue;
            const int32 Shortfall = Ally.Space-Length(D);
            Worst = FMath::Max(Worst,Shortfall);
            Sum += Shortfall;
        }
        return 2*Worst + Sum/3;
    }
};

struct FFront
{
    int32 Id, Cost, Total;
    bool operator<(const FFront& V) const
    {
        if (Total != V.Total) return Total < V.Total;
        return Cost != V.Cost ? Cost > V.Cost : Id < V.Id;
    }
};

// Static obstacles only. A soldier never reserves a tile or locks a route.
// Use the furthest visible point on the shortest fine-grid path as a steering target.
static FIntPoint Detour(const FBattle& G, FIntPoint Start, FIntPoint Goal, int32 Radius, bool Air, int32 Stop, bool Building)
{
    auto DistanceToGoal = [=](FIntPoint P) { return Length(Building ? ToEdge(Goal-P) : Goal-P); };
    const int32 W = G.Cols*FBattle::Subdivisions, H = G.Rows*FBattle::Subdivisions;
    auto Point = [W](int32 Id) { return FIntPoint((Id%W)*Step-Half+Step/2,(Id/W)*Step-Half+Step/2); };
    auto Key = [W](FIntPoint P) { return (P.Y+Half)/Step*W + (P.X+Half)/Step; };
    const int32 Seed = Key(Start);
    TArray<int32> Parent, Cost;
    TArray<FFront> Open;
    Parent.Init(-1,W*H);
    Cost.Init(MAX_int32,W*H);
    Cost[Seed] = 0;
    Open.HeapPush(FFront{Seed,0,0});
    int32 Best = Seed, Near = DistanceToGoal(Start);
    constexpr int32 DX[] = {1,0,-1,0,1,-1,-1,1}, DY[] = {0,1,0,-1,1,1,-1,-1};
    while (!Open.IsEmpty())
    {
        FFront Node;
        Open.HeapPop(Node,EAllowShrinking::No);
        if (Node.Cost != Cost[Node.Id]) continue;
        const FIntPoint P = Node.Id==Seed ? Start : Point(Node.Id);
        const int32 Gap = DistanceToGoal(P);
        if (Gap < Near) { Near = Gap; Best = Node.Id; }
        if (Gap <= Stop + Step*3/4) break;
        for (int32 K=0; K<8; ++K)
        {
            const int32 X = Node.Id%W+DX[K], Y = Node.Id/W+DY[K];
            if (X<0 || X>=W || Y<0 || Y>=H) continue;
            const int32 Id = Y*W+X, Next = Node.Cost+(K<4 ? Step : 1414);
            if (Next>=Cost[Id]) continue;
            const auto Q = Point(Id);
            if (!ClearSegment(G,P,Q,Radius,Air,-1,false)) continue;
            Parent[Id] = Node.Id;
            Cost[Id] = Next;
            Open.HeapPush(FFront{Id,Next,Next+DistanceToGoal(Q)});
        }
    }
    while (Best != Seed && Best>=0)
    {
        const auto Q = Point(Best);
        if (ClearSegment(G,Start,Q,Radius,Air,-1,false)) return Q;
        Best = Parent[Best];
    }
    return Start;
}

// Sample the contact band, not the tile. The samples are probes only: no
// reservations, no fixed attack slots. A path may end anywhere in the band.
static bool OpenRing(const FBattle& G, FIntPoint B, int32 Stop, int32 R, bool Air, int32 Self)
{
    static const FIntPoint Quadrant[]={{1000,0},{981,195},{924,383},{831,556},
                                       {707,707},{556,831},{383,924},{195,981}};
    for (int32 Gap : {740,240})
        for (const FIntPoint Axis : Quadrant)
        {
            auto D=ScaleTo(Axis,Stop+Gap);
            for (int32 I=0; I<4; ++I)
            {
                if (G.FreeFoot(B+D,R,Air,Self)) return true;
                D=FIntPoint(-D.Y,D.X);
            }
        }
    return false;
}

// Local A* to any reachable melee position, with live bodies included.
// Unlike the terrain detour this can go sideways or away from the opponent
// first, e.g. to get around the outside of a line of shields.
static void FindFlank(const FBattle& G, FSoldier& U, const FSoldier& Enemy, int32 Self, bool Air,
                      const FTraffic& Ring)
{
    const auto A=G.FeetXY(U), B=G.FeetXY(Enemy);
    const int32 R=G.BodyRadius(U), Stop=R+G.BodyRadius(Enemy);
    auto& Route=U.Flank;
    auto Clear=[&](FIntPoint P,FIntPoint Q){return ClearSegment(G,P,Q,R,Air,Self,true);};
    if (Route.Target==Enemy.Serial && G.Tick<Route.Until && Norm2(Route.Anchor-B)<Square(Step) &&
        (Route.Blocked || Route.Corner!=A) && Clear(A,Route.Corner)) return;
    Route={Enemy.Serial,G.Tick+8,B,A,true};
    const bool Opening=OpenRing(G,B,Stop,R,Air,Self);
    constexpr int32 Extent=24, W=Extent*2+1, Seed=Extent*W+Extent;
    auto Point=[&](int32 I){return A+FIntPoint(I%W-Extent,I/W-Extent)*Step;};
    TArray<int32> Cost, Parent;
    Cost.Init(MAX_int32,W*W);
    Parent.SetNumUninitialized(W*W);
    TArray<FFront> Open;
    Cost[Seed]=0;
    Open.HeapPush(FFront{Seed,0,0});
    int32 Best=Seed, Nearest=Length(A-B), Score=MAX_int32;
    FIntPoint End=A;
    // A closed ring can still be approached up to the physical obstruction.
    int32 Budget=Opening ? 240 : 32;
    while (!Open.IsEmpty() && Budget>0)
    {
        FFront Node;
        Open.HeapPop(Node,EAllowShrinking::No);
        if (Node.Total>=Score) break;
        if (Cost[Node.Id]!=Node.Cost) continue;
        --Budget;
        const auto P=Point(Node.Id);
        const int32 Gap=Length(P-B);
        if (Route.Blocked && Gap<Nearest) { Best=Node.Id; Nearest=Gap; End=P; }
        // Allow a fractional final step so a thin attack band cannot fall
        // between two navigation samples.
        if (Gap<=Stop+2*Step)
        {
            const auto Q=Gap<=Stop+800 ? P : B+ScaleTo(P-B,Stop+740);
            const int32 Candidate=Node.Cost+Length(Q-P)+2*Ring.Cost(Q);
            if (Candidate<Score && Clear(P,Q))
            {
                Score=Candidate;
                Best=Node.Id;
                End=Q;
                Route.Blocked=false;
                // Once in reach, compare nearby arcs without flooding the
                // entire search window for a slightly wider stance.
                Budget=FMath::Min(Budget,40);
            }
            if (Gap<=Stop+800) continue;
        }
        for (int32 DY=-1; DY<=1; ++DY)
            for (int32 DX=-1; DX<=1; ++DX)
            {
                const int32 X=Node.Id%W+DX,Y=Node.Id/W+DY;
                if (X<0 || Y<0 || X>=W || Y>=W) continue;
                const int32 Id=Y*W+X, Next=Node.Cost+(DX && DY ? 1414 : Step);
                if (Next>=Cost[Id]) continue;
                const auto Q=Point(Id);
                // A blocked endpoint is blocked from every direction in
                // this search. Only the intermediate sweep is edge-specific.
                if (Cost[Id]==MAX_int32 && !G.FreeFoot(Q,R,Air,Self)) { Cost[Id]=-1; continue; }
                const auto D=Q-P;
                if (DX && DY)
                {
                    if (!G.FreeFoot(P+D/3,R,Air,Self) || !G.FreeFoot(P+D*2/3,R,Air,Self)) continue;
                }
                else if (!G.FreeFoot(P+D/2,R,Air,Self)) continue;
                Parent[Id]=Node.Id;
                Cost[Id]=Next;
                Open.HeapPush(FFront{Id,Next,Next+FMath::Max(0,Length(Q-B)-Stop-800)});
            }
    }
    // Only keep the first visible corner. Moving units invalidate it on
    // the very next tick, without tying anything to an Army array index.
    if (Clear(A,End)) Route.Corner=End;
    else for (int32 I=Best; I!=Seed; I=Parent[I])
        if (Clear(A,Point(I))) { Route.Corner=Point(I); break; }
}

// A larger body can displace one smaller, mobile ally by at most half a
// navigation step. Never push a chain or interrupt a swing, cast or hold.
static bool FindNudge(FBattle& G, FSoldier& U, int32 Self, FIntPoint Q, bool Air, int32& Blocker, FIntPoint& P)
{
    const auto A=G.FeetXY(U);
    const int32 R=G.BodyRadius(U);
    Blocker=INDEX_NONE;
    auto Visit=[&](int32 At)
    {
        for (int32 J : G.Tiles[At].Occupants)
        {
            const auto& V=G.Army[J];
            if (J==Self || V.HP<=0 || V.OnTower() || G.Cards[V.Card].Spec(V.Form).Flying!=Air ||
                Norm2(Q-G.FeetXY(V))>=Square(R+G.BodyRadius(V))) continue;
            if (Blocker>=0 || V.Side!=U.Side || G.BodyRadius(V)>=R || V.Walking ||
                V.TowerDebuffs.Rooted(G.Tick) || G.MovementLocked(V) || V.AI.Plan.Kind==EAIIntent::Hold ||
                (V.AI.Plan.Kind==EAIIntent::Attack && V.AI.Plan.Step<0) || G.Cards[V.Card].Spec(V.Form).Speed<=0)
                return false;
            Blocker=J;
        }
        return true;
    };
    if (!Visit(U.Cell)) return false;
    for (int32 At : G.Tiles[U.Cell].Adjacent) if (!Visit(At)) return false;
    if (Blocker<0) return false;
    auto& V=G.Army[Blocker];
    const auto B=G.FeetXY(V);
    const int32 Radius=G.BodyRadius(V);
    P=Q+ScaleTo(B-Q,R+Radius+3);
    if (Norm2(P-B)>Square(Step/2) || !ClearSegment(G,B,P,Radius,Air,Blocker,true)) return false;
    {
        TGuardValue<FIntPoint> Shift(V.Feet,P);
        if (!ClearSegment(G,A,Q,R,Air,Self,true)) return false;
    }
    return true;
}
}

bool FBattle::HasMeleeOpening(const FSoldier& U, const FSoldier& Enemy) const
{
    const int32 R=BodyRadius(U), Stop=R+BodyRadius(Enemy);
    const auto A=FeetXY(U), B=FeetXY(Enemy);
    if (Ground::Norm2(A-B)<=Ground::Square(Stop+800)) return true;
    if (U.Flank.Target==Enemy.Serial && U.Flank.Blocked && Tick<U.Flank.Until &&
        Ground::Norm2(U.Flank.Anchor-B)<Ground::Square(Ground::Step)) return false;
    return Ground::OpenRing(*this,B,Stop,R,Cards[U.Card].Spec(U.Form).Flying,int32(&U-Army.GetData()));
}

FFixed FBattle::ToCell(const FSoldier& U, int32 Cell) const
{
    const auto Delta = UnitPosition(U) - FBattlePosition(Tiles[Cell].Cube);
    return RTS() ? Delta.Length() : Delta.GetAbsMax();
}

bool FBattle::InArea(const FSoldier& U, int32 Cell, FFixed Radius) const
{
    if (!RTS()) return Distance(U.Cell,Cell) <= Radius;
    const int32 R = int32((Radius > 0 ? Radius : TargetRadius).Raw()) + BodyRadius(U);
    return Ground::Norm2(FeetXY(U)-CenterXY(Cell)) <= Ground::Square(R);
}

FFixed FBattle::SkillRadius(const TCHAR* Skill, FFixed Fallback) const
{
    const FRow* Radii = nullptr;
    FFixed Radius;
    return RTS() && Data && Data->TryGetObjectField(TEXT("skillRadii"), Radii) &&
           TryReadFixed(**Radii, Skill, Radius) ? Radius : Fallback;
}

TArray<int32> FBattle::SkillTargets(int32 Center, const TCHAR* Skill) const
{
    return RevisedSkillAreas() ? InTarget(Center, SkillRadius(Skill)) : Tiles[Center].Occupants;
}

bool FBattle::CellInCircle(int32 Cell, int32 Center, FFixed Radius) const
{
    return Ground::Norm2(CenterXY(Cell)-CenterXY(Center)) <= Ground::Square(int32(Radius.Raw()));
}

void FBattle::VisitCircleCells(int32 Center, FFixed Radius, TFunctionRef<void(int32)> Visit) const
{
    VisitSkillCells(Center, Radius.Ceil(), [&](int32 Cell)
    {
        if (CellInCircle(Cell, Center, Radius)) Visit(Cell);
    });
}

void FBattle::VisitSkillCells(int32 Center, int32 Radius, TFunctionRef<void(int32)> Visit) const
{
    // Origin first, then each ring in map order. The first ring also preserves legacy adjacency.
    Visit(Center);
    if (Radius < 1) return;
    for (int32 N : Tiles[Center].Adjacent) Visit(N);
    for (int32 R = 2; R <= Radius; ++R)
    {
        const int32 X = Center % Cols, Y = Center / Cols;
        for (int32 J = FMath::Max(0,Y-R); J <= FMath::Min(Rows-1,Y+R); ++J)
            for (int32 I = FMath::Max(0,X-R); I <= FMath::Min(Cols-1,X+R); ++I)
                if (FMath::Abs(I-X) == R || FMath::Abs(J-Y) == R) Visit(J*Cols+I);
    }
}

TArray<int32> FBattle::InTarget(int32 Cell, FFixed Radius) const
{
    if (!RTS()) return Tiles[Cell].Occupants;
    TArray<int32> Hits;
    for (int32 I=0; I<Army.Num(); ++I)
        if (Army[I].HP>0 && InArea(Army[I],Cell,Radius)) Hits.Add(I);
    return Hits;
}

bool FBattle::TouchesBuilding(const FSoldier& U, int32 Cell) const
{
    // Match WalkTo's arrival tolerance, including the last rounded step at a corner.
    return Ground::Length(Ground::ToEdge(CenterXY(Cell) - FeetXY(U))) <= BodyRadius(U) + 1;
}

bool FBattle::SiteClear(int32 Cell) const
{
    if (!RTS()) return !Tiles[Cell].Occupied();
    for (const auto& U : Army)
        if (U.HP > 0 && Ground::BoxDistance2(FeetXY(U)-CenterXY(Cell)) < Ground::Square(BodyRadius(U)))
            return false;
    return true;
}

bool FBattle::FreeFoot(FIntPoint Point, int32 Radius, bool Air, int32 Ignore, bool CheckArmy) const
{
    const auto At = Ground::Grid(Point);
    if (Point.X < Radius-Ground::Half || Point.Y < Radius-Ground::Half ||
        Point.X > Cols*GridScale-Ground::Half-Radius || Point.Y > Rows*GridScale-Ground::Half-Radius)
        return false;
    for (int32 Y=FMath::Max(0,At.Y-1); Y<=FMath::Min(Rows-1,At.Y+1); ++Y)
        for (int32 X=FMath::Max(0,At.X-1); X<=FMath::Min(Cols-1,At.X+1); ++X)
        {
            const int32 I=Y*Cols+X;
            const auto& Tile=Tiles[I];
            if ((Tile.Site!=ESite::Empty || (!Air && Tile.Terrain==102)) &&
                Ground::BoxDistance2(Point-CenterXY(I)) < Ground::Square(Radius)) return false;
            if (!CheckArmy) continue;
            for (int32 J : Tile.Occupants)
            {
                if (J==Ignore) continue;
                const auto& V=Army[J];
                if (V.HP<=0 || V.OnTower() || Cards[V.Card].Spec(V.Form).Flying!=Air) continue;
                if (Ground::Norm2(Point-FeetXY(V)) < Ground::Square(Radius+BodyRadius(V))) return false;
            }
        }
    return true;
}

bool FBattle::FindFoot(int32 Cell, const FUnitSpec& Spec, FIntPoint& Result, int32 Ignore, bool Spread) const
{
    const auto Origin = CenterXY(Cell);
    const int32 R=int32(Spec.CollisionRadius.Raw());
    auto Try = [&](int32 X, int32 Y)
    {
        const FIntPoint P = Origin + FIntPoint(X,Y)*Ground::Step;
        if (!FreeFoot(P,R,Spec.Flying,Ignore)) return false;
        Result=P;
        return true;
    };
    if (Try(0,0)) return true;
    // Leave some space for the projected sprites, favouring lateral spread.
    // A tight drop still uses the exact physical radius in the fallback below.
    const int32 Spacing = FMath::Min(4,(2*R+Ground::Step-1)/Ground::Step+1);
    if (Try(Spacing,0) || Try(-Spacing,0) || Try(Spacing,Spacing) || Try(-Spacing,-Spacing) ||
        Try(Spacing,-Spacing) || Try(-Spacing,Spacing)) return true;
    // Card drops stay inside the selected square. Forced spawns and warps
    // search outward if a full formation arrived at the same instant.
    const int32 Limit=Spread ? FMath::Max(Cols,Rows)*Subdivisions : Subdivisions/2-1;
    for (int32 D=1; D<=Limit; ++D)
    {
        if (Try(0,D) || Try(0,-D) || Try(D,0) || Try(-D,0)) return true;
        for (int32 K=1; K<=D; ++K)
            for (int32 S : {-1,1})
                for (int32 T : {-1,1})
                    if (Try(K*S,D*T) || (K<D && Try(D*S,K*T))) return true;
    }
    return false;
}

void FBattle::ResetFoot(FSoldier& U)
{
    const int32 Index=int32(&U-Army.GetData());
    FIntPoint P=CenterXY(U.Cell);
    if (!U.OnTower())
        FindFoot(U.Cell,Cards[U.Card].Spec(U.Form),P,Index,true);
    const auto At=Ground::Grid(P);
    const int32 Dest=At.Y*Cols+At.X;
    if (Dest!=U.Cell)
    {
        if (Tiles[U.Cell].Occupants.RemoveSingleSwap(Index))
        {
            --Tiles[U.Cell].Count[U.Side];
            Tiles[Dest].Occupants.Add(Index);
            ++Tiles[Dest].Count[U.Side];
        }
        U.Cell=Dest;
        SyncTerrain(U);
    }
    U.FeetCell=U.Cell;
    U.PreviousFeet=U.Feet=P;
    U.PathGoal=INDEX_NONE;
    U.Flank={};
    U.Walking=false;
}

EAIOutcome FBattle::WalkTo(FSoldier& U, const FAIOrder& Order, int32 Goal)
{
    using E=EAIOutcome;
    const auto& C=Cards[U.Card].Spec(U.Form);
    if (!Tiles.IsValidIndex(Goal) || U.OnTower() || U.TowerDebuffs.Rooted(Tick) || MovementLocked(U) || C.Speed<=0)
        return E::None;
    int32 Travel=int32((C.Speed*MoveRate(U)*BattleTime::FixedStep).Raw());
    // A larger ally can already have nudged this runner earlier in the same tick.
    if (BomberContact(ReplayRules) && C.Bomber.Enabled() && U.Walking)
        Travel -= Ground::Length(FeetXY(U) - U.PreviousFeet);
    if (Travel<=0) return E::None;
    const auto* Other=Order.Target.Kind==EAITarget::Unit && Army.IsValidIndex(Order.Target.Index) ?
        &Army[Order.Target.Index] : nullptr;
    const auto A=FeetXY(U), B=Other ? FeetXY(*Other) : CenterXY(Goal);
    const bool Building=!Other && Tiles[Goal].Site!=ESite::Empty;
    const int32 R=BodyRadius(U);
    const auto Direct=Building ? A+Ground::ToEdge(B-A) : B;
    const int32 Stop=Other ? R+BodyRadius(*Other) : Building ? R : int32(TargetRadius.Raw());
    const int32 Gap=Ground::Length(Direct-A);
    if (Gap<=Stop+1) { U.InterruptCharge(); return E::Arrived; }
    const int32 Index=int32(&U-Army.GetData());
    // Rounding the radius vector down can put the probe inside a corner.
    // For wall contact, round the travel down instead, just like the final step.
    const auto StraightEnd=Building && RequiresBuildingContact(U)
        ? A+Ground::ScaleTo(Direct-A,Gap-Stop)
        : Direct-Ground::ScaleTo(Direct-A,Stop+1);
    auto Clear=[&](FIntPoint P){ return Ground::ClearSegment(*this,A,P,R,C.Flying,Index,false); };
    const bool Active=FlankMovement(ReplayRules);
    const bool Melee=Other && Order.Kind==EAIIntent::Attack && AttackRange(U)<=0;
    const bool Close=Active && Melee && Gap<=Stop+GridScale*3/2;
    FIntPoint Aim=Direct;
    bool Flanking=false;
    Ground::FTraffic Ring;
    if (Close) Ring.Gather(*this,U,nullptr,B-A,C.Flying,Other);
    const auto Contact=Close ? B+Ground::ScaleTo(A-B,Stop+740) : StraightEnd;
    if (Close && Gap>Stop+800 && (Ring.Cost(Contact)>0 ||
        (!Ground::ClearSegment(*this,A,Contact,R,C.Flying,Index,true) && Clear(Contact))))
    {
        Ground::FindFlank(*this,U,*Other,Index,C.Flying,Ring);
        Aim=U.Flank.Corner;
        Flanking=true;
        U.PathUntil=0;
    }
    else if (!Clear(StraightEnd))
    {
        if (U.PathGoal!=Goal || Tick>=U.PathUntil || (U.Waypoint!=A && (Ground::Norm2(U.Waypoint-A)<Ground::Square(Travel) || !Clear(U.Waypoint))))
        {
            U.Waypoint=Ground::Detour(*this,A,B,R,C.Flying,Stop,Building);
            U.PathUntil=Tick+(U.Waypoint==A ? 8 : 24);
        }
        Aim=U.Waypoint;
    }
    else U.PathUntil=0;
    if (!Flanking) U.Flank={};
    U.PathGoal=Goal;
    FIntPoint D=Aim-A;
    const bool QueueReplay=ReplayRules==EReplayRules::Hand134Building71;
    // Older square-grid replays used a lateral bias only while approaching.
    if (!Active && !QueueReplay && Gap>Stop+Ground::Half && Ground::Length(D)>Travel)
    {
        const FIntPoint Forward=Ground::ScaleTo(D,1000);
        const FIntPoint Across(-Forward.Y,Forward.X);
        int32 BiasSum=0;
        auto Separate = [&](int32 Cell)
        {
            for (int32 J : Tiles[Cell].Occupants)
            {
                const auto& V=Army[J];
                if (J==Index || V.HP<=0 || V.Side!=U.Side || V.OnTower() || Cards[V.Card].Spec(V.Form).Flying!=C.Flying) continue;
                const auto Away=A-FeetXY(V);
                const int32 Cushion=R+BodyRadius(V)+1800;
                if (Ground::Norm2(Away)>=Ground::Square(Cushion)) continue;
                const int32 Lateral=Away.X*Across.X+Away.Y*Across.Y;
                BiasSum+=(Lateral>0 || (!Lateral && U.Serial<V.Serial) ? 1 : -1)*(Cushion-Ground::Length(Away));
            }
        };
        Separate(U.Cell);
        for (int32 Cell : Tiles[U.Cell].Adjacent) Separate(Cell);
        D+=Ground::ScaleTo(Across,int32(int64(Ground::Length(D))*FMath::Clamp(BiasSum,-1800,1800)/4000));
    }
    // At the closest reachable point on a closed ring try the remaining
    // fraction of a step. No soft spacing cost can stop a legal approach.
    if (Flanking && D==FIntPoint::ZeroValue) D=Direct-A;
    if (D==FIntPoint::ZeroValue) { U.InterruptCharge(); return E::Invalid; }
    Ground::FTraffic Traffic;
    if (QueueReplay || (Active && !Close))
        Traffic.Gather(*this,U,QueueReplay && Melee ? Other : nullptr,D,C.Flying);
    // Stable steering order. Partial steps let opposing front lines meet
    // without tunnelling or swapping sides, then slide along a blocked flank.
    static constexpr int32 Cos[]={1000,966,866,707,500,259,0,-259};
    static constexpr int32 Sin[]={0,259,500,707,866,966,1000,966};
    const int32 Bias=U.Serial%2 ? 1 : -1;
    FIntPoint Chosen=A;
    const int32 Distance = Ground::Length(D);
    const int32 Look = FMath::Min(3*Ground::Step,Aim==Direct ? Gap-Stop : Distance);
    // Reproduce the previous version's wait score only in recorded matches.
    int32 Best = QueueReplay && Traffic.FrontFighting ? Traffic.Cost(A)+(Traffic.BehindFighter ? Look*3/4 : Look/2) : MAX_int32;
    auto MoveFoot=[&](FSoldier& V,int32 J,FIntPoint P)
    {
        V.Feet=P;
        V.Walking=true;
        const auto At=Ground::Grid(P);
        const int32 Next=At.Y*Cols+At.X;
        if (Next==V.Cell) return;
        auto& Old=Tiles[V.Cell];
        Old.Occupants.RemoveSingleSwap(J);
        --Old.Count[V.Side];
        V.Cell=V.FeetCell=Next;
        auto& Dest=Tiles[Next];
        V.Slot=Dest.Count[V.Side]++;
        Dest.Occupants.Add(J);
        SyncTerrain(V);
    };
    if (Active && (!Flanking || U.Flank.Blocked))
    {
        const auto Q=A+Ground::ScaleTo(D,FMath::Min3(Travel,Distance,Ground::Step/2-5));
        int32 J;
        FIntPoint P;
        if (Q!=A && !FreeFoot(Q,R,C.Flying,Index) && Ground::FindNudge(*this,U,Index,Q,C.Flying,J,P))
        {
            MoveFoot(Army[J],J,P);
            Army[J].Flank={};
            Army[J].PathUntil=0;
            Chosen=Q;
        }
    }
    const int32 Turns=Chosen!=A ? 0 : (Flanking ? 1 : 8);
    for (int32 K=0; K<Turns; ++K)
    {
        const int32 Turn = Look*(1000-Cos[K])/1000;
        if (Turn>=Best) break;
        for (int32 S : {Bias,-Bias})
        {
            const FIntPoint V((D.X*Cos[K]-D.Y*Sin[K]*S)/1000,(D.Y*Cos[K]+D.X*Sin[K]*S)/1000);
            const int32 Step=FMath::Min(Travel,Aim==Direct && K==0 ? Gap-Stop : Distance);
            const auto Q=A+Ground::ScaleTo(V,Step);
            int32 Cost=Turn;
            if (!Traffic.Ahead.IsEmpty())
            {
                const auto Probe=A+Ground::ScaleTo(V,Look);
                Cost+=Traffic.Cost(Probe);
                // A free first step can lead straight into the bank. Avoid
                // reversing on the following tick to escape that dead end.
                if (K && Traffic.FrontFighting && Cost<Best && !FreeFoot(Probe,R,C.Flying,Index,false))
                    Cost+=Look;
            }
            if (Cost<Best && Ground::ClearSegment(*this,A,Q,R,C.Flying,Index,true))
            {
                Chosen=Q;
                Best=Cost;
                if (Traffic.Ahead.IsEmpty()) break;
            }
            else if (!K && Cost<Best)
            {
                // Prefer a short head-on contact over skating around a target.
                if (Flanking || (Other && Gap<=Stop+Travel+800))
                {
                    int32 Low=0,High=Step;
                    while (High-Low>1)
                    {
                        const int32 Mid=(High+Low)/2;
                        if (FreeFoot(A+Ground::ScaleTo(V,Mid),R,C.Flying,Index)) Low=Mid;
                        else High=Mid;
                    }
                    if (Low>0)
                    {
                        Chosen=A+Ground::ScaleTo(V,Low);
                        Best=Cost;
                    }
                }
            }
            if (!K) break;
        }
        if (Traffic.Ahead.IsEmpty() && Chosen!=A) break;
    }
    if (Chosen==A) return E::None;
    const int32 From=U.Cell;
    MoveFoot(U,Index,Chosen);
    U.AimCell=Goal;
    const bool Enter=From!=U.Cell;
    if (C.Bomber.Enabled()) ++U.Bomber.RunTicks;
    if (C.ChargeMs && U.ChargeTicks>=0 && !C.Charged(U.ChargeTicks))
    {
        if (!C.Charged(U.ChargeTicks+1)) ++U.ChargeTicks;
        else if (C.AllowsCast(C.Cavalry.Slot,U.Stars(Cards[U.Card]),Order))
        {
            ++U.ChargeTicks;
            U.PlaySkill(5,Tick);
        }
    }
    if (Order.Kind==EAIIntent::Cast) return E::Cast;
    if (Order.Kind==EAIIntent::Move && Ground::Length(Direct-Chosen)<=Stop+1) return E::Arrived;
    return Enter ? E::Stepped : E::None;
}
}
