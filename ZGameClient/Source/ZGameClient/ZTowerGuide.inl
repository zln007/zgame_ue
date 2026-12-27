// Yellow rims indicate selection only. All tower routes have the same palette.
namespace TowerUI
{
const L Ink = RGB(0x131625), Line = RGB(0x42485e), Silver = RGB(0xbec7da), Path = RGB(0xc1cde1);

struct FSkillRange
{
    int32 Radius;
    const TCHAR* Label;
};

FSkillRange SkillRange(const FBattle& G, const FTile& T)
{
    if (T.Site == ESite::Tower && !T.Garrisoned() && T.HP > 0)
    {
        if (const auto* Snipe = G.TowerStats[T.Tower].Skill(3013))
            return {Snipe->CastRange(G.Towers[T.Tower]->GetIntegerField(TEXT("range"))), TEXT("狙杀射程")};
        if (const auto* Wail = G.TowerStats[T.Tower].Skill(3069))
            return {int32(Wail->Param[0]), TEXT("恐惧范围")};
    }
    return {G.TowerAuraRadius(T), TEXT("光环范围")};
}

FString Ability(const FRow& Tower, int32 Slot, const TCHAR* Field)
{
    const auto& Skills = Tower->GetArrayField(TEXT("abilities"));
    return Skills.IsValidIndex(Slot) ? Skills[Slot]->AsObject()->GetStringField(Field) : FString();
}

const TCHAR* AbilityRole(const FTowerStats& Stats, int32 Slot)
{
    if (!Slot) return TEXT("特性");
    if (Stats.Portal()) return TEXT("指令");
    const auto& Skill = Stats.Skills[Slot - 1];
    return Skill.Cooldown > 0 || Skill.Id == 3024 || Skill.Id == 3066 ? TEXT("主动") : TEXT("被动");
}

FString AbilityDetail(const FRow& Tower, const FTowerStats& Stats, int32 Slot)
{
    if (!Slot && Stats.Skill(3024)) return TEXT("直线激光取代普通炮击，只命中地面和空中的敌军。");
    return Ability(Tower, Slot, TEXT("detail"));
}

const TCHAR* AttackPattern(const FRow& Tower, bool Laser)
{
    const int32 Splash = Tower->GetIntegerField(TEXT("splash"));
    return Laser ? TEXT("直线贯穿") : Splash == 2 ? TEXT("范围溅射") : Splash == 1 ? TEXT("整格") : TEXT("单体");
}

const TCHAR* AttackType(const FRow& Tower)
{
    for (const auto& Tag : Tower->GetArrayField(TEXT("damageTypes")))
    {
        switch (DamageKindFromTag(Tag->AsNumber()))
        {
        case EDamageKind::Physical: return TEXT("物理");
        case EDamageKind::Magic: return TEXT("魔法");
        case EDamageKind::Siege: return TEXT("攻城");
        default: break;
        }
    }
    return TEXT("—");
}
}

void FPaint::TowerText(const FString& Body, const FTowerAbility& Ability, float X, float Y, float Width, float Height, float Size)
{
    auto Lines = Wrap(Body, Ability.Spans, Width - 8, Size);
    while (Size > 13 && Lines.Num() * Size * 1.36f > Height)
        Lines = Wrap(Body, Ability.Spans, Width - 8, --Size);
    const float LineH = Size * 1.36f;
    float Mid = Y + (Height - (Lines.Num() - 1) * LineH) * .5f;
    for (const auto& Row : Lines)
    {
        float Pen = X;
        for (const auto& Run : Row.Runs)
        {
            TowerRun(Run, Ability, Pen, Mid - LineH * .5f, Size, LineH);
            Pen += Run.Width;
        }
        Mid += LineH;
    }
}

void FPaint::TowerGuide(float X, float Y, float Width)
{
    using namespace TowerUI;
    if (G.TowerRoutes.IsEmpty()) return;
    const auto& Set = H.TowerPresets[H.Preset];
    const int32 Selected = FMath::Clamp(H.TowerPage, 0, G.TowerRoutes.Num() - 1);
    const auto& Route = G.TowerRoutes[Selected];
    const auto& Root = G.Towers[Route.Base];
    const int32 Focus = G.Towers.IsValidIndex(H.TowerForm) &&
        G.Towers[H.TowerForm]->GetIntegerField(TEXT("kind")) == Route.Kind ? H.TowerForm : INDEX_NONE;
    const int32 Slot = H.ChosenTowerSlot, At = Set.Find(Route.Kind);
    const float K = Mobile ? .70f : 1.f;
    const float Right = X + Width, Top = Y + (Mobile ? 55 : 64), Bottom = B - 14;
    const float Rail = Width * .177f, Left = X + Rail + 16*K, Wide = Right - Left;

    TGuardValue<bool> HighlightNumbers(GoldNumbers, true);

    // Selecting a destination never mutates the loadout, even when all slots are full.
    if (HandRules::Enabled)
    {
        const float SlotW = Mobile ? 167 : 220;
        const float SlotsX = Right - SlotW * HandRules::MaxTowerSlots;
        Text(FString::Printf(TEXT("出战防御塔   %d / %d"), Set.Count(), HandRules::MaxTowerSlots),
             SlotsX-112*K, Y+25, Mobile ? 16 : 20, Paper, 202*K);
        for (int32 I = 0; I < HandRules::MaxTowerSlots; ++I)
        {
            const float SX = SlotsX + SlotW * I + 6, SW = SlotW - 7;
            const int32 Base = G.TowerRoot(Set.Kinds[I]);
            const bool Active = Slot == I;
            Hit(SX, Y+2, SW, 46, A::TowerSlot, I);
            const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
            Frame(SX, Y+2, SW, 46, Active ? Hall::Lake : Ink, Active ? Gold : Hover ? Silver : Line);
            const float CX = SX + SW * .54f;
            if (Base >= 0) Art(TowerIcon(G.Towers[Base]), SX+6, Y+5, 40, 40);
            Text(Base < 0 ? TEXT("空位") : G.Towers[Base]->GetStringField(TEXT("name")),
                 CX, Y+25, Mobile ? 16 : 19, Active ? Gold : Base < 0 ? Silver : Paper, SW-80);
            if (Active)
            {
                TArray<FVector2f> Tick{{-7*S,0}, {-2*S,5*S}, {8*S,-6*S}};
                Draw::MakeLines(List, ++Z, Rect(SX+SW-19, Y+25, 1, 1), Tick, ESlateDrawEffect::None, Gold, true, 2.5f*S);
            }
        }
    }

    // The roster's left list is shared by mutually exclusive card and tower panes.
    auto& Scroll = H.Candidates;
    const float ListTop = Top + 74*K;
    const float ListHeight = Bottom - (HandRules::Enabled ? 106.f : 12.f)*K - ListTop;
    // Leave the next name visible as a cue to scroll.
    const float RowH = ListHeight / (G.TowerRoutes.Num() > 5 ? 5.55f : 5.f);
    const bool FromLobby = Scroll.Step == 0 && Selected > 0;
    Board(X,Top,Rail,Bottom-Top);
    Text(TEXT("防御塔图鉴"), X+95*K, Top+37*K, Mobile ? 18 : 24, Paper, 160*K);
    Text(FString::Printf(TEXT("%d 种"), G.TowerRoutes.Num()), X+Rail-47*K, Top+37*K, Mobile ? 15 : 18, Silver, 72*K);
    BeginList(Scroll, X+3, ListTop, Rail-12, ListHeight, RowH, G.TowerRoutes.Num()*RowH);
    if (FromLobby) Scroll.Move((Selected+1)*RowH - ListHeight);
    const int32 FirstRow = FMath::FloorToInt(Scroll.Offset / RowH);
    for (int32 I = FirstRow; I < G.TowerRoutes.Num(); ++I)
    {
        const float RowTop = ListTop + I*RowH - Scroll.Offset;
        if (RowTop >= ListTop + ListHeight) break;
        const auto& Choice = G.TowerRoutes[I];
        const auto& Row = G.Towers[Choice.Base];
        const float CY = RowTop + RowH*.5f;
        const bool Active = I == Selected;
        Hit(X+3, RowTop, Rail-12, RowH, A::TowerPage, I);
        const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
        if (Active)
            Frame(X+6, RowTop+4, Rail-18, RowH-8, Hall::Lake, Gold);
        else if (Hover)
            Box(X+6, RowTop+4, Rail-18, RowH-8, RGB(0x212639), 6);
        const float Size = FMath::Min(RowH-20*K, 106*K);
        const bool Locked = HandRules::Enabled && !G.TowerAllowed(Choice.Kind,H.CastlePresets[H.Preset]);
        Art(TowerIcon(Row), X+16*K, CY-Size/2, Size, Size,true,Locked ? RGB(0x868696) : L::White);
        if (Locked) Art(TEXT("common/lobby/lock"),X+12*K,CY+Size*.16f,36*K,36*K);
        const float TX = X+Rail*.666f;
        const int32 Race = Row->GetIntegerField(TEXT("race"));
        const FString RaceName = Locked ? FString(TEXT("需"))+CastleName(ECastleRace(Race)) :
            Race ? H.CandidateRaces.FindRef(Race) : TEXT("通用");
        Text(Row->GetStringField(TEXT("name")), TX, CY-20*K, Mobile ? 19 : 25, Active ? Gold : Paper, Rail*.51f);
        const float RaceY = CY+20*K, Badge = Mobile ? 20.f : 26.f;
        const float Prefix = Race && !Locked ? Badge+6*K : 0.f;
        const float NameW = Text(RaceName, TX+Prefix/2, RaceY, Mobile ? 14 : 18, Silver, Rail*.52f-Prefix);
        if (Prefix>0)
            Art(Hall::Race(Race),
                TX-(NameW+Prefix)/2, RaceY-Badge/2, Badge, Badge);
        Box(X+14*K, CY+RowH*.5f, Rail-28*K, 1, Line);
    }
    EndList();
    Box(X+12*K, ListTop+ListHeight, Rail-24*K, 1, Line);
    if (HandRules::Enabled)
    {
        const auto& Quota = G.HandConfig.TowerQuota;
        Text(FString::Printf(TEXT("同种限 %d 座   共限 %d 座"), G.HandConfig.TowerKindLimits.FindRef(Route.Kind), Quota.Limit),
             X+Rail/2, Bottom-68*K, Mobile ? 15 : 19, Paper, Rail-24);
        Text(FString::Printf(TEXT("每种开局 %d   每 %g 秒补 1"), Quota.Opening, Quota.Interval*BattleTime::Step),
             X+Rail/2, Bottom-33*K, Mobile ? 14 : 17, Silver, Rail-24);
    }

    const float HeaderH = 86*K, Mid = Top+HeaderH/2;
    const float FlowTop = Top+HeaderH, FlowEnd = Bottom-280*K;
    Board(Left,Top,Wide,Bottom-Top);
    const float TitleX = Left + 164*K;
    Text(Root->GetStringField(TEXT("name")) + TEXT(" · 升级路线"), TitleX, Mid, Mobile ? 21 : 29, Paper, 288*K);
    const float AILeft = Right - (HandRules::Enabled ? 444 : 260)*K;
    if (G.TowerStats[Route.Base].Portal())
        Text(TEXT("敌后投兵 · 无普攻"), AILeft+114*K, Mid, Mobile ? 15 : 19, Gold, 220*K);
    else
    {
        const auto* Ref = G.TowerTargets[0].Find(Route.Kind);
        Button({}, AILeft, Mid-34*K, 229*K, 68*K, A::EditAI, int32(EAIEdit::OpenTower));
        H.Hits.Last().InlineLink = Route.Kind;
        Text(TEXT("AI 目标"), AILeft+114*K, Mid-14*K, Mobile ? 14 : 17, Silver);
        const auto& Preview = Focus == INDEX_NONE ? Root : G.Towers[Focus];
        const FAIRef Target = Ref ? *Ref : FAIRef{Preview->GetIntegerField(TEXT("seek"))};
        Text(H.AIEditor.TowerLabel(G.AI, Target), AILeft+114*K, Mid+13*K, Mobile ? 15 : 19, Paper, 210*K);
    }
    if (HandRules::Enabled)
    {
        const bool Picking = Slot != INDEX_NONE;
        const int32 Old = Picking ? G.TowerRoot(Set.Kinds[Slot]) : INDEX_NONE;
        const bool Remove = Picking && Slot == At;
        const float AX = Right-195*K, AY = Mid-34*K;
        FString Prompt;
        if (!G.TowerAllowed(Route.Kind,H.CastlePresets[H.Preset]))
        {
            Prompt=FString(TEXT("当前 · "))+CastleName(H.CastlePresets[H.Preset]);
            const auto Required=ECastleRace(Root->GetIntegerField(TEXT("race")));
            Cap(AX,AY,174*K,68*K,EFinish::Dimmed);
            Art(TEXT("common/lobby/lock"),AX+7*K,Mid-15*K,30*K,30*K);
            Text(FString(TEXT("需"))+CastleName(Required),AX+102*K,Mid,20*K,Hall::Cream,128*K,true);
        }
        else if (Picking)
        {
            const FString Current = Old < 0 ? TEXT("空位") : G.Towers[Old]->GetStringField(TEXT("name"));
            Prompt = FString::Printf(TEXT("已选第 %d 槽  ·  %s"), Slot+1, *Current);
            if (!Remove && Old >= 0)
            {
                const FString Candidate = Root->GetStringField(TEXT("name"));
                Prompt = At >= 0 ? FString::Printf(TEXT("互换 %s 和 %s"), *Current, *Candidate) :
                                   FString::Printf(TEXT("将 %s 换为 %s"), *Current, *Candidate);
            }
            const TCHAR* Label = Remove ? TEXT("卸下") : At >= 0 ? (Old >= 0 ? TEXT("互换") : TEXT("移入")) :
                                 Old >= 0 ? TEXT("替换") : TEXT("装备");
            Button(Label, AX, AY, 174*K, 68*K, Remove ? A::RemoveTower : A::ApplyTower, Route.Kind,
                   false, Mobile ? 18 : 22, !Remove);
        }
        else if (At < 0 && Set.Find(0) >= 0)
            Button(TEXT("装备"), AX, AY, 174*K, 68*K, A::ApplyTower, Route.Kind, false, Mobile ? 17 : 22, true);
        else
        {
            Prompt = TEXT("点选上方槽位可替换");
            Text(At >= 0 ? TEXT("已装备") : TEXT("未装备"), AX+87*K, Mid, Mobile ? 17 : 22, Silver, 166*K);
        }
        Text(Prompt, (TitleX+148*K+AILeft)/2, Mid, Mobile ? 15 : 20, Picking ? Gold : Silver, AILeft-TitleX-180*K);
    }

    // The backdrop and hit targets stay still when the detail panel opens.
    Cover(TEXT("common/lobby/vista"),Left+13,FlowTop,Wide-26,Bottom-FlowTop-14);
    Gradient(Left+13,FlowTop,Wide-26,Bottom-FlowTop-14,RGB(0x152941,.69f),RGB(0x11243a,.93f));
    Box(Left+2, FlowTop, Wide-4, 1.5f, Line);
    const float ForkTop = FlowTop+70*K, ForkH = FlowEnd-18*K-ForkTop;
    const float Axis = ForkTop + ForkH/2;
    const float Pitch = Wide*.184f, Start = Left+Wide*.09f;
    const float Split = Left+Wide*.593f, Radius = Pitch*.37f;
    auto Diamond = [&](float CX, float CY, float Extent, L Color)
    {
        FSlateRoundedBoxBrush Brush(L::White, 0.f);
        Draw::MakeRotatedBox(List, ++Z, Rect(CX-Extent/2, CY-Extent/2, Extent, Extent), &Brush,
                            ESlateDrawEffect::NoPixelSnapping, PI/4, TOptional<FVector2f>(),
                            FSlateDrawElement::RelativeToElement, Color);
    };
    auto Connect = [&](float From, float To, float CY)
    {
        Box(From, CY-1.5f*K, To-From-2*K, 3*K, Path);
        TArray<FVector2f> Chevron{{-11*K*S,-9*K*S}, {0,0}, {-11*K*S,9*K*S}};
        Draw::MakeLines(List, ++Z, Rect(To, CY, 1, 1), Chevron, ESlateDrawEffect::None, Path, true, 3*K*S);
    };
    auto Seal = [&](int32 Idx, float CX, float CY, float R, bool Hover)
    {
        const L Rim = Idx == Focus ? Gold : Hover ? Paper : RGB(0x8b9bb6);
        Box(CX-R, CY-R, R*2, R*2, Rim, R);
        const float Inset = Idx == Focus ? 4*K : 2*K;
        Box(CX-R+Inset, CY-R+Inset, 2*(R-Inset), 2*(R-Inset), RGB(0x13182a), R-Inset);
        Box(CX-R+8*K, CY-R+8*K, 2*R-16*K, 2*R-16*K, Hover ? RGB(0x465674) : RGB(0x2c374e), R-8*K);
        // Keep wide platforms inside the ring on hover. Align all three sentry bases.
        const int32 TowerId = G.Towers[Idx]->GetIntegerField(TEXT("id"));
        const bool Sentry = TowerId == 410 || TowerId == 420 || TowerId == 430;
        const float Fit = TowerId == 141 ? .94f : (TowerId == 142 || Sentry) ? .90f : 1.f;
        const float Size = R*(Hover ? 1.88f : 1.79f)*Fit;
        Art(TowerIcon(G.Towers[Idx]), CX-Size/2, CY-Size*(Sentry ? .54f : .5f), Size, Size);
    };
    auto Price = [&](float CX, float CY, int32 Amount)
    {
        Art(TEXT("card_hd/icons/coin"), CX-39*K, CY-13*K, 26*K, 26*K);
        Text(FString::FromInt(Amount), CX+14*K, CY, Mobile ? 17 : 22, Gold, 54*K);
    };
    auto Caption = [&](const FString& Label, float CX, float CY, float Gap, float Span)
    {
        Text(Label, CX, CY, Mobile ? 18 : 24, Paper, Gap*2-20*K);
        for (int32 Sign : {-1,1})
        {
            Box(CX+(Sign > 0 ? Gap : -Span), CY, Span-Gap, 1.5f, Line);
            Diamond(CX+Sign*Gap, CY, 7*K, Silver);
        }
    };
    const int32 BranchCount = Route.Branches.Num();
    Caption(TEXT("基础路线"), Start+Pitch, FlowTop+36*K, 82*K, 233*K);
    Caption(FString::Printf(TEXT("四级分支  ·  %d 选 1"), BranchCount),
            (Split+Right)/2, FlowTop+36*K, 138*K, 226*K);

    const int32 Indices[] = {Route.Base, Route.Second, Route.Third};
    const TCHAR* Levels[] = {TEXT("一级建造"), TEXT("二级升级"), TEXT("三级升级")};
    for (int32 I = 0; I < 3; ++I)
    {
        const auto& Row = G.Towers[Indices[I]];
        const float CX = Start+I*Pitch, CY = Axis+Radius;
        if (I) Connect(CX-Pitch+Radius+6*K, CX-Radius-7*K, Axis);
        const float Side = Pitch*.45f;
        Hit(CX-Side, Axis-Radius-52*K, 2*Side, 2*Radius+138*K, A::InspectTower, Indices[I]);
        const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
        Text(Levels[I], CX, Axis-Radius-35*K, Mobile ? 16 : 20, Silver, Side*2);
        Seal(Indices[I], CX, Axis, Radius, Hover);
        Text(Row->GetStringField(TEXT("name")), CX, CY+30*K, Mobile ? 19 : 25,
             Indices[I] == Focus ? Gold : Paper, Side*2);
        const int32 BasePrice = Row->GetIntegerField(TEXT("price"));
        Price(CX, CY+66*K, !I && HandRules::Enabled ?
            CastleTraits::BuildPrice(H.CastlePresets[H.Preset], BasePrice) : BasePrice);
    }

    // Up to three branches get individual arrows. Larger sets share a single
    // endpoint so adjacent columns cannot be mistaken for further upgrades.
    const int32 Columns = BranchCount <= 3 ? 1 : BranchCount == 4 ? 2 : 3;
    const int32 BranchRows = FMath::DivideAndRoundUp(BranchCount, Columns);
    const float ForkLeft = Split + (Columns == 1 ? 76 : 38)*K;
    const float CellW = (Right-16*K-ForkLeft) / Columns, CellH = ForkH / BranchRows;
    const float Junction = Start+2*Pitch+Radius+6*K;
    if (Columns == 1)
    {
        Box(Junction, Axis-1.5f*K, Split-Junction, 3*K, Path);
        Box(Split-1.5f*K, ForkTop+CellH/2, 3*K, ForkH-CellH, Path);
        for (int32 I = 0; I < BranchRows; ++I)
            Connect(Split-1.5f*K, ForkLeft-7*K, ForkTop+(I+.5f)*CellH);
        Diamond(Split, Axis, 18*K, Path);
        Diamond(Split, Axis, 10*K, Ink);
    }
    else
    {
        Connect(Junction, ForkLeft-8*K, Axis);
        Frame(ForkLeft, ForkTop, Columns*CellW, ForkH, RGB(0x13182a,.85f), Line, 10*K);
    }

    for (int32 I = 0; I < BranchCount; ++I)
    {
        const int32 Idx = Route.Branches[I];
        const auto& Row = G.Towers[Idx];
        const int32 GridRow = I / Columns, InRow = FMath::Min(Columns, BranchCount-GridRow*Columns);
        const float CellX = ForkLeft+(I%Columns + (Columns-InRow)*.5f)*CellW;
        const float CellY = ForkTop+GridRow*CellH;
        Hit(CellX, CellY, CellW, CellH, A::InspectTower, Idx);
        const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
        const L Color = Idx == Focus ? Gold : Paper;
        const float CY = CellY+CellH/2;
        if (Columns == 1)
        {
            const float R = FMath::Min(Radius, CellH*.43f);
            const float CX = CellX+CellW/2+R, Space = CellW-2*R-18*K;
            Seal(Idx, CellX+R, CY, R, Hover);
            Text(Row->GetStringField(TEXT("name")), CX, CY-38*K, Mobile ? 19 : 25, Color, Space);
            Text(Row->GetStringField(TEXT("tag")), CX, CY, Mobile ? 14 : 18, SkyBlue, Space);
            Price(CX, CY+38*K, Row->GetIntegerField(TEXT("price")));
        }
        else
        {
            const float CX = CellX+CellW/2, R = (CellH-76*K)/2;
            Seal(Idx, CX, CY-28*K, R, Hover);
            Text(Row->GetStringField(TEXT("name")), CX, CY+R-10*K, Mobile ? 16 : 21, Color, CellW-12*K);
            Price(CX, CY+R+18*K, Row->GetIntegerField(TEXT("price")));
        }
    }

    if (Focus == INDEX_NONE)
    {
        Caption(TEXT("点击防御塔查看属性和技能"), Left+Wide/2, FlowEnd+106*K, 182*K, 360*K);
        return;
    }
    TowerGuideDetails(Focus, Left, FlowEnd, Wide, Bottom-FlowEnd);
}

void FPaint::TowerGuideDetails(int32 Focus, float Left, float Top, float Width, float Height)
{
    using namespace TowerUI;
    const auto& Form = G.Towers[Focus];
    const auto& Specs = G.TowerStats[Focus];
    const float K = Mobile ? .70f : 1.f;
    const float StatsH = 100*K;
    Box(Left+2, Top, Width-4, Height-3, Ink);
    Box(Left+2, Top, Width-4, StatsH, RGB(0x1b2335));
    Box(Left+2, Top, Width-4, 1.5f, Line);
    Box(Left+2, Top+StatsH, Width-4, 1.5f, Line);

    const float NameW = Width*.21f;
    Text(Form->GetStringField(TEXT("name")), Left+NameW/2, Top+31*K, Mobile ? 18 : 25, Gold, NameW-24*K);
    Text(Form->GetStringField(TEXT("tag")), Left+NameW/2, Top+69*K, Mobile ? 14 : 18, SkyBlue, NameW-24*K);

    const float Start = Left+NameW, Unit = (Width-NameW)/6;
    auto Stat = [&](float Column, int32 LineIndex, const TCHAR* Label, const FString& Value)
    {
        const float X = Start + Column*Unit, Span = Column < 3 ? Unit : 1.5f*Unit;
        const float CY = Top+(32+36*LineIndex)*K, Size = Mobile ? 15 : 20;
        if (!LineIndex) Box(X, Top+17*K, 1, StatsH-34*K, Line);
        Text(Label, X+Span*.29f, CY, Size, Silver, Span*.45f);
        Text(Value, X+Span*.72f, CY, Size, Gold, Span*.45f);
    };
    const auto* Laser = Specs.Skill(3024);
    const int32 Attack = Form->GetIntegerField(TEXT("atk"));
    const double Speed = Form->GetNumberField(TEXT("atkSpeed"));
    if (Specs.Portal())
    {
        Stat(0, 0, TEXT("名额"), FString::FromInt(Specs.PortalCapacity()));
        Stat(0, 1, TEXT("生命"), FString::FromInt(Form->GetIntegerField(TEXT("hp"))));
        Stat(1, 0, TEXT("范围"), FString::Printf(TEXT("%d格"), Specs.PortalRadius()));
        Stat(1, 1, TEXT("防御"), FString::FromInt(Form->GetIntegerField(TEXT("defense"))));
        Stat(2, 0, TEXT("冷却"), FString::Printf(TEXT("%g秒"), double(Specs.Trait.Param[2])));
        Stat(2, 1, TEXT("工期"), FString::Printf(TEXT("%g秒"), double(Specs.Trait.Param[0])));
        Stat(3, 0, TEXT("可建区域"), TEXT("双方空地"));
        Stat(3, 1, TEXT("投放目标"), TEXT("我方兵牌"));
        Stat(4.5f, 0, TEXT("攻击方式"), TEXT("无普攻"));
        Stat(4.5f, 1, TEXT("传送指令"), Specs.Skill(3081) ? TEXT("兵牌") : Specs.Skill(3082) ? TEXT("防御塔") : TEXT("—"));
    }
    else
    {
        Stat(0, 0, TEXT("攻击"), FString::FromInt(Attack));
        Stat(0, 1, TEXT("生命"), FString::FromInt(Form->GetIntegerField(TEXT("hp"))));
        Stat(1, 0, TEXT("射程"), Laser ? TEXT("整排") : FString::Printf(TEXT("%g"), Form->GetNumberField(TEXT("range"))));
        Stat(1, 1, TEXT("防御"), FString::FromInt(Form->GetIntegerField(TEXT("defense"))));
        Stat(2, 0, TEXT("攻速"), Laser || Speed == 0 ? TEXT("—") : FString::Printf(TEXT("%g"), Speed));
        Stat(2, 1, TEXT("暴击"), FString::Printf(TEXT("%g%%"), Form->GetNumberField(TEXT("crit"))));
        Stat(3, 0, TEXT("攻击类型"), Specs.Skill(3071) ? TEXT("无伤害") : AttackType(Form));
        Stat(3, 1, TEXT("攻击目标"), Form->GetIntegerField(TEXT("target")) == 1 ? TEXT("地面") : TEXT("地面/空中"));
        Stat(4.5f, 0, TEXT("攻击方式"), AttackPattern(Form, Laser != nullptr));
        const double DPS = Attack * (Laser ? double(Laser->Param[1]) : Speed);
        Stat(4.5f, 1, Laser ? TEXT("发射秒伤") : TEXT("秒伤"), FString::Printf(TEXT("%g"), DPS));
    }

    const float TextX = Left+250*K, TextW = Width-270*K;
    const int32 Count = Form->GetArrayField(TEXT("abilities")).Num();
    const float SkillH = (Height-StatsH-4*K) / FMath::Max(1, Count);
    for (int32 I = 0; I < Count; ++I)
    {
        const float RowY = Top+StatsH+2*K+I*SkillH, CY = RowY+SkillH/2;
        if (I) Box(Left+16*K, RowY, Width-32*K, 1, Line);
        Text(AbilityRole(Specs, I), Left+63*K, CY, Mobile ? 13 : 16, Silver, 94*K);
        Text(Ability(Form,I,TEXT("name")), Left+175*K, CY, Mobile ? 17 : 21, Gold, 130*K);
        TowerText(AbilityDetail(Form, Specs, I), Specs.AbilityAt(I), TextX, RowY, TextW, SkillH, Mobile ? 15 : 19);
    }
}
