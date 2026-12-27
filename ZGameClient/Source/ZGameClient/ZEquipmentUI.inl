// Shared by the battle lobby, equipment catalog and battle bar.
static_assert(UE_ARRAY_COUNT(RankName) == UE_ARRAY_COUNT(Grade));
static_assert(Equipment::RankCount + 1 == UE_ARRAY_COUNT(Grade));

const TCHAR* SlotLabel(int32 Slot) { return Slot ? TEXT("被动") : TEXT("主动"); }
L SlotInk(int32 Slot) { return Slot ? Blue : Gold; }
const L DualFill = RGB(0x7742b3);

TArray<FPaint::FLine> FPaint::EquipmentLines(const FString& Text, float Width, float Size, const Equipment::FBuffTip* Tip, int32 SetId)
{
    TArray<FCardSpan, TInlineAllocator<2>> Words;
    if (SetId == Equipment::UndeadCourt)
    {
        const int32 Start = Text.Find(TEXT("范围"));
        if (Start != INDEX_NONE)
            Words.Add({Start, Start+2, EquipmentLinks.Add({BannerRangeTip, nullptr})});
    }
    for (const auto& [Id, Buff] : G.Buffs)
    {
        const bool Override = Tip && Tip->Id == Id;
        const FString& Word = Override ? Tip->Word : Buff.Name;
        const FString& Detail = Override ? Tip->Detail : Buff.Detail;
        if (Detail.IsEmpty() || Word.IsEmpty()) continue;
        for (int32 Cursor = 0; Cursor < Text.Len();)
        {
            const int32 Start = Text.Find(Word, ESearchCase::CaseSensitive, ESearchDir::FromStart, Cursor);
            if (Start == INDEX_NONE) break;
            Cursor = Start + Word.Len();
            // The item and its set can contain the same buff. Each occurrence needs its own anchor.
            Words.Add({Start, Cursor, EquipmentLinks.Add({Id, &Detail})});
        }
    }
    Words.Sort([](const FCardSpan& A, const FCardSpan& B) { return A.Start < B.Start; });
    return Wrap(Text, Words, Width, Size);
}

void FPaint::EquipmentRun(const FRun& Run, float Left, float Top, float Size, float Step)
{
    if (EquipmentLinks.IsValidIndex(Run.Link))
        DrawLinkedRun(Run, Left, Top, Size, Step, EquipmentLinks[Run.Link].Id,
                      EquipmentLinks[Run.Link].Id == BannerRangeTip ? Green : Blue);
    else
        DrawRun(Run, {}, Left, Top, Size, Step);
}

void FPaint::SetLink(int32 Id, float X, float Y, float Width, float Size)
{
    const auto& Bonus = G.EquipmentBuffs[Id];
    Text(Bonus.Name, X, Y, Size, Green, Width, true);
    Hit(X - Width / 2, Y - Size * .94f, Width, Size * 1.88f, A::SetLink, Id);
}

void FPaint::SetDialog()
{
    const auto& Bonus = G.EquipmentBuffs[H.SetTip];
    const bool Active = Bonus.Complete(H.EquipmentSets[H.Preset]);
    const float K = Mobile ? .8f : 1.f, Mid = W / 2, Width = 794*K, Height = 472*K;
    const float X = Mid - Width / 2, Y = (B - Height) / 2;
    H.Hits.Reset();
    EquipmentLinks.Reset();
    Box(-W, -B, W * 3, B * 3, RGB(0x06040f, .81f));
    Hit(-W, -B, W * 3, B * 3, A::SetLink);
    Frame(X, Y, Width, Height, Panel, Gold, 14);
    Hit(X, Y, Width, Height, A::None);
    Text(Bonus.Name, Mid, Y + 52*K, 34*K, Gold, Width - 300*K, true);
    Button(TEXT("关闭"), X + Width - 124*K, Y + 28*K, 96*K, 48*K, A::SetLink, 0, false, 20*K);
    ColoredLine({{TEXT("套装效果"), Paper}, {Active ? TEXT("已激活") : TEXT("集齐后激活"), Active ? Green : Dim}},
                Mid, Y + 102*K, 22*K, Width - 80*K);
    const float Step = (Width - 56*K) / Bonus.Members.Num();
    for (int32 I = 0; I < Bonus.Members.Num(); ++I)
    {
        const int32 Id = Bonus.Members[I];
        const float Left = X + 28*K + I*Step, CX = Left + Step / 2, Top = Y + 141*K;
        const bool Hover = !Mobile && FBox2D({Left + 5*K, Top}, {Left + Step - 5*K, Top + 163*K}).IsInside(H.Pointer);
        Frame(Left + 5*K, Top, Step - 10*K, 163*K, Hover ? Raised : Deep, Hover ? Blue : Edge, 9);
        Art(Equipment::Cards[Id].Icon, CX - 46*K, Top + 12*K, 92*K, 92*K);
        const auto& Copy = G.EquipmentText[Id];
        Text(Copy.Name, CX, Top + (Copy.ExclusiveLabel.IsEmpty() ? 128 : 116)*K, 22*K, Blue, Step - 20*K);
        Text(Copy.ExclusiveLabel, CX, Top + 143*K, 16*K, Gold, Step - 24*K);
        Hit(Left + 5*K, Top, Step - 10*K, 163*K, A::InspectEquipment, Id);
    }
    const auto Lines = EquipmentLines(Bonus.Detail, Width - 90*K, 24*K, nullptr, H.SetTip);
    float TY = Y + 385*K - Lines.Num() * 18*K;
    for (const auto& Line : Lines)
    {
        float LX = Mid - Line.Width / 2;
        for (const auto& Run : Line.Runs)
        {
            EquipmentRun(Run, LX, TY, 24*K, 36*K);
            LX += Run.Width;
        }
        TY += 36*K;
    }
    EquipmentTextBottom = TY;
}

void FPaint::EquipmentCards(float X, float Y, float Width, float Height, bool LobbyView)
{
    const int32 Side = H.MySide();
    const auto& Set = LobbyView ? H.EquipmentSets[H.Preset] : G.Loadouts[Side];
    const float Gap = LobbyView ? (Mobile ? 7 : 10) : 5;
    const float CW = LobbyView ? Width : (Width - 3*Gap) / Equipment::EquippedCount;
    const float CH = LobbyView ? (Height - 3*Gap) / Equipment::EquippedCount : Height;
    for (int32 I = 0; I < Equipment::EquippedCount; ++I)
    {
        const int32 Id = Set.Ids[I];
        const bool Active = I == 0;
        const float Left = X + (LobbyView ? 0 : I * (CW + Gap)), Top = Y + (LobbyView ? I * (CH + Gap) : 0);
        const float Mid = Left + CW / 2, CY = Top + CH / 2;
        if (LobbyView)
        {
            const float K=W/1920.f;
            float TagY=CY;
            const int32 Rank=Set.RankAt(I);
            const L Tint=Hall::EquipmentRim[Rank], Ink=Hall::EquipmentInk[Rank];
            Hit(Left,Top,CW,CH,A::EquipmentSlot,I);
            const bool Hover=!Mobile && H.Hits.Last().Contains(H.Pointer);
            if (Rank)
            {
                PaperTile(Left,Top,CW,CH,Tint,FMath::Lerp(Hall::Cream,Tint,.26f),(Hover ? 6 : 4)*K);
                const auto& Copy=G.EquipmentText[Id];
                Art(Equipment::Cards[Id].Icon,Left+12*K,CY-31*K,62*K,62*K);
                const float LabelW=FMath::Min(CW-244*K,23*K*Copy.Name.Len());
                Text(Copy.Name,Left+85*K+LabelW/2,CY-14*K,22*K,Ink,LabelW);
                const float BadgeX=Left+94*K+LabelW;
                Box(BadgeX,CY-26*K,48*K,24*K,Ink,5*K);
                Text(Hall::Tier[Rank],BadgeX+24*K,CY-15*K,15*K,Hall::Cream,44*K);
                const auto& Summary=Copy.Summary(I, Rank);
                const bool Bound=!Copy.ExclusiveLabel.IsEmpty();
                if (Bound) TagY-=14*K;
                const float SummaryW=FMath::Min(CW-204*K,17*K*Summary.Len());
                Text(Summary,Left+85*K+SummaryW/2,CY+15*K,17*K,Hall::Brown,SummaryW);
                if (Bound)
                {
                    const float Start=Left+97*K+SummaryW, End=Left+CW-40*K;
                    const float LabelWidth=FMath::Min(End-Start,16*K*Copy.ExclusiveLabel.Len());
                    Text(Copy.ExclusiveLabel,Start+LabelWidth/2,CY+15*K,16*K,Hall::Lake,LabelWidth);
                }
                Art(TEXT("common/lobby/arrow"),Left+CW-33*K,CY-11*K,20*K,22*K);
            }
            else
            {
                EmptyTile(Left,Top,CW,CH);
                Art(TEXT("common/lobby/plus"),Left+24*K,CY-18*K,36*K,36*K);
                Text(TEXT("选择装备"),Left+125*K,CY,21*K,Hall::Ochre,110*K);
            }
            const float TagX=Left+CW-101*K;
            Cap(TagX,TagY-16*K,57*K,31*K,Active ? EFinish::Amber : EFinish::Blue);
            Text(SlotLabel(I),TagX+28*K,TagY-2*K,16*K,Active ? Hall::Brown : L::White,48*K);
            continue;
        }
        if (EquipmentSlot == I)
            Box(Left - 3, Top - 3, CW + 6, CH + 6, Gold, 10);
        Frame(Left, Top, CW, CH, Active ? RGB(0x412c25) : RGB(0x162841), Active ? Gold : RGB(0x447b99), 9);
        const int32 Counter = Set.Skill();
        const int32 Uses = (Side ? G.RedUses : G.Uses)[Counter];
        const FString Tag = !Active ? SlotLabel(I) :
            FString(Mobile ? TEXT("主动") : TEXT("Q 主动")) + (Uses < 0 ? TEXT("") : FString::Printf(TEXT(" ×%d"), Uses));
        Box(Left + 4, Top + 4, CW - 8, CH * .20f, Active ? Gold : Deep, 5);
        Text(Tag, Mid, Top + CH * .1f + 4, Mobile ? 14 : 16, Active ? Deep : Blue, CW - 10);
        if (Id < 0)
        {
            Text(TEXT("空槽"), Mid, CY, 15, Dim);
            Hit(Left, Top, CW, CH, A::None);
            continue;
        }
        const auto& Copy = G.EquipmentText[Id];
        FString Summary = Copy.Summary(I, Set.RankAt(I));
        if (Active)
        {
            const int32 Remaining = G.HasteEnd(Side) - G.Tick;
            const int32 Cool = (Side ? G.RedReady : G.Ready)[Counter] - G.Tick;
            if (H.AimDeathBook) Summary = TEXT("选择目标");
            else if (G.Tick >= 0 && Cool > 0) Summary = FString::Printf(TEXT("冷却 %.1f"), Cool * BattleTime::Seconds);
            else if (G.Tick >= 0 && Remaining > 0) Summary = FString::Printf(TEXT("加速 %.1f"), Remaining * BattleTime::Seconds);
        }
        if (Id == int32(Equipment::EEffect::Mirror) && G.Hands[Side].MirroredAt >= 0 &&
            G.Tick - G.Hands[Side].MirroredAt < BattleTime::Hz)
            Summary = TEXT("×2");
        const float Size = FMath::Min(CH * .39f, CW - 6);
        Art(Equipment::Cards[Id].Icon, Mid - Size / 2, Top + CH * .44f - Size / 2, Size, Size, true,
            Active && !Uses ? Dim * .55f : L::White);
        Text(Copy.Name, Mid, Top + CH * .715f, Mobile ? 14 : 18, Paper, CW - 5, true);
        Description(Summary, Mid, Top + CH * .89f, Mobile ? 13 : 16, CW - 4);
        Hit(Left, Top, CW, CH, H.Watching() ? A::None : Active ? A::Cast : A::EquipmentSlot, I);
        if (Mobile && EquipmentSlot == I) HandBubble(Mid, Top);
    }
}

void FPaint::MeasureEquipment(float Width)
{
    const auto& Set = G.Loadouts[H.MySide()];
    const int32 Id = Set.Ids[EquipmentSlot];
    const auto& Copy = G.EquipmentText[Id];
    const auto& Rank = Copy.Ranks[Set.RankAt(EquipmentSlot) - 1];
    EquipmentDetails.ExclusiveLabel = Copy.ExclusiveLabel;
    const float Inner = Width - 32;
    EquipmentDetails.Effect = EquipmentLines(EquipmentSlot == 0 ? Rank.Active : Rank.Passive, Inner,
                                            FEquipmentDetails::Font, EquipmentSlot == 0 ? nullptr : &Rank.PassiveTip);
    EquipmentDetails.Bonus = G.EquipmentBuffs.Find(G.HandConfig.EquipmentRules[Id].Set);
    if (EquipmentDetails.Bonus)
        EquipmentDetails.SetEffect = EquipmentLines(EquipmentDetails.Bonus->Detail, Inner, FEquipmentDetails::Font,
                                                    nullptr, G.HandConfig.EquipmentRules[Id].Set);
}

void FPaint::BattleEquipmentDetail(float X, float Y, float Width)
{
    const int32 Side = H.MySide();
    const auto& Set = G.Loadouts[Side];
    const int32 Id = Set.Ids[EquipmentSlot];
    const float Mid = X + Width / 2;
    Box(X + 10, Y + 8, 56, 56, Deep, 8);
    Art(Equipment::Cards[Id].Icon, X + 12, Y + 10, 52, 52);
    Text(G.EquipmentText[Id].Name, Mid, Y + 22, 21, Gold, Width - 160, true);
    FString Status = FString::Printf(TEXT("%d 阶"), Set.RankAt(EquipmentSlot));
    if (EquipmentSlot == 0)
    {
        const int32 Uses = (Side ? G.RedUses : G.Uses)[Set.Skill()];
        const int32 Cool = (Side ? G.RedReady : G.Ready)[Set.Skill()] - G.Tick;
        if (Uses >= 0) Status += FString::Printf(TEXT("  剩余 %d 次"), Uses);
        if (G.Tick >= 0 && Cool > 0) Status += FString::Printf(TEXT("  冷却 %.1f 秒"), Cool * BattleTime::Seconds);
    }
    ColoredLine({{SlotLabel(EquipmentSlot), SlotInk(EquipmentSlot)}, {Status, L::White}}, Mid, Y + 51, 15, Width - 146);
    Box(X + 12, Y + 71, Width - 24, 1, Edge);
    float Top = Y + 81;
    if (!EquipmentDetails.ExclusiveLabel.IsEmpty())
    {
        Text(EquipmentDetails.ExclusiveLabel, Mid, Top + 10, FEquipmentDetails::Font, Gold, Width - 32);
        Top += FEquipmentDetails::Step;
    }
    auto DrawLines = [&](const TArray<FLine>& Lines)
    {
        for (const auto& Line : Lines)
        {
            float Left = Mid - Line.Width / 2;
            for (const auto& Run : Line.Runs)
            {
                EquipmentRun(Run, Left, Top, FEquipmentDetails::Font, FEquipmentDetails::Step);
                Left += Run.Width;
            }
            Top += FEquipmentDetails::Step;
        }
    };
    DrawLines(EquipmentDetails.Effect);
    if (const auto* Bonus = EquipmentDetails.Bonus)
    {
        Box(X + 12, Top + 9, Width - 24, 1, Edge);
        const bool Complete = Bonus->Complete(Set);
        ColoredLine({{Bonus->Name, Gold}, {Complete ? TEXT("已激活") : TEXT("集齐后激活"), Complete ? Green : Dim}},
                    Mid, Top + 26, 16, Width - 32);
        Top += 42;
        DrawLines(EquipmentDetails.SetEffect);
    }
}

void FPaint::EquipmentFace(int32 Id, float X, float Y, float Width, float Height)
{
    const auto& Card = Equipment::Cards[Id];
    const auto& Copy = G.EquipmentText[Id];
    const bool ShowSlot = H.ChosenSlot != INDEX_NONE;
    const int32 Role = ShowSlot ? H.ChosenSlot : (H.EquipmentFilter == 2 || !Card.Active() ? 1 : 0);
    const float K = Mobile ? .78f : 1.f, Mid = X + Width * .5f;
    if (Id == H.EquipmentFocus)
        SelectionFlow(X, Y, Width, Height);
    else if (!Mobile && FBox2D({X, Y}, {X + Width, Y + Height}).IsInside(H.Pointer) &&
             (!Clip || Clip->Bounds.Contains(H.Pointer)))
        Box(X - 2, Y - 2, Width + 4, Height + 4, Paper, 10);
    // The right-hand preview is independent of the pending equip command.
    const int32 Tier=ShowSlot ? H.PendingEquipmentRank : H.EquipmentRank;
    const L Tint=Hall::EquipmentRim[Tier], Ink=Hall::EquipmentInk[Tier];
    PaperTile(X,Y,Width,Height,Tint,FMath::Lerp(Hall::Cream,Tint,.23f),4*K);
    const float Foot=Y+Height-91*K;
    const float ArtBottom=Foot-(Copy.ExclusiveLabel.IsEmpty() ? 0 : 29*K);
    const float Size=FMath::Min(Width*.72f,ArtBottom-Y-45*K);
    Art(Card.Icon,Mid-Size/2,(ArtBottom+Y+48*K-Size)/2,Size,Size);
    if (!Copy.ExclusiveLabel.IsEmpty())
    {
        const float LabelW=FMath::Min(Width-24*K,(Copy.ExclusiveLabel.Len()*18+26)*K);
        Box(Mid-LabelW/2,Foot-28*K,LabelW,29*K,Hall::Navy,7*K);
        Text(Copy.ExclusiveLabel,Mid,Foot-14*K,17*K,Hall::Cream,LabelW-14*K);
    }
    const int32 SetId=G.HandConfig.EquipmentRules[Id].Set;
    if (SetId)
        Text(G.EquipmentBuffs[SetId].Name,X+Width*.28f,Y+27*K,18*K,Ink,Width*.47f);
    const bool Dual=!ShowSlot && Card.Active() && Card.Passive;
    const float TagX=X+Width*.8f;
    Box(TagX-32*K,Y+12*K,64*K,30*K,Dual ? DualFill : Role ? Hall::Lake : Gold,6);
    Text(ShowSlot ? SlotLabel(Role) : Card.Type(),TagX,Y+26*K,17*K,Dual||Role ? Paper : Hall::Brown,58*K);
    Text(Copy.Name+TEXT(" · ")+Hall::Tier[Tier],Mid,Foot+23*K,23*K,Ink,Width-16);
    const auto& Summary=Copy.Summary(Role, Tier);
    Text(Summary.Len()>13 ? Summary.Left(12)+TEXT("…") : Summary,Mid,Foot+60*K,18*K,Hall::Brown,Width-18);
    Hit(X, Y, Width, Height, A::InspectEquipment, Id);
}

void FPaint::EquipmentDetail(int32 Id, float X, float Y, float Width, float Height)
{
    const bool Picker = H.ChosenSlot != INDEX_NONE;
    const auto& Card = Equipment::Cards[Id];
    const auto& Copy = G.EquipmentText[Id];
    const auto& Rank = Copy.Ranks[H.EquipmentRank - 1];
    const int32 SetId = G.HandConfig.EquipmentRules[Id].Set;
    const float K = Mobile ? .78f : 1.f, Mid = X + Width / 2, Inner = Width - 60*K, Left = X + 30*K;
    const float Space = Height - (Picker ? 106*K : 0);
    const L Tint = Hall::EquipmentRim[H.EquipmentRank];
    Board(X,Y,Width,Height);
    Gradient(X+13,Y+13,Width-26,Space*.38f,FMath::Lerp(Hall::Navy,Tint,.28f),Hall::Navy,6);
    const float Size = FMath::Min(185*K, Space * .20f);
    Art(TEXT("card_hd/icons/skill_burst"), Mid - Size, Y + 3*K, Size*2, Size*1.4f, false, RGB(0xffffff, .33f));
    Art(Card.Icon, Mid - Size / 2, Y + Space * .03f, Size, Size);
    Text(Copy.Name, Mid, Y + Space * .277f, 34*K, Paper, Inner, true);
    const FString Type = Card.Active() && Card.Passive ? FString(TEXT("双效装备")) : FString(Card.Type()) + TEXT("装备");
    if (Copy.ExclusiveLabel.IsEmpty())
        Text(Type, Mid, Y + Space * .34f, 21*K, Dim);
    else
        ColoredLine({{Type, Dim}, {Copy.ExclusiveLabel, Gold}}, Mid, Y + Space * .34f, 21*K, Inner);
    const float RankY = Y + Space * .42f;
    Text(TEXT("品阶预览"), Left + 49*K, RankY, 21*K, Dim);
    const float Step = (Inner - 118*K) / Equipment::RankCount;
    for (int32 I = 1; I <= Equipment::RankCount; ++I)
    {
        const float Lft = Left + 122*K + (I - 1)*Step;
        const bool On = I == H.EquipmentRank;
        Frame(Lft, RankY - 25*K, Step - 5*K, 50*K, On ? Hall::EquipmentRim[I] : Hall::Navy, Hall::EquipmentRim[I]);
        Text(FString::Printf(TEXT("%d阶"), I), Lft + (Step - 5*K) / 2, RankY, 20*K, Hall::Cream,Step-9*K,true);
        Hit(Lft, RankY - 25*K, Step - 5*K, 50*K, A::PreviewRank, I);
    }
    float TY = RankY + 64*K;
    auto Effect = [&](bool Active, const FString& Detail)
    {
        if (Detail.IsEmpty()) return;
        const bool Applies = !Picker || Active == (H.ChosenSlot == 0);
        const float Font = (Picker ? 22 : 24)*K;
        const auto Lines = EquipmentLines(Detail, Inner, Font, Active ? nullptr : &Rank.PassiveTip);
        Text(Active ? TEXT("主动效果") : TEXT("被动效果"), Left + 50*K, TY, 23*K, SlotInk(Active ? 0 : 1));
        if (Picker && Card.Active() && Card.Passive && Applies)
            Text(TEXT("本槽生效"), X + Width - 79*K, TY, 19*K, Green);
        TY += 25*K;
        for (const auto& Line : Lines)
        {
            float LX = Left;
            for (const auto& Run : Line.Runs)
            {
                EquipmentRun(Run, LX, TY, Font, Font * 1.45f);
                LX += Run.Width;
            }
            TY += Font * 1.45f;
        }
        // A link on the first line must leave the rest of the effect readable.
        EquipmentTextBottom = TY;
        TY += 39*K;
    };
    Effect(true, Rank.Active);
    Effect(false, Rank.Passive);
    if (SetId)
    {
        const float CY = Y + Space - 67*K;
        Frame(Left, CY - 42*K, Inner, 84*K, RGB(0x30253b), RGB(0xb48946), 10);
        Text(TEXT("套装效果"), Left + 98*K, CY, 26*K, Gold, 165*K, true);
        Box(Left + 190*K, CY - 19*K, 1.5f, 38*K, RGB(0x876843));
        SetLink(SetId, Mid + 93*K, CY, Inner - 206*K, 28*K);
    }
    if (!Picker) return;
    const bool Empty = H.EquipmentSets[H.Preset].Ids[H.ChosenSlot] == INDEX_NONE;
    const FString Action = FString(Empty ? TEXT("装备到") : TEXT("替换")) + SlotLabel(H.ChosenSlot) +
                           TEXT("槽  ·  ") + Hall::Tier[H.PendingEquipmentRank];
    Button(Action, Left, Y + Height - 93*K, Inner, 66*K, A::Equip, Id, false, 24*K, true);
}

void FPaint::EquipmentCollection(float X, float Top, float Width, float Height)
{
    const float K = Mobile ? .78f : 1.f;
    const float Detail = 500*K, Grid = Width - Detail - 18*K;
    Board(X,Top,Grid,Height);
    TArray<int32, TInlineAllocator<Equipment::CardCount>> Cards;
    for (int32 Id = 0; Id < Equipment::CardCount; ++Id)
        if (H.MatchesEquipment(Id)) Cards.Add(Id);
    if (H.ChosenSlot == INDEX_NONE)
    {
        Text(TEXT("装备卡牌"), X + 84*K, Top + 43*K, 27*K, Gold);
        const TCHAR* Labels[] = {TEXT("全部"), TEXT("主动"), TEXT("被动"), TEXT("双效"), TEXT("套装")};
        static_assert(UE_ARRAY_COUNT(Labels) == AZBattleHUD::SetFilter + 1);
        for (int32 I = 0; I <= AZBattleHUD::SetFilter; ++I)
        {
            const float Lft = X + (180 + I * 126)*K;
            const bool Selected = H.EquipmentFilter == I;
            if (I == AZBattleHUD::DualFilter)
            {
                Frame(Lft, Top + 18*K, 116*K, 50*K, Selected ? DualFill : RGB(0x422b60),
                      Selected ? Gold : RGB(0x9863c9));
                Text(Labels[I], Lft + 58*K, Top + 43*K, 21*K, Selected ? Gold : Paper);
                Hit(Lft, Top + 18*K, 116*K, 50*K, A::FilterEquipment, I);
            }
            else Button(Labels[I], Lft, Top + 18*K, 116*K, 50*K, A::FilterEquipment, I, Selected, 21*K);
        }
    }
    else
    {
        Text(TEXT("可选装备"), X + 88*K, Top + 43*K, 27*K, Gold);
        Text(FString(SlotLabel(H.ChosenSlot)) + TEXT("槽"), X + 217*K, Top + 43*K, 21*K, SlotInk(H.ChosenSlot));
        Button(TEXT("全部"), X + 299*K, Top + 18*K, 116*K, 50*K, A::FilterEquipment, 0, H.EquipmentFilter == 0, 21*K);
        Button(TEXT("套装"), X + 425*K, Top + 18*K, 116*K, 50*K, A::FilterEquipment, AZBattleHUD::SetFilter,
               H.EquipmentFilter == AZBattleHUD::SetFilter, 21*K);
    }
    Text(FString::Printf(TEXT("共 %d 张"), Cards.Num()), X + Grid - 82*K, Top + 43*K, 20*K, Dim);
    Box(X + 22*K, Top + 84*K, Grid - 44*K, 1, Edge);
    if (Cards.IsEmpty())
    {
        Text(TEXT("暂无符合条件的装备"), X + Grid / 2, Top + Height / 2, 23*K, Dim);
        return;
    }

    const int32 Cols = Mobile ? 3 : 4;
    const int32 Rows = FMath::DivideAndRoundUp(Cards.Num(), Cols);
    const float Gap = 22*K, Left = X + 16*K, Start = Top + 98*K, View = Height - 114*K;
    const float Available = Grid - 32*K, CW = (Available - 16 - Gap * (Cols - 1)) / Cols;
    const float CH = (View - Gap - 16) * .5f;
    auto& Scroll = H.EquipmentGrid;
    BeginList(Scroll, Left, Start, Available, View, (CH + Gap) * .3f, View + FMath::Max(0, Rows - 2) * (CH + Gap));
    if (H.RevealEquipment)
    {
        // Keep both rows still unless the selected card lies outside the viewport.
        const int32 Row = Cards.Find(H.EquipmentFocus) / Cols;
        Scroll.Offset = FMath::Clamp(Scroll.Offset, (Row - 1) * (CH + Gap), Row * (CH + Gap));
        H.RevealEquipment = false;
    }
    for (int32 I = 0; I < Cards.Num(); ++I)
    {
        const float CY = Start + 8 + (I / Cols) * (CH + Gap) - Scroll.Offset;
        if (CY + CH + 6 <= Start || CY - 6 >= Start + View) continue;
        EquipmentFace(Cards[I], Left + 8 + I % Cols * (CW + Gap), CY, CW, CH);
    }
    EndList();
    EquipmentDetail(H.EquipmentFocus, X + Width - Detail, Top, Detail, Height);
}

void FPaint::EquipmentDialog()
{
    const float K = Mobile ? .78f : 1.f;
    const float Width = 1620*K, Height = 896*K;
    const float X = (W - Width) / 2, Y = (B - Height) / 2;
    H.Hits.Reset();
    Box(-W, -B, W * 3, B * 3, RGB(0x070513, .81f));
    Hit(-W, -B, W * 3, B * 3, A::CloseEquipment, 0);
    Frame(X, Y, Width, Height, Panel, RGB(0xc29950), 14);
    Hit(X, Y, Width, Height, A::None);
    Gradient(X + 3, Y + 3, Width - 6, 86*K, Raised, Panel, 11);
    Art(TEXT("card_hd/icons/skill_castle_shield"), X + 30*K, Y + 15*K, 56*K, 56*K);
    Text(TEXT("选择装备"), X + 174*K, Y + 43*K, 34*K, Gold);
    Text(FString::Printf(TEXT("卡组 %d"), H.Preset + 1), X + 320*K, Y + 44*K, 22*K, Dim);
    if (!H.Online() && !H.Watching())
    {
        const auto& Set = H.EquipmentSets[H.Preset];
        const int32 Current = Set.Ids[H.ChosenSlot], Rank = H.PendingEquipmentRank;
        Box(X + 386*K, Y + 24*K, 2*K, 38*K, Edge);
        Text(TEXT("GM 指定品阶"), X + 478*K, Y + 43*K, 22*K, Gold);
        for (int32 I = 1; I <= Equipment::RankCount; ++I)
            Button(FString::Printf(TEXT("%d阶"), I), X + (556 + (I - 1)*80)*K, Y + 17*K, 72*K, 52*K,
                   A::GMEquipmentRank, I, I == Rank, 21*K);
        if (Current != INDEX_NONE && Set.RankAt(H.ChosenSlot) != Rank)
        {
            const FString Apply = G.EquipmentText[Current].Name + TEXT("改为") + Hall::Tier[Rank];
            Button(Apply, X + 971*K, Y + 17*K, 240*K, 52*K, A::GMApplyEquipmentRank, Current, false, 20*K);
        }
        if (Rank > 1 || Set.HasGMRanks())
            Text(TEXT("GM 局不计战绩"), X + 1340*K, Y + 43*K, 20*K, Dim);
    }
    Button(TEXT("关闭"), X + Width - 146*K, Y + 17*K, 116*K, 52*K, A::CloseEquipment, 0, false, 21*K);
    Box(X + 30*K, Y + 86*K, Width - 60*K, 1, Edge);

    EquipmentCollection(X + 26*K, Y + 106*K, Width - 52*K, Height - 138*K);
}
