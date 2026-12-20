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
    const L Inks[] = {RGB(0xffc45b),RGB(0xc5a2ff),RGB(0x78bdff),RGB(0xff8b76),RGB(0x8ce698)};
    const TCHAR* Labels[] = {TEXT("触发"),TEXT("修饰"),TEXT("条件"),TEXT("目标"),TEXT("行为")};
    auto Label = [&](const FString& V, float X, float Y, float Width, float Size = 17, L Ink = Paper)
    {
        Text(V, X*Kx, Y*Kx, Size*Kx, Ink, Width*Kx);
    };
    auto Plate = [&](float X, float Y, float Width, float Height, L Fill, L Border)
    {
        Frame(X*Kx, Y*Kx, Width*Kx, Height*Kx, Fill, Border, 7);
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
    Gradient(0,0,W,B,RGB(0x221d38),RGB(0x0e0b19));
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
            const int32 Columns = Values.Num() == 4 ? 2 : 3;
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

        Plate(450, 82, 860, 570, Panel, Edge);
        float Top = 99;
        for (const auto& Section : UI.Sections(Book))
        {
            Art(TEXT("textures/ui_ai/ic_tgt"), 474*Kx, Top*Kx, 26*Kx, 26*Kx);
            const FString Heading = Table.Groups.FindRef(Section.Group);
            Label(Heading, 567, Top + 13, 127, 18, Gold);
            Box(644*Kx, (Top+13)*Kx, 639*Kx, Kx, Edge);
            Top += 40;
            for (int32 I = 0; I < Section.Ids.Num(); ++I)
            {
                const int32 Id = Section.Ids[I];
                const FString Caption = UI.TowerLabel(Book, Id == Draft.Id ? Draft : FAIRef{Id});
                Btn(Caption, 473 + 274*(I%3), Top + 62*(I/3), 264, 52, E::Install, Id, Id == Draft.Id);
            }
            Top += 62 * FMath::DivideAndRoundUp(Section.Ids.Num(), 3) + 14;
        }
        Label(TEXT("只攻击射程内的敌兵和敌方防御塔"), 228, 694, 396, 17, Dim);
        Btn(TEXT("恢复默认"), 891, 670, 172, 52, E::Default);
        if (Ready)
            Btn(TEXT("保存并应用"), 1080, 670, 230, 52, E::Equip, 0, false, true);
        else
        {
            Plate(1080, 670, 230, 52, Deep, Edge);
            Label(Selected ? TEXT("请选择参数") : TEXT("请选择目标"), 1195, 696, 215, 17, Dim);
        }
        return;
    }
    const auto& CardInfo = G.Cards[H.Inspect];
    if (UI.Sandbox)
    {
        Box(0,0,W,73*Kx,Deep);
        Box(0,72*Kx,W,Kx,Edge);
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
        Plate(18,91,890,636,Deep,Edge);
        const float Step = FMath::Min(820.f/(Sim.Cols+.5f), 560.f/(Sim.Rows*.78f));
        const float Dy = Step*.78f;
        auto Center = [&](int32 At)
        {
            const int32 R = At / Sim.Cols;
            return FVector2D(463 + (At % Sim.Cols + (R & 1)*.5f - Sim.Cols*.5f + .25f)*Step,
                             404 + (R - (Sim.Rows - 1)*.5f)*Dy);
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
                Q = FMath::Lerp(Q,Center(V.Next),V.Progress);
            const bool Focused = V.Serial == UI.Focus;
            const float Radius = Step * (Focused ? .205f : .166f);
            Q.X += (V.Side ? 1 : -1)*Step*.21f;
            Q.Y += (V.Slot%3-1)*Dy*.16f;
            const auto& Info = Sim.Cards[V.Card];
            const L Ink = Focused ? Gold : V.Side ? Red : Blue;
            Box((Q.X-Radius)*Kx,(Q.Y-Radius)*Kx,2*Radius*Kx,2*Radius*Kx,Ink,Radius*Kx);
            Label(Info.Name.Replace(TEXT("沙盘"),TEXT("")).Left(1),Q.X,Q.Y,Radius*1.7f,Radius*1.25f,Deep);
            Box((Q.X-Radius)*Kx,(Q.Y+Radius+2)*Kx,Radius*2*Kx,3*Kx,Deep);
            Box((Q.X-Radius)*Kx,(Q.Y+Radius+2)*Kx,Radius*2*Kx*FMath::Clamp(V.HP/Sim.MaxHP(V),0.f,1.f),3*Kx,Ink);
        }
        Label(TEXT("我方     ·     金色为当前兵种     ·     敌方"),464,699,814,16,Dim);
        Plate(922,91,394,636,Panel,Edge);
        Label(TEXT("对战预设"),1119,121,350,19,Gold);
        for (int32 I = 0; I < Cases.Num(); ++I)
            Btn(Cases[I]->AsObject()->GetStringField(TEXT("name")),935+185*(I%2),148+45*(I/2),178,39,E::Scenario,I,I==UI.Preset);
        Label(Scene->GetStringField(TEXT("tip")),1119,438,350,15,Dim);
        Label(!Hero ? TEXT("当前兵种阵亡") : Sim.Tick >= UI.Duration || Sim.Winner != -2 ? TEXT("模拟结束") :
              FString::Printf(TEXT("%s    生命 %.0f"),*CardInfo.Name,Hero->HP),1119,480,350,18,Gold);
        for (int32 I = 0; I < UI.Matches.Num(); ++I)
        {
            const auto& R = UI.Draft.Rules[I];
            const bool On = Hero && Hero->AI.Current == I;
            Plate(936,506+40*I,365,36,On ? Raised : Deep,On ? Blue : Edge);
            Label(FString::Printf(TEXT("%d   %s"),I+1,*UI.Label(Book,K::Action,R.Actions[0])),1060,524+40*I,222,15,On ? Blue : Paper);
            Label(R.Complete ? FString::Printf(TEXT("命中 %d 次"),UI.Matches[I]) : TEXT("未补全"),1247,524+40*I,102,15,R.Complete ? Green : Red);
        }
        return;
    }

    // The editor uses a common 1334 x 750 canvas inside the safe game viewport.
    const L Cream = RGB(0xffeac1), Muted = RGB(0xaba1bf), Rim = RGB(0x625576);
    const L Fills[] = {RGB(0x51371d),RGB(0x402957),RGB(0x203959),RGB(0x522a2a),RGB(0x1e4334)};
    const TCHAR* Icons[] = {TEXT("textures/ui_ai/ic_trig"),TEXT("textures/ui_ai/ic_dec"),TEXT("textures/ui_ai/ic_cond"),
                           TEXT("textures/ui_ai/ic_tgt"),TEXT("textures/ui_ai/ic_act")};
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
        Fill(X,Y,Width,Height,Border,Radius);
        Gradient((X+Stroke)*Kx,(Y+Stroke)*Kx,(Width-2*Stroke)*Kx,(Height-2*Stroke)*Kx,Top,Bottom,(Radius-Stroke)*Kx);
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
        Fill(X-D/2,Y-D/2,D,D,RGB(0xae916b),D*.5);
        Fill(X-D/2+1,Y-D/2+1,D-2,D-2,RGB(0x261f36),D*.5);
        Label(TEXT("?"),X,Y,D,D*.72,Cream);
        Tap(X-D/2-4,Y-D/2-4,D+8,D+8,E::Help,Topic);
    };
    auto Metal = [&](float X,float Y,float Width,float Height,bool Emphasis=false)
    {
        const bool Hover = !Mobile && FBox2D({X,Y},{X+Width,Y+Height}).IsInside(H.Pointer/Kx);
        Surface(X,Y,Width,Height,Emphasis ? RGB(0xb79461) : Hover ? Dim : Rim,
                Hover ? RGB(0x514663) : RGB(0x423959), RGB(0x272139));
    };
    auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    auto Length = [&](const FString& Value,float Size)
    {
        return float(Measure->Measure(FStringView(Value), FontFor(Size*Kx)).X/(Pixels*Kx));
    };
    const FString& Title = UI.Name;
    // Header and footer remain outside both scroll regions.
    Gradient(0,0,W,70*Kx,RGB(0x352d48),RGB(0x1b172b));
    Fill(0,69,1334,1.4,RGB(0xb08c52));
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
    Pic(FString::Printf(TEXT("card_hd/icons/career_%d"), CardInfo.JobId),1042,16,37);
    const auto Form = CardInfo.LobbyForm(H.InspectForm);
    Label(CardInfo.DisplayName(Form),1120,26,83,17,Gold);
    StarRow(CardInfo,CardInfo.Advanced,1120*Kx,47*Kx,14*Kx);
    Fill(1169,16,1,38,Rim);
    Metal(1187,14,128,42,true);
    Pic(TEXT("card_hd/icons/cards"),1198,23,24);
    Label(TEXT("载入模板"),1267,35,81,16,Cream);
    Tap(1187,14,128,42,E::Library,0);
    Gradient(0,674*Kx,W,B-674*Kx,RGB(0x2b243f),RGB(0x181526));
    Fill(0,674,1334,1.4,RGB(0xb08c52));
    for (int J=0;J<2;++J)
    {
        const float X = 19 + 103*J;
        const bool On = J ? !UI.Redo.IsEmpty() : !UI.Undo.IsEmpty();
        const L Color = On ? Paper : RGB(0x867b98);
        Metal(X,692,90,40);
        const float Dir = J ? -1 : 1, Ax = X + 20 - Dir*6;
        Line(Ax,710,Ax+Dir*14,710,Color,2.2);
        Line(Ax+Dir*14,710,Ax+Dir*14,718,Color,2.2);
        Line(Ax,710,Ax+Dir*5,705,Color,2.2); Line(Ax,710,Ax+Dir*5,715,Color,2.2);
        Label(J ? TEXT("重做") : TEXT("撤销"),X+58,712,45,16,Color);
        if (On) Tap(X,692,90,40,J ? E::Redo : E::Undo,0);
    }
    if (UI.Dirty) Label(TEXT("有未保存的修改"),287,712,150,14,Muted);
    Question(922,712,-1,24);
    for (E Op : {E::Save,E::Equip})
    {
        const bool SaveTemplate = Op == E::Save;
        const float X = SaveTemplate ? 945 : 1137;
        Art(SaveTemplate ? TEXT("textures/ui_ai/btn_purple") : TEXT("textures/ui_ai/btn_teal"),X*Kx,688*Kx,178*Kx,49*Kx,false);
        if (SaveTemplate)
        {
            Fill(X+28,703,14,15,Paper,1); Fill(X+30,705,10,11,RGB(0x62379c));
            Fill(X+32,707,14,15,Paper,1); Fill(X+34,709,10,11,RGB(0x62379c));
        }
        else
        {
            Line(X+28,712,X+34,718,Paper,2.7); Line(X+34,718,X+46,705,Paper,2.7);
        }
        Label(SaveTemplate ? TEXT("保存为模板") : TEXT("保存并应用"),X+102,712,118,18,Paper);
        Tap(X,688,178,49,Op,SaveTemplate ? 0 : -1);
    }
    const float Left = 18, Right = 748, TopY = 84, BottomY = 660;
    for (float X : {Left,Right})
    {
        const float Width = X == Left ? 714 : 568;
        Surface(X,TopY,Width,BottomY-TopY,Rim,RGB(0x272237),RGB(0x1c192b),7);
        Gradient((X+1)*Kx,85*Kx,(Width-2)*Kx,54*Kx,RGB(0x362f4b),RGB(0x2b253e),5*Kx);
        Fill(X+1,139,Width-2,1,Rim);
    }
    Pic(TEXT("card_hd/icons/property_3"),762,101,23);
    Label(TEXT("指令库"),824,112,66,19,Cream);
    Label(TEXT("规则链"),91,112,66,19,Cream);
    for (int J=0;J<2;++J)
    {
        const float X = 35+J*7, Y = 114-J*6;
        Fill(X,Y-6,11,12,Gold,5); Fill(X+2,Y-4,7,8,RGB(0x332c47),4);
    }
    Line(41,115,49,108,Gold,2.5);
    Label(FString::Printf(TEXT("%d / 5"),Rules.Num()),151,112,47,16,Gold);
    Chevron(522,110,UI.Folded?2.f:-2.f,Dim); Chevron(522,116,UI.Folded?2.f:-2.f,Dim);
    Label(UI.Folded ? TEXT("展开选中") : TEXT("全部收起"),564,112,71,15,Dim);
    Tap(507,93,95,39,E::Fold,0);
    Metal(612,96,105,33,true);
    Label(Rules.Num()==5 ? TEXT("规则已满") : TEXT("+ 添加规则"),664,112,96,15,Gold);
    Tap(612,96,105,33,E::Add,0);
    #include "ZAIChain.inl"
    #include "ZAIPalette.inl"
    #include "ZAIDialog.inl"
}
