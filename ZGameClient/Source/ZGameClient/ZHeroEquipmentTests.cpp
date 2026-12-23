#include "ZMatch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace ZGame
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHeroEquipmentTest, "ZGame.Landscape.Hand.HeroEquipment",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZHeroEquipmentTest::RunTest(const FString&)
{
    using E = Equipment::EEffect;
    FBattle G;
    if (!G.Load(false)) return false;
    const auto Card = [&](int32 Type) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Type; }); };
    const int32 Knight = Card(2007), Mage = Card(1007), Angel = Card(1008), Infantry = Card(1001), Bow = Card(1003);
    constexpr int32 Hz = BattleTime::Hz;
    int32 Cell = INDEX_NONE;
    auto Start = [&](E A, E B, E C, EReplayRules Rules = EReplayRules::Current)
    {
        G.Loadouts[0] = {{0, int32(A), int32(B), int32(C)}};
        G.Start(G.MapFor(false), 441, true, Rules);
        G.RedAuto = G.Auto = false;
        G.Tick = 10;
        Cell = G.Tiles[G.Castle[0]].Adjacent[0];
        for (auto& T : G.Tiles) T.Terrain = 0;
    };
    auto Place = [&](int32 Side, int32 Id, int32 Stars = 0, EUnitForm Form = EUnitForm::Base)
    {
        G.Place(Side, Cell, Id, INDEX_NONE, Form, Stars);
    };
    const auto Cast = [](int32 Slot) { return FAIOrder{EAIIntent::Cast, {}, Slot}; };
    constexpr double Base[] = {30,10,4,20,.5,1,40,50,12};
    constexpr double Growth[] = {10,10,1,10,.5,1,20,20,12};
    for (int32 I = 0; I < 9; ++I)
    {
        const int32 Id = int32(E::SoulHelm) + I;
        const auto& Rule = G.HandConfig.EquipmentRules[Id];
        const auto& Def = Equipment::Cards[Id];
        TestTrue(TEXT("New passive is appended, linked to its own set and cannot occupy Q"),
            Def.SheetId == 53 + I && !Def.Allows(0) && Def.Allows(1) && Rule.Set == 117 + I/3);
        for (int32 R = 1; R <= 5; ++R)
        {
            const auto& Label = G.EquipmentText[Id].Ranks[R-1].Passive;
            const double Value = Base[I] + (R-1)*Growth[I];
            TestTrue(TEXT("Combat parameter agrees with the five preview ranks"),
                Rule.At(0,R) == Value && Label.Contains(FString::Printf(TEXT("%g"), Value)));
            if (I == 1)
                TestTrue(TEXT("Second growth parameter is independent"), Rule.At(1,R) == 40+10*R &&
                    Label.Contains(FString::FromInt(40+10*R)));
        }
    }

    for (const bool Advanced : {false, true})
    {
        Start(E::SoulHelm, E::BloodBlade, E::NightBanner);
        const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
        Place(0, Knight, Advanced ? 4 : 0, Form);
        G.Fallen.Add({1, Infantry, Cell, INDEX_NONE, EUnitForm::Base, INDEX_NONE, INDEX_NONE, 0});
        if (!TestTrue(TEXT("Knight starts 1026"), G.TryKnightCast(G.Army[0], Cast(5)))) return false;
        TestEqual(TEXT("Banner subtracts four base seconds"), G.Army[0].Knight.ArmyReady - G.Tick, 31*Hz);
        G.Tick += G.Cards[Knight].Spec(Form).Knight.ReleaseTicks;
        G.ResolveKnights();
        G.SpawnArmies();
        if (!TestTrue(TEXT("Successful army leaves a flag"), G.Army.Num() == 2 && G.ArmyBanners.Num() == 1)) return false;
        const int32 End = G.ArmyBanners[0].End;
        TestEqual(TEXT("Flag lasts ten seconds"), End-G.Tick, 10*Hz);
        const auto Hash = G.StateHash();
        ++G.ArmyBanners[0].End;
        TestNotEqual(TEXT("Flag participates in lockstep"), Hash, G.StateHash());
        --G.ArmyBanners[0].End;
        Place(1, Infantry);
        G.Army[2].HP = 40;
        G.Army[0].HP = 100;
        G.Strike(2, 1000, 0, &G.Army[0]);
        TestTrue(TEXT("No overkill healing"), G.Army[0].HP == 104);
        for (int32 I=0; I<4; ++I)
        {
            Place(1, Bow);
            G.Strike(G.Army.Num()-1, 1000, 0);
        }
        G.Step();
        if (!TestTrue(TEXT("Blade gets one and banner gets all four, even across a full cell"),
            G.Army.Num() == 7 && G.Fallen.IsEmpty())) return false;
        TestTrue(TEXT("Blade takes precedence and restores half maximum HP"), G.Army[2].HP * 2 == G.MaxHP(G.Army[2]));
        for (int32 I=2; I<G.Army.Num(); ++I)
        {
            const auto& T = G.Army[I];
            TestTrue(TEXT("Preserve form mechanics, stars, race and timed helm"),
                T.Raised() && G.Race(T) == 2 && T.Side == 0 && T.HandStars == 0 &&
                (Advanced ? T.Invincible(G.Tick) && T.ExpiresAt == INDEX_NONE : T.ExpiresAt == G.Tick+30*Hz) &&
                T.Gear.HelmUntil == G.Tick+8*Hz);
            if (I > 2) TestTrue(TEXT("Banner recruits at full HP"), T.HP == G.MaxHP(T));
        }
        const auto Attack = G.EffectiveAttack(G.Army[3]);
        G.Army[3].Gear.HelmUntil = G.Tick;
        TestTrue(TEXT("Helm adds 30 percent to raised attack only"), Attack == G.EffectiveAttack(G.Army[3]) * FFixed::Percent(130));
        G.Tick = End;
        G.Step();
        TestTrue(TEXT("No perpetual flag"), G.ArmyBanners.IsEmpty());
    }

    for (auto Rules : {EReplayRules::Current, EReplayRules::Hand119Building58, EReplayRules::Hand118, EReplayRules::Hand117Building57})
    {
        Start(E::SoulHelm, E::BloodBlade, E::NightBanner, Rules);
        const bool Current = Rules == EReplayRules::Current || Rules == EReplayRules::Hand119Building58;
        int32 Ring[] = {Cell, INDEX_NONE, INDEX_NONE, INDEX_NONE};
        for (int32 I = 0; I < G.Tiles.Num(); ++I)
        {
            const int32 D = G.Distance(Cell, I);
            if (D >= 1 && D <= 3 && G.Tiles[I].Site == ESite::Empty) Ring[D] = I;
        }
        if (!TestTrue(TEXT("Open cells in all three rings"), Ring[1] >= 0 && Ring[2] >= 0 && Ring[3] >= 0)) return false;
        Place(0, Knight);
        for (int32 At : {Ring[1], Ring[2]})
            G.Fallen.Add({1, Infantry, At, INDEX_NONE, EUnitForm::Base});
        if (!G.TryKnightCast(G.Army[0], Cast(5))) return false;
        G.Tick += G.Cards[Knight].Spec(EUnitForm::Base).Knight.ReleaseTicks;
        G.ResolveKnights();
        G.SpawnArmies();
        if (!TestTrue(TEXT("Initial cast still raises only the adjacent body"),
            G.ArmyBanners.Num() == 1 && G.Fallen.Num() == 1 && G.Fallen[0].Cell == Ring[2])) return false;

        const int32 Radius = Current ? 2 : 1;
        G.Tick += (Current ? 10 : 8)*Hz - 1;
        auto KillAt = [&](int32 At)
        {
            G.Place(1, At, Bow, INDEX_NONE, EUnitForm::Base, 0);
            G.Strike(G.Army.Num()-1, 1000, 0);
        };
        KillAt(Ring[Radius]);
        KillAt(Ring[Radius+1]);
        G.Step();
        TestTrue(TEXT("Last flag tick recruits only the new casualty inside the radius"),
            G.Army.Num() == 3 && G.Army.Last().Raised() && G.Army.Last().Cell == Ring[Radius] &&
            G.Fallen.Num() == 2 && G.Fallen.Last().Cell == Ring[Radius+1]);
        KillAt(Cell);
        G.Step();
        TestTrue(TEXT("Next tick leaves even a casualty on the flag unconverted"),
            G.ArmyBanners.IsEmpty() && G.Fallen.Num() == 3 && G.Fallen.Last().Cell == Cell);
    }

    Start(E::BloodBlade, E::Income, E::Draw);
    Place(0, Knight); Place(1, Card(2001));
    G.Army[0].HP = 50;
    FUnitGear::Grant(G.Army[1].Gear.Entry, 50, G.Tick, G.Tick+Hz);
    G.Strike(1, 50, 0, &G.Army[0]);
    TestTrue(TEXT("Absorption does not feed the sword"), G.Army[0].HP == 50);
    G.Army[0].NoHealUntil = G.Tick+Hz;
    G.Strike(1, 1000, 0, &G.Army[0]);
    G.Step();
    TestTrue(TEXT("A lone sword converts a corpse-less kill despite blocked healing"),
        G.Army.Num()==2 && G.Army[0].HP==50 && G.Army[1].Side==0 && G.Army[1].Raised() &&
        G.RecentLosses[1].IsEmpty() && G.ArmyBanners.IsEmpty());

    for (int32 Rank=1; Rank<=5; ++Rank)
    {
        Start(E::StarCompass, E::FrostMoon, E::StarSand);
        auto& Moon = G.HandConfig.EquipmentRules[int32(E::FrostMoon)];
        auto& Sand = G.HandConfig.EquipmentRules[int32(E::StarSand)];
        TGuardValue<FFixed> FreezeValue(Moon.Params[0], Moon.At(0,Rank));
        TGuardValue<FFixed> CooldownValue(Sand.Params[0], Sand.At(0,Rank));
        Place(0, Mage, 1);
        for (int32 I=0; I<4; ++I) Place(1, Angel);
        if (!TestTrue(TEXT("Mage can channel with frost gear"), G.TryBlizzard(G.Army[0], Cell))) return false;
        TestEqual(TEXT("Hourglass shortens cooldown"), G.Army[0].BlizzardReady-G.Tick, (10-Rank)*Hz);
        const int32 Release = G.Blizzards[0].Release;
        const int32 FreezeTick = Release + 3*Hz - Rank*Hz/2;
        for (G.Tick=Release; G.Tick<FreezeTick; ++G.Tick) G.TickBlizzards();
        TestTrue(TEXT("No fractional threshold rounds down"), !G.Army[1].Frost.Frozen(G.Tick) && G.Meteors.IsEmpty());
        G.TickBlizzards();
        if (!TestTrue(TEXT("Four simultaneous freezes on the same hex launch four stars"),
            G.Army[1].Frost.Until == FreezeTick+2*Hz && G.Meteors.Num()==4)) return false;
        const FFixed HP = G.Army[1].HP;
        const int32 Contact = G.Meteors[0].Contact;
        const FFixed Expected = G.Cards[Mage].Spec(EUnitForm::Base).KnowledgeAt(1) * 2 * FFixed::Percent(120) * 4;
        G.Tick = Contact;
        G.ResolveMageCasts();
        TestTrue(TEXT("One area hit per star, compass exactly once per hit"),
            G.Army[1].HP == HP-Expected && G.Army[4].HP == HP-Expected && !G.Army[0].Mage.MeteorReady);
        ++G.Tick;
        G.TickBlizzards();
        TestEqual(TEXT("Holding a freeze never emits a second volley"), G.Meteors.Num(), 4);
    }
    Start(E::StarCompass, E::FrostMoon, E::Income);
    Place(0, Mage, 1); Place(1, Angel);
    const FMageSource Source{G.Army[0].Serial,0,Mage,Cell,EUnitForm::Base};
    const auto SpellHit = [&](EMageHit Kind)
    {
        return G.Strike(1,100,0,nullptr,false,Cell,false,&Source,Kind).Amount;
    };
    TestTrue(TEXT("Compass excludes burn"), SpellHit(EMageHit::Fireball)==120 &&
        SpellHit(EMageHit::Meteor)==120 && SpellHit(EMageHit::Burn)==100);
    if (!G.TryBlizzard(G.Army[0], Cell)) return false;
    const int32 Release = G.Blizzards[0].Release;
    for (G.Tick=Release; G.Tick<=Release+3*Hz; ++G.Tick)
    {
        if (G.Tick==Release+Hz) FUnitGear::Grant(G.Army[1].Gear.Entry,100,G.Tick,G.Tick+1);
        G.TickBlizzards();
    }
    TestTrue(TEXT("A fully absorbed wave resets exposure"), !G.Army[1].Frost.Frozen(G.Tick));
    for (;G.Tick<=Release+4*Hz;++G.Tick) G.TickBlizzards();
    TestTrue(TEXT("Two pieces accelerate freeze without free stars"),
        G.Army[1].Frost.Frozen(G.Tick) && G.Meteors.IsEmpty());

    for (const bool Mass : {false,true})
    {
        Start(E::DawnBell, E::WingAegis, E::GraceHarp);
        const auto Form = Mass ? EUnitForm::Advanced : EUnitForm::Base;
        const int32 Far = G.Tiles[G.Castle[1]].Adjacent[0];
        G.Place(0,Far,Angel,INDEX_NONE,Form,Mass?4:0);
        const auto& Near = G.Tiles[G.Castle[0]].Adjacent;
        if (Near.Num()<2) return false;
        auto Body = [&](int32 Index,int32 Id,int32 Serial)
        {
            auto& F = G.Fallen.Add_GetRef({0,Id,Index,INDEX_NONE,EUnitForm::Base,INDEX_NONE,INDEX_NONE,0,Serial});
            F.FallenAt = Serial;
        };
        Body(Far,Infantry,101); Body(Far,Infantry,102);
        Body(Near[0],Infantry,103); Body(Near[0],Bow,104); Body(Near[1],Bow,105);
        Body(Near[1],Infantry,106); G.Fallen.Last().ReservedBy=999;
        const int32 Slot = Mass ? FAngelSpell::Mass : FAngelSpell::Revive;
        if (!TestTrue(TEXT("Cast starts only on an ordinary in-range target"),
            G.TryAngelCast(G.Army[0],Mass ? FAIOrder{} : Cast(Slot)) && G.Army[0].Angel.Cell == Far)) return false;
        G.Tick+=G.Cards[Angel].Spec(Form).Angel.ReleaseTicks;
        G.ResolveAngels();
        for (int32 Serial : G.PendingRevives) G.ReviveAllies(Serial);
        const int32 N = G.Army.Num();
        if (!TestTrue(TEXT("Restore primary target(s), then one latest available body per remote hex"),
            N==(Mass?5:4) && G.Army[N-1].Card==Bow && G.Army[N-2].Card==Bow &&
            G.Army[N-1].Cell!=G.Army[N-2].Cell && G.Fallen.Last().ReservedBy==999)) return false;
        for (int32 I=1;I<N;++I)
            TestTrue(TEXT("Every revived ally receives the same eight-second ward"),
                G.Army[I].Gear.Feather.Amount==40 && G.Army[I].Gear.Feather.Until==G.Tick+8*Hz);
    }
    Start(E::DawnBell,E::WingAegis,E::GraceHarp);
    Place(0,Angel,3); Place(0,Infantry);
    G.Fallen.Add({0,Bow,G.Tiles[G.Castle[1]].Adjacent[0],INDEX_NONE,EUnitForm::Base});
    G.ReviveAllies(G.Army[0].Serial);
    TestTrue(TEXT("No remote rescue without an ordinary landing"),G.Army.Num()==2 && G.Fallen.Num()==1);
    G.Army[1].HP=1;
    if (!G.TryAngelCast(G.Army[0],Cast(FAngelSpell::Shield))) return false;
    G.ReleaseAngelCast(G.Army[0]);
    TestTrue(TEXT("Shield heals on application"), G.Army[1].HP==51 && G.Army[1].Invincible(G.Tick));
    G.HolyFields.Add({{G.Army[0].Serial,0,Angel,Cell,EUnitForm::Base},Cell,G.Tick-Hz,G.Tick+Hz});
    G.Army[0].HP=1;
    G.TickHolyFields();
    TestTrue(TEXT("Harp adds twelve to the field's healing pulse"),
        G.Army[0].HP==1+G.Cards[Angel].Spec(EUnitForm::Base).Angel.Heal+12);

    // Use the same setup and frame checks as ordinary replay and direct play.
    const Equipment::FLoadout Kits[] = {
        {{0, int32(E::SoulHelm), int32(E::BloodBlade), int32(E::NightBanner)}},
        {{0, int32(E::StarCompass), int32(E::FrostMoon), int32(E::StarSand)}},
        {{0, int32(E::DawnBell), int32(E::WingAegis), int32(E::GraceHarp)}}
    };
    for (int32 I = 0; I < 3; ++I)
    {
        G.Loadouts[0] = Kits[I];
        G.Loadouts[1] = Kits[(I+1)%3];
        G.Start(G.MapFor(false), 735+I, true);
        FMatchSession Recorder, Player;
        Recorder.Begin(G, 735+I);
        if (!Recorder.Submit(G, 0, {EMatchOp::Auto, 1})) return false;
        while (G.Winner == -2 && Recorder.Step(G)) {}
        if (!Player.Replay(G, MoveTemp(Recorder.Tape))) return false;
        TestTrue(TEXT("Replay retains both distinct complete sets"),
            G.HasSet(0, 117+I) && G.HasSet(1, 117+(I+1)%3));
        while (G.Winner == -2 && Player.Step(G)) {}
        TestTrue(TEXT("Hero equipment replay agrees to the final frame"),
            Player.Error.IsEmpty() && G.Winner != -2 && G.Tick == Player.LastTick());
    }
    return true;
}
}
#endif

