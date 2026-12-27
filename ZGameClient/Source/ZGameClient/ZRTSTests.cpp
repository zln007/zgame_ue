#include "ZBattle.h"
#include "ZMatch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZPortalTest, "ZGame.Landscape.RTS.Portal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZPortalTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!TestTrue(TEXT("Load portal tables"), G.Load(false))) return false;
    const int32 Map = G.Maps.IndexOfByPredicate([](const FRow& M){return M->GetIntegerField(TEXT("id"))==103;});
    if (Map < 0 || G.TowerRoot(6) < 0) return false;
    G.TowerSets[0].Kinds[0] = 6;
    G.Start(Map, 732, true);
    G.Auto = G.RedAuto = false;
    G.Tick = 200;
    G.Gold[0] = 4000;
    auto& Hand = G.Hands[0];
    Hand.TowerCredits[0] = Hand.TowerCredits[1] = 2;
    G.TowerSets[0].Kinds[0] = 6;
    const int32 Gate = G.Cols*(G.Rows/2)+G.Cols/2+1, Home = Gate-3;
    const int32 Card = G.Cards.IndexOfByPredicate([](const FCard& C){return C.Id == 1001;});
    if (Card < 0 || G.HandConfig.TroopCapacity < 4 || !G.Tiles.IsValidIndex(Gate+3)) return false;
    auto Deal = [&]() { for (int I=0; I<4; ++I) Hand.Slots[I] = {Hand.NextToken++,Card}; };
    Deal();
    TestFalse(TEXT("Other towers stay home"), G.CanDrop(0,HandRules::TowerToken(2),Gate));
    if (!TestTrue(TEXT("Build across the line"),G.PlayCard(0,HandRules::TowerToken(6),Gate).IsEmpty())) return false;
    G.Tick += 199;
    TestFalse(TEXT("No early deployment"),G.CanDrop(0,Hand.Slots[0].Token,Gate+1));
    ++G.Tick;
    TestTrue(TEXT("Own square"), G.CanDrop(0,Hand.Slots[0].Token,Gate));
    TestTrue(TEXT("Second ring"), G.CanDrop(0,Hand.Slots[0].Token,Gate+2));
    TestFalse(TEXT("Outside radius"), G.CanDrop(0,Hand.Slots[0].Token,Gate+3));
    TestTrue(TEXT("Doorway exits to a free foot"), G.PlayCard(0,Hand.Slots[0].Token,Gate).IsEmpty() &&
        G.Army.Last().Cell != Gate && G.Distance(G.Army.Last().Cell,Gate)==1 && G.PortalSlots(0,Gate)==1);
    TestTrue(TEXT("Second card starts cooldown"), G.PlayCard(0,Hand.Slots[1].Token,Gate+2).IsEmpty() &&
        !G.PortalSlots(0,Gate));
    TestTrue(TEXT("Upgrading does not clear cooldown"), G.Upgrade(0,Gate,0).IsEmpty() && !G.PortalSlots(0,Gate));
    G.Tick += 199;
    TestFalse(TEXT("Still cooling"), G.CanDrop(0,Hand.Slots[2].Token,Gate+1));
    ++G.Tick;
    TestEqual(TEXT("Second level capacity"), G.PortalSlots(0,Gate),3);
    TestTrue(TEXT("Third ring unlocked"),G.Upgrade(0,Gate,0).IsEmpty() && G.CanDrop(0,Hand.Slots[2].Token,Gate+3));
    Deal();
    FBattle Beacon = G;
    if (!TestTrue(TEXT("Dimension gate"),G.Upgrade(0,Gate,1).IsEmpty())) return false;
    const int32 Key = G.Tiles[Gate].TowerState.SaleToken;
    const auto Order = FMatchInput::Batch(Key,15,Hand.NextToken);
    TestTrue(TEXT("Batch packet"),Order.Valid(G,G.Tiles.Num()) && Order.PortalMask()==15 &&
             Order.PortalGeneration()==Hand.NextToken && !Order.AllowedInMode(false));
    const int32 Before = G.Army.Num();
    G.Gold[0]=0;
    TestTrue(TEXT("Unpaid batch stays intact"),!G.PortalBatch(0,Key,15,Hand.NextToken,G.Tick).IsEmpty() &&
             G.Army.Num()==Before && G.PortalSlots(0,Gate)==4 && Hand.Slots[0].IsTroop());
    G.Gold[0]=1000;
    FBattle Twin = G;
    for (auto* Sim : {&G,&Twin})
        if (!TestTrue(TEXT("Four simultaneous troops"),Sim->PortalBatch(0,Key,15,Hand.NextToken,G.Tick).IsEmpty() &&
            Sim->Army.Num()==Before+4 && !Sim->PortalSlots(0,Gate))) return false;
    for (int I=Before; I<G.Army.Num(); ++I)
        TestTrue(TEXT("Deterministic legal landing"),G.Army[I].Feet==Twin.Army[I].Feet &&
                 G.Distance(Gate,G.Army[I].Cell)<=3 && G.FreeFoot(G.Army[I].Feet,G.BodyRadius(G.Army[I]),false,I));
    G.Tick += 140;
    TestEqual(TEXT("Four slots after seven seconds"),G.PortalSlots(0,Gate),4);
    if (!TestTrue(TEXT("Beacon branch"),Beacon.Upgrade(0,Gate,2).IsEmpty() &&
        Beacon.PlayCard(0,HandRules::TowerToken(2),Home).IsEmpty())) return false;
    Beacon.Tick += Beacon.HandConfig.TowerBuildTicks;
    const auto& Src = Beacon.Tiles[Home];
    const int32 Token = Src.TowerState.SaleToken, Id = Beacon.Tiles[Gate].TowerState.SaleToken;
    const int32 Paid = Src.TowerState.SpentGold;
    const int32 Dest = Gate+G.Cols+1;
    TestFalse(TEXT("Cannot move to home"),Beacon.BeaconTarget(0,Gate,Home,Home-1,Beacon.Tick));
    TestTrue(TEXT("Move keeps receipt and spends two"), Beacon.BeaconMove(0,Id,Token,Dest,Beacon.Tick).IsEmpty() &&
             Beacon.PortalSlots(0,Gate)==2 && Src.Site==ESite::Empty && Beacon.Tiles[Dest].TowerState.SpentGold==Paid &&
             Beacon.TowerByToken(0,Token)==Dest);
    TestTrue(TEXT("Troops share slots with tower"),Beacon.PlayCard(0,Beacon.Hands[0].Slots[0].Token,Gate+1).IsEmpty() &&
             Beacon.PortalSlots(0,Gate)==1 && !Beacon.BeaconTarget(0,Gate,Dest,Gate+3,Beacon.Tick));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSkillAreaTest, "ZGame.Landscape.RTS.SkillAreas",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSkillAreaTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load()) return false;
    G.Start(G.MapFor(false), 312);
    const auto* Mage = G.Cards.FindByPredicate([](const FCard& C){ return C.Id == 1007; });
    if (!Mage || Mage->StarSkills.Num()!=4) return false;
    const auto& Storm = Mage->StarSkills[0];
    const auto& Aura = Mage->StarSkills[1];
    const FFixed R = G.SkillRadius(TEXT("3035"));
    TestTrue(TEXT("Separate cast and effect distances"), Mage->Blizzard.Range==3 && R==1 &&
        Storm.Links.Num()==3 && Storm.Links[0].Buff && Storm.Links[1].Buff &&
        Storm.Links[2].Shape==ESkillArea::Square && !Storm.Links[2].Self && Storm.Links[2].Radius==float(R));
    TestTrue(TEXT("Native diagram receives just the two measurements"), Storm.Links.Num()==3 &&
        Storm.Links[2].Body.StartsWith(TEXT("施法距离 3 格    向四周延伸 1 格")));
    TestTrue(TEXT("Self aura includes diagonals"), Aura.Links.Num()==1 &&
        Aura.Links[0].Shape==ESkillArea::Square && Aura.Links[0].Self &&
        Aura.Links[0].Radius==float(G.SkillRadius(TEXT("1055"))));
    FSoldier U;
    U.Card = G.Cards.IndexOfByPredicate([](const FCard& C){ return C.Id==1001; });
    if (U.Card<0) return false;
    const int32 Center = G.Cols*3+3;
    int32 Hits = 0, Cells = 0;
    G.VisitSkillCells(Center, 1, [&](int32 Cell){
        ++Cells;
        U.Cell = U.FeetCell = Cell;
        U.Feet = G.CenterXY(Cell);
        Hits += G.InArea(U,Center,1);
    });
    TestTrue(TEXT("Five centres in circle, nine in grid"), Hits==5 && Cells==9);
    int32 StormCells = 0, AimCells = 0;
    G.VisitSkillCells(Center, int32(R), [&](int32) { ++StormCells; });
    G.VisitCircleCells(Center, G.SkillRadius(TEXT("1056")), [&](int32) { ++AimCells; });
    TestTrue(TEXT("Blizzard covers nine tiles, meteor picks within a circle"), StormCells == 9 &&
        AimCells == 29 && G.SkillRadius(TEXT("1056_hit")) == 1);
    U.Cell = U.FeetCell = Center+G.Cols+1;
    U.Feet = G.CenterXY(Center)+FIntPoint(7500,7500);
    TestTrue(TEXT("The diagonal unit can move into the circle"), G.InArea(U,Center,1));
    TSet<int32> Corner;
    G.VisitSkillCells(0,2,[&](int32 Cell){Corner.Add(Cell);});
    TestEqual(TEXT("Clipped at two map boundaries"),Corner.Num(),9);
    G.Data->GetObjectField(TEXT("skillRadii"))->SetNumberField(TEXT("1056_hit"),.5);
    TestFalse(TEXT("A smaller configured circle excludes the same unit"),G.InArea(U,Center,G.SkillRadius(TEXT("1056_hit"))));
    G.Data->RemoveField(TEXT("skillRadii"));
    TestTrue(TEXT("Archived rules keep the old radius"),G.SkillRadius(TEXT("3035"))==1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRTSGridTest, "ZGame.Landscape.RTS.Grid",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRTSGridTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!TestTrue(TEXT("Battle tables"),G.Load(false))) return false;
    const int32 Map = G.Maps.IndexOfByPredicate([](const FRow& M){return M->GetIntegerField(TEXT("id"))==103;});
    if (Map<0) return false;
    G.Start(Map,123,true);
    G.Auto = G.RedAuto = false;
    G.Tick = 0;
    const int32 A=5*G.Cols+6, B=A+G.Cols+1;
    TestEqual(TEXT("Square neighbourhood"),G.Tiles[A].Adjacent.Num(),8);
    TestEqual(TEXT("Aligned columns"),G.Tiles[A].Cube.X,G.Tiles[B].Cube.X-1);
    G.Capture(A,1);
    TestEqual(TEXT("Enemy movement cannot change a deployment half"),G.Tiles[A].Side,0);
    const int32 Infantry=G.Cards.IndexOfByPredicate([](const FCard& C){return C.Id==1001;});
    if (Infantry<0 || !G.GMSpawn(0,A,Infantry,false).IsEmpty()) return false;
    auto& U=G.Army.Last();
    TestTrue(TEXT("Radii imported independently"),G.BodyRadius(U)==1500 &&
        G.Cards[Infantry].AdvancedSpec.CollisionRadius.Raw()==2000);
    TestEqual(TEXT("Diagonal geometric range"),G.ToCell(U,B).Raw(),int64(14142));
    const int32 R=G.BodyRadius(U);
    U.Feet=G.CenterXY(A)+FIntPoint(3500,0);
    TestTrue(TEXT("Tangent across cell boundary"),G.InArea(U,A+1));
    U.Feet.X--;
    TestFalse(TEXT("One quantum outside"),G.InArea(U,A+1));
    U.Feet=G.CenterXY(A);
    TestFalse(TEXT("Cannot build through a soldier"),G.SiteClear(A));
    TestTrue(TEXT("Building footprint"),G.GMBuild(0,A+1,ESite::Tower,0).IsEmpty());
    TestFalse(TEXT("Cannot clip a wall"),G.FreeFoot(G.CenterXY(A)+FIntPoint(3501,0),R,false,0));
    const int32 Goal=A+4;
    bool Blocked=false;
    for (int32 Frame=0;Frame<190;++Frame)
    {
        ++G.Tick;
        U.PreviousFeet=U.Feet;
        G.WalkTo(U,{EAIIntent::Move,{EAITarget::Cell,-1,Goal}},Goal);
        Blocked |= !G.FreeFoot(U.Feet,R,false,0);
        if (G.ToCell(U,Goal)<=G.TargetRadius) break;
    }
    TestTrue(TEXT("Find a clear route around the tower"),!Blocked && G.ToCell(U,Goal)<=G.TargetRadius);
    G.Start(Map,123,true);
    G.Auto=G.RedAuto=false;
    G.Tick=BattleTime::Limit-1;
    for (int32 I : {0,1})
    {
        auto& Castle=G.Tiles[G.Castle[I]];
        Castle.HP=I?500:600;
        Castle.MaxHP=I?600:1000;
    }
    G.Step();
    TestEqual(TEXT("Higher HP fraction beats higher absolute HP"),G.Winner,1);
    G.Start(Map,123,true,EReplayRules::Hand131Building68);
    TestEqual(TEXT("Pre-RTS replay geometry"),G.Tiles[A].Adjacent.Num(),6);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRTSMarchTest, "ZGame.Landscape.RTS.Encounter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRTSMarchTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map=G.Maps.IndexOfByPredicate([](const FRow& M){return M->GetIntegerField(TEXT("id"))==103;});
    G.Start(Map,312,true);
    G.Auto=G.RedAuto=false;
    G.Tick=0;
    const int32 A=6*G.Cols+G.Cols/2-3;
    const int32 Infantry=G.Cards.IndexOfByPredicate([](const FCard& C){return C.Id==1001;});
    for (int32 Team : {0,1})
        for (int32 K=0;K<8;K++)
            if (!G.GMSpawn(Team,A+5*Team,Infantry,K==7).IsEmpty()) return false;
    TestTrue(TEXT("Physical capacity exceeds five"),G.Tiles[A].Occupants.Num()>5);
    FBattle Peer=G;
    bool Fought=false, Walked=false;
    for (int32 Frame=0; Frame<260; ++Frame)
    {
        G.Step();
        Peer.Step();
        Fought |= !G.Impacts.IsEmpty();
        if (G.StateHash()!=Peer.StateHash()) { AddError(TEXT("Non-deterministic movement")); return false; }
        for (int32 I=0;I<G.Army.Num();++I)
        {
            const auto& U=G.Army[I];
            Walked |= U.Walking && U.Feet!=G.CenterXY(U.Cell);
            if (U.HP<=0) continue;
            if (!G.FreeFoot(U.Feet,G.BodyRadius(U),false,I))
            {
                AddError(FString::Printf(TEXT("Blocked foot on frame %d, serial %d"),Frame,U.Serial));
                return false;
            }
        }
        for (const auto& T:G.Tiles)
            if (T.Side!=T.InitialSide) { AddError(TEXT("Unexpected capture")); return false; }
    }
    TestTrue(TEXT("Continuous motion"),Walked);
    TestTrue(TEXT("Reach melee contact in a crowd"),Fought);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRTSTrafficTest, "ZGame.Landscape.RTS.Traffic",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRTSTrafficTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map=G.Maps.IndexOfByPredicate([](const FRow& M){return M->GetIntegerField(TEXT("id"))==103;});
    if (Map<0) return false;
    G.Start(Map,312,true);
    G.Auto=G.RedAuto=false;
    G.Tick=1;
    const int32 Goal=G.Cols*(G.Rows/2)+G.Cols/2;
    const int32 Soldier=G.Cards.IndexOfByPredicate([](const FCard& C){return C.Id==1001;});
    const int32 Skeleton=G.Cards.IndexOfByPredicate([](const FCard& C){return C.Id==2001;});
    if (Soldier<0 || Skeleton<0 || !G.GMSpawn(0,Goal,Soldier,false).IsEmpty() ||
        !G.GMSpawn(1,Goal,Skeleton,false).IsEmpty() || !G.GMSpawn(1,Goal-1,Skeleton,false).IsEmpty()) return false;

    const auto B=G.CenterXY(Goal);
    G.Army[0].Feet=B;
    G.Army[1].Feet=B-FIntPoint(3000,0);
    G.Army[2].Feet=B-FIntPoint(9400,0);
    const auto Initial=G.Army.Last().Feet;
    auto Follow=[&](FBattle& S)
    {
        ++S.Tick;
        auto& U=S.Army.Last();
        U.PreviousFeet=U.Feet;
        U.Walking=false;
        if (S.Reach(U,S.Army[0]).Raw()>3300)
            S.WalkTo(U,{EAIIntent::Attack,{EAITarget::Unit,S.Army[0].Serial,Goal,0}},Goal);
    };
    FBattle Old=G;
    Old.ReplayRules=EReplayRules::Hand133Building70;
    Follow(Old);
    TestEqual(TEXT("Previous steering took the clear straight step"),Old.Army.Last().Feet.Y,B.Y);
    FBattle Field=G;
    Follow(Field);
    TestTrue(TEXT("Start flanking before the collision circles touch"),
             Field.Army.Last().Feet.X>Initial.X && Field.Army.Last().Feet.Y!=B.Y);
    TestEqual(TEXT("Do not push the fighting ally"),Field.Army[1].Feet,G.Army[1].Feet);

    // There is room to flank in this channel without displacing the fighter.
    for (int32 X=-2; X<=1; ++X)
        for (int32 Y : {-1,1}) G.Tiles[Goal+X+Y*G.Cols].Terrain=102;
    FBattle Peer=G;
    int32 Closest=MAX_int32;
    for (int32 N=0; N<40; ++N)
    {
        Follow(G);
        Follow(Peer);
        const auto P=G.Army.Last().Feet;
        const auto D=P-G.Army[1].Feet;
        Closest=FMath::Min(Closest,GroundLength(D.X,D.Y));
        if (!G.FreeFoot(P,G.BodyRadius(G.Army.Last()),false,2) || G.StateHash()!=Peer.StateHash())
        {
            AddError(TEXT("Follower left the corridor, collided or diverged"));
            return false;
        }
    }
    TestTrue(TEXT("Come alongside the fighter while it is still alive"),
             Closest>=2000 && G.Reach(G.Army.Last(),G.Army[0]).Raw()<=3300);
    G.Army.Last().Feet=Initial;
    G.Army.Last().Cell=G.Army.Last().FeetCell=Goal-1;
    G.Army.RemoveAt(1);
    G.IndexArmy();
    for (int32 N=0; N<30 && G.Reach(G.Army.Last(),G.Army[0]).Raw()>3300; ++N) Follow(G);
    TestTrue(TEXT("Advance as soon as the front rank clears"),G.Reach(G.Army.Last(),G.Army[0]).Raw()<=3300);

    // A surrounded enemy is closer. Only an automatic rule can switch.
    G.Start(Map,411,true);
    G.Auto=G.RedAuto=false;
    G.Tick=1;
    if (!G.GMSpawn(0,Goal,Soldier,false).IsEmpty() || !G.GMSpawn(0,Goal+2,Soldier,false).IsEmpty()) return false;
    G.Army[1].Feet=B+FIntPoint(20000,0);
    for (const auto Offset : {FIntPoint(3000,0),FIntPoint(1500,2600),FIntPoint(-1500,2600),
                             FIntPoint(-3000,0),FIntPoint(-1500,-2600),FIntPoint(1500,-2600)})
    {
        if (!G.GMSpawn(1,Goal,Skeleton,false).IsEmpty()) return false;
        G.Army.Last().Feet=B+Offset;
    }
    if (!G.GMSpawn(1,Goal+1,Skeleton,false).IsEmpty()) return false;
    G.Army.Last().Feet=B+FIntPoint(9000,0);
    G.Programs[1].Add(2001).Rules.Add({1,{2},{},{},{FAIRef::NearestUnitInRadius,4},{{3}}});
    TestFalse(TEXT("No gap in a surrounded target"),G.HasMeleeOpening(G.Army.Last(),G.Army[0]));
    FBattle Rear=G;
    Rear.Army.RemoveAt(5); // Only the negative X side of the enemy is open.
    Rear.IndexArmy();
    for (int32 N=0; N<60 && Rear.Reach(Rear.Army.Last(),Rear.Army[0]).Raw()>3300; ++N)
    {
        Follow(Rear);
        if (!Rear.FreeFoot(Rear.Army.Last().Feet,1000,false,Rear.Army.Num()-1))
        {
            AddError(TEXT("The route to the rear crossed a body"));
            return false;
        }
    }
    TestTrue(TEXT("Find the rear opening on the far side of five allies"),
        Rear.Army.Last().Feet.X<B.X && Rear.Reach(Rear.Army.Last(),Rear.Army[0]).Raw()<=3300);
    FBattle Focus=G;
    Focus.Programs[1][2001].Rules[0].Actions[0].Id=FAIRef::FocusAttack;
    FUnitBrain(G,G.Army.Last()).Run();
    FUnitBrain(Focus,Focus.Army.Last()).Run();
    TestEqual(TEXT("Pursue the exposed enemy"),G.Army.Last().AI.Plan.Target.Id,G.Army[1].Serial);
    TestEqual(TEXT("Respect explicit focus"),Focus.Army.Last().AI.Plan.Target.Id,Focus.Army[0].Serial);

    // A small ally at the edge of the tile can be nudged across it.
    G.Start(Map,412,true);
    G.Auto=G.RedAuto=false;
    G.Tick=1;
    if (!G.GMSpawn(0,Goal,Soldier,false).IsEmpty() || !G.GMSpawn(0,Goal,Skeleton,false).IsEmpty()) return false;
    G.Army[0].Feet=B+FIntPoint(2400,0);
    G.Army[1].Feet=B+FIntPoint(4900,0);
    auto Advance=[&](FBattle& S){S.WalkTo(S.Army[0],{EAIIntent::Move,{EAITarget::Cell,-1,Goal+2}},Goal+2);};
    FBattle Fixed=G;
    Fixed.Army[1].Recovery=2;
    Advance(Fixed);
    TestEqual(TEXT("Do not push a recovering unit"),Fixed.Army[1].Feet,G.Army[1].Feet);
    FBattle Bank=G;
    Bank.Tiles[Goal+1].Terrain=102;
    Bank.Army[0].Feet.X=B.X+1500;
    Bank.Army[1].Feet.X=B.X+4000;
    Advance(Bank);
    TestEqual(TEXT("Do not push an ally into water"),Bank.Army[1].Feet.X,B.X+4000);
    FBattle Enemy=G;
    Enemy.Army[1].Side=1;
    Enemy.IndexArmy();
    Advance(Enemy);
    TestEqual(TEXT("Never nudge an enemy"),Enemy.Army[1].Feet,G.Army[1].Feet);
    Advance(G);
    TestTrue(TEXT("Larger body nudges without stacking or losing tile occupancy"),
        G.Army[1].Feet.X>B.X+4900 && G.Army[1].Feet.X<=B.X+5400 && G.Army[1].Cell==Goal+1 &&
        G.Tiles[Goal+1].Occupants.Contains(1) && !G.Tiles[Goal].Occupants.Contains(1) &&
        G.FreeFoot(G.Army[1].Feet,1000,false,1) && G.FreeFoot(G.Army[0].Feet,1500,false,0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRTSLaneTest, "ZGame.Landscape.RTS.Lane",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRTSLaneTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map=G.Maps.IndexOfByPredicate([](const FRow& M){return M->GetIntegerField(TEXT("id"))==103;});
    if (Map<0) return false;
    G.Start(Map,732,true);
    G.Auto=G.RedAuto=false;
    G.Tick=1;
    const int32 Lane=G.Cols*(G.Rows/2)+G.Cols/2-1;
    const int32 Foot=G.Cards.IndexOfByPredicate([](const FCard& C){ return C.Id==1001; });
    G.Gold[0]=500;
    G.Hands[0].TowerCredits[0]=2;
    const auto Tower=HandRules::TowerToken(1);
    TestTrue(TEXT("Build at the fixed front"),G.CanDrop(0,Tower,Lane));
    TestFalse(TEXT("No building across midline"),G.CanDrop(0,Tower,Lane+1));
    for (int32 X=-4; X<=4; ++X)
        for (int32 Y : {-1,1}) G.Tiles[Lane+X+Y*G.Cols].Terrain=102;
    TestTrue(TEXT("Ground cannot cross water"),!G.FreeFoot(G.CenterXY(Lane-G.Cols),1500,false,-1));
    TestTrue(TEXT("Air can cross water"),G.FreeFoot(G.CenterXY(Lane-G.Cols),1500,true,-1));
    for (int32 Team : {0,1})
        for (int32 K=0;K<3;++K)
            if (!G.GMSpawn(Team,Lane+(Team?3:-3),Foot,true).IsEmpty()) return false;
    const auto& Front=G.Army[0];
    TestTrue(TEXT("Separate layers"),G.FreeFoot(Front.Feet,1500,true,-1) && !G.FreeFoot(Front.Feet,1500,false,-1));
    bool Contact=false;
    for (int32 Frame=0; Frame<180; ++Frame)
    {
        G.Step();
        Contact |= !G.Impacts.IsEmpty();
        for (int32 I=0;I<G.Army.Num();++I)
        {
            const auto& U=G.Army[I];
            if (U.HP>0 && !G.FreeFoot(U.Feet,G.BodyRadius(U),false,I))
            {
                AddError(FString::Printf(TEXT("Lane overlap on frame %d"),Frame));
                return false;
            }
        }
    }
    TestTrue(TEXT("Opposing columns can engage in a one-cell corridor"),Contact);
    for (int32 Mask=0; Mask<4; ++Mask)
    {
        G.Start(Map,732,true);
        G.Auto=G.RedAuto=false;
        G.Tick=120;
        for (int32 Team : {0,1})
            if ((Mask & (1<<Team)) && !G.GMSpawn(Team,Lane+1,Foot,false).IsEmpty()) return false;
        auto& Flag=G.RuleEffects.AddDefaulted_GetRef();
        Flag.Effect=ESpecialEffect::BountyFlag;
        Flag.End=G.Tick+1;
        Flag.First=Lane+1;
        Flag.Value=60;
        const int32 Blue=G.Gold[0],Red=G.Gold[1];
        G.Step();
        TestTrue(TEXT("Only uncontested presence pays, without changing ownership"),
            G.Gold[0]==Blue+(Mask==1?60:0) && G.Gold[1]==Red+(Mask==2?60:0) && G.Tiles[Lane+1].Side==1);
    }
    return true;
}
#endif
