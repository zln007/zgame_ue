// Replay controls share the lobby's card frames, ink and gold ornaments.
static FString ReplayTime(int32 Tick)
{
    const int32 Seconds = FMath::Max(0, Tick) / BattleTime::Hz;
    return Tick < 0 ? FString::Printf(TEXT("-%d"), FMath::DivideAndRoundUp(-Tick, BattleTime::Hz))
                    : FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60);
}

void FPaint::ReplayList()
{
    H.Hits.Reset();
    Box(-W, -B, W * 3, B * 3, RGB(0x091a2e, .78f));
    Hit(-W, -B, W * 3, B * 3, A::ReplayDismiss);
    const float K = Mobile ? .8f : 1.f;
    const float X = W / 2 - 535*K, Y = B / 2 - 379*K, Width = 1070*K, Height = 758*K;
    Board(X, Y, Width, Height);
    Hit(X, Y, Width, Height, A::None);
    Text(TEXT("对战回放"), X + 151*K, Y + 66*K, 38*K, Gold, 218*K, true);
    Text(FString::Printf(TEXT("共 %d 场"), H.Recordings.Num()), X + 320*K, Y + 69*K, 21*K, Hall::Cream, 110*K);
    Button(TEXT("返回"), X + Width - 164*K, Y + 37*K, 122*K, 54*K, A::ReplayDismiss, 0, false, 23*K);
    Box(X + 36*K, Y + 114*K, Width - 72*K, 2*K, Hall::Rim);
    if (H.Recordings.IsEmpty())
    {
        Art(TEXT("common/lobby/swords"), W/2 - 44*K, B/2 - 102*K, 88*K, 88*K);
        Text(TEXT("暂无对战录像"), W/2, B/2 + 28*K, 32*K, Gold);
        Text(TEXT("打完一场单机对战，或作为房主完成直连对战后，录像会保存在这里。"),
             W/2, B/2 + 86*K, 21*K, Paper, Width - 110*K);
        return;
    }
    const float Top = Y + 134*K, Step = 118*K, View = 584*K;
    auto& Scroll = H.ReplayScroll;
    BeginList(Scroll, X + 36*K, Top, Width - 72*K, View, Step, Step * H.Recordings.Num() - 8*K);
    for (int32 I = 0; I < H.Recordings.Num(); ++I)
    {
        const float At = Top + I * Step - Scroll.Offset;
        if (At + Step < Top || At >= Top + View) continue;
        const auto& R = H.Recordings[I];
        const float Left = X + 40*K, Mid = At + 55*K, Span = Width - 86*K;
        Hit(Left, At, Span, 108*K, A::ReplayPick, I);
        const bool Hover = !Mobile && !H.Hits.IsEmpty() && H.Hits.Last().Contains(H.Pointer);
        Frame(Left, At, Span, 108*K, Hover ? Hall::Lake : Hall::Ink, Hover ? Gold : Hall::Rim, 10*K);
        const FRow* Map = G.Maps.FindByPredicate([&](const FRow& M) { return M->GetIntegerField(TEXT("id")) == R.MapId; });
        const TCHAR* Scene = Hall::MapArt(R.MapId);
        Cover(Scene ? Scene : TEXT("common/lobby/vista"), Left + 10*K, At + 10*K, 147*K, 88*K);
        const FString Name = Map ? (*Map)->GetStringField(TEXT("name")) : FString::Printf(TEXT("地图 %d"), R.MapId);
        Text(R.Supported ? Name : TEXT("版本不兼容"), Left + 271*K, Mid - 18*K, 25*K, Hall::Cream, 205*K, true);
        Text(R.Date.ToString(TEXT("%Y-%m-%d  %H:%M")), Left + 271*K, Mid + 18*K, 18*K, Dim, 205*K);
        const FString Mode = R.Online ? TEXT("双人直连") : R.HandMode ? TEXT("手牌战场") : TEXT("建造战场");
        Text(R.Supported ? Mode : TEXT("无法载入"), Left + 489*K, Mid - 18*K, 22*K, Paper);
        Text(FString::Printf(TEXT("规则 %u"), R.Version), Left + 489*K, Mid + 18*K, 18*K, Dim);
        const TCHAR* Outcome = R.Winner == -2 ? TEXT("历史录像") : R.Winner < 0 ? TEXT("平局") :
            R.Winner ? TEXT("红方胜") : TEXT("蓝方胜");
        Text(Outcome, Left + 692*K, Mid - 18*K, 24*K, R.Winner < 0 ? Gold : R.Winner ? Red : Blue, 154*K, true);
        Text(R.Frames ? ReplayTime(R.Frames - BattleTime::Countdown) : TEXT("—"), Left + 692*K, Mid + 18*K, 20*K, Paper);
        Button(R.Supported ? TEXT("播放") : TEXT("详情"), Left + 815*K, At + 23*K, 145*K, 62*K,
               A::ReplayPick, I, false, 24*K, R.Supported);
    }
    EndList();
}

void FPaint::ReplayControls()
{
    const auto& Match = *H.Match;
    const int32 Tick = H.ScrubTick.Get(Match.DisplayTick(G));
    const float Frac = float(Tick + BattleTime::Countdown) / FMath::Max(1, Match.Tape.Hashes.Num());
    const float X = Mobile ? 143 : W/2 - 384, Y = Mobile ? 60 : 69, Width = Mobile ? 678 : 768;
    const float Left = X + 235, Right = X + Width - 71, Mid = Y + 25;
    Frame(X, Y, Width, 50, RGB(0x10182b,.97f), RGB(0xa5824d), 11);
    Hit(X, Y, Width, 50, A::None);
    Button(H.ReplayHeld ? TEXT("继续") : TEXT("暂停"), X + 6, Y + 5, 69, 40, A::ReplayHold, 0, H.ReplayHeld, 17);
    Button(TEXT("−5秒"), X + 80, Y + 5, 61, 40, A::ReplayJump, -5, false, 16);
    Button(TEXT("+5秒"), X + 146, Y + 5, 61, 40, A::ReplayJump, 5, false, 16);
    Text(ReplayTime(Tick), Left + 6, Mid, 17, Gold, 51);
    Text(ReplayTime(Match.LastTick()), Right + 36, Mid, 17, Paper, 58);
    const float Start = Left + 44, End = Right - 6, Knob = FMath::Lerp(Start, End, Frac);
    Box(Start, Mid-4, End-Start, 8, Raised, 4);
    if (Knob > Start) Box(Start, Mid-4, Knob-Start, 8, Gold, 4);
    Frame(Knob-9, Mid-10, 18, 20, H.ReplayBusy() ? Paper : Gold, Deep, 8);
    Hit(Start, Y, End - Start, 50, A::ReplayScrub);
    if (Match.Seeking()) Text(TEXT("正在定位…"), X+Width/2, Y+68, 17, Paper);
}
