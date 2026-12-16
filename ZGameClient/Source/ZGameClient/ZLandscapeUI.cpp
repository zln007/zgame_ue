#include "ZLandscapeUI.h"
#include "Algo/Count.h"
#include "ZBattleHUD.h"
#include "ZTable.h"
#include "ZCourtyard.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Fonts/CompositeFont.h"

namespace
{
using namespace ZGame;
using A = EZAction;
using L = FLinearColor;
using Draw = FSlateDrawElement;
L RGB(uint32 V, float Alpha = 1)
{
    L C = L::FromSRGBColor(FColor((V >> 16) & 255, (V >> 8) & 255, V & 255));
    C.A = Alpha;
    return C;
}
const L Deep = RGB(0x100d20), Panel = RGB(0x211b34), Edge = RGB(0x584970), Raised = RGB(0x35294f),
        Paper = RGB(0xf3edf9), Dim = RGB(0xc1b6d4), Gold = RGB(0xffda67), Blue = RGB(0x61e6ff), Red = RGB(0xff6987),
        Green = RGB(0x91f296), SkyBlue = RGB(0x4caaff);
const L Grade[] = {Dim, RGB(0x86da61), SkyBlue, RGB(0xbf68ff), RGB(0xffb43d), RGB(0xff7557)};
const TCHAR* RankName[] = {TEXT("全部"), TEXT("普通"), TEXT("稀有"), TEXT("史诗"), TEXT("传说")};
const TCHAR* Markers[] = {TEXT("mine"),         TEXT("tower"),        TEXT("barracks_50"),
                          TEXT("barracks_100"), TEXT("barracks_250"), TEXT("mystery")};
FString BattleIdle(const FCardIdle& C, int32 Index)
{
    return FString::Printf(TEXT("battleunits/%s%s/idle/%d"), *C.Dir, C.HDIdle ? TEXT("/hd") : TEXT(""), Index + 1);
}
FString Portrait(const FCardIdle& C, int32 Index = 0)
{
    if (!C.CardDir.IsEmpty())
        return C.CardDir / FString::FromInt(Index + 1);
    return BattleIdle(C, Index);
}

FString StatIcon(const FCard& C, int32 Key)
{
    if (Key == 8 && C.Flying)
        return TEXT("card_hd/icons/career_7");
    return FString::Printf(TEXT("card_hd/icons/property_%d"), Key);
}

constexpr int32 StatKeys[] = {1, 2, 4, 5, 7, 9, 6, 8, 3};
constexpr int32 TraitTip = 10, SkillTip = 12;
const L LockedInk = RGB(0xaaa9bb);
const FCardAbility& AbilityForTip(const FCard& Card, int32 Key)
{
    return Key >= SkillTip ? Card.StarSkills[Key - SkillTip] : Card.Traits[Key - TraitTip];
}
bool AbilityUnlocked(const FCard& Card, int32 Key, int32 Side = 0, EUnitForm Form = EUnitForm::Standard)
{
    // An explicit spawn form or an enemy cannot inherit the player's breakthrough.
    if (Key == TraitTip + 1 && (Side || Form != EUnitForm::Standard))
        return Form == EUnitForm::Advanced;
    if (Key >= SkillTip)
        return Key - SkillTip < Card.BattleStars(Side, Form);
    return Key == TraitTip || Card.Advanced;
}
constexpr float StarStepDelay = .07f;
constexpr float BreakBannerHalfWidth = 134.f;
float Phase(float Seconds, float Duration)
{
    return FMath::Clamp(Seconds / Duration, 0.f, 1.f);
}
float EaseOut(float T)
{
    return 1 - FMath::Cube(1 - T);
}
float EaseInOut(float T)
{
    return .5f - .5f * FMath::Cos(PI * T);
}
const TCHAR* StatLabels[] = {TEXT(""),     TEXT("生命"), TEXT("攻击"), TEXT("知识"), TEXT("防御"),
                             TEXT("攻速"), TEXT("暴击"), TEXT("射程"), TEXT("移速"), TEXT("出兵")};
float Stat(const FCard& Card, int32 Key, EUnitForm Form = EUnitForm::Standard)
{
    const auto& C = Card.Spec(Card.LobbyForm(Form));
    const float Values[] = {
        0, C.MaxHP(Card.Stars), C.AttackPower(Card.Stars), float(C.Knowledge), C.Armor(Card.Stars), 1.f / C.Interval, C.Crit * 100,
        C.AttackRange(Card.Stars) + 1, C.Speed * C.MoveScale(Card.Stars), C.Spawn};
    return Values[Key];
}

FString StatText(float Value, int32 Key, bool Difference = false)
{
    const TCHAR* Suffix[] = {TEXT(""),   TEXT(""),  TEXT(""),    TEXT(""), TEXT(""),
                             TEXT("/s"), TEXT("%"), TEXT(" 格"), TEXT(""), TEXT(" s")};
    const int32 Digits = (Key == 5 || Key == 8) ? 2 :
        Key == 9 || ((Key == 2 || Key == 4) && !FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value))) ? 1 : 0;
    return FString::Printf(TEXT("%s%.*f%s"), Difference && Value > 0 ? TEXT("+") : TEXT(""), Digits, Value,
                           Suffix[Key]);
}

FString TowerIcon(const FRow& T)
{
    return AbbeyTower(T);
}
FString SiteName(const FBattle& G, const FTile& T, int32 Player)
{
    if (T.Site == ESite::Castle)
        return T.Side != Player ? TEXT("敌方主城") : TEXT("我方主城");
    if (T.Site == ESite::Tower)
        return G.Towers[T.Tower]->GetStringField(TEXT("name"));
    if (T.Site == ESite::Camp)
        return G.Cards[T.Card].BattleName(T.Side, T.CampForm()) + TEXT("营");
    if (T.Site == ESite::Mine)
        return TEXT("金矿");
    if (T.Marker >= 0 && T.Side == Player)
    {
        static const TCHAR* Names[] = {TEXT("金矿"),     TEXT("防御塔"),   TEXT("普通兵营"),
                                       TEXT("进阶兵营"), TEXT("高级兵营"), TEXT("神秘地块")};
        return Names[T.Marker];
    }
    if (T.Terrain)
        return G.Terrain[T.Terrain]->GetStringField(TEXT("name"));
    return T.Ruin ? TEXT("废墟") : T.Side == Player ? TEXT("我方领地") : TEXT("敌方领地");
}

FString TerrainInfo(const FBattle& G, const FTile& T)
{
    if (T.Terrain == 102)
        return TEXT("水地仅允许飞行单位通过");
    if (T.Terrain == 103)
        return FString::Printf(TEXT("地面单位每秒受 %g 点伤害，离开后持续 %g 秒"),
                               G.Terrain[T.Terrain]->GetNumberField(TEXT("damage")),
                               G.Terrain[T.Terrain]->GetNumberField(TEXT("linger")));
    if (T.Terrain == 101)
        return FString::Printf(TEXT("减速并每秒损失 %g%% 最大生命，离开后持续 %g 秒"),
                               G.Terrain[T.Terrain]->GetNumberField(TEXT("maxHpPercent")),
                               G.Terrain[T.Terrain]->GetNumberField(TEXT("linger")));
    if (T.Terrain == 104)
    {
        const auto& Rule = G.Terrain[T.Terrain];
        return FString::Printf(TEXT("减速 %.0f%%，停留 %g 秒后冰冻 %g 秒"),
                               (1. - Rule->GetNumberField(TEXT("slowFactor"))) * 100,
                               Rule->GetNumberField(TEXT("freezeDelay")), Rule->GetNumberField(TEXT("freezeDuration")));
    }
    return {};
}
// Both painting and input use the same uniform scale, including editor DPI.
float LocalScale(const FGeometry& Geo, const AZBattleHUD& HUD)
{
    return Geo.GetLocalSize().X / HUD.Screen.X;
}

struct FPaint
{
    AZBattleHUD& H;
    const FBattle& G;
    const FSoldier* InspectedSoldier;
    const FGeometry& Geo;
    FSlateWindowElementList& List;
    int32 Z;
    float S, W, B, DPI, Pixels;
    bool Mobile;
    bool GrayCard = false;
    FVector2D Offset;
    TOptional<FSlateRect> BreakBounds;
    FZScroll* Clip = nullptr;
    TArray<int32, TInlineAllocator<32>> LiveCounts[2];
    TArray<int32, TInlineAllocator<32>> AdvancedCounts;
    TArray<int32, TInlineAllocator<22 * 14>> CampCounts;
    int32 ArmyCount = 0;
    FPaint(AZBattleHUD& HUD, const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer)
        : H(HUD), G(H.Game), InspectedSoldier(H.InBattle ? G.Soldier(H.SelectedSoldier) : nullptr),
          Geo(Geometry), List(Elements), Z(Layer)
    {
        Mobile = H.Mobile;
        W = Mobile ? 1334 : 1920;
        B = Mobile ? 750 : 1080;
        const float D = LocalScale(Geo, H);
        S = H.Ratio * D;
        DPI = Geo.GetAccumulatedLayoutTransform().GetScale();
        Pixels = S * DPI;
        Offset = H.Origin * D;
        H.Hits.Reset();
        for (auto* Scroll : {&H.UnitDetails, &H.Ranks[0], &H.Ranks[1], &H.Abilities, &H.Candidates, &H.GMList,
                             &H.Troops, &H.AIChain, &H.AIGrid, &H.AITemplates})
            Scroll->Bounds = {};
    }
    FPaintGeometry Rect(float X, float Y, float Width, float Height) const
    {
        return Geo.ToPaintGeometry(FVector2f(Width * S, Height * S),
                                   FSlateLayoutTransform(FVector2f(Offset.X + X * S, Offset.Y + Y * S)));
    }
    void Box(float X, float Y, float Width, float Height, L Color, float Radius = 0)
    {
        if (Width <= 0 || Height <= 0)
            return;
        FSlateRoundedBoxBrush Brush(L::White, Radius * S);
        Draw::MakeBox(List, ++Z, Rect(X, Y, Width, Height), &Brush, ESlateDrawEffect::None, Color);
    }
    void Gradient(float X, float Y, float Width, float Height, L Top, L Bottom, float Radius = 0)
    {
        TArray<FSlateGradientStop> Stops;
        Stops.Emplace(FVector2f(0, 0), Top);
        Stops.Emplace(FVector2f(0, Height * S), Bottom);
        Draw::MakeGradient(List, ++Z, Rect(X, Y, Width, Height), MoveTemp(Stops), Orient_Horizontal,
                           ESlateDrawEffect::None, FVector4f(Radius * S, Radius * S, Radius * S, Radius * S));
    }
    void Frame(float X, float Y, float Width, float Height, L Color = Panel, L Stroke = Edge, float R = 6)
    {
        Box(X, Y, Width, Height, Stroke, R);
        Box(X + 1.5, Y + 1.5, Width - 3, Height - 3, Color, FMath::Max(R - 1, 0.f));
    }
    void Hit(float X, float Y, float Width, float Height, A Action, int32 Index = 0, int32 InlineLink = INDEX_NONE)
    {
        FVector2D Min(X, Y), Max(X + Width, Y + Height);
        if (Clip)
        {
            Min = Min.ComponentMax(Clip->Bounds.Min);
            Max = Max.ComponentMin(Clip->Bounds.Max);
        }
        if (Max.X > Min.X && Max.Y > Min.Y)
            H.Hits.Add({Min, Max, Action, Index, InlineLink});
    }
    void BeginList(FZScroll& Scroll, float X, float Y, float Width, float Height, float Step, float ContentSize,
                   EOrientation Orientation = Orient_Vertical)
    {
        Clip = &Scroll;
        Scroll.Bounds = {{X, Y}, {X + Width, Y + Height}};
        Scroll.Step = Step;
        Scroll.Orientation = Orientation;
        Scroll.MaxOffset = FMath::Max(0.f, ContentSize - (Orientation == Orient_Horizontal ? Width : Height));
        Scroll.Offset = FMath::Min(Scroll.Offset, Scroll.MaxOffset);
        List.PushClip(FSlateClippingZone(Rect(X, Y, Width, Height)));
    }
    void EndList()
    {
        List.PopClip();
        const auto& Scroll = *Clip;
        Clip = nullptr;
        if (Scroll.MaxOffset <= 0)
            return;
        const auto& Min = Scroll.Bounds.Min;
        const auto& Max = Scroll.Bounds.Max;
        const bool Horizontal = Scroll.Orientation == Orient_Horizontal;
        const float Length = Horizontal ? Max.X - Min.X : Max.Y - Min.Y;
        const float Thumb = FMath::Max(20.f, Length * Length / (Length + Scroll.MaxOffset));
        const float Shift = (Length - Thumb) * Scroll.Offset / Scroll.MaxOffset;
        if (Horizontal)
        {
            Box(Min.X, Max.Y, Length, 4, Edge, 2);
            Box(Min.X + Shift, Max.Y, Thumb, 4, Dim, 2);
        }
        else
            Box(Max.X, Min.Y + Shift, 4, Thumb, Dim, 2);
    }
    FSlateFontInfo FontFor(float Size, bool Dark = false) const
    {
        // Keep Latin and Chinese on the same medium-weight face at native pixel density.
        static const auto Face = MakeShared<FCompositeFont>(FName(TEXT("Medium")),
            FPaths::ProjectContentDir() / TEXT("B/fonts/landscape-sc.ttf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
        float FontPixels = Size * Pixels;
        if (!Mobile && Size < 21)
        {
            const float Minimum = Size < 14 ? 11.f : 13.f;
            FontPixels = FMath::Max((Size + (H.InBattle ? 2 : 1)) * Pixels, FMath::Min(Minimum, FontPixels * 1.35f));
        }
        FSlateFontInfo Font(Face, FMath::Max(8.f, FMath::RoundToFloat(FontPixels)) * .75f);
        if (Dark)
        {
            Font.OutlineSettings.OutlineSize = FMath::Max(1, FMath::RoundToInt(Pixels));
            Font.OutlineSettings.OutlineColor = Deep;
        }
        return Font;
    }
    float Text(const FString& T, float X, float Y, float Size, L Tint = Paper, float Max = 0, bool Dark = false,
               FVector2f Scale = FVector2f(1, 1), float Outline = 1)
    {
        if (T.IsEmpty())
            return 0.f;
        auto Font = FontFor(Size, Dark);
        if (Dark && Outline != 1)
            Font.OutlineSettings.OutlineSize = FMath::Max(1, FMath::RoundToInt(Pixels * Outline));
        if (Dark && Tint.A < 1)
            Font.OutlineSettings.OutlineColor.A = Tint.A;
        auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        auto Extent = Measure->Measure(FStringView(T), Font);
        if (Max > 0 && Extent.X > Max * Pixels)
        {
            Font.Size = FMath::Max(8.f, FMath::FloorToFloat(Font.Size / .75f * Max * Pixels / Extent.X)) * .75f;
            Extent = Measure->Measure(FStringView(T), Font);
        }
        const FVector2f Pos(FMath::RoundToFloat(Offset.X * DPI + X * Pixels - Extent.X * .5) / DPI,
                            FMath::RoundToFloat(Offset.Y * DPI + Y * Pixels - Extent.Y * .5) / DPI);
        const auto Layout = FSlateLayoutTransform(1.f / DPI, Pos);
        const auto Paint = Scale == FVector2f(1, 1) ? Geo.ToPaintGeometry(FVector2f(Extent), Layout)
            : Geo.ToPaintGeometry(FVector2f(Extent), Layout, FSlateRenderTransform(FScale2f(Scale)));
        Draw::MakeText(List, ++Z, Paint, T, Font, ESlateDrawEffect::None, Tint);
        return Extent.X * Scale.X / Pixels;
    }
    struct FTextPart
    {
        FString Value;
        L Color;
    };
    void ColoredLine(TArray<FTextPart, TInlineAllocator<4>> Parts, float X, float Y, float Size, float Width)
    {
        const auto Font = FontFor(Size, false);
        const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        TArray<float, TInlineAllocator<4>> Widths;
        float Total = 0;
        for (const auto& Part : Parts)
        {
            const float Length = Measure->Measure(FStringView(Part.Value), Font).X / Pixels;
            Widths.Add(Length);
            Total += Length;
        }
        if (Total <= 0)
            return;
        const float Gaps = 6.f * (Parts.Num() - 1);
        const float Scale = FMath::Min(1.f, (Width - Gaps) / Total);
        float Left = X - (Total * Scale + Gaps) / 2;
        for (int32 I = 0; I < Parts.Num(); ++I)
        {
            const float Length = Widths[I] * Scale;
            Text(Parts[I].Value, Left + Length / 2, Y, Size, Parts[I].Color, Length + .1f);
            Left += Length + 6;
        }
    }
    void Art(const FString& Path, float X, float Y, float Width, float Height, bool Fit = true, L Tint = L::White,
             float Angle = 0)
    {
        auto* Tex = H.Image(Path, GrayCard);
        if (!Tex)
            return;
        if (Fit)
        {
            float F = FMath::Min(Width / Tex->GetSizeX(), Height / Tex->GetSizeY());
            X += (Width - Tex->GetSizeX() * F) / 2;
            Y += (Height - Tex->GetSizeY() * F) / 2;
            Width = F * Tex->GetSizeX();
            Height = F * Tex->GetSizeY();
        }
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.SetResourceObject(Tex);
        if (Angle == 0)
            Draw::MakeBox(List, ++Z, Rect(X, Y, Width, Height), &Brush, ESlateDrawEffect::None, Tint);
        else
            Draw::MakeRotatedBox(List, ++Z, Rect(X, Y, Width, Height), &Brush, ESlateDrawEffect::NoPixelSnapping,
                                 Angle, TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, Tint);
    }
    void Button(FString Name, float X, float Y, float Width, float Height, A Action, int32 Index = 0,
                bool Active = false, int32 Size = 17, bool Bright = false)
    {
        const bool Hover = H.Pointer.X >= X && H.Pointer.X < X + Width && H.Pointer.Y >= Y && H.Pointer.Y < Y + Height;
        Box(X, Y, Width, Height, Active || Bright ? Gold : Hover ? Dim : Edge, 6);
        Gradient(X + 1.5, Y + 1.5, Width - 3, Height - 3,
                 Bright   ? RGB(0xffcd52)
                 : Active ? RGB(0x554078)
                 : Hover  ? RGB(0x453554)
                          : Raised,
                 Bright   ? RGB(0xb47415)
                 : Active ? RGB(0x302349)
                          : Deep,
                 5);
        Text(Name, X + Width * .5f, Y + Height * .5f, Size, Bright ? Deep : Active ? Gold : Paper, Width - 9);
        Hit(X, Y, Width, Height, Action, Index);
    }
    enum class EUnitView { Still, Animated, Detail, Card };
    static constexpr float PortraitGround = .94f;
    // All frames in a clip share one scale and a fixed ground line, even when their PNG crops differ.
    void Unit(const FCard& C, float X, float Y, float Width, float Height, EUnitView View, int32 Side = 0,
              EUnitForm Form = EUnitForm::Standard)
    {
        // Cards show the player's saved form even when opened from the battlefield.
        const bool CardArt = View == EUnitView::Card || View == EUnitView::Detail;
        if (CardArt && C.AdvIdle.Ends.IsEmpty() && C.LobbyForm(Form) == EUnitForm::Advanced)
        {
            if (!C.AdvIdle.CardDir.IsEmpty())
            {
                Art(Portrait(C.AdvIdle), X, Y, Width, Height);
                return;
            }
            // A locked preview must not pass the base art off as a new portrait.
            // For owned cards keep the existing UE fallback to their idle clip.
            if (!C.Advanced)
            {
                Art(FString::Printf(TEXT("card_hd/icons/career_%d"), C.JobId), X + Width * .2f, Y + Height * .2f,
                    Width * .6f, Height * .6f, true, RGB(0xffffff, .65f));
                return;
            }
        }
        const bool Animate = View == EUnitView::Animated;
        const auto& Idle = C.Portrait(CardArt, Side, Form);
        const int32 Index = Animate ? Idle.IdleFrame(H.Clock) : 0;
        const FString Path = Portrait(Idle, Index);
        const auto* Texture = H.Image(Path, GrayCard);
        if (!Texture)
            return;
        const auto& P = Idle.IdleOffsets[Index];
        const double Density = Idle.CardDir.IsEmpty() && Idle.HDIdle ? 2. : 1.;
        // Static cards can fill the window even if later frames spread wings wider.
        const double Span = Animate || !Idle.CardDir.IsEmpty() ? Idle.IdleSize.X
                                 : 2 * FMath::Max(-P.X, Texture->GetSizeX() / Density + P.X);
        const bool Mounted = !Idle.Hooves.IsEmpty();
        const float Ground = Y + Height * (Mounted ? .957f : PortraitGround);
        const float K = FMath::Min(Width / Span, (Ground - Y) / Idle.IdleSize.Y);
        const float Foot = Ground - Idle.Overhang * K;
        float Center = X + Width * .5f;
        if (View == EUnitView::Detail)
        {
            // Balance the silhouette and stance without pushing wide poses into the text.
            const float Margin = FMath::Max(0.f, (Width - float(Span) * K) * .5f);
            Center -= FMath::Clamp(Idle.FootX * K * .5f, -Margin, Margin);
        }
        const float ShadeW = FMath::Min(Width * .94f, Idle.FootWidth * K * (Mounted ? 1.38f : 1.55f));
        const float ShadeH = FMath::Min(Height * (Mounted ? .18f : .13f), ShadeW * .23f);
        const float ShadeX = FMath::Clamp(Center + Idle.FootX * K, X + ShadeW * .5f, X + Width - ShadeW * .5f);
        Art(C.Shadow, ShadeX - ShadeW * .5, Foot - ShadeH * (Mounted ? .78 : .62), ShadeW, ShadeH, false);
        for (const auto& Hoof : Idle.Hooves)
        {
            const float Contact = Hoof.Z * K * 1.72;
            Art(TEXT("cardsbg/card-unit-shadow"), Center + Hoof.X * K - Contact * .5,
                Foot + Hoof.Y * K - Contact * .16, Contact, Contact * .29, false);
        }
        Art(Path, Center + P.X * K, Foot + P.Y * K, Texture->GetSizeX() * K / Density,
            Texture->GetSizeY() * K / Density, false);
    }

    void Shine(float X, float Y, float Width, float Height, float T, float Duration, float Alpha = .9f);
    struct FBurst
    {
        float Life, Size, Lift;
    };
    void Sparks(float X, float Y, float RadiusX, float RadiusY, float T, int32 Count, bool Soft,
                FBurst Burst = {.95f, 6, 8});
    void StarRow(const FCard& C, bool ShowBadge, float Center, float Y, float Size, float Age = -1);
    void Unlock(float X, float Y, float Width, float Height, float Age, bool Trait = false);
    void Breakthrough(const FSlateRect& Bounds, float Left, float Right);
    void BreakBanner(float X, float Y, float Scale, float Age, const FString& Name);
    void DecoratedFrame(int32 Rank, float X, float Y, float Width, float Height, float WindowY);

    void SelectionFlow(float X, float Y, float Width, float Height);
    enum class ECardView { Plain, Deck, Candidate, DeckCopy, Compare };
    void Card(int32 Id, float X, float Y, float Width, float Height, bool Selected, ECardView View = ECardView::Plain,
              int32 DeckSlot = INDEX_NONE)
    {
        const auto& C = G.Cards[Id];
        const float Center = X + Width * .5;
        const bool Swapping = View == ECardView::Deck && H.SwapTime > 0 && DeckSlot == H.SwapSlot;
        const bool Primary = View == ECardView::Deck || View == ECardView::Candidate;
        const bool Promoting = Primary && H.PromoteTime > 0 && Id == H.PromotedCard && Selected;
        const bool Breaking = Promoting && C.Advanced;
        const float Age = Swapping ? H.SwapDuration - H.SwapTime : H.PromotionDuration(C) - H.PromoteTime;
        // Draw the burst above all neighbouring cards, anchored to the original slot.
        if (Breaking)
            BreakBounds = FSlateRect(X - 4, Y - 4, X + Width + 4, Y + Height + 4);
        // Scale the entire card about its centre. Its slot hit target stays fixed in the lobby.
        const float Rise = Breaking ? .22f : .18f;
        if ((Swapping || Promoting) && Age < Rise + .22f)
        {
            const float Peak = Breaking ? 1.12f : 1.06f;
            const float Start = Breaking ? .85f : Swapping ? .88f : .97f;
            const float Scale = Age < Rise ? FMath::Lerp(Start, Peak, Breaking ? 1 - FMath::Square(1 - Age / Rise)
                                                                               : EaseOut(Age / Rise))
                                           : FMath::Lerp(Peak, 1.f, EaseInOut((Age - Rise) / .22f));
            X += Width * (1 - Scale) * .5f;
            Y += Height * (1 - Scale) * .5f;
            Width *= Scale;
            Height *= Scale;
        }
        if (Selected && (H.Pane < 2 || H.Pane == AZBattleHUD::AllCardsPane) && (Primary || View == ECardView::DeckCopy))
            SelectionFlow(X, Y, Width, Height);
        else if (Selected)
            Box(X - 4, Y - 4, Width + 8, Height + 8, Gold, 8);
        const auto Form = Selected && Id == H.Inspect && !H.InBattle ? H.InspectForm : EUnitForm::Standard;
        const bool Advanced = C.LobbyForm(Form) == EUnitForm::Advanced;
        TGuardValue<bool> GrayPreview(GrayCard, Advanced && !C.Advanced);
        // Breakthrough changes the portrait and nameplate. The frame always shows the card's rarity.
        Frame(X, Y, Width, Height, Deep, Grade[C.Rank], 6);
        // Leave two distinct lines for the name and class in the narrow desktop deck strip.
        const bool Narrow = Width < 135;
        const float Photo = Height * (Narrow ? .729 : .766);
        const float Star = FMath::Min(Width * .14f, Height * .076f);
        const float BarH = FMath::Min(20.f, Height * .078f);
        // Ranks 1–4 share the same portrait and badge baseline, independent of the top ornament.
        struct FWindow { float Top, Bottom, FrameHeight; };
        constexpr FWindow Standard{29, 246, 269}, Ancient{115, 325, 395};
        const FWindow Window = C.Rank == 5 ? Ancient : Standard;
        const float FrameH = Photo * Window.FrameHeight / Window.Bottom;
        const float Top = Y + Photo * Window.Top / Window.Bottom;
        const float Inset = Width * (C.Rank == 5 ? .19 : .155);
        const float Inner = Width - 2 * Inset;
        const float BarY = Y + Photo - BarH, StripY = BarY - Star - 4;
        Art(C.Background, X + Inset, Top - 1, Inner, StripY - Top + 2, false);
        Unit(C, X + Inset + 2, Top + 3, Inner - 4, StripY - Top - 3, EUnitView::Card, 0, Form);
        Box(X + Inset, StripY, Inner, Star + 4, RGB(0x191329));
        const bool Max = C.Stars >= 4;
        const int32 Cost = Max ? 0 : C.Costs[C.Stars - 1];
        const float Fill = Max ? 1 : FMath::Min(1.f, float(C.Shards) / Cost);
        Art(TEXT("common/cards/card-bar"), X + Inset, BarY, Inner, BarH, false);
        if (Fill > 0)
            Art(TEXT("common/cards/card-bar-fill-1"), X + Inset + 2, BarY + 2, (Inner - 4) * Fill, BarH - 4, false);
        if (C.Rank == 3 || C.Rank == 4)
            DecoratedFrame(C.Rank, X, Y, Width, FrameH, Top);
        else
            Art(FString::Printf(TEXT("common/cards/card-frame-%d"), C.Rank), X, Y, Width, FrameH, false);
        if (GrayCard)
            Text(TEXT("未突破"), Center, BarY + BarH * .5, BarH * .8, Paper, Inner - 6, true);
        else if (!C.Advanced)
        {
            const FString Progress = Max ? (C.CanAdvance() ? TEXT("可突破") : TEXT("材料不足"))
                                         : FString::Printf(TEXT("%d/%d"), C.Shards, Cost);
            Text(Progress, Center, BarY + BarH * .5, BarH * .8, Max ? Gold : Paper, Inner - 6, true);
        }
        StarRow(C, C.Advanced, Center, (StripY + BarY) * .5, Star, Promoting ? Age : -1);
        const float Badge = FMath::Clamp(Width * .221f, 21.f, 41.f);
        const float BadgeY = Top + FrameH * .02 - Badge * .5;
        const float Left = X + Inset - Badge * .5, Right = X + Width - Inset - Badge * .5;
        // The frame already has two sockets. A second background shrinks and obscures the insignia.
        Art(FString::Printf(TEXT("card_hd/icons/faction_%d"), C.RaceId), Left, BadgeY, Badge, Badge);
        Art(FString::Printf(TEXT("card_hd/icons/career_%d"), C.JobId), Right, BadgeY, Badge, Badge);
        const float PlateY = Y + Photo + Height * .018;
        const float LabelH = Y + Height - PlateY - 2;
        const FString Plate = Advanced ? FString::Printf(TEXT("common/cards/card-plate-adv-%d"), C.Rank)
                                       : TEXT("frames/gothic/name_plate");
        Art(Plate, X + 2, PlateY, Width - 4, LabelH, false);
        const float LabelWidth = Advanced ? Width * .76f : Width - 10;
        const bool InCompare = View == ECardView::Compare;
        Text(C.DisplayName(Form), Center, PlateY + LabelH * .32,
             FMath::Clamp(Width * .14f, 14.f, 21.f),
             InCompare ? Grade[C.Rank] : GrayCard ? Paper : Advanced ? Gold : Deep, LabelWidth, InCompare);
        Text(C.Race + (Narrow ? TEXT("·") : TEXT(" · ")) + C.Job, Center, PlateY + LabelH * .72,
             Narrow ? 12.f : FMath::Clamp(LabelH * .31f, 12.f, 15.f),
             Advanced ? Paper : Raised, LabelWidth);
        if (Swapping)
        {
            Shine(X, Y, Width, Height, Age - .06f, .5f);
            Sparks(Center, Y + Height * .5f, Width * .78f, Height * .76f, Age, 10, false);
        }
        if (Promoting && !Breaking)
        {
            const float T = Age - (C.Stars - 1) * StarStepDelay;
            Shine(X, Y, Width, Height, T - .15f, .7f);
            Promotion(C, Center, StripY - Star, Width, T - .25f);
        }
        if (Advanced && C.Advanced && !Breaking && View != ECardView::Compare)
        {
            const float Clock = H.Clock + Id * .37f;
            const float Pulse = .25f + .17f * FMath::Sin(Clock * 2 * PI / 2.4f);
            L Rim = Grade[C.Rank];
            Rim.A = Pulse;
            FSlateRoundedBoxBrush Border(L::Transparent, 6 * S, Rim, 2 * S);
            Draw::MakeBox(List, ++Z, Rect(X, Y, Width, Height), &Border, ESlateDrawEffect::None, L::Transparent);
            const float T = FMath::Fmod(Clock, 2.8f);
            Shine(X, Y, Width, Photo, T, 1.54f, .42f);
            Shine(X + 2, PlateY, Width - 4, LabelH, T, 1.54f, .42f);
        }
    }
    void Paragraph(FString Str, float X, float Y, float Width, float Size, int32 Lines, L Color)
    {
        int32 Per = FMath::Max(1, int32(Width / Size));
        for (int32 I = 0; I < Lines && !Str.IsEmpty(); ++I)
        {
            bool Cut = I == Lines - 1 && Str.Len() > Per;
            FString Line = Str.Left(Cut ? Per - 1 : Per) + (Cut ? TEXT("…") : TEXT(""));
            Text(Line, X + Width * .5, Y + Size * .65 + I * Size * 1.44, Size, Color, Width);
            Str = Str.Mid(Per);
        }
    }
    struct FRun
    {
        FString Value;
        float Width;
        int32 Link;
        bool Parameter;
    };
    struct FLine
    {
        TArray<FRun> Runs;
        float Width = 0;
        float Indent = 0;
    };
    void DrawRun(const FRun& Run, TConstArrayView<FCardLink> Links, float Left, float Top, float Size,
                 float LineH, L BodyInk, int32 AbilityKey = INDEX_NONE)
    {
        const bool Linked = Links.IsValidIndex(Run.Link);
        const L Ink = Linked ? (Links[Run.Link].Buff ? Blue : Gold) : Run.Parameter ? Gold : BodyInk;
        Text(Run.Value, Left + Run.Width * .5f, Top + LineH * .5f, Size, Ink);
        if (!Linked)
            return;
        Box(Left, Top + LineH * .91f, Run.Width, 1.5f, Ink);
        if (AbilityKey == INDEX_NONE)
            Hit(Left - 3, Top, Run.Width + 6, LineH, A::TipLink, Run.Link);
        else
            Hit(Left - 3, Top, Run.Width + 6, LineH, A::Tip, AbilityKey, Run.Link);
    }
    TArray<FLine> Wrap(const FString& Body, TConstArrayView<FCardSpan> Spans, float Width, float Size,
                       float FirstIndent = 0) const;
    void AbilityList(const FCard& Card, float X, float Y, float Width, float Height);
    void Detail();
    void Tactics();
    void DetailBackdrop(const FCard& Card, float X, float Y, float Width, float Height);
    void Bubble();
    void Promotion(const FCard& C, float X, float Y, float Width, float Age);
    void Compare();
    void Lobby();
    void Battle();
    void Overlay();
    float IncomeProgress(const FTile& T) const
    {
        return G.Tick < 0 ? 0.f : FMath::Clamp((T.Timer + H.Accumulator * BattleTime::Hz) / FTile::IncomeTicks, 0.f, 1.f);
    }
    void ProgressDial(FVector2D Center, float Radius, float Progress, L Elapsed, L Remaining);
    void BuildingLabel(FVector2D Center, const FString& Name, bool Enemy, float Size, float Width, L Tint);
    void CampStatus(FVector2D Center, int32 Cell);
    void FloatingNumber(FVector2D Point, const FString& Label, float Age, L Color, bool Critical = false);
    void Report(float X, float Y, float Width, float Height);
    static constexpr float MobilePanelX = 965;
    static constexpr float DesktopBuildX = 1406;
    float SelectedHeight() const
    {
        if (InspectedSoldier || H.InspectingCard())
            return Mobile ? (H.ReportOpen ? 318 : 380) : 367;
        return G.Tiles.IsValidIndex(H.Selected) ? (Mobile ? 174 : 185) : 0;
    }
    void Inspector(float X, float Y, float Width, float Bottom);
    void SoldierInfo(float X, float Y, float Width, float Height);
    struct FStatusLine { FString Name, Left; L Color; };
    using FStatusLines = TArray<FStatusLine, TInlineAllocator<6>>;
    FStatusLines SoldierStatus(const FSoldier& U);
    void TroopList(float Y);
    void BattleDeck();
    void DeckBar();
    void BuildControls();
    void MiniMap();
    void Modal();
    void GMTools();
    void GMDeploy();
};

void FPaint::SelectionFlow(float X, float Y, float Width, float Height)
{
    // Both lists share a coral rim, distinct from the green, blue, purple and gold rarity frames.
    const L Tail = RGB(0xff7882, 0), Peak = RGB(0xfff8c2);
    Box(X - 6, Y - 6, Width + 12, Height + 12, RGB(0xff465d, .33f), 12);
    Box(X - 5, Y - 5, Width + 10, Height + 10, RGB(0xff4362), 11);

    // Walk the centre of the 4px border by arc length. The second half is a point reflection of the first.
    constexpr float Radius = 9.f, Arc = HALF_PI * Radius, LapSeconds = 2.6f;
    const float DX = Width - 12, DY = Height - 12;
    const float HalfLap = DX + DY + 2 * Arc;
    const float Head = FMath::Fmod(H.Clock, LapSeconds) * (2 * HalfLap / LapSeconds);
    const FVector2f Center = FVector2f(Offset) + FVector2f(X + Width * .5f, Y + Height * .5f) * S;
    constexpr int32 TailSteps = 72, FadeSteps = 4, Count = TailSteps + FadeSteps + 1;
    const float Step = HalfLap * .55f / TailSteps;
    TArray<FVector2f> Trails[2];
    TArray<L> Colors;
    for (auto& Points : Trails)
        Points.Reserve(Count);
    Colors.Reserve(Count);
    for (int32 I = -TailSteps; I <= FadeSteps; ++I)
    {
        const float Distance = FMath::Fmod(Head + 2 * HalfLap + I * Step, 2 * HalfLap);
        const float D = Distance < HalfLap ? Distance : Distance - HalfLap;
        const float U = FMath::Min(D, DX);
        const float V = FMath::Clamp(D - DX - Arc, 0.f, DY);
        // Only the two corner arcs contribute to the turn angle.
        const float Angle = (D - U - V) / Radius;
        const FVector2f P(U - DX * .5f + Radius * FMath::Sin(Angle), V - DY * .5f - Radius * FMath::Cos(Angle));
        const FVector2f Delta = P * (Distance < HalfLap ? S : -S);
        Trails[0].Add(Center + Delta);
        Trails[1].Add(Center - Delta);
        const float Intensity = I <= 0 ? 1.f + float(I) / TailSteps : 1.f - float(I) / FadeSteps;
        Colors.Add(FMath::Lerp(Tail, Peak, Intensity));
    }
    for (auto& Points : Trails)
    {
        Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Points, Colors, ESlateDrawEffect::NoPixelSnapping,
                        RGB(0xffae89, .62f), true, 7 * S);
        Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), MoveTemp(Points), Colors, ESlateDrawEffect::NoPixelSnapping,
                        L::White, true, 4.5f * S);
    }
    // A dark keyline keeps the moving highlight separate from the card's own frame.
    Box(X - 1, Y - 1, Width + 2, Height + 2, Deep, 7);
}

void FPaint::Shine(float X, float Y, float Width, float Height, float T, float Duration, float Alpha)
{
    if (T <= 0 || T >= Duration)
        return;
    const float Band = FMath::Min(84.f, Width * .56f);
    const float Pad = Band * .5f + Height * .17f;
    const float CX = X - Pad + (Width + 2 * Pad) * EaseInOut(T / Duration);
    List.PushClip(FSlateClippingZone(Rect(X, Y, Width, Height)));
    Art(TEXT("common/cards/card-glint"), CX - Band * .5, Y - Height * .35, Band, Height * 1.7, false,
        RGB(0xfff4ce, Alpha), PI / 10);
    List.PopClip();
}

void FPaint::Sparks(float X, float Y, float RadiusX, float RadiusY, float T, int32 Count, bool Soft, FBurst Burst)
{
    const float Life = Soft ? Burst.Life : .55f, Delay = Soft ? .05f : .03f;
    if (T < .04f || T >= Life + .04f + 3 * Delay)
        return;
    // Batch all four-point sparks into one Slate element. Their paths are deterministic across repaints.
    TArray<FSlateVertex> Verts;
    TArray<SlateIndex> Indices;
    Verts.Reserve(9 * Count);
    Indices.Reserve(24 * Count);
    const FColor Ink[] = {FColor(255, 228, 150), FColor::White, FColor(170, 210, 255)};
    for (int32 I = 0; I < Count; ++I)
    {
        const float U = (T - .04f - (I % 4) * Delay) / Life;
        if (U <= 0 || U >= 1)
            continue;
        const float Angle = 2 * PI * I / Count + (I % 2 ? .2f : -.1f);
        const float Travel = Soft ? EaseOut(Phase(U, .55f)) : 1 - FMath::Square(1 - U);
        const float Distance = Travel * (.55f + .0875f * ((I * 7) % 5));
        const float Fall = Soft ? 16 * FMath::Square(Phase(U - .55f, .45f)) - Burst.Lift * Travel : 0;
        const FVector2f P(X + RadiusX * Distance * FMath::Cos(Angle), Y + RadiusY * Distance * FMath::Sin(Angle) + Fall);
        const float Spin = (I % 2 ? 1 : -1) * 2.1f * FMath::Sin(U * HALF_PI);
        const float Size = (Burst.Size + 3 * (I % 3)) * (.3f + .85f * EaseOut(Phase(U, .3f)) - Phase(U - .3f, .7f));
        FColor Color = Ink[I % 3];
        Color.A = FMath::RoundToInt(255 * Phase(U, .15f) * Phase(1 - U, .5f));
        const int32 Base = Verts.Num();
        auto Point = [&](const FVector2f& V)
        {
            Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
                Geo.GetAccumulatedRenderTransform(), FVector2f(Offset) + V * S, FVector2f::ZeroVector, Color));
        };
        Point(P);
        for (int32 J = 0; J < 8; ++J)
        {
            const float A0 = Spin + J * PI / 4;
            Point(P + FVector2f(FMath::Cos(A0), FMath::Sin(A0)) * Size * (J % 2 ? .36f : 1.f));
            Indices.Add(Base);
            Indices.Add(Base + 1 + J);
            Indices.Add(Base + 1 + (J + 1) % 8);
        }
    }
    if (!Verts.IsEmpty())
        Draw::MakeCustomVerts(List, ++Z, FSlateResourceHandle(), Verts, Indices, nullptr, 0, 0);
}

void FPaint::DecoratedFrame(int32 Rank, float X, float Y, float Width, float Height, float WindowY)
{
    auto* Texture = H.Image(FString::Printf(TEXT("common/cards/card-frame-%d"), Rank), GrayCard);
    if (!Texture)
        return;
    FSlateBrush Brush;
    Brush.DrawAs = ESlateBrushDrawType::Image;
    Brush.SetResourceObject(Texture);
    const float SourceW = Texture->GetSizeX(), SourceH = Texture->GetSizeY();
    // Each frame has a 29px header below the protruding part of the ornament.
    const float Opening = Rank == 3 ? 40.f : 68.f, SocketY = Opening - 29;
    auto Slice = [&](float U0, float V0, float U1, float V1, float Left, float Top, float Wd, float Ht)
    {
        Brush.SetUVRegion(FBox2f(FVector2f(U0 / SourceW, V0 / SourceH), FVector2f(U1 / SourceW, V1 / SourceH)));
        Draw::MakeBox(List, ++Z, Rect(Left, Top, Wd, Ht), &Brush, ESlateDrawEffect::None);
    };
    const float Header = WindowY - Y, Side = Width * 66 / SourceW;
    Slice(0, Opening, SourceW, SourceH, X, WindowY, Width, Height - Header);
    Slice(0, SocketY, 66, Opening, X, Y, Side, Header);
    Slice(SourceW - 66, SocketY, SourceW, Opening, X + Width - Side, Y, Side, Header);
    // Bridge the sockets with a clean strip of rail before drawing the original ornament once.
    Slice(62, SocketY, 66, Opening, X + Side, Y, Width - 2 * Side, Header);
    if (Rank == 3)
    {
        const float GemH = Header * 23 / 29, GemW = GemH * 29 / 36;
        Slice(96, 0, 125, 36, X + (Width - GemW) * .5, WindowY - GemH, GemW, GemH);
    }
    else
    {
        const float CrownH = Header + 4, CrownW = CrownH * 81 / 68;
        Slice(68, 0, 149, 68, X + (Width - CrownW) * .5, Y - 4, CrownW, CrownH);
    }
}

void FPaint::DetailBackdrop(const FCard& Card, float X, float Y, float Width, float Height)
{
    UTexture2D* Texture = H.Image(Card.DetailBackground());
    if (!Texture)
        Texture = H.Image(Card.Background);
    if (!Texture)
        return;

    // Crop the source to cover the header. Both axes always use the same scale.
    const FVector2f Source(Texture->GetSizeX(), Texture->GetSizeY());
    const float Scale = FMath::Max(Width / Source.X, Height / Source.Y);
    const FVector2f Span(Width / (Scale * Source.X), Height / (Scale * Source.Y));
    const FVector2f Min((1 - Span.X) * .5f, FMath::Clamp(Card.DetailCenterY - Span.Y * .5f, 0.f, 1.f - Span.Y));
    FSlateBrush Brush;
    Brush.DrawAs = ESlateBrushDrawType::Image;
    Brush.SetResourceObject(Texture);
    Brush.SetUVRegion(FBox2f(Min, Min + Span));
    Draw::MakeBox(List, ++Z, Rect(X, Y, Width, Height), &Brush, ESlateDrawEffect::None, RGB(0xd1c6df));

    // Keep the lettering legible without dimming the scenery equally behind the unit.
    TArray<FSlateGradientStop> Shade;
    Shade.Emplace(FVector2f(0, 0), RGB(0x120d26, .78f));
    Shade.Emplace(FVector2f(Width * S * .36f, 0), RGB(0x120d26, .69f));
    Shade.Emplace(FVector2f(Width * S * .71f, 0), RGB(0x120d26, .18f));
    Shade.Emplace(FVector2f(Width * S, 0), RGB(0x120d26, .28f));
    Draw::MakeGradient(List, ++Z, Rect(X, Y, Width, Height), MoveTemp(Shade), Orient_Vertical);
}

TArray<FPaint::FLine> FPaint::Wrap(const FString& Body, TConstArrayView<FCardSpan> Spans, float Width, float Size,
                                  float FirstIndent) const
{
    // Keep the original indices, including newlines. A parameter and its unit should wrap together.
    const auto Font = FontFor(Size);
    const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    TArray<FLine> Lines;
    const FStringView View(Body);
    int32 Cursor = 0, SpanIndex = 0;
    while (Cursor < Body.Len())
    {
        int32 Break = Body.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Cursor);
        if (Break == INDEX_NONE)
            Break = Body.Len();
        auto& Line = Lines.AddDefaulted_GetRef();
        Line.Indent = Cursor == 0 ? FirstIndent : 0;
        const int32 Available = FMath::FloorToInt((Width - Line.Indent) * Pixels);
        if (Break == Cursor)
        {
            ++Cursor;
            continue;
        }
        const int32 Last = Measure->FindLastWholeCharacterIndexBeforeOffset(
            View.Mid(Cursor, Break - Cursor), Font, Available);
        int32 End = FMath::Min(Break, Cursor + FMath::Max(1, Last + 1));
        // Avoid leaving just a number or a few characters on the last line.
        if (End < Break && Break - End <= 4 && End - Cursor > 10)
            End = Break - 7;
        if (End < Break && End > Cursor + 1 && FCString::Strchr(TEXT("，。！？、：；）,%％"), Body[End]))
        {
            // A trailing punctuation mark can use a little of the right inset.
            const float WithMark = Measure->Measure(View.Mid(Cursor, End + 1 - Cursor), Font).X;
            End += WithMark <= Available + 8 * Pixels ? 1 : -1;
        }
        // Literal numbers keep their body color, but must not split across lines either.
        if (End < Break && (FChar::IsDigit(Body[End]) || Body[End] == '%' || Body[End] == '.'))
        {
            int32 Start = End;
            while (Start > Cursor && (FChar::IsDigit(Body[Start - 1]) || Body[Start - 1] == '.'))
                --Start;
            if (Start > Cursor && FCString::Strchr(TEXT("+-×*"), Body[Start - 1]))
                --Start;
            if (Start > Cursor)
                End = Start;
        }
        for (const auto& Span : Spans)
        {
            if (Span.Start <= Cursor || Span.Start >= End)
                continue;
            int32 Keep = Span.End;
            if (Span.LinkIndex == INDEX_NONE && Keep <= End)
            {
                int32 Unit = Keep;
                while (Unit < Break && Body[Unit] == ' ')
                    ++Unit;
                if (Unit < Break && FCString::Strchr(TEXT("秒格层次个%％"), Body[Unit]))
                    Keep = Unit + 1;
            }
            if (End < Keep)
                End = Span.Start;
        }
        while (Cursor < End)
        {
            while (Spans.IsValidIndex(SpanIndex) && Spans[SpanIndex].End <= Cursor)
                ++SpanIndex;
            const auto* Span = Spans.IsValidIndex(SpanIndex) ? &Spans[SpanIndex] : nullptr;
            const bool Inside = Span && Cursor >= Span->Start;
            const int32 Stop = Span ? FMath::Min(End, Inside ? Span->End : Span->Start) : End;
            const int32 Link = Inside ? Span->LinkIndex : INDEX_NONE;
            const float RunWidth = Measure->Measure(View.Mid(Cursor, Stop - Cursor), Font).X / Pixels;
            Line.Runs.Add({Body.Mid(Cursor, Stop - Cursor), RunWidth, Link, Inside && Link == INDEX_NONE});
            Line.Width += RunWidth;
            Cursor = Stop;
        }
        if (Cursor == Break)
            ++Cursor;
    }
    return Lines;
}

void FPaint::AbilityList(const FCard& C, float X, float Y, float Width, float Height)
{
    const float Inset = Mobile ? 8 : 14, Gap = Mobile ? 6 : 9;
    const float Size = Mobile ? 13 : 15, Heading = Mobile ? 14 : 17;
    const float LineH = Mobile ? 17 : 21, TitleH = Mobile ? 20 : 26;
    const float SkillHeader = Mobile ? 0 : 30;
    const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    const auto NameFont = FontFor(Heading);
    auto NameWidth = [&](const FString& Name) { return float(Measure->Measure(FStringView(Name), NameFont).X / Pixels); };
    const float NameX = Mobile ? 40 : 55;
    float Column = Mobile ? 104 : 142;
    for (const auto& Skill : C.StarSkills)
        Column = FMath::Max(Column, NameX + NameWidth(Skill.Name) + Inset);
    Column = FMath::Min(Column, Width * .45f);
    // On narrow screens only the first line shares space with the star and name.
    const float SkillLeft = Mobile ? NameX : Column;

    // Display order is independent of the tooltip keys shared with the comparison panel.
    struct FEntry
    {
        const FCardAbility* Ability;
        int32 Key;
        bool Active;
        TArray<FLine> Lines;
        float Height, Top = 0;
    };
    TArray<FEntry, TInlineAllocator<6>> Rows;
    float Content = 2 * Gap + SkillHeader;
    auto Add = [&](const FCardAbility& Ability, int32 Key)
    {
        const bool Trait = Key < SkillTip;
        auto Lines = Wrap(Ability.Detail, Ability.Spans, Width - Inset - (Trait ? Inset : SkillLeft), Size,
                          Trait ? 0 : Column - SkillLeft);
        const float RowH = Trait ? TitleH + Lines.Num() * LineH : FMath::Max(1, Lines.Num()) * LineH;
        Rows.Add({&Ability, Key, AbilityUnlocked(C, Key) && !Ability.Detail.IsEmpty(), MoveTemp(Lines), RowH});
        Content += RowH;
    };
    Add(C.Traits[0], TraitTip);
    for (int32 J = 0; J < C.StarSkills.Num(); ++J)
        Add(C.StarSkills[J], SkillTip + J);
    Add(C.Traits[1], TraitTip + 1);

    TArray<FLine> Bio;
    if (!Mobile && !C.Bio.IsEmpty())
    {
        Bio = Wrap(C.Bio, {}, Width - 2 * Inset, Size);
        Content += Gap + TitleH + Bio.Num() * LineH;
    }
    // Share spare space between rows. Long descriptions keep their font size and scroll as a single list.
    const int32 Blocks = Rows.Num() + (Bio.IsEmpty() ? 0 : 1);
    const float Padding = FMath::Max(Mobile ? 3.5f : 4.f, (Height - Content) / (2 * Blocks));
    Content = FMath::Max(Height, Content + 2 * Padding * Blocks);
    auto& Scroll = H.Abilities;
    if (H.AbilityCard != H.Inspect)
    {
        H.AbilityCard = H.Inspect;
        Scroll.Offset = 0;
    }
    BeginList(Scroll, X, Y, Width, Height, 2 * LineH, Content);
    const bool Promoting = H.PromoteTime > 0 && H.PromotedCard == H.Inspect;
    const int32 UnlockKey = C.Advanced ? TraitTip + 1 : SkillTip + C.Stars - 1;
    const float Age = H.PromotionDuration(C) - H.PromoteTime;
    float Top = 0;
    for (auto& Entry : Rows)
    {
        if (Entry.Key == SkillTip)
            Top += Gap + SkillHeader;
        else if (Entry.Key == TraitTip + 1)
            Top += Gap;
        Entry.Top = Top;
        Entry.Height += 2 * Padding;
        Top += Entry.Height;
        if (H.RevealUnlock && Promoting && Entry.Key == UnlockKey)
        {
            const float FirstVisible = FMath::Min(Entry.Top, Top - Height);
            Scroll.Offset = FMath::Clamp(Scroll.Offset, FirstVisible, Entry.Top);
        }
    }
    H.RevealUnlock = false;

    auto Body = [&](const TArray<FLine>& Lines, float Left, float LineY, L Ink, const FEntry* Entry = nullptr)
    {
        const TConstArrayView<FCardLink> Links = Entry ? MakeConstArrayView(Entry->Ability->Links)
                                                       : TConstArrayView<FCardLink>();
        for (const auto& Line : Lines)
        {
            float Cursor = Left + Line.Indent;
            for (const auto& Run : Line.Runs)
            {
                DrawRun(Run, Links, Cursor, LineY, Size, LineH, Ink, Entry ? Entry->Key : INDEX_NONE);
                Cursor += Run.Width;
            }
            LineY += LineH;
        }
    };
    const float OriginY = Y - Scroll.Offset;
    for (const auto& Entry : Rows)
    {
        const int32 Key = Entry.Key;
        const bool Trait = Key < SkillTip, Active = Entry.Active;
        const bool New = Promoting && Active && Key == UnlockKey && Age < 2.4f;
        const float RowH = Entry.Height;
        Y = OriginY + Entry.Top;
        if (Key == SkillTip && !Mobile)
        {
            const float HeaderY = Y - SkillHeader + 12;
            Text(TEXT("星级技能"), X + 46, HeaderY, 16, Gold);
            Box(X + 94, HeaderY, Width - 210, 1, Edge);
            Text(FString::Printf(TEXT("已解锁  %d / 4"), C.Stars), X + Width - 55, HeaderY, 14, Dim);
        }

        const bool Open = H.Tip == Key && H.TipInlineLink == INDEX_NONE && !H.Comparing;
        if (Trait || Open || New)
            Frame(X, Y, Width, RowH, Open ? Raised : Deep, Open || New ? Gold : Edge, 5);
        else
        {
            Box(X, Y, Width, RowH, Active ? RGB(0x1b2a30) : Deep, 3);
            if (Key != SkillTip)
                Box(X + Inset, Y, Width - 2 * Inset, 1, RGB(0x3c344e));
        }
        if (New)
            Unlock(X + 2, Y + 2, Width - 4, RowH - 4, Age, Trait);

        const auto& Ability = *Entry.Ability;
        const L Ink = Active ? Green : LockedInk;
        // Later hits have priority. Only traits open a row tip, and a word always wins over its row.
        if (!Ability.Detail.IsEmpty())
            Hit(X, Y, Width, RowH, Trait ? A::Tip : A::None, Key);
        if (Trait)
        {
            const float Head = Y + Padding + TitleH * .5f;
            const float Rule = X + Inset + (Mobile ? 61 : 76);
            Text(Key == TraitTip ? TEXT("基础特性") : TEXT("进阶特性"), X + Inset + (Mobile ? 26 : 32),
                 Head, Mobile ? 13 : 15, Active ? Gold : LockedInk);
            Box(Rule, Head - 7, 1, 14, Edge);
            Text(Ability.Name, Rule + Inset + NameWidth(Ability.Name) * .5f, Head, Heading, Active ? Paper : LockedInk);
            if (Key == TraitTip + 1 && !C.Advanced && !Ability.Detail.IsEmpty())
                Text(TEXT("突破后解锁"), X + Width - Inset - (Mobile ? 30 : 37), Head, Mobile ? 12 : 14, LockedInk);
        }
        else
        {
            const float Mid = Y + (Mobile ? Padding + LineH * .5f : RowH * .5f);
            const float Star = Mobile ? 16 : 21;
            Art(Active ? TEXT("card_hd/icons/star") : TEXT("card_hd/icons/empty"), X + Inset - 2, Mid - Star * .5f, Star, Star);
            Text(FString::FromInt(Key - SkillTip + 1), X + Inset + Star + 4, Mid, Size, Active ? Gold : LockedInk);
            const float NameW = FMath::Min(NameWidth(Ability.Name), Column - NameX - 6);
            Text(Ability.Name, X + NameX + NameW * .5f, Mid, Heading, Active ? Paper : LockedInk, NameW);
        }
        Body(Entry.Lines, X + (Trait ? Inset : SkillLeft), Y + Padding + (Trait ? TitleH : 0), Ink, &Entry);
    }
    if (!Bio.IsEmpty())
    {
        Y = OriginY + Top + Gap;
        Frame(X, Y, Width, 2 * Padding + TitleH + Bio.Num() * LineH, RGB(0x151b32), RGB(0x365178));
        Text(TEXT("兵种传记"), X + Inset + 34, Y + Padding + TitleH * .5f, 16, Blue);
        Body(Bio, X + Inset, Y + Padding + TitleH, Paper);
    }
    EndList();
}

void FPaint::Detail()
{
    const auto& C = G.Cards[H.Inspect];
    float X = Mobile ? 983 : 1424, Y = Mobile ? 68 : 80, Width = W - X - 14;
    Frame(X, Y, Width, B - Y - 14, Panel, RGB(0xaf8538));
    X += 14;
    Y += 14;
    Width -= 28;
    const float Top = Mobile ? 132 : 212, InfoW = Width * .48f, TitleX = X + InfoW * .5f;
    const float LabelW = InfoW - 14;
    const auto Form = C.LobbyForm(H.InspectForm);
    const bool Advanced = Form == EUnitForm::Advanced;
    const bool Promoting = H.PromoteTime > 0 && H.PromotedCard == H.Inspect;
    const float Age = H.PromotionDuration(C) - H.PromoteTime;
    DetailBackdrop(C, X, Y, Width, Top);
    const float ArtW = Width * .44f, ArtH = Top - 14;
    if (Advanced && C.AdvIdle.Dir == TEXT("angel_v2") && !C.Idle.CardDir.IsEmpty() && !C.AdvIdle.CardDir.IsEmpty())
    {
        // Helmet to sole in the first HD frames, excluding the halo and wings.
        constexpr float AngelBody = 174.f, SeraphBody = 143.f;
        const float AngelScale = FMath::Min(ArtW / C.Idle.IdleSize.X, ArtH * PortraitGround / C.Idle.IdleSize.Y);
        const float TargetScale = AngelScale * AngelBody * 1.06f / SeraphBody;
        // Keep the same centre, letting the wings use the gaps beside the labels and the right edge.
        const float WingW = FMath::Min(Width * .55f, float(C.AdvIdle.IdleSize.X) * TargetScale);
        Unit(C, X + InfoW + (ArtW - WingW) * .5f, Y + 5, WingW, Top - 5, EUnitView::Detail, 0, Form);
    }
    else
        Unit(C, X + InfoW, Y + 9, ArtW, ArtH, EUnitView::Detail, 0, Form);
    Text(C.DisplayName(Form), TitleX, Y + Top * .21, Mobile ? 24 : 33,
         Advanced ? (C.Advanced ? Gold : LockedInk) : Paper, LabelW, true);
    Text(FString::Printf(TEXT("%s   %s · %s"), RankName[C.Rank], *C.Race, *C.Job), TitleX, Y + Top * .43,
         Mobile ? 14 : 18, Grade[C.Rank], LabelW, true);
    StarRow(C, C.Advanced, TitleX, Y + Top * .62, Mobile ? 21 : 28, Promoting ? Age : -1);
    if (Promoting)
    {
        Shine(X, Y, Width, Top, Age - .15f, .7f);
        const auto& Entry = C.Advanced ? C.Traits[1] : C.StarSkills[C.Stars - 1];
        const FString Title = C.Advanced ? FString(TEXT("突破成功")) : FString::Printf(TEXT("升至 %d 星"), C.Stars);
        Box(X + 3, Y + Top * .76, InfoW - 6, Top * .24, RGB(0x221534, .92f), 6);
        Text(Entry.Detail.IsEmpty() ? Title : Title + TEXT(" · 解锁") + Entry.Name, TitleX, Y + Top * .88,
             Mobile ? 15 : 19, Gold, LabelW);
    }
    else if (!C.AdvName.IsEmpty())
    {
        const float SwitchW = Mobile ? 54 : 72, SwitchH = Mobile ? 30 : 36;
        const float Mid = Y + Top * .855f, Left = X + InfoW - SwitchW - 3;
        const float HintW = Left - X - 10;
        const FString Hint = Advanced ? FString(C.Advanced ? TEXT("已突破") : TEXT("未突破"))
                           : Mobile ? C.AdvName : TEXT("进阶 · ") + C.AdvName;
        Text(Hint, X + 3 + HintW * .5f, Mid, Mobile ? 14 : 17, Advanced && C.Advanced ? Gold : Dim, HintW, true);
        Frame(Left, Mid - SwitchH * .5f, SwitchW, SwitchH, Advanced ? RGB(0x3c3124) : RGB(0x273244),
              Advanced ? RGB(0x9b7943) : RGB(0x5f799b));
        Text(Advanced ? TEXT("基础") : TEXT("高阶"), Left + SwitchW * .5f, Mid, Mobile ? 15 : 17,
             Advanced ? Gold : RGB(0xbed4ef));
        Hit(Left - 4, Mid - SwitchH * .5f - 4, SwitchW + 8, SwitchH + 8, A::ToggleCardForm);
    }
    Y += Top + (Mobile ? 9 : 12);

    const float Cell = (Width + 6) / 3, RowH = Mobile ? 36 : 42;
    for (int32 K = 0; K < 9; ++K)
    {
        const int32 Key = StatKeys[K];
        const float Left = X + Cell * (K % 3), Pos = Y + (K / 3) * RowH, Mid = Pos + (RowH - 5) * .5;
        const bool Open = H.Tip == Key;
        Frame(Left, Pos, Cell - 6, RowH - 5, Open ? Raised : Deep, Open ? Gold : Edge, 4);
        const float Icon = Mobile ? 16 : 22;
        Art(StatIcon(C, Key), Left + 4, Mid - Icon * .5, Icon, Icon);
        Text(StatLabels[Key], Left + (Mobile ? 35 : 49), Mid, Mobile ? 13 : 15, Open ? Gold : Dim);
        Text(StatText(Stat(C, Key, Form), Key), Left + Cell - (Mobile ? 30 : 42), Mid, Mobile ? 14 : 16, Paper,
             Mobile ? 42 : 62);
        Hit(Left, Pos, Cell - 6, RowH - 5, A::Tip, Key);
    }
    Y += 3 * RowH + (Mobile ? 4 : 6);
    const auto& Bonds = G.Data->GetArrayField(TEXT("bonds"));
    const float By = B - (Mobile ? 72 : 87), Bw = (Width - 10) / 2;
    const float BondH = Mobile ? 44 : 52, Gap = Mobile ? 8 : 12;
    const float BondY = By - Gap - (Bonds.IsEmpty() ? 0 : BondH + Gap);
    const float AIHeight = Mobile ? 36 : 42;
    const bool HasCustomAI = G.Programs[0].Contains(C.Id);
    Button({}, X, BondY - AIHeight, Width, AIHeight, A::EditAI, int32(EAIEdit::Open), HasCustomAI);
    ColoredLine({{TEXT("AI  "), HasCustomAI ? Gold : Paper}, {H.AIEditor.Title(G, H.Inspect) + TEXT("    ›"), SkyBlue}},
                X + Width * .5f, BondY - AIHeight * .5f, Mobile ? 15 : 17, Width - 9);
    AbilityList(C, X, Y, Width, BondY - Y - AIHeight - Gap);
    if (!Bonds.IsEmpty())
    {
        const auto& Bond = Bonds[0]->AsObject();
        int32 Have = 0;
        for (const auto& Value : Bond->GetArrayField(TEXT("units")))
            for (int32 I : H.EditingDeck())
                Have += G.Cards[I].Id == int32(Value->AsNumber());
        Button(FString::Printf(TEXT("阵容羁绊    %s    %d / %d   ›"), *Bond->GetStringField(TEXT("name")), Have,
                               Bond->GetArrayField(TEXT("units")).Num()),
               X, BondY + Gap, Width, BondH, A::Bonds, 0, false, Mobile ? 15 : 17);
    }
    const bool Max = C.Stars == 4;
    const bool Ready = Max ? C.CanAdvance() : C.Shards >= C.Costs[C.Stars - 1];
    const FString Title = C.Advanced ? FString(TEXT("已突破"))
                          : Max ? FString::Printf(TEXT("突破   材料 %d/%d"), C.AdvMats, C.AdvCost)
                                : FString::Printf(TEXT("升星   %d / %d"), C.Shards, C.Costs[C.Stars - 1]);
    if (Ready)
        Button(Title, X, By, Bw, Mobile ? 46 : 56, A::Promote, 0, false, 17, true);
    else
    {
        const float Height = Mobile ? 46 : 56;
        Frame(X, By, Bw, Height, Deep);
        Text(Title, X + Bw * .5, By + Height * .5, 16, Dim, Bw - 8);
        Hit(X, By, Bw, Height, A::Promote);
    }
    const FString Change = H.Inspect != H.EditingDeck()[H.Slot] ? FString::Printf(TEXT("对比换入 · 位 %d"), H.Slot + 1)
                           : H.Pane == 1                        ? TEXT("取消换卡")
                                                                : TEXT("替换卡牌");
    Button(Change, X + Bw + 10, By, Bw, Mobile ? 46 : 56, A::Detail, 0, true);
}

#include "ZAIView.inl"

void FPaint::Bubble()
{
    // Negative keys identify the original card. Keep the sign for anchoring and toggling the two columns.
    const int32 Key = FMath::Abs(H.Tip);
    const auto* Anchor = H.Hits.FindByPredicate([this](const FZHit& Target)
    {
        return Target.Action == A::Tip && Target.Index == H.Tip && Target.InlineLink == H.TipInlineLink;
    });
    if (!Anchor)
    {
        // A resize can reflow a word outside the scroll clip. Don't leave scrolling blocked.
        H.ClearTip();
        return;
    }
    const auto& C = G.Cards[InspectedSoldier ? InspectedSoldier->Card
                            : H.Tip < 0 ? H.EditingDeck()[H.Slot] : H.Inspect];
    const auto Form = InspectedSoldier ? InspectedSoldier->Form : H.InspectingCard() ? H.InspectForm : EUnitForm::Standard;
    const bool Unlocked = AbilityUnlocked(C, Key, InspectedSoldier ? InspectedSoldier->RosterSide() : 0, Form);
    FString Name, Body;
    TConstArrayView<FCardLink> Links;
    TConstArrayView<FCardSpan> Spans;
    auto ShowLink = [&](const FCardLink& Link)
    {
        Name = Link.Title;
        Body = Link.Body;
        Links = Link.Children;
        Spans = Link.BodySpans;
    };
    if (Key < TraitTip)
    {
        const auto& Prop = G.Properties[Key];
        const auto DisplayForm = H.InBattle || H.Comparing ? EUnitForm::Standard : H.InspectForm;
        const FString Value = StatText(Stat(C, Key, DisplayForm), Key);
        Name = Prop->GetStringField(TEXT("name")) + TEXT("    ") + Value;
        Body = Prop->GetStringField(TEXT("desc"));
        if (Key == 8)
        {
            if (C.Flying)
            {
                Name = G.Flight.Name + TEXT("    ") + Value;
                Body = G.Flight.Detail;
            }
            else
                Body += TEXT("  ·  陆地");
        }
    }
    else
    {
        const bool IsSkill = Key >= SkillTip;
        const auto& Ability = AbilityForTip(C, Key);
        if (H.TipInlineLink != INDEX_NONE)
            ShowLink(Ability.Links[H.TipInlineLink]);
        else
        {
            Name = Ability.Name;
            Body = Ability.Detail;
            Links = Ability.Links;
            Spans = Ability.Spans;
            if (IsSkill)
                Name += FString::Printf(TEXT("    %d 星%s"), Key - SkillTip + 1,
                                        Unlocked ? TEXT(" · 已解锁") : TEXT("解锁"));
            else if (Key == TraitTip + 1 && !Unlocked)
                Name += TEXT("    突破后解锁");
        }
    }
    if (H.Comparing)
        Name = C.DisplayName() + TEXT("  ·  ") + Name;
    // Copy the anchor before adding hit regions, which may reallocate H.Hits.
    FZHit Target = *Anchor;
    FZHit Parent = Target;
    if (H.TipInlineLink != INDEX_NONE)
    {
        // Anchor horizontally to the word but keep the entire row and its other links visible.
        const auto* Row = H.Hits.FindByPredicate([Key](const FZHit& Hit)
        {
            return Hit.Index == Key && Hit.InlineLink == INDEX_NONE && Hit.Action == (Key < SkillTip ? A::Tip : A::None);
        });
        if (Row)
            Parent = *Row;
    }
    const float Size = Mobile ? 17 : 18, Width = Mobile ? 365 : 440;
    const auto Font = FontFor(Size);
    const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    const float LineH = FMath::Max(Size * 1.55f, float(Measure->GetMaxCharacterHeight(Font)) / Pixels);
    for (int32 Depth = 0;; ++Depth)
    {
        const auto Lines = Wrap(Body, Spans, Width - 36, Size);
        const float Height = 67 + LineH * Lines.Num();
        float X = FMath::Clamp(float((Target.Min.X + Target.Max.X - Width) * .5), 14.f, W - Width - 14);
        const float Below = Parent.Max.Y + 9, Above = Parent.Min.Y - Height - 9;
        const bool AboveSkills = H.Comparing && Key >= TraitTip;
        float Y = AboveSkills || Below + Height > B - 14 ? Above : Below;
        if (H.InBattle)
        {
            // Keep the first linked explanation in the same column, clear of the inspector and deck.
            const float Bottom = Mobile ? 625.f : 842.f;
            if (Depth == 1 && (Below + Height <= Bottom || Above >= 60))
            {
                X = Parent.Min.X;
                Y = Below + Height <= Bottom ? Below : Above;
            }
            else
            {
                X = FMath::Max(14.f, float(Parent.Min.X) - Width - (Depth ? 9 : 20));
                Y = (Target.Min.Y + Target.Max.Y - Height) * .5;
            }
        }
        else if (Depth > 0 && ((AboveSkills && Above < 14) || (!AboveSkills && Below + Height > B - 14)))
        {
            // Line up with the tapped word but leave the entire parent explanation readable.
            X = Parent.Min.X >= Width + 23 ? Parent.Min.X - Width - 9 : Parent.Max.X + 9;
            Y = (Target.Min.Y + Target.Max.Y - Height) * .5;
        }
        if (Depth > 0)
            Hit(0, 0, W, B, A::TipBack);
        Y = FMath::Clamp(Y, 14.f, B - Height - 14);
        Box(X - 3, Y + 4, Width + 6, Height + 4, RGB(0x060311, .65), 10);
        Frame(X, Y, Width, Height, RGB(0x241d38), Gold, 8);
        Text(Name, X + Width * .5, Y + 25, 19, Gold, Width - 30);
        Box(X + 16, Y + 45, Width - 32, 1, Edge);
        Hit(X, Y, Width, Height, A::TipBack);
        Parent = H.Hits.Last();
        const int32 Next = H.TipPath.IsValidIndex(Depth) ? H.TipPath[Depth] : INDEX_NONE;
        const bool LobbyAbility = !H.InBattle && !H.Comparing && Depth == 0 &&
                                  H.TipInlineLink == INDEX_NONE && Key >= TraitTip;
        const L BodyInk = LobbyAbility ? (Unlocked ? Green : LockedInk) : Paper;
        float Top = Y + 55;
        for (const auto& Line : Lines)
        {
            float Left = X + (Lines.Num() == 1 ? (Width - Line.Width) * .5f : 18.f);
            for (const auto& Run : Line.Runs)
            {
                DrawRun(Run, Links, Left, Top, Size, LineH, BodyInk);
                if (Next != INDEX_NONE && Next == Run.Link)
                    Target = H.Hits.Last();
                Left += Run.Width;
            }
            Top += LineH;
        }
        if (!Links.IsValidIndex(Next))
            break;
        ShowLink(Links[Next]);
    }
}

void FPaint::StarRow(const FCard& C, bool ShowBadge, float Center, float Y, float Size, float Age)
{
    // Lobby previews keep the saved progress. Battlefield groups follow the spawned form.
    if (ShowBadge)
    {
        const float Width = Size * 4, Height = Size + 3;
        Art(TEXT("card_hd/icons/troop_advanced"), Center - Width * .5f, Y - Height * .5f, Width, Height);
        return;
    }
    for (int32 J = 0; J < 4; ++J)
    {
        const float X = Center + (J - 1.5f) * Size * 1.12f;
        const float T = Age - J * StarStepDelay;
        const bool NewStar = Age >= 0 && J == C.Stars - 1;
        float Scale = 1, Angle = 0;
        if (NewStar && T > 0)
        {
            const float Rise = EaseOut(Phase(T, .26f)), Settle = EaseInOut(Phase(T - .26f, .2f));
            Scale = 1.7f * Rise - .7f * Settle;
            Angle = FMath::DegreesToRadians(140.f - 150 * Rise + 10 * Settle);
            if (T > .1f && T < .8f)
            {
                const float U = Phase(T - .1f, .7f);
                const float Alpha = Phase(U, .2f) * FMath::Sin(Phase(1 - U, .8f) * HALF_PI);
                const float Radius = Size * (.5f + 2.35f * EaseOut(U));
                for (int32 K = 1; K <= 6; ++K)
                {
                    const float R = Radius * K / 6;
                    Box(X - R, Y - R, 2 * R, 2 * R, RGB(0xffce57, Alpha * .12f), R);
                }
                const float R = Size * (.3f + 1.3f * EaseOut(Phase(T - .14f, .6f)));
                FSlateRoundedBoxBrush Ring(L::Transparent, R * S, RGB(0xffeba3, Alpha), 2.5f * S);
                Draw::MakeBox(List, ++Z, Rect(X - R, Y - R, 2 * R, 2 * R), &Ring, ESlateDrawEffect::None,
                              L::Transparent);
            }
            Sparks(X, Y, Size * 3.35f, Size * 3, T - .2f, 9, true);
        }
        else if (J < C.Stars && T > 0 && T < .32f)
            Scale += .35f * (EaseOut(Phase(T, .12f)) - EaseInOut(Phase(T - .12f, .2f)));

        // Draw the moving star in place of its static sprite.
        const float D = Size * Scale;
        if (D > 0)
            Art(J < C.Stars && (!NewStar || T > 0) ? TEXT("card_hd/icons/star") : TEXT("card_hd/icons/empty"),
                X - D * .5f, Y - D * .5f, D, D, true, L::White, Angle);
    }
}

void FPaint::Promotion(const FCard& C, float X, float Y, float Width, float Age)
{
    if (Age <= 0 || Age >= 1.31f)
        return;
    const float Alpha = Phase(Age, .09f) * Phase(1.31f - Age, .45f);
    const float Scale = .6f + .52f * EaseOut(Phase(Age, .22f)) - .12f * EaseInOut(Phase(Age - .22f, .16f));
    const float Size = FMath::Min(26.f, Width * .19f) * Scale;
    const float CY = Y - 30 * FMath::Sin(Phase(Age, 1.3f) * HALF_PI);
    const FString Label = FString::Printf(TEXT("升至 %d 星"), C.Stars);
    Text(Label, X, CY, Size, RGB(0xffe895, Alpha), Width - 6, true);
}

void FPaint::Breakthrough(const FSlateRect& Bounds, float Left, float Right)
{
    // Match BuzhenView.playBreakFx. All distances except the banner follow the card size.
    const float Age = H.BreakDuration - H.PromoteTime;
    const auto Center = Bounds.GetCenter2f(), Size = Bounds.GetSize2f();
    const float X = Center.X, Y = Center.Y, R = Size.GetMax();
    const float T = Age - .05f;
    if (T > 0 && T < 1.1f)
    {
        const float Radius = .95f * R * (.3f + 1.05f * EaseOut(T / 1.1f));
        const float Turn = FMath::DegreesToRadians(-70.f) * FMath::Sin(T / 1.1f * HALF_PI);
        const float Fade = Phase(T, .2f) * FMath::Sin(Phase(1.1f - T, .9f) * HALF_PI);
        TArray<FSlateVertex> Verts;
        TArray<SlateIndex> Indices;
        Verts.Reserve(36);
        Indices.Reserve(36);
        for (int32 I = 0; I < 12; ++I)
        {
            const float Angle = I * PI / 6 + Turn;
            const FColor Color(255, 226, 140, FMath::RoundToInt((I % 2 ? 70 : 110) * Fade));
            auto Vertex = [&](FVector2f P)
            {
                Indices.Add(Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
                    Geo.GetAccumulatedRenderTransform(), FVector2f(Offset) + P * S, FVector2f::ZeroVector, Color)));
            };
            Vertex(Center);
            for (float A0 : {Angle - .1f, Angle + .1f})
                Vertex(Center + FVector2f(FMath::Cos(A0), FMath::Sin(A0)) * Radius);
        }
        Draw::MakeCustomVerts(List, ++Z, FSlateResourceHandle(), Verts, Indices, nullptr, 0, 0);
    }
    if (T > 0 && T < .9f)
    {
        const float Open = EaseOut(Phase(T, .35f)), Close = FMath::Sin(Phase(.9f - T, .55f) * HALF_PI);
        const float Width = Size.X * .5f * (.15f + .85f * Open) * (.4f + .6f * Close);
        const float Height = Size.Y * 2.4f * (.1f + .9f * Open);
        const float Alpha = Phase(T, .15f) * FMath::Sin(Phase(.9f - T, .45f) * HALF_PI);
        TArray<FSlateGradientStop> Stops;
        Stops.Emplace(FVector2f(0, 0), RGB(0xffdf89, 0));
        Stops.Emplace(FVector2f(Width * .5f * S, 0), RGB(0xffefba, Alpha * .75f));
        Stops.Emplace(FVector2f(Width * S, 0), RGB(0xffdf89, 0));
        Draw::MakeGradient(List, ++Z, Rect(X - Width * .5f, Y - Height * .5f, Width, Height),
                           MoveTemp(Stops), Orient_Vertical);
    }
    if (T > 0 && T < 1)
    {
        const float Glow = R * .55f * (.4f + 2 * EaseOut(T));
        const float Alpha = Phase(T, .2f) * FMath::Sin(Phase(1 - T, .8f) * HALF_PI);
        for (int32 I = 1; I <= 6; ++I)
        {
            const float D = Glow * I / 6;
            Box(X - D, Y - D, D * 2, D * 2, RGB(0xffd678, .102f * Alpha), D);
        }
    }
    for (int32 I : {0, 1})
    {
        const float U = (Age - .08f - I * .14f) / .8f;
        if (U <= 0 || U >= 1)
            continue;
        const float Radius = R * .3f * (.5f + (2.9f + I) * EaseOut(U));
        const float Alpha = Phase(U, .15f) * FMath::Sin(Phase(1 - U, .85f) * HALF_PI);
        FSlateRoundedBoxBrush Ring(L::Transparent, Radius * S, RGB(0xffe8a0, .9f * Alpha), 3 * S);
        Draw::MakeBox(List, ++Z, Rect(X - Radius, Y - Radius, Radius * 2, Radius * 2), &Ring,
                      ESlateDrawEffect::NoPixelSnapping, L::Transparent);
    }
    if (Age < .47f)
    {
        const float Flash = Phase(Age, .07f) * FMath::Sin(Phase(.47f - Age, .4f) * HALF_PI);
        Box(Bounds.Left, Bounds.Top, Size.X, Size.Y, RGB(0xfff6d7, .8f * Flash), 12);
    }
    for (float Delay : {.1f, .55f})
        Shine(Bounds.Left, Bounds.Top, Size.X, Size.Y, Age - Delay, .7f);
    Sparks(X, Y, Size.X, Size.Y * .9f, Age - .12f, 14, true, {1.1f, 7, 4});
    Sparks(X, Y, Size.X * .8f, Size.Y * .72f, Age - .4f, 10, true, {1.1f, 5, 34});

    const float Scale = FMath::Clamp(Size.Y / 260.f, .82f, 1.f);
    const float Margin = BreakBannerHalfWidth * Scale + 6;
    BreakBanner(FMath::Clamp(X, Left + Margin, Right - Margin), Y, Scale, Age, G.Cards[H.PromotedCard].AdvName);
}

void FPaint::BreakBanner(float X, float Y, float Scale, float Age, const FString& Name)
{
    if (Age <= .25f)
        return;
    const float Fade = FMath::Sin(Phase(H.BreakDuration - Age, .5f) * HALF_PI);
    Y -= 14 * Scale * (1 - Fade);
    const float Half = BreakBannerHalfWidth * Scale * (.04f + .96f * EaseOut(Phase(Age - .25f, .32f)));
    const float Alpha = Phase(Age - .25f, .18f) * Fade;
    auto Band = [&](float Top, float Height, uint32 Ink, float Opacity)
    {
        TArray<FSlateGradientStop> Stops;
        for (float U : {0.f, .3f, .7f, 1.f})
            Stops.Emplace(FVector2f(2 * Half * U * S, 0), RGB(Ink, U == 0 || U == 1 ? 0 : Opacity * Alpha));
        Draw::MakeGradient(List, ++Z, Rect(X - Half, Y + Top * Scale, Half * 2, Height * Scale),
                           MoveTemp(Stops), Orient_Vertical);
    };
    Band(-48, 96, 0x120a1e, .88f);
    Band(-48, 2, 0xffde82, .95f);
    Band(46, 2, 0xffde82, .95f);

    // Render the falling letters at or above their displayed resolution, using just four font sizes.
    const FString Title = TEXT("突破成功");
    for (int32 I = 0; I < Title.Len(); ++I)
    {
        const float T = Age - .55f - I * .1f;
        if (T <= 0)
            continue;
        const float CX = X + (I - 1.5f) * 46 * Scale;
        const float Zoom = T < .2f ? 2.4f - 1.4f * FMath::Cube(T / .2f) : 1.f;
        const float RasterScale = FMath::CeilToFloat(Zoom * 2) * .5f;
        const float Squash = (1 - FMath::Square(1 - Phase(T - .2f, .08f))) *
                             FMath::Sin(Phase(.4f - T, .12f) * HALF_PI);
        Text(Title.Mid(I, 1), CX, Y - 12 * Scale, 40 * Scale * RasterScale, RGB(0xffe28c, Fade * Phase(T, .1f)), 0, true,
             FVector2f(Zoom + .12f * Squash, Zoom - .1f * Squash) / RasterScale);
        Sparks(CX, Y + 4, 30 * Scale, 27 * Scale, T - .2f, 4, true, {.6f, 4, 6});
    }
    Shine(X - 104 * Scale, Y - 39 * Scale, 208 * Scale, 54 * Scale, Age - 1.25f, .55f);
    if (Name.IsEmpty() || Age <= 1.2f)
        return;
    const float Opacity = Fade * Phase(Age - 1.2f, .3f);
    const float CY = Y + (38 - 10 * EaseOut(Phase(Age - 1.2f, .35f))) * Scale;
    const float LabelW = FMath::Min(124.f, Name.Len() * 22.f) * Scale;
    Text(Name, X, CY, 22 * Scale, RGB(0xffffff, Opacity), LabelW, true);
    FSlateRoundedBoxBrush Diamond(L::White, 0.f);
    for (int32 Side : {-1, 1})
    {
        const float CX = X + Side * (LabelW * .5f + 16 * Scale);
        Draw::MakeRotatedBox(List, ++Z, Rect(CX - 4 * Scale, CY - 4 * Scale, 8 * Scale, 8 * Scale), &Diamond,
                             ESlateDrawEffect::NoPixelSnapping, PI / 4, TOptional<FVector2f>(),
                             FSlateDrawElement::RelativeToElement, RGB(0xffe28c, Opacity));
        for (int32 K = 0; K < 8; ++K)
            Box(CX + (Side * (13 + K * 6) - 3) * Scale, CY - 1, 6 * Scale, 2, RGB(0xffe28c, Opacity * (.8f - K * .1f)));
    }
}

void FPaint::Unlock(float X, float Y, float Width, float Height, float Age, bool Trait)
{
    const float Alpha = Phase(Age, .2f) * EaseInOut(Phase(1.55f - Age, .9f));
    const float Fill = Width * EaseOut(Phase(Age, .45f));
    Box(X, Y, Fill, Height, RGB(0xffba40, .35f * Alpha), 4);
    Box(X, Y, Fill, 3, RGB(0xffedaf, .85f * Alpha), 1);
    Shine(X, Y, Width, Height, Age - .12f, .85f);
    Sparks(X + Width * .48f, Y + Height * .5f, Width * .48f, Height * .66f, Age - .22f, 8, true);
    // Keep the label on the top edge so it never replaces the unlocked skill's name.
    const float Fade = Phase(Age - .2f, .25f) * Phase(2.15f - Age, .45f);
    const float TagW = Trait ? 88 : 58;
    const float Left = X + Width - TagW - 8 + 16 * (1 - EaseOut(Phase(Age - .2f, .38f)));
    const float Top = Y - (Trait ? 8 : 5);
    Box(Left, Top, TagW, 19, RGB(0xffda67, Fade), 9);
    Text(Trait ? TEXT("新特性解锁") : TEXT("已解锁"), Left + TagW * .5f, Top + 9.5f, 13, RGB(0x302006, Fade), TagW - 7);
}

void FPaint::Compare()
{
    const int32 OldId = H.EditingDeck()[H.Slot], From = H.EditingDeck().Find(H.Inspect);
    const FCard& Old = G.Cards[OldId];
    const FCard& Next = G.Cards[H.Inspect];
    const bool Valid = G.ValidDeck(H.ProposedDeck());
    const float Width = Mobile ? 908 : 1020, Height = Mobile ? 682 : 796;
    const float X = (W - Width) * .5, Y = (B - Height) * .5, Mid = W * .5;
    const float CW = Mobile ? 162 : 194, CH = Mobile ? 257 : 304;
    const float Top = Y + (Mobile ? 90 : 106), RowH = Mobile ? 29 : 34;
    // Consume all hits below this modal, including touches over the play button.
    Box(0, 0, W, B, RGB(0x080515, .8));
    H.Hits.Reset();
    Hit(0, 0, W, B, H.Tip ? A::TipBack : A::CancelSwap);
    Frame(X, Y, Width, Height, Panel, Gold, 12);
    Hit(X, Y, Width, Height, H.Tip ? A::TipBack : A::None);
    Text(FString::Printf(TEXT("换卡对比   ·   卡组 %d   /   %d 号位"), H.Preset + 1, H.Slot + 1), Mid,
         Y + (Mobile ? 27 : 33), Mobile ? 21 : 25, Gold);
    const float Left = X + 28, Right = X + Width - 28 - CW;
    Text(TEXT("原卡牌"), Left + CW * .5, Top - 21, 18, Dim);
    Text(From >= 0 ? FString::Printf(TEXT("来自 %d 号位"), From + 1) : FString(TEXT("待换入")), Right + CW * .5,
         Top - 21, 18, Blue);
    Card(OldId, Left, Top, CW, CH, false, ECardView::Compare);
    Card(H.Inspect, Right, Top, CW, CH, false, ECardView::Compare);
    const float StatW = Right - Left - CW - 36, SX = Mid - StatW * .5;
    Text(TEXT("属性"), SX + StatW * .15, Top - 21, 16, Dim);
    Text(Old.DisplayName(), SX + StatW * .4, Top - 21, 17, Grade[Old.Rank], StatW * .24);
    Text(Next.DisplayName(), SX + StatW * .65, Top - 21, 17, Grade[Next.Rank], StatW * .24);
    Text(TEXT("变化"), SX + StatW * .89, Top - 21, 16, Dim);
    for (int32 K = 0; K < 9; ++K)
    {
        const int32 Key = StatKeys[K];
        const float Before = Stat(Old, Key), After = Stat(Next, Key), Diff = After - Before;
        const bool Same = FMath::IsNearlyZero(Diff), Better = Key == 9 ? Diff < 0 : Diff > 0;
        const float Row = Top + RowH * K, CY = Row + RowH * .5;
        const L Color = Same ? Dim : Better ? Green : Red;
        Box(SX, Row, StatW, RowH - 2, K % 2 ? RGB(0x2a223d) : Deep, 4);
        if (Key == 8)
        {
            Art(StatIcon(Old, Key), SX + StatW * .29, CY - 10, 20, 20);
            Art(StatIcon(Next, Key), SX + StatW * .54, CY - 10, 20, 20);
        }
        else
            Art(StatIcon(Old, Key), SX + 12, CY - 10, 20, 20);
        Text(G.Properties[Key]->GetStringField(TEXT("name")), SX + StatW * .158, CY, 16, Dim);
        Text(StatText(Before, Key), SX + StatW * .4, CY, 17, Paper);
        Text(StatText(After, Key), SX + StatW * .65, CY, 17, Paper);
        Text(Same ? FString(TEXT("—")) : StatText(Diff, Key, true), SX + StatW * .89, CY, 17, Color);
        Hit(SX + StatW * .275, Row, StatW * .25, RowH, A::Tip, -Key);
        Hit(SX + StatW * .525, Row, StatW * .25, RowH, A::Tip, Key);
    }
    const float SkillsY = Top + 9 * RowH + (Mobile ? 14 : 21), Line = Mobile ? 32 : 38;
    for (int32 J = 0; J < 6; ++J)
    {
        const float CY = SkillsY + Line * (J + .5);
        Box(X + 28, CY - Line * .5, Width - 56, Line - 2, J % 2 ? RGB(0x2a223d) : Deep, 4);
        const FString Label =
            J < 2 ? FString(J ? TEXT("进阶特性") : TEXT("基础特性")) : FString::Printf(TEXT("%d 星技能"), J - 1);
        Text(Label, Mid, CY, 16, Dim);
        auto Ability = [&](const FCard& C, int32 Side)
        {
            const auto& Entry = J < 2 ? C.Traits[J] : C.StarSkills[J - 2];
            const bool Locked = J == 1 ? !C.Advanced : J >= 2 && J - 1 > C.Stars;
            const float CX = Mid + Side * Width * .276;
            const int32 Key = Side * (TraitTip + J);
            if (!Entry.Detail.IsEmpty())
            {
                if (H.Tip == Key)
                    Box(CX - Width * .17, CY - Line * .5, Width * .34, Line - 2, Raised, 5);
                Hit(CX - Width * .19, CY - Line * .5, Width * .38, Line, A::Tip, Key);
            }
            Text(Locked && !Entry.Detail.IsEmpty() ? Entry.Name + TEXT("  ·  未解锁") : Entry.Name, CX, CY, 17,
                 Locked || Entry.Detail.IsEmpty() ? Dim : Gold, Width * .32);
        };
        Ability(Old, -1);
        Ability(Next, 1);
    }
    const float Bottom = Y + Height - (Mobile ? 70 : 78);
    if (!Valid)
        Text(H.LegendaryLimitText(), Mid, Bottom - 24, 17, Red);
    else
        Text(From >= 0 ? TEXT("两张卡牌将互换位置") : TEXT("绿色表示提升，红色表示降低。出兵间隔越短越好。"), Mid,
             Bottom - 24, 16, Dim);
    constexpr float ButtonW = 200, HalfGap = 8;
    const float ConfirmX = Mid + HalfGap;
    Button(TEXT("取消"), Mid - HalfGap - ButtonW, Bottom, ButtonW, 50, A::CancelSwap);
    if (Valid)
        Button(From >= 0 ? TEXT("确认互换") : TEXT("确认换入"), ConfirmX, Bottom, ButtonW, 50, A::ConfirmSwap,
               0, false, 18, true);
    else
    {
        Frame(ConfirmX, Bottom, ButtonW, 50, Deep);
        Text(TEXT("无法换入"), ConfirmX + ButtonW * .5, Bottom + 25, 18, Dim);
    }
}

void FPaint::Lobby()
{
    Box(-W, -B, W * 3, B * 3, Deep);
    Gradient(0, 0, W, B, RGB(0x19142a), RGB(0x0e0b19));
    float Header = Mobile ? 55 : 66, Rail = Mobile ? 95 : 203;
    Gradient(0, 0, W, Header, RGB(0x2c2441), Deep);
    Box(0, Header - 1, W, 2, Edge);
    Text(Mobile ? TEXT("小小争霸") : TEXT("小小争霸  ·  指挥大厅"), Mobile ? 60 : 199, Header / 2, Mobile ? 21 : 29,
         Gold);
    const auto& Deck = H.EditingDeck();
    Text(FString::Printf(TEXT("出战卡组  %d"), H.ActivePreset + 1), Mobile ? 715 : 1240, Header * .5, Mobile ? 16 : 18,
         Green);
    auto Wallet = G.Data->GetObjectField(TEXT("wallet"));
    float StartX = W - (Mobile ? 210 : 286);
    for (int32 J = 0; J < 2; ++J)
    {
        float X = StartX - (2 - J) * (Mobile ? 110 : 138);
        Frame(X, 12, Mobile ? 100 : 125, Header - 24, Deep);
        Art(J ? TEXT("card_hd/icons/gem") : TEXT("card_hd/icons/coin"), X + 6, Header * .5 - 12, 24, 24);
        Text(FString::FromInt(Wallet->GetIntegerField(J ? TEXT("gems") : TEXT("coins"))), X + (Mobile ? 64 : 78),
             Header * .5, 17, J ? Grade[3] : Gold);
    }
    if (H.HasReplay && !H.Online())
        Button(TEXT("上局回放"), Mobile ? 505 : 865, 8, Mobile ? 116 : 154, Header - 16, A::Replay, 0, false, Mobile ? 16 : 19);
    Button(TEXT("开始对战"), StartX, 8, W - StartX - 14, Header - 16, A::Play, 0, false, Mobile ? 17 : 21, true);
    Box(0, Header + 1, Rail, B - Header - 1, RGB(0x181326));
    Box(Rail, Header, 1, B - Header, Edge);
    const bool AllCards = H.Pane == AZBattleHUD::AllCardsPane;
    float NavY = Mobile ? 87 : 96;
    auto Nav = [&](int32 Pane, const TCHAR* Title, const TCHAR* Icon, float Size = 40)
    {
        const bool On = H.Pane == Pane || (Pane == 0 && H.Pane == 1);
        Frame(10, NavY, Rail - 20, Mobile ? 80 : 60, On ? Raised : Panel, On ? Gold : Panel);
        Art(Icon, (Mobile ? 48 : 46) - Size / 2, NavY + (Mobile ? 26 : 30) - Size / 2, Size, Size);
        Text(Title, Mobile ? 47 : 128, NavY + (Mobile ? 60 : 30), Mobile ? 14 : 19, On ? Gold : Paper);
        Hit(10, NavY, Rail - 20, Mobile ? 80 : 60, A::Roster, Pane);
        NavY += Mobile ? 95 : 78;
    };
    Nav(0, TEXT("卡牌军团"), TEXT("card_hd/icons/cards"));
    if (Mobile)
        Nav(AZBattleHUD::AllCardsPane, TEXT("所有卡牌"), TEXT("card_hd/icons/property_3"));
    Nav(4, TEXT("战场大厅"), TEXT("card_hd/icons/battle"));
    Nav(2, TEXT("防御塔"), TEXT("buildings/abbey/watch"), 35);
    Nav(3, TEXT("羁绊图鉴"), TEXT("card_hd/icons/faction_2"), 35);
    const float X = Mobile ? 108 : 219, End = Mobile ? 970 : 1410, Y = Mobile ? 60 : 80, Width = End - X;
    if (!Mobile)
        Frame(X, Y, Width, 249, Panel, RGB(0xbb9441));
    Text(TEXT("我的卡组"), X + 57, Y + 25, 18, Gold);
    for (int32 I = 0; I < 3; ++I)
    {
        const float Left = X + 112 + I * 49;
        Button(FString::FromInt(I + 1), Left, Y + 6, 42, 38, A::Preset, I, H.Preset == I);
    }
    if (H.ActivePreset == H.Preset)
        Text(TEXT("当前出战"), X + 332, Y + 25, 17, Green);
    else
        Button(TEXT("设为出战"), X + 268, Y + 6, 127, 38, A::SetActive, 0, false, 17, true);
    if (H.Pane == 1)
        Text(FString::Printf(TEXT("选择兵种替换 %d 号位 · %s"), H.Slot + 1, *G.Cards[Deck[H.Slot]].DisplayName()),
             X + (Mobile ? 535 : 700), Y + 25, 17, Gold, Mobile ? 259 : 530);
    if (!Mobile || H.Pane == 0)
    {
        for (int32 I = 0; I < 8; ++I)
        {
            float Lft = Mobile ? X + (I % 4) * 217 : X + 14 + I * 117, Top = Mobile ? 108 + (I / 4) * 283 : 134;
            float CW = Mobile ? 208 : 109, CH = Mobile ? 274 : 181;
            Card(Deck[I], Lft, Top, CW, CH, H.Slot == I, ECardView::Deck, I);
            Hit(Lft, Top, CW, CH, A::Slot, I);
        }
        float Tx = Mobile ? 108 : 1168, Ty = Mobile ? 675 : 134;
        Frame(Tx, Ty, Mobile ? 862 : 228, Mobile ? 61 : 181, Deep);
        Text(TEXT("防御塔"), Tx + 47, Ty + (Mobile ? 30 : 22), 16, Gold);
        int32 K = 0;
        for (auto& T : G.Towers)
            if (T->GetIntegerField(TEXT("level")) == 1)
            {
                float Lft = Tx + (Mobile ? 108 + K * 148 : 12 + K * 71);
                Art(TowerIcon(T), Lft, Ty + (Mobile ? 7 : 54), Mobile ? 46 : 60, Mobile ? 46 : 63);
                Text(T->GetStringField(TEXT("name")), Lft + (Mobile ? 80 : 29), Ty + (Mobile ? 30 : 143), 15, Paper,
                     66);
                ++K;
            }
        Hit(Tx, Ty, Mobile ? 862 : 228, Mobile ? 61 : 181, A::TowerList);
        if (Mobile)
            Button(TEXT("羁绊图鉴"), Tx + 675, Ty + 9, 168, 43, A::Bonds);
    }

    if (AllCards || H.Pane == 1 || (!Mobile && H.Pane == 0))
    {
        const int32 Cols = Mobile ? AZBattleHUD::MobileCardColumns : 6, RowStep = Mobile ? 278 : 304;
        const float Y0 = Mobile ? 109 : 343, Step = (Width - 24) / Cols;
        Frame(X, Y0, Width, B - Y0 - 14);
        Text(AllCards ? TEXT("所有卡牌") : H.Pane == 1 ? TEXT("选择换入") : TEXT("备选卡牌"),
             X + 65, Y0 + 29, 19, Gold);
        float Left = X + 122;
        auto Filter = [&](const TCHAR* Title, A Action, int32 Id, bool Active)
        {
            const bool All = Action == A::Race && !Id;
            const float TabW = All ? (Mobile ? 110 : 132) : (Mobile ? 76 : 92);
            const float Mid = Y0 + 29, IconX = Left + (Mobile ? 7 : 11);
            Button({}, Left, Y0 + 9, TabW, 40, Action, Id, Active);
            if (All)
            {
                Art(TEXT("card_hd/icons/faction_1"), IconX, Mid - 13, 20, 22);
                Art(TEXT("card_hd/icons/faction_2"), IconX + 12, Mid - 8, 20, 22);
            }
            else
            {
                const FString Icon = Action == A::Race ? FString::Printf(TEXT("card_hd/icons/faction_%d"), Id)
                                                        : FString::Printf(TEXT("card_hd/icons/rank_%d"), Id);
                Art(Icon, IconX, Mid - 12, 24, 24);
            }
            const float TextLeft = IconX + (All ? 35 : 28);
            Text(Title, (TextLeft + Left + TabW - 5) * .5, Mid, Mobile ? 15 : 17, Active ? Gold : Paper,
                 Left + TabW - TextLeft - 5);
            Left += TabW + (Mobile ? 5 : 8);
        };
        Filter(TEXT("全部种族"), A::Race, 0, H.FilterRace == 0);
        Filter(TEXT("人族"), A::Race, 1, H.FilterRace == 1);
        Filter(TEXT("亡灵"), A::Race, 2, H.FilterRace == 2);
        Left += Mobile ? 7 : 14;
        for (int32 I = 1; I <= 4; ++I)
            Filter(RankName[I], A::Rank, I, H.FilterRank == I);
        const auto Ordered = H.CandidateCards();
        if (AllCards)
            Text(FString::Printf(TEXT("%d / %d 张"), Ordered.Num(), G.Cards.Num()), End - 64, Y + 25, 17, Dim);
        auto& Scroll = H.Candidates;
        const int32 Rows = FMath::DivideAndRoundUp(Ordered.Num(), Cols);
        const int32 ViewHeight = RowStep * 2;
        BeginList(Scroll, X + 6, Y0 + 51, Width - 16, ViewHeight, RowStep * .25f, Rows * RowStep);
        for (int32 J = 0; J < Ordered.Num(); ++J)
        {
            const float YY = Y0 + 57 + J / Cols * RowStep - Scroll.Offset;
            const float CW = Step - 10, CH = Mobile ? 266 : 287;
            if (YY + CH + 6 <= Scroll.Bounds.Min.Y || YY - 6 >= Scroll.Bounds.Max.Y)
                continue;
            const float XX = X + 15 + J % Cols * Step;
            const int32 Id = Ordered[J];
            const bool InDeck = Deck.Contains(Id);
            // A second copy of a desktop deck card shares its selection, but only the slot plays promotion effects.
            Card(Id, XX, YY, CW, CH, Id == H.Inspect, InDeck && !Mobile ? ECardView::DeckCopy : ECardView::Candidate);
            if (InDeck)
            {
                if (!AllCards)
                    Box(XX + 2, YY + 2, CW - 4, CH - 4, RGB(0x120c25, .4), 5);
                Frame(XX + CW * .5 - 32, YY + 8, 64, 24, Deep, Gold);
                Text(H.Preset == H.ActivePreset ? TEXT("出战中") : TEXT("本组中"), XX + CW * .5, YY + 20, 13, Gold);
            }
            Hit(XX, YY, CW, CH, A::Choose, Id);
        }
        EndList();
        if (Scroll.MaxOffset > 0)
        {
            // The last jump may overlap the previous page to keep both rows filled.
            const int32 Pages = FMath::DivideAndRoundUp(Rows, 2);
            const int32 TopRow = FMath::RoundToInt(Scroll.Offset / RowStep);
            const int32 Page = TopRow == Rows - 2 ? Pages - 1 : TopRow / 2;
            const float PageW = Mobile ? 98 : 125;
            Button(FString::Printf(TEXT("%d / %d    ›"), Page + 1, Pages), End - PageW - 14, Y0 + 9, PageW, 40,
                   A::More, (Page + 1) % Pages * ViewHeight);
        }
        if (!Mobile)
            Text(H.LegendaryLimitText() + TEXT("，其他品阶不限。"), X + Width * .5, 1030, 17, Dim);
    }
    else if (H.Pane != 0)
    {
        float Top = Mobile ? 120 : 345;
        Frame(X, Top, Width, B - Top - 14);
        if (H.Pane == 2)
        {
            int32 J = 0;
            for (auto& T : G.Towers)
            {
                float CW = (Width - 30) / 3, CH = Mobile ? 106 : 124, XX = X + 15 + CW * (J / 5),
                      YY = Top + 18 + CH * (J % 5);
                Frame(XX, YY, CW - 8, CH - 6, Deep);
                Art(TowerIcon(T), XX + 6, YY + 12, 72, 72);
                Text(T->GetStringField(TEXT("name")), XX + CW * .61, YY + 25, 19, Gold);
                Text(FString::Printf(TEXT("Lv.%d    金币 %d"), T->GetIntegerField(TEXT("level")),
                                     T->GetIntegerField(TEXT("price"))),
                     XX + CW * .61, YY + 53, 16, Paper);
                Text(FString::Printf(TEXT("攻击 %d    射程 %.1f"), T->GetIntegerField(TEXT("atk")),
                                     T->GetNumberField(TEXT("range"))),
                     XX + CW * .61, YY + 80, 15, Dim);
                ++J;
            }
        }
        if (H.Pane == 3)
        {
            float RowY = Top + 36;
            for (auto& Item : G.Data->GetArrayField(TEXT("bonds")))
            {
                auto Bond = Item->AsObject();
                Text(Bond->GetStringField(TEXT("name")), X + Width * .5, RowY, 24, Gold);
                int32 K = 0;
                for (auto& Ref : Bond->GetArrayField(TEXT("units")))
                {
                    int32 Id =
                        G.Cards.IndexOfByPredicate([&](const FCard& C) { return C.Id == int32(Ref->AsNumber()); });
                    if (Id < 0)
                        continue;
                    float Left = X + Width * .5 - 284 + K * 196;
                    Card(Id, Left, RowY + 41, 176, 245, Deck.Contains(Id));
                    ++K;
                }
                Paragraph(Bond->GetStringField(TEXT("desc")).Replace(TEXT("\n"), TEXT(" ")), X + 52, RowY + 325,
                          Width - 104, 20, 4, Paper);
                Text(TEXT("配置预览   ·   金框为阵容内兵种"), X + Width * .5, RowY + 459, 16, Dim);
                RowY += 520;
            }
        }
        if (H.Pane == 4)
        {
            // Five playable entries fit in two rows on both screen layouts.
            const float Column = Width / 3.f;
            const float CardW = Column - 24;
            int32 K = 0;
            for (int32 I = G.Maps.Num() - 1; I >= 0; --I)
            {
                auto M = G.Maps[I];
                if (!G.CanSelectMap(I, Mobile))
                    continue;
                int32 C = M->GetIntegerField(TEXT("cols")), R = M->GetIntegerField(TEXT("rows"));
                if (!M->GetBoolField(TEXT("horizontal")))
                    Swap(C, R);
                const float XX = X + Column * (K % 3) + 12, YY = Top + 16 + (K / 3) * 282;
                Frame(XX, YY, CardW, 266, Deep, I == H.MapIndex ? Gold : Edge);
                if (M->GetIntegerField(TEXT("id")) == SunkenPassId)
                    Art(TEXT("textures/sunken_pass/vista"), XX + 9, YY + 9, CardW - 18, 192);
                else
                {
                    const float D = FMath::Min((CardW - 24) / (C + .5f), 177.f / (R * .59f));
                    for (int32 RowId = 0; RowId < R; ++RowId)
                        for (int32 ColId = 0; ColId < C; ++ColId)
                            Art(ColId < C / 2 ? TEXT("textures/pixel45/tiles/px45_tile_blue_a_v1")
                                              : TEXT("textures/pixel45/tiles/px45_tile_red_a_v1"),
                                XX + CardW * .5f + (ColId - C * .5 + (RowId & 1) * .5 - .25) * D,
                                YY + 101 + (RowId - R * .5) * D * .59, D, D * .86, false);
                }
                Button(FString::Printf(TEXT("%s   %d × %d"), *M->GetStringField(TEXT("name")), C, R), XX + 9, YY + 210,
                       CardW - 18, 45, A::SelectMap, I, I == H.MapIndex);
                Hit(XX + 9, YY + 9, CardW - 18, 192, A::SelectMap, I);
                ++K;
            }
        }
    }
    Detail();
    if (BreakBounds.IsSet() && !H.Comparing)
        Breakthrough(BreakBounds.GetValue(), X, End);
    if (H.Comparing)
        Compare();
    if (H.Tip)
        Bubble();
    if (H.DragCard >= 0)
        Card(H.DragCard, H.Pointer.X - 55, H.Pointer.Y - 80, 110, 160, true);
}
void FPaint::ProgressDial(FVector2D Center, float Radius, float Progress, L Elapsed, L Remaining)
{
    const float R = Radius - 2;
    Box(Center.X - Radius, Center.Y - Radius, Radius * 2, Radius * 2, RGB(0x2b263a), Radius);
    Frame(Center.X - R, Center.Y - R, R * 2, R * 2, Elapsed, RGB(0xffd84a), R);
    // The remaining sector shrinks clockwise from twelve o'clock.
    const int32 Steps = FMath::Max(2, FMath::CeilToInt((1 - Progress) * 30));
    TArray<FSlateVertex> Verts;
    TArray<SlateIndex> Indices;
    Verts.Reserve(Steps + 2);
    Indices.Reserve(Steps * 3);
    const FVector2f Origin(Offset + Center * S);
    const FColor Fill = Remaining.ToFColor(true);
    auto Vertex = [&](FVector2f Position)
    {
        Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
            Geo.GetAccumulatedRenderTransform(), Position, FVector2f(.5, .5), Fill));
    };
    Vertex(Origin);
    FVector2f Hand;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float Angle = 2 * PI * FMath::Lerp(Progress, 1.f, float(I) / Steps);
        const auto P = Origin + FVector2f(FMath::Sin(Angle), -FMath::Cos(Angle)) * ((R - 1.5f) * S);
        Vertex(P);
        if (!I)
            Hand = P;
        else
            Indices.Append({0, SlateIndex(I), SlateIndex(I + 1)});
    }
    const auto* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    auto Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White, FVector2f(1, 1), 1);
    Draw::MakeCustomVerts(List, ++Z, Handle, Verts, Indices, nullptr, 0, 0);
    TArray<FVector2f> Line = {Origin, Hand};
    Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Line, ESlateDrawEffect::None, RGB(0xffc440), true, 2 * S);
    Box(Center.X - 4, Center.Y - 5, 3, 3, RGB(0xffffff, .55), 1.5);
}

void FPaint::BuildingLabel(FVector2D Center, const FString& Name, bool Enemy, float Size, float Width, L Tint)
{
    // Reserve the flag and gap before fitting the name. Centre the pair over the status row.
    const float Unit = Size / 14.f;
    const float Prefix = 16 * Unit;
    const float NameWidth = Text(Name, Center.X + Prefix * .5f, Center.Y, Size, Tint, Width - Prefix, true);
    const float X = Center.X - (NameWidth + Prefix) * .5f, Y = Center.Y;
    Box(X, Y - 8 * Unit, 4 * Unit, 16 * Unit, Deep);
    Box(X + Unit, Y - 7 * Unit, 2 * Unit, 14 * Unit, Gold);

    // Dark-edged swallowtail stays legible against stone, roofs and firelight.
    TArray<FSlateVertex> Verts;
    const FVector2f Origin(Offset + FVector2D(X, Y) * S);
    auto Point = [&](float DX, float DY, L Color)
    {
        Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
            Geo.GetAccumulatedRenderTransform(), Origin + FVector2f(DX, DY) * (Unit * S),
            FVector2f::ZeroVector, Color.ToFColor(true)));
    };
    const L Top = Enemy ? Red : Blue, Bottom = Enemy ? RGB(0xe02240) : RGB(0x1474eb);
    Point(3, -7, Deep); Point(14, -7, Deep); Point(11, -1.5f, Deep); Point(14, 4, Deep); Point(3, 4, Deep);
    Point(3, -6, Top); Point(12, -6, Top); Point(9.5f, -1.5f, Bottom); Point(12, 3, Bottom); Point(3, 3, Bottom);
    static const TArray<SlateIndex> Indices = {0,1,2, 0,2,4, 4,2,3, 5,6,7, 5,7,9, 9,7,8};
    Draw::MakeCustomVerts(List, ++Z, FSlateResourceHandle(), Verts, Indices, nullptr, 0, 0);
}

void FPaint::CampStatus(FVector2D Center, int32 Cell)
{
    const auto& T = G.Tiles[Cell];
    const auto& Card = G.Cards[T.Card];
    const int32 Alive = CampCounts[Cell];
    const float FontSize = Mobile ? 14.f : 12.f;
    if (Alive >= Card.Cap)
    {
        Text(TEXT("满员"), Center.X, Center.Y, FontSize, Gold, 0, true);
        return;
    }

    const float Spawn = Card.Spec(T.CampForm()).Spawn;
    const bool Counting = G.Tick >= 0 && T.Timer < Spawn;
    const float Radius = Mobile ? 10.f : 9.f;
    constexpr float Gap = 3.f;
    // Center the count and dial as one line, using the rendered text width.
    const float X = Center.X - (Counting ? Radius + Gap * .5f : 0.f);
    const float Width = Text(FString::Printf(TEXT("%d/%d"), Alive, Card.Cap), X, Center.Y, FontSize, Blue, 0, true);
    if (Counting)
        ProgressDial(Center + FVector2D((Width + Gap) * .5f, 0), Radius,
                     Phase(T.Timer + H.Accumulator, Spawn), RGB(0xe8a531), Deep);
}

void FPaint::FloatingNumber(FVector2D Point, const FString& Label, float Age, L Color, bool Critical)
{
    const float T = Age / .75f;
    if (T < 0 || T >= 1)
        return;
    const float Scale = Critical ? FZCritClip::Pop(Age) :
                        T < .12f ? .65f + .53f * T / .12f : T < .24f ? 1.18f - .18f * (T - .12f) / .12f : 1.f;
    Point.Y -= 42 * T;
    // Keep the pop inside the visible playfield without moving hits from behind a panel onto another unit.
    const float Margin = Critical ? FMath::Max(60.f, Label.Len() * 17.f + 8) : 26.f;
    const bool BesidePanel = Mobile && Point.Y > 110 - Margin &&
                             (H.ReportOpen || (SelectedHeight() > 0 && Point.Y < 110 + SelectedHeight() + Margin));
    const float Right = !Mobile ? 1559.f : BesidePanel ? MobilePanelX : W;
    if (Point.X < Right)
        Point.X = FMath::Clamp(Point.X, double(Margin), double(Right - Margin));
    if (Critical)
        Color = Age < .07f ? L::White : RGB(0xfff096);
    Color.A = FMath::Min(1.f, (1 - T) / .7f);
    if (const auto* F = Critical ? H.CritClip.Sample(Age) : nullptr)
    {
        const auto TopLeft = Point - F->Pivot * Scale;
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.SetResourceObject(H.Image(FZCritClip::Directory / TEXT("sheet")));
        Brush.SetUVRegion(F->UV);
        Draw::MakeBox(List, ++Z, Rect(TopLeft.X, TopLeft.Y, F->Size.X * Scale, F->Size.Y * Scale),
                      &Brush, ESlateDrawEffect::NoPixelSnapping, L(1, 1, 1, Color.A));
    }
    // Draw the outlined digits over the spark, as in the Cocos critical-hit preview.
    // Cache one face at the peak size so that the bounce never magnifies a smaller glyph.
    const float Density = Critical ? 1.7f : 1.f;
    const float FontSize = Critical ? FMath::RoundToFloat(24 * 1.45f) : 18.f;
    Text(Label, Point.X, Point.Y, FontSize * Density, Color, 130 * Density, true,
         FVector2f(Scale / Density, Scale / Density), Critical ? 2.5f * Density : 1.5f);
}

FBox2D BoardBounds(const AZBattleHUD& H)
{
    const double Right = H.Deploying() ? H.GMBoardWidth() : H.Mobile ? 1334 : 1560;
    const double Bottom = H.Deploying() ? (H.Mobile ? 750 : 1080) : H.Mobile ? 633 : 898;
    return FBox2D({0, 50}, {Right, Bottom});
}

void FPaint::Overlay()
{
    auto& Table = *H.Table;
    auto Project = [&](FVector Position) { return (Table.ProjectAt(Position) - H.Origin) / H.Ratio; };
    const auto Bounds = BoardBounds(H);
    auto Visible = [&](FVector2D P) { return Bounds.IsInside(P); };
    auto Bar = [&](FVector2D Point, float Width, float Ratio, bool Enemy)
    {
        if (!Visible(Point))
            return;
        Box(Point.X - Width / 2 - 1, Point.Y - 3, Width + 2, 7, Deep, 1);
        Box(Point.X - Width / 2, Point.Y - 2, Width * FMath::Clamp(Ratio, 0.f, 1.f), 4, Enemy ? Red : Blue);
    };
    if (G.Tiles.IsValidIndex(H.Selected))
    {
        const auto& T = G.Tiles[H.Selected];
        FRow Rule;
        if (T.Site == ESite::Tower)
            Rule = G.Towers[T.Tower];
        if (T.Site == ESite::Castle)
            Rule = G.Data->GetObjectField(TEXT("castle"));
        if (Rule)
        {
            // Outline the exact set of in-range cells using the combat distance metric.
            const float Range = Rule->GetNumberField(TEXT("range"));
            const auto Color = T.Side ? RGB(0xf66086, .8) : RGB(0x57dfff, .8);
            int32 Layer = ++Z;
            for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
            {
                if (G.Distance(H.Selected, Cell) > Range)
                    continue;
                const FVector Center = Table.Centers[Cell];
                for (int32 K = 0; K < 6; ++K)
                {
                    auto V1 = Table.Corner(K), V2 = Table.Corner(K + 1);
                    auto Across = Center + V1 + V2;
                    bool Inside = G.Tiles[Cell].Adjacent.ContainsByPredicate(
                        [&](int32 N)
                        {
                            return (Table.Centers[N] - Across).SizeSquared2D() < 1 &&
                                   G.Distance(H.Selected, N) <= Range;
                        });
                    if (Inside)
                        continue;
                    TArray<FVector2f> Points = {FVector2f(Offset + Project(Center + V1) * S),
                                                FVector2f(Offset + Project(Center + V2) * S)};
                    Draw::MakeLines(List, Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true,
                                    1.5f);
                }
            }
        }
    }
    for (auto& Item : Table.Buildings)
    {
        auto& T = G.Tiles[Item.Id];
        auto Foot = Project(Item.Foot);
        if (!Visible(Foot))
            continue;
        if (H.ChoosingSite)
        {
            FString Label = SiteName(G, T, H.MySide());
            if (T.Site == ESite::Mine && T.Level > 1)
                Label += FString::Printf(TEXT(" Lv%d"), T.Level);
            BuildingLabel(Foot, Label, T.Side != 0, 13, 78, Item.Id == H.Selected ? Gold : Paper);
            continue;
        }
        bool Castle = T.Site == ESite::Castle, Compact = H.Overview && !Castle;
        auto Top = Project(Item.Head);
        if (Castle || T.HP + Item.PendingDamage < T.MaxHP)
            Bar(Top, Castle ? 63 : 40, (T.HP + Item.PendingDamage) / T.MaxHP, T.Side == 1);
        if (T.Side == H.MySide() && T.Income > 0)
        {
            ProgressDial(Foot + FVector2D(0, Compact && Item.Id != H.Selected ? 0 : 21), Mobile ? 12.f : 11.f,
                         IncomeProgress(T), RGB(0x181326), RGB(0x78541e));
            if (T.PaidTick != INDEX_NONE && G.Tick - T.PaidTick < BattleTime::FromTenths(8))
                FloatingNumber((Foot + Top) * .5 - FVector2D(0, 12), FString::Printf(TEXT("+%d"), T.PaidGold),
                               (G.Tick - T.PaidTick) * BattleTime::Seconds + H.Accumulator, RGB(0xffd84a), false);
        }
        if (!Compact || Item.Id == H.Selected)
        {
            FString Label = SiteName(G, T, H.MySide());
            if (T.Level > 1)
                Label += FString::Printf(TEXT(" Lv%d"), T.Level);
            const float Width = FMath::Clamp(Table.ScaleAt(Item.Foot) / H.Ratio * 96, 51.f, 104.f);
            BuildingLabel(Foot, Label, T.Side != 0, Mobile ? 15 : 14, Width, Item.Id == H.Selected ? Gold : Paper);
            if (T.Side == H.MySide() && T.Site == ESite::Camp)
                CampStatus(Foot + FVector2D(0, 19), Item.Id);
        }
        // Keep the tile tappable while the building rises from the ground.
        const auto Center = Project(Table.Centers[Item.Id]);
        if (Visible(Center))
        {
            const float Radius = FMath::Clamp(21.f * Table.ScaleAt(Item.Foot) / H.Ratio, 9.f, 21.f);
            Hit(Center.X - Radius, Center.Y - Radius, Radius * 2, Radius * 2, A::Select, Item.Id);
        }
        if (Foot.Y > Top.Y)
            Hit(Foot.X - 21, Top.Y + 8, 42, Foot.Y - Top.Y, A::Select, Item.Id);
    }
    TMap<int32, FVector2D, TInlineSetAllocator<16>> AboveBuffs;
    for (auto& Item : Table.Units)
    {
        const auto& U = G.Army[Item.Id];
        auto Top = Project(Item.StatusHead);
        if (!Visible(Top))
            continue;
        const float MaxHP = G.MaxHP(U);
        // BattleView.syncHpBarVisibility keeps the team HP bar visible for the full ward lifetime.
        const float WardFraction = U.Ward.Fraction(G.Tick);
        const bool Health = WardFraction > 0 || (U.ShowHealth(G.Tick) && (Item.PendingDamage == 0 || U.HP + Item.PendingDamage < MaxHP));
        const float BarWidth = (Mobile ? 29.f : 25.f) * Table.March[Item.Id].FormScale;
        if (Health)
            Bar(Top, BarWidth, (U.HP + Item.PendingDamage) / MaxHP, U.Side == 1);
        if (WardFraction > 0)
        {
            const float Left = Top.X - BarWidth * .5f;
            const float Fill = BarWidth * WardFraction;
            Box(Left - 1, Top.Y - 8, BarWidth + 2, 5, RGB(0x684014), 1);
            Box(Left, Top.Y - 7, Fill, 3, RGB(0xffd84a));
            Box(Left, Top.Y - 7, Fill, 1, RGB(0xffefa4));
            Top.Y -= 5;
        }

        // Icons are independent of the health timer. Reserve space only for loaded sprites.
        auto Icons = G.BuffIcons(U);
        Icons.RemoveAll([&](const FBuffDisplay* Buff) { return !H.Image(Buff->Sprite); });
        if (!Icons.IsEmpty())
        {
            const float Size = FMath::Clamp(18.f * Table.ScaleAt(Item.StatusHead) / H.Ratio, Mobile ? 15.f : 13.f, 32.f);
            const float Step = Size + 2;
            Top.Y -= Size + (Health ? 6 : 2);
            for (int32 J = 0; J < Icons.Num(); ++J)
            {
                const float Left = Top.X + (J - .5f * (Icons.Num() - 1)) * Step - Size / 2;
                Art(Icons[J]->Sprite, Left, Top.Y, Size, Size);
                if (Icons[J] == G.Buffs.Find(113))
                    Text(FString::FromInt(U.Mage.Marks(G.Tick)), Left + Size, Top.Y + Size * .7f, 12, Gold);
            }
            // Start numbers above the actual row, including the selection arrow at play zoom.
            if (!G.Impacts.IsEmpty())
                AboveBuffs.Add(U.Serial, Top - FVector2D(0, U.Serial == H.SelectedSoldier ? 36 : 17));
        }
        if (U.HealedAt >= 0 && U.Healed > 0 && G.Tick - U.HealedAt < BattleTime::FromTenths(8))
            FloatingNumber(Top - FVector2D(17, 20), FString::Printf(TEXT("+%d"), FMath::RoundToInt(U.Healed)),
                           (G.Tick - U.HealedAt) * BattleTime::Seconds + H.Accumulator, Green);
        if (H.SelectedSoldier != INDEX_NONE && U.Serial == H.SelectedSoldier)
        {
            TArray<FVector2f> Arrow;
            for (const FVector2D D : {FVector2D(-10, -17), FVector2D(0, -8), FVector2D(10, -17)})
                Arrow.Add(FVector2f(Offset + (Top + D) * S));
            Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, Deep, true, 7 * S);
            Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, Gold, true, 4 * S);
        }
    }
    // Only icons, prices and their hit regions belong above the standees.
    for (const auto& Marker : H.BuildMarkers)
    {
        const int32 I = Marker.Cell, Price = Marker.Price;
        const auto Screen = Marker.Screen;
        const L PriceColor = G.Gold[H.MySide()] < Price ? RGB(0xff5252) : Gold;
        const FString Cost = FString::FromInt(Price);
        if (Marker.Folded)
        {
            Frame(Screen.X - 21, Screen.Y - 10, 42, 20, RGB(0x181128, .9), RGB(0xb9954f), 6);
            Text(Cost, Screen.X, Screen.Y, 12, PriceColor, 38);
            Hit(Screen.X - 21, Screen.Y - 12, 42, 24, A::Build, I);
            continue;
        }
        // A compact, centred badge keeps both the art and the cost inside their hex.
        const float Scale = FMath::Clamp(Table.ScaleAt(Table.Centers[I]) / H.Ratio, .55f, 1.16f);
        const float Width = (Marker.Type == 1 ? 80.f : 68.f) * Scale, Height = 34 * Scale;
        const float Left = Screen.X - Width * .5, Top = Screen.Y - Height * .5;
        Frame(Left, Top, Width, Height, Marker.Highlighted ? RGB(0x49361a) : Deep,
              Marker.Highlighted ? Gold : RGB(0xa58a59), 7);
        Art(FString(TEXT("textures/temp/markers/marker_")) + Markers[Marker.Type], Left + 2, Top + 2,
            Height - 4, Height - 4);
        Text(Cost, Screen.X + Height * .44, Screen.Y, FMath::Max(12.f, 16 * Scale), PriceColor, Width - Height - 2);
        const float Tap = FMath::Max(Height, Mobile ? 44.f : 32.f);
        Hit(Left, Screen.Y - Tap / 2, Width, Tap, A::Build, I);
    }
    const int32 NowMs = G.Tick * BattleTime::Ms + FMath::RoundToInt(H.Accumulator * 1000);
    TSet<int32> Seen;
    // Draw criticals last. A later normal hit in the same hex must not hide a critical.
    for (const auto& E : G.Impacts)
        if (E.Critical && NowMs >= E.ContactMs())
            Seen.Add(E.To);
    int32 Normals = 0;
    for (int32 I = G.Impacts.Num() - 1; I >= 0 && Normals < (Mobile ? 5 : 12); --I)
    {
        auto& E = G.Impacts[I];
        if (E.Amount <= 0 || NowMs < E.ContactMs() || Seen.Contains(E.To))
            continue;
        const auto* Anchor = AboveBuffs.Find(E.Target);
        const auto Pt = Anchor ? *Anchor : Project(Table.ImpactPoint(E)) - FVector2D(0, 26);
        if (!Visible(Pt))
            continue;
        Seen.Add(E.To);
        ++Normals;
        const L Ink = E.MageHit == EMageHit::BatSwarm ? RGB(0xff526b) :
                      E.MageHit == EMageHit::Infection ? RGB(0xe1a2ff) : E.Terrain == 101 ? RGB(0xacff57) :
                      E.Terrain == 103 || E.MageHit != EMageHit::None ? RGB(0xff9944) : Paper;
        FloatingNumber(Pt, FString::Printf(TEXT("-%d"), FMath::Max(1, FMath::RoundToInt(E.Amount))),
                       (NowMs - E.ContactMs()) * .001f, Ink, false);
    }
    for (const auto& E : G.Impacts)
    {
        if (!E.Critical || NowMs < E.ContactMs())
            continue;
        auto Pt = Project(Table.ImpactPoint(E));
        Pt += FVector2D((E.Lane % 2 ? -1 : 1) * ((E.Lane + 1) / 2) * 26, -8 * E.Lane);
        if (Visible(Pt))
            FloatingNumber(Pt, FString::Printf(TEXT("-%d"), FMath::Max(1, FMath::RoundToInt(E.Amount))),
                           (NowMs - E.ContactMs()) * .001f, Gold, true);
    }

    if (H.Watching() || H.Deploying() || G.Tick < 0 || G.Winner != -2 || !G.Tiles.IsValidIndex(H.Selected))
        return;
    const auto& T = G.Tiles[H.Selected];
    if (T.Side != H.MySide())
        return;
    struct FChoice
    {
        int32 Branch, Price;
        FString Name;
    };
    TArray<FChoice, TInlineAllocator<2>> Choices;
    const auto Camp = G.CampUpgrade(T);
    if (Camp.Price > 0)
        Choices.Add({0, Camp.Price, {}});
    if (T.Site == ESite::Mine && T.Level == 1)
        Choices.Add({0, G.Mines[1]->GetIntegerField(TEXT("price")), {}});
    if (T.Site == ESite::Tower)
        for (int32 I : {0, 1, 2})
        {
            int32 Id = G.NextTower(T.Tower, I);
            if (Id >= 0)
                Choices.Add({I, G.Towers[Id]->GetIntegerField(TEXT("price")), G.Towers[Id]->GetStringField(TEXT("name"))});
        }
    if (Choices.IsEmpty())
        return;

    const auto Anchor = Project(Table.Centers[H.Selected]);
    if (!Visible(Anchor))
        return;
    const float Width = Choices.Num() > 1 ? 326.f : 224.f;
    const float Height = 90.f;
    const float Limit = Mobile ? 955.f : Bounds.Max.X - 8;
    const float Left = FMath::Clamp(float(Anchor.X) - Width / 2, 8.f, Limit - Width);
    const bool Above = Anchor.Y >= 112 + Height + 90;
    const float Top = Above ? Anchor.Y - Height - 90 : Anchor.Y + 53;
    const float Tip = FMath::Clamp(float(Anchor.X), Left + 14, Left + Width - 14);
    for (int32 I = 0; I < 10; ++I)
        Box(Tip - 10 + I, Above ? Top + Height + I : Top - I - 1, 20 - 2 * I, 1, Gold);
    Frame(Left, Top, Width, Height, Panel, Gold);
    Hit(Left, Top, Width, Height, A::None);
    Text(FString::Printf(TEXT("升级%s？"), *SiteName(G, T, H.MySide())), Left + Width / 2 - 18, Top + 21, 17, Gold, Width - 62);
    Button(TEXT("取消"), Left + Width - 55, Top + 5, 49, 32, A::Close, 0, false, 14);
    const float Step = (Width - 14) / Choices.Num();
    for (int32 I = 0; I < Choices.Num(); ++I)
    {
        const auto& Item = Choices[I];
        const float X = Left + 9 + Step * I;
        if (Camp.LockedReason)
        {
            Frame(X, Top + 41, Step - 4, 41, Deep);
            Text(Camp.LockedReason, X + (Step - 4) / 2, Top + 61.5f, 16, Dim);
            continue;
        }
        const FString Name = Choices.Num() > 1 ? Item.Name : FString(TEXT("确认升级"));
        const bool Affordable = G.Gold[H.MySide()] >= Item.Price;
        Button(TEXT(""), X, Top + 41, Step - 4, 41, A::Improve, Item.Branch, false, 16, Affordable);
        ColoredLine({{Name, Affordable ? Deep : Paper},
                     {FString::Printf(TEXT("%d 金"), Item.Price), Affordable ? Deep : RGB(0xff5252)}},
                    X + (Step - 4) / 2, Top + 61.5f, 16, Step - 13);
    }
}

void FPaint::SoldierInfo(float X, float Y, float Width, float Height)
{
    const auto* U = InspectedSoldier;
    const int32 Side = U ? U->Side : H.MySide();
    const auto Form = U ? U->Form : H.InspectForm;
    const auto& Card = G.Cards[U ? U->Card : H.Inspect];
    const int32 RosterSide = U ? U->RosterSide() : Side;
    const int32 Stars = Card.BattleStars(RosterSide, Form);
    const auto& C = Card.Spec(Card.UsesPromotion() ? Card.BattleForm(Side, Form) : Form);
    const L Team = Side ? Red : Blue;
    if (U)
        Button(TEXT("定位士兵"), X + Width - 156, Y + 5, 85, 30, A::LocateSoldier, U->Serial, false, 14);
    if (H.InspectingCard())
    {
        const int32 Camp = G.Tiles.IndexOfByPredicate([this](const FTile& T)
            { return T.Side == H.MySide() && T.Site == ESite::Camp && T.Card == H.Inspect; });
        if (Camp != INDEX_NONE)
            Button(TEXT("前往兵营"), X + Width - (U ? 247 : 156), Y + 5, 85, 30, A::Follow, Camp, false, 14);
    }
    Unit(Card, X + 10, Y + 42, 68, 66, EUnitView::Animated, Side, Form);
    const float Center = X + (Width + 70) * .5f;
    Text(Card.BattleName(Side, Form) + TEXT("   ") + Card.Race + TEXT(" ") + Card.Job,
         Center, Y + 55, 17, Grade[Card.Rank], Width - 90);
    if (U)
    {
        Text(FString::Printf(TEXT("生命  %d / %d"), FMath::CeilToInt(U->HP), FMath::CeilToInt(C.MaxHP(Stars))), Center, Y + 81, 16, Paper);
        Box(Center - 104, Y + 96, 208, 6, Deep, 3);
        Box(Center - 104, Y + 96, 208 * FMath::Clamp(U->HP / C.MaxHP(Stars), 0.f, 1.f), 6, Team, 3);
    }
    else
    {
        Text(FString::Printf(TEXT("生命  %g"), C.MaxHP(Stars)), Center, Y + 79, 16, Paper);
        Text(FString::Printf(TEXT("出兵 %.1f 秒    单营上限 %d"), C.Spawn, Card.Cap), Center, Y + 100, 14, Dim);
    }

    const float Rate = U ? G.AttackRate(*U) : 1.f;
    const bool Charged = U && C.Charged(U->ChargeTicks);
    const float Move = U ? G.MoveRate(*U) : C.MoveScale(Stars);
    const float Col = (Width - 16) / 3;
    const float Step = Mobile ? 22 : 24;
    auto StatCell = [&](int32 Index, const FString& Label, L Ink = Paper)
    {
        Text(Label, X + 8 + (Index % 3 + .5f) * Col, Y + 124 + (Index / 3) * Step, 14, Ink, Col - 4);
    };
    const float Aura = U ? G.ArcaneAura(*U) : 0.f;
    const float AttackMul = U ? U->AttackMul(G.Tick) : 1.f;
    StatCell(0, FString::Printf(TEXT("攻击 %g"), C.AttackPower(Stars, Charged) * (1 + Aura) * AttackMul),
             AttackMul < 1 ? Red : Charged || Aura > 0 ? Green : Paper);
    const bool Stone = U && U->Petrified(G.Tick);
    StatCell(1, FString::Printf(TEXT("防御 %g"), C.Armor(Stars) + (Stone ? C.Gargoyle.Armor : 0.f)));
    StatCell(2, FString::Printf(TEXT("知识 %d"), C.Knowledge));
    StatCell(3, FString::Printf(TEXT("攻速 %.2f/s"), Rate / C.Interval), Rate > 1 ? Green : Paper);
    StatCell(4, FString::Printf(TEXT("移速 %.2f"), C.Speed * Move), Move < 1 ? Red : Move > 1 ? Green : Paper);
    StatCell(5, FString::Printf(TEXT("暴击 %g%%"), C.Crit * 100));
    StatCell(6, FString::Printf(TEXT("射程 %g 格"), C.AttackRange(Stars) + 1));
    StatCell(7, Stone ? TEXT("石像 · 地面") : C.Flying ? TEXT("飞行") : TEXT("地面"));
    if (Charged)
        StatCell(8, Card.Traits[Form == EUnitForm::Advanced ? 1 : 0].Name, Gold);
    else if (U && C.Bomber.Enabled())
        StatCell(8, U->Bomber.BlastAt != INDEX_NONE ? TEXT("自爆中") :
                    C.Bomber.Charging(Stars, U->Bomber.RunTicks)
                    ? TEXT("无畏冲锋") : TEXT("接敌自爆"), Gold);
    else if (U)
        StatCell(8, U->Cooldown > .0001f ? FString::Printf(TEXT("普攻 %.1f 秒"), FMath::Max(BattleTime::Seconds, U->Cooldown / Rate))
                                        : FString(TEXT("普攻就绪")), U->Cooldown > .0001f ? Gold : Green);
    else
        StatCell(8, TEXT("在场 0"), Dim);

    float Top = Y + 124 + 2 * Step + 16;
    Box(X + 9, Top, Width - 18, 1, Edge);
    const auto Lines = U ? SoldierStatus(*U) : FStatusLines{};
    auto DrawStatus = [&](float At)
    {
        if (!Lines.IsEmpty())
            Text(TEXT("状态"), X + 34, At + 15, 14, Dim);
        for (const auto& Line : Lines)
        {
            Text(Line.Name, X + 148, At + 15, 14, Line.Color, 165);
            Text(Line.Left, X + Width - 58, At + 15, 14, Line.Color, 95);
            At += 26;
        }
    };
    // Infection, disease and terrain can coexist. Keep two skill rows accessible on the compact panel.
    const float StatusHeight = U ? Lines.Num() * 26.f : 6.f;
    const bool ScrollStatus = Top + StatusHeight + 48 > Y + Height - 6;
    if (!ScrollStatus)
    {
        DrawStatus(Top);
        Top += StatusHeight;
    }

    TArray<int32, TInlineAllocator<6>> Keys;
    auto Add = [&](int32 Key)
    {
        if (!AbilityForTip(Card, Key).Detail.IsEmpty())
            Keys.Add(Key);
    };
    Add(TraitTip);
    for (int32 I = 0; I < Card.StarSkills.Num(); ++I)
        Add(SkillTip + I);
    Add(TraitTip + 1);
    if (Keys.IsEmpty())
        return;

    const float View = Y + Height - Top - 6;
    const float RowH = FMath::Clamp(FMath::FloorToFloat(View / Keys.Num()), 24.f, Mobile ? 25.f : 28.f);
    const float Header = ScrollStatus ? StatusHeight : 0.f;
    BeginList(H.UnitDetails, X + 7, Top, Width - 15, View, RowH, Header + Keys.Num() * RowH);
    if (ScrollStatus)
        DrawStatus(Top - H.UnitDetails.Offset);
    for (int32 I = 0; I < Keys.Num(); ++I)
    {
        const float RowY = Top + Header + I * RowH - H.UnitDetails.Offset;
        if (RowY + RowH <= Top || RowY >= Top + View)
            continue;
        const int32 Key = Keys[I];
        const auto& Ability = AbilityForTip(Card, Key);
        const bool Unlocked = AbilityUnlocked(Card, Key, RosterSide, Form);
        const float Middle = RowY + RowH * .5f;
        const FString Slot = Key >= SkillTip ? FString::Printf(TEXT("%d 星"), Key - SkillTip + 1)
                                             : FString(Key == TraitTip ? TEXT("特性") : TEXT("进阶特性"));
        Box(X + 9, RowY + 1, Width - 18, RowH - 2, H.Tip == Key ? Raised : Deep, 4);
        Text(Slot, X + 48, Middle, 14, Unlocked ? Gold : Dim, 70);
        Text(Ability.Name, X + 149, Middle, 14, Unlocked ? Paper : Dim, 128);
        const int32 SlotIndex = Key >= SkillTip ? Key - SkillTip + 1 : Key - TraitTip + 5;
        const int32 Left = !U || !Unlocked ? 0
            : SlotIndex == 5 && C.Gargoyle.Duration ? FMath::Max(0, U->StoneReady - G.Tick)
            : SlotIndex == C.Vampire.Slot ? FMath::Max(0, U->SwarmReady - G.Tick)
            : SlotIndex == 6 && C.Vampire.Revive > 0 ? FMath::Max(0, U->ReviveReady - G.Tick)
            : SlotIndex == C.Ghost.SealSlot ? FMath::Max(0, U->SealReady - FMath::Max(0, G.Tick))
            : C.Angel.Enabled() ? FMath::Max(0, U->Angel.ReadyAt[SlotIndex] - FMath::Max(0, G.Tick))
            : Card.Fireball.Enabled() && SlotIndex == FMageRules::Meteor ? FMath::Max(0, U->Mage.MeteorReady - G.Tick)
            : C.Fireball.Enabled() && SlotIndex == C.Mage.TeleportSlot ? FMath::Max(0, U->Mage.TeleportReady - G.Tick)
            : Card.Fireball.Enabled() && SlotIndex == FFireballRules::Slot ? FMath::Max(0, U->Fireball.ReadyAt - FMath::Max(0, G.Tick))
            : SlotIndex == Card.Blizzard.Slot
            ? FMath::Max(0, U->BlizzardReady - FMath::Max(0, G.Tick)) : U->Monk.Remaining(SlotIndex, G.Tick);
        const FString Timing = Key == TraitTip + 1 && !Unlocked ? FString(TEXT("突破后解锁"))
            : C.Angel.Enabled() && Key == TraitTip && Stars >= 4 ? FString(TEXT("已升级"))
            : Left > 0 ? FString::Printf(TEXT("剩 %.1f 秒"), Left * BattleTime::Seconds)
            : Ability.BaseCooldown > 0 ? FString::Printf(TEXT("基础冷却 %g 秒"), Ability.BaseCooldown)
            : !Unlocked ? FString(TEXT("未解锁")) : FString();
        Text(Timing, X + Width - 69, Middle, 13, Unlocked ? Blue : Dim, 110);
        Hit(X + 9, RowY, Width - 18, RowH, A::Tip, Key);
    }
    EndList();
}

FPaint::FStatusLines FPaint::SoldierStatus(const FSoldier& U)
{
    // A unit can carry both terrain effects into the next tile.

    const bool Frozen = U.Frost.Frozen(G.Tick);
    FStatusLines Lines;
    auto Status = [&](FString Name, FString Left, L Color)
    {
        Lines.Add({MoveTemp(Name), MoveTemp(Left), Color});
    };
    const int32 Marks = U.Mage.Marks(G.Tick);
    const float Aura = G.ArcaneAura(U);
    if (U.Petrified(G.Tick))
    {
        const auto& Rules = G.Cards[U.Card].Spec(U.Form).Gargoyle;
        Status(FString::Printf(TEXT("石像 · 防御 +%g · 每秒恢复 %g%%"), Rules.Armor, Rules.HealPercent),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.StoneUntil - G.Tick) * BattleTime::Seconds), Green);
    }
    if (Marks)
        Status(FString::Printf(TEXT("魔法印记 × %d"), Marks),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Mage.Until - G.Tick) * BattleTime::Seconds), Gold);
    if (Aura > 0)
        Status(TEXT("奥术光环"), FString::Printf(TEXT("攻击 +%g%%"), Aura * 100), Blue);
    if (U.Invincible(G.Tick))
        Status(G.Buffs[116].Name, FString::Printf(TEXT("剩 %.1f 秒"), (U.ShieldUntil - G.Tick) * BattleTime::Seconds), Gold);
    if (U.Angel.Sword(G.Tick))
        Status(G.Buffs[115].Name, FString::Printf(TEXT("剩 %.1f 秒"), (U.Angel.SwordUntil - G.Tick) * BattleTime::Seconds), Gold);
    if (U.Ward.Active(G.Tick))
        Status(FString::Printf(TEXT("护盾 %g / %g"), U.Ward.Amount, U.Ward.Maximum),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Ward.Until - G.Tick) * BattleTime::Seconds), Gold);
    for (int32 Index : {0, 2})
    {
        const int32 Until = Index ? G.SlowEnd(U.Side) : G.HasteEnd(U.Side);
        if (G.Tick >= 0 && Until > G.Tick)
            Status(G.Skills[Index]->GetStringField(TEXT("name")),
                   FString::Printf(TEXT("剩 %.1f 秒"), (Until - G.Tick) * BattleTime::Seconds), Index ? Red : Green);
    }
    if (Frozen)
        Status(TEXT("冰冻 · 无法行动"), FString::Printf(TEXT("剩 %.1f 秒"), (U.Frost.Until - G.Tick) * BattleTime::Seconds), Blue);
    else if (U.Frost.OnIce())
        Status(TEXT("冰缓 · 减速"), FString::Printf(TEXT("%.1f 秒后冰冻"),
               (U.Frost.NextFreeze - FMath::Max(0, G.Tick)) * BattleTime::Seconds), Blue);
    auto DotStatus = [&](const FTerrainDot& Dot, int32 Id)
    {
        if (!Dot.Active(G.Tick))
            return;
        const auto& Rule = G.Terrain[Id];
        const auto& Buff = G.Buffs[Rule->GetIntegerField(TEXT("buffId"))];
        const auto Name = Buff.Name + (Id == 101 && !U.Frost.OnIce() ? TEXT(" · 减速") : TEXT(""));
        Status(Name, Dot.Occupying() ? FString(TEXT("持续中")) :
               FString::Printf(TEXT("剩 %.1f 秒"), (Dot.Until - G.Tick) * BattleTime::Seconds), Red);
    };
    if (!U.SpellBurns.IsEmpty() && !U.Burn.Active(G.Tick))
    {
        int32 UntilBurn = 0;
        for (const auto& Dot : U.SpellBurns)
            UntilBurn = FMath::Max(UntilBurn, Dot.Until);
        Status(G.Buffs[101].Name, FString::Printf(TEXT("剩 %.1f 秒"), (UntilBurn - G.Tick) * BattleTime::Seconds), Red);
    }
    DotStatus(U.Burn, 103);
    DotStatus(U.Poison, 101);
    if (U.Infection.Active(G.Tick))
    {
        const auto& Source = U.Infection.Owner;
        const float Damage = G.Cards[Source.Card].Spec(Source.Form).Zombie.Damage(G.MaxHP(U));
        Status(FString::Printf(TEXT("%s · -%g/秒"), *G.Buffs[105].Name, Damage),
               U.Infection.AuraAt == G.Tick ? FString(TEXT("持续中")) :
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Infection.Until - G.Tick) * BattleTime::Seconds), Red);
    }
    if (const float DrainAura = G.BloodAura(U); DrainAura > 0)
        Status(TEXT("吸血光环"), FString::Printf(TEXT("吸血 %.0f%%"), DrainAura * 100), Blue);
    if (U.Bats.Active(G.Tick))
        Status(FString::Printf(TEXT("%s · -%g/秒"), *G.Buffs[119].Name, U.Bats.Damage),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Bats.Until - G.Tick) * BattleTime::Seconds), Red);
    if (U.Sealed(G.Tick))
        Status(G.Buffs[118].Name + TEXT(" · 禁用主动技能"),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.SealUntil - G.Tick) * BattleTime::Seconds), Red);
    if (U.PossessedAt >= 0)
        Status(TEXT("附身"), TEXT("已转阵营"), Blue);
    if (U.Diseased(G.Tick))
        Status(FString::Printf(TEXT("%s · 攻击 -%g%%"), *G.Buffs[107].Name, (1 - U.DiseaseMul) * 100),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.DiseaseUntil - G.Tick) * BattleTime::Seconds), Red);
    const auto& Card = G.Cards[U.Card];
    const auto& Zombie = Card.Spec(U.Form).Zombie;
    const float Regen = Zombie.Regeneration(Card.BattleStars(U.RosterSide(), U.Form), G.MaxHP(U));
    if (Regen > 0)
        Status(Card.StarSkills[Zombie.RegenSlot - 1].Name, FString::Printf(TEXT("+%g/秒"), Regen), Green);
    const TCHAR* Actions[] = {TEXT("默认行动"), TEXT("攻击"), TEXT("行进"), TEXT("施法"), TEXT("等待"), TEXT("禁用技能")};
    const FString Rule = U.AI.LastRule ? FString::Printf(TEXT("AI 规则 %d"), U.AI.LastRule) : FString(TEXT("AI"));
    const FString Action = FString(Actions[int32(U.AI.Last)]) + (U.AI.Locked >= 0 ? TEXT(" · 锁定") : TEXT(""));
    Status(Rule, Action, Blue);

    return Lines;
}

void FPaint::Inspector(float X, float Y, float Width, float Bottom)
{
    const float Height = SelectedHeight();
    if (H.ReportOpen)
    {
        const float Top = Height > 0 ? Y + Height + 9 : Y;
        Report(X, Top, Width, Bottom - Top);
    }
    if (Height == 0)
        return;
    Frame(X, Y, Width, Height, Panel, RGB(0xb39246));
    Hit(X, Y, Width, Height, A::None);
    const TCHAR* Title = InspectedSoldier ? TEXT("士兵详情") : H.InspectingCard() ? TEXT("兵种详情") : TEXT("选中详情");
    Text(Title, X + 52, Y + 19, 16, Gold);
    Button(TEXT("关闭"), X + Width - 65, Y + 5, 58, 30, A::Close, 0, false, 14);
    Box(X + 10, Y + 37, Width - 20, 1, Edge);
    if (InspectedSoldier || H.InspectingCard())
    {
        SoldierInfo(X, Y, Width, Height);
        return;
    }
    const float CX = X + Width * .5f;
    auto& T = G.Tiles[H.Selected];
    FString Owner = T.Side < 0 ? TEXT("中立") : T.Side != H.MySide() ? TEXT("敌方") : TEXT("我方");
    Text(FString::Printf(TEXT("%s     ·     %s  (%d, %d)"), *SiteName(G, T, H.MySide()), *Owner, H.Selected % G.Cols,
                         H.Selected / G.Cols),
         CX, Y + 57, 19,
         T.Side < 0 ? Gold
         : T.Side   ? Red
                    : Blue,
         Width - 20);
    float By = Y + Height - 52, Inner = Width - 20;
    if (T.Site != ESite::Empty)
    {
        Text(FString::Printf(TEXT("Lv.%d     生命  %.0f / %.0f"), T.Level, T.HP, T.MaxHP), CX, Y + 86, 16, Paper);
        FString Info;
        TArray<FTextPart, TInlineAllocator<4>> CampInfo;
        float Progress = -1;
        if (T.Side == H.MySide() && T.Income > 0)
        {
            Progress = IncomeProgress(T);
            Info = FString::Printf(TEXT("产金 +%d 金币    %.1f / 1.0 秒"), T.Income, T.Timer * BattleTime::Seconds);
        }
        else if (T.Income)
            Info = FString::Printf(TEXT("每秒产出   +%d 金币"), T.Income);
        if (T.Site == ESite::Camp)
        {
            auto& C = G.Cards[T.Card];
            const int32 Num = CampCounts[H.Selected];
            const auto& Spec = C.Spec(T.CampForm());
            Progress = Spec.Spawn > 0 ? FMath::Clamp(float(T.Timer / Spec.Spawn), 0.f, 1.f) : 1.f;
            const bool Full = Num >= C.Cap;
            const FString Prefix = FString::Printf(TEXT("驻军 %d / %d    出兵"), Num, C.Cap);
            if (Progress >= 1)
                CampInfo.Add({Prefix + TEXT("就绪 ·"), Dim});
            else
            {
                CampInfo.Add({Prefix, Dim});
                CampInfo.Add({FString::Printf(TEXT("%.1f"), T.Timer), Gold});
                CampInfo.Add({FString::Printf(TEXT("/ %.1f 秒"), Spec.Spawn), Dim});
            }
            if (Full)
                CampInfo.Add({TEXT("已满员"), Gold});
            else if (Progress >= 1)
                CampInfo.Add({TEXT("等待空位"), Dim});
        }
        if (T.Site == ESite::Tower)
        {
            auto R = G.Towers[T.Tower];
            Info = FString::Printf(TEXT("攻击 %d    射程 %.1f 格    %s"), R->GetIntegerField(TEXT("atk")),
                                   R->GetNumberField(TEXT("range")), *R->GetStringField(TEXT("tag")));
        }
        if (!CampInfo.IsEmpty())
            ColoredLine(MoveTemp(CampInfo), CX, Y + 104, 15, Inner);
        else
            Text(Info, CX, Y + (Progress >= 0 ? 104 : 111), 15, Dim, Inner);
        if (Progress >= 0)
        {
            Box(X + 11, By - 8, Inner - 2, 6, Deep, 3);
            if (Progress > 0)
                Box(X + 11, By - 8, (Inner - 2) * Progress, 6, T.Income ? Gold : Blue, 3);
        }
    }
    else
    {
        FString Desc = T.Terrain ? TerrainInfo(G, T) : FString(TEXT("请选择我方可建造标识"));
        Text(Desc, CX, Y + 95, 16, Dim);
    }
    Button(TEXT("定位地块"), X + 10, By, Inner, 42, A::Follow, H.Selected);
}

FString ReportNumber(double Value)
{
    static constexpr struct
    {
        double Scale;
        const TCHAR* Suffix;
    } Units[] = {{1'000'000'000, TEXT("G")}, {1'000'000, TEXT("M")}, {1'000, TEXT("k")}};

    for (const auto& Unit : Units)
    {
        if (Value > Unit.Scale)
        {
            FString Number = FString::Printf(TEXT("%.1f"), Value / Unit.Scale);
            Number.RemoveFromEnd(TEXT(".0"));
            return Number + Unit.Suffix;
        }
    }
    return FString::Printf(TEXT("%.0f"), Value);
}

void FPaint::Report(float X, float Y, float Width, float Height)
{
    const int32 Side = H.Report ^ H.MySide();
    const auto& Stats = G.Reports[Side];
    Frame(X, Y, Width, Height, RGB(0x1d172f, .95));
    Hit(X, Y, Width, Height, A::None);
    const float Tab = (Width - 26) / 2;
    Button(TEXT("我方输出 / 承伤"), X + 10, Y + 8, Tab, 32, A::Report, 0, !H.Report, 15);
    Button(TEXT("敌方输出 / 承伤"), X + 16 + Tab, Y + 8, Tab, 32, A::Report, 1, H.Report, 15);

    // Include reinforcements outside either deck and retain casualties with recorded results.
    TArray<int32> Roster;
    for (int32 Id = 0; Id < Stats.Num(); ++Id)
        if (LiveCounts[Side][Id] || Stats[Id].Damage || Stats[Id].Taken)
            Roster.Add(Id);
    const float Section = (Height - 50) * .5f;
    const float Header = Mobile ? 21 : 27, Step = Mobile ? 25 : 35;
    const float View = FMath::FloorToFloat((Section - Header + 2) / Step) * Step - 2;
    for (int32 K : {0, 1})
    {
        const float Top = Y + 44 + K * Section + Header;
        auto Value = [&](int32 Id) { return K ? Stats[Id].Taken : Stats[Id].DPS(); };
        auto Order = Roster;
        Order.StableSort([&](int32 U, int32 V) { return Value(U) > Value(V); });
        float Sum = 0;
        for (int32 Id : Order)
            Sum += Value(Id);
        const L Ink = K ? Blue : Gold;
        const float TitleY = Top - Header * .5f - 1;
        Text(K ? TEXT("累计承伤") : TEXT("近 5 秒 DPS / 总伤"), X + 96, TitleY, 15, Ink, 174);
        Text(FString::Printf(TEXT("%s %s%s"), H.Report ? TEXT("敌方") : TEXT("我方"), *ReportNumber(Sum), K ? TEXT("") : TEXT("/s")),
             X + Width - 76, TitleY, 15, Side ? Red : Dim, 132);
        auto& Scroll = H.Ranks[K];
        BeginList(Scroll, X + 6, Top, Width - 13, View, Step, Step * Order.Num() - 2);
        const float Peak = Order.IsEmpty() ? 1.f : FMath::Max(1.f, Value(Order[0]));
        for (int32 I = 0; I < Order.Num(); ++I)
        {
            const float Row = Top + I * Step - Scroll.Offset, Ht = Step - 3;
            if (Row + Ht <= Top || Row >= Top + View)
                continue;
            const int32 Id = Order[I];
            const auto& C = G.Cards[Id];
            const float Amount = Value(Id);
            Box(X + 9, Row, Width - 18, Ht, Deep, 3);
            Box(X + 9, Row, (Width - 18) * Amount / Peak, Ht, K ? RGB(0x20506c) : RGB(0x5b3b23), 3);
            Art(Portrait(C.Portrait(false, Side)), X + 12, Row + 1, Ht - 2, Ht - 2);
            const float MidY = Row + Ht / 2;
            Text(C.BattleName(Side), X + 92, MidY, 16, Paper, 90);
            Text(FString::Printf(TEXT("x%d"), LiveCounts[Side][Id]), X + 162, MidY, 14, Dim, 40);
            const FString Str = K ? ReportNumber(Amount)
                                  : FString::Printf(TEXT("%s/s    %s"), *ReportNumber(Amount), *ReportNumber(Stats[Id].Damage));
            Text(Str, X + Width - 82, MidY, 15, Ink, 140);
            const int32 Slot = H.Report ? INDEX_NONE : G.Deck[H.MySide()].Find(Id);
            if (Slot != INDEX_NONE)
                Hit(X + 9, Row, Width - 18, Ht, A::Slot, Slot);
            else if (const auto* U = G.Army.FindByPredicate([Id, Side](const FSoldier& Unit)
                     { return Unit.Side == Side && Unit.Card == Id && Unit.HP > 0; }))
                Hit(X + 9, Row, Width - 18, Ht, A::LocateSoldier, U->Serial);
            else
            {
                const int32 Cell = G.Tiles.IndexOfByPredicate([Id, Side](const FTile& T)
                    { return T.Side == Side && T.Site == ESite::Camp && T.Card == Id; });
                if (Cell != INDEX_NONE)
                    Hit(X + 9, Row, Width - 18, Ht, A::Follow, Cell);
            }
        }
        if (Order.IsEmpty())
            Text(TEXT("等待出兵"), X + Width * .5, Top + View * .5, 16, Dim);
        EndList();
    }
}
void FPaint::MiniMap()
{
    Frame(1569, 67, 342, 178);
    Text(TEXT("战术小地图"), 1630, 86, 16, Gold);
    Text(TEXT("点击或拖动定位"), 1833, 86, 14, Dim);
    const float X = 1582, Y = 106, Width = 316, Height = 128;
    Box(X - 2, Y - 2, Width + 4, Height + 4, Deep);
    Hit(X, Y, Width, Height, A::Minimap);
    const FVector2D Span = H.Table->Span();
    auto ToMap = [&](FVector World)
    { return FVector2D(X + Width * (.5 + World.Y / Span.X), Y + Height * (.5 - World.X / Span.Y)); };
    const float Dx = Width * 112 / Span.X, Dy = Height * 98 / Span.Y;
    int32 Base = Z;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
    {
        auto& T = G.Tiles[I];
        auto P = ToMap(H.Table->Centers[I]);
        L C = T.Side == 0        ? RGB(0x346288)
              : T.Side == 1      ? RGB(0x932e49)
              : T.Terrain == 103 ? RGB(0xe95924)
              : T.Terrain == 104 ? RGB(0xadf1ff)
              : T.Terrain == 101 ? RGB(0x6ca047)
                                 : RGB(0x1785db);
        Z = Base;
        Box(P.X - Dx * .47, P.Y - Dy * .46, Dx * .9, Dy * .85, C);
        if (T.Site != ESite::Empty)
        {
            float D = T.Site == ESite::Castle ? 10 : 4;
            Box(P.X - D * .5, P.Y - D * .5, D, D, T.Side ? Red : Blue, D * .5);
        }
    }
    Z = Base + 3;
    // The far edge sees more columns. Clip the actual view trapezoid to the map.
    TArray<FVector2D, TInlineAllocator<10>> Outline, Next;
    for (const FVector2D Corner : {FVector2D(0, 58), FVector2D(1559, 58), FVector2D(1559, 898), FVector2D(0, 898)})
    {
        const auto P = H.Table->GroundAt(H.Origin + Corner * H.Ratio);
        Outline.Add(ToMap(FVector(P.Y, P.X, 0)));
    }
    auto ClipEdge = [&](int32 Axis, double Limit, bool Lower)
    {
        if (!Outline.Num())
            return;
        Next.Reset();
        auto A = Outline.Last();
        for (const auto& Pt : Outline)
        {
            const bool Inside = Lower ? Pt[Axis] >= Limit : Pt[Axis] <= Limit;
            if (Inside != (Lower ? A[Axis] >= Limit : A[Axis] <= Limit))
                Next.Add(FMath::Lerp(A, Pt, (Limit - A[Axis]) / (Pt[Axis] - A[Axis])));
            if (Inside)
                Next.Add(Pt);
            A = Pt;
        }
        Swap(Outline, Next);
    };
    ClipEdge(0, X, true);
    ClipEdge(0, X + Width, false);
    ClipEdge(1, Y, true);
    ClipEdge(1, Y + Height, false);
    if (Outline.Num() >= 3)
    {
        TArray<FVector2f> Line;
        for (const auto& Pt : Outline)
            Line.Emplace(Offset + Pt * S);
        Line.Add(FVector2f(Offset + Outline[0] * S));
        Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Line, ESlateDrawEffect::None, Paper, true, 1.45f * S);
    }
}

void FPaint::TroopList(float Y)
{
    struct FGroup
    {
        int32 Id;
        EUnitForm Form;
        int32 Count;
    };
    TArray<FGroup, TInlineAllocator<32>> Groups;
    auto AddType = [&](int32 Id)
    {
        const int32 Advanced = AdvancedCounts[Id], Base = LiveCounts[H.MySide()][Id] - Advanced;
        if (Base)
            Groups.Add({Id, EUnitForm::Base, Base});
        if (Advanced)
            Groups.Add({Id, EUnitForm::Advanced, Advanced});
    };
    // Preserve deck order as counts change, then include reinforcements in catalog order.
    for (int32 Id : G.Deck[H.MySide()])
        AddType(Id);
    for (int32 Id = 0; Id < G.Cards.Num(); ++Id)
        if (LiveCounts[H.MySide()][Id] && !G.Deck[H.MySide()].Contains(Id))
            AddType(Id);

    const float X = Mobile ? 244 : 352, Top = Y + (Mobile ? 6 : 39);
    const float Width = Mobile ? 792 : 1088, Height = Mobile ? 102 : 130, Step = Width / 8;
    BeginList(H.Troops, X, Top, Width, Height, Step, Step * Groups.Num(), Orient_Horizontal);
    if (Groups.IsEmpty())
        Text(TEXT("等待出兵"), X + Width / 2, Top + Height / 2, Mobile ? 16 : 18, Dim);
    for (int32 I = 0; I < Groups.Num(); ++I)
    {
        const float Left = X + I * Step - H.Troops.Offset, Center = Left + Step / 2;
        if (Left + Step <= X || Left >= X + Width)
            continue;
        const auto& Group = Groups[I];
        const auto& Card = G.Cards[Group.Id];
        const bool Selected = InspectedSoldier && InspectedSoldier->Side == H.MySide() && InspectedSoldier->Card == Group.Id &&
                              Card.BattleForm(H.MySide(), InspectedSoldier->Form) == Group.Form;
        if (I)
            Box(Left, Top + 9, 1, Height - 18, Edge);
        if (Selected)
        {
            Gradient(Left + 2, Top, Step - 4, Height, L::Transparent, RGB(0xffda67, .12f));
            Box(Left + 9, Top + Height - 3, Step - 18, 2, Gold, 1);
        }
        // Rarity belongs to the unit, independently of the selection highlight and star progress.
        const float CrestWidth = Mobile ? 94 : 128;
        Art(FString::Printf(TEXT("card_hd/icons/troop_rank_%d"), Card.Rank),
            Center - CrestWidth * .5f, Top, CrestWidth, Mobile ? 56 : 76);
        // Use the first battlefield frame, ignoring the separate card portrait registration.
        const auto* Motion = Card.Motion(H.MySide(), Group.Form);
        const auto Path = Motion ? Motion->Poses[0][0].Key : BattleIdle(Card.Portrait(false, H.MySide(), Group.Form), 0);
        Art(Path, Left + 6, Top + 2, Step - 12, Mobile ? 53 : 71);
        ColoredLine({{Card.BattleName(H.MySide(), Group.Form), Selected ? Gold : Paper},
                     {FString::Printf(TEXT("×%d"), Group.Count), Blue}},
                    Center, Top + (Mobile ? 66 : 86), Mobile ? 15 : 17, Step - 8);
        const float Row = Top + (Mobile ? 87 : 111);
        StarRow(Card, Group.Form == EUnitForm::Advanced, Center, Row, Mobile ? 13 : 17);
        Hit(Left, Top, Step, Height, A::Troop, Group.Id, int32(Group.Form));
    }
    EndList();
}

void FPaint::BattleDeck()
{
    // HitAt searches back to front. Only the cards below override this dismiss target.
    const auto Min = -H.Origin / H.Ratio;
    Hit(Min.X, Min.Y, H.Screen.X / H.Ratio, H.Screen.Y / H.Ratio, A::BattleDeck);
    const float X = Mobile ? 14 : 342, Width = Mobile ? 938 : 1108;
    const float CardH = Mobile ? 181 : 200, Height = CardH + 66;
    const float Y = (Mobile ? 625 : 830) - Height;
    Frame(X, Y, Width, Height, Panel, Gold, 8);
    const float HintX = X + 14, ButtonX = X + Width - 92, MaxWidth = ButtonX - HintX - 12;
    const FString Hint = G.Data->GetStringField(TEXT("battleDeckHint"));
    const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    const float HintWidth = Measure->Measure(FStringView(Hint), FontFor(20)).X / Pixels;
    Text(Hint, HintX + FMath::Min(HintWidth, MaxWidth) * .5f, Y + 26, 20, Gold, MaxWidth);
    Button(TEXT("收起"), ButtonX, Y + 8, 80, 36, A::BattleDeck);

    const auto& Deck = G.Deck[H.MySide()];
    const float Step = (Width - 20) / Deck.Num();
    for (int32 I = 0; I < Deck.Num(); ++I)
    {
        const float Left = X + 14 + Step * I;
        Card(Deck[I], Left, Y + 52, Step - 8, CardH, H.InspectingCard() && H.Inspect == Deck[I]);
        Hit(Left, Y + 52, Step - 8, CardH, A::Slot, I);
    }
}

void FPaint::DeckBar()
{
    float Y = Mobile ? 633 : 898, Height = B - Y;
    const int32 Count = ArmyCount;
    Hit(0, Y, W, Height, A::None);
    Gradient(0, Y, W, Height, RGB(0x291f40), Deep);
    Box(0, Y, W, 2, Edge);
    int32 Coins = 0, Mines = 0, Structures = 0;
    for (auto& T : G.Tiles)
        if (T.Side == H.MySide() && T.Site != ESite::Empty)
        {
            Coins += T.Income;
            Mines += T.Site == ESite::Mine;
            ++Structures;
        }
    float X = Mobile ? 30 : 14;
    Frame(X, Y + 10, Mobile ? 207 : 318, Height - 14, Panel);
    Art(TEXT("card_hd/icons/coin"), X + 11, Y + 23, 31, 31);
    Text(FString::FromInt(G.Gold[H.MySide()]), X + 84, Y + 38, Mobile ? 27 : 32, Gold, 80);
    Text(FString::Printf(TEXT("+%d/s"), Coins), X + (Mobile ? 173 : 266), Y + 38, 18, Green, 55);
    if (Mobile)
    {
        Text(FString::Printf(TEXT("建筑 %d  击杀 %d"), Structures, G.Kills[H.MySide()]), X + 61, Y + 87, 14, Dim, 110);
        Button(TEXT("回主城"), X + 121, Y + 68, 79, 36, A::Center, 0, false, 15);
        Frame(236, 9, 177, 35, RGB(0x121122, .84));
        Text(FString::Printf(TEXT("在场 %d     金矿 ×%d"), Count, Mines), 324, 26, 16, Blue, 164);
    }
    else
    {
        Text(FString::Printf(TEXT("金矿 ×%d"), Mines), X + 180, Y + 38, 17, Dim);
        Button(TEXT("兵营建造概率    ·    查看详情"), X + 11, Y + 62, 296, 33, A::Odds, 0, H.BattlePopup == A::Odds, 15);
        for (int32 I = 2; I <= 4; ++I)
        {
            float Top = Y + 111 + (I - 2) * 24;
            Text(FString::Printf(TEXT("%d 金"), G.Prices[I]), X + 39, Top, 15, Gold);
            float Lft = X + 79;
            const auto Odds = G.BuildOdds(H.MySide(), I);
            for (int32 J = 0; J < 4; ++J)
            {
                float Size = Odds.Percent(J) * 2.16;
                Box(Lft, Top - 4, Size, 9, Grade[J + 1], 1);
                Lft += Size;
            }
        }
        Frame(342, Y + 10, 1108, Height - 14);
        Text(TEXT("当前兵力"), 406, Y + 27, 17, Gold);
        Button(TEXT("我的卡组"), 460, Y + 14, 84, 25, A::BattleDeck, 0, H.BattlePopup == A::BattleDeck, 14);
        Frame(1460, Y + 10, 446, Height - 14);
        Text(TEXT("指挥官主动技能"), 1540, Y + 27, 16, Gold);
    }
    TroopList(Y);
    const TCHAR* Keys[] = {TEXT("Q"), TEXT("W"), TEXT("E")};
    const TCHAR* Names[] = {TEXT("号角"), TEXT("圣光"), TEXT("霜咒")};
    const TCHAR* Notes[] = {TEXT("全军加速 8 秒"), TEXT("恢复 35% 生命"), TEXT("范围伤害并减速 5 秒")};
    const L Colors[] = {Grade[2], Green, Grade[3]};
    for (int32 I = 0; I < 3; ++I)
    {
        float Left = Mobile ? 1043 + I * 94 : 1472, Top = Y + (Mobile ? 11 : 40 + 46 * I), Width = Mobile ? 83 : 422,
              Ht = Mobile ? 97 : 41;
        float Cool = FMath::Max(0, (H.MySide() ? G.RedReady : G.Ready)[I] - FMath::Max(0, G.Tick)) * BattleTime::Seconds;
        bool Ready = Cool <= 0 && (H.MySide() ? G.RedUses : G.Uses)[I] > 0;
        auto& Skill = G.Skills[I];
        Frame(Left, Top, Width, Ht, Ready ? FMath::Lerp(Deep, Colors[I], .08f) : Deep, Ready ? Colors[I] : Edge, 7);
        Art(TEXT("textures/hud/") + Skill->GetStringField(TEXT("icon")), Left + (Mobile ? 18 : 8),
            Top + (Mobile ? 8 : 4), Mobile ? 47 : 33, Mobile ? 47 : 33, true, Ready ? L::White : Dim * .52);
        if (Mobile)
            Text(Names[I], Left + 41, Top + 66, 15, Ready ? Paper : Dim);
        else
        {
            Text(Skill->GetStringField(TEXT("name")), Left + 90, Top + 20, 17, Paper);
            Text(Notes[I], Left + 225, Top + 20, 15, Dim);
            Text(Keys[I], Left + 402, Top + 20, 16, Gold);
        }
        if (Cool > 0)
            Text(FString::Printf(TEXT("%.1fs"), Cool), Left + (Mobile ? 41 : 352), Top + (Mobile ? 34 : 20), 18, Paper,
                 65, true);
        if (!Cool || Mobile)
            for (int32 J = 0; J < Skill->GetIntegerField(TEXT("uses")); ++J)
                Box(Left + (Mobile ? 30 : 343) + J * 10, Top + (Mobile ? 80 : 17), 7, 7, J < (H.MySide() ? G.RedUses : G.Uses)[I] ? Gold : Edge,
                    2);
        Hit(Left, Top, Width, Ht, H.Watching() ? A::None : A::Cast, I);
    }
    if (H.BattlePopup == A::Odds)
    {
        float Top = Y - 208;
        Frame(17, Top, 510, 198, Panel, Gold);
        Hit(17, Top, 510, 198, A::None);
        Text(TEXT("建造费用与各品阶概率"), 143, Top + 26, 18, Gold);
        Button(TEXT("收起"), 438, Top + 7, 80, 35, A::Odds);
        for (int32 J = 0; J < 5; ++J)
            Text(J == 4 ? TEXT("落空") : RankName[J + 1], 158 + J * 81, Top + 63, 16, J == 4 ? Dim : Grade[J + 1]);
        for (int32 I = 2; I <= 5; ++I)
        {
            float Row = Top + 93 + (I - 2) * 28;
            Text(FString::Printf(TEXT("%d 金"), G.Prices[I]), 70, Row, 16, Paper);
            const auto Odds = G.BuildOdds(H.MySide(), I);
            for (int32 J = 0; J < 5; ++J)
            {
                const float P = Odds.Percent(J);
                Text(P == FMath::FloorToFloat(P) ? FString::Printf(TEXT("%.0f%%"), P) : FString::Printf(TEXT("%.1f%%"), P),
                     158 + J * 81, Row, 15, Paper);
            }
        }
    }
}

FString MatchClock(int32 Tick)
{
    const int32 Seconds = (BattleTime::Limit + BattleTime::Hz - 1 - FMath::Max(0, Tick)) / BattleTime::Hz;
    return FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60);
}

void FPaint::GMDeploy()
{
    const bool Building = H.GMTab == A::GMBuildings;
    const EUnitForm Form = H.GMTab == A::GMAdvanced ? EUnitForm::Advanced : EUnitForm::Base;
    const float Board = H.GMBoardWidth(), X = Board + 12, Width = W - X - 12, Half = (Width - 8) / 2;
    const L Team = H.GMSide ? Red : Blue;
    FString Pick;
    if (H.GMTool == A::GMCard)
        Pick = G.Cards[H.GMIndex].BattleName(H.GMSide, Form) + (Building ? TEXT("营") : TEXT(""));
    else if (H.GMTool == A::GMMine)
        Pick = TEXT("金矿");
    else if (H.GMTool == A::GMTower)
        Pick = G.Towers[H.GMIndex]->GetStringField(TEXT("name"));
    else if (H.GMTool == A::GMUpgrade)
        Pick = TEXT("兵营升级");

    Gradient(0, 0, Board, 60, Panel, Deep);
    Box(0, 58, Board, 2, Edge);
    Hit(0, 0, Board, 60, A::None);
    Frame(14, 10, 102, 40, Deep, Gold);
    const FString Status = H.Paused ? TEXT("已暂停")
                           : G.Tick < 0 ? FString::Printf(TEXT("准备 %d"), (-G.Tick + BattleTime::Hz - 1) / BattleTime::Hz)
                                        : MatchClock(G.Tick);
    Text(Status, 65, 30, 18, Gold);
    const bool Upgrade = H.GMTool == A::GMUpgrade;
    const FString Side = H.GMSide ? TEXT("敌方") : TEXT("我方");
    Text(Upgrade ? Pick : Side + TEXT("  ·  ") + (Pick.IsEmpty() ? TEXT("待选择") : Pick),
         236, 30, 20, Upgrade ? Gold : Team, 218);
    Box(352, 15, 1, 30, Edge);
    const FString Hint = Pick.IsEmpty() ? TEXT("从右侧选择，再点地图格子")
                         : Upgrade ? TEXT("点任一方的一级兵营，改产进阶兵")
                         : Building ? TEXT("点普通地格连续建造，免费且不限领地")
                                    : TEXT("点格子连续放兵，落点受阻时自动就近放置");
    Text(Hint, (Board + 250) / 2, 30, Mobile ? 17 : 19, Paper, Board - 485);
    Button(H.Overview ? TEXT("近景") : TEXT("远景"), Board - 102, 9, 88, 42, A::Reset, 0, H.Overview);

    Box(Board, 0, W - Board, B, Deep);
    Box(Board, 0, 2, B, Edge);
    Hit(Board, 0, W - Board, B, A::None);
    Text(TEXT("GM 战场布置"), X + 66, 30, 21, Gold);
    Button(TEXT("返回"), X + Width - 161, 9, 73, 42, A::GMBack);
    Button(TEXT("完成"), X + Width - 80, 9, 80, 42, A::ToggleGM, 0, false, 18, true);
    for (int32 I : {0, 1})
    {
        const float Left = X + I * (Half + 8);
        const L Color = I ? Red : Blue;
        const bool Selected = H.GMSide == I;
        Frame(Left, 62, Half, 43, Selected ? (I ? RGB(0x722338) : RGB(0x195680)) : Panel, Selected ? Color : Edge);
        Text(I ? TEXT("敌方  ·  红") : TEXT("我方  ·  蓝"), Left + Half / 2, 83, 18, Selected ? Paper : Color);
        Hit(Left, 62, Half, 43, A::GMSide, I);
    }
    const float Tab = (Width - 12) / 3;
    Button(TEXT("基础兵"), X, 115, Tab, 43, A::GMBase, 0, H.GMTab == A::GMBase);
    Button(TEXT("进阶兵"), X + Tab + 6, 115, Tab, 43, A::GMAdvanced, 0, H.GMTab == A::GMAdvanced);
    Button(TEXT("建筑"), X + (Tab + 6) * 2, 115, Tab, 43, A::GMBuildings, 0, Building);

    const float Top = 169, ListH = B - Top - 46, Step = Mobile ? 51 : 76;
    const float Extra = Building ? (Mobile ? 122 : 148) : 0;
    BeginList(H.GMList, X, Top, Width, ListH, Step, Extra + ((G.Cards.Num() + 1) / 2) * Step);
    const float Start = Top - H.GMList.Offset;
    if (Building)
    {
        const float Slot = (Width - 15) / 4, Height = Mobile ? 61 : 77;
        auto Structure = [&](int32 Column, A Action, int32 Index, const FString& Label, const FString& Icon)
        {
            const float Left = X + Column * (Slot + 5);
            const bool Active = H.GMTool == Action && H.GMIndex == Index;
            Frame(Left, Start, Slot, Height, Active ? Raised : Panel, Active ? Gold : Edge);
            Art(Icon, Left + 4, Start + 2, Slot - 8, Height - 23);
            Text(Label, Left + Slot / 2, Start + Height - 12, 15, Active ? Gold : Paper, Slot - 4);
            Hit(Left, Start, Slot, Height, Action, Index);
        };
        Structure(0, A::GMMine, 0, TEXT("金矿"), AbbeyAsset(TEXT("mine")));
        int32 Column = 1;
        for (int32 I = 0; I < G.Towers.Num(); ++I)
        {
            const auto& Tower = G.Towers[I];
            if (Tower->GetIntegerField(TEXT("level")) == 1)
                Structure(Column++, A::GMTower, I, Tower->GetStringField(TEXT("name")), TowerIcon(Tower));
        }
        Button(TEXT("兵营升一级  ·  双方可用"), X, Start + Height + 6, Width, Extra - Height - 15, A::GMUpgrade,
               0, Upgrade, 17);
    }
    for (int32 I = 0; I < G.Cards.Num(); ++I)
    {
        const auto& C = G.Cards[I];
        const float Left = X + (I % 2) * (Half + 8), Y = Start + Extra + (I / 2) * Step, Height = Step - 6;
        if (Y >= Top + ListH || Y + Height <= Top)
            continue;
        const bool Active = H.GMTool == A::GMCard && H.GMIndex == I;
        const float Icon = Mobile ? 42 : 55;
        Frame(Left, Y, Half, Height, Active ? Raised : Panel, Active ? Gold : Edge);
        Unit(C, Left + 4, Y + (Height - Icon) / 2, Icon, Icon, EUnitView::Still, H.GMSide, Form);
        const FString Name = C.BattleName(H.GMSide, Form) + (Building ? TEXT("营") : TEXT(""));
        Text(Name, Left + (Half + Icon) / 2, Y + Height / 2, Mobile ? 16 : 17, Active ? Gold : Grade[C.Rank],
             Half - Icon - 10);
        Hit(Left, Y, Half, Height, A::GMCard, I);
    }
    EndList();
    Box(X, B - 42, Width, 1, Edge);
    Text(G.GMUsed ? TEXT("本局已使用 GM，不计战绩") : TEXT("放置或升级后，本局不计战绩"),
         X + Width / 2, B - 21, 16, G.GMUsed ? Gold : Dim);
}

void FPaint::GMTools()
{
    if (H.Deploying())
    {
        GMDeploy();
        return;
    }
    const bool Open = H.GMPanel != EZGMPanel::Closed;
    const float Left = H.InBattle ? (Mobile ? 1012 : 512) : (Mobile ? 810 : 1078);
    const float Top = H.InBattle ? (Mobile ? 64 : 10) : (Mobile ? 7 : 12);
    if (Open)
    {
        // The GM overlay owns input even over a comparison, pause or results screen.
        H.Hits.Reset();
        Hit(-W, -B, W * 3, B * 3, A::GMBack);
        Box(-W, -B, W * 3, B * 3, RGB(0x080516, .76));
    }
    Button(TEXT("GM"), Left, Top, 72, H.InBattle ? 38 : 41, A::ToggleGM, 0, true, 19, Open);
    if (!Open)
        return;

    int32 Upgraded = 0, Advanced = 0;
    int64 Shards = 0, Materials = 0;
    for (const auto& C : G.Cards)
    {
        Upgraded += C.Stars > 1;
        Advanced += C.Advanced;
        Shards += C.RefundShards();
        Materials += C.RefundMaterials();
    }
    const bool Confirm = H.GMPanel == EZGMPanel::ConfirmReset;
    const bool CanPlace = H.InBattle && G.Winner == -2 && !Confirm;
    const float CX = W * .5f, X = CX - 270, Height = Confirm ? 356 : CanPlace ? 386 : 252, Y = (B - Height) * .5f;
    Frame(X, Y, 540, Height, Panel, Gold, 12);
    Hit(X, Y, 540, Height, A::None);
    Text(Confirm ? TEXT("确认重置所有兵种星级？") : TEXT("GM 工具"), CX, Y + 35, 24, Gold);
    Box(X + 22, Y + 66, 496, 1, Edge);
    if (!Confirm)
    {
        Button(TEXT("关闭"), X + 448, Y + 15, 72, 40, A::ToggleGM);
        if (CanPlace)
        {
            Button(TEXT("直接放兵"), X + 26, Y + 82, 236, 54, A::GMBase, 0, true, 20);
            Button(TEXT("建造建筑"), CX + 8, Y + 82, 236, 54, A::GMBuildings, 0, true, 20);
            Text(FString::Printf(TEXT("兵种缩放  %d%%"), H.Table->UnitPercent), X + 126, Y + 174, 20, Gold, 196);
            Button(TEXT("-"), X + 238, Y + 150, 76, 48, A::GMUnitScale, -10, false, 26);
            Button(TEXT("+"), X + 324, Y + 150, 76, 48, A::GMUnitScale, 10, false, 26);
            Button(TEXT("还原"), X + 410, Y + 150, 104, 48, A::GMUnitScale, 0, false, 18);
            Box(X + 22, Y + 212, 496, 1, Edge);
        }
        const float StatsY = Y + (CanPlace ? 134 : 0);
        const TCHAR* Labels[] = {TEXT("全部兵种"), TEXT("已升星"), TEXT("已突破")};
        const int32 Counts[] = {G.Cards.Num(), Upgraded, Advanced};
        for (int32 I = 0; I < 3; ++I)
        {
            const float Column = CX + (I - 1) * 164;
            Text(FString::FromInt(Counts[I]), Column, StatsY + 102, 26, I ? Gold : Paper);
            Text(Labels[I], Column, StatsY + 137, 17, Dim);
            if (I)
                Box(Column - 82, StatsY + 89, 1, 55, Edge);
        }
        if (Upgraded || Advanced)
            Button(TEXT("重置所有兵种星级"), X + 26, StatsY + 168, 488, 54, A::GMResetStars, 0, false, 20, !CanPlace);
        else
        {
            Frame(X + 26, StatsY + 171, 488, 56, Deep);
            Text(TEXT("所有兵种均为 1 星"), CX, StatsY + 199, 18, Dim);
        }
        return;
    }

    Text(FString::Printf(TEXT("全部 %d 个兵种回到 1 星，已突破的兵种恢复基础形态。"), G.Cards.Num()),
         CX, Y + 94, 18, Paper, 498);
    Frame(X + 26, Y + 122, 488, 74, Deep);
    Box(CX, Y + 135, 1, 48, Edge);
    Text(TEXT("返还升星碎片"), CX - 122, Y + 144, 16, Dim);
    Text(FString::Printf(TEXT("+%lld"), Shards), CX - 122, Y + 173, 22, Gold, 226);
    Text(TEXT("返还突破材料"), CX + 122, Y + 144, 16, Dim);
    Text(FString::Printf(TEXT("+%lld"), Materials), CX + 122, Y + 173, 22, Gold, 226);
    Text(TEXT("材料返还给对应兵种，保留卡组、地图和战绩。"), CX, Y + 224, 16, Dim, 488);
    // Keep confirmation below the first button so a double tap cannot execute the reset.
    Button(TEXT("取消"), X + 26, Y + 280, 234, 52, A::GMBack, 0, false, 19);
    Button(TEXT("确认重置"), CX + 10, Y + 280, 234, 52, A::GMConfirmReset, 0, false, 19, true);
}

void FPaint::Modal()
{
    const bool Done = G.Winner != -2;
    Box(-W, -B, W * 3, B * 3, RGB(0x070519, .7));
    Hit(0, 0, W, B, A::None);
    float CX = W * .5, Y = B * .5 - 154;
    Frame(CX - 270, Y, 540, 308, Panel, Gold, 12);
    Text(!Done           ? (H.Online() ? TEXT("对战仍在进行") : TEXT("已暂停"))
         : G.Winner < 0  ? TEXT("平局")
         : G.Winner == H.MySide() ? TEXT("胜利")
                         : TEXT("战败"),
         CX, Y + 55, 34, G.Winner == 1 - H.MySide() ? Red : Gold);
    Text(FString::Printf(TEXT("占领 %d 格    ·    击杀 %d    ·    敌方占领 %d 格"), G.Area(H.MySide()), G.Kills[H.MySide()], G.Area(1 - H.MySide())),
         CX, Y + 112, 19, Paper);
    Text(FString::Printf(TEXT("主城生命    %.0f    /    %.0f"), G.Tiles[G.Castle[H.MySide()]].HP, G.Tiles[G.Castle[1 - H.MySide()]].HP), CX,
         Y + 156, 18, Dim);
    if (G.GMUsed)
        Text(TEXT("本局已使用 GM，不计战绩"), CX, Y + 188, 16, Gold);
    Button(TEXT("返回大厅"), CX - 246, Y + 214, 150, 56, A::Home);
    if (!H.Online() && !H.Watching())
        Button(TEXT("重新开战"), Done ? CX + 66 : CX - 75, Y + 214, 150, 56, A::Play, 0, false, 18, Done);
    if (!Done)
        Button(TEXT("继续"), CX + 96, Y + 214, 150, 56, A::Pause, 0, false, 18, true);
}

void FPaint::BuildControls()
{
    if (!H.Table->bTopDown)
    {
        const float X = Mobile ? 14 : DesktopBuildX, Y = Mobile ? 64 : 838;
        Button(H.ChoosingSite ? TEXT("返回战斗") : TEXT("建造"), X, Y, 134, 48,
               A::BuildMode, 0, H.ChoosingSite, 20, !H.ChoosingSite);
        if (H.ChoosingSite && Mobile)
            Text(TEXT("点格建造 · 金矿和兵营可升级"), X + 235, Y + 24, 16, Gold, 190, true);
    }
    if (!G.Tiles.IsValidIndex(H.TowerCell))
        return;
    // Only tower lots need a type. A single click on a type spends its actual Lv1 price.
    const auto Point = (H.Table->ProjectAt(H.Table->Centers[H.TowerCell]) - H.Origin) / H.Ratio;
    const float Width = 358, Height = 76;
    // Try each side of the selected hex, avoiding neighbouring markers, roofs and fixed controls.
    const FVector2D Half(Width / 2, Height / 2);
    const FVector2D Limit(Mobile ? (H.ReportOpen ? 956 : 1326) : 1550, Mobile ? 624 : 827);
    int32 Best = MAX_int32;
    FVector2D Anchor = Point;
    for (const auto& Delta : {FVector2D(Half.X + 80, 0), FVector2D(-Half.X - 80, 0),
                              FVector2D(0, -Half.Y - 58), FVector2D(0, Half.Y + 58)})
    {
        const auto Start = (Point + Delta - Half).ComponentMax({8, 120}).ComponentMin(Limit - Half * 2);
        const FBox2D BoxAround(Start - FVector2D(46, 25), Start + Half * 2 + FVector2D(46, 25));
        int32 Score = BoxAround.IsInside(Point) ? 1000 : 0;
        for (const auto& Marker : H.BuildMarkers)
            Score += BoxAround.IsInside(Marker.Screen);
        for (const auto& Site : H.Table->Buildings)
            Score += BoxAround.IsInside((H.Table->ProjectAt((Site.Foot + Site.Head) * .5) - H.Origin) / H.Ratio);
        if (Score < Best)
        {
            Anchor = Start;
            Best = Score;
            if (!Score)
                break;
        }
    }
    const float X = Anchor.X, Y = Anchor.Y;
    // Clicking outside only dismisses the chooser, never buys a neighbour underneath it.
    Hit(0, Mobile ? 53 : 58, Mobile ? W : 1559, Mobile ? 580 : 840, A::Dismiss);
    Frame(X, Y, Width, Height, Panel, Gold, 8);
    Text(TEXT("选择防御塔"), X + 56, Y + 15, 15, Gold);
    Button(TEXT("取消"), X + Width - 60, Y + 3, 56, 23, A::Dismiss, 0, false, 14);
    int32 Choice = 0;
    for (int32 I = 0; I < G.Towers.Num(); ++I)
    {
        const auto& Tower = G.Towers[I];
        if (Tower->GetIntegerField(TEXT("level")) != 1)
            continue;
        const float Left = X + 6 + Choice++ * 116, Top = Y + 27;
        const int32 Price = Tower->GetIntegerField(TEXT("price"));
        Frame(Left, Top, 112, 44, Deep, G.Gold[H.MySide()] < Price ? Edge : Gold, 5);
        Art(TowerIcon(Tower), Left + 5, Top + 2, 39, 39);
        Text(Tower->GetStringField(TEXT("name")), Left + 76, Top + 13, 15, Paper, 64);
        Text(FString::Printf(TEXT("%d 金"), Price), Left + 76, Top + 31, 14, G.Gold[H.MySide()] < Price ? Red : Gold);
        Hit(Left, Top, 112, 44, A::TowerChoice, I, H.TowerCell);
    }
}

void FPaint::Battle()
{
    for (auto& Side : LiveCounts)
        Side.Init(0, G.Cards.Num());
    AdvancedCounts.Init(0, G.Cards.Num());
    CampCounts.Init(0, G.Tiles.Num());
    for (const auto& U : G.Army)
        if (U.HP > 0)
        {
            ++LiveCounts[U.Side][U.Card];
            if (CampCounts.IsValidIndex(U.Home))
                ++CampCounts[U.Home];
            if (U.Side == H.MySide())
            {
                ++ArmyCount;
                if (G.Cards[U.Card].BattleForm(H.MySide(), U.Form) == EUnitForm::Advanced)
                    ++AdvancedCounts[U.Card];
            }
        }
    Overlay();
    if (H.Deploying())
        return;
    // Keep scene content out of the device safe margins and desktop pillarboxes.
    const float PaddingX = H.Screen.X / H.Ratio, PaddingY = H.Screen.Y / H.Ratio;
    Box(-PaddingX, -PaddingY, PaddingX, PaddingY * 3, Deep);
    Box(W, -PaddingY, PaddingX, PaddingY * 3, Deep);
    Box(0, B, W, PaddingY, Deep);
    const float Height = Mobile ? 53 : 58;
    Box(-PaddingX, -PaddingY, PaddingX * 3, PaddingY, Deep);
    Gradient(0, 0, W, Height, Panel, Deep);
    Box(0, Height - 2, W, 2, Edge);
    Hit(0, 0, W, Height, A::None);
    const int32 Left = G.Area(0), Right = G.Area(1);
    const float Mid = Mobile ? 667 : 950, Bar = Mobile ? 356 : 396;
    Text(MatchClock(G.Tick), Mid, 21, Mobile ? 23 : 27, Gold);
    Text(G.Maps[H.MapIndex]->GetStringField(TEXT("name")) +
             FString::Printf(TEXT("   %d × %d"), G.Horizontal ? G.Cols : G.Rows, G.Horizontal ? G.Rows : G.Cols),
         Mid - 145, 20, 15, Dim, 175);
    Box(Mid - Bar * .5, Height - 17, Bar, 10, Raised, 4);
    Box(Mid - Bar * .5, Height - 17, Bar * Left / G.Tiles.Num(), 10, Blue, 3);
    Box(Mid + Bar * .5 - Bar * Right / G.Tiles.Num(), Height - 17, Bar * Right / G.Tiles.Num(), 10, Red, 3);
    for (int32 I : {0, 1})
    {
        auto& T = G.Tiles[G.Castle[I]];
        L Color = I ? Red : Blue;
        float X = I ? (Mobile ? 1070 : 1506) : (Mobile ? 26 : 14);
        Frame(X, 9, 36, Height - 18, I ? RGB(0x722338) : RGB(0x195680), Color);
        Text(I ? TEXT("红") : TEXT("蓝"), X + 18, Height * .5, 17, Paper);
        float Size = Mobile ? 153 : 180, Lft = I ? X - Size - 10 : X + 46;
        Text(SiteName(G, T, H.MySide()), Lft + (I ? Size - 34 : 34), 20, 15, Paper);
        Text(FString::Printf(TEXT("%.0f/%.0f"), T.HP, T.MaxHP), Lft + (I ? 42 : Size - 42), 20, 15, Color, 82);
        Box(Lft, Height - 21, Size, 9, Raised, 4);
        float Length = Size * FMath::Clamp(T.HP / T.MaxHP, 0.f, 1.f);
        Box(Lft + (I ? Size - Length : 0), Height - 21, Length, 9, Color, 4);
        Text(FString::Printf(TEXT("%d 格"), I ? Right : Left), Mid + (I ? 1 : -1) * (Bar * .5 + 38), Height - 13, 16,
             Color);
    }
    const bool Auto = G.Automatic(H.MySide());
    FString Speed = H.Online() ? (H.MySide() ? TEXT("红方") : TEXT("蓝方")) : FString::Printf(TEXT("%g×"), H.Speed);
    if (Mobile)
    {
        Button(Speed, 1118, 7, 54, 39, A::Speed, 0, true);
        Button(H.Watching() ? TEXT("回放中") : Auto ? TEXT("自动开") : TEXT("自动关"), 1178, 7, 76, 39, H.Watching() ? A::None : A::Auto, 0, Auto, 15);
        Button(H.Online() ? TEXT("菜单") : TEXT("暂停"), 1260, 7, 64, 39, A::Pause, 0, false, 16);
        Button(TEXT("我的卡组"), 836, 64, 92, 38, A::BattleDeck, 0, H.BattlePopup == A::BattleDeck, 16);
        if (!H.ChoosingSite)
            Button(TEXT("俯视"), 934, 64, 72, 38, A::ViewMode, 0, H.Table->bTopDown, 16);
        Button(TEXT("战报"), 1090, 64, 72, 38, A::ToggleReport, 0, H.ReportOpen);
        Button(TEXT("概率"), 1168, 64, 72, 38, A::Odds, 0, H.BattlePopup == A::Odds);
        if (!H.ChoosingSite)
            Button(H.Overview ? TEXT("近景") : TEXT("远景"), 1246, 64, 72, 38, A::Reset, 0, H.Overview);
        Inspector(MobilePanelX, 110, 351, 627);
    }
    else
    {
        Frame(256, 6, 118, 45, Deep);
        Text(TEXT("在场兵力"), 315, 18, 14, Dim);
        Text(FString::FromInt(ArmyCount), 315, 38, 17, Blue, 105);
        Frame(382, 6, 117, 45, Deep);
        Text(TEXT("我方击杀"), 440, 18, 14, Dim);
        Text(FString::FromInt(G.Kills[H.MySide()]), 440, 37, 18, Blue);
        Button(Speed, 1558, 10, 54, 37, A::Speed, 0, true);
        Button(H.Watching() ? TEXT("回放中") : Auto ? TEXT("自动开") : TEXT("自动关"), 1618, 10, 74, 37, H.Watching() ? A::None : A::Auto, 0, Auto, 16);
        Button(TEXT("空格 回城"), 1698, 10, 99, 37, A::Center, 0, false, 16);
        Button(H.Online() ? TEXT("菜单") : TEXT("暂停"), 1803, 10, 99, 37, A::Pause);
        Frame(12, 72, 422, 34, RGB(0x141127, .9));
        const TCHAR* Hint = H.ChoosingSite ? TEXT("点格建造  ·  点金矿或兵营升级  ·  Esc 返回战斗")
                          : H.Table->bTopDown ? TEXT("拖动移屏  ·  滚轮缩放  ·  点击即建  ·  H 隐藏界面")
                                             : TEXT("拖动移屏  ·  滚轮缩放  ·  H 隐藏界面");
        Text(Hint, 223, 89, 15, H.ChoosingSite ? Gold : Paper, 404);
        Frame(12, 851, H.ChoosingSite ? 204 : 406, 38, RGB(0x110d20, .9));
        const int32 Step = H.Table->ZoomStep();
        auto ZoomButton = [&](const TCHAR* Label, float X, A Action, bool Enabled)
        {
            if (Enabled)
                Button(Label, X, 854, 43, 32, Action);
            else
            {
                Frame(X, 854, 43, 32, Deep);
                Text(Label, X + 21.5f, 870, 17, Dim);
                Hit(X, 854, 43, 32, A::None);
            }
        };
        ZoomButton(TEXT("−"), 16, A::ZoomOut, Step > AZTable::MinZoomStep);
        Text(FString::Printf(TEXT("镜头 %d%%"), Step * 10), 112, 870, 16, Gold);
        ZoomButton(TEXT("+"), 169, A::ZoomIn, Step < AZTable::MaxZoomStep);
        if (!H.ChoosingSite)
        {
            Button(H.Overview ? TEXT("R  近景") : TEXT("R  远景"), 218, 854, 88, 32, A::Reset, 0, H.Overview, 15);
            Button(TEXT("V  俯视"), 312, 854, 100, 32, A::ViewMode, 0, H.Table->bTopDown, 15);
        }
        if (G.Tiles.IsValidIndex(H.Hovered))
        {
            const auto& T = G.Tiles[H.Hovered];
            FString Label = FString::Printf(TEXT("(%d, %d)   %s"), H.Hovered % G.Cols, H.Hovered / G.Cols, *SiteName(G, T, H.MySide()));
            const FString Info = TerrainInfo(G, T);
            if (!Info.IsEmpty())
                Label += TEXT("     ") + Info;

            constexpr float X = 427, Padding = 12, FontSize = 16;
            constexpr float MaxTextWidth = DesktopBuildX - 9 - X - 2 * Padding;
            const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
            const float TextWidth = Measure->Measure(FStringView(Label), FontFor(FontSize)).X / Pixels;
            const float Width = FMath::Min(TextWidth, MaxTextWidth) + 2 * Padding;
            Frame(X, 851, Width, 38, RGB(0x110d20, .92));
            Text(Label, X + Width * .5f, 870, FontSize, T.Terrain ? Gold : Paper, MaxTextWidth);
        }
        Box(1559, 58, 361, 840, Deep);
        Hit(1559, 58, 361, 840, A::None);
        Box(1559, 58, 2, 840, Edge);
        MiniMap();
        Inspector(1569, 253, 342, 887);
    }
    DeckBar();
    if (!H.Watching() && G.Winner == -2 && !H.Paused)
        BuildControls();
    if (G.Tick < 0)
    {
        float CX = Mobile ? 667 : 780, CY = Mobile ? 296 : 437;
        Frame(CX - 96, CY - 46, 192, 92, RGB(0x100c24, .88), Gold);
        Text(TEXT("准备开战"), CX, CY - 19, 18, Paper);
        Text(FString::FromInt((-G.Tick + BattleTime::Hz - 1) / BattleTime::Hz), CX, CY + 16, 30, Gold);
    }
    if (H.Paused || G.Winner != -2)
        Modal();
    else if (H.Tip)
        Bubble();
}

} // namespace

// Decide visibility once per frame so the depth-tested outlines and the Slate hit regions agree.
void AZBattleHUD::FrameTable()
{
    TArray<FCellOutline, TInlineAllocator<16>> Outlines;
    BuildMarkers.Reset();
    if (!Table->Scenic && Deploying())
    {
        if (Game.Tiles.IsValidIndex(GMLastCell))
            Outlines.Add({GMLastCell, Gold, 2.5f * Ratio, .96});
        if (Hovered != GMLastCell && Game.Tiles.IsValidIndex(Hovered))
            Outlines.Add({Hovered, GMSide ? Red : Blue, 2.5f * Ratio, .96});
    }
    else if (!Table->Scenic)
    {
        const auto Bounds = BoardBounds(*this);
        const bool ShowLots = CanPickSite();
        const int32 Focused = TowerCell != INDEX_NONE ? TowerCell
                            : Down && !Dragging && First.Action == A::Build ? First.Index : Hovered;
        for (int32 I = 0; I < Game.Tiles.Num(); ++I)
        {
            const auto& T = Game.Tiles[I];
            const bool Buildable = ShowLots && HasMarker(I);
            if (I != Selected && !Buildable)
                continue;
            const auto Point = (Table->ProjectAt(Table->Centers[I]) - Origin) / Ratio;
            if (!Bounds.IsInside(Point))
                continue;
            if (I == Selected)
                Outlines.Add({I, Gold, 3.f});
            if (!Buildable)
                continue;
            const int32 Price = MarkerPrice(T.Marker);
            const bool Hot = I == Focused;
            const bool Folded = !ChoosingSite && !Hot && Game.Automatic(MySide()) && Game.Gold[MySide()] < Price;
            // Only marked, friendly lots in construction or top-down view get a hexagon.
            Outlines.Add({I, Hot ? Gold : RGB(0xf7ce4d, Folded ? .3f : .55f), Hot ? 2.8f : 1.2f, .975,
                          Hot ? ECellCue::Highlight : ECellCue::Build});
            BuildMarkers.Add({I, T.Marker, Price, Point, Folded, Hot});
        }
        if (TowerCell != INDEX_NONE && !BuildMarkers.ContainsByPredicate(
            [this](const FZBuildMarker& M) { return M.Cell == TowerCell; }))
            TowerCell = INDEX_NONE;
    }
    Table->Frame(Game, Accumulator, Table->Scenic ? INDEX_NONE : Selected, Outlines);
}

FVector2D UZLandscapeUI::PointerPixel(const FGeometry& Geo, const FPointerEvent& Event) const
{
    return Geo.AbsoluteToLocal(Event.GetScreenSpacePosition()) / LocalScale(Geo, *HUD);
}

void UZLandscapeUI::SendPointer(FVector2D Pixel, bool Pressed)
{
    HUD->Pointer = (Pixel - HUD->Origin) / HUD->Ratio;
    HUD->PointerInput(Pressed, MouseButton == EKeys::RightMouseButton);
}

FReply UZLandscapeUI::NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event)
{
    const FKey Key = Event.GetEffectingButton();
    if (!HUD || !HUD->Loaded || (Key != EKeys::LeftMouseButton && Key != EKeys::RightMouseButton))
        return FReply::Unhandled();
    if (MouseButton.IsValid() || !TouchPixels.IsEmpty())
        return FReply::Handled();
    MouseButton = Key;
    SendPointer(PointerPixel(Geo, Event), true);
    return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UZLandscapeUI::NativeOnMouseButtonDoubleClick(const FGeometry& Geo, const FPointerEvent& Event)
{
    return NativeOnMouseButtonDown(Geo, Event);
}

FReply UZLandscapeUI::NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (!MouseButton.IsValid())
        return FReply::Unhandled();
    if (Event.IsMouseButtonDown(MouseButton))
        SendPointer(PointerPixel(Geo, Event), true);
    return FReply::Handled();
}

FReply UZLandscapeUI::NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (!MouseButton.IsValid() || Event.GetEffectingButton() != MouseButton)
        return FReply::Unhandled();
    SendPointer(PointerPixel(Geo, Event), false);
    MouseButton = EKeys::Invalid;
    return FReply::Handled().ReleaseMouseCapture();
}

FReply UZLandscapeUI::NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (!HUD || !HUD->Loaded || Event.GetWheelDelta() == 0)
        return FReply::Unhandled();
    HUD->Pointer = (PointerPixel(Geo, Event) - HUD->Origin) / HUD->Ratio;
    if (!HUD->InBattle && !HUD->ScrollAt(HUD->Pointer))
        return FReply::Unhandled();
    HUD->Wheel(-Event.GetWheelDelta());
    return FReply::Handled();
}

FReply UZLandscapeUI::NativeOnTouchGesture(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (!HUD || !HUD->Loaded || Event.GetGestureType() != EGestureEvent::Scroll)
        return FReply::Unhandled();
    const auto Point = (PointerPixel(Geo, Event) - HUD->Origin) / HUD->Ratio;
    auto* Scroll = HUD->ScrollAt(Point);
    if (Scroll != &HUD->Candidates && Scroll != &HUD->Troops && Scroll != &HUD->AIChain &&
        Scroll != &HUD->AIGrid && Scroll != &HUD->AITemplates)
        return FReply::Unhandled();
    // Use the trackpad's pixel delta before Slate falls back to wheel ticks.
    const float Pixels = Geo.GetAccumulatedLayoutTransform().GetScale() * LocalScale(Geo, *HUD) * HUD->Ratio;
    const auto Delta = Event.GetGestureDelta();
    const bool Across = Scroll->Orientation == Orient_Horizontal && FMath::Abs(Delta.X) > FMath::Abs(Delta.Y);
    Scroll->Move(-(Across ? Delta.X : Delta.Y) / Pixels);
    return FReply::Handled();
}

FReply UZLandscapeUI::NativeOnTouchStarted(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (!HUD || !HUD->Loaded)
        return FReply::Unhandled();
    if (MouseButton.IsValid())
        return FReply::Handled();
    const auto Pixel = PointerPixel(Geo, Event);
    TouchPixels.Add(Event.GetPointerIndex(), Pixel);
    if (TouchPixels.Num() == 1)
        SendPointer(Pixel, true);
    else
        HUD->CancelPointer(); // Suppress taps until all fingers from the pinch have lifted.
    return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UZLandscapeUI::NativeOnTouchMoved(const FGeometry& Geo, const FPointerEvent& Event)
{
    const uint32 Id = Event.GetPointerIndex();
    if (auto* Previous = TouchPixels.Find(Id))
    {
        const auto Pixel = PointerPixel(Geo, Event);
        if (HUD->Down)
            SendPointer(Pixel, true);
        else if (TouchPixels.Num() == 2)
            for (const auto& Other : TouchPixels)
                if (Other.Key != Id)
                    HUD->Pinch(*Previous, Pixel, Other.Value);
        *Previous = Pixel;
    }
    return FReply::Handled();
}

FReply UZLandscapeUI::NativeOnTouchEnded(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (TouchPixels.Remove(Event.GetPointerIndex()) && HUD->Down)
        SendPointer(PointerPixel(Geo, Event), false);
    return FReply::Handled().ReleaseMouseCapture();
}

void UZLandscapeUI::NativeOnMouseCaptureLost(const FCaptureLostEvent& Event)
{
    if (uint32(Event.PointerIndex) == FSlateApplication::CursorPointerIndex)
    {
        if (MouseButton.IsValid())
            HUD->CancelPointer();
        MouseButton = EKeys::Invalid;
    }
    else if (TouchPixels.Remove(Event.PointerIndex))
        HUD->CancelPointer();
    Super::NativeOnMouseCaptureLost(Event);
}

int32 UZLandscapeUI::NativePaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
                                 FSlateWindowElementList& List, int32 Layer, const FWidgetStyle&, bool) const
{
    if (!HUD || HUD->Screen.X <= 0)
        return Layer;
    FPaint P(*HUD, Geo, List, Layer + 1);
    if (HUD->InBattle && HUD->Table->Scenic)
        return Layer;
    if (!HUD->Loaded)
        P.Text(TEXT("配置读取失败"), P.W / 2, P.B / 2, 32);
    else if (HUD->AIEditor.Open)
        P.Tactics();
    else if (HUD->InBattle)
        P.Battle();
    else
        P.Lobby();
    if (HUD->Loaded && !HUD->AIEditor.Open)
    {
        if (HUD->Online() && !HUD->InBattle)
        {
            HUD->Hits.Reset();
            P.Box(-P.W, -P.B, P.W * 3, P.B * 3, RGB(0x070519, .85));
            P.Text(HUD->MySide() ? TEXT("正在连接主机") : TEXT("等待对方加入"), P.W / 2, P.B / 2 - 38, 26, Gold);
            P.Button(TEXT("取消"), P.W / 2 - 78, P.B / 2 + 8, 156, 52, A::Home);
        }
        else if (!HUD->Watching() && !HUD->Online())
            P.GMTools();
        if (HUD->InBattle && !HUD->Paused && HUD->Game.Winner == -2 && HUD->BattlePopup == A::BattleDeck)
            P.BattleDeck();
    }
    if (HUD->NoticeTime > 0)
    {
        const float Y = HUD->InBattle ? 105 : P.B - 100;
        ++P.Z;
        P.Frame(P.W / 2 - 230, Y - 28, 460, 56, Deep, Gold);
        P.Text(HUD->Notice, P.W / 2, Y, 21, Gold);
    }
    return P.Z;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZReportNumberTest, "ZGame.Landscape.ReportNumber",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZReportNumberTest::RunTest(const FString&)
{
    TestEqual(TEXT("Small DPS keeps integer rounding"), ReportNumber(42.8), TEXT("43"));
    TestEqual(TEXT("At one thousand"), ReportNumber(1'000), TEXT("1000"));
    TestEqual(TEXT("Above one thousand"), ReportNumber(1'001), TEXT("1k"));
    TestEqual(TEXT("Rounded thousands"), ReportNumber(12'345), TEXT("12.3k"));
    TestEqual(TEXT("At one million"), ReportNumber(1'000'000), TEXT("1000k"));
    TestEqual(TEXT("Above one million"), ReportNumber(1'000'001), TEXT("1M"));
    TestEqual(TEXT("At one billion"), ReportNumber(1'000'000'000), TEXT("1000M"));
    TestEqual(TEXT("Above one billion"), ReportNumber(1'200'000'000), TEXT("1.2G"));
    return true;
}
#endif
