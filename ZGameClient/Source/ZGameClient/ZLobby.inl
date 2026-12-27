// Native lobby. The HUD owns every value, hit region and persistent choice.
void FPaint::LobbyHeader(float Rail,float Header)
{
    const float K=W/1920.f;
    HallScene(Header);
    Art(TEXT("common/lobby/logo"),14*K,2*K,236*K,Header-8*K);
    Box(266*K,Header*.19f,3*K,Header*.59f,RGB(0xe69754),2);
    const bool Home = H.Pane==AZBattleHUD::BattleLobby;
    Button(Home ? TEXT("卡牌军团") : TEXT("战场大厅"), W-248*K,14*K,220*K,54*K,
           A::Roster, Home ? 0 : AZBattleHUD::BattleLobby,false,23*K,true);
    Art(Home ? TEXT("common/lobby/stack") : TEXT("common/lobby/swords"),W-239*K,22*K,37*K,37*K);
    if (Home)
        Button(TEXT("对战回放"), W-1026*K,14*K,176*K,54*K,A::Replay,0,false,23*K);
    const auto Wallet = G.Data->GetObjectField(TEXT("wallet"));
    for (int32 J=0; J<2; ++J)
    {
        const float X=W-(604-174*J)*K;
        Frame(X,18*K,152*K,49*K,Hall::Ink,RGB(0xb17544),23*K);
        Art(J ? TEXT("common/lobby/gem") : TEXT("common/lobby/coin"),X-9*K,13*K,59*K,59*K);
        Text(FText::AsNumber(Wallet->GetIntegerField(J ? TEXT("gems") : TEXT("coins"))).ToString(),
            X+95*K,42*K,26*K,J ? RGB(0xf1ceff) : Gold,99*K,true);
    }
    const float Y=Header+19*K, Height=B-Y-28*K;
    const float Row=(Height-24*K)/(HandRules::Enabled ? 6.f : 4.f);
    Board(16*K,Y,Rail-37*K,Height);
    int32 N=0;
    auto Nav=[&](int32 Pane,const TCHAR* Title,const TCHAR* Icon)
    {
        const float X=27*K, Span=Rail-59*K, Top=Y+14*K+(N++)*Row;
        const bool On=H.Pane==Pane || (Pane==0 && (H.Pane==1 || H.Pane==AZBattleHUD::AddCardPane));
        if (On)
        {
            Text(Title,286*K+FCString::Strlen(Title)*19*K,Header*.46f,38*K,Hall::Cream,415*K,true,{1,1},3*K);
            Cap(X,Top,Span,Row-8*K,EFinish::Selected);
            Art(TEXT("common/lobby/gem4"),X+Span-15*K,Top+Row*.5f-14*K,29*K,29*K);
        }
        else
        {
            Plank(X,Top,Span,Row-8*K,11*K);
            if (!Mobile && FBox2D({X,Top},{X+Span,Top+Row}).IsInside(H.Pointer))
                Box(X,Top,Span,Row-8*K,RGB(0xffd98b,.18f),11*K);
        }
        const float Size=FMath::Min(85*K,Row*.55f);
        Art(Icon,X+(Span-Size)/2,Top+Row*.375f-Size/2,Size,Size);
        Text(Title,X+Span/2,Top+Row*.775f,24*K,Hall::Cream,Span-10*K,true,{1,1},2*K);
        Hit(X,Top,Span,Row-5*K,A::Roster,Pane);
    };
    Nav(AZBattleHUD::BattleLobby,TEXT("战场大厅"),TEXT("common/lobby/swords"));
    Nav(0,TEXT("卡牌军团"),TEXT("common/lobby/stack"));
    Nav(AZBattleHUD::AllCardsPane,TEXT("所有卡牌"),TEXT("common/lobby/book"));
    if (HandRules::Enabled)
    {
        Nav(AZBattleHUD::EquipmentPane,TEXT("装备卡牌"),TEXT("common/lobby/shield"));
        Nav(AZBattleHUD::SpecialPane,TEXT("特殊卡牌池"),TEXT("common/lobby/meteor"));
    }
    Nav(2,TEXT("防御塔"),TEXT("buildings/abbey/tower_110"));
}

void FPaint::CastleTraitLink(ECastleRace Race,float X,float Y,float Width,float Height,float K,bool Selected)
{
    const float Mid=X+Width*.5f-14*K, CY=Y+Height*.5f;
    const L Ink=Selected ? Gold : RGB(0x155b88);
    const float Line=Text(Hall::Trait(Race),Mid,CY,20*K,Ink,Width-42*K,Selected);
    Box(Mid-Line/2,CY+14*K,Line,1.5f*K,Ink);
    const float Info=Mid+Line/2+17*K;
    Box(Info-10*K,CY-10*K,20*K,20*K,Ink,10*K);
    Text(TEXT("i"),Info,CY-K,16*K,Selected ? Hall::Navy : L::White);
    Hit(X,Y,Width,Height,A::Tip,int32(Race));
}

void FPaint::CastlePanel(float X,float Y,float Width,float K)
{
    const auto Race=H.CastlePresets[H.Preset];
    const float Height=110*K, Mid=X+Width*.5f+10*K, CY=Y+Height*.5f;
    Hit(X,Y,Width,Height,A::CastleMenu);
    const bool Hover=!Mobile && H.Hits.Last().Contains(H.Pointer);
    Cap(X,Y,Width,Height,EFinish::Selected,Hover);
    Art(Hall::Castle(Race),X+12*K,Y+7*K,99*K,94*K);
    Text(CastleName(Race),Mid,Y+34*K,27*K,Hall::Cream,Width-207*K,true,{1,1},2*K);
    CastleTraitLink(Race,Mid-84*K,Y+56*K,168*K,44*K,K,true);

    const float Arrow=X+Width-48*K, Dy=(H.CastleMenuOpen ? -7 : 7)*K*S;
    Cap(Arrow-30*K,CY-29*K,60*K,56*K,EFinish::Amber,Hover);
    const TArray<FVector2f> Chevron{{-14*K*S,-Dy},{0,Dy},{14*K*S,-Dy}};
    Draw::MakeLines(List,++Z,Rect(Arrow,CY,1,1),Chevron,ESlateDrawEffect::None,Hall::Brown,true,6*K*S);
    if (!H.CastleMenuOpen && H.Tip==int32(Race))
        CastleBubble(X,Y+Height+16*K,Width,K,false);
}

void FPaint::CastleDropdown()
{
    const auto* Anchor=H.Hits.FindByPredicate([](const FZHit& Hit){ return Hit.Action==A::CastleMenu; });
    if (!Anchor) return;
    const float K=W/1920.f, X=Anchor->Min.X, Y=Anchor->Max.Y+9*K, Width=Anchor->Max.X-X;
    const auto Current=H.CastlePresets[H.Preset];
    const auto Options=MakeConstArrayView(CastleTraits::Races);
    // End in the gap below an equipment slot instead of leaving half a label exposed.
    const int32 VisibleRows=FMath::Min(Options.Num(),5);
    const int32 LastSlot=FMath::Min(VisibleRows,Equipment::EquippedCount)-1;
    const auto* Slot=H.Hits.FindByPredicate([&](const FZHit& Hit)
        { return Hit.Action==A::EquipmentSlot && Hit.Index==LastSlot; });
    const float Padding=9*K, View=Slot ? Slot->Max.Y+3*K-Y-2*Padding : VisibleRows*86*K;
    const float RowH=View/VisibleRows;
    const float Top=Y+Padding, Height=View+2*Padding;
    auto& Scroll=H.CastleOptions;
    if (!Scroll.Step)
        Scroll.Offset=FMath::Max(0.f,(Options.IndexOfByKey(Current)+1)*RowH-View);

    // Consume outside taps, including touches over equipment, tower slots and the play button.
    H.Hits.RemoveAll([](const FZHit& Hit){ return Hit.Action!=A::CastleMenu && Hit.Action!=A::Tip; });
    H.Hits.Insert(FZHit{{-W,-B},{2*W,2*B},A::CastleMenu,INDEX_NONE},0);
    Box(X-3*K,Y+5*K,Width+6*K,Height+3*K,RGB(0x201524,.6f),15*K);
    Frame(X,Y,Width,Height,Hall::Navy,Gold,13*K);
    Hit(X,Y,Width,Height,A::None);
    const float Left=X+Padding, RowW=Width-2*Padding-(Options.Num()>VisibleRows ? 6*K : 0);
    BeginList(Scroll,Left,Top,RowW,View,RowH,Options.Num()*RowH);
    float TipY=0;
    for (int32 I=0; I<Options.Num(); ++I)
    {
        const float RowY=Top+I*RowH-Scroll.Offset, CY=RowY+RowH*.5f;
        if (RowY+RowH<=Top || RowY>=Top+View) continue;
        const auto Race=Options[I];
        const bool On=Current==Race;
        Hit(Left,RowY,RowW,RowH,A::CastleRace,int32(Race));
        const bool Hover=!Mobile && H.Hits.Last().Contains(H.Pointer);
        if (On) Cap(Left,RowY+2*K,RowW,RowH-6*K,EFinish::Selected,Hover);
        else PaperTile(Left,RowY+2*K,RowW,RowH-6*K,Hover ? Gold : Hall::Brass,
                       Hover ? RGB(0xffedbe) : RGB(0xf6d999),2*K);
        Art(Hall::Castle(Race),Left+7*K,CY-36*K,77*K,72*K);
        Text(CastleName(Race),Left+148*K,CY,22*K,On ? Hall::Cream : Hall::Brown,125*K,On);
        CastleTraitLink(Race,Left+RowW-183*K,RowY+10*K,140*K,RowH-20*K,K,On);
        if (On) CheckSeal(Left+RowW-41*K,CY-16*K,32*K);
        if (H.Tip==int32(Race)) TipY=FMath::Clamp(CY,Top,Top+View);
    }
    EndList();
    if (TipY>0) CastleBubble(X-Width-16*K,TipY,Width,K,true);
}

void FPaint::CastleBubble(float X,float Y,float Width,float K,bool BesideMenu)
{
    const auto Race=ECastleRace(H.Tip);
    if (!CastleTraits::Valid(Race)) return;
    const bool Human=Race==ECastleRace::Human;
    const FString Body=Human
        ? FString::Printf(TEXT("新建一级常驻防御塔和金矿只需支付原价的 %d%%，不足 1 金的部分向上取整。"),
                         CastleTraits::BuildPrice(Race,100))
        : FString::Printf(TEXT("开战后每 %d 秒，在主城附近免费建造 1 座临时骷髅营，继承骷髅牌星级。"),
                         CastleTraits::CampInterval/BattleTime::Hz);
    const auto MainLines=Wrap(Body,{},Width-44*K,19*K);
    const auto MoreLines=Human
        ? Wrap(TEXT("建筑升级、兵营和合成箭塔不享受折扣。"),{},Width-44*K,17*K)
        : TArray<FLine>{};
    const float Gap=MoreLines.IsEmpty() ? 0.f : 16*K;
    const float Height=(75+MainLines.Num()*29+MoreLines.Num()*26)*K+Gap;
    const float Top=BesideMenu ? Y-Height*.5f : Y;
    const float PX=BesideMenu ? X+Width : X+Width*.5f+10*K;
    FSlateRoundedBoxBrush Pointer(L::White,0.f);
    Draw::MakeRotatedBox(List,++Z,Rect(PX-11*K,Y-10*K,22*K,22*K),&Pointer,ESlateDrawEffect::None,
                         PI/4,TOptional<FVector2f>(),FSlateDrawElement::RelativeToElement,Gold);
    Frame(X,Top,Width,Height,Hall::Navy,Gold,14*K);
    Hit(X,Top,Width,Height,A::None);
    Art(Hall::Castle(Race),X+19*K,Top+9*K,45*K,45*K);
    Text(Hall::Trait(Race),X+121*K,Top+31*K,24*K,Gold,108*K,true);
    Text(FString(CastleName(Race))+TEXT(" · 特性"),X+267*K,Top+33*K,16*K,RGB(0xaeddf8),161*K);
    Art(TEXT("common/lobby/close"),X+Width-47*K,Top+10*K,34*K,34*K);
    Hit(X+Width-60*K,Top,60*K,60*K,A::TipBack);
    float TY=Top+58*K;
    auto Lines=[&](const TArray<FLine>& Rows,float Font,float Step)
    {
        for (const auto& Line : Rows)
        {
            float LX=X+22*K;
            for (const auto& Run : Line.Runs)
            {
                DrawRun(Run,{},LX,TY,Font*K,Step*K);
                LX+=Run.Width;
            }
            TY+=Step*K;
        }
    };
    Lines(MainLines,19,29);
    if (!MoreLines.IsEmpty())
    {
        Box(X+20*K,TY+Gap*.5f,Width-40*K,1,Hall::Rim);
        TY+=Gap;
        Lines(MoreLines,17,26);
    }
}

void FPaint::EmptyCardSlot(float X,float Y,float Width,float Height)
{
    Hit(X,Y,Width,Height,A::Roster,AZBattleHUD::AddCardPane);
    const bool Hover=!Mobile && H.Hits.Last().Contains(H.Pointer);
    Frame(X,Y,Width,Height,Hover ? RGB(0x284f70) : RGB(0x172d43),Hover ? Gold : Hall::Rim,9);
    const float Size=Width*.34f, Mid=X+Width*.5f;
    Art(TEXT("common/lobby/plus"),Mid-Size*.5f,Y+Height*.42f-Size*.5f,Size,Size);
    Text(TEXT("上阵"),Mid,Y+Height*.65f,Width*.17f,Hover ? Gold : RGB(0xb1d4e6),Width-8,true);
}

void FPaint::BattleLobby(float X,float Y,float Width)
{
    const float K=W/1920.f, Gap=20*K, Top=Y+72*K, End=B-28*K;
    const auto& Deck=H.EditingDeck();
    const float Step=(Width-49*K)/DeckSize, CH=176*K;
    Text(FString::Printf(TEXT("已选 %d / %d"),Deck.Num(),DeckSize),X+Width-97*K,Y+43*K,
         20*K,RGB(0xc5e4f4),147*K);
    for (int32 I=0; I<DeckSize; ++I)
    {
        const float Lft=X+30*K+Step*I, CW=Step-11*K;
        if (!Deck.IsValidIndex(I))
        {
            EmptyCardSlot(Lft,Top,CW,CH);
            continue;
        }
        Card(Deck[I],Lft,Top,CW,CH,false);
        Hit(Lft,Top,CW,CH,A::Slot,I);
    }
    const auto Selected=G.Maps[H.MapIndex];
    const float MapY=Y+294*K;
    Board(X,MapY,Width,End-MapY);
    Art(TEXT("common/lobby/swords"),X+31*K,MapY+22*K,47*K,47*K);
    Text(TEXT("选择战场"),X+153*K,MapY+45*K,30*K,Gold,139*K,true,{1,1},2*K);
    Text(Selected->GetStringField(TEXT("name")),X+Width-128*K,MapY+45*K,20*K,RGB(0xbde1ff),188*K);
    Box(X+30*K,MapY+78*K,Width-60*K,2*K,Hall::Rim);
    const float Column=(Width-46*K)/3, CardW=Column-Gap;
    const float RowH=(End-MapY-106*K)/FMath::Max(1,FMath::DivideAndRoundUp(G.Maps.Num(),3));
    for (int32 I=G.Maps.Num()-1; I>=0; --I)
    {
        const auto M=G.Maps[I];
        const int32 Index=G.Maps.Num()-1-I, Id=M->GetIntegerField(TEXT("id"));
        int32 Cols=M->GetIntegerField(TEXT("cols")), Rows=M->GetIntegerField(TEXT("rows"));
        if (!M->GetBoolField(TEXT("horizontal"))) Swap(Cols,Rows);
        const float XX=X+33*K+Column*(Index%3), YY=MapY+99*K+(Index/3)*RowH;
        const float Height=RowH-Gap, Picture=Height-66*K;
        Hit(XX,YY,CardW,Height,A::SelectMap,I);
        const bool On=I==H.MapIndex, Hover=!Mobile && H.Hits.Last().Contains(H.Pointer);
        if (On) Box(XX-5*K,YY-5*K,CardW+10*K,Height+10*K,RGB(0xffa826),19*K);
        Box(XX,YY+5*K,CardW,Height,Hall::Ink,14*K);
        Box(XX,YY,CardW,Height,On||Hover ? RGB(0xffef91) : Hall::Ink,14*K);
        Gradient(XX+4*K,YY+4*K,CardW-8*K,Height-8*K,On ? Gold : RGB(0xf2bc64),On ? Gold : RGB(0xb67b40),11*K);
        const float Lft=XX+8*K, IW=CardW-16*K;
        const TCHAR* Scene=Hall::MapArt(Id);
        Cover(Scene ? Scene : TEXT("common/lobby/vista"),Lft,YY+8*K,IW,Picture);
        if (Id==101)
            Art(Hall::Castle(ECastleRace::Human),Lft+IW*.5f,YY+8*K+Picture*.12f,IW*.48f,Picture*.88f);
        if (On) CheckSeal(XX+CardW-64*K,YY+17*K,47*K);
        const float Base=YY+Picture+8*K;
        Box(Lft,Base,IW,3*K,Hall::Ink);
        Gradient(Lft,Base+3*K,IW,47*K,On ? RGB(0x479bd1) : RGB(0x87542b),On ? RGB(0x194c86) : RGB(0x542e24),4*K);
        Text(FString::Printf(TEXT("%s    %d × %d"),*M->GetStringField(TEXT("name")),Cols,Rows),
             XX+CardW*.5f,Base+26*K,23*K,Hall::Cream,IW-14*K,true,{1,1},2*K);
    }

    const float Side=X+Width+Gap, SideW=W-Side-21*K, Mid=Side+SideW/2;
    Board(Side,Y,SideW,End-Y,true);
    const float Pad=32*K, Left=Side+Pad, Inner=SideW-2*Pad;
    if (HandRules::Enabled)
    {
        auto Heading=[&](const TCHAR* Icon,const TCHAR* Label,float CY)
        {
            Art(Icon,Left,CY-19*K,39*K,38*K);
            Text(Label,Left+48*K+FCString::Strlen(Label)*13*K,CY,26*K,Hall::Brown);
        };
        Heading(TEXT("common/lobby/crown"),TEXT("出战主城"),Y+49*K);
        Heading(TEXT("common/lobby/shield"),TEXT("出战装备"),Y+232*K);
        if (H.EquipmentSets[H.Preset].HasGMRanks())
            Text(TEXT("GM 局不计战绩"),Left+Inner-79*K,Y+232*K,18*K,Hall::EquipmentInk[5],158*K);
        EquipmentCards(Left,Y+264*K,Inner,331*K,true);
        const auto& Towers=H.TowerPresets[H.Preset];
        const float TitleY=Y+632*K, SlotY=Y+663*K, SlotH=127*K;
        const float StepX=(Inner+12*K)/HandRules::MaxTowerSlots, SW=StepX-12*K;
        Heading(TEXT("buildings/abbey/tower_110"),TEXT("出战防御塔"),TitleY);
        if (H.TowerNotice && H.NoticeTime>0)
            Text(H.Notice,Left+Inner*.62f,TitleY,16*K,RGB(0x9c331d),Inner*.36f);
        Text(FString::Printf(TEXT("%d / %d"),Towers.Count(),HandRules::MaxTowerSlots),
             Left+Inner-38*K,TitleY,23*K,Hall::Brown,72*K);
        for (int32 I=0; I<HandRules::MaxTowerSlots; ++I)
        {
            const float SX=Left+I*StepX;
            const int32 Base=G.TowerRoot(Towers.Kinds[I]);
            Hit(SX,SlotY,SW,SlotH,A::LobbyTowerSlot,I);
            const bool Hover=!Mobile && H.Hits.Last().Contains(H.Pointer);
            if (Base>=0)
            {
                PaperTile(SX,SlotY,SW,SlotH,Hover ? Hall::Brass : RGB(0xc59858),RGB(0xf5dfac),2*K);
                const auto& Tower=G.Towers[Base];
                Art(TowerIcon(Tower),SX+6*K,SlotY+7*K,SW-12*K,82*K);
                Text(Tower->GetStringField(TEXT("name")),SX+SW/2,SlotY+105*K,19*K,Hall::Brown,SW-8);
            }
            else
            {
                EmptyTile(SX,SlotY,SW,SlotH);
                Art(TEXT("common/lobby/plus"),SX+SW/2-20*K,SlotY+24*K,40*K,40*K);
                Text(TEXT("选择塔"),SX+SW/2,SlotY+91*K,19*K,Hall::Ochre,SW-8);
            }
        }
    }
    else Text(TEXT("建造模式"),Mid,Y+72*K,30*K,Hall::Brown);
    const FString Castle=HandRules::Enabled ? FString(TEXT("    ·    "))+CastleName(H.CastlePresets[H.ActivePreset]) : FString();
    const FString Group=H.Preset==H.ActivePreset ? FString() : FString::Printf(TEXT("出战卡组 %d    ·    "),H.ActivePreset+1);
    Text(Group+Selected->GetStringField(TEXT("name"))+Castle,Mid,End-121*K,19*K,Hall::Brown,Inner);
    Button(H.StartingBattle() ? TEXT("正在进入") : TEXT("开始游戏"),Left,End-99*K,Inner,67*K,A::Play,0,false,31*K,true);
    if (HandRules::Enabled) CastlePanel(Left,Y+84*K,Inner,K);
}

void FPaint::CardFront(const FCard& C,EUnitForm Form,float X,float Y,float Width,float Height,
                       bool Tagged,bool ComparingCard,float Age)
{
    const bool Small=Width<135, Advanced=C.LobbyForm(Form)==EUnitForm::Advanced;
    const float Mid=X+Width*.5f, Inset=Width*.051f, Inner=Width-2*Inset, UnitX=X+Inset;
    const float StripY=Y+Height*(Small ? .572f : .576f);
    const float BarY=Y+Height*(Small ? .681f : .697f), BarH=Height*(Small ? .087f : .084f);
    const float StripH=BarY-StripY, TagPad=Height*.014f;
    const float PlateY=BarY+BarH+Height*.028f, PlateH=Y+Height-PlateY;
    const L Rim=C.Rank==4 ? RGB(0xffcd35) : Grade[C.Rank];
    Box(X,Y+3,Width,Height,Hall::Ink,9);
    Box(X,Y,Width,Height,Hall::Ink,9);
    Gradient(X+2,Y+2,Width-4,Height-4,FMath::Lerp(Rim,L::White,.24f),Rim,7);
    Box(UnitX-1.5f,Y+Inset-2,Inner+3,PlateY-Y-Inset+2,Hall::Ink,4);
    // The illustration ends at a flat edge. The feet, the progress meter and the status never share a row.
    const float Top=Y+Inset, PhotoH=StripY-Top;
    Cover(Hall::Background(C,C.Portrait(true,0,Form)),UnitX,Top,Inner,PhotoH,.72f);
    Unit(C,UnitX,Top+PhotoH*.035f,Inner,PhotoH*.965f,EUnitView::Card,0,Form);
    Box(UnitX,StripY,Inner,StripH,RGB(0x271d2e));
    const float TagW=Tagged ? Inner*.36f : 0.f;
    const float Star=FMath::Min((Inner-TagW)*.209f,StripH*.78f);
    StarRow(C,C.Advanced,Mid-TagW*.5f,(StripY+BarY)*.5f,Star,Age);
    if (Tagged)
    {
        const float CX=UnitX+Inner-TagW*.5f;
        Gradient(CX-TagW/2,StripY+TagPad,TagW-3,StripH-2*TagPad,RGB(0x609c32),RGB(0x305429),5);
        Text(H.Preset==H.ActivePreset ? TEXT("出战中") : TEXT("本组中"),CX-1,(StripY+BarY)*.5f,
             Width*.079f,Hall::Cream,TagW-6,true);
    }
    const bool Max=C.Stars>=4;
    const int32 Cost=Max ? 0 : C.Costs[C.Stars-1];
    const float Fill=Cost>0 ? FMath::Clamp(float(C.Shards)/Cost,0.f,1.f) : 1.f;
    Gradient(UnitX+1,BarY,Fill*(Inner-2),BarH,
             C.Advanced ? RGB(0xd797ff) : Max ? Gold : RGB(0xb7fa4b),
             C.Advanced ? RGB(0x872cc0) : Max ? RGB(0xef8214) : RGB(0x4d9f16),1);
    const FString Progress=GrayCard ? TEXT("未突破") : C.Advanced ? TEXT("已突破") :
        Max ? (C.CanAdvance() ? TEXT("可突破") : TEXT("材料不足")) : FString::Printf(TEXT("%d/%d"),C.Shards,Cost);
    Text(Progress,Mid,BarY+BarH*.42f,BarH*.68f,L::White,Inner-3,true);
    Gradient(X+2,PlateY,Width-4,PlateH-2,Advanced ? RGB(0x503054) : RGB(0xfff1bf),
             Advanced ? RGB(0x2c1936) : RGB(0xf3c777),4);
    Text(C.DisplayName(Form),Mid,PlateY+PlateH*.30f,PlateH*.42f,
         ComparingCard ? Rim : Advanced ? Gold : Hall::Brown,Width-9,ComparingCard);
    Text(C.Race+TEXT(" · ")+C.Job,Mid,PlateY+PlateH*.73f,PlateH*.31f,
         Advanced ? Hall::Cream : Hall::Ochre,Width-10);
    const float D=Width*.222f;
    for (int32 J : {0,1})
    {
        const float Left=J ? X+Width-D+1 : X-1;
        Box(Left,Y-1,D,D,Hall::Ink,D*.38f);
        Gradient(Left+1.6f,Y+.6f,D-3.2f,D-3.2f,Rim,Hall::Navy,D*.33f);
        Art(J ? Hall::Job(C.JobId) : FString(Hall::Race(C.RaceId)),Left+D*.1f,Y+D*.06f,D*.8f,D*.8f);
    }
    const float Jewel=Width*(C.Rank==4 ? .19f : .115f);
    if (C.Rank<=4)
        Art(C.Rank==4 ? FString(TEXT("common/lobby/crown")) : FString::Printf(TEXT("common/lobby/gem%d"),C.Rank),
            Mid-Jewel/2,Y-Jewel*.28f,Jewel,Jewel);
}
