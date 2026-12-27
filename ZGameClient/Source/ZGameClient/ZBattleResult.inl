// Included by ZLandscapeUI.cpp. All team data below is in viewer order, including for the red peer.
struct FResultSide
{
    int32 Team, Area, Kills, Remaining, Outcome;
    bool Square;
    float HP, Damage = 0;

    FResultSide(const FBattle& Game, int32 Side)
        : Team(Side), Area(Game.Area(Side)), Kills(Game.Kills[Side]), HP(Game.Tiles[Game.Castle[Side]].HP)
    {
        Square = Game.RTS();
        Outcome = Game.Winner < 0 ? 0 : Game.Winner==Side ? 1 : -1;
        Remaining = FMath::RoundToInt(100.0 * HP / FMath::Max(1.,double(Game.Tiles[Game.Castle[Side]].MaxHP)));
        for (const auto& Entry : Game.Reports[Side])
            Damage += float(Entry.Damage);
    }
};

const TCHAR* ResultReason(const FResultSide& Mine, const FResultSide& Enemy)
{
    // Castle destruction takes precedence even on the final tick. Kills never break a tie.
    if (Mine.HP <= 0 && Enemy.HP <= 0) return TEXT("双方主城同时失守");
    if (Mine.HP <= 0) return TEXT("我方主城失守");
    if (Enemy.HP <= 0) return TEXT("攻破敌方主城");
    if (Mine.Square)
        return Mine.Outcome == 0 ? TEXT("主城剩余生命比例相同") :
               Mine.Outcome > 0 ? TEXT("时间到，主城生命比例领先") : TEXT("时间到，主城生命比例落后");
    if (Mine.Area != Enemy.Area)
        return Mine.Area > Enemy.Area ? TEXT("时间到 · 领地领先") : TEXT("时间到 · 领地落后");
    if (Mine.HP != Enemy.HP)
        return Mine.HP > Enemy.HP ? TEXT("领地相同，主城生命更高") : TEXT("领地相同，主城生命更低");
    return TEXT("领地与主城生命均相同");
}

void FPaint::BattleResult()
{
    const FResultSide Sides[] = {{G, H.MySide()}, {G, 1 - H.MySide()}};
    const bool Drawn = G.Winner < 0, Won = G.Winner == H.MySide();
    const float K = Mobile ? .74f : 1.f;
    const float CX = W * .5f, Top = (B - 930 * K) * .5f, Y = Top + 244 * K;
    const float Age = H.ResultAge();
    const L Accent = Drawn ? RGB(0xbce7ff) : Won ? Gold : RGB(0xff9d93);
    const L TeamInk[] = {RGB(0x6edfff), RGB(0xff8094)};

    // Keep the final board in view. Only the heading moves, never the controls or their hit boxes.
    Box(-W, -B, 3 * W, 3 * B, RGB(0x09071c, .58f + .16f * Phase(Age, .24f)));
    Hit(-W, -B, 3 * W, 3 * B, A::None);
    Art(TEXT("common/results/board"), CX - 550*K, Y, 1100*K, 560*K);
    const float Pop = Age < .22f ? .73f + .32f * EaseOut(Phase(Age, .22f))
                                 : 1.05f - .05f * EaseInOut(Phase(Age - .22f, .16f));
    Art(Drawn ? TEXT("common/results/draw") : Won ? TEXT("common/results/victory") : TEXT("common/results/defeat"),
        CX - 410*K*Pop, Top + (150 - 150*Pop)*K, 820*K*Pop, 300*K*Pop);
    if (Won)
    {
        Sparks(CX, Top + 169*K, 544*K, 147*K, Age - .12f, 26, true, {1.f, 8*K, 16*K});
        Sparks(CX - 266*K, Top + 126*K, 0, 0, FMath::Fmod(Age, 3.f), 1, true, {.52f, 28*K, 0});
    }
    Text(ResultReason(Sides[0], Sides[1]), CX, Y + 84*K, 31*K, Accent, 308*K, true);

    for (int32 I : {0, 1})
    {
        const int32 Team = Sides[I].Team;
        const float X = CX + (I ? 391 : -391)*K;
        Art(Team ? TEXT("common/results/red") : TEXT("common/results/blue"), X - 112*K, Y + 115*K, 224*K, 328*K);
        Art(AbbeySite(G, G.Tiles[G.Castle[Team]]), X - 90*K, Y + 156*K, 180*K, 180*K);
        Text(I ? TEXT("敌方") : TEXT("我方"), X, Y + 364*K, 33*K, L::White, 150*K, true, {1, 1}, 2*K);
    }

    auto Row = [&](float At, const TCHAR* Icon, const TCHAR* Label, float Mine, float Enemy, bool Health = false)
    {
        const float Mid = Y + At*K;
        Box(CX - 261*K, Mid - 28*K, 522*K, 56*K, RGB(0x0c0b1e, .58f), 9*K);
        Art(Icon, CX - 76*K, Mid - 18*K, 36*K, 36*K);
        Text(Label, CX + 22*K, Mid, 25*K, Paper, 129*K);
        // Preserve a surviving castle below 1 HP and make a fractional tiebreak visible.
        const bool Close = Health && Mine != Enemy && FMath::RoundToInt(Mine) == FMath::RoundToInt(Enemy);
        for (int32 I : {0, 1})
        {
            const float Value = I ? Enemy : Mine;
            const bool Behind = Value < (I ? Mine : Enemy);
            const FString Number = Close ? FString::SanitizeFloat(Value, 0)
                : FString::FromInt(Health && Value > 0 ? FMath::Max(1, FMath::RoundToInt(Value)) : FMath::RoundToInt(Value));
            Text(Number, CX + (I ? 186 : -186)*K, Mid, 34*K, Behind ? Dim : TeamInk[Sides[I].Team], 140*K);
        }
    };
    Row(170, TEXT("card_hd/icons/property_1"), TEXT("主城生命"), Sides[0].HP, Sides[1].HP, true);
    if (G.RTS()) Row(238, TEXT("card_hd/icons/skill_camp"), TEXT("主城剩余 (%)"), Sides[0].Remaining, Sides[1].Remaining);
    else
    {
    Row(238, TEXT("card_hd/icons/skill_camp"), TEXT("占领格数"), Sides[0].Area, Sides[1].Area);
    // As on the in-battle HUD, neutral cells occupy the unfilled part of the track.
    Frame(CX - 260*K, Y + 276*K, 520*K, 18*K, Deep, Edge, 5*K);
    for (int32 I : {0, 1})
    {
        const float Width = 512*K * Sides[I].Area / G.Tiles.Num();
        if (Width <= 0) continue;
        const int32 Team = Sides[I].Team;
        Gradient(CX + (I ? 256*K - Width : -256*K), Y + 280*K, Width, 10*K,
                 TeamInk[Team], Team ? RGB(0xc73159) : RGB(0x257bcf), 2*K);
    }
    }
    Row(332, TEXT("card_hd/icons/battle"), TEXT("击杀数"), Sides[0].Kills, Sides[1].Kills);
    Row(400, TEXT("card_hd/icons/property_2"), TEXT("兵种伤害"), Sides[0].Damage, Sides[1].Damage);

    const int32 Seconds = FMath::Max(0, G.Tick) / BattleTime::Hz;
    const FString Map = G.Maps[H.MapIndex]->GetStringField(TEXT("name"));
    const FString Status = H.Watching() ? TEXT("回放结束") : H.Online() ? TEXT("在线对战")
                           : G.GMUsed ? TEXT("本局已使用 GM，不计战绩") : TEXT("");
    ColoredLine({{Map, Paper}, {TEXT("    ·    用时"), Dim},
                 {FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60), Gold},
                 {Status.IsEmpty() ? Status : TEXT("    ·    ") + Status, Accent}},
                CX, Y + 478*K, 24*K, 924*K);

    auto ResultButton = [&](float Center, A Action, const TCHAR* Name, bool Primary)
    {
        const float X = Center - 164*K, Base = Top + 830*K;
        Hit(X, Base, 328*K, 100*K, Action);
        const bool Pressed = H.PressingResult(Action);
        const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
        const float At = Base + (Pressed ? 4 : Hover ? -3 : 0)*K;
        Art(Primary ? TEXT("common/results/primary") : TEXT("common/results/secondary"), X, At, 328*K, 100*K,
            true, Pressed ? RGB(0xd3ccdc) : Hover ? L(1.2f, 1.2f, 1.2f) : L::White);
        Text(Name, Center, At + 44*K, 32*K, Primary ? Deep : Paper, 208*K, !Primary);
    };
    const bool Rematch = !H.Online();
    ResultButton(Rematch ? CX - 182*K : CX, A::Home, TEXT("返回大厅"), !Rematch);
    if (Rematch)
        ResultButton(CX + 182*K, H.Watching() ? A::ReplayRestart : A::Play, H.Watching() ? TEXT("再看一次") : TEXT("重新开战"), true);
}
