// The wheel is painted in board space. Its origin, rotation and prize all come from the recorded play.
namespace WheelFX
{
constexpr float Stop = 1.42f;
constexpr float RecoilTime = .17f;
static_assert(Stop + RecoilTime <= FWheelSpin::RevealDelay * BattleTime::Seconds);
constexpr float Life = FWheelSpin::Duration * BattleTime::Seconds;
constexpr int32 Sectors = int32(EWheelPrize::Count);
constexpr float Arc = 2.f * PI / Sectors;

// Clockwise from twelve o'clock. The last small recoil settles with the chosen sector exactly under the pin.
float Angle(EWheelPrize Prize, float Age)
{
    const float End = 6 * PI - int32(Prize) * Arc;
    const float U = Phase(Age - .06f, Stop - .06f);
    const float Recoil = Phase(Age - Stop, RecoilTime);
    return FMath::Lerp(-PI * .25f, End, 1 - FMath::Square(1 - U)) + .055f * FMath::Sin(2 * PI * Recoil) * (1 - Recoil);
}

FVector2f Direction(float Radians)
{
    return {FMath::Sin(Radians), -FMath::Cos(Radians)};
}
}

void FPaint::WheelFX(const FWheelSpin& Spin, float FromX, float FromY)
{
    const float Time = (G.Tick - Spin.Start) * BattleTime::Seconds + H.Accumulator;
    if (Time < 0 || Time >= WheelFX::Life) return;
    const auto& Card = G.HandConfig.Specials[Spin.Special];
    const int32 Count = Spin.Results.Num();
    const float K = (Mobile ? .84f : 1.f) * (Count == 3 ? .85f : 1.f);
    const float Opacity = Phase(Time, .10f) * EaseInOut(Phase(WheelFX::Life - Time, .24f));
    const float Exit = 1 - EaseInOut(Phase(WheelFX::Life - Time, .25f));
    const TCHAR* Icons[] = {TEXT("card_hd/icons/coin"), TEXT("card_hd/icons/troop_advanced"),
                            TEXT("card_hd/icons/cards"), TEXT("buildings/abbey/mine")};
    const FString Labels[] = {FString::Printf(TEXT("%d金"), Card.Params[0]), TEXT("突破牌"),
        FString::Printf(TEXT("×%d"), Card.Params[1]), FString::Printf(TEXT("×%d"), Card.Params[2])};
    const uint32 Colors[] = {0xe38b19, 0xc33562, 0x7344ca, 0x168983};
    static_assert(UE_ARRAY_COUNT(Icons) == WheelFX::Sectors && UE_ARRAY_COUNT(Colors) == WheelFX::Sectors &&
                  UE_ARRAY_COUNT(Labels) == WheelFX::Sectors);

    for (int32 Lane = 0; Lane < Count; ++Lane)
    {
        const auto& Result = Spin.Results[Lane];
        const int32 Winner = int32(Result.Prize);
        const float Age = (G.Tick - Spin.LaneStart(Lane)) * BattleTime::Seconds + H.Accumulator;
        const bool Revealed = G.Tick >= Spin.RevealTick(Lane);
        const float RevealAge = (G.Tick - Spin.RevealTick(Lane)) * BattleTime::Seconds + H.Accumulator;
        const float Cover = Revealed && !Result.Cards.IsEmpty() ? EaseOut(Phase(RevealAge, .12f)) : 0.f;
        if (Age <= 0) continue;
        const float Flight = EaseOut(Phase(Age, .26f));
        const float Landed = Age - WheelFX::Stop;
        const float Flash = FMath::Sin(PI * Phase(Landed, .37f));
        const float Angle = WheelFX::Angle(Result.Prize, Age);
        const float X = (Mobile ? 667.f : 780.f) + (Lane - (Count - 1) * .5f) * 390.f * K;
        const float Y = Mobile ? 319.f : 412.f;
        const FVector2f Center(FMath::Lerp(FromX, X, Flight),
            FMath::Lerp(FromY, Y, Flight) - 240.f * Flight * (1 - Flight) - Exit * 26.f);
        const float Scale = K * (.15f + .85f * Flight + .052f * FMath::Sin(PI * Phase(Age, .34f)) +
                                 .055f * Flash - .23f * Exit);
        const float Radius = 158 * Scale;
        const auto Point = [&](float A0, float Distance) { return Center + WheelFX::Direction(A0) * (Radius * Distance); };
        const auto Tint = [&](uint32 Color, float Alpha = 1.f) { return RGB(Color, Alpha * Opacity); };

        // One batch for the bevels, four sectors, chasing lamps and pointer.
        TArray<FSlateVertex> Verts;
        TArray<SlateIndex> Indices;
        Verts.Reserve(3200);
        Indices.Reserve(12000);
        auto Vertex = [&](FVector2f P, L C)
        {
            return Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
                Geo.GetAccumulatedRenderTransform(), FVector2f(Offset) + P * S, FVector2f::ZeroVector, C.ToFColorSRGB()));
        };
        auto Triangle = [&](FVector2f A0, FVector2f B0, FVector2f C0, L Color)
        {
            Indices.Add(Vertex(A0, Color));
            Indices.Add(Vertex(B0, Color));
            Indices.Add(Vertex(C0, Color));
        };
        auto Fan = [&](FVector2f P, float R, L Middle, L Rim, int32 Steps, float Start = 0.f, float Span = 2.f * PI)
        {
            // A one-pixel fringe keeps the circular edges smooth even on the smaller bonus wheels.
            const bool Feather = Rim.A > 0;
            const float Fringe = 1.f / Pixels;
            const int32 Base = Vertex(P, Middle);
            int32 Previous = 0;
            for (int32 I = 0; I <= Steps; ++I)
            {
                const auto Ray = WheelFX::Direction(Start + Span * I / Steps);
                const int32 Index = Vertex(P + Ray * R, Rim);
                if (Feather) Vertex(P + Ray * (R + Fringe), Rim.CopyWithNewOpacity(0));
                if (I > 0)
                {
                    Indices.Add(Base);
                    Indices.Add(Previous);
                    Indices.Add(Index);
                    if (Feather)
                    {
                        Indices.Add(Previous);
                        Indices.Add(Previous + 1);
                        Indices.Add(Index);
                        Indices.Add(Index);
                        Indices.Add(Previous + 1);
                        Indices.Add(Index + 1);
                    }
                }
                Previous = Index;
            }
        };
        const auto Disc = [&](float R, uint32 Color)
        {
            Fan(Center, R * Radius, Tint(Color), Tint(Color), R > .3f ? 96 : 40);
        };
        const float Halo = 1.35f + .24f * Flash;
        Fan(Center, Radius * Halo, Tint(0xffbe43, .8f), Tint(0xffac24, 0), 72);
        for (int32 I = 0; I < 18; ++I)
        {
            const float A0 = I * PI / 9 + .48f * Age;
            Triangle(Point(A0 - .06f, .94f), Point(A0, Halo - .17f * (I % 2)), Point(A0 + .06f, .94f),
                     Tint(0xffdc64, .27f + .52f * Flash));
        }
        Disc(1.026f, 0x241022);
        Disc(1.f, 0xffec98);
        Disc(.982f, 0xeb942d);
        Disc(.956f, 0x813526);
        Disc(.875f, 0xffcc48);
        Disc(.85f, 0x321228);
        for (int32 I = 0; I < WheelFX::Sectors; ++I)
        {
            const float A0 = Angle + I * WheelFX::Arc;
            const bool Lit = Landed >= 0 && Winner == I;
            const L Color = Tint(Colors[I]);
            const L EdgeTint = Lit ? Tint(0xffe774) : Color * L(.42f, .42f, .45f, 1.f);
            Fan(Center, Radius * .838f, Color, EdgeTint, 24, A0 - .5f * WheelFX::Arc, WheelFX::Arc);
            if (Lit)
                Fan(Center, Radius * .805f, Tint(0xfff5ad), Color, 24, A0 - .5f * WheelFX::Arc, WheelFX::Arc);
            const float Divide = A0 - WheelFX::Arc * .5f;
            Triangle(Center, Point(Divide - .016f, .85f), Point(Divide + .016f, .85f), Tint(0xffe493));
        }
        for (int32 I = 0; I < 24; ++I)
        {
            const float A0 = I * PI / 12.f;
            const auto P = Point(A0, .916f);
            const float Glow = Landed >= 0 ? .8f + .2f * FMath::Cos(18.f * Landed) :
                .5f + .5f * FMath::Cos(3.f * A0 - 19.f * Age);
            Fan(P, Radius * .032f, Tint(0x54212b), Tint(0x54212b), 12);
            Fan(P, Radius * .025f, Tint(0xfffbd3), FMath::Lerp(Tint(0xed6a1a), Tint(0xffea67), Glow), 12);
            if (Glow > .65f) Fan(P, Radius * .079f, Tint(0xffed86, Glow - .3f), Tint(0xffd029, 0), 12);
        }
        Disc(.225f, 0x321228);
        Disc(.207f, 0xffd456);
        Disc(.176f, 0x57214e);
        if (Cover > 0)
            Fan(Center, Radius * .842f, Tint(0x663257, Cover), Tint(0x201331, .89f * Cover), 96);

        // Fixed red pointer with a gold border above the rotating face.
        for (int32 Layer = 0; Layer < 3; ++Layer)
        {
            const float Half = Radius * (.165f - .034f * Layer);
            const float Tip = .775f + Layer * .046f;
            const FVector2f Top = Point(0, 1.105f - .020f * Layer);
            Triangle(Top - FVector2f(Half, 0), Top + FVector2f(Half, 0), Point(0, Tip),
                     Tint(Layer == 0 ? 0x301126 : Layer == 1 ? 0xffeb82 : 0xf33b47));
        }
        Draw::MakeCustomVerts(List, ++Z, FSlateResourceHandle(), Verts, Indices, nullptr, 0, 0);

        const float Star = Radius * .29f;
        Art(TEXT("card_hd/icons/star"), Center.X - Star / 2, Center.Y - Star / 2, Star, Star, true,
            Tint(0xffffff, 1 - Cover), Angle * .6f);
        for (int32 I = 0; I < WheelFX::Sectors; ++I)
        {
            const bool Won = Landed >= 0 && Winner == I;
            const auto P = Point(Angle + I * WheelFX::Arc, .515f);
            const float Zoom = Scale * (Won ? 1.06f + .18f * Flash : 1.f);
            const float Size = (I == int32(EWheelPrize::Breakthrough) ? 78 : 55) * Zoom;
            const float Lift = 7 * Scale;
            const L Color = Tint(0xffffff, (Landed < 0 || Won ? 1.f : .65f) * (1 - Cover));
            Art(Icons[I], P.X - Size / 2, P.Y - Lift - Size / 2, Size, Size, true, Color);
            const float TextAlpha = Phase(Flight - .86f, .14f);
            if (TextAlpha > 0)
                Text(Labels[I], P.X, P.Y + 26 * Scale, 19 * Scale,
                     Color.CopyWithNewOpacity(Color.A * TextAlpha), 76 * Scale, true);
        }
        if (Landed >= 0)
        {
            Sparks(Center.X, Center.Y, Radius * 1.59f, Radius * 1.53f, Landed, 28, true, {.54f, 6 * K, 19 * K});
            Sparks(Center.X, Center.Y - Radius * .63f, Radius * .71f, Radius * .61f, Landed, 11, true, {.41f, 4 * K, 9 * K});
        }
        if (Revealed && !Result.Cards.IsEmpty())
        {
            // Paint the awarded faces, never the current contents of slots that might have changed.
            const int32 Num = Result.Cards.Num();
            const int32 Cols = Num <= 3 ? Num : FMath::CeilToInt(FMath::Sqrt(float(Num) * 2.f));
            const int32 Rows = FMath::DivideAndRoundUp(Num, Cols);
            const float CW = FMath::Min3(156.f, 340.f / Cols - 10.f, (226.f / Rows - 8.f) / 1.34f);
            const float CH = CW * 1.34f;
            const float Pop = EaseOut(Phase(RevealAge, .18f)) + .07f * FMath::Sin(PI * Phase(RevealAge, .26f));
            const float Zoom = K * Pop * (1 - Exit);
            if (Zoom > .12f)
            {
                TGuardValue<FVector2D> Pivot(Offset, Offset + FVector2D(Center) * S);
                TGuardValue<float> CardZoom(S, S * Zoom);
                TGuardValue<float> FontZoom(Pixels, Pixels * Zoom);
                for (int32 I = 0; I < Num; ++I)
                {
                    const int32 Row = I / Cols, Across = FMath::Min(Cols, Num - Row * Cols);
                    const float Left = (I % Cols - (Across - 1) * .5f) * (CW + 10) - CW * .5f;
                    const float Top = (Row - (Rows - 1) * .5f) * (CH + 8) - CH * .5f;
                    Box(Left - 3, Top - 3, CW + 6, CH + 6, RGB(0xffdc72), 10);
                    // At the smallest scales a glint replaces text below Slate's minimum font size.
                    if (Zoom >= K * .45f)
                    {
                        ChoiceFace(Result.Cards[I], Left, Top, CW, CH, H.MySide());
                        Shine(Left + 2, Top + 2, CW - 4, CH - 4, RevealAge - .1f, .36f);
                    }
                    else
                    {
                        Box(Left, Top, CW, CH, RGB(0x502453), 7);
                        Art(TEXT("card_hd/icons/star"), Left + CW * .2f, Top + CH * .2f, CW * .6f, CH * .6f);
                    }
                }
            }
        }
        if (Flight < .94f) continue;
        FString Caption = Card.Name;
        if (Revealed)
        {
            switch (Result.Prize)
            {
            case EWheelPrize::Gold:
                Caption = FString::Printf(TEXT("金币 +%d"), Result.Value);
                if (Result.Value < Card.Params[0])
                    Caption += FString::Printf(TEXT("  还款 %d"), Card.Params[0] - Result.Value);
                break;
            case EWheelPrize::Breakthrough:
                Caption = TEXT("突破牌  ") + G.Cards[Result.Value].BattleName(H.MySide(), EUnitForm::Advanced);
                break;
            case EWheelPrize::Specials: Caption = FString::Printf(TEXT("特殊牌 ×%d"), Result.Value); break;
            case EWheelPrize::Mines: Caption = FString::Printf(TEXT("金矿卡 ×%d"), Result.Value); break;
            case EWheelPrize::Count: break;
            }
        }
        const float BW = (Revealed ? 286 : 220) * Scale, BH = 50 * Scale;
        const float Left = Center.X - BW * .5f, Top = Center.Y + Radius * .94f;
        Frame(Left - 2, Top - 2, BW + 4, BH + 4, Tint(0x723027), Tint(0x2e1329), 10 * Scale);
        Frame(Left, Top, BW, BH, Tint(Revealed ? 0x862340 : 0x301942), Tint(0xffdf73), 9 * Scale);
        Text(Caption, Center.X, Top + BH * .5f, (25 + Flash * 3) * Scale, Tint(0xffec91), BW - 22 * Scale, true);
        if (Revealed && RevealAge < .43f) Shine(Left + 2, Top + 2, BW - 4, BH - 4, RevealAge, .43f);
    }
}
