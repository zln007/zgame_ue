void FPaint::HandArrival(const FHandCard& Item, float X, float Y, float Width, float Height, float Age)
{
    const bool Mine = Item.IsMine(), Merge = Item.FromMerge, Breakthrough = Merge && Item.Advanced();
    const float Mid = X + Width * .5f, CY = Y + Height * .35f;
    const float K = Mobile ? .75f : 1.f;
    const float Glow = 1 - EaseInOut(Phase(Age - .1f, Merge ? .52f : .4f));
    auto Rim = [&](float Thickness, float Opacity)
    {
        L Tint = Merge || Mine ? Gold : Blue;
        Tint.A = Opacity * Glow;
        FSlateRoundedBoxBrush Border(L::Transparent, 7 * S, Tint, Thickness * K * S);
        Draw::MakeBox(List, ++Z, Rect(X, Y, Width, Height), &Border, ESlateDrawEffect::None, L::Transparent);
    };
    if (Glow > 0)
    {
        Rim(6, .22f);
        Rim(2.5f, .9f);
    }

    if (Merge)
    {
        for (int32 I = 0; I < (Breakthrough ? 2 : 1); ++I)
        {
            const float U = Phase(Age - I * .14f, .46f);
            if (U <= 0 || U >= 1) continue;
            const float R = Height * (.06f + .26f * EaseOut(U));
            const float Alpha = Phase(U, .12f) * (1 - EaseInOut(U));
            FSlateRoundedBoxBrush Ring(L::Transparent, R * S, RGB(0xffed9e, Alpha), (4 - 3 * U) * K * S);
            Draw::MakeBox(List, ++Z, Rect(Mid - R, CY - R, 2 * R, 2 * R), &Ring,
                          ESlateDrawEffect::NoPixelSnapping, L::Transparent);
        }
    }
    else
        Shine(X + 3, Y + 3, Width - 6, Height * .62f, Age, .46f, .8f);
    const float Size = Merge ? (Mobile ? 2.f : 5.f) : (Mobile ? 1.5f : 3.f);
    Sparks(Mid, CY, Width * .51f, Height * .30f, Age, Breakthrough ? 12 : Merge ? 8 : 6, true,
           {Merge ? .58f : .46f, Size, 5 * K});
    if (Item.OathStars)
    {
        const float T = Phase(Age, .8f), A = 1 - Phase(T - .65f, .35f);
        const float Y0 = Y + Height * (.48f - .19f * EaseOut(T));
        Box(X + 2, Y0 - 12*K, Width - 4, 24*K, RGB(0x522508, .92f*A), 6);
        Text(Breakthrough ? FString(TEXT("结义突破")) : FString::Printf(TEXT("结义+%d星"), Item.OathStars),
             Mid, Y0, 17*K, Gold.CopyWithNewOpacity(A), Width - 6, true);
    }
    if (Mine)
    {
        // A wheel can deliver several mines at once. Show one rising total on the shared face.
        int32 Added = 0;
        for (const auto& C : G.Hands[H.MySide()].MineCards) Added += C.ArrivalTick == Item.ArrivalTick;
        const float U = Phase(Age, .8f), Alpha = 1 - Phase(U - .6f, .4f);
        const float LabelY = Y + Height * (.54f - .20f * EaseOut(U));
        Box(X + 4, LabelY - 14 * K, Width - 8, 28 * K, RGB(0x321b09, .87f * Alpha), 8);
        Text(FString::Printf(TEXT("+%d"), Added), Mid, LabelY, 24 * K, Gold.CopyWithNewOpacity(Alpha), Width - 10);
    }
}

void FPaint::HandFace(const FHandCard& Item, float X, float Y, float Width, float Height, bool Floating, int32 MergeGroup)
{
    const int32 Side = H.MySide(), Token = Item.Token;
    const auto& Hand = G.Hands[Side];
    const auto* Source = Hand.Find(H.ActiveToken());
    const bool Selected = H.ActiveToken() == Token || (H.Match && H.Match->PortalPick.Cards.Contains(Token));
    const auto* Rule = Source && Source->IsSpecial() ? &G.HandConfig.Specials[Source->Special] : nullptr;
    const bool Target = Rule && Rule->SelectsTroop() && G.CanTargetTroop(*Rule, Item);
    const bool CampTarget = Target && Rule->Effect == ESpecialEffect::Camp;
    constexpr float BadgeHeight = 21;
    auto DrawBadge = [&](const FString& Label, float PriceSpace = 0, L Tint = Green, bool FullWidth = false)
    {
        const float BadgeW = FullWidth ? Width - 4 : FMath::Min(Width - 4, Label.Len() > 2 ? 60.f : 36.f);
        const float BadgeX = X + Width - BadgeW - 2;
        const float BadgeY = PriceSpace > 0 && Width < PriceSpace + BadgeW + 8 ? Y + 26 : Y + 2;
        Frame(BadgeX, BadgeY, BadgeW, BadgeHeight, Deep, Tint);
        Text(Label, BadgeX + BadgeW / 2, BadgeY + 10, 14, Tint, BadgeW - 4);
    };
    if (Item.IsSpecial())
    {
        const auto& Special = G.HandConfig.Specials[Item.Special];
        const bool CanApply = Target || (Source && Special.SelectsTroop() && G.CanTargetTroop(Special, *Source));
        if (!Floating && (Selected || CanApply))
            Box(X - 3, Y - 3, Width + 6, Height + 6, CanApply ? Green : Gold, 9);
        const bool ShowBadge = !Floating && CampTarget;
        SpecialFace(Special, X, Y, Width, Height, true, ShowBadge ? BadgeHeight + 2 : 0);
        const float Age = (G.Tick - Item.ArrivalTick) * BattleTime::Seconds + H.Accumulator;
        if (!Floating && Age >= 0 && Age < .8f) HandArrival(Item, X, Y, Width, Height, Age);
        if (ShowBadge) DrawBadge(TEXT("建营"));
        if (!Floating && !H.Watching()) Hit(X, Y, Width, Height, A::HandCard, Token);
        return;
    }
    const bool Mine = Item.IsMine();
    const bool Merge = Source && Source->CanMerge(Item);
    const int32 Kind = HandRules::TowerKind(Token);
    const bool Tower = Kind != 0;
    const int32 Base = Tower ? G.TowerRoot(Kind) : INDEX_NONE;
    const L Color = Mine ? Gold : Tower ? Blue : Grade[G.Cards[Item.Card].Rank];
    const float Mid = X + Width * .5f;
    const int32 Cost = G.HandCost(Side, Token);
    const bool Paid = G.Gold[Side] >= Cost;
    if (Selected || Merge || Target)
        Box(X - 3, Y - 3, Width + 6, Height + 6, Selected ? Gold : Green, 9);
    Frame(X, Y, Width, Height, Deep, Color, 7);
    Gradient(X + 2, Y + 2, Width - 4, Height - 4, FMath::Lerp(Deep, Color, .24f), Deep, 6);
    const float Photo = Height * .635f;
    if (Mine || Tower)
    {
        Art(Mine ? FString(TEXT("buildings/abbey/mine")) : TowerIcon(G.Towers[Base]), X + 3, Y + 6, Width - 6, Photo - 4);
        if (Tower)
        {
            const auto Status = G.TowerStatus(Side, Kind);
            const bool Full = Status.TotalFull() || Status.KindFull();
            if (Full)
                Box(X + 2, Y + 2, Width - 4, Photo, RGB(0x100d20, .55f), 5);
            else if (!Status.CanBuild())
            {
                // Credits refresh on fixed battle ticks, even if the last one was spent mid-cycle.
                const int32 Interval = G.HandConfig.TowerQuota.Interval;
                const float Elapsed = G.Tick < 0 ? 0.f : G.Tick % Interval + H.Accumulator * BattleTime::Hz;
                const float Reveal = Photo * Phase(Elapsed, Interval);
                const float Feather = FMath::Min3(2.f, Reveal, Photo - Reveal);
                TArray<FSlateGradientStop> Shade;
                Shade.Emplace(FVector2f(0, (Reveal - Feather) * S), RGB(0x100d20, 0));
                Shade.Emplace(FVector2f(0, (Reveal + Feather) * S), RGB(0x100d20, .7f));
                const float Corner = 5 * S;
                Draw::MakeGradient(List, ++Z, Rect(X + 2, Y + 2, Width - 4, Photo), MoveTemp(Shade), Orient_Horizontal,
                                   ESlateDrawEffect::NoPixelSnapping, FVector4f(Corner, Corner, Corner, Corner));
            }
            const FString Quota = Status.TotalFull() ? TEXT("总数已满") : Status.KindFull() ? TEXT("同种已满") :
                Status.CanBuild() ? FString::Printf(TEXT("可建 %d"), Status.Available) :
                FString::Printf(TEXT("%d秒后"), G.HandConfig.TowerQuota.SecondsUntilNext(G.Tick));
            Text(Quota, Mid, Y + Height * .727f, Mobile ? 13 : 16, Full ? Red : Color, Width - 4);
        }
        else
            Text(FString::Printf(TEXT("×%d"), Hand.Mines(G.Tick)), Mid, Y + Height * .727f,
                 Mobile ? 16 : 20, Gold, Width - 4);
        const float Age = (G.Tick - Item.ArrivalTick) * BattleTime::Seconds + H.Accumulator;
        if (Mine && !Floating && Item.ArrivalTick >= 0 && Age >= 0 && Age < .8f)
            HandArrival(Item, X, Y, Width, Height, Age);
    }
    else
    {
        const auto& Card = G.Cards[Item.Card];
        const auto Form = Item.Advanced() ? EUnitForm::Advanced : EUnitForm::Base;
        const float Age = (G.Tick - Item.ArrivalTick) * BattleTime::Seconds + H.Accumulator;
        const bool Arriving = !Floating && Item.ArrivalTick >= 0 && Age >= 0 && Age < .8f;
        if (Arriving && Age < .46f)
        {
            L Light = Item.FromMerge ? Gold : Blue;
            Light.A = .55f * (1 - EaseOut(Phase(Age, .46f)));
            Gradient(X + 2, Y + 2, Width - 4, Height - 4, Light, L::Transparent, 6);
        }
        if (G.IsArrowTower(Item))
        {
            const float Body = FMath::Min(Width - 5, Photo * .52f);
            Art(GuardTowerArt, Mid - Body * .5f, Y + 3 + Photo - Body, Body, Body);
            Unit(Card, X + 4, Y + 3, Width - 8, Photo - Body * .73f, EUnitView::Still, Side, Form);
        }
        else if (Item.IsBuilding())
            Art(AbbeyCamp(Card.Id, Item.Advanced() ? 2 : 1), X + 2, Y + 3, Width - 4, Photo);
        else
            Unit(Card, X + 4, Y + 5, Width - 8, Photo - 4, EUnitView::Card, Side, Form);
        const float Pop = Arriving && Item.FromMerge ? EaseOut(Phase(Age, .16f)) - EaseInOut(Phase(Age - .16f, .26f)) : 0;
        StarRow(Card, Item.Advanced(), Mid, Y + Height * .727f,
                FMath::Min(Mobile ? 13.f : 17.f, (Width - 5) / 4.4f) * (1 + .19f * Pop), -1, Item.Level);
        if (Arriving) HandArrival(Item, X, Y, Width, Height, Age);
    }
    FString Name = Mine ? FString(TEXT("金矿")) : Tower ? G.Towers[Base]->GetStringField(TEXT("name")) : G.Cards[Item.Card].BattleName(Side,
        Item.Advanced() ? EUnitForm::Advanced : EUnitForm::Base);
    if (Item.IsBuilding()) Name += G.IsArrowTower(Item) ? TEXT("箭塔") : TEXT("营");
    Text(Name, Mid, Y + Height * .9f, Mobile ? 15 : 18, Color, Width - 5);
    if (!Paid && !Merge && !Target) Box(X + 2, Y + 2, Width - 4, Height - 4, RGB(0x100d20, .36f), 5);
    const bool Garrison = G.IsArrowTower(Item);
    const float Coin = Garrison ? (Mobile ? 12 : 14) : Mobile ? 15 : 18;
    const float PriceWidth = FMath::Min(Tower ? 33.f : 24.f, Width - Coin - 6);
    // Leave the guard's head visible on the narrow card. Put the price by the foundation.
    const float PriceY = Garrison ? Y + Photo - Coin - 4 : Y + 2;
    Box(X + 2, PriceY, Coin + PriceWidth + 2, Coin + 6, RGB(0x100d20, .94f), 5);
    Art(TEXT("card_hd/icons/coin"), X + 4, PriceY + 3, Coin, Coin);
    Text(FString::FromInt(Cost), X + Coin + 2 + PriceWidth / 2, PriceY + 3 + Coin / 2, Mobile ? 14 : 16,
         Paid ? Gold : Red, PriceWidth);
    const bool InvertBadge = !Floating && Item.IsTroop() && !Item.Advanced() && Rule && Rule->Effect == ESpecialEffect::InvertStars;
    if (InvertBadge)
        DrawBadge(FString::Printf(TEXT("%d星"), 4 - Item.Level), Coin + PriceWidth);
    if (Merge || Target)
    {
        const bool Wild = Target && Rule->Effect == ESpecialEffect::Wild;
        const int32 Sum = Merge ? G.HandConfig.MergeSum(Source->Level, Item.Level, G.LegacyMergeOverflow()) :
            Wild ? G.HandConfig.MergeSum(Item.Level, Rule->Params[0], G.LegacyMergeOverflow()) : Item.Level + 1;
        const int32 Refund = (Merge || Wild) ? G.HandConfig.MergeRefund(Sum) : 0;
        FString Label;
        if (Target && Rule->Effect == ESpecialEffect::Swap)
            Label = H.FirstChoice(Source->Token) == Token ? TEXT("已选") : TEXT("交换");
        else if (Target && Rule->Effect == ESpecialEffect::Dice) Label = TEXT("掷骰");
        else if (Target && Rule->Effect == ESpecialEffect::Pawn) Label = TEXT("出售");
        else if (Target && Rule->Effect == ESpecialEffect::Sacrifice) Label = TEXT("献祭");
        else if (Target && Rule->Effect == ESpecialEffect::Alchemy) Label = TEXT("炼金");
        else if (CampTarget) Label = TEXT("建营");
        else if (Target && Rule->Effect == ESpecialEffect::ArrowTower) Label = TEXT("驻塔");
        else if (Target && Rule->Effect == ESpecialEffect::Copy) Label = TEXT("复制");
        else if (Target && Rule->Effect == ESpecialEffect::Convert) Label = TEXT("重铸");
        else if (Refund) Label = FString::Printf(TEXT("突破 +%d金"), Refund);
        else if (Sum >= G.HandConfig.MergeThreshold) Label = TEXT("突破");
        else if (Merge || Wild) Label = FString::Printf(TEXT("合成%d星"), Sum);
        else Label = FString::Printf(TEXT("%d星"), Sum);
        DrawBadge(Label, Coin + PriceWidth, Refund != 0 ? Gold : Green, Refund != 0);
    }
    else if (!Floating && !InvertBadge && MergeGroup != INDEX_NONE)
    {
        const float BadgePriceSpace = (Garrison && Mobile) ? 0.f : Coin + PriceWidth;
        DrawBadge(TEXT("可合成"), BadgePriceSpace, FHandMergeGroups::Color(MergeGroup));
    }
    if (!Floating && !H.Watching()) Hit(X, Y, Width, Height, A::HandCard, Token);
}

void FPaint::HandTiming(float Mid)
{
    const auto& Rules = G.HandConfig;
    const int32 Reduction = Rules.DrawReduction(G.Tick);
    Text(FString::Printf(TEXT("兵牌  %g 秒/张"), G.DrawInterval(H.MySide()) * BattleTime::Step),
         Mid + 145, 20, 16, Reduction ? Green : Paper, 165);

    if (H.Paused || G.Winner != -2) return;
    const float Y = Mobile ? 64 : 72;
    int32 RuleRow = 0;
    const float RuleY = Y + (G.FortuneTicks(H.MySide()) ? 42 : 0);
    for (const auto& R : G.RuleEffects)
    {
        using E = ESpecialEffect;
        if (R.Effect != E::DeathNote && R.Effect != E::SpellPact) continue;
        const bool Note = R.Effect == E::DeathNote;
        const bool Ours = R.Side == H.MySide();
        const int32 Left = FMath::DivideAndRoundUp(FMath::Max(0, R.End - G.Tick), BattleTime::Hz);
        FString Label = Ours ? TEXT("我方") : TEXT("敌方");
        if (!Note) Label += FString::Printf(TEXT("窃法契约  %d秒"), Left);
        else if (R.PendingNote()) Label += TEXT("死亡笔记  待出兵");
        else
        {
            const FString Level = R.First == HandRules::Breakthrough ? FString(TEXT("突破")) :
                FString::Printf(TEXT("%d星"), R.First);
            Label += FString::Printf(TEXT("死亡笔记  %s  %d秒"), *Level, Left);
        }
        const float X = Mobile ? 245.f : 560.f, Top = RuleY + 29 * RuleRow++;
        Frame(X - 106, Top, 212, 27, Deep, Ours ? Green : Red, 6);
        Art(Note ? TEXT("card_hd/icons/skill_deathnote") : TEXT("card_hd/icons/skill_spellpact"),
            X - 102, Top + 1, 25, 25);
        Description(Label, X + 12, Top + 13, 15, 176);
    }
    // Keep the timer beside the toolbar, clear of the badges on tall units.
    if (const int32 Left = G.FortuneTicks(H.MySide()))
    {
        const auto& Buff = G.Buffs[121];
        const float X = Mobile ? 134 : 446, Height = Mobile ? 38 : 34;
        const float CY = Y + Height * .5f;
        Frame(X, Y, 166, Height, Deep, Green);
        if (!Buff.Sprite.IsEmpty()) Art(Buff.Sprite, X + 9, CY - 13, 26, 26);
        Description(FString::Printf(TEXT("%s  %d秒"), *Buff.Name, FMath::DivideAndRoundUp(Left, BattleTime::Hz)),
                    X + (Buff.Sprite.IsEmpty() ? 83 : 99), CY, 16, 122);
    }
    if (H.NoticeTime > 0) return;
    const auto* Held = G.Hands[H.MySide()].Find(H.ActiveToken());
    if (Held && Held->IsSpecial() && (H.PickedToken == Held->Token || H.DraggingHand()) &&
        (Rules.Specials[Held->Special].Tactic() || !Rules.Specials[Held->Special].SelectsTroop()))
    {
        using E = ESpecialEffect;
        const auto& Rule = Rules.Specials[Held->Special];
        const bool Second = H.FirstChoice(Held->Token) >= 0;
        const TCHAR* Prompt = Rule.Effect == E::Swap ? (Second ? TEXT("再选一张交换星级") : TEXT("选择第一张兵牌")) :
            Rule.Effect == E::LifeLink ? TEXT("选择敌我交战的格子") :
            Rule.Effect == E::FormationSwap ? (Second ? TEXT("再选传送终点") : TEXT("先选传送起点")) :
            Rule.Effect == E::BountyFlag ? TEXT("选相邻敌方地块") :
            Rule.Effect == E::MoveSite ? (Second ? TEXT("选择高亮空地") : TEXT("选择可搬迁的己方建筑")) :
            Rule.Effect == E::Learn ? TEXT("点选敌方士兵") : Rule.Effect == E::Recall ? TEXT("点选己方士兵") :
            Rule.Effect == E::SummonNeutral ? TEXT("选择高亮地块召唤") :
            Rule.Effect == E::Decoy ? TEXT("选择无人空地") : Rule.TargetsCell() ? TEXT("选择目标格及邻格") :
            Rule.Effect == E::Sacrifice ? TEXT("选择有星兵牌献祭") :
            Rule.SelectsTroop() ? TEXT("选择高亮兵牌") : Rule.IsChoice() ? TEXT("投到战场后选牌") :
            H.DraggingHand() ? TEXT("在战场上松开使用") : TEXT("拖到战场或点战场使用");
        const float Top = Mobile ? Y + 47 : Y;
        const bool Discard = Rule.Tactic() && (Rule.RuleCard() || Rule.TargetsCell() || Rule.TargetsUnit() || Rule.SelectsTroop()) && !H.DraggingHand();
        const float Center = Discard ? Mid - 42 : Mid;
        Frame(Center - 158, Top, 316, 39, Deep, Green);
        Text(Rule.Name + TEXT("  ") + Prompt, Center, Top + 19, 17, Green, 302);
        if (Discard) Button(TEXT("弃牌"), Mid + 123, Top, 77, 39, A::DiscardSpecial, Held->Token);
        return;
    }
    const auto& Hand = G.Hands[H.MySide()];
    FString Status;
    if (Hand.Debt) Status += FString::Printf(TEXT("  待还%d金"), Hand.Debt);
    if (Hand.GoldRushEnd > G.Tick && G.Tick >= 0)
        Status += FString::Printf(TEXT("  金矿翻倍%ds"), FMath::DivideAndRoundUp(Hand.GoldRushEnd - G.Tick, BattleTime::Hz));
    if (Hand.FreeTroop(G.Tick))
        Status += FString::Printf(TEXT("  免费%d张 %ds"), Hand.FreeCount, FMath::DivideAndRoundUp(Hand.FreeEnd - G.Tick, BattleTime::Hz));
    if (Hand.Doubles) Status += FString::Printf(TEXT("  特殊牌加倍%d次"), Hand.Doubles);
    int32 Waiting = 0;
    for (const auto& Gift : Hand.Gifts) Waiting += Gift.Revealed(G.Tick);
    if (Waiting) Status += FString::Printf(TEXT("  待领%d张"), Waiting);
    if (!Status.IsEmpty())
    {
        const float Top = Y + (Mobile ? 90 : 46);
        Frame(Mid - 250, Top, 500, 34, Deep, Gold);
        Text(Status, Mid, Top + 17, 16, Gold, 486);
    }
    if (Held && Held->IsSpecial() && Rules.Specials[Held->Special].SelectsTroop())
    {
        const auto& Rule = Rules.Specials[Held->Special];
        bool Eligible = false;
        for (const auto& C : G.Hands[H.MySide()].Slots) Eligible |= G.CanTargetTroop(Rule, C);
        const FString Hint = Rule.AnyTroop ? FString(TEXT("能和任意一张兵卡合成")) :
                             Rule.Effect == ESpecialEffect::ArrowTower ? FString(TEXT("合成箭塔，保留星级或突破")) :
                             Rule.Effect == ESpecialEffect::Camp ? FString(TEXT("选择高亮兵牌合成兵营，保留星级"))
                                              : Rule.Name + TEXT("  ·  请选择高亮兵牌");
        Frame(Mid - 158, Y, 316, 38, Deep, Green);
        Text(Eligible ? Hint : TEXT("暂无可选兵牌，拖到战场可丢弃"),
             Mid, Y + 19, Mobile ? 16 : 18, Green, 296);
        return;
    }
    float CastY = Y + (Status.IsEmpty() ? 44 : Mobile ? 131 : 90);
    for (int32 Side : {0, 1})
    {
        const auto& Play = G.Hands[Side].LastSpecial;
        if (!Play.Hits || G.Tick - Play.Tick >= 2 * BattleTime::Hz) continue;
        const auto& Card = Rules.Specials[Play.Special];
        if (!Card.OnField()) continue;
        const bool Friendly = Side == H.MySide();
        const bool Freeze = Card.Effect == ESpecialEffect::Freeze;
        const L Tint = Freeze ? Blue : RGB(0xffaa58);
        const TCHAR* Effect = Freeze ? (Friendly ? TEXT("冰冻敌军") : TEXT("冰冻我军")) : TEXT("影响双方");
        Frame(Mid - 158, CastY, 316, 38, Deep, Tint);
        Text(FString::Printf(TEXT("%s施放  %s  ·  %s"),
             Friendly ? TEXT("我方") : TEXT("敌方"), *Card.Name, Effect),
             Mid, CastY + 19, Mobile ? 16 : 18, Tint, 296);
        CastY += 42;
    }
    // Derive the notice from simulation time so pause, replay and skipped render frames agree.
    if (!Rules.SpeedupStep) return;
    FString Hint;
    if (G.Tick < 0)
        Hint = FString::Printf(TEXT("第 %g 秒和第 %g 秒，兵牌间隔各减 %g 秒"),
            Rules.FirstSpeedup * BattleTime::Step, Rules.SecondSpeedup * BattleTime::Step,
            Rules.SpeedupStep * BattleTime::Step);
    else if (Reduction > Rules.DrawReduction(G.Tick - 3 * BattleTime::Hz))
        Hint = FString::Printf(TEXT("双方兵牌间隔累计缩短 %g 秒"), Reduction * BattleTime::Step);
    else
        return;

    Frame(Mid - 158, Y, 316, 38, Deep, Gold);
    Text(Hint, Mid, Y + 19, Mobile ? 16 : 18, Gold, 296);
}

constexpr float SpecialRowHeight(bool Compact)
{
    return Compact ? 76.f : 88.f;
}

constexpr float SpecialRowTop(bool Compact)
{
    return (Compact ? 633.f : 898.f) - SpecialRowHeight(Compact) - 4;
}

FPaint::FSpecialRow FPaint::SpecialRow() const
{
    // The same rectangle drives cards, drop targets, tooltips and the gap before the command switches.
    const float Label = Mobile ? 82 : 98;
    const float Reserve = G.Commands[H.MySide()].Num() >= CommandColumns ? 348 : 262;
    const float Right = Mobile ? (CommandsBesidePanel() ? MobilePanelX - Reserve : W - 360) : DesktopCommandX - 10;
    const float Left = Mobile ? 224 : 500;
    const int32 Count = G.HandConfig.SpecialCapacity;
    const float Step = FMath::Min(Mobile ? 57.f : 66.f, (Right - Left - Label - 4) / Count);
    const float Width = Label + Count * Step + 4;
    const float X = FMath::Clamp(W * .5f - (Mobile ? 70.f : 110.f) - Width * .5f, Left, FMath::Max(Left, Right - Width));
    return {X, SpecialRowTop(Mobile), Label, Step, SpecialRowHeight(Mobile)};
}

constexpr float MobileHandHeader = 22;

void FPaint::HandBubble(float Center, float CardTop)
{
    // Keep the pointer above the deck headings and the progress strip.
    const float X = FMath::Clamp(Center - HandBubbleWidth / 2, 10.f, W - HandBubbleWidth - 10);
    const auto Row = SpecialRow();
    const bool AboveRow = X < Row.Left + Row.Width(G.HandConfig.SpecialCapacity) && X + HandBubbleWidth > Row.Left;
    const float Bottom = AboveRow ? Row.Top - 13 : CardTop - MobileHandHeader - 10;
    const float Height = HandDetailHeight();
    const float Y = Bottom - Height;
    HandBubbleBounds = FBox2D({X, Y}, {X + HandBubbleWidth, Bottom});
    Box(X - 3, Y + 3, HandBubbleWidth + 6, Height + 4, RGB(0x060311, .65f), 10);
    for (int32 I = 0; I < 11; ++I)
        Box(Center - 11 + I, Bottom - 1 + I, 22 - 2 * I, 1, Gold);
    HandDetail(X, Y, HandBubbleWidth);
}

void FPaint::HandBar(float Y)
{
    const auto& Hand = G.Hands[H.MySide()];
    // Keep equipment against the right margin and share the remaining space across all cards.
    const float BarX = Mobile ? 244 : 342;
    const float EquipmentW = Mobile ? 239 : 335, EquipmentX = W - 14 - EquipmentW;
    const float Width = EquipmentX - (Mobile ? 6 : 10) - BarX;
    const auto& Towers = G.TowerSets[H.MySide()];
    const int32 Fixed = Towers.Count() + 1; // The mine stack has its own fixed slot after the towers.
    const auto& Rules = G.HandConfig;
    const float Step = (Width - 8) / (Rules.TroopCapacity + Fixed);
    const float CardW = Step - 6;
    const float Top = Y + (Mobile ? MobileHandHeader : 34), Height = B - Top - (Mobile ? 6 : 8);
    const float BuildingX = BarX + 3, BuildingW = (Fixed - 1) * Step + CardW;
    const float RowX = BuildingX + BuildingW + 14;
    auto DeckFrame = [&](const TCHAR* Title, float Left, float Span, L Tint)
    {
        const float Pad = Mobile ? 5 : 6, FrameY = Y + (Mobile ? 2 : 4);
        Frame(Left - Pad, FrameY, Span + 2 * Pad, Top + Height + Pad - FrameY,
              FMath::Lerp(Deep, Tint, .02f), FMath::Lerp(Edge, Tint, .24f), 9);
        Text(Title, Left + Span * .5f, (FrameY + Top) * .5f, Mobile ? 13 : 17, Tint, Span);
    };
    DeckFrame(TEXT("建筑牌组"), BuildingX, BuildingW, Gold);
    DeckFrame(TEXT("装备牌组"), EquipmentX, EquipmentW, Blue);

    const auto Row = SpecialRow();
    const float RowW = Row.Width(Rules.SpecialCapacity);
    const L Violet = RGB(0xc4a0ff);
    Frame(Row.Left, Row.Top, RowW, Row.Height, RGB(0x1e1532, .96f), RGB(0x8863b0), 9);
    // Empty slots and the margins of the upper row must not pass drops to the battlefield.
    Hit(Row.Left, Row.Top, RowW, Row.Height, A::None);
    const float Fraction = G.Tick < 0 ? 0.f : H.Accumulator * BattleTime::Hz;
    for (const bool Special : {false, true})
    {
        const int32 Limit = Special ? Rules.SpecialCapacity : Rules.TroopCapacity;
        const int32 Count = Hand.PoolCount(Rules, Special, G.Tick);
        const int32 Interval = Special ? Rules.SpecialInterval : G.DrawInterval(H.MySide());
        const int32 Elapsed = Special ? Hand.SpecialElapsed : Hand.Elapsed;
        const bool Full = Count == Limit; // Wheel prizes appear at their reveal tick.
        const bool Off = Special && G.SpecialPool.IsEmpty();
        const L Tint = Full ? Gold : Special ? Violet : Blue;
        const float Progress = Off ? 0.f : Full ? 1.f : Phase(Elapsed + Fraction, Interval);
        const FString Time = Off ? TEXT("已关闭") : Full ? TEXT("已满") :
            FString::Printf(TEXT("%.1f秒"), (Interval - Elapsed) * BattleTime::Seconds);
        const float Left = Special ? Row.Left + 9 : RowX;
        const float Span = Special ? Row.LabelWidth - 18 : Limit * Step - 6;
        const float TrackY = Special ? Row.Top + Row.Height * .76f : Top - 10;
        Box(Left, TrackY, Span, 5, Raised, 2);
        if (Progress > 0) Box(Left, TrackY, Span * Progress, 5, Tint, 2);
        if (Special)
        {
            const float Mid = Left + Span * .5f;
            Text(FString::Printf(TEXT("特殊牌 %d/%d"), Count, Limit), Mid, Row.Top + Row.Height * .26f,
                 Mobile ? 13 : 15, Violet, Span + 6);
            Text(Time, Mid, Row.Top + Row.Height * .54f, Mobile ? 16 : 19, Full ? Gold : Paper, Span + 6);
        }
        else
        {
            const FString Label = FString::Printf(TEXT("兵牌 %d/%d  %s"), Count, Limit, *Time);
            Text(Label, Mobile ? BarX - 110 : Left + Span * .5f, Y + (Mobile ? 52 : 12),
                 Mobile ? 15 : 16, Tint, Mobile ? 190 : Span);
        }
    }
    auto DrawSlot = [&](const FHandCard& Item, float Left)
    {
        HandFace(Item, Left, Top, CardW, Height);
        if (Mobile && Item.Token == HandToken) HandBubble(Left + CardW / 2, Top);
    };
    int32 Next = 0;
    for (int32 Kind : Towers.Kinds)
        if (Kind)
            DrawSlot({HandRules::TowerToken(Kind)}, BuildingX + Next++ * Step);
    // Keep the oldest visible token stable during a drag, but animate the latest revealed addition.
    const float MineX = BuildingX + Next * Step;
    FHandCard Mine;
    for (const auto& C : Hand.MineCards)
    {
        if (!C.Revealed(G.Tick)) continue;
        if (Mine.Token < 0) Mine = C;
        else Mine.ArrivalTick = FMath::Max(Mine.ArrivalTick, C.ArrivalTick);
    }
    if (Mine.Token > 0) DrawSlot(Mine, MineX);
    else
    {
        Frame(MineX, Top, CardW, Height, Deep, Edge, 8);
        const auto& MineQuota = G.HandConfig.MineQuota;
        const FString NextMine = G.BuiltMines(H.MySide()) < MineQuota.Limit ?
            FString::Printf(TEXT("%d秒后"), MineQuota.SecondsUntilNext(G.Tick)) : FString(TEXT("已满"));
        Text(NextMine, MineX + CardW / 2, Top + Height * .45f, Mobile ? 13 : 16, Dim, CardW - 4);
        Text(TEXT("金矿"), MineX + CardW / 2, Top + Height * .9f, Mobile ? 15 : 18, Dim, CardW - 4);
    }
    const FHandMergeGroups MergeGroups = HandMergeGroups(Hand, Rules, G.Tick);
    FHandSlotRect Slots[HandRules::MaxCards];
    for (int32 I = 0; I < Rules.TotalCapacity(); ++I)
    {
        const bool Special = I >= Rules.TroopCapacity;
        const int32 Index = Special ? I - Rules.TroopCapacity : I;
        auto& Bounds = Slots[I];
        Bounds = Special ? FHandSlotRect{Row.Left + Row.LabelWidth + Index * Row.Step + 2, Row.Top + 5,
                                         Row.Step - 5, Row.Height - 10}
                         : FHandSlotRect{RowX + Index * Step, Top, CardW, Height};
        const auto& Slot = Hand.Slots[I];
        if (Slot.Token > 0 && Slot.Revealed(G.Tick))
            HandFace(Slot, Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height, false, MergeGroups.GroupBySlot[I]);
        else
        {
            Frame(Bounds.X, Bounds.Y, Bounds.Width, Bounds.Height, Special ? RGB(0x2c2044) : Deep,
                  Special ? RGB(0x664d85) : Edge, 7);
            Text(FString::FromInt(Index + 1), Bounds.Mid(), Bounds.Y + Bounds.Height * .5f,
                 Special ? 16 : 19, Special ? RGB(0x9578be) : Edge, Bounds.Width - 4);
        }
    }
    EquipmentCards(EquipmentX, Top, EquipmentW, Height, false);
    const int32 Selected = Hand.Index(HandToken);
    if (Mobile && Selected >= 0) HandBubble(Slots[Selected].Mid(), Slots[Selected].Y);
    SpecialFX(Slots);
    if (!Hand.WheelSpins.IsEmpty() && G.Winner == -2 && H.GMPanel == EZGMPanel::Closed &&
        H.BattlePopup == A::None && !H.Tip && !(Mobile && HasHandDetail()))
    {
        const auto& Spin = Hand.WheelSpins[0];
        const auto& Source = Slots[Spin.Source];
        WheelFX(Spin, Source.Mid(), Source.IconY());
    }
    const FHandCard Permanent{H.ActiveToken()};
    const auto* Drag = HandRules::TowerKind(Permanent.Token) ? &Permanent : Hand.Find(Permanent.Token);
    if (H.DraggingHand() && Drag)
    {
        const auto Face = H.HandDragBounds();
        const auto Size = Face.GetSize();
        const auto Left = FMath::Clamp(Face.Min.X, 1., W - Size.X - 1);
        const auto Upper = FMath::Clamp(Face.Min.Y, 4., Top - Size.Y - 10);
        HandFace(*Drag, Left, Upper, Size.X, Size.Y, true);
    }
}

// The exporter stores hundredths of a percent, including exact zero and 100%.
FString HandPercent(int32 Value)
{
    return FString::SanitizeFloat(Value / 100., 0) + TEXT("%");
}

// The collection, battle previews and hand share the icon and rule-derived captions.
FPaint::FSpecialText FPaint::SpecialArt(const FSpecialCard& Card, float Mid, float CY, float Size, bool Compact)
{
    using E = ESpecialEffect;
    if (Card.Tactic() || Card.Effect == E::ArrowTower)
    {
        Art(Card.Effect == E::ArrowTower ? FString(GuardTowerArt) : Card.Icon, Mid - Size / 2, CY - Size / 2, Size, Size);
        return {Card.Label, Card.Detail.Replace(TEXT("|"), Compact ? TEXT("\n") : TEXT(" "))};
    }
    const TCHAR* Colors = TEXT("绿蓝紫橙");
    FString Target;
    int32 Rank = Card.ResultRank;
    for (int32 I = 0; I < 4; ++I)
        if (Card.TargetMask & (1 << I))
        {
            if (!Target.IsEmpty()) Target += TEXT("/");
            Target.AppendChar(Colors[I]);
            // Camp gems show the highest eligible rank, even when lower ranks also qualify.
            if (!Rank || Card.Effect == E::Camp) Rank = I + 1;
        }
    Target = Card.TargetMask == 15 ? FString(TEXT("兵牌")) : Target + TEXT("牌");
    const TCHAR* KeepLevel = Compact ? TEXT("保留星级\n或突破") : TEXT("保留星级或突破");
    if (Card.Effect == E::Chest)
    {
        Art(TEXT("card_hd/icons/skill_chest"), Mid - Size / 2, CY - Size / 2, Size, Size);
        if (Compact) return {TEXT("等概率\n抽3种牌"), TEXT("任选1张")};
        return {TEXT("等概率抽3种不同牌"), TEXT("任选1张入手")};
    }
    if (Card.Effect == E::Camp)
    {
        Art(TEXT("card_hd/icons/skill_camp"), Mid - Size / 2, CY - Size / 2, Size, Size);
        if (Rank >= 3 || FMath::CountBits(uint32(Card.TargetMask)) == 1)
        {
            // Fit the gem to the roof crest in skill_camp.svg's 128-unit viewBox.
            const float GemSize = Size * (48.f / 128.f);
            const float GemY = CY - Size / 2 + Size * (52.f / 128.f);
            Art(FString::Printf(TEXT("card_hd/icons/rank_%d"), Rank),
                Mid - GemSize / 2, GemY - GemSize / 2, GemSize, GemSize);
        }
        if (Card.AnyTroop)
            return {Compact ? TEXT("能和任意\n一张兵卡合成") : TEXT("能和任意一张兵卡合成"), {}};
        if (Card.TargetMask == 15) Target = TEXT("任意兵牌");
        return {Compact ? Target + TEXT("\n建营") : TEXT("用") + Target + TEXT("合成兵营"),
                Compact ? TEXT("定时出兵") : TEXT("持续时间内定时出兵")};
    }
    else if (Card.Effect == E::Bombard)
    {
        Art(TEXT("card_hd/icons/skill_meteor"), Mid - Size / 2, CY - Size / 2, Size, Size);
        if (Compact) return {FString::Printf(TEXT("轰炸%d次"), Card.Shots), FString::Printf(TEXT("每次\n%d伤害"), Card.Damage)};
        return {FString::Printf(TEXT("随机轰炸%d次"), Card.Shots), FString::Printf(TEXT("每次%d点伤害"), Card.Damage)};
    }
    else if (Card.Effect == E::Freeze)
    {
        Art(TEXT("card_hd/icons/skill_freeze"), Mid - Size / 2, CY - Size / 2, Size, Size);
        return {Compact ? TEXT("冻结\n全体敌兵") : TEXT("冻结所有在场敌兵"),
                FString::Printf(TEXT("持续%g秒"), Card.FreezeTicks * BattleTime::Step)};
    }
    else if (Card.Effect == E::Star)
    {
        if (Card.TargetMask == 15)
            Art(TEXT("card_hd/icons/star"), Mid - Size / 2, CY - Size / 2, Size, Size);
        else
        {
            Art(FString::Printf(TEXT("card_hd/icons/rank_%d"), Rank), Mid - Size / 2, CY - Size / 2, Size, Size);
            const float Star = Size * (Card.All ? .40f : .62f);
            for (int32 I = Card.All ? -1 : 0; I <= (Card.All ? 1 : 0); ++I)
                Art(TEXT("card_hd/icons/star"), Mid + I * Star * .88f - Star / 2,
                    CY - Star / 2 + (Card.All && !I ? -Star * .38f : 0), Star, Star);
        }
        const TCHAR* Pick = Card.TargetMask == 15 ? TEXT("任选1张") : TEXT("选1张");
        const TCHAR* Prefix = Card.All ? (Compact ? TEXT("") : TEXT("手中")) : (Compact ? TEXT("1张") : Pick);
        const FString Effect = Prefix + Target + (Compact ? TEXT("\n") : TEXT("")) + (Card.All ? TEXT("各升1星") : TEXT("升1星"));
        const int32 BeforeBreakthrough = G.HandConfig.MergeThreshold - 1;
        const TCHAR* Result = BeforeBreakthrough < 4 ? TEXT("星起突破") :
                              Compact ? TEXT("星牌突破") : TEXT("星牌直接突破");
        return {Effect, FString::FromInt(BeforeBreakthrough) + Result};
    }
    else if (Card.Effect == E::Copy)
    {
        Art(TEXT("card_hd/icons/cards"), Mid - Size / 2, CY - Size / 2, Size, Size);
        return {(Compact ? TEXT("复制") : TEXT("复制1张")) + Target, KeepLevel};
    }
    else if (Card.Effect == E::Summon)
    {
        const FString Icon = Rank == 3 ? FString(TEXT("card_hd/icons/gem"))
                                      : FString::Printf(TEXT("card_hd/icons/rank_%d"), Rank);
        Art(Icon, Mid - Size / 2, CY - Size / 2, Size, Size);
        return {FString::Printf(TEXT("%s抽1张%c牌"), Compact ? TEXT("") : TEXT("从卡组"), Colors[Rank - 1]),
                Compact ? TEXT("星级随机") : TEXT("兵种和星级随机")};
    }
    else
    {
        Art(TEXT("card_hd/icons/cards"), Mid - Size / 2, CY - Size / 2, Size, Size);
        Art(FString::Printf(TEXT("card_hd/icons/rank_%d"), Rank), Mid, CY - Size * .08f, Size * .62f, Size * .62f);
        if (Compact && Target.Contains(TEXT("/")))
            return {Target.LeftChop(1) + FString::Printf(TEXT("变%c"), Colors[Rank - 1]), KeepLevel};
        return {Target + FString::Printf(TEXT("变%s%c牌"), Compact ? TEXT("") : TEXT("随机"), Colors[Rank - 1]), KeepLevel};
    }
}

void FPaint::SpecialFace(const FSpecialCard& Card, float X, float Y, float Width, float Height, bool Compact, float IconTop)
{
    // The unrestricted camp caption needs ten Chinese glyphs at the minimum 8 px font.
    const bool Strip = Compact && Height < 90;
    const bool Narrow = Strip || (Compact && (Width - 6) * Pixels < (Card.AnyTroop ? 80 : 56));
    // A target badge reserves the top of the icon area, including on narrow touch layouts.
    const float Caption = Height * (Strip ? .37f : Narrow && IconTop == 0 ? .405f : .485f);
    const float Mid = X + Width * .5f;
    const float CY = Y + (IconTop > 0 || Strip ? (IconTop + Caption) * .5f : Height * (Narrow ? .20f : .252f));
    const float Size = FMath::Min3(Height * (Narrow ? .33f : .41f), Width * .7f, Caption - IconTop);
    const float Rim = Compact ? 2 : 3;
    const L Prism[] = {RGB(0x7fffef), RGB(0x62baff), RGB(0xa08bff), RGB(0xff83d9), RGB(0xffbc7e)};
    TArray<FSlateGradientStop> Stops;
    for (int32 I = 0; I < 5; ++I)
        Stops.Emplace(FVector2f(0, Height * S * I * .122f), Prism[I]);
    const float Corner = 8 * S;
    Draw::MakeGradient(List, ++Z, Rect(X, Y, Width, Height), MoveTemp(Stops), Orient_Horizontal,
                       ESlateDrawEffect::None, FVector4f(Corner, Corner, Corner, Corner));
    Gradient(X + Rim, Y + Rim, Width - 2 * Rim, Height - 2 * Rim,
             RGB(0x212164, .12f), RGB(0x341153, .6f), 6);
    Art(TEXT("card_hd/icons/skill_burst"), Mid - Size * .57f, CY - Size * .57f,
        Size * 1.14f, Size * 1.14f, true, RGB(0xfff9df, .65f));
    Box(X + Rim, Y + Caption, Width - 2 * Rim, Height - Caption - Rim, RGB(0x160e30, .82f), 6);
    // Only the inspection panels show the supplemental text. A narrow face can wrap the main effect.
    FString Effect = SpecialArt(Card, Mid, CY, Size, Compact).Effect;
    if (Narrow)
    {
        FString Name = Card.Name;
        if (Card.Effect == ESpecialEffect::Camp) Name.RemoveFromEnd(TEXT("合成"));
        FString First, Second;
        const bool WrapEffect = Effect.Split(TEXT("\n"), &First, &Second);
        const float NameSize = Strip ? 12.f : Mobile ? 14.f : 17.f;
        const float BodySize = Strip ? 11.f : 12.f;
        Text(Name, Mid, Y + Height * (WrapEffect ? .49f : .55f), NameSize, Gold, Width - 6);
        Description(WrapEffect ? First : Effect, Mid, Y + Height * (WrapEffect ? .68f : .80f), BodySize, Width - 5);
        if (WrapEffect)
            Description(Second, Mid, Y + Height * .86f, BodySize, Width - 5);
        return;
    }
    if (Compact) Effect.ReplaceInline(TEXT("\n"), TEXT(""));
    const float Scale = H.InBattle ? 1.f : FMath::Clamp(Height / 255.f, .88f, 1.24f);
    Text(Card.Name, Mid, Y + Height * .63f, Compact ? (Mobile ? 14 : 17) : 22 * Scale, Gold, Width - 7);
    const float Font = Compact ? (Mobile ? 12 : 15) : 17 * Scale;
    Description(Effect, Mid, Y + Height * .84f, Font, Width - (Compact ? 6 : 12));
}

void FPaint::SummonTraits(const FSpecialCard& Card, float Mid, float Top, float Width, float Height, float Font)
{
    const auto& Traits = G.NeutralUnits[Card.NeutralIndex].Traits;
    FString Body;
    for (const auto& Trait : Traits)
    {
        if (Trait.Detail.IsEmpty()) continue;
        if (!Body.IsEmpty()) Body += TEXT("\n");
        Body += Trait.Name + TEXT("  ") + Trait.Detail;
    }
    if (Body.IsEmpty()) Body = Card.Note;
    auto Lines = Wrap(Body, {}, Width, Font);
    while (Lines.Num() * Font * 1.23f > Height && Font > 12)
        Lines = Wrap(Body, {}, Width, --Font);
    const float Step = FMath::Min(Height / FMath::Max(1, Lines.Num()), Font * 1.42f);
    Top += (Height - Step * Lines.Num()) / 2;
    for (const auto& Line : Lines)
    {
        float Left = Mid - Line.Width / 2;
        for (const auto& Run : Line.Runs)
        {
            DrawRun(Run, {}, Left, Top, Font, Step);
            Left += Run.Width;
        }
        Top += Step;
    }
}

FPaint::FSpecialText SpecialExplanation(const FSpecialCard& Card)
{
    using E = ESpecialEffect;
    switch (Card.Effect)
    {
    case E::Chest:
        return {TEXT("从出战兵牌和本局其他特殊牌中抽取"), TEXT("每种牌机会相同，收起后选项不变")};
    case E::Star:
        return {Card.All ? TEXT("手中符合条件的兵牌同时升星") : TEXT("只给选中的那张兵牌升星"),
                TEXT("对突破牌和合成建筑卡无效")};
    case E::Summon:
        return {TEXT("需要一个空兵牌格，从出战卡组抽取"), TEXT("按该兵种的局外养成概率抽取星级")};
    case E::Convert:
        return {TEXT("已突破的兵牌替换后仍为突破状态"), TEXT("新兵种从出战卡组中随机抽取")};
    case E::Copy:
        return {TEXT("原兵牌不变，副本占一个空兵牌格"), TEXT("原兵牌已突破时，副本也已突破")};
    case E::Bombard:
        return {TEXT("优先炸兵，无兵时炸塔，都没有则全图随机"), TEXT("落点格内的敌我士兵和建筑受伤，主城免疫")};
    case E::Freeze:
        return {TEXT("出牌时在场的敌兵停止移动和攻击"), TEXT("包括飞行兵，之后出场的敌兵不受影响")};
    case E::Camp:
        return {TEXT("兵营按原兵牌的兵种和星级出兵"), TEXT("投放只扣一次兵牌费用，期满撤营")};
    default:
    {
        FString First, Second;
        if (Card.Note.Split(TEXT("，"), &First, &Second)) return {First, Second};
        return {Card.Note, {}};
    }
    }
}

const TCHAR* SpecialUsage(const FSpecialCard& Card)
{
    using E = ESpecialEffect;
    return Card.Effect == E::Swap ? TEXT("依次点选两张高亮兵牌") :
           Card.Effect == E::Market ? TEXT("投到战场后选两张牌，再确认交易") :
           Card.Effect == E::Recall ? TEXT("点选己方士兵，或拖到该士兵身上") :
           Card.Effect == E::Learn ? TEXT("点选敌方士兵，或拖到该士兵身上") :
           Card.Effect == E::LifeLink ? TEXT("点选或拖到敌我双方都有士兵的格子") :
           Card.Effect == E::FormationSwap ? TEXT("先点起点，再点终点，按传送时的驻兵结算") :
           Card.Effect == E::BountyFlag ? TEXT("插在紧邻我方的敌方无建筑普通格，无需驻守") :
           Card.Effect == E::ChangeTerrain ? TEXT("跳过建筑，可覆盖已有地形，改后地块归中立") :
           Card.Effect == E::DeathNote ? TEXT("投到战场，再出兵。忽略无敌和复生，驻塔与中立除外") :
           Card.Effect == E::MoveSite ? TEXT("先点可搬迁的己方建筑，再点高亮空地") :
           Card.Effect == E::Mobilize || Card.Effect == E::RefreshBuildings ?
               TEXT("投到战场使用，仅对兵营卡建成的兵营生效") :
           Card.Effect == E::SummonNeutral ? TEXT("点选或拖到己方半场的无建筑地块") :
           Card.Effect == E::Decoy ? TEXT("点击或拖到无人空地上放置木偶") :
           Card.TargetsCell() ? TEXT("点选目标格，或拖到目标格上") :
           Card.Effect == E::Chest ? TEXT("投到战场开箱，再点一张牌领取") :
           Card.Effect == E::ArrowTower ? TEXT("驻兵原地攻击和施法，投放只付兵牌费用") :
           Card.Effect == E::Camp ? TEXT("点选或拖叠兵牌，保留星级或突破状态") :
           Card.SelectsTroop() ? TEXT("点选高亮兵牌，或将两张牌拖叠") : TEXT("拖到战场，或选牌后点战场使用");
}

void FPaint::HandDetail(float X, float Y, float Width)
{
    TGuardValue<bool> Highlight(GoldNumbers, true);
    const float Height = HandDetailHeight();
    Frame(X, Y, Width, Height, Panel, Gold, 9);
    Hit(X, Y, Width, Height, A::None);
    if (PoolPreview || (EquipmentSlot != INDEX_NONE ? EquipmentSlot > 0 : H.PickedToken == HandToken))
        Button(TEXT("关闭"), X + Width - 67, Y + 5, 60, Mobile ? 34 : 30, A::Close, 0, false, 15);
    else
        Text(TEXT("放开收起"), X + Width - 40, Y + 22, 14, Dim, 68);
    if (EquipmentSlot != INDEX_NONE)
    {
        BattleEquipmentDetail(X, Y, Width);
        return;
    }
    if (Inspection.HandCard)
    {
        Text(G.IsArrowTower(*Inspection.HandCard) ? TEXT("箭塔详情") :
             Inspection.HandCard->IsBuilding() ? TEXT("兵营详情") : TEXT("兵种详情"), X + 52, Y + 19, 16, Gold);
        Box(X + 10, Y + 38, Width - 20, 1, Edge);
        SoldierInfo(X, Y, Width, Height);
        return;
    }

    const int32 Side = H.MySide(), Kind = HandRules::TowerKind(HandToken);
    const float Mid = X + Width / 2, IconX = X + 48, IconY = Y + Height * .24f;
    const float Size = Mobile ? 61 : 68;
    Box(X + 9, IconY - 38, 78, 76, Deep, 8);
    FString Name, Usage;
    FSpecialText Label, Explain;
    const auto* Special = DetailSpecial();
    if (Special)
    {
        const auto& Card = *Special;
        Name = Card.Name;
        Label = SpecialArt(Card, IconX, IconY, Size, false);
        Explain = SpecialExplanation(Card);
        Usage = SpecialUsage(Card);
        if (!PoolPreview && H.FirstChoice(HandToken) >= 0)
            Usage = Card.Effect == ESpecialEffect::Swap ? TEXT("再选一张兵牌交换星级") : TEXT("选择高亮空地放置建筑");
    }
    else
    {
        const auto& Row = Kind ? G.Towers[G.TowerRoot(Kind)] : G.Mines[0];
        Art(Kind ? TowerIcon(Row) : FString(TEXT("buildings/abbey/mine")), IconX - Size / 2, IconY - Size / 2, Size, Size);
        Name = Row->GetStringField(TEXT("name"));
        Label.Effect = FString::Printf(TEXT("建造 %d 金    生命 %g"), G.HandCost(Side, HandToken), Row->GetNumberField(TEXT("hp")));
        if (Kind)
        {
            const auto Status = G.TowerStatus(Side, Kind);
            Label.Detail = Row->GetStringField(TEXT("tag"));
            Explain.Effect = FString::Printf(TEXT("攻击 %d    攻速 %g/s    射程 %g 格"),
                Row->GetIntegerField(TEXT("atk")), Row->GetNumberField(TEXT("atkSpeed")), Row->GetNumberField(TEXT("range")));
            Explain.Detail = FString::Printf(TEXT("同种 %d/%d 座    总计 %d/%d 座    每 %g 秒补 1"),
                Status.KindCount, Status.KindLimit, Status.TotalCount, Status.TotalLimit,
                G.HandConfig.TowerQuota.Interval * BattleTime::Step);
            Usage = !G.RTS() && G.HandConfig.CapturedTowerKinds.Contains(Kind) ? TEXT("建在本土或占领地的无人空地") : TEXT("建在本土的无人空地");
            if (const auto& Stats = G.TowerStats[G.TowerRoot(Kind)]; Stats.Portal())
            {
                Explain.Effect = FString::Printf(TEXT("范围 %d格    名额 %d    冷却 %g秒"),
                    Stats.PortalRadius(), Stats.PortalCapacity(), double(Stats.Trait.Param[2]));
                Usage = FString::Printf(TEXT("可建在敌方空地，%g秒后可投兵"), double(Stats.Trait.Param[0]));
            }
        }
        else
        {
            const auto& Upgrade = G.Mines[1];
            const int32 Bonus = int32(G.Passive(Side, Equipment::EEffect::Pick));
            Label.Detail = FString::Printf(TEXT("每秒产出 %d 金"), Row->GetIntegerField(TEXT("goldPerSecond")) + Bonus);
            Explain.Effect = FString::Printf(TEXT("升级 %d 金    生命 %g    每秒 %d 金"), G.MineUpgradePrice(),
                Upgrade->GetNumberField(TEXT("hp")), Upgrade->GetIntegerField(TEXT("goldPerSecond")) + Bonus);
            if (G.Hands[Side].GoldRushEnd > FMath::Max(0, G.Tick))
                Explain.Detail = TEXT("黄金时代持续期间产量翻倍");
            else
            {
                Explain.Detail = FString::Printf(TEXT("按在场矿数计价，依次 %d、%d、%d 金封顶"),
                    G.MineBuildPrice(Side, 0), G.MineBuildPrice(Side, 1), G.MineBuildPrice(Side, 2));
            }
            Usage = FString::Printf(TEXT("每 %g 秒补 1，补至 %d，特殊牌可超额建矿"),
                G.HandConfig.MineQuota.Interval * BattleTime::Step, G.HandConfig.MineQuota.Limit);
        }
    }
    const float Center = Mid + 40;
    Text(Name, Mid + 9, Y + 23, 20, Gold, Width - 170);
    const bool Summon = Special && Special->Effect == ESpecialEffect::SummonNeutral;
    if (Summon)
    {
        const auto& UnitCard = G.NeutralUnits[Special->NeutralIndex];
        NeutralJobLine(UnitCard, UnitCard.Job + TEXT("  ·  ") + Label.Effect, Center, Y + Height * .26f + 4, Width - 104, L::White);
    }
    else
        Description(Label.Effect, Center, Y + Height * .26f + 4, 17, Width - 104);
    Description(Label.Detail, Center, Y + Height * .38f + 4, 16, Width - 104);
    Box(X + 12, Y + Height * .48f, Width - 24, 1, Edge);
    if (Summon)
        SummonTraits(*Special, Mid, Y + Height * .48f, Width - 24, Height * .52f - 45, 16);
    else
    {
        Description(Explain.Effect, Mid, Y + Height * (Explain.Detail.IsEmpty() ? .63f : .57f), 16, Width - 24);
        Description(Explain.Detail, Mid, Y + Height * .69f, 16, Width - 24);
    }
    Box(X + 10, Y + Height - 45, Width - 20, 36, Raised, 6);
    Description(Usage, Mid, Y + Height - 27, 16, Width - 30);
}

void FPaint::SpecialCollection(float X, float Y, float Width)
{
    const auto& Rules = G.HandConfig;
    const auto& Cards = Rules.Specials;
    const bool Enabled = Rules.SpecialCount > 0;
    const float K = Mobile ? .72f : 1.f;
    const float Top = Y + (Mobile ? 55 : 62), Height = B - Top - 16;
    const float Detail = 450*K, Grid = Width - Detail - 18*K;
    Text(TEXT("双方共用同一牌池，无需加入卡组"), X + Width - 180*K, Y + 25, 21*K, Dim, 354*K);
    Board(X,Top,Grid,Height);
    const float Header = Top + 49*K;
    Text(TEXT("特殊卡牌池"), X + 106*K, Header, 30*K, Gold);
    Text(FString::Printf(TEXT("共 %d 种"), Cards.Num()), X + 265*K, Header, 21*K, Dim, 125*K);
    if (Enabled)
    {
        ColoredLine({{TEXT("每局随机选出"), Paper}, {FString::Printf(TEXT("%d 种"), Rules.SpecialCount), Gold}},
                    X + Grid - 425*K, Header, 24*K, 266*K);
        Box(X + Grid - 288*K, Header - 15*K, 1, 30*K, Edge);
        ColoredLine({{TEXT("每"), Paper}, {FString::Printf(TEXT("%g 秒"), Rules.SpecialInterval * BattleTime::Step), Blue},
                     {TEXT("补 1 张"), Paper}},
                    X + Grid - 145*K, Header, 24*K, 252*K);
    }
    else
        Text(TEXT("当前已关闭特殊牌抽取"), X + Grid - 166*K, Header, 22*K, Dim);
    Box(X + 24*K, Top + 96*K, Grid - 48*K, 1, Edge);

    // Display the enabled catalogue in table order. The seeded pool only exists for a match.
    constexpr int32 Cols = 6;
    const int32 Rows = FMath::DivideAndRoundUp(Cards.Num(), Cols);
    const float Padding = 28*K, Gap = 20*K, Start = Top + 116*K, View = Height - 226*K;
    const float CW = (Grid - 2 * Padding - Gap * (Cols - 1)) / Cols, CH = (View - Gap - 16) * .5f;
    auto& Scroll = H.SpecialGrid;
    BeginList(Scroll, X + 10*K, Start, Grid - 20*K, View, (CH + Gap) * .3f,
              View + FMath::Max(0, Rows - 2) * (CH + Gap));
    for (int32 I = 0; I < Cards.Num(); ++I)
    {
        const int32 Row = I / Cols;
        const float CY = Start + 8 + Row * (CH + Gap) - Scroll.Offset;
        if (CY + CH + 6 <= Start || CY - 6 >= Start + View) continue;
        const float Left = X + Padding + (I % Cols) * (CW + Gap);
        if (H.SpecialFocus == I)
            SelectionFlow(Left, CY, CW, CH);
        else if (!Mobile && Scroll.Bounds.Contains(H.Pointer) &&
                 FBox2D({Left, CY}, {Left + CW, CY + CH}).IsInside(H.Pointer))
            Box(Left - 2, CY - 2, CW + 4, CH + 4, Paper, 10);
        SpecialFace(Cards[I], Left, CY, CW, CH, false);
        Hit(Left, CY, CW, CH, A::InspectSpecial, I);
    }
    EndList();
    const float Foot = Top + Height - 88*K;
    Box(X + 24*K, Foot, Grid - 48*K, 1, Edge);
    Text(Enabled ? TEXT("开局不发特殊牌。按本局牌池权重独立补牌，可重复抽到同一种牌。")
                 : TEXT("当前仅可查看卡牌效果，对战中不会抽到特殊牌。"),
         X + Grid / 2, Foot + 44*K, 21*K, Dim, Grid - 52*K);

    const float Right = X + Width - Detail, Mid = Right + Detail / 2, Inner = Detail - 48*K;
    const auto* Selected = Cards.IsValidIndex(H.SpecialFocus) ? &Cards[H.SpecialFocus] : nullptr;
    const bool Summon = Selected && Selected->Effect == ESpecialEffect::SummonNeutral;
    Board(Right, Top, Detail, Height, Summon);
    if (!Selected)
    {
        Text(TEXT("暂无特殊卡牌"), X + Grid / 2, Top + Height / 2, 26*K, Dim);
        return;
    }
    const auto& Card = *Selected;
    if (Summon)
    {
        // Read the deployed form without selecting a player card or registering a combat unit.
        const int32 CardIndex = G.PlayerCardCount + Card.NeutralIndex;
        const auto& UnitCard = G.DeployUnit(CardIndex);
        // The judge's short label describes the exchange. Its duration is in the second caption.
        const FString& Duration = UnitCard.Judgment.Enabled() ? Card.Detail : Card.Label;
        const float Left = Right + 14, Span = Detail - 28;
        const float AbilitiesY = DetailHeader(CardIndex, Left, Top + 14, Span, Duration);
        const float UseH = Mobile ? 62 : 90, UseY = Top + Height - 16 - UseH;
        TGuardValue<bool> Highlight(GoldNumbers, true);
        AbilityList(CardIndex, Left, AbilitiesY, Span, UseY - AbilitiesY - 10*K);
        Frame(Left, UseY, Span, UseH, Hall::Lake, Hall::Brass, 8);
        Text(TEXT("使用方式"), Mid, UseY + UseH * .28f, 20*K, Gold);
        Description(SpecialUsage(Card), Mid, UseY + UseH * .69f, 20*K, Span - 16);
        if (H.Tip) Bubble(&UnitCard);
        return;
    }
    Gradient(Right+13,Top+13,Detail-26,Height*.48f,Hall::Lake,Hall::Navy,6);
    Art(TEXT("card_hd/icons/skill_burst"), Right + 8, Top + 6, Detail - 16, Height * .37f, false, RGB(0xffffff, .6f));
    const auto Label = SpecialArt(Card, Mid, Top + Height * .18f, Height * .26f, false);
    Text(Card.Name, Mid, Top + Height * .37f, 38*K, Paper, Inner, true);
    Description(Label.Detail.IsEmpty() ? Label.Effect : Label.Effect + TEXT("  ·  ") + Label.Detail,
                Mid, Top + Height * .44f, 23*K, Inner);
    const float RuleY = Top + Height * .535f;
    Box(Right + 26*K, RuleY, Detail / 2 - 98*K, 1, Edge);
    Box(Mid + 72*K, RuleY, Detail / 2 - 98*K, 1, Edge);
    Text(TEXT("卡牌效果"), Mid, RuleY, 23*K, Gold);
    const auto Explain = SpecialExplanation(Card);
    Description(Explain.Effect, Mid, Top + Height * .615f, 23*K, Inner);
    Description(Explain.Detail, Mid, Top + Height * .678f, 23*K, Inner);
    const float UseY = Top + Height * .85f;
    Frame(Right+22*K,UseY-59*K,Detail-44*K,118*K,Hall::Lake,Hall::Brass,8);
    Text(TEXT("使用方式"), Mid, UseY - 24*K, 21*K, Gold);
    Description(SpecialUsage(Card), Mid, UseY + 21*K, 22*K, Inner - 16*K);
}

void FPaint::ChoiceFace(const FHandCard& Choice, float Left, float Top, float CW, float CH, int32 Side)
{
    if (Choice.IsSpecial())
        SpecialFace(G.HandConfig.Specials[Choice.Special], Left, Top, CW, CH, false);
    else if (Choice.IsMine())
    {
        Frame(Left, Top, CW, CH, Deep, Gold, 8);
        Gradient(Left + 2, Top + 2, CW - 4, CH - 4, RGB(0x74421e), Deep, 6);
        Art(TEXT("buildings/abbey/mine"), Left + 5, Top + CH * .07f, CW - 10, CH * .61f);
        Text(TEXT("金矿"), Left + CW * .5f, Top + CH * .81f, 21, Gold, CW - 8);
    }
    else
    {
        const auto& Card = G.Cards[Choice.Card];
        const auto Form = Choice.Advanced() ? EUnitForm::Advanced : EUnitForm::Base;
        const L Tint = Grade[Card.Rank];
        Frame(Left, Top, CW, CH, Deep, Tint, 8);
        Gradient(Left + 2, Top + 2, CW - 4, CH - 4, FMath::Lerp(Deep, Tint, .28f), Deep, 6);
        FString Label = Card.BattleName(Side, Form);
        if (Choice.IsBuilding())
        {
            Art(AbbeyCamp(Card.Id, Choice.Advanced() ? 2 : 1), Left + 5, Top + 5, CW - 10, CH * .62f);
            Label += TEXT("营");
        }
        else
            Unit(Card, Left + 5, Top + 6, CW - 10, CH * .61f, EUnitView::Still, Side, Form);
        const float Mid = Left + CW / 2;
        Text(Label, Mid, Top + CH * .735f, Mobile ? 18 : 21, Tint, CW - 9);
        if (Choice.Level == 0)
            Text(TEXT("0 星"), Mid, Top + CH * .9f, 16, Dim);
        else
            StarRow(Card, Choice.Advanced(), Mid, Top + CH * .9f, Mobile ? 18 : 22, -1, Choice.Level);
    }
}

void FPaint::ChestDialog()
{
    const int32 Side = H.MySide();
    const auto Options = G.ChestOptions(Side, H.ChestToken);
    if (Options.IsEmpty()) return;
    const float CW = Mobile ? 188 : 208, CH = Mobile ? 238 : 266, Step = CW + 22;
    const auto& Special = G.HandConfig.Specials[G.Hands[Side].Find(H.ChestToken)->Special];
    const bool Market = Special.Effect == ESpecialEffect::Market;
    const bool Confirm = Market && FMath::CountBits(uint32(H.MarketMask)) == 2;
    const float Width = Step * Options.Num() + 36, Height = CH + (Market ? 231 : 174);
    const float CX = W * .5f, X = CX - Width * .5f, Y = (B - Height) * .5f - (Mobile ? 24 : 42);
    H.Hits.Reset();
    Box(-W, -B, 3 * W, 3 * B, RGB(0x070519, .68f));
    Hit(-W, -B, 3 * W, 3 * B, A::Chest);
    Frame(X, Y, Width, Height, RGB(0x17112b), Gold, 14);
    Hit(X, Y, Width, Height, A::None);
    Art(Market ? Special.Icon : FString(TEXT("card_hd/icons/skill_chest")), X + 22, Y + 10, 66, 66);
    Text(Market ? TEXT("黑市交易") : TEXT("选择一张加入手牌"), CX, Y + 32, 28, Gold);
    Text(Market ? TEXT("选两张加入手牌，剩余一张送给对手") : TEXT("出战兵牌和本局其他特殊牌等概率出现"),
         CX, Y + 68, 18, Paper, Width - 205);
    Button(TEXT("稍后选"), X + Width - 112, Y + 16, 94, 42, A::Chest, 0, false, 18);
    for (int32 I = 0; I < Options.Num(); ++I)
    {
        const float Left = X + 29 + I * Step, Top = Y + 95;
        const auto& Option = Options[I];
        Hit(Left, Top, CW, CH + 54, A::ChooseChest, I);
        const bool Keep = Market && (H.MarketMask & (1 << I));
        if (Keep || Confirm || H.Hits.Last().Contains(H.Pointer))
            Box(Left - 4, Top - 4, CW + 8, CH + 8, Keep ? Green : Confirm ? Red : Gold, 11);
        ChoiceFace(Option, Left, Top, CW, CH, Side);
        if (Option.IsTroop())
        {
            const int32 Cost = G.HandConfig.Cost[G.Cards[Option.Card].Rank - 1];
            Box(Left + 4, Top + 4, 62, 30, Deep, 6);
            Art(TEXT("card_hd/icons/coin"), Left + 9, Top + 9, 20, 20);
            Text(FString::FromInt(Cost), Left + 46, Top + 19, 18, Gold, 30);
        }
        Button(Keep ? TEXT("已选中") : Confirm ? TEXT("送给对手") : TEXT("选这张"),
               Left, Top + CH + 10, CW, 44, A::ChooseChest, I, Keep, 20, !Market);
    }
    if (Confirm) Button(TEXT("确认交易"), CX - 120, Y + Height - 63, 240, 45, A::ConfirmMarket, 0, false, 21, true);
    else if (Market) Text(TEXT("点选两张牌后确认"), CX, Y + Height - 40, 18, Dim);
}

void FPaint::GMHand()
{
    const auto Options = H.GMHandOptions();
    const bool Specials = H.GMTab == A::GMHandSpecials;
    const int32 Count = G.Hands[0].PoolCount(G.HandConfig, Specials);
    const int32 Limit = Specials ? G.HandConfig.SpecialCapacity : G.HandConfig.TroopCapacity;
    const bool Full = Count >= Limit;
    const int32 Pages = FMath::DivideAndRoundUp(Options.Num(), H.GMHandPageSize);
    const float Width = Mobile ? 1160 : 1392, Height = Mobile ? 528 : 656;
    const float X = (W - Width) / 2, Y = ((Mobile ? 633 : 898) - Height) / 2 + 30;
    const float Right = X + Width, Bottom = Y + Height;
    Frame(X, Y, Width, Height, Panel, Gold, 12);
    Hit(X, Y, Width, Height, A::None);
    Text(TEXT("GM  指定刷牌"), X + 101, Y + 35, 23, Gold);
    Frame(X + 202, Y + 15, 142, 40, Deep, Full ? Gold : Edge);
    Text(FString::Printf(TEXT("%s  %d / %d"), Specials ? TEXT("特殊牌") : TEXT("兵牌"), Count, Limit),
         X + 273, Y + 35, 18, Full ? Gold : Blue);
    const FString Status = H.NoticeTime > 0 ? H.Notice : Full ? FString(Specials ? TEXT("特殊牌已满") : TEXT("兵牌已满"))
        : FString(TEXT("对局已暂停，点击卡牌加入手牌"));
    Text(Status, X + Width * .55f, Y + 35, 18, H.NoticeTime > 0 ? Green : Full ? Gold : Dim, Width - 620);
    Button(TEXT("返回"), Right - 212, Y + 13, 88, 44, A::GMBack);
    Button(TEXT("完成"), Right - 114, Y + 13, 92, 44, A::ToggleGM, 0, false, 18, true);
    Box(X + 22, Y + 68, Width - 44, 1, Edge);
    const auto Tab = [&](int32 I, const TCHAR* Label, A Action)
    {
        Button(Label, X + 22 + I * 135, Y + 82, 125, 42, Action, 0, H.GMTab == Action, 18);
    };
    Tab(0, TEXT("兵牌"), A::GMHandTroops);
    Tab(1, TEXT("特殊牌"), A::GMHandSpecials);
    Tab(2, TEXT("成品兵营"), A::GMHandCamps);
    Button(TEXT("加入金矿"), X + 427, Y + 82, 125, 42, A::GMHandMine, 0, false, 18, true);
    if (Specials)
        Text(TEXT("可选全部已启用的特殊牌，保留本局原有牌池"), Right - 239, Y + 103, 16, Dim, 436);
    else
    {
        Text(TEXT("星级"), Right - 544, Y + 103, 17, Dim);
        for (int32 I = 0; I <= HandRules::Breakthrough; ++I)
            Button(I == HandRules::Breakthrough ? FString(TEXT("突破")) : FString::Printf(TEXT("%d 星"), I),
                   Right - 512 + 83 * I, Y + 82, 75, 42, A::GMHandLevel, I, H.GMHandLevel == I, 17);
    }

    const float Step = (Width - 34) / H.GMHandColumns, CW = Step - 10, CH = (Height - 212) / 2;
    const int32 First = H.GMHandPage * H.GMHandPageSize;
    for (int32 I = First; I < Options.Num() && I < First + H.GMHandPageSize; ++I)
    {
        const auto& Choice = Options[I];
        const float Left = X + 22 + (I - First) % H.GMHandColumns * Step;
        const float Top = Y + 139 + (I - First) / H.GMHandColumns * (CH + 10);
        const bool Hover = !Full && FBox2D({Left, Top}, {Left + CW, Top + CH}).IsInside(H.Pointer);
        if (Hover) Box(Left - 3, Top - 3, CW + 6, CH + 6, Gold, 10);
        ChoiceFace(Choice, Left, Top, CW, CH, 0);
        if (Full) Box(Left, Top, CW, CH, RGB(0x100d20, .45f), 8);
        else Hit(Left, Top, CW, CH, A::GMHandAdd, I);
    }
    if (Options.IsEmpty()) Text(TEXT("暂无可用卡牌"), W / 2, Y + Height * .56f, 21, Dim);
    if (Pages > 1)
    {
        if (H.GMHandPage > 0) Button(TEXT("上一页"), Right - 300, Bottom - 49, 86, 38, A::GMHandPage, H.GMHandPage - 1);
        Text(FString::Printf(TEXT("%d / %d"), H.GMHandPage + 1, Pages), Right - 161, Bottom - 30, 17);
        if (H.GMHandPage + 1 < Pages)
            Button(TEXT("下一页"), Right - 108, Bottom - 49, 86, 38, A::GMHandPage, H.GMHandPage + 1);
    }
    Text(Full ? TEXT("金矿卡独立叠放，不占手牌位") :
         G.GMUsed ? TEXT("本局已使用 GM，不计战绩，不覆盖上局回放") :
                    TEXT("刷牌成功后，本局不计战绩，不覆盖上局回放"),
         W / 2, Bottom - 29, 16, Full ? Gold : Dim);
}

constexpr float PoolEnterStagger = .18f, PoolExitStagger = .11f;
constexpr float PoolCardEnterDuration = .10f + .19f + .28f; // Spark start, last delay and lifetime.
constexpr float PoolExitDuration = PoolExitStagger + .54f; // Last spark delay and lifetime included.

void FPaint::PoolCard(const FSpecialCard& Card, float CX, float CY, float Width, float Height, float EnterAge, float ExitAge)
{
    if (EnterAge < 0) return;
    if (EnterAge >= PoolCardEnterDuration && ExitAge < 0)
    {
        SpecialFace(Card, CX - Width / 2, CY - Height / 2, Width, Height, false);
        return;
    }

    // Rise from a glint, overshoot just inside the gap between cards, then settle.
    const float Rise = EaseOut(Phase(EnterAge, .24f));
    const float Pop = EaseInOut(Phase(EnterAge - .12f, .10f)) - EaseInOut(Phase(EnterAge - .22f, .15f));
    const float U = Phase(ExitAge, .28f);
    const float Y = CY + Height * (.16f * (1 - Rise) - .014f * Pop - .18f * EaseOut(U));
    if (U < 1)
    {
        const float Shrink = 1 + .04f * FMath::Sin(PI * U) - EaseInOut(Phase(U - .24f, .76f));
        const float Scale = (Rise + .045f * Pop) * Shrink;
        const float Light = FMath::Max(1 - EaseInOut(Phase(EnterAge - .05f, .10f)), EaseInOut(Phase(U - .30f, .46f)));
        // Move the icon, lettering and rim together without moving the panel's hit region.
        TGuardValue<FVector2D> Pivot(Offset, Offset + FVector2D(CX, Y) * S);
        TGuardValue<float> Zoom(S, S * Scale);
        TGuardValue<float> FontZoom(Pixels, Pixels * Scale);
        if (Light < 1)
        {
            SpecialFace(Card, -Width / 2, -Height / 2, Width, Height, false);
            if (ExitAge >= 0)
                Shine(-Width / 2, -Height / 2, Width, Height, ExitAge, .18f);
            else
                Shine(-Width / 2, -Height / 2, Width, Height, EnterAge - .12f, .34f, .75f);
        }
        if (Light > 0 && Scale > 0)
            Gradient(-Width / 2, -Height / 2, Width, Height, RGB(0xc7ffff, Light), RGB(0xffefaf, Light), 8);
    }
    // Echo the closing burst as the opening glint expands, before the lettering comes into view.
    const float Flash = ExitAge < 0 ? Phase(EnterAge + .045f, .19f) : Phase(ExitAge - .14f, .30f);
    if (Flash > 0 && Flash < 1)
    {
        const float R = Width * (.25f + .48f * EaseOut(Flash));
        Art(TEXT("card_hd/icons/skill_burst"), CX - R, Y - R, R * 2, R * 2, true,
            RGB(0xffeda6, .72f * FMath::Sin(PI * Flash)), Card.Id * .37f + Flash * .45f);
    }
    if (ExitAge < 0)
    {
        Sparks(CX, Y, 0, 0, EnterAge + .09f, 1, true, {.22f, Width * .18f, 0});
        Sparks(CX, Y - Height * .19f, Width * .72f, Height * .33f, EnterAge - .10f, 10, true,
               {.28f, Mobile ? 3.f : 5.f, 8});
    }
    else
    {
        Sparks(CX, Y, 0, 0, ExitAge - .16f, 1, true, {.22f, Width * .18f, 0});
        Sparks(CX, Y, Width * .64f, Height * .46f, ExitAge - .15f, 10, true, {.20f, Mobile ? 3.f : 5.f, 12});
    }
}

void FPaint::SpecialPool(float ExitAge)
{
    const int32 N = G.SpecialPool.Num();
    // Reserve the inspector column before the first tap so the cards stay in place when switching.
    const float CX = Mobile ? MobilePanelX / 2 : 780, CY = Mobile ? 345 : 465;
    const float Step = FMath::Min(Mobile ? 148.f : 174.f, (Mobile ? MobilePanelX - 64 : 1430.f) / N);
    const float CardW = Step - 12, CardH = Mobile ? 184 : 238;
    const float Width = FMath::Max(680.f, N * Step + 40), Height = CardH + 124;
    const float X = CX - Width / 2, Top = CY - CardH / 2, Y = Top - 79;
    const float Alpha = 1 - EaseInOut(Phase(ExitAge, .15f));
    if (Alpha > 0)
    {
        Frame(X, Y, Width, Height, RGB(0x17112b, Alpha), RGB(0xae82ed, Alpha), 12);
        Text(TEXT("本局特殊牌池"), CX, Y + 26, Mobile ? 22 : 25, Gold.CopyWithNewOpacity(Alpha));
        Text(FString::Printf(TEXT("双方共用 %d 种，每 %g 秒独立补 1 张，上限 %d 张。按池内占比抽取，可重复。"),
                             N, G.HandConfig.SpecialInterval * BattleTime::Step, G.HandConfig.SpecialCapacity), CX, Y + 58, 16, Dim.CopyWithNewOpacity(Alpha), Width - 34);
    }
    if (ExitAge < 0)
    {
        Hit(X, Y, Width, Height, A::None);
        if (H.BattlePopup == A::SpecialPool)
            Button(TEXT("收起"), X + Width - 98, Y + 10, 82, 34, A::SpecialPool);
        else
            Text(FString::Printf(TEXT("准备开战  %d"), (-G.Tick + BattleTime::Hz - 1) / BattleTime::Hz),
                X + Width - 85, Y + 26, 19, Blue);
    }
    const int32 Total = Alpha > 0 ? G.SpecialWeight() : 0;
    // A quick dismissal contracts the cards from their current poses. Unseen cards stay hidden.
    const float VisibleTime = (ExitAge < 0 ? H.Clock : H.SpecialPoolExitAt) - H.SpecialPoolShownAt;
    for (int32 I = 0; I < N; ++I)
    {
        const int32 Index = G.SpecialPool[I];
        const auto& Card = G.HandConfig.Specials[Index];
        const float Center = CX + (I - (N - 1) * .5f) * Step;
        const float Order = float(I) / FMath::Max(1, N - 1);
        const float EnterAge = VisibleTime - PoolEnterStagger * Order;
        if (ExitAge < 0 && EnterAge >= .1f)
        {
            const float Left = Center - CardW / 2;
            Hit(Left, Top, CardW, CardH, A::InspectSpecial, Index);
            if (PoolPreview == &Card)
                Box(Left - 4, Top - 4, CardW + 8, CardH + 8, Gold, 11);
            else if (!Mobile && H.Hits.Last().Contains(H.Pointer))
                Box(Left - 2, Top - 2, CardW + 4, CardH + 4, Paper, 10);
        }
        PoolCard(Card, Center, CY, CardW, CardH, EnterAge, ExitAge - PoolExitStagger * Order);
        if (Alpha <= 0) continue;
        const double Share = double(Card.Weight) / Total;
        const float ShareAlpha = Alpha * EaseInOut(Phase(EnterAge - .13f, .15f));
        Text(FString::Printf(TEXT("池内 %.3g%%"), Share * 100.),
             Center, Y + Height - 24, Mobile ? 14 : 15, Blue.CopyWithNewOpacity(ShareAlpha), Step - 9);
    }
}

void FPaint::SpecialFX(TConstArrayView<FHandSlotRect> Slots)
{
    const auto& Play = G.Hands[H.MySide()].LastSpecial;
    const float Age = (G.Tick - Play.Tick) * BattleTime::Seconds + H.Accumulator;
    if (Play.Tick < 0 || Age < 0 || Age >= 1.f) return;
    const auto& Source = Slots[Play.Source];
    const float From = Source.Mid(), CY = Source.IconY(), Step = Source.Width, Height = Source.Height;
    Sparks(From, CY, Step * .5f, Height * .38f, Age, Play.Hits ? 14 : 7, true, {.45f, 3, 11});
    if (!Play.Hits) return;
    const auto& Rule = G.HandConfig.Specials[Play.Special];
    if (Rule.Effect == ESpecialEffect::Wheel) return; // The wheel owns its reward reveal.
    if (Rule.OnField())
    {
        const float U = Phase(Age, .58f);
        const L Color = Rule.Effect == ESpecialEffect::Freeze ? Blue : RGB(0xff933b);
        const float Size = Step * (1 + EaseOut(U));
        Art(TEXT("card_hd/icons/skill_burst"), From - Size / 2, CY - Height * U - Size / 2,
            Size, Size, true, Color.CopyWithNewOpacity(1 - U), U * PI);
        return;
    }
    const L Trail[] = {Gold, Paper, RGB(0xff82ce), RGB(0xb089ff), Blue};
    for (int32 I = 0; I < G.HandConfig.TotalCapacity(); ++I)
    {
        if (!(Play.Hits & (1 << I))) continue;
        const auto& Target = Slots[I];
        const float To = Target.Mid(), TargetY = Target.IconY();
        // Trail samples follow the same arc at a slight delay, including a hop for self-transforms.
        for (int32 J = 4; J >= 0; --J)
        {
            const float U = (Age - J * .027f) / .34f;
            if (U < 0 || U > 1) continue;
            const float X = FMath::Lerp(From, To, EaseInOut(U));
            const float Y = FMath::Lerp(CY, TargetY, U) - 4 * U * (1 - U) * (Height * .65f + FMath::Abs(To - From) * .1f);
            const float R = (Mobile ? 10.f : 14.f) * (1 - J * .17f);
            Art(TEXT("card_hd/icons/skill_burst"), X - R * 2, Y - R * 2, 4 * R, 4 * R, true, Trail[J]);
            if (!J) Art(TEXT("card_hd/icons/star"), X - R, Y - R, 2 * R, 2 * R, true, L::White, U * PI);
        }
        Sparks(To, TargetY, Target.Width * .62f, Target.Height * .46f, Age - .31f, 11, true, {.42f, 4, 8});
        Shine(To - Target.Width * .42f, Target.Y + 4, Target.Width * .84f, Target.Height - 8, Age - .32f, .42f);
        if (Age > .32f)
        {
            L Tint = Gold;
            Tint.A = 1 - Phase(Age - .72f, .28f);
            const bool Advanced = G.Hands[H.MySide()].Slots[I].Advanced();
            const FString Label = Rule.Effect == ESpecialEffect::Star ?
                FString(Advanced ? TEXT("突破") : TEXT("+1 星")) : Rule.Name;
            Text(Label, To, Target.Y + 16 - EaseOut(Phase(Age - .32f, .6f)) * 22,
                 Mobile ? 16 : 19, Tint, Target.Width, true);
        }
    }
}

void FPaint::DrawPreview(const FCard& C, float X, float Y, float Width)
{
    const int32 Tier = C.DrawTier(0);
    const auto& P = G.HandConfig.StarOdds[Tier - 1];
    const FString Rise = Tier == HandRules::Breakthrough ? FString(TEXT("已突破")) :
        FString::Printf(TEXT("%s后 %s"), Tier == 4 ? TEXT("突破") : TEXT("升星"),
                        *HandPercent(HandRules::Scale - G.HandConfig.StarOdds[Tier][0]));
    const float Mid = X + Width / 2;
    Text(FString::Printf(TEXT("%s  ·  抽到 1 星及以上 %s   %s"), *C.DisplayName(),
                         *HandPercent(HandRules::Scale - P[0]), *Rise),
         Mid, Y + 14, Mobile ? 14 : 17, Gold, Width);
    TArray<FTextPart, TInlineAllocator<4>> Parts;
    Parts.Reserve(2 * (HandRules::Breakthrough + 1));
    for (int32 I = 0; I <= HandRules::Breakthrough; ++I)
    {
        const FString Label = I == HandRules::Breakthrough ? TEXT("突破") : FString::Printf(TEXT("%d星"), I);
        Parts.Add({I ? TEXT("  ") + Label : Label, Paper});
        Parts.Add({HandPercent(P[I]), Gold});
    }
    ColoredLine(MoveTemp(Parts), Mid, Y + 35, Mobile ? 14 : 16, Width);
}

void FPaint::CardOddsDialog()
{
    const auto& C = G.Cards[H.Inspect];
    const int32 Current = C.DrawTier(0);
    constexpr float Width = 896, Height = 502;
    const float X = (W - Width) / 2, Y = (B - Height) / 2;
    H.Hits.Reset();
    Box(-W, -B, 3 * W, 3 * B, RGB(0x070613, .74f));
    Hit(-W, -B, 3 * W, 3 * B, A::CardOdds, 1);
    Frame(X, Y, Width, Height, Panel, RGB(0xbb9441), 13);
    Hit(X, Y, Width, Height, A::None);
    Art(TEXT("card_hd/icons/cards"), X + 26, Y + 18, 42, 42);
    Text(TEXT("卡牌概率"), X + 145, Y + 39, 28, Gold);
    Text(C.DisplayName(), X + 324, Y + 40, 22, Grade[C.Rank], 182);
    Button(TEXT("关闭"), X + Width - 114, Y + 17, 90, 44, A::CardOdds);
    Text(TEXT("抽中该兵种后，根据局外养成决定手牌星级。开局和补牌使用相同概率。"),
         W / 2, Y + 91, 18, Paper, Width - 56);
    const float First = X + 236, Step = 113;
    Box(X + 22, Y + 120, Width - 44, 46, Deep, 5);
    Text(TEXT("局外养成"), X + 100, Y + 143, 18, Dim);
    for (int32 J = 0; J <= HandRules::Breakthrough; ++J)
        Text(J == HandRules::Breakthrough ? TEXT("突破") : FString::Printf(TEXT("%d 星"), J),
             First + J * Step, Y + 143, 19, J == HandRules::Breakthrough ? Gold : Paper);
    for (int32 Tier = 1; Tier <= HandRules::Breakthrough; ++Tier)
    {
        const bool On = Current == Tier;
        const float Mid = Y + 195 + (Tier - 1) * 53;
        if (On) Frame(X + 22, Mid - 24, Width - 44, 48, RGB(0x453627), RGB(0xbb9441), 6);
        else Box(X + 22, Mid - 24, Width - 44, 48, RGB(0x19162a), 5);
        Text(Tier == HandRules::Breakthrough ? TEXT("已突破") : FString::Printf(TEXT("%d 星"), Tier),
             X + 78, Mid, 19, On ? Gold : Paper);
        if (On) Text(TEXT("当前"), X + 146, Mid, 16, Gold);
        for (int32 J = 0; J <= HandRules::Breakthrough; ++J)
            Text(HandPercent(G.HandConfig.StarOdds[Tier - 1][J]), First + J * Step, Mid, 20,
                 On ? Gold : J == HandRules::Breakthrough ? Green : Paper, Step - 8);
    }
    Text(TEXT("0 星保留基础特性。局内合成不改变后续抽牌概率。"), W / 2, Y + 465, 17, Dim);
}

void FPaint::HandProbabilities(float Y)
{
    const int32 Side = H.MySide();
    const auto& Mine = G.HandConfig.MineQuota;
    const auto Towers = G.TowerStatus(Side);
    const auto Odds = G.HandOdds(Side);
    const auto& Deck = G.Deck[Side];
    // On phones the panel shares the battlefield with the new upper hand row.
    const bool ShowRounds = !Odds.LegacyTotal;
    const float RowStep = Mobile ? 23.f : 29.f;
    const float Extra = ShowRounds ? RowStep : 0;
    const float Height = (Mobile ? 180 : 213) + RowStep * Deck.Num() + Extra;
    const float X = 18, Top = (Mobile ? SpecialRow().Top : Y) - Height - 9;
    Frame(X, Top, 666, Height, Panel, Gold, 10);
    Hit(X, Top, 666, Height, A::None);
    Text(TEXT("独立补牌"), X + 66, Top + 26, 19, Gold);
    Text(FString::Printf(TEXT("兵牌 %d 格  %g 秒/张"), G.HandConfig.TroopCapacity, G.DrawInterval(Side) * BattleTime::Step),
         X + 224, Top + 26, 17, Paper, 190);
    Text(G.SpecialPool.IsEmpty() ? FString(TEXT("特殊牌已关闭")) :
         FString::Printf(TEXT("特殊牌 %d 格  %g 秒/张"), G.HandConfig.SpecialCapacity, G.HandConfig.SpecialInterval * BattleTime::Step),
         X + 435, Top + 26, 17, RGB(0xc4a0ff), 220);
    Button(TEXT("收起"), X + 562, Top + 8, 86, 35, A::Odds);
    Text(FString::Printf(TEXT("金矿 %d 座，持有 %d，每 %g 秒补至 %d    防御塔 %d/%d 座，每 %g 秒各塔种补 1"),
         G.BuiltMines(Side), G.Hands[Side].Mines(G.Tick), Mine.Interval * BattleTime::Step, Mine.Limit,
         Towers.TotalCount, Towers.TotalLimit, G.HandConfig.TowerQuota.Interval * BattleTime::Step),
         X + 333, Top + (Mobile ? 54 : 61), 15, Dim, 640);
    const float RanksY = Top + (Mobile ? 84 : 98);
    if (ShowRounds) Text(TEXT("每轮命中"), X + 60, RanksY, 16, Paper);
    Text(ShowRounds ? TEXT("最终概率") : TEXT("兵牌品阶"), X + 60, RanksY + Extra, 16, Paper);
    for (int32 I = 0; I < LegendaryRank; ++I)
    {
        const int32 Rank = ShowRounds ? LegendaryRank - I : I + 1;
        const float CX = X + 174 + I * 136;
        if (ShowRounds)
            Text(FString::Printf(TEXT("%s %d%%"), RankName[Rank], Odds.Rates[Rank - 1]), CX, RanksY, 16, Grade[Rank], 132);
        const FString Rate = FString::Printf(TEXT("%.2f%%"), Odds.Percent(Rank - 1));
        Text(ShowRounds ? Rate : FString(RankName[Rank]) + TEXT(" ") + Rate, CX, RanksY + Extra, 16, Grade[Rank], 132);
    }
    const float Head = Top + (Mobile ? 111 : 132) + Extra;
    Text(TEXT("抽到兵种"), X + 78, Head, 16, Dim);
    Text(TEXT("局外养成"), X + 189, Head, 16, Dim);
    for (int32 I = 0; I < 6; ++I)
        Text(I == 5 ? TEXT("突破") : FString::Printf(TEXT("%d 星"), I), X + 264 + 71 * I, Head, 16, Gold);
    float RowY = Head + RowStep;
    for (const int32 Id : Deck)
    {
        const auto& C = G.Cards[Id];
        const int32 Tier = C.DrawTier(Side);
        const auto& P = G.HandConfig.StarOdds[Tier - 1];
        Box(X + 10, RowY - (RowStep - 3) * .5f, 646, RowStep - 3, Deep, 4);
        Text(C.Name, X + 78, RowY, 16, Grade[C.Rank], 124);
        Text(Tier == 5 ? TEXT("已突破") : FString::Printf(TEXT("%d 星"), Tier), X + 189, RowY, 16, Green);
        for (int32 I = 0; I < 6; ++I)
            Text(HandPercent(P[I]), X + 264 + 71 * I, RowY, 16, I == 5 ? Gold : Paper, 68);
        RowY += RowStep;
    }
    const int32 Rate = G.HandConfig.OverflowGoldPerStar;
    const FString Refund = Rate ? FString::Printf(TEXT("每溢出 1 星返 %d 金"), Rate) : FString(TEXT("溢出不返金"));
    const FString RuleText = G.LegacyMergeOverflow()
        ? FString::Printf(TEXT("同兵种星数相加，0 星作材料加 1 星，满 %d 星突破，%s。"),
                          G.HandConfig.MergeThreshold, *Refund)
        : FString::Printf(TEXT("同兵种星数相加，0 星加 1 星，满 %d 星突破；%d 星再合副牌每星计溢出，%s。"),
                          G.HandConfig.MergeThreshold, G.HandConfig.MergeThreshold - 1, *Refund);
    Text(RuleText, X + 333, Top + Height - (Mobile ? 22 : 32), 15, Dim, 640);
}
