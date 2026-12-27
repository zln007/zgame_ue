// Painted inside the same Slate layer as card details. Every control is a touch target.
void FPaint::Tactics()
{
    using E = EAIEdit;
    using P = EAIPanel;
    using K = EAIBlock;
    auto& UI = H.AIEditor;
    auto& Lib = UI.Library;
    const auto& Book = G.AI;
    const float Kx = W / 1334.f;
    const L Inks[] = {RGB(0xffdc63),RGB(0xe5b4ff),RGB(0x9ee6ff),RGB(0xffb498),RGB(0xacf580)};
    const TCHAR* Labels[] = {TEXT("触发"),TEXT("修饰"),TEXT("条件"),TEXT("目标"),TEXT("行为")};
    auto Label = [&](const FString& V, float X, float Y, float Width, float Size = 17, L Ink = Paper)
    {
        const bool Heading = Size>=19 && (Ink==Gold || Ink==Hall::Cream || Ink==Paper);
        Text(V,X*Kx,Y*Kx,Size*Kx,Ink,Width*Kx,Heading,{1,1},1.5f*Kx);
    };
    auto Plate = [&](float X, float Y, float Width, float Height, L Fill, L Border)
    {
        if (Height>400) Board(X*Kx,Y*Kx,Width*Kx,Height*Kx);
        else Frame(X*Kx,Y*Kx,Width*Kx,Height*Kx,Fill,Border,7);
    };
    auto Tap = [&](float X, float Y, float Width, float Height, E Op, int32 Value)
    {
        Hit(X*Kx,Y*Kx,Width*Kx,Height*Kx,A::EditAI,int32(Op),Value);
    };
    auto Btn = [&](const FString& V, float X, float Y, float Width, float Height, E Op,
                   int32 Value = 0, bool Active = false, bool Bright = false)
    {
        const auto Before = H.Hits.Num();
        Button(V,X*Kx,Y*Kx,Width*Kx,Height*Kx,A::EditAI,int32(Op),Active,FMath::RoundToInt(16*Kx),Bright);
        if (H.Hits.Num() > Before) H.Hits.Last().InlineLink = Value;
    };
    HallScene(70*Kx);
    Plank(0,674*Kx,W,B-674*Kx);
    if (UI.TowerKind)
    {
        const auto* Route = G.TowerRoutes.FindByPredicate([&](const FTowerRoute& R) { return R.Kind == UI.TowerKind; });
        if (!Route) return;
        const auto& Root = G.Towers[Route->Base];
        const auto& Table = Book.Table(K::Target);
        const auto& Draft = UI.TowerDraft;
        const auto* Selected = Table.Rows.Find(Draft.Id);
        const bool Ready = Book.ValidTowerTarget(Draft);
        Btn(TEXT("返回"), 24, 18, 108, 46, E::Back);
        Label(TEXT("防御塔 AI 目标"), 667, 40, 500, 27, Gold);
        Plate(24, 82, 408, 570, Panel, Edge);
        // Make room for the full route without shrinking the target labels.
        const int32 FormCount = 3 + Route->Branches.Num();
        const float Lift = 14.f * FMath::Max(0, FormCount - 6);
        Art(TowerIcon(Root), 152*Kx, 99*Kx, 152*Kx, (146-Lift)*Kx);
        Label(Root->GetStringField(TEXT("name")), 228, 271-Lift, 350, 24, Gold);
        Label(TEXT("同种塔的所有等级和分支共用一个目标"), 228, 307-Lift, 370, 16, Dim);
        Plate(43, 333-Lift, 370, 62, Deep, Ready ? Gold : Edge);
        Label(UI.TowerLabel(Book, Draft), 228, 364-Lift, 348, 20, Ready ? Green : Paper);
        if (Selected && !Selected->Params.IsEmpty())
        {
            const auto& Values = Selected->Params[0].Options;
            // A fourth row would overlap the fallback targeting hint.
            const int32 Columns = Values.Num() == 4 ? 2 : Values.Num() > 9 ? 5 : 3;
            const float Step = 378.f / Columns;
            for (int32 I = 0; I < Values.Num(); ++I)
            {
                const int32 Value = Values[I];
                FString Caption = UI.ParamLabel(Book, K::Target, Draft, 0, Value);
                if (Draft.Id == 6 || Draft.Id == 7) Caption += TEXT("%");
                Btn(Caption, 43 + (I % Columns)*Step, 418-Lift + 52*(I / Columns), Step - 8, 44, E::Value, Value, Draft.A == Value);
            }
        }
        else
        {
            Label(TEXT("默认目标"), 228, 421-Lift, 350, 17, Gold);
            const float Step = FMath::Min(29.f, (142+Lift)/(FormCount-1));
            const int32 BaseForms[] = {Route->Base, Route->Second, Route->Third};
            for (int32 I = 0; I < FormCount; ++I)
            {
                const int32 At = I < 3 ? BaseForms[I] : Route->Branches[I-3];
                const float Y = 453-Lift + I*Step;
                const auto& Tower = G.Towers[At];
                const FAIRef Seek{Tower->GetIntegerField(TEXT("seek"))};
                Label(Tower->GetStringField(TEXT("name")), 126, Y, 158, 16, Dim);
                Label(UI.TowerLabel(Book, Seek), 305, Y, 201, 16);
            }
        }
        Label(TEXT("没有符合条件的目标时，按当前等级的默认目标攻击"), 228, 619, 380, 15, Dim);

        Board(450*Kx,82*Kx,860*Kx,570*Kx,true);
        float Top = 99;
        for (const auto& Section : UI.Sections(Book))
        {
            Art(TEXT("common/lobby/target"), 474*Kx, Top*Kx, 26*Kx, 26*Kx);
            const FString Heading = Table.Groups.FindRef(Section.Group);
            Label(Heading,567,Top+13,127,18,Hall::Brown);
            Box(644*Kx,(Top+13)*Kx,639*Kx,Kx,RGB(0xc49150));
            Top += 40;
            for (int32 I = 0; I < Section.Ids.Num(); ++I)
            {
                const int32 Id = Section.Ids[I];
                const FString Caption = UI.TowerLabel(Book, Id == Draft.Id ? Draft : FAIRef{Id});
                Btn(Caption, 473 + 274*(I%3), Top + 62*(I/3), 264, 52, E::Install, Id, Id == Draft.Id);
            }
            Top += 62 * FMath::DivideAndRoundUp(Section.Ids.Num(), 3) + 14;
        }
        Label(TEXT("只攻击射程内的敌兵和敌方防御塔"),228,712,396,17,Hall::Cream);
        Btn(TEXT("恢复默认"), 891, 686, 172, 52, E::Default);
        if (Ready)
            Btn(TEXT("保存并应用"), 1080, 686, 230, 52, E::Equip, 0, false, true);
        else
        {
            Plate(1080, 686, 230, 52, Deep, Edge);
            Label(Selected ? TEXT("请选择参数") : TEXT("请选择目标"), 1195, 712, 215, 17, Dim);
        }
        return;
    }
    const auto& CardInfo = G.Cards[H.Inspect];
    if (UI.Sandbox)
    {
        Btn(TEXT("返回编排"),18,14,102,44,E::Back);
        Label(TEXT("沙盘模拟"),205,35,150,24,Gold);
        Label(CardInfo.Name + TEXT("   /   ") + CardInfo.Job,382,36,206,18);
        const auto& Sim = *UI.Sandbox;
        const auto& Cases = UI.Scenarios->GetArrayField(TEXT("presets"));
        const auto& Scene = Cases[UI.Preset]->AsObject();
        const auto* Hero = Sim.Soldier(UI.Focus);
        Label(Scene->GetStringField(TEXT("name")),614,36,220,20,Blue);
        Label(FString::Printf(TEXT("%.1f / %.0f 秒"),Sim.Tick * BattleTime::Step, UI.Duration * BattleTime::Step),846,36,180,17);
        Btn(UI.Paused ? TEXT("继续") : TEXT("暂停"),958,14,108,44,E::Pause);
        Btn(TEXT("单步"),1078,14,108,44,E::Next);
        Btn(TEXT("重来"),1198,14,112,44,E::Restart,0,true);
        Board(18*Kx,91*Kx,890*Kx,636*Kx);
        const int32 CommandRows=FMath::DivideAndRoundUp(Sim.Commands[0].Num(),CommandColumns);
        const float Aspect = Sim.RTS() ? 1.f : .78f;
        const float Step = FMath::Min(820.f/(Sim.Cols+.5f), (560.f-44*CommandRows)/(Sim.Rows*Aspect));
        const float Dy = Step*Aspect;
        auto Center = [&](int32 At)
        {
            const int32 R = At / Sim.Cols;
            return FVector2D(463 + (At % Sim.Cols + (Sim.RTS() ? .5f : (R & 1)*.5f+.25f) - Sim.Cols*.5f)*Step,
                             404-22*CommandRows + (R - (Sim.Rows - 1)*.5f)*Dy);
        };
        for (int32 I = 0; I < Sim.Tiles.Num(); ++I)
        {
            const auto& Tile = Sim.Tiles[I];
            const auto Q = Center(I);
            const bool Mine = Tile.Side == 0;
            Plate(Q.X-Step*.48,Q.Y-Dy*.47,Step*.96,Dy*.94,Mine ? RGB(0x1c344b) : RGB(0x462337),
                  Mine ? RGB(0x305476) : RGB(0x703447));
            if (Tile.Site != ESite::Empty)
            {
                const TCHAR* Names[] = {TEXT(""),TEXT("主城"),TEXT("金矿"),TEXT("兵营"),TEXT("塔")};
                Label(Names[int32(Tile.Site)],Q.X,Q.Y,Step-6,16,Mine ? Blue : Red);
            }
        }
        for (const auto& V : Sim.Army)
        {
            auto Q = Center(V.Cell);
            if (V.Next >= 0)
                Q = FMath::Lerp(Q,Center(V.Next),float(V.Progress));
            const bool Focused = V.Serial == UI.Focus;
            const float Radius = Step * (Sim.RTS() ? float(Sim.BodyRadius(V))/Sim.GridScale : (Focused ? .205f : .166f));
            if (Sim.RTS())
            {
                const auto D = Sim.FeetXY(V)-Sim.CenterXY(V.Cell);
                Q+=FVector2D(D.X*Step,D.Y*Dy)/Sim.GridScale;
            }
            else
            {
                Q.X += (V.Side ? 1 : -1)*Step*.21f;
                Q.Y += (V.Slot%3-1)*Dy*.16f;
            }
            const auto& Info = Sim.Cards[V.Card];
            const L Ink = Focused ? Gold : V.Side ? Red : Blue;
            Box((Q.X-Radius)*Kx,(Q.Y-Radius)*Kx,2*Radius*Kx,2*Radius*Kx,Ink,Radius*Kx);
            Label(Info.Name.Replace(TEXT("沙盘"),TEXT("")).Left(1),Q.X,Q.Y,Radius*1.7f,Radius*1.25f,Deep);
            Box((Q.X-Radius)*Kx,(Q.Y+Radius+2)*Kx,Radius*2*Kx,3*Kx,Deep);
            Box((Q.X-Radius)*Kx,(Q.Y+Radius+2)*Kx,Radius*2*Kx*FMath::Clamp(float(V.HP/Sim.MaxHP(V)),0.f,1.f),3*Kx,Ink);
        }
        if (!CommandRows)
            Label(TEXT("我方     ·     金色为当前兵种     ·     敌方"),464,699,814,16,Dim);
        else
            for (int32 I=0; I<Sim.Commands[0].Num(); ++I)
            {
                const auto& Name=Sim.Commands[0][I];
                const bool On=Sim.ActiveCommands[0].Contains(Name);
                const int32 Row=I/CommandColumns;
                const int32 Count=FMath::Min(CommandColumns,Sim.Commands[0].Num()-Row*CommandColumns);
                Btn(Name+(On?TEXT("  开"):TEXT("  关")),464-86*Count+172*(I%CommandColumns),674-46*Row,164,42,E::ToggleCommand,I,On);
            }
        Plate(922,91,394,636,Panel,Edge);
        Label(TEXT("对战预设"),1119,121,350,19,Gold);
        for (int32 I = 0; I < Cases.Num(); ++I)
            Btn(Cases[I]->AsObject()->GetStringField(TEXT("name")),935+185*(I%2),148+45*(I/2),178,39,E::Scenario,I,I==UI.Preset);
        Label(Scene->GetStringField(TEXT("tip")),1119,438,350,15,Dim);
        Label(!Hero ? TEXT("当前兵种阵亡") : Sim.Tick >= UI.Duration || Sim.Winner != -2 ? TEXT("模拟结束") :
              FString::Printf(TEXT("%s    生命 %.0f"),*CardInfo.Name,double(Hero->HP)),1119,480,350,18,Gold);
        const float Pitch = FMath::Clamp(208.f/FMath::Max(1,UI.Matches.Num()),26.f,40.f);
        auto& Results = H.AITemplates;
        BeginList(Results,936*Kx,506*Kx,365*Kx,208*Kx,Pitch*Kx,UI.Matches.Num()*Pitch*Kx);
        for (int32 I = 0; I < UI.Matches.Num(); ++I)
        {
            const auto& R = UI.Draft.Rules[I];
            const bool On = Hero && Hero->AI.Current == I;
            const float Y = 506+Pitch*I-Results.Offset/Kx, Mid = Y+(Pitch-4)*.5f;
            Plate(936,Y,365,Pitch-4,On ? Raised : Deep,On ? Blue : Edge);
            Label(FString::Printf(TEXT("%d   %s"),I+1,*UI.Label(Book,K::Action,R.Actions[0])),1060,Mid,222,15,On ? Blue : Paper);
            Label(R.Complete ? FString::Printf(TEXT("命中 %d 次"),UI.Matches[I]) : TEXT("未补全"),1247,Mid,102,15,R.Complete ? Green : Red);
        }
        EndList();
        return;
    }

    // The editor uses a common 1334 x 750 canvas inside the safe game viewport.
    const L Cream = Hall::Cream, Muted = RGB(0xbad4e4), Rim = RGB(0x6086a5);
    const L Fills[] = {RGB(0xa05715),RGB(0x8036b5),RGB(0x185d9e),RGB(0xb53922),RGB(0x2a792d)};
    const TCHAR* Icons[] = {TEXT("common/lobby/trigger"),TEXT("common/lobby/modifier"),TEXT("common/lobby/condition"),
                           TEXT("common/lobby/target"),TEXT("common/lobby/action")};
    const auto& Rules = UI.Draft.Rules;
    const auto& Table = Book.Table(UI.Block);
    const int32 Category = int32(UI.Block);
    auto Fill = [&](float X,float Y,float Width,float Height,L Ink,float Radius=0)
    {
        Box(X*Kx,Y*Kx,Width*Kx,Height*Kx,Ink,Radius*Kx);
    };
    auto Pic = [&](const FString& Path,float X,float Y,float Size,float Alpha=1)
    {
        Art(Path,X*Kx,Y*Kx,Size*Kx,Size*Kx,true,RGB(0xffffff,Alpha));
    };
    auto Surface = [&](float X,float Y,float Width,float Height,L Border,L Top,L Bottom,float Radius=5.f,float Stroke=1.f)
    {
        Fill(X-1,Y,Width+2,Height+2,Hall::Ink,Radius+1);
        Fill(X,Y,Width,Height,Border,Radius);
        Gradient((X+Stroke)*Kx,(Y+Stroke)*Kx,(Width-2*Stroke)*Kx,(Height-2*Stroke)*Kx,Top,Bottom,FMath::Max(0.f,Radius-Stroke)*Kx);
        if (Height>24) Fill(X+Radius,Y+Stroke,Width-2*Radius,1,RGB(0xfff1cd,.32f));
    };
    auto Line = [&](float X,float Y,float X2,float Y2,L Ink,float Thickness=1.6f)
    {
        TArray<FVector2f> Points{{0,0},{(X2-X)*S*Kx,(Y2-Y)*S*Kx}};
        Draw::MakeLines(List,++Z,Rect(X*Kx,Y*Kx,1,1),Points,ESlateDrawEffect::None,Ink,true,Thickness*Kx*S);
    };
    auto Chevron = [&](float X,float Y,float Dy,L Ink)
    {
        Line(X-5,Y-Dy,X,Y+Dy,Ink,2);
        Line(X,Y+Dy,X+5,Y-Dy,Ink,2);
    };
    auto Cross = [&](float X,float Y,L Ink)
    {
        Line(X-4,Y-4,X+4,Y+4,Ink);
        Line(X-4,Y+4,X+4,Y-4,Ink);
    };
    auto Question = [&](float X,float Y,int32 Topic,float D=22)
    {
        Fill(X-D/2,Y-D/2,D,D,RGB(0xedaa40),D*.5);
        Fill(X-D/2+1,Y-D/2+1,D-2,D-2,Hall::Navy,D*.5);
        Label(TEXT("?"),X,Y,D,D*.72,Cream);
        Tap(X-D/2-4,Y-D/2-4,D+8,D+8,E::Help,Topic);
    };
    auto Metal = [&](float X,float Y,float Width,float Height,bool Emphasis=false)
    {
        const bool Hover = !Mobile && FBox2D({X,Y},{X+Width,Y+Height}).IsInside(H.Pointer/Kx);
        Cap(X*Kx,Y*Kx,Width*Kx,Height*Kx,Emphasis ? EFinish::Selected : EFinish::Blue,Hover);
    };
    auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    auto Length = [&](const FString& Value,float Size)
    {
        return float(Measure->Measure(FStringView(Value), FontFor(Size*Kx)).X/(Pixels*Kx));
    };
    const FString& Title = UI.Name;
    // Header and footer remain outside both scroll regions.

    Metal(19,14,45,42);
    Line(34,35,48,35,Cream,3); Line(33,35,40,28,Cream,3); Line(33,35,40,42,Cream,3);
    Tap(19,14,45,42,E::Back,0);
    Label(TEXT("AI 编排"),125,35,105,27,Gold);
    Question(197,35,0,23);
    const float TitleW = FMath::Min(310.f,Length(Title,20));
    Label(Title,657,35,TitleW+1,20,Cream);
    Tap(635-TitleW*.5,10,TitleW+65,50,E::Rename,0);
    const float Pen = 673+TitleW*.5f;
    Line(Pen,40,Pen+10,30,Gold,4);
    Line(Pen-2,42,Pen+1,41,Gold,1.6);
    for (int Sign : {-1,1})
    {
        const float X = 667+Sign*(TitleW*.5f+38);
        Fill(X-(Sign<0 ? 80 : 0),35,80,1,RGB(0x836a51));
        Line(X-3,35,X,32,Gold); Line(X,32,X+3,35,Gold); Line(X+3,35,X,38,Gold); Line(X,38,X-3,35,Gold);
    }
    Pic(Hall::Job(CardInfo.JobId),1042,16,37);
    const auto Form = CardInfo.LobbyForm(H.InspectForm);
    Label(CardInfo.DisplayName(Form),1120,26,83,17,Gold);
    StarRow(CardInfo,CardInfo.Advanced,1120*Kx,47*Kx,14*Kx);
    Fill(1169,16,1,38,Rim);
    Metal(1187,14,128,42,true);
    Pic(TEXT("common/lobby/stack"),1198,23,24);
    Label(TEXT("载入模板"),1267,35,81,16,Cream);
    Tap(1187,14,128,42,E::Library,0);

    {
        const bool On = !UI.Undo.IsEmpty();
        const L Color = On ? Paper : RGB(0x94a5b5);
        Metal(19,692,90,40);
        Line(33,710,47,710,Color,2.2);
        Line(47,710,47,718,Color,2.2);
        Line(33,710,38,705,Color,2.2); Line(33,710,38,715,Color,2.2);
        Label(TEXT("撤销"),77,712,45,16,Color);
        if (On) Tap(19,692,90,40,E::Undo,0);
    }
    if (UI.Dirty) Label(TEXT("有未保存的修改"),184,712,150,14,Muted);
    Question(922,712,-1,24);
    for (E Op : {E::Save,E::Equip})
    {
        const bool SaveTemplate = Op == E::Save;
        const float X = SaveTemplate ? 945 : 1137;
        Cap(X*Kx,688*Kx,178*Kx,49*Kx,SaveTemplate ? EFinish::Amber : EFinish::Green);
        Pic(SaveTemplate ? TEXT("common/lobby/book") : TEXT("common/lobby/check"),X+17,696,32);
        Text(SaveTemplate ? TEXT("保存为模板") : TEXT("保存并应用"),(X+102)*Kx,711*Kx,18*Kx,
             SaveTemplate ? Hall::Brown : Cream,120*Kx,!SaveTemplate,{1,1},2*Kx);
        Tap(X,688,178,49,Op,SaveTemplate ? 0 : -1);
    }
    const float Left = 18, Right = 748, TopY = 84, BottomY = 660;
    for (float X : {Left,Right})
    {
        const float Width = X == Left ? 714 : 568;
        Board(X*Kx,TopY*Kx,Width*Kx,(BottomY-TopY)*Kx,X==Right);
        if (X==Right)
            Gradient((X+9)*Kx,93*Kx,(Width-18)*Kx,48*Kx,Hall::Lake,Hall::Navy,5*Kx);
        Fill(X+12,139,Width-24,2,Hall::Brass);
    }
    Pic(TEXT("common/lobby/book"),761,99,27);
    Label(TEXT("指令库"),824,112,66,19,Cream);
    Label(TEXT("规则链"),91,112,66,19,Cream);
    for (int J=0;J<2;++J)
    {
        const float X = 35+J*7, Y = 114-J*6;
        Fill(X,Y-6,11,12,Gold,5); Fill(X+2,Y-4,7,8,RGB(0x332c47),4);
    }
    Line(41,115,49,108,Gold,2.5);
    const int32 RuleLimit = UI.RuleLimit();
    const bool Full = Rules.Num() >= RuleLimit;
    Label(FString::Printf(TEXT("%d / %d"),Rules.Num(),RuleLimit),158,112,62,16,Gold);
    Chevron(522,110,UI.Folded?2.f:-2.f,Dim); Chevron(522,116,UI.Folded?2.f:-2.f,Dim);
    Label(UI.Folded ? TEXT("展开选中") : TEXT("全部收起"),564,112,71,15,Dim);
    Tap(507,93,95,39,E::Fold,0);
    Metal(612,96,105,33,true);
    Label(Full ? TEXT("规则已满") : TEXT("+ 添加规则"),664,112,96,15,Gold);
    Tap(612,96,105,33,E::Add,0);
    #include "ZAIChain.inl"
    #include "ZAIPalette.inl"
    #include "ZAIDialog.inl"
}
