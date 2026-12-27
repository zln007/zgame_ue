#include "ZLandscapeUI.h"
#include "ZHomeGate.h"
#include "Algo/Count.h"
#include "ZBattleHUD.h"
#include "ZEquipment.h"
#include "ZTable.h"
#include "ZCourtyard.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Fonts/CompositeFont.h"

namespace LandscapeUI
{
namespace
{
using namespace ZGame;
using A = EZAction;
using L = FLinearColor;
using Draw = FSlateDrawElement;
constexpr TCHAR DisplayGameTitle[] = TEXT("肉鸽兵团");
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
namespace Hall
{
const L Ink = RGB(0x221622), Brown = RGB(0x512d1d), Ochre = RGB(0x81502b), Cream = RGB(0xfff2ce);
const L Navy = RGB(0x182d45), Rim = RGB(0x547593), Brass = RGB(0xeb9940), Lake = RGB(0x325c80);
const L EquipmentRim[] = {RGB(0xbb8142),RGB(0x54a733),RGB(0x2b98de),RGB(0xa450db),RGB(0xf49116),RGB(0xe34e38)};
const L EquipmentInk[] = {Brown,RGB(0x2b5c21),RGB(0x164877),RGB(0x622886),RGB(0x8a420a),RGB(0x942a25)};
const TCHAR* Tier[] = {TEXT(""),TEXT("一阶"),TEXT("二阶"),TEXT("三阶"),TEXT("四阶"),TEXT("五阶")};
const TCHAR* MapArt(int32 Id)
{
    switch (Id)
    {
    case 103: return TEXT("common/lobby/dunes");
    case 102: return TEXT("common/lobby/strait");
    case 101: return TEXT("common/lobby/vista");
    case 3: return TEXT("common/lobby/card_2007");
    case 2: return TEXT("common/lobby/island");
    case 1: return TEXT("common/lobby/card_1001");
    default: return nullptr;
    }
}
FString Background(const FCard& Card, const FCardIdle& Portrait, bool Detail = false)
{
    // Legendary scenes and their crop anchors belong to the previewed form.
    if (Card.Rank == LegendaryRank)
        return Detail ? Portrait.DetailBackground() : Portrait.Background;
    // Neutral summons share the graveyard and crypt scenes with the undead roster.
    if (Card.Id == 2011) return TEXT("common/lobby/card_2001");
    if (Card.Id == 2012) return TEXT("common/lobby/card_2003");
    if ((Card.Id >= 1001 && Card.Id <= 1008) || (Card.Id >= 2001 && Card.Id <= 2007) || Card.Id == 2010)
        return FString::Printf(TEXT("common/lobby/card_%d"),Card.Id);
    return Portrait.Background;
}
FString Job(int32 Id)
{
    return FString::Printf(TEXT("common/lobby/job%d"),Id);
}
const TCHAR* Race(int32 Id)
{
    return Id == 1 ? TEXT("common/lobby/human") : TEXT("common/lobby/skull");
}
const TCHAR* Castle(ECastleRace Race)
{
    return Race == ECastleRace::Undead ? TEXT("buildings/abbey/citadel") : TEXT("buildings/abbey/keep");
}
const TCHAR* Trait(ECastleRace Race)
{
    return Race == ECastleRace::Undead ? TEXT("埋骨地") : TEXT("王家工坊");
}
}
const TCHAR* RankName[] = {TEXT("全部"), TEXT("普通"), TEXT("稀有"), TEXT("史诗"), TEXT("传说"), TEXT("远古")};
const TCHAR* Markers[] = {TEXT("mine"),         TEXT("tower"),        TEXT("barracks_50"),
                          TEXT("barracks_100"), TEXT("barracks_250"), TEXT("mystery")};
FString BattleIdle(const FCardIdle& C, int32 Index)
{
    return FBattleFrames::Folder(C.Dir) / TEXT("idle") / FString::FromInt(Index + 1);
}
FString Portrait(const FCardIdle& C, int32 Index = 0)
{
    if (!C.CardDir.IsEmpty())
        return C.CardDir / FString::FromInt(Index + 1);
    return BattleIdle(C, Index);
}

const TCHAR* AttackIcon(EDamageKind Kind)
{
    if (Kind == EDamageKind::Siege)
        return TEXT("card_hd/icons/attack_siege");
    return Kind == EDamageKind::Magic ? TEXT("card_hd/icons/career_4") : TEXT("card_hd/icons/property_2");
}

FString StatIcon(const FCard& C, int32 Key, EUnitForm Form = EUnitForm::Standard)
{
    if (Key == 2)
        return AttackIcon(C.Spec(C.LobbyForm(Form)).BasicAttackKind(C.Stars));
    if (Key == 8 && C.Flying)
        return TEXT("card_hd/icons/career_7");
    return FString::Printf(TEXT("card_hd/icons/property_%d"), Key);
}

constexpr int32 StatKeys[] = {1, 2, 4, 5, 7, 9, 6, 8, 3};
constexpr int32 TraitTip = 10, SkillTip = 12;
constexpr int32 BannerRangeTip = 10000 + Equipment::UndeadCourt;
const L LockedInk = RGB(0xaaa9bb);
const FCardAbility& AbilityForTip(const FCard& Card, int32 Key)
{
    return Key >= SkillTip ? Card.StarSkills[Key - SkillTip] : Card.Traits[Key - TraitTip];
}
bool AbilityUnlocked(const FCard& Card, int32 Key, int32 Side = 0, EUnitForm Form = EUnitForm::Standard, int32 Stars = INDEX_NONE)
{
    // An explicit spawn form or an enemy cannot inherit the player's breakthrough.
    if (Key == TraitTip + 1 && (Side || Form != EUnitForm::Standard))
        return Form == EUnitForm::Advanced;
    if (Key >= SkillTip)
        return Key - SkillTip < (Stars >= 0 ? Stars : Card.BattleStars(Side, Form));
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
float Stat(const FCard& Card, int32 Key, EUnitForm Form = EUnitForm::Standard, int32 Stars = INDEX_NONE)
{
    const auto& C = Card.Spec(Card.LobbyForm(Form));
    if (Stars == INDEX_NONE) Stars = Card.Stars;
    const FFixed Values[] = {
        0, C.MaxHP(Stars), C.AttackPower(Stars), C.KnowledgeAt(Stars), C.Armor(Stars), 1.f / C.Interval, C.CritChance(Stars) * 100,
        C.AttackRange(Stars) + 1, C.Speed * C.MoveScale(Stars), C.Spawn};
    return float(Values[Key]);
}

FString StatText(float Value, int32 Key, bool Difference = false)
{
    const TCHAR* Suffix[] = {TEXT(""),   TEXT(""),  TEXT(""),    TEXT(""), TEXT(""),
                             TEXT("/s"), TEXT("%"), TEXT(" 格"), TEXT(""), TEXT(" s")};
    const int32 Digits = (Key == 5 || Key == 8) ? 2 :
        Key == 9 || ((Key >= 2 && Key <= 4) && !FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value))) ? 1 : 0;
    return FString::Printf(TEXT("%s%.*f%s"), Difference && Value > 0 ? TEXT("+") : TEXT(""), Digits, Value,
                           Suffix[Key]);
}

FString TowerIcon(const FRow& T)
{
    return AbbeyTower(T);
}
const TCHAR* LaserCountdownLabel(ETowerPhase Phase)
{
    switch (Phase)
    {
    case ETowerPhase::Firing: return TEXT("发射");
    case ETowerPhase::Cooling: return TEXT("冷却");
    default: return nullptr;
    }
}
const TCHAR* CastleName(ECastleRace Race)
{
    return Race == ECastleRace::Undead ? TEXT("不死族主城") : TEXT("人族主城");
}
FString SiteName(const FBattle& G, const FTile& T, int32 Player)
{
    if (T.Site == ESite::Castle && G.HandMode)
        return CastleName(G.CastleRaces[T.Side]);
    if (T.Site == ESite::Castle)
        return T.Side != Player ? TEXT("敌方主城") : TEXT("我方主城");
    if (const auto* Guard = G.TowerGuard(T))
        return G.Cards[Guard->Card].BattleName(T.Side, Guard->Form) + TEXT("箭塔");
    if (T.Ship()) return G.Gunship(T) ? TEXT("幽冥炮舰") : TEXT("幽灵船");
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
    return T.Ruin ? TEXT("废墟") : T.Side == Player ? TEXT("我方半场") : TEXT("敌方半场");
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

// Equipment, card details and tooltips share the same signed decimal and percentage syntax.
TArray<FCardSpan> DescriptionSpans(const FString& Body, TConstArrayView<FCardSpan> Source = {})
{
    TArray<FCardSpan> Values;
    int32 Next = 0;
    for (int32 I = 0; I < Body.Len();)
    {
        // Preserve linked words. Scan the rendered text so literals and substituted values match.
        while (Source.IsValidIndex(Next) && Source[Next].LinkIndex == INDEX_NONE) ++Next;
        if (Source.IsValidIndex(Next) && I == Source[Next].Start)
        {
            I = Source[Next].End;
            Values.Add(Source[Next++]);
            continue;
        }
        if (!FChar::IsDigit(Body[I])) { ++I; continue; }
        const int32 Start = I > 0 && (Body[I - 1] == '+' || Body[I - 1] == '-') ? I - 1 : I;
        while (I < Body.Len() && FChar::IsDigit(Body[I])) ++I;
        if (I + 1 < Body.Len() && Body[I] == '.' && FChar::IsDigit(Body[I + 1]))
        {
            ++I;
            while (I < Body.Len() && FChar::IsDigit(Body[I])) ++I;
        }
        if (I < Body.Len() && (Body[I] == '%' || Body[I] == TEXT('％'))) ++I;
        Values.Add({Start, I});
    }
    return Values;
}

struct FTowerPreview
{
    float Attack;
    int32 Aura = INDEX_NONE;
    int32 Cell = INDEX_NONE;
};

TOptional<FTowerPreview> TowerPreview(const FBattle& G, int32 Side, int32 Token)
{
    if (const int32 Kind = HandRules::TowerKind(Token))
    {
        const int32 Base = G.TowerRoot(Kind);
        if (Base < 0) return {};
        return FTowerPreview{float(G.Towers[Base]->GetNumberField(TEXT("range"))), G.TowerStats[Base].AuraRadius()};
    }
    const auto* Item = G.Hands[Side].Find(Token);
    if (!Item || !G.IsArrowTower(*Item)) return {};
    const auto& Guard = G.Cards[Item->Card].Spec(Item->Advanced() ? EUnitForm::Advanced : EUnitForm::Base);
    return FTowerPreview{float(Guard.AttackRange(FMath::Min(4, Item->Level)) + G.HandConfig.Specials[Item->Special].Params[0])};
}

const L MergeGroupColors[] = {
    RGB(0x7cff8a), // Bright mint green
    RGB(0x5ce1ff), // Bright cyan
    RGB(0xffd859), // Bright gold
    RGB(0xff7eb6), // Bright rose pink
    RGB(0xc792ff), // Bright violet
    RGB(0xff9a4d), // Bright orange
    RGB(0xffffff), // Crisp white
};

struct FHandMergeGroups
{
    int32 GroupBySlot[HandRules::MaxCards];
    int32 GroupCount = 0;

    FHandMergeGroups()
    {
        for (int32& Group : GroupBySlot) Group = INDEX_NONE;
    }

    static L Color(int32 Group)
    {
        return MergeGroupColors[Group % UE_ARRAY_COUNT(MergeGroupColors)];
    }
};

FHandMergeGroups HandMergeGroups(const FBattleHand& Hand, const FHandConfig& Rules, int32 DisplayTick)
{
    FHandMergeGroups Result;
    const int32 Limit = FMath::Clamp(Rules.TroopCapacity, 0, HandRules::MaxCards);
    int32 CardByGroup[HandRules::MaxCards];
    for (int32 I = 0; I < Limit; ++I)
    {
        const auto& A = Hand.Slots[I];
        if (A.Token <= 0 || !A.Revealed(DisplayTick)) continue;
        bool CanMergeAny = false;
        for (int32 J = 0; J < Limit; ++J)
        {
            if (I == J) continue;
            const auto& B = Hand.Slots[J];
            if (B.Token > 0 && B.Revealed(DisplayTick) && A.CanMerge(B))
            {
                CanMergeAny = true;
                break;
            }
        }
        if (!CanMergeAny) continue;
        int32 Group = INDEX_NONE;
        for (int32 GIdx = 0; GIdx < Result.GroupCount; ++GIdx)
        {
            if (CardByGroup[GIdx] == A.Card)
            {
                Group = GIdx;
                break;
            }
        }
        if (Group == INDEX_NONE)
        {
            Group = Result.GroupCount++;
            CardByGroup[Group] = A.Card;
        }
        Result.GroupBySlot[I] = Group;
    }
    return Result;
}

struct FPaint
{
    AZBattleHUD& H;
    const FBattle& G;
    const FZUnitInspection Inspection;
    const int32 ActiveHandToken, HandToken, EquipmentSlot;
    const FSpecialCard* PoolPreview = nullptr;
    TOptional<FTowerPreview> PlacementTower;
    bool HasHandDetail() const { return HandToken != INDEX_NONE || EquipmentSlot != INDEX_NONE; }
    const FGeometry& Geo;
    FSlateWindowElementList& List;
    int32 Z;
    float S, W, B, DPI, Pixels;
    bool Mobile;
    bool GrayCard = false;
    bool GoldNumbers = false;
    FBox2D HandBubbleBounds{ForceInit};
    FVector2D Offset;
    TOptional<FSlateRect> BreakBounds;
    FZScroll* Clip = nullptr;
    TArray<int32, TInlineAllocator<32>> LiveCounts[CombatSides];
    TArray<int32, TInlineAllocator<32>> AdvancedCounts;
    TArray<int32, TInlineAllocator<22 * 14>> CampCounts;
    int32 ArmyCount = 0;
    FPaint(AZBattleHUD& HUD, const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer)
        : H(HUD), G(H.Game), Inspection(H.UnitInspection()), ActiveHandToken(H.ActiveToken()),
          HandToken(H.DraggingHand() ? INDEX_NONE : ActiveHandToken),
          EquipmentSlot(H.InspectedEquipmentSlot()), Geo(Geometry), List(Elements), Z(Layer)
    {
        Mobile = H.Mobile;
        W = Mobile ? 1334 : 1920;
        B = Mobile ? 750 : 1080;
        const float D = LocalScale(Geo, H);
        S = H.Ratio * D;
        DPI = Geo.GetAccumulatedLayoutTransform().GetScale();
        Pixels = S * DPI;
        Offset = H.Origin * D;
        // Resolve the same drop point as FrameTable before rebuilding the HUD hit regions.
        if (ActiveHandToken != INDEX_NONE)
        {
            PlacementTower = TowerPreview(G, H.MySide(), ActiveHandToken);
            if (PlacementTower) PlacementTower->Cell = H.HandDropCell();
        }
        H.Hits.Reset();
        for (auto* Scroll : {&H.ReplayScroll, &H.UnitDetails, &H.Ranks[0], &H.Ranks[1], &H.Abilities, &H.Candidates, &H.GMList,
                             &H.Troops, &H.AIChain, &H.AIGrid, &H.AITemplates,
                             &H.EquipmentGrid, &H.SpecialGrid, &H.CastleOptions})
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
        if (LobbyStyle())
        {
            if (Color == Panel || Color == Deep) Color = Hall::Navy;
            else if (Color == Raised) Color = Hall::Lake;
            if (Stroke == Edge) Stroke = Hall::Rim;
            if (Height > 90 && Width > 160)
            {
                Box(X,Y+3,Width,Height,Hall::Ink,R);
                Gradient(X,Y,Width,Height,Stroke,Hall::Ink,R);
                Gradient(X+2,Y+2,Width-4,Height-4,FMath::Lerp(Color,Hall::Lake,.4f),Color,R-1);
                return;
            }
        }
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
        static const auto TitleFace = MakeShared<FCompositeFont>(FName(TEXT("Black")),
            FPaths::ProjectContentDir() / TEXT("B/fonts/title-sc.ttf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
        static const auto LobbyFace = MakeShared<FCompositeFont>(FName(TEXT("Bold")),
            FPaths::ProjectContentDir() / TEXT("B/fonts/lobby-sc.ttf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
        float FontPixels = Size * Pixels;
        if (!Mobile && Size < 21)
        {
            const float Minimum = Size < 14 ? 11.f : 13.f;
            FontPixels = FMath::Max((Size + (H.InBattle ? 2 : 1)) * Pixels, FMath::Min(Minimum, FontPixels * 1.35f));
        }
        FSlateFontInfo Font(H.Pane == AZBattleHUD::TitlePane ? TitleFace : LobbyStyle() ? LobbyFace : Face,
                            FMath::Max(8.f, FMath::RoundToFloat(FontPixels)) * .75f);
        if (Dark)
        {
            Font.OutlineSettings.OutlineSize = FMath::Max(1, FMath::RoundToInt(Pixels));
            Font.OutlineSettings.OutlineColor = LobbyStyle() ? Hall::Ink : Deep;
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
        if (GoldNumbers && Tint != Gold && Tint != Deep && Scale == FVector2f(1, 1))
        {
            const auto Values = DescriptionSpans(T);
            if (!Values.IsEmpty())
            {
                // Fit the entire line once. Preserve spacing, baselines and link hit areas across color changes.
                int32 Start = 0;
                auto Segment = [&](int32 End, L Ink)
                {
                    if (End <= Start) return;
                    const float Left = Start ? Measure->Measure(FStringView(T).Left(Start), Font).X : 0.f;
                    const auto At = FSlateLayoutTransform(1.f / DPI, Pos + FVector2f(Left / DPI, 0));
                    Draw::MakeText(List, ++Z, Geo.ToPaintGeometry(FVector2f(Extent.X - Left, Extent.Y), At),
                                   T, Start, End, Font, ESlateDrawEffect::None, Ink);
                    Start = End;
                };
                for (const auto& Value : Values)
                {
                    Segment(Value.Start, Tint);
                    Segment(Value.End, Gold);
                }
                Segment(T.Len(), Tint);
                return Extent.X / Pixels;
            }
        }
        const auto Layout = FSlateLayoutTransform(1.f / DPI, Pos);
        const auto Paint = Scale == FVector2f(1, 1) ? Geo.ToPaintGeometry(FVector2f(Extent), Layout)
            : Geo.ToPaintGeometry(FVector2f(Extent), Layout, FSlateRenderTransform(FScale2f(Scale)));
        Draw::MakeText(List, ++Z, Paint, T, Font, ESlateDrawEffect::None, Tint);
        return Extent.X * Scale.X / Pixels;
    }
    void Description(const FString& T, float X, float Y, float Size, float Max = 0)
    {
        TGuardValue<bool> Highlight(GoldNumbers, true);
        Text(T, X, Y, Size, L::White, Max);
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
    #include "ZLobbyStyle.inl"

    void NeutralJobLine(const FCard& Card, const FString& Label, float Mid, float Y, float Width, L Tint)
    {
        constexpr float Badge = 24, Gap = 5;
        const float TextX = Mid + (Badge + Gap) * .5f;
        const float Span = Text(Label, TextX, Y, 17, Tint, Width - Badge - Gap);
        Art(FString::Printf(TEXT("card_hd/icons/career_%d"), Card.JobId),
            TextX - Span * .5f - Gap - Badge, Y - Badge * .5f, Badge, Badge);
    }

    void Button(FString Name, float X, float Y, float Width, float Height, A Action, int32 Index = 0,
                bool Active = false, int32 Size = 17, bool Bright = false)
    {
        const bool Hover = H.Pointer.X >= X && H.Pointer.X < X + Width && H.Pointer.Y >= Y && H.Pointer.Y < Y + Height;
        if (LobbyStyle())
        {
            const bool Primary = Action == A::Play || Action == A::SetActive || Action == A::Promote ||
                Action == A::ApplyTower || Action == A::ConfirmSwap || Action == A::Equip || Action == A::AddCard ||
                (Action == A::EditAI && Index == int32(EAIEdit::Equip));
            const bool GoldCap = !Primary && (Active || Bright) && !Name.IsEmpty();
            Cap(X,Y,Width,Height,Primary ? EFinish::Green : GoldCap ? EFinish::Amber :
                Active ? EFinish::Selected : EFinish::Blue,Hover);
            const float Icon = Action == A::Play ? Height*.55f : 0;
            if (Icon)
                Art(TEXT("common/lobby/swords"),X+(Width-Icon-Size*4.6f)/2,Y+(Height-Icon)/2,Icon,Icon);
            Text(Name, X+(Width+Icon)*.5f,Y+Height*.47f, Size,GoldCap ? Hall::Brown : Hall::Cream,
                 Width-Icon-9, !GoldCap, {1,1}, Size>=22 ? 2.f : 1.f);
            Hit(X,Y,Width,Height,Action,Index);
            return;
        }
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
    void PopupButton(const TCHAR* Name, float X, float Y, float Width, float Height, A Action, int32 Size = 17)
    {
        if (G.Tick < 0)
        {
            Frame(X, Y, Width, Height, RGB(0x303030), RGB(0x606060));
            Text(Name, X + Width * .5f, Y + Height * .5f, Size, RGB(0xb5b5b5), Width - 9);
            Hit(X, Y, Width, Height, A::None);
            return;
        }
        Button(Name, X, Y, Width, Height, Action, 0, H.BattlePopup == Action, Size);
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
            // Owned cards and neutral summons can use their shared idle portrait.
            if (!C.Advanced && Side != NeutralSide)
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
        // Static cards can fill the window even if later frames spread wings wider.
        const double Span = Animate || !Idle.CardDir.IsEmpty() ? Idle.IdleSize.X
                                 : 2 * FMath::Max(-P.X, Texture->GetSizeX() + P.X);
        const bool HasContacts = !Idle.GroundContacts.IsEmpty();
        const bool Mounted = HasContacts && C.JobId == 3;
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
        Art(C.Shadow, ShadeX - ShadeW * .5, Foot - ShadeH * (HasContacts ? .78 : .62), ShadeW, ShadeH, false);
        for (const auto& Point : Idle.GroundContacts)
        {
            const float Contact = Point.Z * K * (Mounted ? 1.72f : 1.45f);
            Art(TEXT("cardsbg/card-unit-shadow"), Center + Point.X * K - Contact * .5,
                Foot + Point.Y * K - Contact * .16, Contact, Contact * .29, false);
        }
        Art(Path, Center + P.X * K, Foot + P.Y * K, Texture->GetSizeX() * K, Texture->GetSizeY() * K, false);
    }

    void Shine(float X, float Y, float Width, float Height, float T, float Duration, float Alpha = .9f);
    struct FBurst
    {
        float Life, Size, Lift;
    };
    void Sparks(float X, float Y, float RadiusX, float RadiusY, float T, int32 Count, bool Soft,
                FBurst Burst = {.95f, 6, 8});
    void StarRow(const FCard& C, bool ShowBadge, float Center, float Y, float Size, float Age = -1, int32 Stars = INDEX_NONE);
    void Unlock(float X, float Y, float Width, float Height, float Age, bool Trait = false);
    void Breakthrough(const FSlateRect& Bounds, float Left, float Right);
    void BreakBanner(float X, float Y, float Scale, float Age, const FString& Name);
    void DecoratedFrame(int32 Rank, float X, float Y, float Width, float Height, float WindowY);

    void SelectionFlow(float X, float Y, float Width, float Height, bool Candidate = false);
    enum class ECardView { Plain, Deck, Candidate, DeckCopy, Compare };
    void Card(int32 Id, float X, float Y, float Width, float Height, bool Selected, ECardView View = ECardView::Plain,
              int32 DeckSlot = INDEX_NONE, bool Tagged = false)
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
        if (Selected && (H.Pane < 2 || H.Pane == AZBattleHUD::AllCardsPane || H.Pane == AZBattleHUD::AddCardPane) &&
            (Primary || View == ECardView::DeckCopy))
            SelectionFlow(X, Y, Width, Height, View != ECardView::Deck);
        else if (Selected)
            Box(X - 4, Y - 4, Width + 8, Height + 8, Gold, 8);
        const auto Form = Selected && Id == H.Inspect && !H.InBattle ? H.InspectForm : EUnitForm::Standard;
        const bool Advanced = C.LobbyForm(Form) == EUnitForm::Advanced;
        TGuardValue<bool> GrayPreview(GrayCard, Advanced && !C.Advanced);
        if (LobbyStyle())
        {
            CardFront(C,Form,X,Y,Width,Height,Tagged,View==ECardView::Compare,Promoting ? Age : -1);
            if (Swapping)
            {
                Shine(X,Y,Width,Height,Age-.06f,.5f);
                Sparks(Center,Y+Height*.5f,Width*.78f,Height*.76f,Age,10,false);
            }
            if (Promoting && !Breaking)
            {
                const float T=Age-(C.Stars-1)*StarStepDelay;
                Shine(X,Y,Width,Height,T-.15f,.7f);
                Promotion(C,Center,Y+Height*.48f,Width,T-.25f);
            }
            if (Advanced && C.Advanced && !Breaking && View!=ECardView::Compare)
                Shine(X,Y,Width,Height,FMath::Fmod(H.Clock+Id*.37f,2.8f),1.54f,.42f);
            return;
        }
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
        Art(C.Portrait(true, 0, Form).Background, X + Inset, Top - 1, Inner, StripY - Top + 2, false);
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
                 float LineH, int32 AbilityKey = INDEX_NONE)
    {
        if (Links.IsValidIndex(Run.Link))
            DrawLinkedRun(Run, Left, Top, Size, LineH, AbilityKey,
                          Links[Run.Link].Shape != ESkillArea::None ? Green : Links[Run.Link].Buff ? Blue : Gold);
        else
            Text(Run.Value, Left + Run.Width * .5f, Top + LineH * .5f, Size, Run.Parameter ? Gold : L::White);
    }
    void DrawLinkedRun(const FRun& Run, float Left, float Top, float Size, float LineH, int32 AbilityKey, L Ink)
    {
        Text(Run.Value, Left + Run.Width * .5f, Top + LineH * .5f, Size, Ink);
        Box(Left, Top + LineH * .91f, Run.Width, 1.5f, Ink);
        if (AbilityKey == INDEX_NONE)
            Hit(Left - 3, Top, Run.Width + 6, LineH, A::TipLink, Run.Link);
        else
            Hit(Left - 3, Top, Run.Width + 6, LineH, A::Tip, AbilityKey, Run.Link);
    }
    TArray<FLine> Wrap(const FString& Body, TConstArrayView<FCardSpan> Spans, float Width, float Size,
                       float FirstIndent = 0) const;
    void AbilityList(int32 CardIndex, float X, float Y, float Width, float Height);
    void RangeDiagram(const FCardLink& Link, float X, float Y, float Width, float Grid);
    float DetailHeader(int32 CardIndex, float X, float Y, float Width, const FString& SummonDuration = {});
    void Detail();
    void Tactics();
    void DetailBackdrop(const FCard& Card, EUnitForm Form, float X, float Y, float Width, float Height);
    void Bubble(const FCard* Summon = nullptr);
    void Promotion(const FCard& C, float X, float Y, float Width, float Age);
    void Compare();
    void CandidatePanel(float X, float Y, float Width, int32 Count);
    void RaceLabel(int32 Id, float X, float Mid, float Width, L Ink);
    void RaceMenu();
    void Title();
    void ClashAtmosphere(float SceneX, float SceneY, float CoverW, float CoverH, int32 Variant);
    void ClashLogo(float X, float Y, float LogoW, float LogoH);
    void TitleLoading(float Mid, float Y, float Width);
    void Lobby();
    void Battle();
    float BattleNoticeY() const { return Mobile && G.HandMode ? 139.f : 105.f; }
    void Overlay();
    void LifeThread(FVector2D From, FVector2D To, int32 NowMs);
    float IncomeProgress(const FTile& T) const
    {
        return G.Tick < 0 ? 0.f : FMath::Clamp((float(T.Timer) + H.Accumulator * BattleTime::Hz) / FTile::IncomeTicks, 0.f, 1.f);
    }
    void ProgressDial(FVector2D Center, float Radius, float Progress, L Elapsed, L Remaining);
    void BuildingFlag(float X, float Y, bool Enemy, float Unit);
    void BuildingLabel(FVector2D Center, const FString& Name, bool Enemy, float Size, float Width, L Tint);
    void CampStatus(FVector2D Foot, int32 Cell, float Width);
    void FloatingNumber(FVector2D Point, const FString& Label, float Age, L Color, bool Critical = false);
    void TowerSale(FVector2D Center, float Scale, int32 Amount, float Age);
    void Report(float X, float Y, float Width, float Height);
    static constexpr float MobilePanelX = 965;
    static constexpr float DesktopCommandX = 1080;
    static constexpr float DesktopBuildX = DesktopCommandX - 10 - 134;
    static constexpr int32 CommandColumns = 3;
    bool CommandsBesidePanel() const
    {
        const int32 Rows = FMath::DivideAndRoundUp(G.Commands[H.MySide()].Num(), CommandColumns);
        return Mobile && (H.ReportOpen || 110 + SelectedHeight() > 573 - 50 * Rows);
    }
    void CommandBar();
    struct FTowerDetails
    {
        static constexpr float Top = 179, FontSize = 14, LineH = 21, HeadingH = 28, Gap = 6;
        TArray<TArray<FLine>, TInlineAllocator<3>> Skills;
        float ContentHeight = 0;
    } TowerDetails;
    void MeasureTower(float Width);
    float SelectedHeight() const
    {
        if (PlacementTower && H.DraggingHand()) return 0;
        if (PoolPreview) return HandDetailHeight();
        if (HasHandDetail())
            return Mobile ? 0 : HandDetailHeight();
        if (Inspection.Card != INDEX_NONE)
            return Mobile ? (H.ReportOpen ? 318 : 380) : 367;
        if (!G.Tiles.IsValidIndex(H.Selected)) return 0;
        if (G.HandMode && G.Tiles[H.Selected].Site == ESite::Castle) return 228;
        if (!TowerDetails.Skills.IsEmpty())
        {
            // Leave enough room for both ranking lists when the report is open.
            const float Limit = Mobile ? (H.ReportOpen ? 352.f : 517.f) : 448.f;
            return FMath::Min(Limit, FTowerDetails::Top + TowerDetails.ContentHeight + 6);
        }
        return Mobile ? 174 : 185;
    }
    void Inspector(float X, float Y, float Width, float Bottom);
    void TowerInfo(const FTile& T, float X, float Y, float Width, float Height);
    struct FAttackInfo { EDamageKind Kind; FString Value; L Ink; };
    FAttackInfo BattleAttack(const FCard& Card) const;
    void SoldierInfo(float X, float Y, float Width, float Height);
    struct FStatusLine { FString Name, Left; L Color; };
    using FStatusLines = TArray<FStatusLine, TInlineAllocator<6>>;
    FStatusLines SoldierStatus(const FSoldier& U);
    void TroopList(float Y);
    void HandTiming(float Mid);
    static constexpr float HandBubbleWidth = 368;
    void HandBubble(float Center, float CardTop);
    struct FEquipmentDetails
    {
        static constexpr float Font = 17, Step = 25;
        FString ExclusiveLabel;
        TArray<FLine> Effect, SetEffect;
        const Equipment::FSet* Bonus = nullptr;
    } EquipmentDetails;
    struct FEquipmentLink
    {
        int32 Id;
        const FString* Detail;
    };
    TArray<FEquipmentLink, TInlineAllocator<4>> EquipmentLinks;
    float EquipmentTextBottom = 0;
    TArray<FLine> EquipmentLines(const FString& Text, float Width, float Size, const Equipment::FBuffTip* Tip = nullptr, int32 SetId = 0);
    void EquipmentRun(const FRun& Run, float Left, float Top, float Size, float Step);
    void MeasureEquipment(float Width);
    void BattleEquipmentDetail(float X, float Y, float Width);
    const FSpecialCard* DetailSpecial() const
    {
        if (PoolPreview) return PoolPreview;
        const auto* Item = G.Hands[H.MySide()].Find(HandToken);
        return Item && Item->IsSpecial() ? &G.HandConfig.Specials[Item->Special] : nullptr;
    }
    float HandDetailHeight() const
    {
        if (EquipmentSlot != INDEX_NONE)
            return 92 + (EquipmentDetails.Effect.Num() + !EquipmentDetails.ExclusiveLabel.IsEmpty()) * FEquipmentDetails::Step +
                (EquipmentDetails.Bonus ? 42 + EquipmentDetails.SetEffect.Num() * FEquipmentDetails::Step : 0);
        if (Inspection.HandCard) return Mobile ? 288 : 367;
        if (const auto* Special = DetailSpecial(); Special && Special->Effect == ESpecialEffect::SummonNeutral)
            return Mobile ? 238 : 254;
        return Mobile ? 192 : 218;
    }
    void SummonTraits(const FSpecialCard& Card, float Mid, float Top, float Width, float Height, float Font);
    void HandDetail(float X, float Y, float Width);
    struct FSpecialText { FString Effect, Detail; };
    FSpecialText SpecialArt(const FSpecialCard& Card, float Mid, float CY, float Size, bool Compact);
    void SpecialFace(const FSpecialCard& Card, float X, float Y, float Width, float Height, bool Compact, float IconTop = 0);
    void SpecialCollection(float X, float Y, float Width);
    void SpecialPool(float ExitAge = -1);
    void ChestDialog();
    void ChoiceFace(const FHandCard& Choice, float Left, float Top, float CW, float CH, int32 Side);
    void PoolCard(const FSpecialCard& Card, float CX, float CY, float Width, float Height, float EnterAge, float ExitAge);
    struct FHandSlotRect
    {
        float X, Y, Width, Height;
        float Mid() const { return X + Width * .5f; }
        float IconY() const { return Y + Height * .36f; }
    };
    struct FSpecialRow
    {
        float Left, Top, LabelWidth, Step, Height;
        float Width(int32 Count) const { return LabelWidth + Step * Count + 4; }
    };
    FSpecialRow SpecialRow() const;
    void SpecialFX(TConstArrayView<FHandSlotRect> Slots);
    void WheelFX(const FWheelSpin& Spin, float FromX, float FromY);
    void HandBar(float Y);
    void HandArrival(const FHandCard& Item, float X, float Y, float Width, float Height, float Age);
    void HandFace(const FHandCard& Card, float X, float Y, float Width, float Height, bool Floating = false, int32 MergeGroup = INDEX_NONE);
    void HandProbabilities(float Y);
    void TowerGuide(float X, float Y, float Width);
    void TowerGuideDetails(int32 Focus, float Left, float Top, float Width, float Height);
    const FCardLink* TowerTip = nullptr;
    void TowerRun(const FRun& Run, const FTowerAbility& Ability, float X, float Y, float Size, float LineH)
    {
        DrawRun(Run, Ability.Links, X, Y, Size, LineH, Ability.Id);
        if (H.Tip == Ability.Id && H.TipInlineLink == Run.Link && Ability.Links.IsValidIndex(Run.Link))
            TowerTip = &Ability.Links[Run.Link];
    }
    void TowerText(const FString& Body, const FTowerAbility& Ability, float X, float Y, float Width, float Height, float Size);
    void DrawPreview(const FCard& C, float X, float Y, float Width);
    void CardOddsDialog();
    void EquipmentCards(float X, float Y, float Width, float Height, bool LobbyView);
    void EquipmentCollection(float X, float Y, float Width, float Height);
    void EquipmentFace(int32 Id, float X, float Y, float Width, float Height);
    void EquipmentDetail(int32 Id, float X, float Y, float Width, float Height);
    void EquipmentDialog();
    void SetLink(int32 Id, float X, float Y, float Width, float Size);
    void SetDialog();
    void EmptyCardSlot(float X, float Y, float Width, float Height);
    void BattleLobby(float X, float Y, float Width);
    void CastlePanel(float X,float Y,float Width,float K);
    void CastleTraitLink(ECastleRace Race,float X,float Y,float Width,float Height,float K,bool Selected);
    void CastleDropdown();
    void CastleBubble(float X,float Y,float Width,float K,bool BesideMenu);
    void LobbyHeader(float Rail,float Header);
    void CardFront(const FCard& C,EUnitForm Form,float X,float Y,float Width,float Height,
                   bool Tagged,bool ComparingCard,float Age);
    void BattleDeck();
    void DeckBar();
    void BuildControls();
    void MiniMap();
    void SystemMenu();
    void BattleResult();
    void ReplayList();
    void ReplayControls();
    void GMTools();
    void GMDeploy();
    void GMTowerList(float X, float Top, float Width, float Height);
    void GMHand();
};

void FPaint::SelectionFlow(float X, float Y, float Width, float Height, bool Candidate)
{
    // A selected card can appear in both lists. Keep the rarity frame inside each selection rim.
    const L Tail = Candidate ? RGB(0x55ffe2, 0) : RGB(0xff7882, 0);
    const L Peak = Candidate ? RGB(0xecffff) : RGB(0xfff8c2);
    const L Glow = Candidate ? RGB(0x73fff2, .62f) : RGB(0xffae89, .62f);
    Box(X - 6, Y - 6, Width + 12, Height + 12, Candidate ? RGB(0x26ebff, .4f) : RGB(0xff465d, .33f), 12);
    Box(X - 5, Y - 5, Width + 10, Height + 10, Candidate ? RGB(0x21f2e1) : RGB(0xff4362), 11);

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
                        Glow, true, 7 * S);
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

void FPaint::DetailBackdrop(const FCard& Card, EUnitForm Form, float X, float Y, float Width, float Height)
{
    const auto& Portrait = Card.Portrait(true, 0, Form);
    UTexture2D* Texture = H.Image(Hall::Background(Card, Portrait, true));
    if (!Texture)
        Texture = H.Image(Portrait.Background);
    if (!Texture)
        return;

    // Crop the source to cover the header. Both axes always use the same scale.
    const FVector2f Source(Texture->GetSizeX(), Texture->GetSizeY());
    const float Scale = FMath::Max(Width / Source.X, Height / Source.Y);
    const FVector2f Span(Width / (Scale * Source.X), Height / (Scale * Source.Y));
    // Keep the subject of a wide banner behind the portrait in narrower panels.
    const float AnchorX = Source.X > Source.Y ? .7f : .5f;
    const FVector2f Min((1 - Span.X) * AnchorX, FMath::Clamp(Portrait.DetailCenterY - Span.Y * .5f, 0.f, 1.f - Span.Y));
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

TArray<FPaint::FLine> FPaint::Wrap(const FString& Body, TConstArrayView<FCardSpan> Source, float Width, float Size,
                                  float FirstIndent) const
{
    // Keep the original indices, including newlines. A parameter and its unit should wrap together.
    const auto Spans = DescriptionSpans(Body, Source);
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
        // Keep a number together even when it falls on the line boundary.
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

void FPaint::AbilityList(int32 CardIndex, float X, float Y, float Width, float Height)
{
    const auto& C = G.DeployUnit(CardIndex);
    const bool Summon = !G.IsPlayerCard(CardIndex);
    Frame(X, Y, Width, Height, Hall::Navy, Hall::Ochre, 9);
    X += 3;
    Y += 3;
    Width -= 6;
    Height -= 6;
    const float Inset = Mobile ? 8 : 14, Gap = Mobile ? 6 : 9;
    const float Size = Mobile ? 13 : 15, Heading = Mobile ? 14 : 17;
    const float LineH = Mobile ? 17 : 21, TitleH = Mobile ? 20 : 26;
    const float SkillHeader = HandRules::Enabled ? (Mobile ? 40 : 34) : (Mobile ? 0 : 30);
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
    float Content = Summon ? Gap : 2 * Gap + SkillHeader;
    auto Add = [&](const FCardAbility& Ability, int32 Key)
    {
        const bool Trait = Key < SkillTip;
        auto Lines = Wrap(Ability.Detail, Ability.Spans, Width - Inset - (Trait ? Inset : SkillLeft), Size,
                          Trait ? 0 : Column - SkillLeft);
        const float RowH = Trait ? TitleH + Lines.Num() * LineH : FMath::Max(1, Lines.Num()) * LineH;
        const bool Active = AbilityUnlocked(C, Key, 0, Summon ? EUnitForm::Advanced : EUnitForm::Standard);
        Rows.Add({&Ability, Key, Active && !Ability.Detail.IsEmpty(), MoveTemp(Lines), RowH});
        Content += RowH;
    };
    Add(C.Traits[0], TraitTip);
    // Neutral summons have two active traits and no collectible star skills.
    if (!Summon)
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
    if (H.AbilityCard != CardIndex)
    {
        H.AbilityCard = CardIndex;
        Scroll.Offset = 0;
    }
    BeginList(Scroll, X, Y, Width, Height, 2 * LineH, Content);
    const bool Promoting = H.PromoteTime > 0 && H.PromotedCard == CardIndex;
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

    auto Body = [&](const TArray<FLine>& Lines, float Left, float LineY, const FEntry* Entry = nullptr)
    {
        const TConstArrayView<FCardLink> Links = Entry ? MakeConstArrayView(Entry->Ability->Links)
                                                       : TConstArrayView<FCardLink>();
        for (const auto& Line : Lines)
        {
            float Cursor = Left + Line.Indent;
            for (const auto& Run : Line.Runs)
            {
                DrawRun(Run, Links, Cursor, LineY, Size, LineH, Entry ? Entry->Key : INDEX_NONE);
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
        if (Key == SkillTip && SkillHeader > 0)
        {
            const float HeaderY = Y - SkillHeader * .5f;
            Text(TEXT("星级技能"), X + 46, HeaderY, 16, Gold);
            Box(X + 94, HeaderY, Width - (HandRules::Enabled ? 304 : 210), 1, Edge);
            if (HandRules::Enabled)
            {
                const float Left = X + Width - 200, ButtonH = Mobile ? 36 : 28;
                Frame(Left, HeaderY - ButtonH / 2, 88, ButtonH, RGB(0x372d4d), RGB(0xac8a49), 6);
                Text(TEXT("卡牌概率"), Left + 44, HeaderY, 15, Gold);
                Hit(Left - 3, HeaderY - SkillHeader / 2, 94, SkillHeader, A::CardOdds);
            }
            Text(FString::Printf(TEXT("已解锁  %d / 4"), C.Stars), X + Width - 55, HeaderY, 14, Dim);
        }

        const bool Open = H.Tip == Key && H.TipInlineLink == INDEX_NONE && !H.Comparing;
        if (Trait || Open || New)
            Frame(X, Y, Width, RowH, Open ? Raised : Deep, Open || New ? Gold : Edge, 5);
        else
        {
            Box(X,Y,Width,RowH,Active ? RGB(0x1b4251) : RGB(0x1c344c),3);
            if (Key != SkillTip)
                Box(X + Inset, Y, Width - 2 * Inset, 1, RGB(0x3c344e));
        }
        if (New)
            Unlock(X + 2, Y + 2, Width - 4, RowH - 4, Age, Trait);

        const auto& Ability = *Entry.Ability;
        const L NameInk = Active ? Green : LockedInk;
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
            Text(Ability.Name, Rule + Inset + NameWidth(Ability.Name) * .5f, Head, Heading, NameInk);
            if (Key == TraitTip + 1 && !Active && !Ability.Detail.IsEmpty())
                Text(TEXT("突破后解锁"), X + Width - Inset - (Mobile ? 30 : 37), Head, Mobile ? 12 : 14, LockedInk);
        }
        else
        {
            const float Mid = Y + (Mobile ? Padding + LineH * .5f : RowH * .5f);
            const float Star = Mobile ? 16 : 21;
            Art(Active ? TEXT("common/lobby/star") : TEXT("common/lobby/empty"), X + Inset - 2, Mid - Star * .5f, Star, Star);
            Text(FString::FromInt(Key - SkillTip + 1), X + Inset + Star + 4, Mid, Size, Active ? Gold : LockedInk);
            const float NameW = FMath::Min(NameWidth(Ability.Name), Column - NameX - 6);
            Text(Ability.Name, X + NameX + NameW * .5f, Mid, Heading, NameInk, NameW);
        }
        Body(Entry.Lines, X + (Trait ? Inset : SkillLeft), Y + Padding + (Trait ? TitleH : 0), &Entry);
    }
    if (!Bio.IsEmpty())
    {
        Y = OriginY + Top + Gap;
        Frame(X, Y, Width, 2 * Padding + TitleH + Bio.Num() * LineH, RGB(0x151b32), RGB(0x365178));
        Text(TEXT("兵种传记"), X + Inset + 34, Y + Padding + TitleH * .5f, 16, Blue);
        Body(Bio, X + Inset, Y + Padding + TitleH);
    }
    EndList();
}

float FPaint::DetailHeader(int32 CardIndex, float X, float Y, float Width, const FString& SummonDuration)
{
    TGuardValue<bool> Highlight(GoldNumbers, true);
    const auto& C = G.DeployUnit(CardIndex);
    const bool Summon = !G.IsPlayerCard(CardIndex);
    const float Top = Mobile ? 132 : 212, InfoW = Width * .48f, TitleX = X + InfoW * .5f;
    const float LabelW = InfoW - 14;
    const auto Form = Summon ? EUnitForm::Advanced : C.LobbyForm(H.InspectForm);
    const int32 Stars = Summon ? C.BattleStars(NeutralSide, Form) : C.Stars;
    const bool Advanced = Form == EUnitForm::Advanced;
    const bool Unlocked = Summon || C.Advanced;
    const bool Promoting = H.PromoteTime > 0 && H.PromotedCard == CardIndex;
    const float Age = H.PromotionDuration(C) - H.PromoteTime;
    DetailBackdrop(C, Form, X, Y, Width, Top);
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
        Unit(C, X + InfoW, Y + 9, ArtW, ArtH, EUnitView::Detail, Summon ? NeutralSide : 0, Form);
    Text(C.DisplayName(Form), TitleX, Y + Top * .21, Mobile ? 24 : 33,
         Advanced ? (Unlocked ? Gold : LockedInk) : Paper, LabelW, true);
    Text(FString::Printf(TEXT("%s   %s · %s"), RankName[C.Rank], *C.Race, *C.Job), TitleX, Y + Top * .43,
         Mobile ? 14 : 18, Grade[C.Rank], LabelW, true);
    StarRow(C, Unlocked, TitleX, Y + Top * .62, Mobile ? 21 : 28, Promoting ? Age : -1);
    if (Summon)
        NeutralJobLine(C, TEXT("中立 · ") + SummonDuration, TitleX, Y + Top * .855f, InfoW - 4, Paper);
    else if (Promoting)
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
    const auto Attack = C.Spec(Form).BasicAttackKind(Stars);
    // Numbers use dark ink on light paper. Restore gold numeric runs for skill descriptions.
    GoldNumbers = false;
    for (int32 K = 0; K < 9; ++K)
    {
        const int32 Key = StatKeys[K];
        const float Left = X + Cell * (K % 3), Pos = Y + (K / 3) * RowH, Mid = Pos + (RowH - 5) * .5;
        const bool Open = H.Tip == Key;
        PaperTile(Left,Pos,Cell-6,RowH-6,Open ? Hall::Brass : RGB(0xc99758),RGB(0xf6dfb0),1.5f);
        const TCHAR* StatArt[] = {TEXT("hp"), TEXT("atk"), TEXT("def"), TEXT("rate"), TEXT("reach"),
                                  TEXT("clock"), TEXT("crit"), TEXT("speed"), TEXT("know")};
        const float Icon = Mobile ? 16 : 22;
        Art((Key==8 && C.Flying) ? Hall::Job(7) : Key==2 && Attack!=EDamageKind::Physical
            ? FString(AttackIcon(Attack)) : FString(TEXT("common/lobby/"))+StatArt[K],Left+4,Mid-Icon*.5f,Icon,Icon);
        // Leave a gap before six-digit health values even at the minimum desktop font size.
        Text(StatLabels[Key], Left + (Mobile ? 35 : 49), Mid, Mobile ? 13 : 15, Hall::Ochre,
             Summon ? (Mobile ? 23 : 31) : 0);
        Text(StatText(Stat(C, Key, Form, Stars), Key), Left + Cell - (Mobile ? 30 : 42), Mid, Mobile ? 14 : 16, Hall::Brown,
             Mobile ? 42 : 62);
        Hit(Left, Pos, Cell - 6, RowH - 5, A::Tip, Key);
    }
    return Y + 3 * RowH + (Mobile ? 4 : 6);
}

void FPaint::Detail()
{
    TGuardValue<bool> Highlight(GoldNumbers, false);
    const auto& C = G.Cards[H.Inspect];
    float X = Mobile ? 983 : 1415, Y = Mobile ? 70 : 99, Width = W - X - 17;
    Board(X, Y, Width, B - Y - 14,true);
    X += 14;
    Width -= 28;
    Y = DetailHeader(H.Inspect, X, Y + 14, Width);
    const bool Adding = H.Pane == AZBattleHUD::AddCardPane;
    const bool InDeck = H.EditingDeck().Contains(H.Inspect);
    const bool ShowAction = InDeck ? !Adding : H.EditingDeck().Num() < DeckSize;
    const float ActionW = Mobile ? 62 : 92;
    const float By = B - (Mobile ? 72 : 87), Bw = (Width - 10 - (ShowAction ? ActionW + 10 : 0)) / 2;
    const float Gap = Mobile ? 8 : 12, AIHeight = Mobile ? 36 : 42;
    const float AIY = By - Gap - AIHeight;
    const bool HasCustomAI = G.Programs[0].Contains(C.Id);
    Button({}, X, AIY, Width, AIHeight, A::EditAI, int32(EAIEdit::Open), HasCustomAI);
    ColoredLine({{TEXT("AI  "), HasCustomAI ? Gold : Paper}, {H.AIEditor.Title(G, H.Inspect) + TEXT("    ›"), Hall::Cream}},
                X + Width * .5f, AIY + AIHeight * .5f, Mobile ? 15 : 17, Width - 9);
    GoldNumbers = true;
    AbilityList(H.Inspect, X, Y, Width, AIY-Y-Gap);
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
    const FString Change = Adding ? TEXT("取消")
                           : H.SwapCandidate != INDEX_NONE ? TEXT("对比换入")
                           : H.Pane == 1                ? TEXT("取消换卡")
                                                        : TEXT("替换卡牌");
    Button(Change, X + Bw + 10, By, Bw, Mobile ? 46 : 56, A::Detail, 0, true);
    if (ShowAction)
        Button(InDeck ? TEXT("下阵") : TEXT("上阵"), X + Width - ActionW, By, ActionW, Mobile ? 46 : 56,
               InDeck ? A::RemoveCard : A::AddCard, 0, false, Mobile ? 16 : 19);
}

#include "ZAIView.inl"

void FPaint::RangeDiagram(const FCardLink& Link, float X, float Y, float Width, float Grid)
{
    // One square per building cell. Markers show the result at cell centres, not an entire tile's hit state.
    const bool Round = Link.Shape == ESkillArea::Circle || Link.Shape == ESkillArea::Feet;
    const bool Ring = Link.Shape == ESkillArea::Ring;
    const bool HasImpact = Link.ImpactRadius > 0;
    const int32 Half = FMath::Clamp(FMath::CeilToInt(FMath::Max(Link.Radius, Link.ImpactRadius)), 1, 8);
    const int32 Count = 2 * Half + 1;
    const float Cell = Grid / Count, CX = X + Grid * .5f, CY = Y + Grid * .5f;
    const float R = FMath::Min(Grid * .5f, Link.Radius * Cell);
    const L Ice = RGB(0x6ac9ff), Fill = RGB(0x245591), Muted = RGB(0x889eb4);
    Box(X, Y, Grid, Grid, RGB(0x10283f), 5);
    if (Round)
    {
        Box(CX-R, CY-R, R*2, R*2, Ice, R);
        Box(CX-R+1.8f, CY-R+1.8f, R*2-3.6f, R*2-3.6f, Fill, R);
    }
    else
    {
        const float D = (Link.Radius + .5f) * Cell;
        Box(CX-D, CY-D, D*2, D*2, Fill, 4);
    }
    // The guaranteed centre hit illustrates the single-projectile footprint inside the aim area.
    const L Amber = RGB(0xffba4c);
    if (HasImpact)
    {
        const float D = Link.ImpactRadius * Cell;
        Box(CX-D, CY-D, D*2, D*2, Amber, D);
        if (D > 2) Box(CX-D+2, CY-D+2, D*2-4, D*2-4, RGB(0x76411c), D-2);
    }
    for (int32 I = 0; I <= Count; ++I)
    {
        Box(X+I*Cell-.5f, Y, 1, Grid, RGB(0x90badf,.48f));
        Box(X, Y+I*Cell-.5f, Grid, 1, RGB(0x90badf,.48f));
    }
    // Frame paints the outline under the entire fill. Keep the label on an opaque, dark cell.
    Frame(CX-Cell*.5f, CY-Cell*.5f, Cell, Cell, HasImpact ? RGB(0x914618) : Ring ? RGB(0x10283f) : RGB(0x285d86), HasImpact ? Amber : Ice, 2);
    auto Mark = [&](float PX, float PY, float Size, bool Inside, bool Hit)
    {
        Box(PX-Size, PY-Size, Size*2, Size*2, Hit ? Amber : Inside ? Ice : Muted, Size);
        if (!Inside) Box(PX-Size+1.5f,PY-Size+1.5f,Size*2-3,Size*2-3,RGB(0x10283f),Size);
        if (Size < 4) return;
        const float Q = Size*S*.5f;
        auto Stroke = [&](TArray<FVector2f> Points)
        {
            Draw::MakeLines(List, ++Z, Rect(PX,PY,1,1), MoveTemp(Points), ESlateDrawEffect::None,
                            Inside ? RGB(0x10283f) : Paper, true, FMath::Max(1.3f,Size*.22f)*S);
        };
        if (Inside)
            Stroke({{-Q,0},{-.25f*Q,.74f*Q},{Q,-.74f*Q}});
        else
        {
            Stroke({{-.72f*Q,-.72f*Q},{.72f*Q,.72f*Q}});
            Stroke({{.72f*Q,-.72f*Q},{-.72f*Q,.72f*Q}});
        }
    };
    const bool Label = Cell >= 50;
    for (int32 J=-Half; J<=Half; ++J)
        for (int32 I=-Half; I<=Half; ++I)
        {
            const bool Middle = I==0 && J==0;
            const bool Inside = Round ? I*I+J*J <= Link.Radius*Link.Radius :
                (!Ring || !Middle) && FMath::Max(FMath::Abs(I),FMath::Abs(J)) <= Link.Radius;
            const bool Hit = HasImpact && I*I+J*J <= Link.ImpactRadius*Link.ImpactRadius;
            Mark(CX+I*Cell, CY+J*Cell-(Middle && Label ? 7 : 0), FMath::Min(10.f,Cell*.2f), Inside || Hit, Hit);
        }
    const FString Center = H.Tip == BannerRangeTip ? TEXT("军旗") : Link.Self ? TEXT("自身") : TEXT("目标格");
    if (Label) Text(Center,CX,CY+Cell*.25f,14,Paper,Cell-6);
    const float Left = X+Grid+12, Space = Width-Grid-12, Mid = Left + Space*.5f;
    Text(Center + TEXT("为中心"),Mid,Y+Grid*.22f,17,Gold,Space);
    FString Facts, Note;
    if (!Link.Body.Split(TEXT("\n"),&Facts,&Note)) Facts = Link.Body;
    TArray<FString> Items;
    Facts.ParseIntoArray(Items,TEXT("    "),true);
    for (int32 I=0; I<Items.Num(); ++I)
        Text(Items[I],Mid,Y+Grid*(.60f+(I-(Items.Num()-1)*.5f)*.18f),16,
             HasImpact && I==2 ? Amber : HasImpact && I==1 ? Ice : Paper,Space);
}

void FPaint::Bubble(const FCard* Summon)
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
    auto CardForTip = [&]() -> const FCard&
    {
        if (Summon) return *Summon;
        return G.Cards[Inspection.Card != INDEX_NONE ? Inspection.Card
                        : H.Tip < 0 ? H.EditingDeck()[H.Slot] : H.Inspect];
    };
    FString Name, Body;
    const FCardLink* Diagram = nullptr;
    FString AbilityName;
    TConstArrayView<FCardLink> Links;
    TConstArrayView<FCardSpan> Spans;
    auto ShowLink = [&](const FCardLink& Link)
    {
        Name = Link.Title;
        Body = Link.Body;
        Links = Link.Children;
        Spans = Link.BodySpans;
        if (Link.Shape != ESkillArea::None)
        {
            Name = AbilityName.IsEmpty() ? TEXT("技能范围") : AbilityName + TEXT("   范围");
            if (Link.Shape == ESkillArea::Circle || Link.Shape == ESkillArea::Feet ||
                Link.Shape == ESkillArea::Square || Link.Shape == ESkillArea::Ring)
            {
                Diagram = &Link;
                FString Facts;
                if (!Link.Body.Split(TEXT("\n"),&Facts,&Body)) Body.Reset();
            }
        }
    };
    FCardLink BannerArea;
    if (H.Tip == BannerRangeTip)
    {
        const int32 Radius = G.ArmyBannerRules().Radius;
        AbilityName = TEXT("亡者王庭");
        BannerArea.Shape = ESkillArea::Square;
        BannerArea.Radius = Radius;
        BannerArea.Body = FString::Printf(TEXT("向四周延伸 %d 格"), Radius);
        ShowLink(BannerArea);
    }
    else if (TowerTip)
        ShowLink(*TowerTip);
    else if (const auto* Buff = G.Buffs.Find(H.Tip))
    {
        Name = Buff->Name;
        Body = Buff->Detail;
        if (EquipmentLinks.IsValidIndex(H.TipInlineLink) && EquipmentLinks[H.TipInlineLink].Id == H.Tip)
            Body = *EquipmentLinks[H.TipInlineLink].Detail;
    }
    else if (Key < TraitTip)
    {
        const auto& C = CardForTip();
        const auto& Prop = G.Properties[Key];
        const auto DisplayForm = Summon ? EUnitForm::Advanced : H.InBattle || H.Comparing ? EUnitForm::Standard : H.InspectForm;
        const int32 Stars = Summon ? C.BattleStars(NeutralSide, DisplayForm) : C.Stars;
        const FCardAbility* Rule = nullptr;
        FString Value;
        if (Key == 2)
        {
            const auto Attack = H.InBattle ? BattleAttack(C) :
                FAttackInfo{C.Spec(C.LobbyForm(DisplayForm)).BasicAttackKind(Stars),
                            StatText(Stat(C, Key, DisplayForm, Stars), Key), Paper};
            Value = Attack.Value;
            if (Attack.Kind == EDamageKind::Magic)
                Rule = &G.MagicAttackTip;
            else if (Attack.Kind == EDamageKind::Siege)
                Rule = &G.SiegeAttackTip;
        }
        else
        {
            Value = StatText(Stat(C, Key, DisplayForm, Stars), Key);
            if (Key == 8 && C.Flying)
                Rule = &G.Flight;
        }
        Name = Rule ? Rule->Name : Key == 2 ? FString(TEXT("物理攻击")) : Prop->GetStringField(TEXT("name"));
        Name += TEXT("    ") + Value;
        Body = Rule ? Rule->Detail : Prop->GetStringField(TEXT("desc"));
        if (Key == 8 && !C.Flying)
            Body += TEXT("  ·  陆地");
    }
    else
    {
        const auto& C = CardForTip();
        const int32 Side = Inspection.Soldier ? Inspection.Soldier->RosterSide() : H.MySide();
        const bool Unlocked = AbilityUnlocked(C, Key, Side, Summon ? EUnitForm::Advanced : Inspection.Form, Inspection.Stars);
        const bool IsSkill = Key >= SkillTip;
        const auto& Ability = AbilityForTip(C, Key);
        AbilityName = Ability.Name;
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
    if (H.Comparing && !TowerTip && H.Tip != BannerRangeTip)
        Name = CardForTip().DisplayName() + TEXT("  ·  ") + Name;
    // Copy the anchor before adding hit regions, which may reallocate H.Hits.
    FZHit Target = *Anchor;
    FZHit Parent = Target;
    if (HandBubbleBounds.bIsValid)
    {
        // Skill buttons span two columns. Position the tip beside the whole hand bubble.
        Parent.Min = HandBubbleBounds.Min;
        Parent.Max = HandBubbleBounds.Max;
    }
    if (TowerTip && H.InBattle)
    {
        // Use the whole inspector as the horizontal anchor, even when the word wraps to the right.
        Parent.Min = H.UnitDetails.Bounds.Min;
        Parent.Max = H.UnitDetails.Bounds.Max;
    }
    else if (EquipmentTextBottom > 0)
        Parent.Max.Y = EquipmentTextBottom;
    else if (H.TipInlineLink != INDEX_NONE)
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
        const float Grid = Diagram ? (Mobile ? 166.f : 196.f) : 0.f;
        const float Height = 67 + LineH * Lines.Num() + (Diagram ? Grid + 10 : 0);
        float X = FMath::Clamp(float((Target.Min.X + Target.Max.X - Width) * .5), 14.f, W - Width - 14);
        const float Below = Parent.Max.Y + 9, Above = Parent.Min.Y - Height - 9;
        const bool AboveSkills = H.Comparing && Key >= TraitTip;
        float Y = AboveSkills || Below + Height > B - 14 ? Above : Below;
        if (H.InBattle)
        {
            // Keep the first linked explanation in the same column, clear of the inspector and deck.
            const float Bottom = Mobile ? 625.f : 842.f;
            if (!Depth && TowerTip && Mobile && Above >= 60)
            {
                X = FMath::Clamp(float(Parent.Max.X) - Width, 14.f, W - Width - 14);
                Y = Above;
            }
            else if (Depth == 1 && (Below + Height <= Bottom || Above >= 60))
            {
                X = Parent.Min.X;
                Y = Below + Height <= Bottom ? Below : Above;
            }
            else
            {
                const float Gap = Depth ? 9 : 20;
                X = Parent.Min.X >= Width + Gap + 14 ? Parent.Min.X - Width - Gap :
                    FMath::Min(W - Width - 14, float(Parent.Max.X) + Gap);
                Y = (Target.Min.Y + Target.Max.Y - Height) * .5;
                if (HandBubbleBounds.bIsValid) Y = FMath::Min(Y, Bottom - Height);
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
        float Top = Y + 55;
        if (Diagram)
        {
            RangeDiagram(*Diagram, X+18, Top, Width-36, Grid);
            Top += Grid+10;
        }
        for (const auto& Line : Lines)
        {
            float Left = X + (Lines.Num() == 1 ? (Width - Line.Width) * .5f : 18.f);
            for (const auto& Run : Line.Runs)
            {
                DrawRun(Run, Links, Left, Top, Size, LineH);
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

void FPaint::StarRow(const FCard& C, bool ShowBadge, float Center, float Y, float Size, float Age, int32 Stars)
{
    if (Stars < 0) Stars = C.Stars;
    // Lobby previews keep the saved progress. Battlefield groups follow the spawned form.
    if (ShowBadge)
    {
        const float Width = Size * 4, Height = Size + 3;
        if (LobbyStyle()) Art(TEXT("common/lobby/advance"), Center - Size, Y - Height * .5f, Size*2, Height, false);
        else Art(TEXT("card_hd/icons/troop_advanced"), Center - Width * .5f, Y - Height * .5f, Width, Height);
        return;
    }
    for (int32 J = 0; J < 4; ++J)
    {
        const float X = Center + (J - 1.5f) * Size * 1.12f;
        const float T = Age - J * StarStepDelay;
        const bool NewStar = Age >= 0 && J == Stars - 1;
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
        else if (J < Stars && T > 0 && T < .32f)
            Scale += .35f * (EaseOut(Phase(T, .12f)) - EaseInOut(Phase(T - .12f, .2f)));

        // Draw the moving star in place of its static sprite.
        const float D = Size * Scale;
        if (D > 0)
            Art(J < Stars && (!NewStar || T > 0)
                ? (LobbyStyle() ? TEXT("common/lobby/star") : TEXT("card_hd/icons/star"))
                : (LobbyStyle() ? TEXT("common/lobby/empty") : TEXT("card_hd/icons/empty")),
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
        const float RayRotation = FMath::DegreesToRadians(-70.f) * FMath::Sin(T / 1.1f * HALF_PI);
        const float Fade = Phase(T, .2f) * FMath::Sin(Phase(1.1f - T, .9f) * HALF_PI);
        TArray<FSlateVertex> Verts;
        TArray<SlateIndex> Indices;
        Verts.Reserve(36);
        Indices.Reserve(36);
        for (int32 I = 0; I < 12; ++I)
        {
            const float Angle = I * PI / 6 + RayRotation;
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
    const FString Error = G.DeckError(H.ProposedDeck());
    const bool Valid = Error.IsEmpty();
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
        if (Key == 2 || Key == 8)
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
        Text(Error, Mid, Bottom - 24, 17, Red);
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

#include "ZTowerGuide.inl"

void FPaint::RaceLabel(int32 Id, float X, float Mid, float Width, L Ink)
{
    if (Id)
        Art(FString::Printf(TEXT("card_hd/icons/faction_%d"), Id), X, Mid - 13, 26, 26);
    else
        for (int32 I = 0; I < 3; ++I)
            Box(X + 2 + 4 * I, Mid - 8 + 6 * I, 22 - 8 * I, 3, Blue, 1.5f);
    Text(Id ? H.CandidateRaces.FindChecked(Id) : TEXT("全部种族"), X + (Width + 32) * .5f, Mid,
         Mobile ? 16 : 18, Ink, Width - 32);
}

void FPaint::CandidatePanel(float X, float Y, float Width, int32 Count)
{
    const bool AllCards = H.Pane == AZBattleHUD::AllCardsPane;
    const float Height = B - Y - 14, Mid = Y + 30;
    Board(X,Y,Width,Height);
    Box(X+15,Y+57,Width-30,2,Hall::Rim);
    Art(AllCards ? TEXT("common/lobby/book") : TEXT("common/lobby/stack"), X + 18, Mid - 14, 32, 32);
    Text(AllCards ? TEXT("所有卡牌") : H.Pane == AZBattleHUD::AddCardPane ? TEXT("选择上阵") :
         H.Pane == 1 ? TEXT("选择换入") : TEXT("备选卡牌"),
         X + 96, Mid + 2, Mobile ? 18 : 20, Gold, 86, true);

    float Left = X + (Mobile ? 142 : 154);
    auto FilterButton = [&](float ButtonW, A Action, int32 Id, bool Active, L Accent)
    {
        Hit(Left, Mid - 20, ButtonW, 40, Action, Id);
        const bool Hover = !H.RaceMenuOpen && H.Hits.Last().Contains(H.Pointer);
        Box(Left, Mid - 20, ButtonW, 40, Active ? Accent : Hover ? Paper : RGB(0x537698), 7);
        Gradient(Left + 2, Mid - 18, ButtonW - 4, 36,
                 Active ? RGB(0x225b79) : Hover ? RGB(0x285071) : RGB(0x213953), RGB(0x0e1a30), 5);
    };
    const float RaceW = Mobile ? 158 : 180;
    const bool Highlight = H.RaceMenuOpen || H.FilterRace;
    FilterButton(RaceW, A::RaceMenu, 0, Highlight, Blue);
    RaceLabel(H.FilterRace, Left + 11, Mid, RaceW - 53, Highlight ? Blue : Paper);
    const float Arrow = Left + RaceW - 20, Dy = H.RaceMenuOpen ? -3 : 3;
    Box(Arrow - 17, Mid - 11, 1.5f, 22, RGB(0x476e87));
    TArray<FVector2f> Chevron{{-6*S, -Dy*S}, {0, Dy*S}, {6*S, -Dy*S}};
    Draw::MakeLines(List, ++Z, Rect(Arrow, Mid, 1, 1), Chevron, ESlateDrawEffect::None, Blue, true, 2.5f*S);

    const float Gap = Mobile ? 12 : 18, TabW = Mobile ? 80 : 100;
    Box(Left + RaceW + Gap, Mid - 13, 1.5f, 26, RGB(0x507792));
    Left += RaceW + 2 * Gap;
    for (int32 I = 1; I <= 4; ++I)
    {
        const bool Active = H.FilterRank == I;
        FilterButton(TabW, A::Rank, I, Active, Grade[I]);
        Art(FString::Printf(TEXT("common/lobby/gem%d"), I), Left + (Mobile ? 7 : 12), Mid - 12, 24, 24);
        Text(RankName[I], Left + TabW * .65f, Mid, Mobile ? 15 : 17, Active ? Grade[I] : Paper, TabW - 40);
        Left += TabW + (Mobile ? 6 : 10);
    }
    if (!AllCards && H.Pane != AZBattleHUD::AddCardPane)
    {
        const bool Paged = Count > H.CandidatePageSize().X * H.CandidatePageSize().Y;
        const float Right = X + Width - (Paged ? (Mobile ? 118 : 152) : 14);
        Text(FString::Printf(TEXT("共 %d 张"), Count), Right - 43, Mid, Mobile ? 15 : 17, RGB(0xb1d4e6), 82);
    }
}

void FPaint::RaceMenu()
{
    const auto* ButtonHit = H.Hits.FindByPredicate([](const FZHit& Region) { return Region.Action == A::RaceMenu; });
    if (!ButtonHit)
        return;
    const float X = ButtonHit->Min.X, Y = ButtonHit->Max.Y + 5, Width = ButtonHit->Max.X - X;
    const float RowH = Mobile ? 50 : 46, Height = (1 + FMath::Min(5, H.CandidateRaces.Num())) * RowH;
    // Consume the closing tap even over a draggable card, a deck slot or another control.
    H.Hits.Reset();
    Hit(-W, -B, W * 3, B * 3, A::RaceMenu);
    Box(X - 5, Y - 2, Width + 10, Height + 22, RGB(0x05091b, .64f), 12);
    Frame(X, Y, Width, Height + 12, RGB(0x101f35), Blue, 8);
    Hit(X, Y, Width, Height + 12, A::None);
    auto Option = [&](int32 Id, float Top)
    {
        const bool Active = Id == H.FilterRace;
        Hit(X + 5, Top, Width - 12, RowH, A::Race, Id);
        const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
        if (Active || Hover)
            Box(X + 5, Top + 1, Width - 12, RowH - 2, Active ? RGB(0x205272) : RGB(0x203a55), 5);
        const float Mid = Top + RowH * .5f;
        RaceLabel(Id, X + 11, Mid, Width - 53, Active ? Blue : Paper);
        if (Active)
        {
            TArray<FVector2f> Tick{{-7*S, 0}, {-2*S, 5*S}, {7*S, -5*S}};
            Draw::MakeLines(List, ++Z, Rect(X + Width - 22, Mid, 1, 1), Tick, ESlateDrawEffect::None,
                            Blue, true, 2.5f*S);
        }
    };
    // Keep the reset option pinned. On open, scroll just enough to show the selected race.
    Option(0, Y + 6);
    auto& Scroll = H.RaceOptions;
    const float ListTop = Y + 6 + RowH, ListHeight = Height - RowH;
    if (!Scroll.Step && H.FilterRace)
    {
        float Bottom = RowH;
        for (const auto& Race : H.CandidateRaces)
        {
            if (Race.Key == H.FilterRace)
                break;
            Bottom += RowH;
        }
        Scroll.Offset = FMath::Max(0.f, Bottom - ListHeight);
    }
    BeginList(Scroll, X + 5, ListTop, Width - 12, ListHeight, RowH, H.CandidateRaces.Num() * RowH);
    float Top = ListTop - Scroll.Offset;
    for (const auto& Race : H.CandidateRaces)
    {
        if (Top + RowH > Scroll.Bounds.Min.Y && Top < Scroll.Bounds.Max.Y)
            Option(Race.Key, Top);
        Top += RowH;
    }
    EndList();
}

#include "ZLobby.inl"
#include "ZTitleFX.inl"

void FPaint::TitleLoading(float Mid, float Y, float Width)
{
    const float Progress = H.LobbyProgress();
    const float Left = Mid - Width * .5f;
    const bool Legion = H.TitleArt == EZTitleArt::Legion;
    Text(FString::Printf(TEXT("部队集结中  %d%%"), FMath::RoundToInt(Progress * 100)),
         Mid, Y - Width * .083f, Width * (Legion ? .073f : .089f), RGB(0xffedc0), Width, true,
         {1, 1}, Legion ? 2.f : 3.f);
    // The channel in bar.png runs from (108,342) to (2066,410) on a 2172 x 724 canvas.
    const float K = Width / 2172.f;
    const float BarY = Y + Width * .054f;
    Art(TEXT("common/title/sortie/bar"), Left, BarY - 376*K, Width, 724*K, false);
    const float X = Left + 108*K, Filled = 1958*K * Progress;
    Box(X, BarY - 34*K, Filled, 68*K, RGB(Legion ? 0x843319 : 0x146320));
    Box(X, BarY - 30*K, Filled, 51*K, RGB(Legion ? 0xd88b29 : 0x43ba20));
    Box(X, BarY - 26*K, Filled, 13*K, RGB(Legion ? 0xffde89 : 0xb7fc54));
    if (Filled > 10*K)
        Box(X + Filled - 10*K, BarY - 28*K, 10*K, 50*K, RGB(0xfaffab));
}

void FPaint::Title()
{
    const bool Legion = H.TitleArt == EZTitleArt::Legion;
    const bool Clash = H.TitleArt == EZTitleArt::Clash;
    const bool Sortie = H.TitleArt == EZTitleArt::Sortie;
    const bool Breach = H.TitleArt == EZTitleArt::Breach;
    const bool Dusk = H.TitleArt == EZTitleArt::Dusk;
    const bool Siege = H.TitleArt == EZTitleArt::Siege;
    const double Aspect = H.Screen.X / H.Screen.Y;
    const bool Tablet = Aspect < 1.74;
    const bool Ultrawide = Aspect >= 2.0;
    const bool CloseDuel = Siege && Aspect >= 1.60 && Aspect <= 1.81;
    const TCHAR* ScenePath = TEXT("common/title/duel");
    if (Legion)
        ScenePath = Tablet ? TEXT("common/title/legion/storm_tablet")
                  : Ultrawide ? TEXT("common/title/legion/storm_wide") : TEXT("common/title/legion/storm");
    else if (Clash)
        ScenePath = Tablet ? TEXT("common/title/clash/valley_tablet")
                  : Ultrawide ? TEXT("common/title/clash/valley_wide") : TEXT("common/title/clash/valley");
    else if (Sortie)
        ScenePath = Tablet ? TEXT("common/title/sortie/road_tablet")
                  : Ultrawide ? TEXT("common/title/sortie/road_wide") : TEXT("common/title/sortie/road");
    else if (Breach)
        ScenePath = Tablet ? TEXT("common/title/breach/gate_tablet")
                  : Ultrawide ? TEXT("common/title/breach/gate_wide") : TEXT("common/title/breach/gate");
    else if (Siege)
        ScenePath = Aspect < 1.60 ? TEXT("common/title/siege/duel_tablet")
                  : Aspect > 1.81 ? TEXT("common/title/siege/duel_wide") : TEXT("common/title/siege/duel");
    else if (Dusk)
        ScenePath = TEXT("common/title/dusk/duel");

    const FVector2D View = H.Screen / H.Ratio;
    const FVector2D Center = (H.Screen * .5 - H.Origin) / H.Ratio;
    Box(Center.X - View.X * .5, Center.Y - View.Y * .5, View.X, View.Y, Deep);
    if (auto* Scene = H.Image(ScenePath))
    {
        const FVector2D Size(Scene->GetSizeX(), Scene->GetSizeY());
        const FVector2D Cover = Size * (View / Size).GetMax();
        const float SceneX = Center.X - Cover.X * .5f;
        const float SceneY = Center.Y - Cover.Y * .5f;
        Art(ScenePath, SceneX, SceneY, Cover.X, Cover.Y, false);
        if (Clash)
            ClashAtmosphere(SceneX, SceneY, Cover.X, Cover.Y, Tablet ? 0 : Ultrawide ? 2 : 1);
    }

    // The valley uses the physical screen center even when the two safe-area insets differ.
    const float StageH = FMath::Clamp(float(View.Y / View.X) * W, B, W * .75f);
    float Mid = W * .5f, Rise = .28f, Drop = .335f, VersionDrop = .435f;
    float LogoW = StageH * .52f, Width = FMath::Min(W * .25f, StageH * .35f);
    if (Legion)
    {
        Mid = Center.X;
        // Leave a gap above the blade tips when the viewport crops the painted sky.
        LogoW = StageH * (Tablet ? .61f : Ultrawide ? .595f : .558f);
        Rise = Tablet && Aspect < 1.5 ? .31f : .355f;
        Width = FMath::Min(W * .325f, StageH * .45f);
        Drop = .373f;
        VersionDrop = .458f;
    }
    else if (Clash)
    {
        Mid = Center.X;
        LogoW = FMath::Min(W * .60f, StageH * .835f);
        Rise = Tablet ? .27f : .29f;
        Width = StageH * .355f;
        Drop = .372f;
        VersionDrop = .465f;
    }
    else if (Sortie || Breach)
    {
        const float OffsetX = Sortie ? (Ultrawide ? .345f : .361f) : (Tablet ? .345f : Ultrawide ? .337f : .357f);
        Mid = Center.X - View.X * OffsetX;
        LogoW = Sortie ? FMath::Min(float(View.X) * .255f, StageH * .55f)
                       : FMath::Min(float(View.X) * (Tablet ? .273f : .254f), StageH * .54f);
        Rise = Sortie ? .165f : .15f;
        Width = Sortie ? FMath::Min(float(View.X) * .196f, StageH * .365f)
                       : FMath::Min(float(View.X) * .188f, StageH * .36f);
        Drop = .125f;
    }
    else if (Dusk)
    {
        Width = FMath::Min(W * .32f, StageH * .46f);
        Drop = .36f;
    }
    else if (Siege)
    {
        LogoW = StageH * .69f;
        Rise = .34f;
        if (CloseDuel) Width = FMath::Min(W * .25f, StageH * .30f);
        Drop = CloseDuel ? .403f : .36f;
        VersionDrop = CloseDuel ? .475f : .435f;
    }
    const float LogoY = B * .5f - StageH * Rise;
    const bool Gilded = Legion || Dusk || Breach;
    const FString LogoPath = Gilded ? TEXT("common/title/legion/logo") : TEXT("common/title/clash/logo");
    if (auto* Logo = H.Image(LogoPath))
    {
        const float LogoH = LogoW * Logo->GetSizeY() / Logo->GetSizeX();
        const float X = Mid - LogoW * .5f, Y = LogoY - LogoH * .5f;
        if (!Gilded)
            ClashLogo(X, Y, LogoW, LogoH);
        else
            Art(LogoPath, X, Y, LogoW, LogoH, false);
    }
    else
        Text(DisplayGameTitle, Mid, LogoY, B * .08f, Gold, LogoW, true, {1, 1}, 3);

    const float Y = B * .5f + StageH * Drop;
    const bool RedButton = Legion || Dusk;
    const FString EnterPath = (Clash || Sortie) ? TEXT("common/title/sortie/enter")
                            : Breach ? TEXT("common/title/breach/enter")
                            : RedButton ? TEXT("common/title/dusk/enter") : TEXT("common/title/enter");
    // Exclude transparent margins from the hit box but keep extra room for touch.
    const float Height = Width * (RedButton ? (Mobile ? .225f : .18f) : Breach && !Mobile ? .26f : 1.f / 3);
    const float X = Mid - Width * .5f, Y0 = Y - Height * .5f;
    if (H.LoadingLobby())
        TitleLoading(Mid, Y, Width * 1.13f);
    else if (auto* Enter = H.Image(EnterPath))
    {
        Hit(X, Y0, Width, Height, A::Roster, AZBattleHUD::BattleLobby);
        const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
        const float Scale = H.PressingTitleButton() ? .94f : Hover ? 1.045f : 1.f;
        const float ArtW = Width * Scale, ArtH = ArtW * Enter->GetSizeY() / Enter->GetSizeX();
        Art(EnterPath, Mid - ArtW * .5f, Y - ArtH * .5f, ArtW, ArtH);
    }
    else
        Button(TEXT("进入游戏"), X, Y0, Width, Height, A::Roster, AZBattleHUD::BattleLobby, false, B * .05f, true);

    static const FString Version = GConfig->GetStr(TEXT("/Script/EngineSettings.GeneralProjectSettings"),
                                                   TEXT("ProjectVersion"), GGameIni);
    if (!Version.IsEmpty())
        Text(TEXT("v") + Version, Mid, B * .5f + StageH * VersionDrop, StageH * .021f,
             Clash ? RGB(0xffefcc) : Breach ? RGB(0xa4b2b1) : RedButton ? RGB(0xd6c7aa) : RGB(0xd3e5fb),
             Width, !Breach, {1, 1}, Clash ? 2.f : 1.f);
}

void FPaint::Lobby()
{
    const bool Home = H.Pane == AZBattleHUD::BattleLobby;
    const bool AllCards = H.Pane == AZBattleHUD::AllCardsPane || H.Pane == AZBattleHUD::AddCardPane;
    const auto& Deck = H.EditingDeck();
    const float K = W / 1920.f;
    const float X = 196*K, End = Mobile ? 970 : 1395, Y = Home ? 108*K : Mobile ? 65 : 99, Width = End-X;
    LobbyHeader(X,Home ? 89*K : Mobile ? 57 : 78);
    if (H.Pane == AZBattleHUD::EquipmentPane)
    {
        EquipmentCollection(X, Y, W - X - 16, B - Y - 16);
        return;
    }
    const bool ShowDeck = H.Pane == 0 || (!Mobile && H.Pane == 1);
    if (Home) Board(X,Y,Width,273*K);
    else if (ShowDeck) Board(X,Y,Width,Mobile ? B-Y-15 : 244);
    const float RowY=Home ? Y+43*K : Y+(ShowDeck ? 32 : 25);
    const float Start=Home ? X+30*K : X+20;
    const float UIK=Home ? K : .82f;
    Text(TEXT("我的卡组"),Start+57*UIK,RowY,26*UIK,Gold,114*UIK,true,{1,1},1.8f*UIK);
    for (int32 I=0; I<3; ++I)
        Button(FString::FromInt(I+1),Start+(133+54*I)*UIK,RowY-22*UIK,46*UIK,42*UIK,A::Preset,I,
               H.Preset==I,23*UIK);
    if (H.ActivePreset==H.Preset)
    {
        Art(TEXT("common/lobby/check"),Start+303*UIK,RowY-14*UIK,27*UIK,27*UIK);
        Text(TEXT("当前出战"),Start+379*UIK,RowY,20*UIK,Green,94*UIK,true);
    }
    else
        Button(TEXT("设为出战"),Start+302*UIK,RowY-21*UIK,137*UIK,42*UIK,A::SetActive,0,false,18*UIK,true);
    if (H.Pane == AZBattleHUD::BattleLobby)
    {
        BattleLobby(X, Y, Width);
        return;
    }
    if (H.Pane == AZBattleHUD::SpecialPane)
    {
        SpecialCollection(X, Y, W - X - 16);
        return;
    }
    if (H.Pane == 2)
    {
        TowerGuide(X, Y, W - X - 16);
        if (H.Tip) Bubble();
        return;
    }
    if (H.Pane == 1)
        Text(FString::Printf(TEXT("选择兵种替换 %d 号位 · %s"), H.Slot + 1, *G.Cards[Deck[H.Slot]].DisplayName()),
             X + (Mobile ? 535 : 700), Y + 25, 17, Gold, Mobile ? 259 : 530);
    else if (HandRules::Enabled && H.Pane == 0 && G.Cards.IsValidIndex(H.Inspect))
        DrawPreview(G.Cards[H.Inspect],X+406,Y+7,Width-434);
    if (ShowDeck)
    {
        const int32 Columns = Mobile ? FMath::DivideAndRoundUp(DeckSize, 2) : DeckSize;
        const float Gap = Mobile ? 11 : 12, Margin = Mobile ? 16 : 20;
        const float StripWidth = !Mobile && !HandRules::Enabled ? 1168 - X : Width;
        const float Step = (StripWidth - 2 * Margin + Gap) / Columns;
        const float CW = Step - Gap, CH = Mobile ? 257 : 163;
        for (int32 I = 0; I < DeckSize; ++I)
        {
            const float Lft = X + Margin + (I % Columns) * Step;
            const float Top = Mobile ? 129 + (I / Columns) * (CH + Gap) : 164;
            if (!Deck.IsValidIndex(I))
            {
                EmptyCardSlot(Lft, Top, CW, CH);
                continue;
            }
            Card(Deck[I], Lft, Top, CW, CH, H.Slot == I, ECardView::Deck, I);
            Hit(Lft, Top, CW, CH, A::Slot, I);
        }
        const float Tx = Mobile ? X : 1168, Ty = Mobile ? 675 : 134;
        if (!HandRules::Enabled)
        {
            Frame(Tx, Ty, Mobile ? 862 : 228, Mobile ? 61 : 181, Deep);
            Text(TEXT("防御塔"), Tx + 47, Ty + (Mobile ? 30 : 22), 16, Gold);
            int32 TileIndex = 0;
            for (auto& T : G.Towers)
                if (T->GetIntegerField(TEXT("level")) == 1)
                {
                    const float CellW = (Mobile ? Width - 106.f : 214.f) / FMath::Max(G.TowerRoutes.Num(), 1);
                    float Lft = Tx + (Mobile ? 99.f : 7.f) + TileIndex * CellW;
                    Art(TowerIcon(T), Lft, Ty + (Mobile ? 7 : 54), Mobile ? 40 : CellW-4, Mobile ? 46 : 63);
                    Text(T->GetStringField(TEXT("name")), Lft + (Mobile ? 75 : (CellW-4)*.5f), Ty + (Mobile ? 30 : 127), 15, Paper,
                         Mobile ? 67 : CellW-4);
                    ++TileIndex;
                }
            Hit(Tx, Ty, Mobile ? 862 : 228, Mobile ? 61 : 181, A::TowerList);
        }
        else if (Mobile)
            Text(H.DeckLimitText(), X + Width * .5f, Ty + 30, 17, Dim, Width - 40);
    }

    if (AllCards || H.Pane == 1 || (!Mobile && H.Pane == 0))
    {
        const FIntPoint PageSize = H.CandidatePageSize();
        const int32 Cols = PageSize.X, RowStep = Mobile ? 274 : AllCards ? 278 : 298;
        const float Y0 = Mobile ? 116 : AllCards ? 149 : 357, Step = (Width - 24) / Cols;
        const auto Ordered = H.CandidateCards();
        const int32 SelectedCard = H.SwapCandidate != INDEX_NONE ? H.SwapCandidate : H.Inspect;
        CandidatePanel(X, Y0, Width, Ordered.Num());
        if (AllCards)
            Text(FString::Printf(TEXT("%d / %d 张"), Ordered.Num(), G.PlayerCardCount), End - 64, Y + 25, 17, Dim);
        auto& Scroll = H.Candidates;
        const int32 Rows = FMath::DivideAndRoundUp(Ordered.Num(), Cols);
        const int32 ViewHeight = RowStep * PageSize.Y;
        const float ListTop = Y0 + 62;
        BeginList(Scroll, X + 6, ListTop, Width - 16, ViewHeight, RowStep * .25f, Rows * RowStep);
        if (Ordered.IsEmpty())
            Text(TEXT("暂无符合条件的卡牌"), X + Width * .5f, ListTop + ViewHeight * .5f, 20, Dim);
        for (int32 J = 0; J < Ordered.Num(); ++J)
        {
            const float YY = ListTop + 6 + J / Cols * RowStep - Scroll.Offset;
            const float CW = Step - 16, CH = RowStep - (Mobile ? 16 : 21);
            if (YY + CH + 6 <= Scroll.Bounds.Min.Y || YY - 6 >= Scroll.Bounds.Max.Y)
                continue;
            const float XX = X + 18 + J % Cols * Step;
            const int32 Id = Ordered[J];
            const bool InDeck = Deck.Contains(Id);
            // A second copy of a desktop deck card shares its selection, but only the slot plays promotion effects.
            Card(Id, XX, YY, CW, CH, Id == SelectedCard, InDeck && ShowDeck ? ECardView::DeckCopy : ECardView::Candidate,
                 INDEX_NONE, InDeck);
            Hit(XX, YY, CW, CH, A::Choose, Id);
        }
        EndList();
        if (Scroll.MaxOffset > 0)
        {
            // The last jump may overlap the previous page to keep all visible rows filled.
            const int32 Pages = FMath::DivideAndRoundUp(Rows, PageSize.Y);
            const int32 TopRow = FMath::RoundToInt(Scroll.Offset / RowStep);
            const int32 Page = TopRow == Rows - PageSize.Y ? Pages - 1 : TopRow / PageSize.Y;
            const float PageW = Mobile ? 98 : 125;
            Button(FString::Printf(TEXT("%d / %d    ›"), Page + 1, Pages), End - PageW - 14, Y0 + 10, PageW, 40,
                   A::More, (Page + 1) % Pages * ViewHeight);
        }
        if (AllCards && Mobile)
            Text(FString::Printf(TEXT("已上阵 %d/%d  ·  至少 %d 张"), Deck.Num(), DeckSize, MinDeckSize),
                 X + Width * .67f, Y + 25, 16, Dim, 245);
        else if (!Mobile)
            Text(H.DeckLimitText(), X + (AllCards ? Width * .61f : Width * .5f), AllCards ? Y + 25 : 1030,
                 17, Dim, AllCards ? Width - 550 : Width - 40);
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
    BuildingFlag(Center.X - (NameWidth + Prefix) * .5f, Center.Y, Enemy, Unit);
}

void FPaint::BuildingFlag(float X, float Y, bool Enemy, float Unit)
{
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

void FPaint::CampStatus(FVector2D Foot, int32 Cell, float Width)
{
    const auto& T = G.Tiles[Cell];
    const auto& Card = G.Cards[T.Card];
    const auto Form = T.CampForm();
    const bool Advanced = Form == EUnitForm::Advanced;
    const bool Temporary = T.TemporaryCamp();
    const float Scale = FMath::Min(Mobile ? 1.1f : 1.f, Width / 88.f);
    const float Left = Foot.X - 44 * Scale;
    const float Y = Foot.Y;
    // Keep the camp's identity and form on one line, even on a crowded row.
    Frame(Left, Y - 11 * Scale, 88 * Scale, 22 * Scale, RGB(0x151124, .85f),
          Cell == H.Selected ? Gold : Deep, 7 * Scale);
    BuildingFlag(Left + 4 * Scale, Y, T.Side != 0, Scale);
    const auto* Motion = Card.Motion(T.Side, Form);
    const FString Icon = Temporary && !G.IsPlayerCard(T.Card) ? G.HandConfig.Specials[T.CampRule].Icon :
                         Motion ? Motion->Poses[0][0].Key : BattleIdle(Card.Portrait(false, T.Side, Form), 0);
    // Light backing keeps dark silhouettes legible at the smallest zoom.
    Box(Left + 19.5f * Scale, Y - 9.5f * Scale, 19 * Scale, 19 * Scale,
        T.Side ? RGB(0xe8a8b7) : RGB(0x98c9ed), 9.5f * Scale);
    Art(Icon, Left + 19 * Scale, Y - 10 * Scale, 20 * Scale, 20 * Scale);
    StarRow(Card, Advanced, Left + 62 * Scale, Y, 10 * Scale, -1,
            Temporary ? T.CampStars : Card.BattleStars(T.Side, Form));
    if (H.ChoosingSite || (!Temporary && T.Side != H.MySide())) return;

    const FVector2D Center = Foot + FVector2D(0, 21 * Scale);
    const float FontSize = (Mobile ? 14.f : 12.f) * Scale;
    const float Gap = 3.f * Scale;
    if (Temporary)
    {
        if (G.CampBuilding(T)) return;
        const auto& Spec = Card.Spec(Form);
        const int32 Age = G.Tick - G.CampStart(T);
        const int32 Interval = Spec.SpawnTicks();
        const int32 Seconds = (G.CampEnd(T, Spec) - G.Tick + BattleTime::Hz - 1) / BattleTime::Hz;
        const float Radius = 8.5f * Scale;
        L Tint = Gold;
        const auto& Play = G.Hands[T.Side].LastSpecial;
        if (T.CampRefreshedUntil != INDEX_NONE && Play.Hits &&
            G.HandConfig.Specials[Play.Special].Effect == ESpecialEffect::RefreshBuildings)
        {
            const float Time = (G.Tick - Play.Tick) * BattleTime::Seconds + H.Accumulator;
            Tint = FMath::Lerp(Green, Gold, Phase(Time, .8f));
            Sparks(Center.X, Center.Y, 24 * Scale, 10 * Scale, Time, 6, true, {.55f, 3 * Scale, 5});
        }
        const float Digits = Text(FString::FromInt(Seconds), Center.X, Center.Y, FontSize, Tint, 0, true);
        const float OffsetX = Digits * .5f + Gap + Radius;
        Art(TEXT("card_hd/icons/property_9"), Center.X - OffsetX - Radius, Center.Y - Radius, 2 * Radius, 2 * Radius);
        ProgressDial(Center + FVector2D(OffsetX, 0), Radius,
            Phase(Age % Interval + H.Accumulator * BattleTime::Hz, Interval), Blue, Deep);
        return;
    }
    const int32 Alive = CampCounts[Cell];
    const bool Full = Alive >= Card.Cap;
    const float Spawn = float(Card.Spec(Form).Spawn);
    const bool Counting = !Full && G.Tick >= 0 && T.Timer < Spawn;
    const float Radius = 9.f * Scale;
    // Center the count and dial as one line, using the rendered text width.
    const float X = Center.X - (Counting ? Radius + Gap * .5f : 0.f);
    const float CountWidth = Text(FString::Printf(TEXT("%d/%d"), Alive, Card.Cap), X, Center.Y, FontSize,
                                  Full ? Gold : Blue, 0, true);
    if (Counting)
        ProgressDial(Center + FVector2D((CountWidth + Gap) * .5f, 0), Radius,
                     Phase(float(T.Timer) + H.Accumulator, Spawn), RGB(0xe8a531), Deep);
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

void FPaint::TowerSale(FVector2D Center, float Scale, int32 Amount, float Age)
{
    constexpr float Life = FTowerSale::LifetimeMs * .001f;
    if (Age < 0 || Age >= Life) return;

    // Stagger the tosses and turn each coin edge-on during its flight.
    struct FToss { float Delay, Travel, Height, Duration, Size; };
    constexpr FToss Coins[] = {
        {0, -78, 40, .56f, 22}, {.03f, 76, 36, .55f, 23},
        {.04f, -41, 65, .69f, 25}, {.08f, 39, 59, .66f, 24}, {.12f, 3, 39, .61f, 28}
    };
    // Keep the toss between the price badges as the camera settles into construction view.
    const float Build = H.Table->BuildAmount();
    const float Base = Center.Y - FMath::Lerp(18.f, 24.f, Build) * Scale;
    const float Rise = FMath::Lerp(1.f, .3f, Build) * Scale;
    const float CoinScale = FMath::Lerp(1.f, .78f, Build) * Scale;
    for (const auto& Coin : Coins)
    {
        const float T = (Age - Coin.Delay) / Coin.Duration;
        if (T < 0 || T >= 1) continue;
        const float X = Center.X + Coin.Travel * T * Scale;
        const float Y = Base - Coin.Height * 4 * T * (1 - T) * Rise;
        const float Fade = Phase(1 - T, .32f);
        const float Height = Coin.Size * CoinScale * (.55f + .45f * EaseOut(Phase(T, .2f))) * (.6f + .4f * Fade);
        const float Width = Height * (.22f + .78f * FMath::Abs(FMath::Cos(UE_TWO_PI * T)));
        Art(TEXT("card_hd/icons/coin"), X - Width / 2, Y - Height / 2, Width, Height, false,
            L(1, 1, 1, Fade), Coin.Travel * .006f * T);
    }
    Sparks(Center.X, Base, 72 * Scale, 34 * Rise, Age, 8, true, {.48f, 3 * CoinScale, 38 * Rise});

    const float Pop = .6f + .58f * EaseOut(Phase(Age, .13f)) - .18f * EaseInOut(Phase(Age - .13f, .14f));
    const float Lift = 27 + 62 * EaseOut(Phase(Age, .34f)) + 29 * Age / Life;
    const float X = FMath::Clamp(Center.X, 52., BoardBounds(H).Max.X - 52);
    const bool UnderNotice = H.NoticeTime > 0 && FMath::Abs(X - W / 2) < 282;
    const float Y = FMath::Max(UnderNotice ? BattleNoticeY() + 52 : 130.f, Base - Lift * Scale);
    const float Size = Pop * Scale * .65f;
    Text(FString::Printf(TEXT("+%d"), Amount), X, Y, 48, RGB(0xffe354, Phase(Life - Age, .32f)),
         140, true, FVector2f(Size, Size), 3.5f);
}

void FPaint::LifeThread(FVector2D From, FVector2D To, int32 NowMs)
{
    // Bow out to the side when the soldiers line up vertically. The pulse follows battle time.
    const FVector2D Span = To - From;
    const double Length = Span.Size();
    const float PhaseTime = (NowMs % 1400) / 1400.f;
    const float Pulse = .5f + .5f * FMath::Cos(PhaseTime * UE_TWO_PI * 2);
    const double Lift = FMath::Clamp(Length * .28, 33., 48.) + Pulse * 3;
    const FVector2D Normal = Length > 1 ? FVector2D(Span.Y, -Span.X) / Length : FVector2D(0, -1);
    const FVector2D Bow = Normal * (Span.X < 0 ? -Lift : Lift);
    const auto Point = [&](double T) { return From + Span * T + Bow * (4 * T * (1 - T)); };
    const L Crimson = RGB(0xff162f), EdgeColor = RGB(0x640823);
    constexpr int32 Steps = 32;
    TArray<FVector2f> Path;
    TArray<L> Light;
    Path.Reserve(Steps + 1);
    Light.Reserve(Steps + 1);
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        Path.Add(FVector2f(Offset + Point(T) * S));
        const float D = FMath::Min(FMath::Abs(T - PhaseTime), FMath::Abs(T - (1 - PhaseTime)));
        Light.Add(FMath::Lerp(Crimson, RGB(0xffead0), FMath::Max(0.f, 1.f - D * 8)));
    }
    constexpr auto Effects = ESlateDrawEffect::NoPixelSnapping;
    const auto Geometry = Geo.ToPaintGeometry();
    Draw::MakeLines(List, ++Z, Geometry, Path, Effects, Crimson.CopyWithNewOpacity(.25f), true, (9 + Pulse * 2) * S);
    Draw::MakeLines(List, ++Z, Geometry, Path, Effects, EdgeColor, true, 5 * S);
    Draw::MakeLines(List, ++Z, Geometry, MoveTemp(Path), Light, Effects, L::White, true, 3 * S);
    for (const FVector2D P : {From, To})
    {
        const float R = 8 + 3 * Pulse;
        Box(P.X - R, P.Y - R, 2 * R, 2 * R, Crimson.CopyWithNewOpacity(.38f), R);
        Frame(P.X - 5, P.Y - 5, 10, 10, Crimson, EdgeColor, 5);
        Box(P.X - 2, P.Y - 2, 4, 4, RGB(0xffedd9), 2);
    }
}

void FPaint::Overlay()
{
    auto& Table = *H.Table;
    auto Project = [&](FVector Position) { return (Table.ProjectAt(Position) - H.Origin) / H.Ratio; };
    const auto Bounds = BoardBounds(H);
    FBox2D AttackBounds(ForceInit), SkillBounds(ForceInit);
    auto Visible = [&](FVector2D P) { return Bounds.IsInside(P); };
    auto Bar = [&](FVector2D Point, float Width, float Ratio, bool Enemy)
    {
        if (!Visible(Point))
            return;
        Box(Point.X - Width / 2 - 1, Point.Y - 3, Width + 2, 7, Deep, 1);
        Box(Point.X - Width / 2, Point.Y - 2, Width * FMath::Clamp(Ratio, 0.f, 1.f), 4, Enemy ? Red : Blue);
    };
    // Use the combat grid for both placement and selection, including clipped map edges.
    auto DrawRanges = [&](int32 Source, int32 Side, float Range, int32 SkillRadius, bool Beam = false)
    {
        const auto AttackColor = Beam ? RGB(0xffb054) : Side ? Red : Blue;
        auto Outline = [&](bool IsSkill)
        {
            auto Covers = [&](int32 Cell)
            {
                if (IsSkill) return G.Distance(Source, Cell) <= SkillRadius;
                return Beam ? G.LaserCovers(Source, Cell) : G.Distance(Source, Cell) <= Range;
            };
            const int32 Rim = PlacementTower ? ++Z : Z;
            const int32 Layer = ++Z;
            const float Thickness = PlacementTower ? 2.6f : IsSkill ? 2.5f : 1.7f;
            const L Tint = IsSkill ? Gold : AttackColor.CopyWithNewOpacity(PlacementTower ? 1.f : .9f);
            auto Stroke = [&](int32 Depth, FVector2f Start, FVector2f End, L Color, float Width)
            {
                // Dashes keep both boundaries visible where they share a map edge.
                if (IsSkill)
                    Draw::MakeDashedLines(List, Depth, Geo.ToPaintGeometry(), TArray<FVector2f>{Start, End},
                        ESlateDrawEffect::None, Color, Width, FMath::Max(5.f, 8.f * Pixels));
                else
                    Draw::MakeLines(List, Depth, Geo.ToPaintGeometry(), TArray<FVector2f>{Start, End},
                        ESlateDrawEffect::None, Color, true, Width);
            };
            auto Segment = [&](FVector A, FVector B)
            {
                const auto P1 = Project(A), P2 = Project(B);
                auto& Boundary = IsSkill ? SkillBounds : AttackBounds;
                Boundary += P1;
                Boundary += P2;
                const FVector2f Start(Offset + P1 * S), End(Offset + P2 * S);
                if (PlacementTower) Stroke(Rim, Start, End, Deep.CopyWithNewOpacity(.65f), Thickness + 2.f);
                Stroke(Layer, Start, End, Tint, Thickness);
            };
            if (G.RTS() && (!Beam || IsSkill))
            {
                const double Radius = Table.StepX() * (IsSkill ? (SkillRadius ? SkillRadius : float(G.TargetRadius)) : Range);
                const auto Center = Table.Centers[Source];
                auto RimPoint = [&](int32 K)
                {
                    const double Angle = K * UE_TWO_PI / 96.;
                    return Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius;
                };
                for (int32 K=0; K<96; ++K) Segment(RimPoint(K),RimPoint(K+1));
                return;
            }
            for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
            {
                if (!Covers(Cell)) continue;
                const FVector Center = Table.Centers[Cell];
                for (int32 K = 0; K < Table.SideCount(); ++K)
                {
                    const auto V1 = Table.Corner(K), V2 = Table.Corner((K+1)%Table.SideCount());
                    const auto Across = Center + V1 + V2;
                    if (G.Tiles[Cell].Adjacent.ContainsByPredicate([&](int32 N)
                        { return (Table.Centers[N] - Across).SizeSquared2D() < 1 && Covers(N); }))
                        continue;
                    Segment(Center+V1,Center+V2);
                }
            }
        };
        Outline(false);
        if (SkillRadius >= 0) Outline(true);
    };
    if (PlacementTower)
    {
        if (G.Tiles.IsValidIndex(PlacementTower->Cell))
            DrawRanges(PlacementTower->Cell, H.MySide(), PlacementTower->Attack, PlacementTower->Aura);
    }
    else if (G.Tiles.IsValidIndex(H.Selected))
    {
        const auto& T = G.Tiles[H.Selected];
        if (T.Site == ESite::Tower)
        {
            const auto* Guard = G.TowerGuard(T);
            const float Range = Guard ? float(G.AttackRange(*Guard)) : G.Towers[T.Tower]->GetNumberField(TEXT("range"));
            if (T.Ship()) DrawRanges(H.Selected, T.Side, G.ShipRules(T).Range, INDEX_NONE);
            else DrawRanges(H.Selected, T.Side, Range, TowerUI::SkillRange(G, T).Radius, G.TowerStats[T.Tower].Skill(3024) != nullptr);
        }
        else if (T.Site == ESite::Castle)
            DrawRanges(H.Selected, T.Side, G.Data->GetObjectField(TEXT("castle"))->GetNumberField(TEXT("range")), INDEX_NONE);
    }
    const int32 NowMs = G.Tick * BattleTime::Ms + FMath::RoundToInt(H.Accumulator * 1000);
    double TowerPanelBottom = Bounds.Max.Y;
    // A staggered rear camp's badge can cover a scale pan in the overhead view.
    TArray<FBox2D, TInlineAllocator<4>> Hearts;
    if (Table.bTopDown)
        for (const auto& Site : Table.Buildings)
        {
            const auto& Tile = G.Tiles[Site.Id];
            if (Tile.Site != ESite::Camp || G.Cards[Tile.Card].Id != 2012) continue;
            const auto Base = Project(Site.Foot);
            const double Pixel = (Base.Y - Project(Site.Head).Y) / 248.;
            for (const auto& Gem : ArbiterHearts)
            {
                const auto Center = Base + FVector2D((Gem.X - 128) * (Tile.Side ? -1 : 1), Gem.Y - 248) * Pixel;
                const FVector2D Radius(17 * Pixel, 14 * Pixel);
                Hearts.Emplace(Center - Radius, Center + Radius);
            }
        }
    for (auto& Item : Table.Buildings)
    {
        auto& T = G.Tiles[Item.Id];
        auto Foot = Project(Item.Foot);
        if (!Visible(Foot))
            continue;
        const bool Camp = T.Site == ESite::Camp;
        const float Width = FMath::Clamp(Table.ScaleAt(Item.Foot) / H.Ratio * 96, 51.f, 104.f);
        auto Badge = Foot;
        if (Camp && !Hearts.IsEmpty())
        {
            const float Scale = FMath::Min(Mobile ? 1.1f : 1.f, Width / 88.f);
            const auto CoversHeart = [&](FVector2D P)
            {
                const FBox2D Rect(P - FVector2D(44, 11) * Scale, P + FVector2D(44, 30) * Scale);
                return Hearts.ContainsByPredicate([&](const FBox2D& Gem) { return Rect.Intersect(Gem); });
            };
            const auto Above = Project(Item.Head) - FVector2D(0, 36 * Scale);
            if (CoversHeart(Foot) && Above.Y - 11 * Scale > Bounds.Min.Y && !CoversHeart(Above))
                Badge = Above;
        }
        if (H.ChoosingSite)
        {
            if (Camp)
            {
                CampStatus(Badge, Item.Id, Width);
                continue;
            }
            FString Label = SiteName(G, T, H.MySide());
            if (T.Site == ESite::Mine && T.Level > 1)
                Label += FString::Printf(TEXT(" Lv%d"), T.Level);
            BuildingLabel(Foot, Label, T.Side != 0, 13, 78, Item.Id == H.Selected ? Gold : Paper);
            continue;
        }
        bool Castle = T.Site == ESite::Castle, Compact = H.Overview && !Castle;
        auto Top = Project(Item.Head);
        if (const auto* Guard = G.TowerGuard(T))
        {
            const float Body = G.Cards[Guard->Card].BattleScale(T.Side, Guard->Form);
            Top = Project(Item.Head + (Item.Head - Item.Foot) * (.57 * Body));
        }
        // During emergence the top HUD still shows both castle bars. Keep the
        // local duplicate and income numbers out of the soldiers' flight path.
        const bool ExitOpen = Castle && G.Teleports.ContainsByPredicate([&](const FTeleport& Event)
        {
            const int32 Age = NowMs - Event.Tick * BattleTime::Ms;
            return Event.GateHome == Item.Id && Age >= HomeGate::ExitStart && Age < HomeGate::ExitEnd;
        });
        const ETowerPhase Beam = T.Site == ESite::Tower ? G.LaserPhase(Item.Id) : ETowerPhase::Idle;
        const bool Building = G.SiteBuilding(T);
        const bool Cycling = Building || Beam != ETowerPhase::Idle;
        if (Building) Top.Y -= 5;
        // Leave space for the sale panel's pointer above the progress and health bars.
        if (Item.Id == H.Selected && T.Site == ESite::Tower && (Building || T.HP < T.MaxHP))
            TowerPanelBottom = Top.Y - (Cycling ? 30 : 20);
        if (!ExitOpen && (Castle || Building || T.HP + Item.PendingDamage < T.MaxHP))
            Bar(Top - FVector2D(0, Cycling ? 10 : 0), Castle ? 63 : 40, (float(T.HP) + Item.PendingDamage) / float(T.MaxHP), T.Side == 1);
        if (Cycling && Visible(Top))
        {
            const float Progress = Building ? G.SiteBuildProgress(T, H.Accumulator) : G.LaserProgress(Item.Id);
            const float Fraction = Beam == ETowerPhase::Firing ? 1.f - Progress : Progress;
            const float Span = FMath::Clamp(Width * .82f, 48.f, 78.f);
            const float Left = Top.X - Span * .5f;
            const L Ink = Building || Beam == ETowerPhase::Charging ? RGB(0xffcd50) :
                          Beam == ETowerPhase::Firing ? RGB(0xff644a) : RGB(0x84b7dd);
            Box(Left - 2, Top.Y - 5, Span + 4, 10, RGB(0x090c17), 3);
            Box(Left, Top.Y - 3, Span, 6, RGB(0x3d3a49), 2);
            Box(Left, Top.Y - 3, Span * Fraction, 6, Ink, 2);
            if (Fraction * Span > 2)
                Box(Left + Span * Fraction - 2, Top.Y - 3, 2, 6, Paper);
            if (const TCHAR* Label = LaserCountdownLabel(Beam); !Building && Label && (!Compact || Item.Id == H.Selected))
                Text(FString::Printf(TEXT("%s %.1fs"), Label,
                     G.LaserRemaining(Item.Id) * BattleTime::Step), Top.X, Top.Y - 23, Mobile ? 14 : 13, Ink, 86, true);
        }
        if (G.IsPortal(H.MySide(), Item.Id) && Visible(Top))
        {
            const int32 Left = T.TowerState.ReadyAt[0] - G.Tick;
            const bool Chosen = H.Match->PortalPick.Gate == T.TowerState.SaleToken;
            const float Mid = Top.Y - (T.HP < T.MaxHP ? 17 : 6);
            Box(Top.X - 26, Mid - 10, 52, 20, RGB(0x102035,.94f), 7);
            Text(Left > 0 ? FString::Printf(TEXT("%.1fs"), Left * BattleTime::Step) :
                 FString::Printf(TEXT("%d/%d"), G.PortalSlots(T.Side, Item.Id), G.TowerStats[T.Tower].PortalCapacity()),
                 Top.X, Mid, 14, Chosen ? Gold : Left > 0 ? Paper : Green, 48);
            if (Item.Id == H.Selected) TowerPanelBottom = Mid - 12;
        }
        if (T.Side == H.MySide() && T.Income > 0)
        {
            ProgressDial(Foot + FVector2D(0, Compact && Item.Id != H.Selected ? 0 : 21), Mobile ? 12.f : 11.f,
                         IncomeProgress(T), RGB(0x181326), RGB(0x78541e));
            if (T.PaidTick != INDEX_NONE && G.Tick - T.PaidTick < BattleTime::FromTenths(8))
                FloatingNumber(ExitOpen ? Foot + FVector2D(58, 29) : (Foot + Top) * .5 - FVector2D(0, 12),
                               FString::Printf(TEXT("+%d"), T.PaidGold),
                               (G.Tick - T.PaidTick) * BattleTime::Seconds + H.Accumulator, RGB(0xffd84a), false);
        }
        if (!Compact || Item.Id == H.Selected)
        {
            if (Camp)
                CampStatus(Badge, Item.Id, Width);
            else
            {
                FString Label = SiteName(G, T, H.MySide());
                if (T.Level > 1)
                    Label += FString::Printf(TEXT(" Lv%d"), T.Level);
                BuildingLabel(Foot, Label, T.Side != 0, Mobile ? 15 : 14, Width, Item.Id == H.Selected ? Gold : Paper);
            }
        }
        // Keep the tile tappable while the building rises from the ground.
        const auto Center = Project(Table.Centers[Item.Id]);
        if (Visible(Center))
        {
            const float Radius = FMath::Clamp(21.f * Table.ScaleAt(Item.Foot) / H.Ratio, 9.f, 21.f);
            Hit(Center.X - Radius, Center.Y - Radius, Radius * 2, Radius * 2, A::Select, Item.Id);
        }
        if (T.Ship() && Foot.Y > Top.Y)
        {
            const float Height = Foot.Y - Top.Y;
            // Cover the full broadside, leaving transparent space beside the masts available to the map.
            Hit(Foot.X - Height*.93f, Foot.Y - Height*.39f, Height*1.86f, Height*.39f, A::Select, Item.Id);
            Hit(Foot.X - Height*.56f, Foot.Y - Height*.73f, Height*1.12f, Height*.34f, A::Select, Item.Id);
            Hit(Foot.X - Height*.23f, Top.Y, Height*.46f, Height*.27f, A::Select, Item.Id);
        }
        else if (Foot.Y > Top.Y)
            Hit(Foot.X - 21, Top.Y + 8, 42, Foot.Y - Top.Y, A::Select, Item.Id);
    }
    // Keep the final number for the first flash of the blast, without extending the debuff.
    TSet<int32, DefaultKeyFuncs<int32>, TInlineSetAllocator<4>> Detonating;
    for (const auto& Hit : G.Impacts)
        if (Hit.MageHit == EMageHit::YomiBlast && NowMs >= Hit.ContactMs() && NowMs - Hit.ContactMs() < 230)
            Detonating.Add(Hit.Target);
    const auto* FireRule = Detonating.IsEmpty() ? nullptr :
        G.Cards.FindByPredicate([](const FCard& C) { return C.Oni.Enabled(); });
    const auto* FireBadge = G.Buffs.Find(111);
    TMap<int32, FVector2D, TInlineSetAllocator<16>> AboveBuffs;
    struct FStatusAnchor
    {
        const FUnitLabel* Label;
        FVector2D Top;
        int32 Stacks;
        bool Burst;
        int32 Souls;
    };
    TArray<FStatusAnchor, TInlineAllocator<64>> Heads;
    int32 FireCount = 0;
    for (const auto& Item : Table.Units)
    {
        const auto Top = Project(Item.StatusHead);
        if (!Visible(Top))
            continue;
        const auto& U = G.Army[Item.Id];
        if (U.TeleportedAt >= 0 && G.Teleports.ContainsByPredicate([&](const FTeleport& Event)
        {
            return Event.Gate >= 0 && Event.Target == U.Serial && Event.Tick == U.TeleportedAt &&
                   HomeGate::SoldierAge(NowMs - Event.Tick * BattleTime::Ms, U.Serial) < HomeGate::JumpStart;
        })) continue;
        const int32 Active = U.VisibleMarks(G.Tick, NowMs).Stacks;
        const bool Burst = !Active && FireRule && Detonating.Contains(U.Serial);
        const int32 Stacks = Burst ? FireRule->Oni.MaxStacks : Active;
        const int32 Souls = G.Cards[U.Card].Spec(U.Form).GhostTamer.Enabled() ? U.GhostTamer.Souls : 0;
        Heads.Add({&Item, Top, Stacks, Burst, Souls});
        FireCount += (Stacks > 0 || Souls > 0);
    }
    // Lay out the nearest row first. Multiple victims in one cell share very little screen space.
    TArray<FBox2D, TInlineAllocator<16>> FireRows;
    TMap<int32, double, TInlineSetAllocator<8>> FireCeiling;
    if (FireCount > 1)
    {
        Heads.Sort([](const FStatusAnchor& A, const FStatusAnchor& B)
            { return A.Top.Y != B.Top.Y ? A.Top.Y > B.Top.Y : A.Label->Id < B.Label->Id; });
        // Rear health bars may sit directly across the front soldier's count.
        for (const auto& Head : Heads)
        {
            const auto& U = G.Army[Head.Label->Id];
            const bool Shield = U.WardFraction(G.Tick) > 0;
            if (!Shield && !U.ShowHealth(G.Tick)) continue;
            const float Half = (Mobile ? 14.5f : 12.5f) * Table.March[Head.Label->Id].FormScale + 1;
            FireRows.Emplace(Head.Top - FVector2D(Half, Shield ? 8 : 3), Head.Top + FVector2D(Half, 4));
        }
    }
    for (const auto& Head : Heads)
    {
        const auto& Item = *Head.Label;
        const auto& U = G.Army[Item.Id];
        auto Top = Head.Top;
        const int32 Layers = Head.Stacks;
        const bool Burst = Head.Burst;
        const int32 Souls = Head.Souls;
        const float MaxHP = float(G.MaxHP(U));
        // BattleView.syncHpBarVisibility keeps the team HP bar visible for the full ward lifetime.
        const float WardFraction = float(U.WardFraction(G.Tick));
        const bool Health = WardFraction > 0 || (U.ShowHealth(G.Tick) && (Item.PendingDamage == 0 || U.HP + Item.PendingDamage < MaxHP));
        const float BarWidth = (Mobile ? 29.f : 25.f) * Table.March[Item.Id].FormScale;
        if (Health && !U.OnTower())
            Bar(Top, BarWidth, (float(U.HP) + Item.PendingDamage) / MaxHP, U.Side == 1);
        if (WardFraction > 0)
        {
            const float Left = Top.X - BarWidth * .5f;
            const float Fill = BarWidth * WardFraction;
            Box(Left - 1, Top.Y - 8, BarWidth + 2, 5, RGB(0x684014), 1);
            Box(Left, Top.Y - 7, Fill, 3, RGB(0xffd84a));
            Box(Left, Top.Y - 7, Fill, 1, RGB(0xffefa4));
            Top.Y -= 5;
        }

        const auto& Gear = U.Gear;
        auto GearBadge = [&](Equipment::EEffect E, int32 Until, L Tint)
        {
            const int32 Left = FMath::Max(1, (Until - G.Tick + BattleTime::Hz - 1) / BattleTime::Hz);
            Top.Y -= 21;
            Frame(Top.X-19, Top.Y-4, 38, 19, Deep, Tint, 6);
            Art(Equipment::Cards[int32(E)].Icon, Top.X-17, Top.Y-3, 17, 17);
            Text(FString::FromInt(Left), Top.X+8, Top.Y+5, 13, Tint, 16, true);
        };
        if (Gear.CarryingSoul(G.Tick)) GearBadge(Equipment::EEffect::FeatherRobe, Gear.SoulUntil, Green);
        if (G.Tick >= 0 && Gear.HelmUntil > G.Tick) GearBadge(Equipment::EEffect::SoulHelm, Gear.HelmUntil, Gold);
        if (Gear.Charge.Card >= 0) GearBadge(Equipment::EEffect::DryFuse, U.GuardUntil, Gold);
        if (Gear.Contract(G.Tick)) GearBadge(Equipment::EEffect::WaxSeal, Gear.ContractUntil, Red);
        if (Gear.BrokenSlot && G.Tick - Gear.ContractBrokenAt < BattleTime::Hz)
        {
            const auto& Type = G.Cards[U.Card];
            const int32 Slot = Gear.BrokenSlot;
            const FString Spell = Slot <= 4 ? Type.StarSkills[Slot-1].Name : Type.Traits[Slot-5].Name;
            Top.Y -= 20;
            Text(TEXT("失咒 ") + Spell, Top.X, Top.Y+4, 14, Red, 106, true);
        }
        // Icons are independent of the health timer. Reserve space only for loaded sprites.
        auto Icons = G.BuffIcons(U, NowMs);
        Icons.RemoveAll([&](const FBuffDisplay* Buff) { return Buff == FireBadge || !H.Image(Buff->Sprite); });
        if (!Icons.IsEmpty() || Layers > 0 || Souls > 0)
        {
            const float Size = FMath::Clamp(18.f * Table.ScaleAt(Item.StatusHead) / H.Ratio, Mobile ? 15.f : 13.f, 32.f);
            const float Step = Size + 2;
            const float Row = Layers > 0 ? FMath::Max(Size, 24.f) : Souls > 0 ? FMath::Max(Size, Mobile ? 22.f : 20.f) : Size;
            const float SoulW = Souls > 0 ? Row * (Souls < 10 ? 2.45f : Souls < 100 ? 2.85f : 3.25f) : 0.f;
            const float BadgeW = Layers > 0 ? Row * (Layers < 10 ? 2.35f : 2.9f) : 0.f;
            const float PillGap = (Souls > 0 && Layers > 0) ? 3.f : 0.f;
            const float PillsW = SoulW + PillGap + BadgeW;
            const float RowWidth = Icons.Num() * Step + (PillsW > 0.f ? PillsW : -2.f);
            const float StartX = Top.X - RowWidth * .5f;
            Top.Y -= Row + (Health ? 6 : 2);
            if ((Layers > 0 || Souls > 0) && FireCount > 1)
            {
                FBox2D Area({StartX, Top.Y}, {StartX + RowWidth, Top.Y + Row});
                for (int32 J = 0; J < FireRows.Num(); ++J)
                {
                    const auto& Other = FireRows[J];
                    if (!Area.Intersect(Other)) continue;
                    Area.Max.Y = Other.Min.Y - 2;
                    Area.Min.Y = Area.Max.Y - Row;
                    J = -1; // Also check rows lifted by a different overlap.
                }
                Top.Y = Area.Min.Y;
                FireRows.Add(Area);
                auto& Ceiling = FireCeiling.FindOrAdd(U.Cell, Area.Min.Y);
                Ceiling = FMath::Min(Ceiling, Area.Min.Y);
            }
            for (int32 J = 0; J < Icons.Num(); ++J)
            {
                const float Left = StartX + J * Step;
                const float Y = Top.Y + (Row - Size) * .5f;
                Art(Icons[J]->Sprite, Left, Y, Size, Size);
                const int32 Count = Icons[J] == G.Buffs.Find(112) ? U.Oni.Stacks(G.Tick) :
                                    Icons[J] == G.Buffs.Find(113) ? U.Mage.Marks(G.Tick) : 0;
                if (Count)
                    Text(FString::FromInt(Count), Left + Size, Y + Size * .7f, 12, Gold);
            }
            float Cursor = StartX + Icons.Num() * Step;
            if (Souls > 0)
            {
                const auto& GCard = G.Cards[U.Card];
                const auto& GR = GCard.Spec(U.Form).GhostTamer;
                const bool Empowered = GR.EnhanceSlot > 0 && U.Stars(GCard) >= GR.EnhanceSlot;
                const bool Adv = U.Form == EUnitForm::Advanced;
                const L Fill = Empowered ? RGB(0x1c0d1b, .95f) : RGB(0x210a10, .94f);
                const L Border = Adv ? RGB(0xf2be4e) : Empowered ? RGB(0xf09d3e) : RGB(0xe04858);
                const L LabelCol = Empowered ? RGB(0xffeaa0) : RGB(0xffeef0);
                Frame(Cursor, Top.Y, SoulW, Row, Fill, Border, Row * .34f);
                Text(FString::Printf(TEXT("魂×%d"), Souls), Cursor + SoulW * .5f,
                     Top.Y + Row * .50f, Row * .72f, LabelCol, SoulW - 6.f, true);
                Cursor += SoulW + PillGap;
            }
            if (Layers)
            {
                Frame(Cursor, Top.Y, BadgeW, Row, Burst ? RGB(0x802d99) : RGB(0x190d28, .94f),
                      Burst ? RGB(0xffedb0) : RGB(0xb56ee8), Row * .34f);
                if (FireBadge)
                    Art(FireBadge->Sprite, Cursor + 1, Top.Y, Row, Row);
                Text(FString::Printf(TEXT("×%d"), Layers), Cursor + (BadgeW + Row) * .5f - 1,
                     Top.Y + Row * .48f, Row * .83f, Burst ? RGB(0xffeb99) : RGB(0xfcefff), BadgeW - Row - 3, true);
            }
            // Start numbers above the actual row, including the selection arrow at play zoom.
            if (!G.Impacts.IsEmpty())
                AboveBuffs.Add(U.Serial, Top - FVector2D(0, U.Serial == H.SelectedSoldier ? 36 : 17));
        }
        if (U.HealedAt >= 0 && U.Healed > 0 && G.Tick - U.HealedAt < BattleTime::FromTenths(8))
            FloatingNumber(Top - FVector2D(17, 20), FString::Printf(TEXT("+%d"), U.Healed.Round()),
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
    // Draw the two endpoints from the current unit labels, including moving and overlapping soldiers.
    auto RulePoint = [&](int32 Serial, FVector2D& Out)
    {
        const auto* Head = Heads.FindByPredicate([&](const FStatusAnchor& A)
            { return G.Army[A.Label->Id].Serial == Serial; });
        if (!Head) return false;
        Out = Head->Top - FVector2D(0, 12);
        return true;
    };
    for (const auto& Trial : G.ScaleTrials)
    {
        if (Trial.Release <= G.Tick) continue;
        FVector2D P, Q;
        if (!RulePoint(Trial.Targets[0], P) || !RulePoint(Trial.Targets[1], Q)) continue;
        FVector2D Midpoint = (P + Q) * .5;
        Midpoint.Y = FMath::Min(P.Y, Q.Y) - 36;
        FVector2D Caster;
        if (RulePoint(Trial.Caster, Caster)) Midpoint.Y = FMath::Min(Midpoint.Y, Caster.Y - 26);
        Midpoint.Y = FMath::Max(87., Midpoint.Y);
        TArray<FVector2f> Thread;
        for (const auto& Pt : {P, Midpoint, Q}) Thread.Add(FVector2f(Offset + Pt * S));
        Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Thread, ESlateDrawEffect::None, Deep, true, 5 * S);
        Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Thread, ESlateDrawEffect::None, Gold, true, 2 * S);
        for (const auto& Pt : {P, Q})
            Frame(Pt.X - 4, Pt.Y - 4, 8, 8, Gold, Deep, 4);
        Frame(Midpoint.X - 43, Midpoint.Y - 11, 86, 22, Deep, Gold, 6);
        Text(FString::Printf(TEXT("换血 %.1f秒"), (Trial.Release - G.Tick) * BattleTime::Seconds),
             Midpoint.X, Midpoint.Y, 14, Gold, 80);
    }
    for (const auto& R : G.RuleEffects)
    {
        using E = ESpecialEffect;
        if (R.Effect == E::SpellPact || R.PendingNote()) continue;
        if (R.Effect == E::DeathNote)
        {
            for (const auto& Head : Heads)
            {
                const auto& U = G.Army[Head.Label->Id];
                if (U.OnTower() || U.Side == NeutralSide || G.FieldLevel(U) != R.First) continue;
                Art(TEXT("card_hd/icons/skill_deathnote"), Head.Top.X - 9, Head.Top.Y - 33, 18, 18);
            }
            continue;
        }
        if (R.Effect == E::LifeLink)
        {
            FVector Ally, Enemy;
            if (!Table.LifeLinkPoint(R.First, G.Tick, Ally) || !Table.LifeLinkPoint(R.Second, G.Tick, Enemy)) continue;
            const auto Size = Bounds.GetSize();
            List.PushClip(FSlateClippingZone(Rect(Bounds.Min.X, Bounds.Min.Y, Size.X, Size.Y)));
            LifeThread(Project(Ally), Project(Enemy), NowMs);
            List.PopClip();
            continue;
        }
        const bool Link = R.Effect == E::LegacyLifeLink, Swap = R.Effect == E::FormationSwap;
        const bool Transfer = Swap && !G.LegacyRuleTargets();
        const bool Flag = R.Effect == E::BountyFlag;
        const int32 Left = FMath::Max(0, R.End - G.Tick);
        const L Tint = Link || R.Effect == E::Lockdown ? Red : Swap ? RGB(0xcf9bff) :
            Flag ? (R.Claimed ? Gold : Paper) : RGB(0x52d8fd);
        FVector2D P, Q;
        if (Link)
        {
            if (!RulePoint(R.First, P) || !RulePoint(R.Second, Q)) continue;
        }
        else
        {
            P = Project(Table.Centers[R.First]);
            if (Swap) Q = Project(Table.Centers[R.Second]);
        }
        if (Link || Swap)
        {
            const auto Size = Bounds.GetSize();
            List.PushClip(FSlateClippingZone(Rect(Bounds.Min.X, Bounds.Min.Y, Size.X, Size.Y)));
            const FVector2D Peak = (P + Q) * .5 - FVector2D(0, Link ? 28 : Transfer ? 0 : 17);
            TArray<FVector2f> Path;
            for (FVector2D V : {P, Peak, Q}) Path.Add(FVector2f(Offset + V * S));
            Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Path, ESlateDrawEffect::None, Deep, true, 5 * S);
            Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Path, ESlateDrawEffect::None, Tint, true, 3 * S);
            if (Transfer)
            {
                // Moving chevrons keep the direction readable with either end off-screen.
                const FVector2D Direction = (Q - P).GetSafeNormal();
                const FVector2D Across(-Direction.Y, Direction.X);
                const int32 Count = FMath::Clamp(FMath::RoundToInt((Q - P).Size() / 92.), 1, 24);
                const float Phase = FMath::Frac(NowMs / 650.f);
                for (int32 I = 0; I < Count; ++I)
                {
                    const FVector2D Tip = FMath::Lerp(P, Q, (I + Phase) / Count);
                    const FVector2D Tail = Tip - Direction * 10;
                    TArray<FVector2f> Arrow;
                    for (auto V : {Tail + Across * 7, Tip, Tail - Across * 7})
                        Arrow.Add(FVector2f(Offset + V * S));
                    Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, Deep, true, 6 * S);
                    Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, Paper, true, 3 * S);
                }
                P = (Visible(Peak) ? Peak : Visible(Q) ? Q : P) - FVector2D(0, 32);
            }
            else P = Peak;
            List.PopClip();
        }
        if (!Visible(P)) continue;
        const int32 Seconds = FMath::DivideAndRoundUp(Left, BattleTime::Hz);
        FString Label;
        if (Swap) Label = FString::Printf(TEXT("%s %.1f秒"), Transfer ? TEXT("传送") : TEXT("对调"), Left * BattleTime::Seconds);
        else if (Flag)
        {
            Art(TEXT("card_hd/icons/skill_bountyflag"), P.X - 18, P.Y - 45, 36, 36);
            Label = R.Claimed ? FString::Printf(TEXT("%d金 %d秒"), R.Value, Seconds)
                              : FString::Printf(TEXT("待夺旗 %d秒"), Seconds);
        }
        else Label = FString::Printf(TEXT("%s %d秒"), Link ? TEXT("红线") :
            R.Effect == E::Lockdown ? TEXT("封关") : TEXT("以下克上"), Seconds);
        Frame(P.X - 46, P.Y - 10, 92, 21, Deep, Tint, 6);
        Text(Label, P.X, P.Y, 14, Tint, 88);
    }
    for (const auto& Banner : G.ArmyBanners)
    {
        const auto P = Project(Table.Centers[Banner.Owner.Cell]);
        if (!Visible(P)) continue;
        const L Tint = Banner.Owner.Side == H.MySide() ? Blue : Red;
        const int32 Left = FMath::Max(1, FMath::DivideAndRoundUp(Banner.End - G.Tick, BattleTime::Hz));
        Frame(P.X-14, P.Y+6, 28, 19, Deep, Tint, 6);
        Text(FString::FromInt(Left), P.X, P.Y+15, 14, Gold, 24, true);
    }
    for (const auto& Zone : G.HandZones)
    {
        const auto Point = Project(Table.Centers[Zone.Cell]);
        if (!Visible(Point)) continue;
        const bool Totem = Zone.Effect == ESpecialEffect::Totem;
        const float Size = FMath::Clamp(Table.ScaleAt(Table.Centers[Zone.Cell]) / H.Ratio * 70, 40.f, 91.f);
        const float Left = Point.X - Size * .5f, Top = Point.Y - Size * .91f;
        const L Tint = Zone.Side != H.MySide() ? Red : Totem ? Green : Gold;
        const float Age = (G.Tick - Zone.Start) * BattleTime::Seconds + H.Accumulator;
        const float Pulse = FMath::Frac(Age);
        const float Glow = Size * (1.08f + Pulse * .42f);
        Art(TEXT("card_hd/icons/skill_burst"), Point.X - Glow / 2, Top + (Size - Glow) / 2,
            Glow, Glow, true, Tint.CopyWithNewOpacity(.78f - Pulse * .55f));
        Art(Totem ? TEXT("card_hd/icons/skill_totem") : TEXT("card_hd/icons/skill_decoy"), Left, Top, Size, Size);
        const int32 Seconds = FMath::DivideAndRoundUp(Zone.End - G.Tick, BattleTime::Hz);
        Frame(Point.X - 37, Point.Y + 3, 74, 21, Deep, Tint, 6);
        Text(FString::Printf(TEXT("%s %ds"), Totem ? TEXT("治疗") : TEXT("嘲讽"), Seconds),
             Point.X, Point.Y + 13, 14, Tint, 70);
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
    // Keep construction damage beside the working hammer, including hits still fading at completion.
    auto DamagePoint = [&](const FImpact& E)
    {
        auto Pt = Project(Table.ImpactPoint(E));
        if (E.Target == INDEX_NONE)
        {
            const auto& Site = G.Tiles[E.To];
            if (E.Tick >= Site.BuiltTick && E.Tick < Site.BuiltTick + G.SiteBuildDuration(Site))
            {
                const double Gap = FMath::Clamp(60. * Table.ScaleAt(Table.Centers[E.To]) / H.Ratio, 44., 84.);
                Pt.X += Pt.X < Gap + 35 ? Gap : -Gap;
            }
        }
        return Pt;
    };
    TSet<int32> Seen;
    // Draw criticals last. A later normal hit in the same hex must not hide a critical.
    for (const auto& E : G.Impacts)
        if (E.Critical && E.HasDamageNumber() && NowMs >= E.ContactMs())
            Seen.Add(E.To);
    int32 Normals = 0;
    for (int32 I = G.Impacts.Num() - 1; I >= 0 && Normals < (Mobile ? 5 : 12); --I)
    {
        auto& E = G.Impacts[I];
        if (!E.HasDamageNumber() || NowMs < E.ContactMs() || Seen.Contains(E.To))
            continue;
        const auto* Anchor = AboveBuffs.Find(E.Target);
        auto Pt = Anchor ? *Anchor : DamagePoint(E) - FVector2D(0, 26);
        if (const auto* Ceiling = FireCeiling.Find(E.To))
            Pt.Y = FMath::Min(Pt.Y, *Ceiling - 17);
        if (!Visible(Pt))
            continue;
        Seen.Add(E.To);
        ++Normals;
        const L Ink = E.MageHit == EMageHit::GhostBlink ? RGB(0xff6b72) :
                      E.MageHit == EMageHit::YomiBlast || E.MageHit == EMageHit::BlinkSlash ? RGB(0xf2c6ff) :
                      E.MageHit == EMageHit::Yomi || E.MageHit == EMageHit::Awakening ? RGB(0xcd87ff) :
                      E.MageHit == EMageHit::BatSwarm ? RGB(0xff526b) :
                      E.MageHit == EMageHit::Infection ? RGB(0xe1a2ff) :
                      E.MageHit == EMageHit::PoisonBlast || E.MageHit == EMageHit::Poison || E.Terrain == 101 ? RGB(0xacff57) :
                      E.Terrain == 103 || E.MageHit != EMageHit::None ? RGB(0xff9944) : Paper;
        FloatingNumber(Pt, FString::Printf(TEXT("-%d"), FMath::Max(1, E.Amount.Round())),
                       (NowMs - E.ContactMs()) * .001f, Ink, false);
    }
    for (const auto& E : G.Impacts)
    {
        if (!E.Critical || !E.HasDamageNumber() || NowMs < E.ContactMs())
            continue;
        auto Pt = DamagePoint(E);
        Pt += FVector2D((E.Lane % 2 ? -1 : 1) * ((E.Lane + 1) / 2) * 26, -8 * E.Lane);
        if (Visible(Pt))
            FloatingNumber(Pt, FString::Printf(TEXT("-%d"), FMath::Max(1, E.Amount.Round())),
                           (NowMs - E.ContactMs()) * .001f, Gold, true);
    }

    for (const auto& Sale : G.TowerSales)
    {
        if (Sale.Side != H.MySide()) continue;
        const FVector Cell = Table.Centers[Sale.Cell];
        const auto Center = Project(Cell);
        if (Visible(Center))
            TowerSale(Center, FMath::Clamp(Table.ScaleAt(Cell) / H.Ratio, .82f, 1.08f),
                      Sale.Gold, (NowMs - Sale.StartMs) * .001f);
    }

    if (PlacementTower || H.Watching() || H.Deploying() || G.Tick < 0 || G.Winner != -2 || !G.Tiles.IsValidIndex(H.Selected))
        return;
    const auto& T = G.Tiles[H.Selected];
    if (T.Side != H.MySide() || T.Ship())
        return;
    const bool Tower = T.Site == ESite::Tower && !T.Garrisoned();
    TArray<FRow, TInlineAllocator<3>> Choices;
    const auto Camp = G.CampUpgrade(T);
    const int32 Price = T.Site == ESite::Mine && T.Level == 1 ? G.MineUpgradePrice() : Camp.Price;
    if (Tower && !G.TowerBuilding(T))
    {
        if (T.Level == 3)
        {
            for (const auto& Route : G.TowerRoutes)
                if (Route.Third == T.Tower)
                    for (int32 Index : Route.Branches) Choices.Add(G.Towers[Index]);
        }
        else if (const int32 Next = G.NextTower(T.Tower, 0); Next >= 0)
            Choices.Add(G.Towers[Next]);
    }
    const int32 Refund = Tower ? G.TowerRefund(H.MySide(), H.Selected) : INDEX_NONE;
    if (Tower ? Choices.IsEmpty() && Refund < 0 : Price <= 0)
        return;

    const auto Anchor = Project(Table.Centers[H.Selected]);
    if (!Visible(Anchor))
        return;
    // Reserve one sale button to the right of all upgrade paths, including the final branch.
    constexpr float Gap = 8, SaleWidth = 124;
    const bool SaleOnly = Tower && Choices.IsEmpty();
    const float SaleSpace = Refund >= 0 ? SaleWidth + Gap : 0.f;
    const float Limit = Mobile ? 955.f : Bounds.Max.X - 8;
    const float Width = !Tower ? 224.f : SaleOnly ? 272.f :
        FMath::Min(232.f * Choices.Num() + SaleSpace, Limit - Gap);
    const float Height = !Tower ? 90.f : SaleOnly ? 64.f : 120.f;
    const float Left = FMath::Clamp(float(Anchor.X) - Width / 2, 8.f, Limit - Width);
    // Leave the outlines unobstructed when there is room. At close zoom prioritize the skill.
    double Upper = FMath::Min(Anchor.Y - 90, TowerPanelBottom) - Height, Lower = Anchor.Y + 53;
    for (const FBox2D* Boundary : {&SkillBounds, &AttackBounds})
    {
        if (!Boundary->bIsValid) continue;
        const double Up = FMath::Min(Upper, Boundary->Min.Y - Height - 16);
        const double Down = FMath::Max(Lower, Boundary->Max.Y + 16);
        if (Up >= 112 || Down + Height <= Bounds.Max.Y - 8)
        {
            Upper = Up;
            Lower = Down;
        }
    }
    const bool Above = Upper >= 112;
    const float Top = Above ? Upper : Lower;
    const float Tip = FMath::Clamp(float(Anchor.X), Left + 14, Left + Width - 14);
    for (int32 I = 0; I < 10; ++I)
        Box(Tip - 10 + I, Above ? Top + Height + I : Top - I - 1, 20 - 2 * I, 1, Gold);
    Frame(Left, Top, Width, Height, Panel, Gold);
    Hit(Left, Top, Width, Height, A::None);
    if (Tower)
    {
        const float ButtonY = Top + (SaleOnly ? 12 : 72);
        if (Refund >= 0)
        {
            const float SaleX = Left + Width - Gap - SaleWidth;
            const float Mid = SaleOnly ? (Left + SaleX) / 2 : SaleX + SaleWidth / 2;
            if (!SaleOnly) Box(SaleX - Gap / 2, Top + 10, 1, 52, Edge);
            Text(FString::Printf(TEXT("总消耗 %d 金"), T.TowerState.SpentGold),
                 Mid, Top + (SaleOnly ? 20 : 23), 16, Paper, SaleWidth - 4);
            Text(TEXT("7 折回收"), Mid, Top + (SaleOnly ? 44 : 49), 14, Gold, SaleWidth);
            Button(FString::Printf(TEXT("出售 %d 金"), Refund), SaleX, ButtonY, SaleWidth, 40,
                   A::SellTower, T.TowerState.SaleToken, true);
            if (SaleOnly) return;
        }
        const float Column = (Width - SaleSpace - Gap) / Choices.Num() - Gap;
        for (int32 I = 0; I < Choices.Num(); ++I)
        {
            const auto& Next = Choices[I];
            const bool Laser = Next->GetIntegerField(TEXT("id")) == 242;
            const float X = Left + Gap + (Column + Gap) * I, LabelX = X + (Column + 62) / 2;
            if (I) Box(X - Gap / 2, Top + 10, 1, 52, Edge);
            Art(TowerIcon(Next), X + 4, Top + 5, 62, 62);
            Text(Next->GetStringField(TEXT("name")), LabelX, Top + 23, 18, Paper, Column - 76);
            Text(Laser ? TEXT("整排贯穿 · 会误伤") : Next->GetStringField(TEXT("tag")),
                 LabelX, Top + 49, 14, Laser ? RGB(0xff9a78) : Blue, Column - 76);

            const int32 Cost = Next->GetIntegerField(TEXT("price"));
            const bool Affordable = G.Gold[H.MySide()] >= Cost;
            Button({}, X, ButtonY, Column, 40, A::Improve, Next->GetIntegerField(TEXT("branch")), false, 16, Affordable);
            Text(FString::Printf(TEXT("升级 %d 金"), Cost), X + Column / 2, ButtonY + 20,
                 17, Affordable ? Deep : RGB(0xff5252), Column - 10);
        }
        return;
    }
    Text(FString::Printf(TEXT("升级%s？"), *SiteName(G, T, H.MySide())), Left + Width / 2 - 18, Top + 21, 17, Gold, Width - 62);
    Button(TEXT("取消"), Left + Width - 55, Top + 5, 49, 32, A::Close, 0, false, 14);
    if (Camp.LockedReason)
    {
        Frame(Left + 9, Top + 41, Width - 18, 41, Deep);
        Text(Camp.LockedReason, Left + Width / 2, Top + 61.5f, 16, Dim);
        return;
    }
    const bool Affordable = G.Gold[H.MySide()] >= Price;
    Button({}, Left + 9, Top + 41, Width - 18, 41, A::Improve, 0, false, 16, Affordable);
    ColoredLine({{TEXT("确认升级"), Affordable ? Deep : Paper},
                 {FString::Printf(TEXT("%d 金"), Price), Affordable ? Deep : RGB(0xff5252)}},
                Left + Width / 2, Top + 61.5f, 16, Width - 27);
}

FPaint::FAttackInfo FPaint::BattleAttack(const FCard& Card) const
{
    const auto* U = Inspection.Soldier;
    const auto Form = U ? U->Form : Card.BattleForm(H.MySide(), Inspection.Form);
    const auto& Spec = Card.Spec(Form);
    const int32 Stars = Inspection.Stars;
    const bool Charged = U && Spec.Charged(U->ChargeTicks);
    const auto Auras = U ? G.Auras(*U) : FBattle::FAuras{};
    const bool Boosted = U && (Auras.AttackMultiplier() > 1 || U->Knight.Bonus(G.Tick) > 0 ||
                               (U->Oni.Stacks(G.Tick) && Spec.Oni.AttackBonus > 0) ||
                               G.GhostTamerAttackMul(*U) > 1);
    const float Mul = U ? float(U->AttackMul(G.Tick)) : 1.f;
    const int32 Side = G.IsPlayerCard(Inspection.Card) ? H.MySide() : NeutralSide;
    const float Power = float(U ? G.EffectiveAttack(*U, Auras, Charged) : Spec.AttackPower(Stars) * G.PowerScale(Side, Card.RaceId, Spec.Oni.Enabled()));
    return {U ? G.AttackKind(*U) : Spec.BasicAttackKind(Stars), FString::Printf(TEXT("%g"), Power),
            Mul < 1 ? Red : Charged || Boosted ? Green : Paper};
}

void FPaint::SoldierInfo(float X, float Y, float Width, float Height)
{
    const auto* U = Inspection.Soldier;
    const auto* Item = Inspection.HandCard;
    // A neutral camp belongs to the player, but its recruits never inherit player equipment.
    const int32 Side = U ? U->Side : G.IsPlayerCard(Inspection.Card) ? H.MySide() : NeutralSide;
    const auto Form = Inspection.Form;
    const auto& Card = G.Cards[Inspection.Card];
    const int32 RosterSide = U ? U->RosterSide() : Side;
    const int32 Stars = Inspection.Stars;
    const auto& C = Card.Spec(Card.UsesPromotion() ? Card.BattleForm(Side, Form) : Form);
    const bool Guard = Item ? G.IsArrowTower(*Item) : U && U->OnTower();
    const int32 Bonus = U ? U->TowerBonus : Guard ? G.HandConfig.Specials[Item->Special].Params[0] : 0;
    const float UnitHP = Guard ? G.HandConfig.GuardHP :
        float(U ? G.MaxHP(*U) : C.MaxHP(Stars) * G.HealthScale(Side, Card.RaceId));
    const L Team = Side == NeutralSide ? Gold : Side ? Red : Blue;
    if (U)
        Button(TEXT("定位士兵"), X + Width - 156, Y + 5, 85, 30, A::LocateSoldier, U->Serial, false, 14);
    if (H.InspectingCard())
    {
        const int32 Camp = G.Tiles.IndexOfByPredicate([this](const FTile& T)
            { return T.Side == H.MySide() && T.Site == ESite::Camp && T.Card == H.Inspect; });
        if (Camp != INDEX_NONE)
            Button(TEXT("前往兵营"), X + Width - (U ? 247 : 156), Y + 5, 85, 30, A::Follow, Camp, false, 14);
    }
    const bool ShowStars = Item || (U && U->HandStars >= 0);
    Unit(Card, X + 10, Y + 42, 68, ShowStars ? 56 : 66, EUnitView::Animated, Side, Form);
    if (ShowStars) StarRow(Card, Form == EUnitForm::Advanced, X + 44, Y + 103, 13, -1, Stars);
    const float Center = X + (Width + 70) * .5f;
    const FString Title = Card.BattleName(Side, Form) + TEXT("   ") +
        (U && U->Raised() ? FString(TEXT("亡灵")) : Card.Race) + TEXT(" ") + Card.Job;
    if (G.IsPlayerCard(Inspection.Card))
        Text(Title, Center, Y + 55, 17, Grade[Card.Rank], Width - 90);
    else
        NeutralJobLine(Card, Title, Center, Y + 55, Width - 90, Grade[Card.Rank]);
    if (U)
    {
        Text(FString::Printf(TEXT("生命  %d / %d"), U->HP.Ceil(), FMath::CeilToInt(UnitHP)), Center, Y + 81, 16, Paper);
        Box(Center - 104, Y + 96, 208, 6, Deep, 3);
        Box(Center - 104, Y + 96, 208 * FMath::Clamp(float(U->HP) / UnitHP, 0.f, 1.f), 6, Team, 3);
    }
    else if (Item)
    {
        Description(FString::Printf(TEXT("生命 %g    出牌 %d 金"), UnitHP, G.HandCost(H.MySide(), Item->Token)),
                    Center, Y + 79, 16, Width - 90);
        FString Info;
        if (Guard)
            Info = FString::Printf(TEXT("射程+%d  ·  免疫异常状态"), Bonus);
        else if (Item->IsBuilding())
        {
            const auto& Camp = Card.Spec(Form);
            Info = FString::Printf(TEXT("兵营 %g 秒  ·  每 %g 秒出兵"),
                Camp.CampDuration * BattleTime::Step, Camp.SpawnTicks() * BattleTime::Step);
        }
        else
            Info = FString(RankName[Card.Rank]) + TEXT("  ·  ") +
                (Item->Advanced() ? FString(TEXT("已突破")) : FString::Printf(TEXT("%d 星"), Stars));
        Description(Info, Center, Y + 100, 14, Width - 90);
    }
    else
    {
        Text(FString::Printf(TEXT("生命  %g"), UnitHP), Center, Y + 79, 16, Paper);
        Text(G.HandMode ? FString::Printf(TEXT("出牌 %d 金  ·  局内星级独立"), G.HandConfig.Cost[Card.Rank - 1]) :
             FString::Printf(TEXT("出兵 %.1f 秒    单营上限 %d"), double(C.Spawn), Card.Cap), Center, Y + 100, 14, Dim);
    }

    const float Rate = U ? float(G.AttackRate(*U)) : Guard ? float(G.HornAttackRate(Side)) : 1.f;
    const bool Charged = U && C.Charged(U->ChargeTicks);
    const float Move = float(U ? G.MoveRate(*U) : C.MoveScale(Stars) * G.EquipmentMove(Side, Card.RaceId, C.Speed));
    const float Col = (Width - 16) / 3;
    const float Step = Mobile ? 22 : 24;
    auto StatCell = [&](int32 Index, const FString& Label, L Ink = L::White)
    {
        Text(Label, X + 8 + (Index % 3 + .5f) * Col, Y + 124 + (Index / 3) * Step, 14, Item ? L::White : Ink, Col - 4);
    };
    const auto Attack = BattleAttack(Card);
    Art(AttackIcon(Attack.Kind), X + 11, Y + 116, 16, 16);
    Text(TEXT("攻击 ") + Attack.Value, X + 17 + Col * .5f, Y + 124, 14, Item ? L::White : H.Tip == 2 ? Gold : Attack.Ink, Col - 24);
    Hit(X + 8, Y + 124 - Step * .5f, Col, Step, A::Tip, 2);
    const bool Stone = U && U->Petrified(G.Tick);
    StatCell(1, FString::Printf(TEXT("防御 %g"), double(Guard ? G.HandConfig.GuardDefense : U ? G.Armor(*U) : G.EquippedArmor(C, Side, Stars))),
             U && U->Curse.Active(G.Tick) ? Red : U && G.TowerAuras(*U).Defense > 0 ? Green : Paper);
    StatCell(2, FString::Printf(TEXT("知识 %g"), double(C.KnowledgeAt(Stars))));
    StatCell(3, FString::Printf(TEXT("攻速 %.2f/s"), Rate / double(C.Interval)), Rate < 1 ? Red : Rate > 1 ? Green : Paper);
    StatCell(4, Guard ? FString(TEXT("不能移动")) : FString::Printf(TEXT("移速 %.2f"), double(C.Speed) * Move), Move < 1 ? Red : Move > 1 ? Green : Paper);
    const FFixed UnitCrit = U ? G.CritChance(*U) : C.CritChance(Stars);
    StatCell(5, FString::Printf(TEXT("暴击 %g%%"), double(UnitCrit * 100)),
             UnitCrit > C.CritChance(Stars) ? Green : Paper);
    StatCell(6, FString::Printf(TEXT("射程 %g 格"), double(C.AttackRange(Stars) + 1 + Bonus)));
    StatCell(7, Guard ? TEXT("防御塔") : Stone ? TEXT("石像 · 地面") : C.Flying ? TEXT("飞行") : TEXT("地面"));
    if (Charged)
        StatCell(8, Card.Traits[Form == EUnitForm::Advanced ? 1 : 0].Name, Gold);
    else if (U && C.Bomber.Enabled())
        StatCell(8, U->Bomber.BlastAt != INDEX_NONE ? TEXT("自爆中") :
                    C.Bomber.Charging(Stars, U->Bomber.RunTicks)
                    ? TEXT("无畏冲锋") : TEXT("接敌自爆"), Gold);
    else if (U)
        StatCell(8, U->Cooldown > 0 ? FString::Printf(TEXT("普攻 %.1f 秒"), FMath::Max(BattleTime::Seconds, float(U->Cooldown) / Rate))
                                        : FString(TEXT("普攻就绪")), U->Cooldown > .0001f ? Gold : Green);
    else
        StatCell(8, FString::Printf(TEXT("在场 %d"), LiveCounts[Side][Inspection.Card]), Dim);

    float Top = Y + 124 + 2 * Step + 16;
    Box(X + 9, Top, Width - 18, 1, Edge);
    const bool HasGhostTamer = U && C.GhostTamer.Enabled();
    const FGhostTamerSummary GTSummary = HasGhostTamer ? G.GhostTamerSummary(*U) : FGhostTamerSummary{};
    TArray<TPair<FString, L>, TInlineAllocator<10>> GTBoosts;
    auto FormatPct = [](FFixed V)
    {
        FString S = FString::Printf(TEXT("%.1f"), FMath::RoundToDouble(double(V) * 10.0) / 10.0);
        S.RemoveFromEnd(TEXT(".0"));
        return S;
    };
    if (HasGhostTamer && GTSummary.Souls > 0)
    {
        GTBoosts.Add({FString::Printf(TEXT("生命上限 +%s%%"), *FormatPct(GTSummary.HPBonusPercent)), Green});
        GTBoosts.Add({FString::Printf(TEXT("每秒自损 -%s%%"), *FormatPct(GTSummary.DrainPercent)), Red});
        if (GTSummary.AttackBonusPercent > 0)
            GTBoosts.Add({FString::Printf(TEXT("攻击 +%s%%"), *FormatPct(GTSummary.AttackBonusPercent)), Green});
        if (GTSummary.CritBonusPercent > 0)
            GTBoosts.Add({FString::Printf(TEXT("暴击 +%s%%"), *FormatPct(GTSummary.CritBonusPercent)), Green});
        if (GTSummary.AttackSpeedPercent > 0)
            GTBoosts.Add({FString::Printf(TEXT("攻速 +%s%%"), *FormatPct(GTSummary.AttackSpeedPercent)), Green});
        if (GTSummary.RegenPercent > 0)
            GTBoosts.Add({FString::Printf(TEXT("每秒回血 +%s%%"), *FormatPct(GTSummary.RegenPercent)), Green});
        if (GTSummary.CDReducePercent > 0)
            GTBoosts.Add({FString::Printf(TEXT("冷却缩减 -%s%%"), *FormatPct(GTSummary.CDReducePercent)), Blue});
        if (GTSummary.HasDomain)
        {
            GTBoosts.Add({FString::Printf(TEXT("鬼域范围 %d 格"), GTSummary.DomainRadius), Gold});
            if (GTSummary.DomainSlowPercent > 0)
                GTBoosts.Add({FString::Printf(TEXT("鬼域双速 -%s%%"), *FormatPct(GTSummary.DomainSlowPercent)), RGB(0xd58aff)});
            if (GTSummary.DomainHealReducePercent > 0)
                GTBoosts.Add({FString::Printf(TEXT("鬼域减疗 -%s%%"), *FormatPct(GTSummary.DomainHealReducePercent)), RGB(0xd58aff)});
        }
    }
    const int32 GTBoostRows = FMath::DivideAndRoundUp(GTBoosts.Num(), 2);
    const float GTBoxH = GTBoostRows > 0 ? (28.f + GTBoostRows * 20.f + 4.f) : 28.f;
    const float SummaryHeight = HasGhostTamer ? (GTBoxH + 8.f) : 0.f;
    auto DrawGhostTamerSummary = [&](float At)
    {
        if (!HasGhostTamer)
            return;
        const float CardX = X + 9, CardY = At + 4, CardW = Width - 18;
        const L Border = GTSummary.Empowered ? RGB(0xd9a844) : GTSummary.Souls > 0 ? RGB(0xb84254) : Edge;
        Frame(CardX, CardY, CardW, GTBoxH, Deep, Border, 5);
        Text(FString::Printf(TEXT("已吸收灵魂 %d"), GTSummary.Souls),
             CardX + 86, CardY + 14, 14, GTSummary.Souls > 0 ? Gold : Dim, 158);
        const FString RightLabel = GTSummary.Empowered && GTSummary.EnhanceBonusPercent > 0
            ? FString::Printf(TEXT("4星强化 +%s%%"), *FormatPct(GTSummary.EnhanceBonusPercent))
            : GTSummary.Souls > 0 ? FString(TEXT("灵魂总提升"))
            : GTSummary.HasDomain ? FString::Printf(TEXT("鬼域范围 %d 格"), GTSummary.DomainRadius)
            : FString(TEXT("暂未吸收"));
        const L RightColor = GTSummary.Empowered && GTSummary.EnhanceBonusPercent > 0 ? Gold : Dim;
        Text(RightLabel, CardX + CardW - 78, CardY + 14, 13, RightColor, 146);
        if (GTBoostRows > 0)
        {
            Box(CardX + 8, CardY + 26, CardW - 16, 1, Edge);
            const float ColW = (CardW - 16) * .5f;
            for (int32 I = 0; I < GTBoosts.Num(); ++I)
                Text(GTBoosts[I].Key, CardX + 8 + (I % 2 + .5f) * ColW,
                     CardY + 38 + (I / 2) * 20.f, 13, GTBoosts[I].Value, ColW - 6);
        }
    };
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
    const float HeaderHeight = SummaryHeight + StatusHeight;
    const bool ScrollStatus = Top + HeaderHeight + 48 > Y + Height - 6;
    if (!ScrollStatus)
    {
        DrawGhostTamerSummary(Top);
        DrawStatus(Top + SummaryHeight);
        Top += HeaderHeight;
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
    // A hand preview has no live cooldowns. Pair its skills to leave more of the drop area visible.
    const int32 Columns = Mobile && Item ? 2 : 1;
    const int32 Rows = FMath::DivideAndRoundUp(Keys.Num(), Columns);
    const float RowH = FMath::Clamp(FMath::FloorToFloat(View / Rows), 24.f, Columns == 2 ? 31.f : Mobile ? 25.f : 28.f);
    const float Header = ScrollStatus ? HeaderHeight : 0.f;
    BeginList(H.UnitDetails, X + 7, Top, Width - 15, View, RowH, Header + Rows * RowH);
    if (ScrollStatus)
    {
        DrawGhostTamerSummary(Top - H.UnitDetails.Offset);
        DrawStatus(Top + SummaryHeight - H.UnitDetails.Offset);
    }
    for (int32 I = 0; I < Keys.Num(); ++I)
    {
        const float RowY = Top + Header + (I / Columns) * RowH - H.UnitDetails.Offset;
        if (RowY + RowH <= Top || RowY >= Top + View)
            continue;
        const int32 Key = Keys[I];
        const auto& Ability = AbilityForTip(Card, Key);
        const bool Unlocked = AbilityUnlocked(Card, Key, RosterSide, Form, Stars);
        const float Middle = RowY + RowH * .5f;
        const FString Slot = Key >= SkillTip ? FString::Printf(TEXT("%d 星"), Key - SkillTip + 1)
                                             : FString(Key == TraitTip ? TEXT("特性") : TEXT("进阶特性"));
        if (Columns == 2)
        {
            const float Cell = (Width - 22) / 2, Left = X + 9 + (I % 2) * (Cell + 4);
            Box(Left, RowY + 1, Cell, RowH - 2, H.Tip == Key ? Raised : Deep, 4);
            Text(Slot, Left + 35, Middle, 14, Unlocked ? L::White : Dim, 62);
            Text(Ability.Name, Left + (Cell + 63) / 2, Middle, 15, Unlocked ? Paper : Dim, Cell - 73);
            Hit(Left, RowY, Cell, RowH, A::Tip, Key);
            continue;
        }
        Box(X + 9, RowY + 1, Width - 18, RowH - 2, H.Tip == Key ? Raised : Deep, 4);
        Text(Slot, X + 48, Middle, 14, Unlocked ? L::White : Dim, 70);
        Text(Ability.Name, X + 149, Middle, 14, Unlocked ? Paper : Dim, 128);
        const int32 SlotIndex = Key >= SkillTip ? Key - SkillTip + 1 : Key - TraitTip + 5;
        const int32 Left = !U || !Unlocked ? 0
            : C.Fleet && SlotIndex == 5 ? FMath::Max(0, U->RamReady - G.Tick)
            : C.Fleet && SlotIndex == 2 ? FMath::Max(0, U->TideReady - G.Tick)
            : C.Oni.Enabled() && SlotIndex == FOniRules::Blade ? FMath::Max(0, U->Oni.BladeReady - FMath::Max(0, G.Tick))
            : C.Oni.Enabled() && SlotIndex == FOniRules::Blink ? FMath::Max(0, U->Oni.BlinkReady - FMath::Max(0, G.Tick))
            : C.Oni.Enabled() && SlotIndex == FOniRules::Split ? FMath::Max(0, U->Oni.SplitReady - FMath::Max(0, G.Tick))
            : C.Oni.Enabled() && SlotIndex == FOniRules::Mask ? FMath::Max(0, U->Oni.MaskReady - FMath::Max(0, G.Tick))
            : C.GhostTamer.Enabled() ? FMath::Max(0, U->GhostTamer.ReadyAt(C.GhostTamer, SlotIndex) - FMath::Max(0, G.Tick))
            : C.Knight.Enabled() ? FMath::Max(0, U->Knight.ReadyAt(C.Knight, SlotIndex) - FMath::Max(0, G.Tick))
            : C.Necromancer.Enabled() ? FMath::Max(0, U->Necromancer.ReadyAt(SlotIndex) - FMath::Max(0, G.Tick))
            : SlotIndex == FRaiseShieldRules::Slot && C.RaiseShield.Enabled() ? FMath::Max(0, U->GuardReady - FMath::Max(0, G.Tick))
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
        const int32 Wait = U && Left > 0 ? U->CooldownWait(SlotIndex, Left) : 0;
        const FString Timing = U && U->Oni.Clone() && (SlotIndex == FOniRules::Split || SlotIndex == FOniRules::Mask)
            ? FString(TEXT("分身不可用")) : Key == TraitTip + 1 && !Unlocked ? FString(TEXT("突破后解锁"))
            : !Unlocked ? FString(TEXT("未解锁"))
            : C.Angel.Enabled() && Key == TraitTip && Stars >= 4 ? FString(TEXT("已升级"))
            : Wait > 0 ? FString::Printf(TEXT("%.1f 秒后冷却"), Wait * BattleTime::Seconds)
            : Left > 0 ? FString::Printf(TEXT("剩 %.1f 秒"), Left * BattleTime::Seconds)
            : U && C.Necromancer.Promoted && SlotIndex == FNecromancerRules::King && G.HasLivingKing(U->Serial)
                ? FString(TEXT("尸王在场"))
            : FString();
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
    if (U.OnTower())
        Status(TEXT("免疫异常状态"), TEXT("驻塔期间"), Green);
    const int32 Marks = U.Mage.Marks(G.Tick);
    const auto Auras = G.Auras(U);
    if (const int32 Left = G.FortuneTicks(U.Side))
        Status(G.Buffs[121].Name + TEXT(" · 技能触发率 100%"),
               FString::Printf(TEXT("剩 %.1f 秒"), Left * BattleTime::Seconds), Green);
    if (U.Curse.Active(G.Tick))
        Status(FString::Printf(TEXT("苦痛诅咒 · 防御 -%g%%"), double(U.Curse.DefenseDown * 100)),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Curse.Until - G.Tick) * BattleTime::Seconds), Red);
    if (U.Petrified(G.Tick))
    {
        const auto& Rules = G.Cards[U.Card].Spec(U.Form).Gargoyle;
        Status(FString::Printf(TEXT("石像 · 防御 +%g · 每秒恢复 %g%%"), double(Rules.Armor), double(Rules.HealPercent)),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.StoneUntil - G.Tick) * BattleTime::Seconds), Green);
    }
    if (Marks)
        Status(FString::Printf(TEXT("魔法印记 × %d"), Marks),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Mage.Until - G.Tick) * BattleTime::Seconds), Gold);
    if (Auras.Arcane > 0)
        Status(TEXT("奥术光环"), FString::Printf(TEXT("技能冷却 -%g%%"), double(Auras.Arcane * 100)), Blue);
    if (Auras.MagicAttack > 0)
        Status(TEXT("秘法光环"), FString::Printf(TEXT("魔法攻击 +%g%%"), double(Auras.MagicAttack * 100)), Green);
    if (Auras.Defense > 0)
        Status(TEXT("协同防御"), FString::Printf(TEXT("防御 +%g%%"), double(Auras.Defense * 100)), Green);
    if (Auras.Dark > 0)
        Status(TEXT("黑暗光环"), FString::Printf(TEXT("攻击 +%g%%"), double(Auras.Dark * 100)), Green);
    if (U.Raised())
        Status(U.ExpiresAt >= 0 ? TEXT("亡灵大军") : TEXT("黑暗降临"), U.ExpiresAt >= 0 ?
            FString::Printf(TEXT("剩 %.1f 秒"), (U.ExpiresAt - G.Tick) * BattleTime::Seconds) : FString(TEXT("永久")), Blue);
    if (U.TowerDebuffs.Aged(G.Tick))
    {
        const auto& D = U.TowerDebuffs;
        Status(FString::Printf(TEXT("衰老 · 生命上限 -%g%% · 攻速 -%g%%"),
            double((1 - D.AgeScale(G.Tick, D.AgeMul)) * 100), double((1 - D.AgeScale(G.Tick, D.AgeAttackMul)) * 100)),
            FString::Printf(TEXT("剩 %.1f 秒"), (D.AgeUntil - G.Tick) * BattleTime::Seconds), Red);
    }
    if (const auto Fear = Auras.FearOn(U, G.Tick); Fear.Active(G.Tick))
        Status(FString::Printf(TEXT("恐惧 · %g%% 攻击失败"), double(Fear.Chance * 100)),
            Fear.FromAura() ? FString(TEXT("光环范围内")) :
            FString::Printf(TEXT("剩 %.1f 秒"), (Fear.Until - G.Tick) * BattleTime::Seconds), Red);
    for (const auto& Pact : U.Knight.Pacts)
        Status(FString::Printf(TEXT("死亡契约 · 攻击 +%g"), double(Pact.Attack)),
            FString::Printf(TEXT("剩 %.1f 秒"), (Pact.Until - G.Tick) * BattleTime::Seconds), Green);
    if (U.Side == NeutralSide)
        Status(TEXT("中立怪"), U.ExpiresAt >= 0 ?
            FString::Printf(TEXT("%.1f 秒后消散"), (U.ExpiresAt - G.Tick) * BattleTime::Seconds) : FString(), Gold);
    if (U.Shielded(G.Tick))
        Status(G.Buffs[116].Name, FString::Printf(TEXT("剩 %.1f 秒"), (U.ShieldUntil - G.Tick) * BattleTime::Seconds), Gold);
    if (U.Guarding(G.Tick))
        Status(G.Buffs[109].Name, FString::Printf(TEXT("剩 %.1f 秒"), (U.GuardUntil - G.Tick) * BattleTime::Seconds), Green);
    if (U.BlocksHeal(G.Tick))
        Status(TEXT("诅咒 · 无法恢复生命"), FString::Printf(TEXT("剩 %.1f 秒"), (U.NoHealUntil - G.Tick) * BattleTime::Seconds), Red);
    if (U.Yomi.Active(G.Tick))
        Status(FString::Printf(TEXT("%s × %d"), *G.Buffs[111].Name, U.Yomi.Stacks),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Yomi.Until - G.Tick) * BattleTime::Seconds), Red);
    if (U.Oni.Stacks(G.Tick))
        Status(FString::Printf(TEXT("%s × %d"), *G.Buffs[112].Name, U.Oni.Hits),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Oni.MaskUntil - G.Tick) * BattleTime::Seconds), Gold);
    if (U.Oni.Clone())
        Status(FString::Printf(TEXT("鬼分身 · 攻击 %g%%"), double(U.Oni.Attack * 100)),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Oni.CloneUntil - G.Tick) * BattleTime::Seconds), Blue);
    if (U.Oni.BladeActive(G.Tick))
        Status(G.Buffs[114].Name + TEXT(" · ") + G.MagicAttackTip.Name,
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Oni.BladeUntil - G.Tick) * BattleTime::Seconds), Gold);
    if (const auto* ActiveDomain = G.GhostDomains.FindByPredicate([&](const FGhostDomain& D)
        { return D.Caster == U.Serial && D.Active(G.Tick); }))
        Status(FString::Printf(TEXT("多重鬼域 · 范围 %d 格"), ActiveDomain->Radius),
               FString::Printf(TEXT("剩 %.1f 秒"), (ActiveDomain->End - G.Tick) * BattleTime::Seconds), Gold);
    if (const auto DomainDebuff = G.GhostDomainDebuff(U); DomainDebuff.Active())
        Status(TEXT("多重鬼域"),
               FString::Printf(TEXT("双速 -%g%% · 回血 -%g%%"),
                              double(DomainDebuff.SlowFraction * 100), double(DomainDebuff.HealReduceFraction * 100)), Red);
    if (U.Angel.Sword(G.Tick))
        Status(G.Buffs[115].Name, FString::Printf(TEXT("剩 %.1f 秒"), (U.Angel.SwordUntil - G.Tick) * BattleTime::Seconds), Gold);
    const auto& Gear = U.Gear;
    auto GearStatus = [&](const FString& Name, int32 End, L Color)
    {
        if (End > 0 && G.Tick < End)
            Status(Name, FString::Printf(TEXT("剩 %.1f 秒"), (End - G.Tick) * BattleTime::Seconds), Color);
    };
    if (Gear.CarryingSoul(G.Tick))
        GearStatus(TEXT("携魂 ") + G.Cards[Gear.Soul.Card].BattleName(U.Side, Gear.Soul.Form), Gear.SoulUntil, Green);
    if (Gear.Charge.Card >= 0) GearStatus(TEXT("盾中藏雷"), U.GuardUntil, Gold);
    if (const auto* Contract = G.Buffs.Find(Equipment::ContractBuff))
        GearStatus(Contract->Name, Gear.ContractUntil, Red);
    else
        GearStatus(TEXT("缄默契约"), Gear.ContractUntil, Red);
    if (G.LegacyContract())
        GearStatus(TEXT("契约免疫"), Gear.LegacyContractImmunityUntil(), Green);
    GearStatus(TEXT("噤声蜡印"), Gear.WaxUntil, Red);
    GearStatus(TEXT("渡魂骨笛"), Gear.FluteUntil, Green);
    GearStatus(TEXT("妖刀村正"), Gear.MuramasaUntil, Green);
    GearStatus(TEXT("摄魂战盔"), Gear.HelmUntil, Green);
    for (const auto* Barrier : {&Gear.Entry, &Gear.Feather, &Gear.Guard, &Gear.Earring})
        if (Barrier->Active(G.Tick))
            GearStatus(FString::Printf(TEXT("装备护盾 %g"), double(Barrier->Amount)), Barrier->Until, Gold);
    if (U.Ward.Active(G.Tick))
        Status(FString::Printf(TEXT("护盾 %g / %g"), double(U.Ward.Amount), double(U.Ward.Maximum)),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Ward.Until - G.Tick) * BattleTime::Seconds), Gold);
    for (int32 Index : {0, 2})
    {
        if (Index && U.OnTower()) continue;
        const int32 Until = Index ? G.SlowEnd(U.Side) : G.HasteEnd(U.Side);
        if (G.Tick >= 0 && Until > G.Tick)
            Status(G.Skills[Index]->GetStringField(TEXT("name")),
                   FString::Printf(TEXT("剩 %.1f 秒"), (Until - G.Tick) * BattleTime::Seconds), Index ? Red : Green);
    }
    if (U.Frost.Stunned(G.Tick))
        Status(TEXT("眩晕 · 无法行动"), FString::Printf(TEXT("剩 %.1f 秒"), (U.Frost.StunUntil - G.Tick) * BattleTime::Seconds), Gold);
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
    if (U.SpellPoison.Active(G.Tick))
    {
        const auto& Source = U.SpellPoison.Owner;
        const float Damage = float(G.MaxHP(U) * G.Cards[Source.Card].Spec(Source.Form).Necromancer.PoisonFraction);
        Status(FString::Printf(TEXT("%s · -%g/秒"), *G.Buffs[104].Name, Damage),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.SpellPoison.Until - G.Tick) * BattleTime::Seconds), Red);
    }
    if (U.Infection.Active(G.Tick))
    {
        const auto& Source = U.Infection.Owner;
        const float Damage = float(G.Cards[Source.Card].Spec(Source.Form).Zombie.Damage(G.MaxHP(U)));
        Status(FString::Printf(TEXT("%s · -%g/秒"), *G.Buffs[105].Name, Damage),
               U.Infection.AuraAt == G.Tick ? FString(TEXT("持续中")) :
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Infection.Until - G.Tick) * BattleTime::Seconds), Red);
    }
    if (Auras.Blood > 0)
        Status(TEXT("吸血光环"), FString::Printf(TEXT("吸血 %.0f%%"), double(Auras.Blood * 100)), Blue);
    if (U.Bats.Active(G.Tick))
        Status(FString::Printf(TEXT("%s · -%g/秒"), *G.Buffs[119].Name, double(U.Bats.Damage)),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.Bats.Until - G.Tick) * BattleTime::Seconds), Red);
    if (U.Sealed(G.Tick))
        Status(G.Buffs[118].Name + TEXT(" · 禁用主动技能"),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.SealUntil - G.Tick) * BattleTime::Seconds), Red);
    if (U.PossessedAt >= 0)
        Status(TEXT("附身"), TEXT("已转阵营"), Blue);
    if (U.Diseased(G.Tick))
        Status(FString::Printf(TEXT("%s · 攻击 -%g%%"), *G.Buffs[107].Name, double((1 - U.DiseaseMul) * 100)),
               FString::Printf(TEXT("剩 %.1f 秒"), (U.DiseaseUntil - G.Tick) * BattleTime::Seconds), Red);
    const auto& Card = G.Cards[U.Card];
    const auto& Zombie = Card.Spec(U.Form).Zombie;
    const float Regen = float(Zombie.Regeneration(U.Stars(Card), G.MaxHP(U)));
    if (Regen > 0)
        Status(Card.StarSkills[Zombie.RegenSlot - 1].Name, FString::Printf(TEXT("+%g/秒"), Regen), Green);
    const TCHAR* Actions[] = {TEXT("默认行动"), TEXT("攻击"), TEXT("行进"), TEXT("施法"), TEXT("等待"), TEXT("禁用技能")};
    const FString Rule = U.AI.LastRule ? FString::Printf(TEXT("AI 规则 %d"), U.AI.LastRule) : FString(TEXT("AI"));
    const FString Action = FString(Actions[int32(U.AI.Last)]) + (U.AI.Locked >= 0 ? TEXT(" · 锁定") : TEXT(""));
    Status(Rule, Action, Blue);

    return Lines;
}

void FPaint::MeasureTower(float Width)
{
    if (HasHandDetail() || Inspection.Card != INDEX_NONE || !G.Tiles.IsValidIndex(H.Selected)) return;
    const auto& T = G.Tiles[H.Selected];
    if (T.Site != ESite::Tower || T.Garrisoned()) return;
    if (T.Ship())
    {
        TowerDetails.Skills.AddDefaulted();
        TowerDetails.ContentHeight = 162;
        return;
    }
    const auto& Row = G.Towers[T.Tower];
    const int32 Count = Row->GetArrayField(TEXT("abilities")).Num();
    for (int32 I = 0; I < Count; ++I)
    {
        const auto Body = TowerUI::AbilityDetail(Row, G.TowerStats[T.Tower], I);
        const auto& Ability = G.TowerStats[T.Tower].AbilityAt(I);
        const auto& Lines = TowerDetails.Skills.Add_GetRef(Wrap(Body, Ability.Spans, Width - 32, FTowerDetails::FontSize));
        TowerDetails.ContentHeight += FTowerDetails::HeadingH + Lines.Num() * FTowerDetails::LineH + FTowerDetails::Gap;
    }
}

void FPaint::TowerInfo(const FTile& T, float X, float Y, float Width, float Height)
{
    using namespace TowerUI;
    const auto& Row = G.Towers[T.Tower];
    const auto& Stats = G.TowerStats[T.Tower];
    const auto* Laser = Stats.Skill(3024);
    const L Team = T.Side ? Red : Blue;
    const float CX = X + Width / 2, Right = X + Width;
    Text(FString::Printf(TEXT("(%d, %d)"), H.Selected % G.Cols, H.Selected / G.Cols),
         X + 138, Y + 19, 14, Dim, 72);
    Button(TEXT("定位地块"), Right - 158, Y + 5, 86, 30, A::Follow, H.Selected, false, 14);
    if (T.Ship())
    {
        const auto& Vessel = T.TowerState.Ship;
        const auto& R = G.ShipRules(T);
        const auto& Level = R.Levels[T.Level - 1];
        const bool Full = T.Level >= Vessel.Cap;
        const float MidX = CX + 32;
        Art(AbbeySite(G, T), X + 7, Y + 43, 65, 65);
        Text(FString::Printf(TEXT("%s · %s   Lv.%d / %d"), T.Side == H.MySide() ? TEXT("我方") : TEXT("敌方"),
              *SiteName(G, T, H.MySide()), T.Level, Vessel.Cap), MidX, Y + 57, 17, Team, Width - 82);
        Text(FString::Printf(TEXT("生命 %.0f / %.0f     防御 %.0f"), double(T.HP), double(T.MaxHP), double(Level.Defense)),
             MidX, Y + 81, 14, Paper, Width - 82);
        Box(X + 78, Y + 96, Width - 94, 5, Deep, 2);
        Box(X + 78, Y + 96, (Width - 94) * FMath::Clamp(float(T.HP / T.MaxHP), 0.f, 1.f), 5, Team, 2);
        auto Write = [&](const FString& Label, float Offset, L Color)
        {
            Text(Label, CX, Y + Offset, 14, Color, Width - 24);
        };
        Write(FString::Printf(TEXT("攻击 %.1f    攻速 %.2f    暴击 %.0f%%    射程 %d 格"),
              double(Vessel.Attack), double(Vessel.Rate), double(Level.Crit)*100, R.Range), 122, Paper);
        Write(Full ? FString(TEXT("噬魂战舰    已达等级上限")) :
              FString::Printf(TEXT("噬魂战舰    升级经验   %d / %d"), Vessel.XP, Level.XP), 148, Gold);
        Box(X + 16, Y + 162, Width - 32, 5, Deep, 2);
        Box(X + 16, Y + 162, (Width - 32) * (Full ? 1.f : float(Vessel.XP) / Level.XP), 5, RGB(0xbc98ef), 2);
        Write(FString::Printf(TEXT("炮击半径 %d 格    船长攻击加成 +%.1f"), int32(R.ShellRadius),
              double(Vessel.CaptainPower * Level.PowerShare)), 187, Paper);
        if (G.ShipAura(T))
            Write(FString::Printf(TEXT("压制光环    每高一星 +%.0f%%   每高一阶 +%.0f%%"),
                  double(R.StarBonus)*100, double(R.RankBonus)*100), 216, Green);
        else Write(FString::Printf(TEXT("压制光环    需三星及船体 %d 级"), R.AuraLevel), 216, Dim);
        if (G.ShipRevives(T))
            Write(FString::Printf(TEXT("亡灵复仇    待复活 %d    冷却 %.1f 秒"), Vessel.Souls.Num(),
                  FMath::Max(0, Vessel.ReviveAt - G.Tick) * BattleTime::Step), 244, Green);
        else Write(FString::Printf(TEXT("亡灵复仇    需四星及船体 %d 级"), R.ReviveLevel), 244, Dim);
        Box(X + 14, Y + 263, Width - 28, 1, Edge);
        if (G.Gunship(T))
        {
            const bool Charging = Vessel.Phase == ETowerPhase::Charging, Firing = Vessel.Phase == ETowerPhase::Firing;
            const double Ticks = Charging ? (R.Charge - double(Vessel.ChargeWork)) / double(Vessel.RateFactor)
                                         : (Firing ? R.Duration : R.Cooldown) - (G.Tick - Vessel.PhaseAt);
            Write(FString::Printf(TEXT("%d 向激光加农炮    %s %.1f 秒"), R.Rays, Charging ? TEXT("蓄力") :
                  Firing ? TEXT("发射") : TEXT("冷却"), FMath::Max(0., Ticks) * BattleTime::Step), 285, Gold);
            Write(FString::Printf(TEXT("每秒 %.0f 物理伤害    持续 %g 秒"), double(Vessel.Attack * R.Laser),
                  R.Duration * BattleTime::Step), 313, Paper);
        }
        else
        {
            Write(FString::Printf(TEXT("幽冥炮舰    需进阶及船体 %d 级"), R.Cap5), 285, Dim);
            Write(FString::Printf(TEXT("已封存灵魂 %d    船长 %d 星"), Vessel.Souls.Num(), Vessel.Stars), 313, Paper);
        }
        return;
    }
    Art(TowerIcon(Row), X + 6, Y + 41, 63, 63);
    const float Mid = X + 70 + (Width - 80) / 2;
    Text(FString::Printf(TEXT("%s · %s  Lv.%d"), T.Side == H.MySide() ? TEXT("我方") : TEXT("敌方"),
                         *Row->GetStringField(TEXT("name")), T.Level), Mid, Y + 56, 18, Team, Width - 84);
    Text(FString::Printf(TEXT("生命 %.0f / %.0f"), double(T.HP), double(T.MaxHP)), X + 133, Y + 81, 14, Paper, 124);
    Text(Row->GetStringField(TEXT("tag")), Right - 79, Y + 81, 14, Dim, Width - 212);
    Box(X + 71, Y + 96, Width - 85, 5, Deep, 2);
    Box(X + 71, Y + 96, (Width - 85) * FMath::Clamp(float(T.HP / T.MaxHP), 0.f, 1.f), 5, Team, 2);

    const int32 Attack = Row->GetIntegerField(TEXT("atk"));
    const double Speed = Row->GetNumberField(TEXT("atkSpeed"));
    const float Col = (Width - 16) / 4;
    auto Stat = [&](int32 Index, const FString& Label)
    {
        Text(Label, X + 8 + (Index + .5f) * Col, Y + 118, 14, Paper, Col - 3);
    };
    if (Stats.Portal())
    {
        Stat(0, FString::Printf(TEXT("名额 %d"), Stats.PortalCapacity()));
        Stat(1, FString::Printf(TEXT("防御 %d"), Row->GetIntegerField(TEXT("defense"))));
        Stat(2, FString::Printf(TEXT("冷却 %g秒"), double(Stats.Trait.Param[2])));
        Stat(3, FString::Printf(TEXT("工期 %g秒"), double(Stats.Trait.Param[0])));
        const int32 Left = T.TowerState.ReadyAt[0] - G.Tick;
        Text(G.TowerBuilding(T) ? FString(TEXT("施工中")) : Left > 0 ?
             FString::Printf(TEXT("冷却中  %.1f 秒"), Left * BattleTime::Step) :
             FString::Printf(TEXT("剩余名额  %d / %d"), G.PortalSlots(T.Side,H.Selected), Stats.PortalCapacity()),
             CX, Y+141, 16, Left > 0 ? Gold : Green);
    }
    else
    {
        Stat(0, FString::Printf(TEXT("攻击 %d"), Attack));
        Stat(1, FString::Printf(TEXT("防御 %d"), Row->GetIntegerField(TEXT("defense"))));
        Stat(2, Laser || !Speed ? TEXT("攻速 —") : FString::Printf(TEXT("攻速 %g"), Speed));
        Stat(3, FString::Printf(TEXT("暴击 %g%%"), Row->GetNumberField(TEXT("crit"))));
        Text(FString::Printf(TEXT("%s · %s · %s"), Stats.Skill(3071) ? TEXT("无伤害") : AttackType(Row), AttackPattern(Row, Laser != nullptr),
                             Row->GetIntegerField(TEXT("target")) == 1 ? TEXT("地面") : TEXT("地面/空中")),
             X + 114, Y + 141, 14, Paper, 208);
        Text(FString::Printf(TEXT("%s %g"), Laser ? TEXT("发射秒伤") : TEXT("秒伤"), Attack * (Laser ? double(Laser->Param[1]) : Speed)),
             Right - 64, Y + 141, 14, Paper, Width - 231);
    }

    const auto Extra = SkillRange(G, T);
    const auto Phase = G.LaserPhase(H.Selected);
    auto ShowTarget = [&](float At)
    {
        const auto* Target = G.TowerTargets[T.Side].Find(Row->GetIntegerField(TEXT("kind")));
        const FAIRef Seek = Target ? *Target : FAIRef{Row->GetIntegerField(TEXT("seek"))};
        Text(TEXT("AI  ") + H.AIEditor.TowerLabel(G.AI, Seek), CX + 81, At, 14, Target ? Green : Dim, 151);
    };
    {
        TGuardValue<bool> LegendColors(GoldNumbers, false);
        const L RangeColor = Laser ? RGB(0xffb054) : Team;
        Box(X + 20, Y + 163, 28, 2, RangeColor);
        Text(Stats.Portal() ? FString::Printf(TEXT("投兵范围 %d 格"), Stats.PortalRadius()) :
             Laser ? TEXT("攻击范围 整排") : FString::Printf(TEXT("攻击范围 %g 格"), Row->GetNumberField(TEXT("range"))),
             X + 108, Y + 164, 14, RangeColor, 112);
        if (Extra.Radius >= 0)
        {
            for (int32 I = 0; I < 3; ++I) Box(CX + 12 + I * 11, Y + 163, 7, 2, Gold);
            Text(FString::Printf(TEXT("%s %d 格"), Extra.Label, Extra.Radius), CX + 102, Y + 164, 14, Gold, 112);
        }
        else if (Phase != ETowerPhase::Idle)
        {
            const TCHAR* Label = LaserCountdownLabel(Phase);
            float Progress = G.LaserProgress(H.Selected);
            if (Phase == ETowerPhase::Firing) Progress = 1 - Progress;
            if (Label)
                Text(FString::Printf(TEXT("%s %.1f 秒"), Label, G.LaserRemaining(H.Selected) * BattleTime::Step),
                     CX + 81, Y + 162, 14, Gold);
            const float BarY = Y + (Label ? 173 : 163);
            Box(CX + 18, BarY, 126, 3, Deep);
            Box(CX + 18, BarY, 126 * Progress, 3, Gold);
        }
        else if (!Stats.Portal()) ShowTarget(Y + 164);
    }

    const float Top = Y + FTowerDetails::Top, View = Height - FTowerDetails::Top - 6;
    BeginList(H.UnitDetails, X + 7, Top, Width - 15, View, FTowerDetails::LineH, TowerDetails.ContentHeight);
    float At = Top - H.UnitDetails.Offset;
    for (int32 I = 0; I < TowerDetails.Skills.Num(); ++I)
    {
        Box(X + 10, At, Width - 20, 1, Edge);
        Text(AbilityRole(Stats, I), X + 33, At + 14, 14, Dim);
        Text(Ability(Row, I, TEXT("name")), X + 107, At + 14, 16, Gold, 106);
        if (Extra.Radius >= 0 && (Stats.AbilityAt(I).Id == 3069 || (!I && Stats.Trait.Id != 3065)))
            ShowTarget(At + 14);
        if (I == 0 && Stats.Trait.Id == 3065)
            Text(FString::Printf(TEXT("灵魂 %d / %d"), T.TowerState.Souls, int32(Stats.Trait.Param[0])),
                 Right - 67, At + 14, 14, Blue);
        if (I && Stats.Skills[I - 1].Cooldown > 0)
        {
            const int32 Left = T.TowerState.ReadyAt[I - 1] - FMath::Max(0, G.Tick);
            Text(Left > 0 ? FString::Printf(TEXT("剩 %.1f 秒"), Left * BattleTime::Step) : TEXT("冷却完毕"),
                 Right - 67, At + 14, 14, Left > 0 ? Blue : Green);
        }
        At += FTowerDetails::HeadingH;
        for (const auto& DetailLine : TowerDetails.Skills[I])
        {
            float Pen = X + 14;
            for (const auto& Run : DetailLine.Runs)
            {
                TowerRun(Run, Stats.AbilityAt(I), Pen, At, FTowerDetails::FontSize, FTowerDetails::LineH);
                Pen += Run.Width;
            }
            At += FTowerDetails::LineH;
        }
        At += FTowerDetails::Gap;
    }
    EndList();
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
    if (PoolPreview || HasHandDetail())
    {
        HandDetail(X, Y, Width);
        return;
    }
    TGuardValue<bool> Highlight(GoldNumbers, true);
    Frame(X, Y, Width, Height, Panel, RGB(0xb39246));
    Hit(X, Y, Width, Height, A::None);
    const bool Tower = !TowerDetails.Skills.IsEmpty();
    const TCHAR* Title = Tower ? TEXT("防御塔详情") :
                         G.Tiles.IsValidIndex(H.Selected) && G.Tiles[H.Selected].CastleCamp() &&
                             Inspection.Card == INDEX_NONE ? TEXT("主城召唤") :
                         Inspection.Soldier && Inspection.Soldier->OnTower() ? TEXT("箭塔详情") :
                         Inspection.Soldier ? TEXT("士兵详情") :
                         Inspection.Card != INDEX_NONE ? TEXT("兵种详情") : TEXT("选中详情");
    Text(Title, X + 52, Y + 19, 16, Gold);
    Button(TEXT("关闭"), X + Width - 65, Y + 5, 58, 30, A::Close, 0, false, 14);
    Box(X + 10, Y + 37, Width - 20, 1, Edge);
    if (Tower)
    {
        TowerInfo(G.Tiles[H.Selected], X, Y, Width, Height);
        return;
    }
    if (Inspection.Card != INDEX_NONE)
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
        Text(FString::Printf(TEXT("Lv.%d     生命  %.0f / %.0f"), T.Level, double(T.HP), double(T.MaxHP)), CX, Y + 86, 16, Paper);
        FString Info;
        TArray<FTextPart, TInlineAllocator<4>> CampInfo;
        float Progress = -1;
        if (T.Side == H.MySide() && T.Income > 0)
        {
            Progress = IncomeProgress(T);
            Info = FString::Printf(TEXT("产金 +%d 金币    %.1f / 1.0 秒"), T.Income, double(T.Timer) * BattleTime::Seconds);
        }
        else if (T.Income)
            Info = FString::Printf(TEXT("每秒产出   +%d 金币"), T.Income);
        if (T.TemporaryCamp())
        {
            const auto& Spec = G.Cards[T.Card].Spec(T.CampForm());
            const FString Stars = T.Level > 1 ? FString(TEXT("突破")) : FString::Printf(TEXT("%d 星"), T.CampStars);
            if (G.CampBuilding(T))
            {
                const int32 Left = G.CampStart(T) - G.Tick;
                Progress = G.SiteBuildProgress(T, H.Accumulator);
                Info = FString::Printf(TEXT("%s    建造中    剩余 %.1f 秒"), *Stars, Left * BattleTime::Step);
            }
            else
            {
                const int32 Age = G.Tick - G.CampStart(T);
                const int32 Interval = Spec.SpawnTicks();
                Progress = float(Age % Interval) / Interval;
                Info = FString::Printf(TEXT("%s    每 %g 秒出兵    剩余 %.1f 秒"), *Stars,
                    Interval * BattleTime::Step, (G.CampEnd(T, Spec) - G.Tick) * BattleTime::Step);
            }
        }
        else if (T.Site == ESite::Camp)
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
                CampInfo.Add({FString::Printf(TEXT("%.1f"), double(T.Timer)), Gold});
                CampInfo.Add({FString::Printf(TEXT("/ %.1f 秒"), double(Spec.Spawn)), Dim});
            }
            if (Full)
                CampInfo.Add({TEXT("已满员"), Gold});
            else if (Progress >= 1)
                CampInfo.Add({TEXT("等待空位"), Dim});
        }
        const bool Castle = G.HandMode && T.Site == ESite::Castle;
        auto ProgressBar = [&](float Top, float Fraction, L Color)
        {
            Box(X + 11, Top, Inner - 2, 6, Deep, 3);
            Box(X + 11, Top, (Inner - 2) * Fraction, 6, Color, 3);
        };
        if (!CampInfo.IsEmpty())
            ColoredLine(MoveTemp(CampInfo), CX, Y + 104, 15, Inner);
        else
            Text(Info, CX, Y + (Castle ? 108 : Progress >= 0 ? 104 : 111), 15, Dim, Inner);
        if (Progress >= 0)
            ProgressBar(Castle ? Y + 121 : By - 8, Progress, T.Income || G.SiteBuilding(T) ? Gold : Blue);
        if (Castle)
        {
            const auto Race = G.CastleRaces[T.Side];
            if (Race == ECastleRace::Undead)
            {
                const int32 Next = G.Hands[T.Side].NextCastleCamp;
                const int32 Left = FMath::Max(0, Next - FMath::Max(0, G.Tick));
                // Blocked camps retry every second between regular spawn times.
                const int32 Interval = Next % CastleTraits::CampInterval == 0 ? CastleTraits::CampInterval : BattleTime::Hz;
                Description(FString::Printf(TEXT("%s    %.1f 秒"), Hall::Trait(Race), Left * BattleTime::Step),
                            CX, Y + 144, 16, Inner);
                ProgressBar(Y + 158, 1.f - Phase(Left, Interval), Blue);
            }
            else
                Description(Hall::Trait(Race), CX, Y + 150, 16, Inner);
        }
    }
    else
    {
        FString Desc = T.Terrain ? TerrainInfo(G, T) : G.HandMode ? FString(TEXT("请将手牌拖到高亮地块")) :
                       FString(TEXT("请选择我方可建造标识"));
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
    Button(TEXT("我方输出 / 承伤"), X + 10, Y + 8, Tab, 32, A::Report, 0, H.Report == 0, 15);
    Button(TEXT("敌方输出 / 承伤"), X + 16 + Tab, Y + 8, Tab, 32, A::Report, 1, H.Report == 1, 15);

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
        auto Value = [&](int32 Id) { return float(K ? Stats[Id].Taken : Stats[Id].DPS()); };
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
                                  : FString::Printf(TEXT("%s/s    %s"), *ReportNumber(Amount), *ReportNumber(double(Stats[Id].Damage)));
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
// Presentation only. A marker can move a few pixels away from its anchor in
// a scrum, never the soldier or the ground point used by click-to-pan.
struct FMiniUnit
{
    FVector2D Anchor, Point;
    double Radius;
    int32 Side;
    bool Fighting;
};
using FMiniUnits = TArray<FMiniUnit, TInlineAllocator<128>>;

static void PlaceMiniUnits(FMiniUnits& Units, FVector2D Min, FVector2D Max)
{
    constexpr double MaxShift = 4.5;
    auto Constrain = [&](FMiniUnit& U)
    {
        U.Point = U.Anchor + (U.Point - U.Anchor).GetClampedToMaxSize(MaxShift);
        const double Pad = U.Radius + .8;
        U.Point.X = FMath::Clamp(U.Point.X, Min.X + Pad, Max.X - Pad);
        U.Point.Y = FMath::Clamp(U.Point.Y, Min.Y + Pad, Max.Y - Pad);
    };
    for (auto& U : Units) Constrain(U);
    // Keep army order stable. Chains of touching markers take several passes
    // to spread out, while sparse groups exit after the first pass.
    for (int32 Pass=0; Pass<5; ++Pass)
    {
        bool Moved=false;
        for (int32 I=0; I<Units.Num(); ++I)
            for (int32 J=I+1; J<Units.Num(); ++J)
            {
                auto& A=Units[I];
                auto& B=Units[J];
                const double Gap=A.Radius+B.Radius+.65;
                if (FMath::Abs(B.Point.X-A.Point.X)>=Gap) continue;
                const auto D=B.Point-A.Point;
                if (D.SizeSquared()>=Gap*Gap) continue;
                const double Distance=D.Size();
                const auto Delta=(Distance>.01 ? D/Distance : FVector2D(1,0)) * ((Gap-Distance)*.5);
                A.Point-=Delta;
                B.Point+=Delta;
                Constrain(A);
                Constrain(B);
                Moved=true;
            }
        if (!Moved) break;
    }
}

static void MiniUnits(const FBattle& G, const FMarch& March, const TArray<FVector>& Centers,
                      float Alpha, TFunctionRef<FVector2D(FVector)> Project, FMiniUnits& Out)
{
    for (const auto& U : G.Army)
    {
        if (U.HP<=0 || !Centers.IsValidIndex(U.Cell)) continue;
        FVector Foot=Centers[U.Cell];
        if (const auto* Pose=March.Find(U.Serial); Pose && !U.OnTower())
        {
            // Ignore sprite lift and the presentation offset of melee weapons.
            Foot=Pose->Free ? FMath::Lerp(Pose->BeginFoot,Pose->EndFoot,Alpha)
                : Pose->Foot(Centers,U,Alpha,G.Cards[U.Card].Spec(U.Form).Flying);
        }
        auto Point=Project(Foot);
        if (U.OnTower()) Point.Y-=5;
        const double R=FMath::Clamp(2.65+6.5*G.BodyRadius(U)/FBattle::GridScale,3.2,5.1);
        const bool Fighting=U.Recovery>0 || (U.CastingUntil>0 && U.CastingUntil>G.Tick) ||
            (U.AI.Plan.Kind==EAIIntent::Attack && U.AI.Plan.Step<0 && U.AI.Plan.Target.Kind!=EAITarget::None);
        Out.Add({Point,Point,R,U.Side,Fighting});
    }
}

void FPaint::MiniMap()
{
    Frame(1569, 67, 342, 178);
    Text(TEXT("战术小地图"), 1623, 86, 16, Gold);
    Text(TEXT("点击或拖动定位"), 1850, 86, 13, Dim);
    const float X = 1582, Y = 106, Width = 316, Height = 128;
    Box(X - 2, Y - 2, Width + 4, Height + 4, Deep);
    Box(X, Y, Width, Height, RGB(0x192031));
    Hit(X, Y, Width, Height, A::Minimap);
    const FVector2D Span = H.Table->Span();
    auto ToMap = [&](FVector World)
    { return FVector2D(X + Width * (.5 + World.Y / Span.X), Y + Height * (.5 - World.X / Span.Y)); };
    const float Dx = Width * (H.Table->bLegacy ? H.Table->StepY() : H.Table->StepX()) / Span.X;
    const float Dy = Height * (H.Table->bLegacy ? H.Table->StepX() : H.Table->StepY()) / Span.Y;
    const int32 Base = Z;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
    {
        auto& T = G.Tiles[I];
        auto P = ToMap(H.Table->Centers[I]);
        const L C = T.Terrain == 103 ? RGB(0xae5733)
                  : T.Terrain == 104 ? RGB(0x518195)
                  : T.Terrain == 101 ? RGB(0x54764a)
                  : T.Terrain == 102 ? RGB(0x14629d)
                  : T.Side == 0 ? RGB(0x234561) : T.Side == 1 ? RGB(0x572e42) : RGB(0x38364b);
        Z = Base;
        Box(P.X - (Dx-1)*.5, P.Y - (Dy-1)*.5, Dx-1, Dy-1, C);
        if (T.Site != ESite::Empty)
        {
            const L Side = T.Side==0 ? Blue : T.Side==1 ? Red : Gold;
            if (T.Site==ESite::Castle)
            {
                Box(P.X-7, P.Y-6, 14, 12, Deep, 2);
                Box(P.X-5.5, P.Y-2, 11, 7, Side);
                for (int32 K : {-4,0,4}) Box(P.X+K-1.5, P.Y-5, 3, 4, Side);
                Box(P.X-1.5, P.Y+1, 3, 4, Deep, 1);
            }
            else
            {
                Box(P.X-4, P.Y-4, 8, 8, Deep, 1);
                Box(P.X-2.8, P.Y-2.8, 5.6, 5.6, Side);
            }
        }
    }
    Z = Base + 8;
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
        Draw::MakeLines(List, ++Z, Geo.ToPaintGeometry(), Line, ESlateDrawEffect::None, Paper.CopyWithNewOpacity(.78f), true, 1.35f * S);
    }

    FMiniUnits Units;
    MiniUnits(G,H.Table->March,H.Table->Centers,FMath::Clamp(H.Accumulator*BattleTime::Hz,0.f,1.f),ToMap,Units);
    PlaceMiniUnits(Units,{X,Y},{X+Width,Y+Height});
    // Draw the view outline underneath. Batch all marker rims, fills and
    // centres into three Slate layers, even during a mass deployment.
    const int32 Layer=Z;
    auto Marker=[&](FVector2D P,float R,L Tint,bool Fighting)
    {
        auto Circle=[&](int32 At,float Radius,L Color)
        {
            FSlateRoundedBoxBrush Brush(L::White,Radius*S);
            Draw::MakeBox(List,At,Rect(P.X-Radius,P.Y-Radius,2*Radius,2*Radius),&Brush,
                          ESlateDrawEffect::NoPixelSnapping,Color);
        };
        Circle(Layer+1,R+.8f,Deep);
        Circle(Layer+2,R,Tint);
        if (Fighting) Circle(Layer+3,R*.36f,Paper);
        else Circle(Layer+3,R-1.35f,RGB(0x112233));
    };
    for (const auto& U : Units)
        Marker(U.Point,U.Radius,U.Side==0 ? Blue : U.Side==1 ? Red : Gold,U.Fighting);
    Marker({1686,86},3.7f,Dim,false);
    Marker({1742,86},3.7f,Paper,true);
    Z=Layer+3;
    Text(TEXT("待战"),1710,86,13,Dim);
    Text(TEXT("交战"),1766,86,13,Dim);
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
        const bool Selected = Inspection.Soldier && Inspection.Soldier->Side == H.MySide() && Inspection.Card == Group.Id &&
                              Card.BattleForm(H.MySide(), Inspection.Form) == Group.Form;
        if (I)
            Box(Left, Top + 9, 1, Height - 18, Edge);
        if (Selected)
        {
            Gradient(Left + 2, Top, Step - 4, Height, L::Transparent, RGB(0xffda67, .12f));
            Box(Left + 9, Top + Height - 3, Step - 18, 2, Gold, 1);
        }
        // Rarity belongs to the unit, independently of the selection highlight and star progress.
        const float CrestWidth = Mobile ? 94 : 128;
        if (G.IsPlayerCard(Group.Id))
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
        if (G.IsPlayerCard(Group.Id))
            StarRow(Card, Group.Form == EUnitForm::Advanced, Center, Row, Mobile ? 13 : 17);
        else
            Text(TEXT("中立"), Center, Row, Mobile ? 13 : 17, Grade[Card.Rank]);
        Hit(Left, Top, Step, Height, A::Troop, Group.Id, int32(Group.Form));
    }
    EndList();
}

#include "ZEquipmentUI.inl"
#include "ZHandUI.inl"
#include "ZWheelFX.inl"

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
    if (G.HandMode)
        Text(TEXT("我的卡组"), X + Width / 2, Y + 26, Mobile ? 22 : 25, Gold);
    else
    {
        const FString Hint = G.Data->GetStringField(TEXT("battleDeckHint"));
        const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const float HintWidth = Measure->Measure(FStringView(Hint), FontFor(20)).X / Pixels;
        Text(Hint, HintX + FMath::Min(HintWidth, MaxWidth) * .5f, Y + 26, 20, Gold, MaxWidth);
    }
    Button(TEXT("收起"), ButtonX, Y + 8, 80, 36, A::BattleDeck);

    const auto& Deck = G.Deck[H.MySide()];
    const int32 Slots = FMath::Max(DeckSize, Deck.Num());
    const float Step = (Width - 20) / Slots;
    for (int32 I = 0; I < Deck.Num(); ++I)
    {
        const float Left = X + 14 + Step * (I + .5f * (Slots - Deck.Num()));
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
    const bool Compact = Mobile && G.HandMode;
    const float GoldY = Y + (Compact ? 28 : 38);
    const float CoinSize = Compact ? 23 : 31;
    Art(TEXT("card_hd/icons/coin"), X + 9, GoldY - CoinSize / 2, CoinSize, CoinSize);
    Text(FString::FromInt(G.Gold[H.MySide()]), X + 84, GoldY, Compact ? 23 : Mobile ? 27 : 32, Gold, 80);
    Text(FString::Printf(TEXT("+%d/s"), Coins), X + (Mobile ? 173 : 266), GoldY, Compact ? 15 : 18, Green, 55);
    if (Mobile)
    {
        if (!G.HandMode)
            Text(FString::Printf(TEXT("建筑 %d  击杀 %d"), Structures, G.Kills[H.MySide()]), X + 104, Y + 87, 14, Dim, 190);
        Frame(236, 9, 177, 35, RGB(0x121122, .84));
        Text(FString::Printf(TEXT("在场 %d     金矿 ×%d"), Count, Mines), 324, 26, 16, Blue, 164);
    }
    else
    {
        Text(FString::Printf(TEXT("金矿 ×%d"), Mines), X + 180, Y + 38, 17, Dim);
        if (G.HandMode)
        {
            const float Btn = G.SpecialPool.IsEmpty() ? 144 : 94;
            PopupButton(TEXT("我的卡组"), X + 11, Y + 67, Btn, 38, A::BattleDeck, 16);
            PopupButton(TEXT("抽牌概率"), X + Btn + 18, Y + 67, Btn, 38, A::Odds, 16);
            if (!G.SpecialPool.IsEmpty())
                PopupButton(TEXT("特殊牌池"), X + 213, Y + 67, 94, 38, A::SpecialPool, 16);
        }
        else
        {
            PopupButton(TEXT("兵营建造概率    ·    查看详情"), X + 11, Y + 62, 296, 33, A::Odds, 15);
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
            PopupButton(TEXT("我的卡组"), 460, Y + 14, 84, 25, A::BattleDeck, 14);
            Frame(1460, Y + 10, 446, Height - 14);
            Text(TEXT("指挥官主动技能"), 1540, Y + 27, 16, Gold);
        }
    }
    if (G.HandMode)
    {
        const int32 Side = H.MySide();
        const auto& Rules = G.HandConfig;
        const auto& Hand = G.Hands[Side];
        const bool Locked = G.Tick < Rules.RecruitUnlock;
        const int32 Wait = (Locked ? Rules.RecruitUnlock : Hand.RecruitReady) - FMath::Max(0, G.Tick);
        const bool Full = Hand.FreeSlot(Rules) < 0;
        const bool Ready = Wait <= 0 && !Full && G.Gold[Side] >= Rules.RecruitCost && !H.Watching();
        FString Label = FString::Printf(TEXT("紧急招募  %d金"), Rules.RecruitCost);
        if (Wait > 0)
            Label += FString::Printf(TEXT("  %s%d秒%s"), Locked ? TEXT("") : TEXT("冷却"),
                                     FMath::DivideAndRoundUp(Wait, BattleTime::Hz), Locked ? TEXT("后") : TEXT(""));
        else if (Full) Label += TEXT("  兵牌已满");
        else Label += Mobile ? TEXT("  出兵另付") : TEXT("  随机兵牌，出兵另付费");
        const float Left = X + (Mobile ? 6 : 11), Top = Y + (Mobile ? 65 : 116), Width = Mobile ? 195 : 296;
        constexpr float ButtonH = 43;
        const int32 FontSize = Mobile ? 15 : 16;
        const A Action = H.Watching() ? A::None : A::Recruit;
        if (Locked)
        {
            Frame(Left, Top, Width, ButtonH, RGB(0x303030), RGB(0x606060));
            Text(Label, Left + Width * .5f, Top + ButtonH * .5f, FontSize, RGB(0xb5b5b5), Width - 9);
            Hit(Left, Top, Width, ButtonH, Action);
        }
        else
            Button(Label, Left, Top, Width, ButtonH, Action, 0, false, FontSize, Ready);
        HandBar(Y);
        if (H.BattlePopup == A::Odds) HandProbabilities(Y);
        return;
    }
    TroopList(Y);
    const TCHAR* Keys[] = {TEXT("Q"), TEXT("W"), TEXT("E")};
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
            Text(Skill->GetStringField(TEXT("name")), Left + 41, Top + 66, 15, Ready ? Paper : Dim, Width - 6);
        else
        {
            FString Note = Skill->GetStringField(TEXT("tagline"));
            for (const auto& Value : Skill->GetArrayField(TEXT("effects")))
            {
                const auto& Effect = Value->AsObject();
                if (Effect->GetStringField(TEXT("kind")) == TEXT("heal"))
                    Note += FString::Printf(TEXT(" %g%%"), Effect->GetNumberField(TEXT("value")));
                else if (const double Seconds = Effect->GetNumberField(TEXT("seconds")); Seconds > 0)
                    Note += FString::Printf(TEXT(" %g 秒"), Seconds);
            }
            Text(Skill->GetStringField(TEXT("name")), Left + 90, Top + 20, 17, Paper);
            Text(Note, Left + 225, Top + 20, 15, Dim, 178);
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

void FPaint::GMTowerList(float X, float Top, float Width, float Height)
{
    const TCHAR* Labels[] = {TEXT("一级"), TEXT("二级"), TEXT("三级")};
    int32 Columns = 3;
    for (const auto& Route : G.TowerRoutes) Columns = FMath::Max(Columns, 3 + Route.Branches.Num());
    const float Pitch = (Width + 6) / Columns, Slot = Pitch - 6;
    const float Header = Mobile ? 32 : 40, Step = (Height - Header) / 5;
    for (int32 Column = 0; Column < Columns; ++Column)
        Text(Column < 3 ? FString(Labels[Column]) : FString::Printf(TEXT("四级 · %d"), Column - 2),
             X + Column * Pitch + Slot / 2, Top + Header / 2 - 3, Mobile ? 16 : 18, Dim);

    // Keep every route together even when the table rows are reordered.
    BeginList(H.GMList, X, Top + Header, Width, Height - Header, Step, G.TowerRoutes.Num() * Step);
    for (int32 Row = 0; Row < G.TowerRoutes.Num(); ++Row)
    {
        const float Y = Top + Header + Row * Step - H.GMList.Offset, CardH = Step - 6;
        if (Y + CardH <= Top + Header || Y >= Top + Height) continue;
        const auto& Route = G.TowerRoutes[Row];
        const int32 Forms[] = {Route.Base, Route.Second, Route.Third};
        for (int32 Column = 0; Column < 3 + Route.Branches.Num(); ++Column)
        {
            const int32 Index = Column < 3 ? Forms[Column] : Route.Branches[Column - 3];
            const auto& Tower = G.Towers[Index];
            const float Left = X + Column * Pitch;
            const bool Active = H.GMTool == A::GMTower && H.GMIndex == Index;
            Hit(Left, Y, Slot, CardH, A::GMTower, Index);
            const bool Hover = !Mobile && H.Hits.Last().Contains(H.Pointer);
            Frame(Left, Y, Slot, CardH, Active ? Raised : Panel, Active ? Gold : Hover ? Dim : Edge);
            Art(TowerIcon(Tower), Left + 4, Y + 4, Slot - 8, CardH - (Mobile ? 31 : 39));
            Text(Tower->GetStringField(TEXT("name")), Left + Slot / 2, Y + CardH - (Mobile ? 15 : 20),
                 Mobile ? 16 : 17, Active ? Gold : Paper, Slot - 6);
        }
    }
    EndList();
}

void FPaint::GMDeploy()
{
    const bool Building = H.GMTab == A::GMBuildings;
    const bool Towers = H.GMTab == A::GMTowers;
    const EUnitForm Form = H.GMTab == A::GMAdvanced ? EUnitForm::Advanced : EUnitForm::Base;
    const float Board = H.GMBoardWidth(), X = Board + 12, Width = W - X - 12, Half = (Width - 8) / 2;
    const L Team = H.GMSide ? Red : Blue;
    FString Pick;
    if (H.GMTool == A::GMCard)
        Pick = G.DeployUnit(H.GMIndex).BattleName(H.GMSide, Form) + (Building ? TEXT("营") : TEXT(""));
    else if (H.GMTool == A::GMMine)
        Pick = TEXT("金矿");
    else if (H.GMTool == A::GMTower)
    {
        const auto& Tower = G.Towers[H.GMIndex];
        Pick = Tower->GetStringField(TEXT("name"));
        if (Towers) Pick += FString::Printf(TEXT("  #%d"), Tower->GetIntegerField(TEXT("id")));
    }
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
                         : Building || Towers ? TEXT("点普通地格连续建造，免费且不限半场")
                                    : TEXT("点格子连续放兵，落点受阻时自动就近放置");
    Text(Hint, (Board + 250) / 2, 30, Mobile ? 17 : 19, Paper, Board - 485);
    Button(H.Overview ? TEXT("近景") : TEXT("远景"), Board - 102, 9, 88, 42, A::Reset, 0, H.Overview);

    Box(Board, 0, W - Board, B, Deep);
    Box(Board, 0, 2, B, Edge);
    Hit(Board, 0, W - Board, B, A::None);
    Text(TEXT("GM 战场布置"), X + 66, 30, 21, Gold);
    if (Towers)
        Text(TEXT("建塔不限数量"), X + Width / 2 - 12, 30, 17, Green, Width - 310);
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
    const float Tab = (Width - 18) / 4;
    Button(TEXT("基础兵"), X, 115, Tab, 43, A::GMBase, 0, H.GMTab == A::GMBase);
    Button(TEXT("进阶兵"), X + Tab + 6, 115, Tab, 43, A::GMAdvanced, 0, H.GMTab == A::GMAdvanced);
    Button(TEXT("建筑"), X + (Tab + 6) * 2, 115, Tab, 43, A::GMBuildings, 0, Building);
    Button(TEXT("防御塔"), X + (Tab + 6) * 3, 115, Tab, 43, A::GMTowers, 0, Towers);

    Box(X, B - 42, Width, 1, Edge);
    Text(G.GMUsed ? TEXT("本局已使用 GM，不计战绩") : TEXT("放置或升级后，本局不计战绩"),
         X + Width / 2, B - 21, 16, G.GMUsed ? Gold : Dim);

    const float Top = 169, ListH = B - Top - 46, Step = Mobile ? 51 : 76;
    if (Towers)
        return GMTowerList(X, Top, Width, ListH);
    const float Extra = Building ? (Mobile ? 122 : 148) : 0;
    const int32 Count = Building ? G.PlayerCardCount : G.DeployCount();
    BeginList(H.GMList, X, Top, Width, ListH, Step, Extra + ((Count + 1) / 2) * Step);
    const float Start = Top - H.GMList.Offset;
    if (Building)
    {
        const int32 Choices = G.TowerRoutes.Num() + 1;
        const float Slot = (Width + 5) / Choices - 5, Height = Mobile ? 61 : 77;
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
    for (int32 I = 0; I < Count; ++I)
    {
        const auto& C = G.DeployUnit(I);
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
}

void FPaint::GMTools()
{
    if (H.Deploying())
    {
        GMDeploy();
        return;
    }
    const bool Open = H.GMPanel != EZGMPanel::Closed;
    const float Left = H.InBattle ? (Mobile ? 1012 : 512) : (Mobile ? 810 : 1174);
    const float Top = H.InBattle ? (Mobile ? 64 : 10) : (Mobile ? 8 : 21);
    if (Open)
    {
        // The GM overlay owns input even over a comparison, pause or results screen.
        H.Hits.Reset();
        Hit(-W, -B, W * 3, B * 3, A::GMBack);
        if (H.GMPanel == EZGMPanel::Hand)
        {
            // Leave the actual hand visible so repeated additions can be checked in place.
            Box(-W, -B, W * 3, B + (Mobile ? 633 : 898), RGB(0x080516, .72));
            GMHand();
            return;
        }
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
    const float ToolsHeight = CanPlace ? 264 : 0;
    const float CX = W * .5f, X = CX - 270, Height = Confirm ? 356 : 252 + ToolsHeight, Y = (B - Height) * .5f;
    Frame(X, Y, 540, Height, Panel, Gold, 12);
    Hit(X, Y, 540, Height, A::None);
    Text(Confirm ? TEXT("确认重置所有兵种星级？") : TEXT("GM 工具"), CX, Y + 35, 24, Gold);
    Box(X + 22, Y + 66, 496, 1, Edge);
    if (!Confirm)
    {
        Button(TEXT("关闭"), X + 448, Y + 15, 72, 40, A::ToggleGM);
        if (CanPlace)
        {
            Button(TEXT("直接放兵"), X + 26, Y + 82, 156, 54, A::GMBase, 0, true, 20);
            Button(TEXT("建造建筑"), X + 192, Y + 82, 156, 54, A::GMBuildings, 0, true, 20);
            Button(TEXT("指定防御塔"), X + 358, Y + 82, 156, 54, A::GMTowers, 0, true, 20);
            Button(TEXT("双方按我的卡组出兵"), X + 26, Y + 150, G.HandMode ? 294 : 488, 54, A::GMSpawnDeck, 0, true, 20);
            if (G.HandMode)
                Button(TEXT("指定刷牌"), X + 334, Y + 150, 180, 54, A::GMHandTroops, 0, true, 20);
            Art(TEXT("card_hd/icons/coin"), X + 36, Y + 226, 32, 32);
            Text(TEXT("我方金币"), X + 124, Y + 242, 20, Paper);
            Text(FString::FromInt(G.Gold[H.MySide()]), X + 247, Y + 242, 23, Gold, 138);
            Button(FString::Printf(TEXT("金币 +%d"), H.GMGoldAmount), X + 334, Y + 218, 180, 48, A::GMAddGold, 0, true, 20);
            Text(FString::Printf(TEXT("兵种缩放  %d%%"), H.Table->UnitPercent), X + 126, Y + 304, 20, Gold, 196);
            Button(TEXT("-"), X + 238, Y + 280, 76, 48, A::GMUnitScale, -10, false, 26);
            Button(TEXT("+"), X + 324, Y + 280, 76, 48, A::GMUnitScale, 10, false, 26);
            Button(TEXT("还原"), X + 410, Y + 280, 104, 48, A::GMUnitScale, 0, false, 18);
            Box(X + 22, Y + 342, 496, 1, Edge);
        }
        const float StatsY = Y + ToolsHeight;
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

#include "ZBattleResult.inl"
#include "ZReplayUI.inl"

void FPaint::SystemMenu()
{
    Box(-W, -B, W * 3, B * 3, RGB(0x070519, .7));
    Hit(0, 0, W, B, A::None);
    const bool ShowPlacementView = G.HandMode && !H.Watching();
    const float Height = 298 + (ShowPlacementView ? 108 : 0) + (G.GMUsed ? 32 : 0);
    const float CX = W * .5f, Y = (B - Height) * .5f;
    Frame(CX - 270, Y, 540, Height, Panel, Gold, 12);
    Text(TEXT("系统"), CX, Y + 43, 32, Gold);
    Text(H.Online() ? TEXT("对战仍在进行") : TEXT("已暂停"), CX, Y + 81, 18, H.Online() ? Red : Dim);
    if (ShowPlacementView)
    {
        const bool On = H.AutoPlacementView;
        const float Mid = Y + 150;
        Frame(CX - 246, Mid - 44, 492, 88, Deep, Edge, 9);
        Text(TEXT("放置时自动切到俯视"), CX - 133, Mid - 15, 21, Paper);
        Text(TEXT("选中兵牌、防御塔或金矿时切换，放下恢复。"), CX - 80, Mid + 16, 15, Dim, 306);
        const float X = CX + 134;
        Frame(X, Mid - 21, 92, 42, On ? RGB(0x524025) : Raised, On ? Gold : Edge, 21);
        Box(X + (On ? 55 : 5), Mid - 16, 32, 32, On ? Gold : Dim, 16);
        Text(On ? TEXT("开") : TEXT("关"), X + (On ? 29 : 63), Mid, 18, On ? Gold : Paper);
        Hit(CX - 246, Mid - 44, 492, 88, A::ToggleAutoPlacementView);
    }
    const float Stats = Y + (ShowPlacementView ? 232 : 124);
    if (G.RTS()) Text(FString::Printf(TEXT("我方击杀 %d    敌方击杀 %d"), G.Kills[H.MySide()], G.Kills[1-H.MySide()]),
         CX, Stats, 19, Paper);
    else Text(FString::Printf(TEXT("占领 %d 格    ·    击杀 %d    ·    敌方占领 %d 格"), G.Area(H.MySide()), G.Kills[H.MySide()], G.Area(1 - H.MySide())),
         CX, Stats, 19, Paper);
    Text(FString::Printf(TEXT("主城生命    %.0f    /    %.0f"), double(G.Tiles[G.Castle[H.MySide()]].HP), double(G.Tiles[G.Castle[1 - H.MySide()]].HP)), CX,
         Stats + 38, 18, Dim);
    if (G.GMUsed)
        Text(TEXT("本局已使用 GM，不计战绩"), CX, Stats + 72, 16, Gold);
    const float Actions = Y + Height - 88;
    Button(TEXT("返回大厅"), CX - 246, Actions, 150, 56, A::Home);
    if (!H.Online() && !H.Watching())
        Button(H.StartingBattle() ? TEXT("正在进入") : TEXT("重新开战"), CX - 75, Actions, 150, 56, A::Play, 0, false, 18);
    Button(TEXT("继续"), CX + 96, Actions, 150, 56, A::Pause, 0, false, 18, true);
}

void FPaint::BuildControls()
{
    if (!H.Table->bTopDown)
    {
        const float X = Mobile ? 14 : DesktopBuildX, Y = Mobile ? 64 : 838;
        Button(H.ChoosingSite ? TEXT("返回战斗") : TEXT("建造"), X, Y, 134, 48,
               A::BuildMode, 0, H.ChoosingSite, 20, !H.ChoosingSite);
        if (H.ChoosingSite && Mobile)
            Text(TEXT("点建筑升级 · 点塔可出售"), X + 235, Y + 24, 16, Gold, 190, true);
    }
    if (!G.Tiles.IsValidIndex(H.TowerCell))
        return;
    // Only tower lots need a type. A single click on a type spends its actual Lv1 price.
    const auto Point = (H.Table->ProjectAt(H.Table->Centers[H.TowerCell]) - H.Origin) / H.Ratio;
    int32 Options = 0;
    for (const auto& Route : G.TowerRoutes) Options += !G.TowerStats[Route.Base].Portal();
    const float Width = 10 + 116 * Options, Height = 76;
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
        if (Tower->GetIntegerField(TEXT("level")) != 1 || G.TowerStats[I].Portal())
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

void FPaint::CommandBar()
{
    const int32 Side = H.MySide();
    const auto& Commands = G.Commands[Side];
    TArray<int32, TInlineAllocator<3>> Gates;
    if (G.HandMode && !H.Watching())
        for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
            if (G.Tiles[Cell].Level == 4 && G.IsPortal(Side, Cell)) Gates.Add(Cell);
    const int32 Entries = Commands.Num() + Gates.Num();
    auto& Pick = H.Match->PortalPick;
    if (Pick.Gate && !Gates.Contains(G.TowerByToken(Side, Pick.Gate))) Pick = {};
    if (!Entries) { H.CommandMenuOpen = false; return; }
    const float Right = Mobile ? (CommandsBesidePanel() ? MobilePanelX - 8 : W - 16) : 1542;
    const float MenuW = Mobile ? 166 : 184, MenuH = Mobile ? 44 : 56, MenuY = Mobile ? 581 : 830;
    const float MenuX = Right - MenuW, CenterY = MenuY + MenuH * .5f;
    const int32 Active = G.ActiveCommands[Side].Num();
    const bool Open = H.CommandMenuOpen;
    Button({}, MenuX, MenuY, MenuW, MenuH, A::CommandMenu, 0, Open || Active > 0);
    Text(Gates.Num() ? TEXT("战术菜单") : TEXT("指令菜单"), MenuX + (MenuW - 80) * .5f, CenterY, Mobile ? 16 : 18, Open || Active ? Gold : Paper);
    Box(Right - 80, CenterY - 12, 48, 24, Active ? RGB(0x22664e) : Deep, 10);
    Text(Commands.Num() ? FString::Printf(TEXT("%d/%d"), Active, Commands.Num()) : TEXT("传送"), Right - 56, CenterY, 14, Active ? Green : Dim, 44);
    const float Dy = Open ? 3.f : -3.f;
    TArray<FVector2f> Arrow{{-6*S, -Dy*S}, {0, Dy*S}, {6*S, -Dy*S}};
    Draw::MakeLines(List, ++Z, Rect(Right - 17, CenterY, 1, 1), Arrow, ESlateDrawEffect::None, Gold, true, 2.5f*S);
    if (!Open) return;
    const float Left = !Mobile ? DesktopCommandX : !G.HandMode ? 224 :
        SpecialRow().Left + SpecialRow().Width(G.HandConfig.SpecialCapacity) + 8;
    // Keep the first three switches on the bottom row. Even a full deck fits below the camera controls.
    const int32 Rows = FMath::DivideAndRoundUp(Entries, CommandColumns);
    const float Bottom = MenuY - 6;
    const float Pitch = FMath::Min(Mobile ? 124.f : 136.f, (Right - Left + 6) / FMath::Min(CommandColumns, Entries));
    const float Width = Pitch - 6;
    const float RowPitch = FMath::Min(Mobile ? 50.f : 62.f, (Bottom - 110) / Rows);
    const float Height = RowPitch - (RowPitch < 46 ? 3 : 6);
    for (int32 I = 0; I < Entries; ++I)
    {
        const int32 Row = I / CommandColumns;
        const int32 Count = FMath::Min(CommandColumns, Entries - Row * CommandColumns);
        const float X = Right - (Count - I % CommandColumns) * Pitch + 6;
        const float Y = Bottom - Row * RowPitch - Height, Mid = Y + Height * .5f;
        if (I >= Commands.Num())
        {
            const int32 Cell = Gates[I - Commands.Num()];
            const auto& T = G.Tiles[Cell];
            const auto& Stats = G.TowerStats[T.Tower];
            const bool Choosing = Pick.Gate == T.TowerState.SaleToken;
            const auto* Beacon = Stats.Skill(3082);
            const int32 Slots = G.PortalSlots(Side, Cell);
            const int32 Remaining = T.TowerState.ReadyAt[0] - G.Tick;
            FString Label = Beacon ? TEXT("传送塔") : TEXT("传送");
            if (Gates.Num() > 1) Label += FString::Printf(TEXT(" %d"), I - Commands.Num() + 1);
            FString Status = Remaining > 0 ? FString::Printf(TEXT("冷却 %.1f 秒"), Remaining * BattleTime::Step) :
                Beacon ? FString::Printf(TEXT("剩%d / 需%d"), Slots, int32(Beacon->Param[0])) :
                FString::Printf(TEXT("可选 %d 张"), Slots);
            if (Choosing)
                Status = Beacon ? (Pick.Tower ? TEXT("选敌方空地") : TEXT("选己方塔")) :
                         FString::Printf(TEXT("已选 %d/%d"), Pick.Cards.Num(), Slots);
            Button({}, X, Y, Width, Height, A::PortalCommand, Cell, Choosing);
            Text(Label, X + Width * .5f, Mid - Height * .20f, 16, Choosing ? Gold : Paper, Width - 8);
            Text(Status, X + Width * .5f, Mid + Height * .21f, 13, Slots ? Green : Dim, Width - 8);
            continue;
        }
        const bool On = G.ActiveCommands[Side].Contains(Commands[I]);
        Button({}, X, Y, Width, Height, H.Watching() ? A::None : A::ToggleCommand, I, On);
        if (Height < 40)
        {
            Text(Commands[I], X + Width * .5f - 10, Mid, 15, On ? Gold : Paper, Width - 28);
            Text(On ? TEXT("开") : TEXT("关"), X + Width - 13, Mid, 13, On ? Green : Dim);
            continue;
        }
        Text(Commands[I], X + Width * .5f, Mid - 10, 16, On ? Gold : Paper, Width - 10);
        const float Track = X + Width * .5f - 26;
        Box(Track, Mid + 3, 32, 16, On ? RGB(0x268156) : Edge, 8);
        Box(Track + (On ? 18 : 2), Mid + 5, 12, 12, On ? Paper : Dim, 6);
        Text(On ? TEXT("开") : TEXT("关"), Track + 45, Mid + 10, 13, On ? Green : Dim);
    }
}

void FPaint::Battle()
{
    if (G.Winner != -2)
    {
        if (H.Online() && !H.Match->Link->Settled())
        {
            H.Hits.Reset();
            Box(-W, -B, 3*W, 3*B, RGB(0x091a2e, .75f));
            Hit(-W, -B, 3*W, 3*B, A::None);
            Text(TEXT("正在确认双方战果…"), W/2, B/2, 26, Gold);
            return;
        }
        return BattleResult();
    }
    // Pool previews use the right inspector on both layouts, independent of playable hand tokens.
    const bool PoolAreaFree = H.BattlePopup == A::None && !(Mobile && HasHandDetail());
    const bool ShowPool = !G.SpecialPool.IsEmpty() && (H.BattlePopup == A::SpecialPool || (G.Tick < 0 && PoolAreaFree));
    if (!ShowPool || H.SpecialPoolShownAt < 0)
        H.SpecialFocus = INDEX_NONE;
    else if (G.SpecialPool.Contains(H.SpecialFocus))
        PoolPreview = &G.HandConfig.Specials[H.SpecialFocus];

    // Floating numbers and the report both need the inspector's height before painting.
    const float InspectorWidth = Mobile ? 351.f : 342.f;
    if (EquipmentSlot != INDEX_NONE) MeasureEquipment(Mobile ? HandBubbleWidth : InspectorWidth);
    if (!PlacementTower) MeasureTower(InspectorWidth);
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
    if (G.HandMode) HandTiming(Mid);
    Text(G.Maps[H.MapIndex]->GetStringField(TEXT("name")) +
             FString::Printf(TEXT("   %d × %d"), G.Horizontal ? G.Cols : G.Rows, G.Horizontal ? G.Rows : G.Cols),
         Mid - 145, 20, 15, Dim, 175);
    if (!G.RTS())
    {
    Box(Mid - Bar * .5, Height - 17, Bar, 10, Raised, 4);
    Box(Mid - Bar * .5, Height - 17, Bar * Left / G.Tiles.Num(), 10, Blue, 3);
    Box(Mid + Bar * .5 - Bar * Right / G.Tiles.Num(), Height - 17, Bar * Right / G.Tiles.Num(), 10, Red, 3);
    }
    for (int32 I : {0, 1})
    {
        auto& T = G.Tiles[G.Castle[I]];
        L Color = I ? Red : Blue;
        float X = I ? (Mobile ? 1070 : 1506) : (Mobile ? 26 : 14);
        Frame(X, 9, 36, Height - 18, I ? RGB(0x722338) : RGB(0x195680), Color);
        Text(I ? TEXT("红") : TEXT("蓝"), X + 18, Height * .5, 17, Paper);
        float Size = Mobile ? 153 : 180, Lft = I ? X - Size - 10 : X + 46;
        Text(SiteName(G, T, H.MySide()), Lft + (I ? Size - 34 : 34), 20, 15, Paper, 68);
        Text(FString::Printf(TEXT("%.0f/%.0f"), double(T.HP), double(T.MaxHP)), Lft + (I ? 42 : Size - 42), 20, 15, Color, 82);
        Box(Lft, Height - 21, Size, 9, Raised, 4);
        float Length = Size * FMath::Clamp(float(T.HP / T.MaxHP), 0.f, 1.f);
        Box(Lft + (I ? Size - Length : 0), Height - 21, Length, 9, Color, 4);
        if (!G.RTS()) Text(FString::Printf(TEXT("%d 格"), I ? Right : Left), Mid + (I ? 1 : -1) * (Bar * .5 + 38), Height - 13, 16,
             Color);
    }
    const bool Auto = G.Automatic(H.MySide());
    FString Speed = H.Online() ? (H.MySide() ? TEXT("红方") : TEXT("蓝方")) : FString::Printf(TEXT("%g×"), H.Speed);
    if (Mobile)
    {
        Button(Speed, 1118, 7, 54, 39, A::Speed, 0, true);
        Button(H.Watching() ? TEXT("回放中") : Auto ? TEXT("自动开") : TEXT("自动关"), 1178, 7, 76, 39, H.Watching() ? A::None : A::Auto, 0, Auto, 15);
        Button(TEXT("系统"), 1260, 7, 64, 39, A::Pause, 0, false, 16);
        PopupButton(TEXT("我的卡组"), 836, 64, 92, 38, A::BattleDeck, 16);
        if (!G.SpecialPool.IsEmpty())
            PopupButton(TEXT("特殊牌池"), 26, 64, 100, 38, A::SpecialPool, 16);
        if (!H.ChoosingSite)
            Button(TEXT("俯视"), 934, 64, 72, 38, A::ViewMode, 0, H.Table->bTopDown, 16);
        Button(TEXT("战报"), 1090, 64, 72, 38, A::ToggleReport, 0, H.ReportOpen);
        PopupButton(TEXT("概率"), 1168, 64, 72, 38, A::Odds);
        if (!H.ChoosingSite)
            Button(H.Overview ? TEXT("近景") : TEXT("远景"), 1246, 64, 72, 38, A::Reset, 0, H.Overview);
        Inspector(MobilePanelX, 110, InspectorWidth, 627);
    }
    else
    {
        Frame(256, 6, 118, 45, Deep);
        Text(TEXT("在场兵力"), 315, 18, 14, Dim);
        Text(FString::FromInt(ArmyCount), 315, 38, 17, Blue, 105);
        Frame(382, 6, 117, 45, Deep);
        Text(TEXT("我方击杀"), 440, 18, 14, Dim);
        Text(FString::FromInt(G.Kills[H.MySide()]), 440, 37, 18, Blue);
        Button(Speed, 1569, 10, 90, 37, A::Speed, 0, true);
        Button(H.Watching() ? TEXT("回放中") : Auto ? TEXT("自动开") : TEXT("自动关"), 1667, 10, 118, 37, H.Watching() ? A::None : A::Auto, 0, Auto, 16);
        Button(TEXT("系统"), 1793, 10, 118, 37, A::Pause);
        Frame(12, 72, 422, 34, RGB(0x141127, .9));
        const TCHAR* Hint = H.Watching() ? TEXT("拖动进度条定位  ·  点击倍速切换播放速度") : G.HandMode ? TEXT("拖牌出兵  ·  同兵种可合成  ·  点塔升级或出售")
                          : H.ChoosingSite ? TEXT("点格建造  ·  点建筑升级  ·  点塔可出售  ·  Esc 返回")
                          : H.Table->bTopDown ? TEXT("拖动移屏  ·  滚轮缩放  ·  点击即建  ·  H 隐藏界面")
                                             : TEXT("拖动移屏  ·  滚轮缩放  ·  H 隐藏界面");
        Text(Hint, 223, 89, 15, H.ChoosingSite ? Gold : Paper, 404);
        const float CameraX = 1542 - (H.ChoosingSite ? 204 : 406);
        Frame(CameraX, 70, H.ChoosingSite ? 204 : 406, 38, RGB(0x110d20, .9));
        const int32 Step = H.Table->ZoomStep();
        auto ZoomButton = [&](const TCHAR* Label, float X, A Action, bool Enabled)
        {
            X += CameraX;
            if (Enabled)
                Button(Label, X, 73, 43, 32, Action);
            else
            {
                Frame(X, 73, 43, 32, Deep);
                Text(Label, X + 21.5f, 89, 17, Dim);
                Hit(X, 73, 43, 32, A::None);
            }
        };
        ZoomButton(TEXT("−"), 4, A::ZoomOut, Step > AZTable::MinZoomStep);
        Text(FString::Printf(TEXT("镜头 %d%%"), Step * 10), CameraX + 100, 89, 16, Gold);
        ZoomButton(TEXT("+"), 157, A::ZoomIn, Step < AZTable::MaxZoomStep);
        if (!H.ChoosingSite)
        {
            Button(H.Overview ? TEXT("R  近景") : TEXT("R  远景"), CameraX + 206, 73, 88, 32, A::Reset, 0, H.Overview, 15);
            Button(TEXT("V  俯视"), CameraX + 300, 73, 100, 32, A::ViewMode, 0, H.Table->bTopDown, 15);
        }
        if (G.Tiles.IsValidIndex(H.Hovered))
        {
            const auto& T = G.Tiles[H.Hovered];
            FString Label = FString::Printf(TEXT("(%d, %d)   %s"), H.Hovered % G.Cols, H.Hovered / G.Cols, *SiteName(G, T, H.MySide()));
            const FString Info = TerrainInfo(G, T);
            if (!Info.IsEmpty())
                Label += TEXT("     ") + Info;

            constexpr float X = 252, Padding = 12, FontSize = 16;
            const float RightEdge = G.HandMode ? SpecialRow().Left : DesktopBuildX;
            const float MaxTextWidth = FMath::Max(1.f, RightEdge - 9 - X - 2 * Padding);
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
        Inspector(1569, 253, InspectorWidth, 887);
    }
    // Keep both castle shortcuts at the left edge of the board.
    const float CastleW = Mobile ? 96 : 110, CastleY = Mobile ? 581 : 830;
    constexpr float CastleX = 12;
    for (int32 Enemy : {0, 1})
    {
        const int32 Side = Enemy ? 1 - H.MySide() : H.MySide();
        const int32 Cell = G.Castle[Side];
        const float X = CastleX + Enemy * (CastleW + 8), CX = X + CastleW * .5f;
        Button({}, X, CastleY, CastleW, Mobile ? 44 : 56, A::Center, Enemy, H.Selected == Cell);
        BuildingLabel({CX, CastleY + (Mobile ? 22 : 17)}, SiteName(G, G.Tiles[Cell], H.MySide()),
                      Side != 0, Mobile ? 15 : 16, CastleW - 8, Paper);
        if (!Mobile)
            Text(Enemy ? TEXT("TAB") : TEXT("空格"), CX, CastleY + 40, 14, Gold);
    }
    CommandBar();
    DeckBar();
    if (!G.HandMode && !H.Watching() && G.Winner == -2 && !H.Paused)
        BuildControls();
    if (ShowPool)
    {
        if (H.SpecialPoolShownAt < 0 || H.SpecialPoolExitAt >= 0)
        {
            H.SpecialPoolShownAt = H.Clock;
            H.SpecialPoolExitAt = -1;
        }
        SpecialPool();
    }
    else if (H.SpecialPoolShownAt >= 0)
    {
        // Only animate a pool the player actually saw. A replacement panel cancels the exit.
        if (H.SpecialPoolExitAt < 0) H.SpecialPoolExitAt = H.Clock;
        const float Age = H.Clock - H.SpecialPoolExitAt;
        if (Age < PoolExitDuration && PoolAreaFree && !H.Paused && G.Winner == -2 &&
            H.GMPanel == EZGMPanel::Closed && !G.SpecialPool.IsEmpty())
            SpecialPool(Age);
        else
            H.SpecialPoolShownAt = H.SpecialPoolExitAt = -1;
    }
    if (!ShowPool && G.Tick < 0)
    {
        // The odds panel reaches X=684. Leave its common-card column and close button visible.
        const float CX = G.HandMode && H.BattlePopup == A::Odds ? 800 : Mobile ? 667 : 780;
        const float CY = Mobile ? (HasHandDetail() ? 211 : 296) : 437;
        Frame(CX - 96, CY - 46, 192, 92, RGB(0x100c24, .88), Gold);
        Text(TEXT("准备开战"), CX, CY - 19, 18, Paper);
        Text(FString::FromInt((-G.Tick + BattleTime::Hz - 1) / BattleTime::Hz), CX, CY + 16, 30, Gold);
    }
    if (H.Paused)
        SystemMenu();
    else if (H.Tip)
        Bubble();
}

} // namespace
} // namespace LandscapeUI

void AZBattleHUD::PreloadLobbyBatch()
{
    using namespace LandscapeUI;
    // Use the restored preset and the same cache as BattleLobby. Spread PNG decoding over frames.
    const auto& Deck = EditingDeck();
    const int32 Batch = LobbyBatch++;
    if (Deck.IsValidIndex(Batch))
    {
        const auto& Card = Game.Cards[Deck[Batch]];
        const auto& Idle = Card.Portrait(true);
        Image(Hall::Background(Card, Idle));
        Image(Portrait(Card.Advanced && !Card.AdvIdle.CardDir.IsEmpty() ? Card.AdvIdle : Idle));
        Image(Card.Shadow);
        Image(Hall::Job(Card.JobId));
        Image(Hall::Race(Card.RaceId));
        if (Game.Maps.IsValidIndex(Batch))
            if (const auto* Path = Hall::MapArt(Game.Maps[Batch]->GetIntegerField(TEXT("id")))) Image(Path);
    }
    else if (Batch==Deck.Num())
    {
        Image(TEXT("common/lobby/logo"));
        Image(TEXT("common/lobby/wood"));
        for (const auto Race : ZGame::CastleTraits::Races) Image(Hall::Castle(Race));
    }
    else if (Batch == Deck.Num() + 1 && ZGame::HandRules::Enabled)
    {
        for (int32 Kind : TowerPresets[Preset].Kinds)
        {
            const int32 Base = Game.TowerRoot(Kind);
            if (Base >= 0) Image(TowerIcon(Game.Towers[Base]));
        }
        for (int32 Id : EquipmentSets[Preset].Ids)
            if (ZGame::Equipment::IsCard(Id)) Image(ZGame::Equipment::Cards[Id].Icon);
    }
    else
    {
        for (const TCHAR* Icon : {TEXT("coin"),TEXT("gem"),TEXT("swords"),TEXT("stack"),TEXT("book"),TEXT("shield"),
                                  TEXT("meteor"),TEXT("star"),TEXT("empty"),TEXT("check"),TEXT("crown")})
            Image(FString(TEXT("common/lobby")) / Icon);
    }
}

// Decide visibility once per frame so the depth-tested outlines and the Slate hit regions agree.
void AZBattleHUD::FrameTable()
{
    using namespace LandscapeUI;
    TArray<FCellOutline, TInlineAllocator<16>> Outlines;
    const auto Bounds = BoardBounds(*this);
    BuildMarkers.Reset();
    if (!Table->Scenic && Deploying())
    {
        if (Game.Tiles.IsValidIndex(GMLastCell))
            Outlines.Add({GMLastCell, Gold, 2.5f * Ratio, .96});
        if (Hovered != GMLastCell && Game.Tiles.IsValidIndex(Hovered))
            Outlines.Add({Hovered, GMSide ? Red : Blue, 2.5f * Ratio, .96});
    }
    else if (!Table->Scenic && Game.Winner == -2)
    {
        const int32 Token = ActiveToken();
        const auto* Card = Game.Hands[MySide()].Find(Token);
        const auto* Rule = Card && Card->IsSpecial() ? &Game.HandConfig.Specials[Card->Special] : nullptr;
        const bool ChangingTerrain = Rule && Rule->Effect == ESpecialEffect::ChangeTerrain;
        int32 Drop = Token >= 0 && (!Rule || Rule->TargetsCell()) ? HandDropCell() : INDEX_NONE;
        if (ChangingTerrain)
        {
            // DropHand targets the soldier's logical cell even when the sprite overlaps another hex.
            const auto Hit = HitAt(Pointer);
            if (Hit.Action == A::Soldier)
                if (const auto* U = Game.Soldier(Hit.Index)) Drop = U->Cell;
        }
        const auto ChangedCells = ChangingTerrain ? Game.TerrainTargets(Drop, Rule->Params[0]) : FBattle::FTerrainCells{};
        for (const auto& Zone : Game.HandZones)
            if (Zone.Effect == ESpecialEffect::Totem)
            {
                const L Tint = Zone.Side == MySide() ? Green : Red;
                if (Game.RTS())
                {
                    Outlines.Add({Zone.Cell,Tint,2.4f*Ratio,2.f,ECellCue::Target});
                    continue;
                }
                Outlines.Add({Zone.Cell, Tint, 2.4f * Ratio, .95f, ECellCue::Highlight});
                for (int32 N : Game.Tiles[Zone.Cell].Adjacent)
                    Outlines.Add({N, Tint.CopyWithNewOpacity(.72f), 1.5f * Ratio, .97f, ECellCue::Build});
            }
        for (const auto& R : Game.RuleEffects)
        {
            using E = ESpecialEffect;
            const bool Zone = R.Effect == E::Underdog || R.Effect == E::Lockdown;
            if (!Zone && R.Effect != E::BountyFlag && R.Effect != E::FormationSwap) continue;
            const L Tint = R.Effect == E::Lockdown ? Red : R.Effect == E::Underdog ? RGB(0x52d8fd) :
                           R.Effect == E::FormationSwap ? RGB(0xcf9bff) : Gold;
            if (Game.RTS() && (R.Effect == E::BountyFlag || R.Effect == E::Underdog))
            {
                const float Radius = R.Effect==E::Underdog ? 1.f : float(Game.TargetRadius);
                Outlines.Add({R.First,Tint,3.f*Ratio,2.f*Radius,ECellCue::Target});
                continue;
            }
            Outlines.Add({R.First, Tint, 3.f * Ratio, .97f, ECellCue::Highlight});
            if (Zone)
                for (int32 N : Game.Tiles[R.First].Adjacent)
                    Outlines.Add({N, Tint.CopyWithNewOpacity(.8f), 2.f * Ratio, .95f, ECellCue::Build});
            if (R.Effect == E::FormationSwap)
                Outlines.Add({R.Second, Tint, 3.f * Ratio, .97f, ECellCue::Highlight});
        }
        if (Game.RTS() && Rule && Game.Tiles.IsValidIndex(Drop))
        {
            using E = ESpecialEffect;
            const bool One = Rule->Effect == E::BountyFlag || Rule->Effect == E::LifeLink || Rule->Effect == E::FormationSwap;
            const bool Area = Rule->TargetsArea() || Rule->Effect == E::Underdog;
            if (One || Area)
                Outlines.Add({Drop, Gold, 2.6f*Ratio, 2.f*(One ? float(Game.TargetRadius) : 1.f), ECellCue::Target});
        }
        const int32 Gate = Game.TowerByToken(MySide(), Match->PortalPick.Gate);
        const int32 Moving = Game.TowerByToken(MySide(), Match->PortalPick.Tower);
        const bool Beacon = Game.IsPortal(MySide(), Gate) && Game.TowerStats[Game.Tiles[Gate].Tower].Skill(3082);
        const bool ShowLots = CanPickSite();
        const int32 Focused = TowerCell != INDEX_NONE ? TowerCell
                            : Down && !Dragging && First.Action == A::Build ? First.Index : Hovered;
        for (int32 I = 0; I < Game.Tiles.Num(); ++I)
        {
            const auto& T = Game.Tiles[I];
            if (Gate >= 0)
            {
                const bool Highlight = I == Gate || I == Moving;
                const bool Valid = Beacon ? Game.BeaconTarget(MySide(), Gate, Moving < 0 ? I : Moving,
                                            Moving < 0 ? INDEX_NONE : I, Game.Tick) :
                    Game.Distance(I, Gate) <= Game.TowerStats[Game.Tiles[Gate].Tower].PortalRadius() &&
                    !T.Terrain && T.Site == ESite::Empty && !Game.DropLocked(I, Game.Tick);
                if (Highlight || Valid)
                    Outlines.Add({I, Highlight ? Gold : Green, (Highlight ? 3.f : 1.6f)*Ratio, .96f, ECellCue::Highlight});
                continue;
            }
            if (Token >= 0)
            {
                if (Rule && Rule->TargetsUnit())
                {
                    if (T.Occupants.ContainsByPredicate([&](int32 Id) {
                        return Game.CanAimUnit(MySide(), Rule->Effect, Game.Army[Id]);
                    })) Outlines.Add({I, Green, 2.f * Ratio, .96f, ECellCue::Highlight});
                    continue;
                }
                if (Rule && Rule->TargetsCell())
                {
                    const int32 From = FirstChoice(Token);
                    const bool Move = Rule->Effect == ESpecialEffect::MoveSite;
                    if (ChangingTerrain)
                    {
                        if (ChangedCells.Contains(I))
                            Outlines.Add({I, Gold, (I == Drop ? 3.5f : 2.f) * Ratio, .96f, ECellCue::Highlight});
                        else if (I == Drop && ChangedCells.IsEmpty())
                            Outlines.Add({I, Red, 3.f * Ratio, .96f, ECellCue::Highlight});
                    }
                    else if (Rule->RuleCard())
                    {
                        const bool Pair = Rule->Effect == ESpecialEffect::FormationSwap &&
                                          From >= 0 && Game.CanRuleCell(MySide(), *Rule, From);
                        const bool Valid = Pair ? Game.CanRuleCell(MySide(), *Rule, From, I) :
                                                  Game.CanRuleCell(MySide(), *Rule, I);
                        const bool InArea = Rule->RuleArea() && Game.Tiles.IsValidIndex(Drop) &&
                                            Game.CanRuleCell(MySide(), *Rule, Drop) && Game.Distance(I, Drop) <= 1;
                        if (InArea || I == Drop || (Pair && I == From) || Valid)
                            Outlines.Add({I, (Pair && I == From) || InArea ? Gold :
                                          I == Drop ? (Valid ? Green : Red) : RGB(0x77e8ba, .45f),
                                          (InArea || I == Drop || (Pair && I == From) ? 3.f : 1.25f) * Ratio,
                                          .96f, ECellCue::Highlight});
                    }
                    else if (Rule->Effect == ESpecialEffect::SummonNeutral)
                    {
                        const bool Valid = Game.CanSummonNeutral(MySide(), *Rule, I);
                        const auto& Judge = Game.NeutralUnits[Rule->NeutralIndex].Judgment;
                        if (Judge.Enabled() && Game.CanSummonNeutral(MySide(), *Rule, Drop) &&
                            Game.Distance(I, Drop) <= Judge.Radius)
                            Outlines.Add({I, Gold, (I == Drop ? 3.5f : 1.6f) * Ratio, .96f, ECellCue::Highlight});
                        else if (I == Drop || Valid)
                            Outlines.Add({I, I == Drop ? (Valid ? Gold : Red) : RGB(0x77e8ba, .55f),
                                          (I == Drop ? 3.5f : 1.35f) * Ratio, .96f, ECellCue::Highlight});
                    }
                    else if (!Game.RTS() && Rule->TargetsArea() && Game.Tiles.IsValidIndex(Drop) && Game.Distance(I, Drop) <= 1)
                        Outlines.Add({I, Rule->FriendlyArea() ? Green : Red,
                                      (I == Drop ? 3.f : 1.8f) * Ratio, .96f, ECellCue::Highlight});
                    else if (Move && (From < 0 ? Game.CanMoveSite(MySide(), I, INDEX_NONE) :
                             (From == I || Game.CanMoveSite(MySide(), From, I))))
                        Outlines.Add({I, I == From ? Gold : Green, 2.f * Ratio, .97f, ECellCue::Build});
                    else if (Rule->Effect == ESpecialEffect::Decoy && I == Drop)
                        Outlines.Add({I, T.Site == ESite::Empty && !T.Terrain && !T.Occupied() ? Green : Red,
                                      3.f * Ratio, .96f, ECellCue::Highlight});
                    continue;
                }
                const bool Allowed = Game.CanDrop(MySide(), Token, I);
                if (I == Drop)
                    Outlines.Add({I, Allowed ? Gold : Red, 3.5f * Ratio, .96, ECellCue::Highlight});
                else if (Allowed)
                    Outlines.Add({I, RGB(0x77e8ba, .55f), 1.35f * Ratio, .97, ECellCue::Build});
                continue;
            }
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
    float AudioRate = (Paused || ReplayHeld || ReplayBusy() || GMPausesMatch() || !InBattle) ? 0.f : Speed;
    BattleMusic.Update(*this, InBattle && Game.Winner == -2, AudioRate <= 0.f);
#if WITH_DEV_AUTOMATION_TESTS
    // These unsaved previews advance their own timelines with simulation speed zero.
    if (Preview && !Paused && TestStep >= 0 && (FParse::Param(FCommandLine::Get(), TEXT("ZCheckUnitMotion")) ||
        FParse::Param(FCommandLine::Get(), TEXT("ZCheckOniFX")) ||
        FParse::Param(FCommandLine::Get(), TEXT("ZTowerBuildSequence"))))
        AudioRate = 1.f;
#endif
    const bool Scenic = Table->Scenic || Game.Winner != -2;
    FVector2D FieldY(0, Screen.Y);
    if (!Scenic)
    {
        const double Bottom = Game.HandMode && !Deploying() ? SpecialRowTop(Mobile) : Bounds.Max.Y;
        FieldY = {Origin.Y + (Mobile ? 53 : 58) * Ratio, Origin.Y + Bottom * Ratio};
    }
    Table->Frame(Game, Accumulator, Scenic ? INDEX_NONE : Selected, Outlines, AudioRate, FieldY,
                 Scenic ? INDEX_NONE : SelectedSoldier);
}

FVector2D UZLandscapeUI::PointerPixel(const FGeometry& Geo, const FPointerEvent& Event) const
{
    return Geo.AbsoluteToLocal(Event.GetScreenSpacePosition()) / LandscapeUI::LocalScale(Geo, *HUD);
}

void UZLandscapeUI::SendPointer(FVector2D Pixel, bool Pressed)
{
    HUD->Pointer = (Pixel - HUD->Origin) / HUD->Ratio;
    HUD->PointerInput(Pressed, MouseButton);
}

FReply UZLandscapeUI::NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event)
{
    const FKey Key = Event.GetEffectingButton();
    if (!HUD || !HUD->Loaded ||
        (Key != EKeys::LeftMouseButton && Key != EKeys::RightMouseButton && Key != EKeys::MiddleMouseButton))
        return FReply::Unhandled();
    if (MouseButton.IsValid() || !TouchPixels.IsEmpty())
        return FReply::Handled();
    MouseButton = Key;
    SendPointer(PointerPixel(Geo, Event), true);
    if (!HUD->Down)
    {
        MouseButton = EKeys::Invalid;
        return FReply::Unhandled();
    }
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
    if (Scroll != &HUD->Candidates && Scroll != &HUD->RaceOptions && Scroll != &HUD->CastleOptions &&
        Scroll != &HUD->Troops && Scroll != &HUD->AIChain &&
        Scroll != &HUD->AIGrid && Scroll != &HUD->AITemplates && Scroll != &HUD->EquipmentGrid &&
        Scroll != &HUD->SpecialGrid)
        return FReply::Unhandled();
    // Use the trackpad's pixel delta before Slate falls back to wheel ticks.
    const float Pixels = Geo.GetAccumulatedLayoutTransform().GetScale() * LandscapeUI::LocalScale(Geo, *HUD) * HUD->Ratio;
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
    using namespace LandscapeUI;
    if (!HUD || HUD->Screen.X <= 0)
        return Layer;
    FPaint P(*HUD, Geo, List, Layer + 1);
    if (HUD->InBattle && HUD->Table->Scenic)
        return Layer;
    if (!HUD->Loaded)
        P.Text(TEXT("配置读取失败"), P.W / 2, P.B / 2, 32);
    else if (HUD->Pane == AZBattleHUD::TitlePane)
    {
        P.Title();
        return P.Z;
    }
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
        else if (!HUD->Watching() && !HUD->Online() && (!HUD->InBattle || HUD->Game.Winner == -2))
            P.GMTools();
        if (HUD->RaceMenuOpen && !HUD->InBattle)
            P.RaceMenu();
        if (HUD->CastleMenuOpen && !HUD->InBattle)
            P.CastleDropdown();
        if (HUD->ShowCardOdds && !HUD->InBattle)
            P.CardOddsDialog();
        if (HUD->ChosenSlot != INDEX_NONE && !HUD->InBattle)
            P.EquipmentDialog();
        if (HUD->SetTip && !HUD->InBattle) P.SetDialog();
        if (!HUD->InBattle && HUD->Tip && (HUD->Tip == BannerRangeTip || HUD->Game.Buffs.Contains(HUD->Tip)))
        {
            P.Hit(0, 0, P.W, P.B, A::TipBack);
            P.Bubble();
        }
        if (HUD->InBattle && !HUD->Paused && HUD->Game.Winner == -2 && HUD->BattlePopup == A::BattleDeck)
            P.BattleDeck();
        if (HUD->InBattle && !HUD->Paused && HUD->Game.Winner == -2 && HUD->BattlePopup == A::Chest)
            P.ChestDialog();
        if (!HUD->InBattle && HUD->ReplayLibrary) P.ReplayList();
        if (HUD->InBattle && HUD->Watching() && HUD->Game.Winner == -2 && !HUD->Paused &&
            HUD->BattlePopup == A::None && !HUD->Tip) P.ReplayControls();
    }
    if (HUD->NoticeTime > 0 && !HUD->TowerNotice && HUD->GMPanel != EZGMPanel::Hand)
    {
        const float Y = !HUD->InBattle ? P.B - 100 : HUD->Game.Winner != -2 ? P.B - 36 : P.BattleNoticeY();
        ++P.Z;
        P.Frame(P.W / 2 - 230, Y - 28, 460, 56, Deep, Gold);
        P.Text(HUD->Notice, P.W / 2, Y, 21, Gold, 436);
    }
    return P.Z;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTacticalMapTest, "ZGame.Landscape.TacticalMap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTacticalMapTest::RunTest(const FString&)
{
    using namespace LandscapeUI;
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map=G.Maps.IndexOfByPredicate([](const FRow& M){return M->GetIntegerField(TEXT("id"))==101;});
    const int32 Card=G.Cards.IndexOfByPredicate([](const FCard& C){return C.Id==1001;});
    if (Map<0 || Card<0) return false;
    G.Start(Map,312,true);
    G.Tick=1;
    const int32 At=4*G.Cols+10;
    if (!G.GMSpawn(0,At,Card,false).IsEmpty() || !G.GMSpawn(1,At+1,Card,false).IsEmpty()) return false;
    auto& Mover=G.Army[0];
    Mover.Walking=true;
    Mover.PreviousFeet=G.CenterXY(At);
    Mover.Feet=Mover.PreviousFeet+FIntPoint(2000,0);
    G.Army[1].Recovery=3;
    TArray<FVector> Centers;
    for (int32 I=0; I<G.Tiles.Num(); ++I) Centers.Emplace(-112*(I/G.Cols),112*(I%G.Cols),0);
    FMarch March;
    March.Advance(G,Centers);
    auto Project=[](FVector P){return FVector2D(P.Y,-P.X)/11.2;};
    FMiniUnits Units;
    const auto Before=G.StateHash();
    MiniUnits(G,March,Centers,.5f,Project,Units);
    if (!TestEqual(TEXT("Both armies"),Units.Num(),2)) return false;
    TestTrue(TEXT("Interpolated feet, not snapped cell centres"),Units[0].Point.Equals({101,40},.01));
    TestTrue(TEXT("March and combat use distinct markers"),!Units[0].Fighting && Units[1].Fighting);
    Units[1].Anchor=Units[1].Point=Units[0].Point;
    PlaceMiniUnits(Units,{0,0},{316,128});
    TestTrue(TEXT("Coincident icons stay legible"),FVector2D::Distance(Units[0].Point,Units[1].Point)>6);
    TestEqual(TEXT("Presentation never changes simulation"),G.StateHash(),Before);
    G.Army[0].HP=0;
    Units.Reset();
    MiniUnits(G,March,Centers,1.f,Project,Units);
    if (!TestEqual(TEXT("Remove casualties"),Units.Num(),1)) return false;
    Units[0].Point=Units[0].Anchor={316,0};
    PlaceMiniUnits(Units,{0,0},{316,128});
    TestTrue(TEXT("Keep the full marker inside the frame"),
        Units[0].Point.X+Units[0].Radius<316 && Units[0].Point.Y>Units[0].Radius);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerPreviewTest, "ZGame.Landscape.Hand.TowerPreview",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerPreviewTest::RunTest(const FString&)
{
    using namespace LandscapeUI;
    FBattle G;
    if (!G.Load(false)) return false;
    G.Start(G.MapFor(false), 312, true);
    for (const auto& Route : G.TowerRoutes)
    {
        const auto Preview = TowerPreview(G, 0, HandRules::TowerToken(Route.Kind));
        if (!TestTrue(TEXT("Every permanent tower has a preview"), Preview.IsSet())) return false;
        TestEqual(TEXT("Attack uses the base form"), Preview->Attack, float(G.Towers[Route.Base]->GetNumberField(TEXT("range"))));
        TestEqual(TEXT("Only magic and sentry towers have a base aura"), Preview->Aura,
                  Route.Kind == 3 || Route.Kind == 4 ? 2 : INDEX_NONE);
    }
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::ArrowTower; });
    const int32 Archer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1003; });
    if (Kit < 0 || Archer < 0) return false;
    auto& Hand = G.Hands[1];
    Hand = {};
    Hand.Slots[0] = {1, Archer, HandRules::Breakthrough, INDEX_NONE, false, Kit};
    Hand.Slots[1] = {2, Archer, 4};
    TestFalse(TEXT("Troop cards have no tower outline"), TowerPreview(G, 1, 2).IsSet());
    const auto Guard = TowerPreview(G, 1, 1);
    if (!Guard || Guard->Aura != INDEX_NONE) return false;
    G.Tick = 0;
    G.Gold[1] = 500;
    for (int32 Cell : G.Tiles[G.Castle[1]].Adjacent)
    {
        if (!G.CanDrop(1, 1, Cell)) continue;
        if (!G.PlayCard(1, 1, Cell).IsEmpty()) return false;
        const auto* Unit = G.TowerGuard(G.Tiles[Cell]);
        return Unit && TestEqual(TEXT("Garrison preview matches its deployed soldier"), Guard->Attack, float(G.AttackRange(*Unit)));
    }
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZDescriptionTest, "ZGame.Landscape.Hand.Description",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZDescriptionTest::RunTest(const FString&)
{
    using namespace LandscapeUI;
    const FString Text = TEXT("补牌-0.5秒 主城减伤15% 主城+1金/秒 2格");
    const auto Values = DescriptionSpans(Text);
    if (!TestEqual(TEXT("Four numeric runs"), Values.Num(), 4)) return false;
    const TCHAR* Expected[] = {TEXT("-0.5"), TEXT("15%"), TEXT("+1"), TEXT("2")};
    for (int32 I = 0; I < Values.Num(); ++I)
        TestEqual(TEXT("Keep units outside the value"), Text.Mid(Values[I].Start, Values[I].End - Values[I].Start),
                  FString(Expected[I]));
    const FCardSpan Source[] = {{0, 2, 3}, {3, 4}};
    const auto Linked = DescriptionSpans(TEXT("冰冻 3秒，减速20％"), Source);
    if (!TestEqual(TEXT("Link, parameter and literal"), Linked.Num(), 3)) return false;
    TestEqual(TEXT("Preserve link index"), Linked[0].LinkIndex, 3);
    TestEqual(TEXT("Keep full-width percent"), Linked[2].End - Linked[2].Start, 3);
    TestTrue(TEXT("Plain description"), DescriptionSpans(TEXT("每秒产金")).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZWheelStopTest, "ZGame.Landscape.Hand.Tactics.WheelStop",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZWheelStopTest::RunTest(const FString&)
{
    using namespace LandscapeUI;
    for (int32 I = 0; I < WheelFX::Sectors; ++I)
    {
        const float Angle = WheelFX::Angle(EWheelPrize(I), WheelFX::Life - .5f) + I * WheelFX::Arc;
        TestTrue(TEXT("Winning icon rests under the fixed pointer at twelve o'clock"),
                 WheelFX::Direction(Angle).Equals(FVector2f(0, -1), .0001f));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZReportNumberTest, "ZGame.Landscape.ReportNumber",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZReportNumberTest::RunTest(const FString&)
{
    using LandscapeUI::ReportNumber;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandMergeGroupsTest, "ZGame.Landscape.Hand.MergeGroups",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandMergeGroupsTest::RunTest(const FString&)
{
    using namespace LandscapeUI;
    FHandConfig Rules;
    Rules.TroopCapacity = 10;
    FBattleHand Hand;
    // Group 0: two un-advanced troops of card 1
    Hand.Slots[0] = {1, 1, 1};
    Hand.Slots[1] = {2, 1, 2};
    // Group 1: three un-advanced troops of card 2
    Hand.Slots[2] = {3, 2, 0};
    Hand.Slots[3] = {4, 2, 1};
    Hand.Slots[4] = {5, 2, 3};
    // Group 2: one un-advanced troop and one combined building of card 3
    Hand.Slots[5] = {6, 3, 1};
    Hand.Slots[6] = {7, 3, 2, INDEX_NONE, false, 0};
    // Non-mergeable: singleton card 4
    Hand.Slots[7] = {8, 4, 1};
    // Non-mergeable: two breakthrough (Advanced) cards of card 5
    Hand.Slots[8] = {9, 5, HandRules::Breakthrough};
    Hand.Slots[9] = {10, 5, HandRules::Breakthrough};

    const auto Groups = HandMergeGroups(Hand, Rules, 0);
    if (!TestEqual(TEXT("Three distinct merge groups"), Groups.GroupCount, 3)) return false;

    TestEqual(TEXT("Card 1 pair shares group 0"), Groups.GroupBySlot[0], 0);
    TestEqual(TEXT("Card 1 pair shares group 0"), Groups.GroupBySlot[1], 0);
    TestEqual(TEXT("Card 2 trio shares group 1"), Groups.GroupBySlot[2], 1);
    TestEqual(TEXT("Card 2 trio shares group 1"), Groups.GroupBySlot[3], 1);
    TestEqual(TEXT("Card 2 trio shares group 1"), Groups.GroupBySlot[4], 1);
    TestEqual(TEXT("Card 3 troop and building share group 2"), Groups.GroupBySlot[5], 2);
    TestEqual(TEXT("Card 3 troop and building share group 2"), Groups.GroupBySlot[6], 2);

    TestEqual(TEXT("Singleton card excluded"), Groups.GroupBySlot[7], INDEX_NONE);
    TestEqual(TEXT("Breakthrough card excluded"), Groups.GroupBySlot[8], INDEX_NONE);
    TestEqual(TEXT("Breakthrough card excluded"), Groups.GroupBySlot[9], INDEX_NONE);

    const L C0 = FHandMergeGroups::Color(Groups.GroupBySlot[0]);
    const L C1 = FHandMergeGroups::Color(Groups.GroupBySlot[2]);
    const L C2 = FHandMergeGroups::Color(Groups.GroupBySlot[5]);
    TestTrue(TEXT("Group 0 and 1 have distinct colors"), C0 != C1);
    TestTrue(TEXT("Group 0 and 2 have distinct colors"), C0 != C2);
    TestTrue(TEXT("Group 1 and 2 have distinct colors"), C1 != C2);

    // Two combined buildings with no un-advanced troop cannot merge.
    FBattleHand TwoBuildings;
    TwoBuildings.Slots[0] = {1, 6, 1, INDEX_NONE, false, 0};
    TwoBuildings.Slots[1] = {2, 6, 2, INDEX_NONE, false, 0};
    const auto BuildingGroups = HandMergeGroups(TwoBuildings, Rules, 0);
    TestEqual(TEXT("Two buildings alone cannot merge"), BuildingGroups.GroupCount, 0);
    TestEqual(TEXT("First building excluded"), BuildingGroups.GroupBySlot[0], INDEX_NONE);
    TestEqual(TEXT("Second building excluded"), BuildingGroups.GroupBySlot[1], INDEX_NONE);

    // Unrevealed card must not leak merge hints before its ArrivalTick.
    FBattleHand Delayed;
    Delayed.Slots[0] = {1, 7, 1, 0};
    Delayed.Slots[1] = {2, 7, 1, 20};
    const auto BeforeReveal = HandMergeGroups(Delayed, Rules, 19);
    TestEqual(TEXT("No merge group before reveal"), BeforeReveal.GroupCount, 0);
    TestEqual(TEXT("Visible card excluded before partner reveals"), BeforeReveal.GroupBySlot[0], INDEX_NONE);
    TestEqual(TEXT("Hidden card excluded before reveal"), BeforeReveal.GroupBySlot[1], INDEX_NONE);

    const auto AfterReveal = HandMergeGroups(Delayed, Rules, 20);
    TestEqual(TEXT("Merge group appears on reveal tick"), AfterReveal.GroupCount, 1);
    TestEqual(TEXT("First card joins group at reveal"), AfterReveal.GroupBySlot[0], 0);
    TestEqual(TEXT("Second card joins group at reveal"), AfterReveal.GroupBySlot[1], 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTitleClashFXTest, "ZGame.Landscape.Title.ClashFX",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTitleClashFXTest::RunTest(const FString&)
{
    using namespace LandscapeUI::TitleFX;
    // Discrete sporadic lightning strike: snaps in, double-flickers, then vanishes completely (0.0f) for 6-9s.
    const FLightningState Peak1 = EvaluateLightning(0.06f, 7.4f, 0.f);
    TestTrue(TEXT("Primary lightning peak snaps in brightly"), Peak1.BoltAlpha >= 0.85f && Peak1.BoltAlpha <= 1.f);
    TestTrue(TEXT("Primary storm cloud white flash peaks brightly"), Peak1.CloudWhiteFlash >= 0.85f && Peak1.CloudWhiteFlash <= 1.f);

    const FLightningState Dip = EvaluateLightning(0.125f, 7.4f, 0.f);
    TestTrue(TEXT("Strobe dips noticeably between double flashes"), Dip.CloudWhiteFlash < Peak1.CloudWhiteFlash * 0.65f);

    const FLightningState Peak2 = EvaluateLightning(0.19f, 7.4f, 0.f);
    TestTrue(TEXT("Secondary flash surges cleanly after dip"), Peak2.CloudWhiteFlash > Dip.CloudWhiteFlash + 0.25f);

    const FLightningState Gone = EvaluateLightning(0.65f, 7.4f, 0.f);
    TestEqual(TEXT("Lightning bolt vanishes completely after strike"), Gone.BoltAlpha, 0.f);
    TestEqual(TEXT("Cloud white flash vanishes completely after strike"), Gone.CloudWhiteFlash, 0.f);
    TestEqual(TEXT("Cloud violet glow vanishes completely after strike"), Gone.CloudVioletGlow, 0.f);

    const FLightningState LongCalm = EvaluateLightning(5.2f, 7.4f, 0.f);
    TestEqual(TEXT("Sky remains completely calm between strikes"), LongCalm.BoltAlpha, 0.f);

    const FLightningState Next = EvaluateLightning(7.46f, 7.4f, 0.f);
    TestEqual(TEXT("Lightning cycle increments across periods"), Next.Cycle, Peak1.Cycle + 1);

    // Doorway furnace breathing stays in [0, 1] and animates over time.
    const float D0 = EvaluateDoorBreath(0.f, 2.7f, 0.2f);
    const float D1 = EvaluateDoorBreath(0.68f, 2.7f, 0.2f);
    TestTrue(TEXT("Door breath stays in [0, 1]"), D0 >= 0.f && D0 <= 1.f && D1 >= 0.f && D1 <= 1.f);
    TestTrue(TEXT("Door breath animates smoothly"), FMath::Abs(D1 - D0) > 0.05f);

    // Foreground ember streak wraps cleanly and drifts upward-right.
    for (int32 E = 0; E < 32; ++E)
    {
        const FEmberParticle P = EvaluateForegroundEmber(1.5f, E, 32);
        TestTrue(TEXT("Ember size positive and alpha in [0, 1]"), P.WidthH > 0.f && P.HeightH > 0.f && P.Alpha >= 0.f && P.Alpha <= 1.f);
        TestTrue(TEXT("Ember points upward-right"), P.Angle < 0.f && P.Angle > -UE_PI);
    }

    // Rune wheel rotation is continuous and directional.
    TestTrue(TEXT("Rune wheel advances linearly"), RuneAngle(2.5f, 0.14f, 0.4f) > RuneAngle(0.5f, 0.14f, 0.4f));
    TestTrue(TEXT("Counter-rotating wheel moves opposite"), RuneAngle(2.5f, -0.2f, 0.f) < RuneAngle(0.5f, -0.2f, 0.f));

    // All three aspect variants define valid bolts, sky flash maps, ruin arch frames, 8 fires, 5 doors and wrapped smoke.
    for (int32 V = 0; V < VariantCount; ++V)
    {
        const FClashAnchors& C = Anchors(V);
        TestEqual(TEXT("Variant has six fire emitters including three ruin flames"), C.FireCount, 6);
        TestEqual(TEXT("Variant has five breathing doorways"), C.DoorCount, 5);
        TestTrue(TEXT("Ruin frame sprite set"), C.RuinFrameSprite != nullptr);
        TestTrue(TEXT("Ruin frame UV box ordered"), C.RuinU1 > C.RuinU0 && C.RuinV1 > C.RuinV0);
        TestTrue(TEXT("Battle frame sprite set"), C.BattleFrameSprite != nullptr);
        TestTrue(TEXT("Battle frame UV box ordered"), C.BattleU1 > C.BattleU0 && C.BattleV1 > C.BattleV0);
        TestTrue(TEXT("Door breathing atlas sprites set"), C.DoorsDimSprite != nullptr && C.DoorsLitSprite != nullptr);
        for (int32 B = 0; B < 2; ++B)
        {
            TestTrue(TEXT("Bolt sprites set"), C.Bolts[B].SpriteA != nullptr && C.Bolts[B].SpriteB != nullptr);
            TestTrue(TEXT("Bolt UV box ordered"), C.Bolts[B].U1 > C.Bolts[B].U0 && C.Bolts[B].V1 > C.Bolts[B].V0);
            TestTrue(TEXT("Sky flash sprite set"), C.Bolts[B].SkyFlashSprite != nullptr);
            TestTrue(TEXT("Sky flash UV box ordered"), C.Bolts[B].SkyU1 > C.Bolts[B].SkyU0 && C.Bolts[B].SkyV1 > C.Bolts[B].SkyV0);
        }
        for (int32 F = 0; F < C.FireCount; ++F)
        {
            const FFireFlipbook& Em = C.Fires[F];
            TestTrue(TEXT("Fire flipbook sheet index valid"), Em.SheetIdx >= 0 && Em.SheetIdx < 3);
            TestTrue(TEXT("Fire flipbook size and fps positive"), Em.WidthH > 0.f && Em.HeightH > 0.f && Em.FPS > 0.f);
            TestTrue(TEXT("Fire flipbook anchor in bounds"), Em.BaseU > 0.f && Em.BaseU < 1.f && Em.BaseV > 0.f && Em.BaseV < 1.f);
            TestTrue(TEXT("Fire flipbook ember count positive"), Em.EmberCount >= 3);
            const FFlipbookFrame F0 = EvaluateFireFlipbook(0.f, Em.FPS, Em.Phase);
            const FFlipbookFrame F1 = EvaluateFireFlipbook(1.f / Em.FPS, Em.FPS, Em.Phase);
            const FFlipbookFrame FWrap = EvaluateFireFlipbook(16.f / Em.FPS, Em.FPS, Em.Phase);
            TestTrue(TEXT("Flipbook frame indices in [0, 15]"), F0.Frame >= 0 && F0.Frame < 16 && F1.Frame >= 0 && F1.Frame < 16);
            TestEqual(TEXT("Flipbook advances by one frame"), F1.Frame, (F0.Frame + 1) % 16);
            TestEqual(TEXT("Flipbook wraps seamlessly after 16 frames"), FWrap.Frame, F0.Frame);
            TestTrue(TEXT("Flipbook UV sub-rect strictly ordered"), F0.U1 > F0.U0 && F0.V1 > F0.V0 && F0.U0 > 0.f && F0.U1 < 1.f && F0.V0 > 0.f && F0.V1 < 1.f);
            TestTrue(TEXT("Flipbook flicker stays in subtle range"), F0.Flicker >= 0.90f && F0.Flicker <= 1.05f);
        }
        for (int32 D = 0; D < C.DoorCount; ++D)
        {
            const FDoorBreath& Dr = C.Doors[D];
            TestTrue(TEXT("Door UV box ordered and in bounds"), Dr.U0 >= 0.f && Dr.U1 <= 1.f && Dr.U1 > Dr.U0 && Dr.V0 >= 0.f && Dr.V1 <= 1.f && Dr.V1 > Dr.V0 && Dr.Period > 0.f);
        }
        for (int32 R = 0; R < 2; ++R)
        {
            TestTrue(TEXT("Rune wheel occluder set"), C.Runes[R].Occluder != nullptr);
            TestTrue(TEXT("Rune wheel occluder rect ordered"), C.Runes[R].OccU1 > C.Runes[R].OccU0 && C.Runes[R].OccV1 > C.Runes[R].OccV0);
        }
        for (int32 S = 0; S < 3; ++S)
        {
            const FSmokeEmitter& Em = C.Smokes[S];
            const FSmokePuff P0 = SmokeParticle(0.f, 0, Em);
            const FSmokePuff P1 = SmokeParticle(Em.Life, 0, Em);
            TestTrue(TEXT("Smoke particle wraps cleanly after one lifetime"),
                     FMath::IsNearlyEqual(P0.U, P1.U, 0.001f) && FMath::IsNearlyEqual(P0.V, P1.V, 0.001f));
            TestTrue(TEXT("Smoke particle alpha in range"), P0.Alpha >= 0.f && P0.Alpha <= Em.MaxAlpha + 0.001f);
            TestTrue(TEXT("Smoke emitter rises upward-right"), Em.DriftU > 0.f && Em.DriftV < 0.f);
        }
    }

    // Clash 4-character logo entrance animation checks.
    const FLogoCharDef* Chars = LogoChars();
    float PrevCenterU = -1.f;
    for (int32 C = 0; C < LogoCharCount; ++C)
    {
        TestTrue(TEXT("Logo char sprites set"), Chars[C].OutlineSprite != nullptr && Chars[C].FillSprite != nullptr);
        TestTrue(TEXT("Logo char UV rect ordered and in [0,1]"),
                 Chars[C].U0 >= 0.f && Chars[C].U1 <= 1.f && Chars[C].U1 > Chars[C].U0 &&
                 Chars[C].V0 >= 0.f && Chars[C].V1 <= 1.f && Chars[C].V1 > Chars[C].V0);
        const float CenterU = (Chars[C].U0 + Chars[C].U1) * 0.5f;
        TestTrue(TEXT("Logo char X center increases monotonically"), CenterU > PrevCenterU);
        PrevCenterU = CenterU;
        if (C > 0)
            TestTrue(TEXT("Logo char start delays are staggered"), Chars[C].StartDelay > Chars[C - 1].StartDelay);
    }

    FLogoIntroClock IntroClk;
    const int32 DummyHudA = 1, DummyHudB = 2;
    TestEqual(TEXT("Intro clock starts at 0"), IntroClk.Advance(&DummyHudA, 5, 10.f), 0.f);
    TestTrue(TEXT("Intro clock clamps startup hitch to <= 1/30s"),
             FMath::IsNearlyEqual(IntroClk.Advance(&DummyHudA, 5, 10.5f), 1.f / 30.f, 0.001f));
    TestEqual(TEXT("Intro clock resets on variant change"), IntroClk.Advance(&DummyHudA, 4, 10.6f), 0.f);
    TestEqual(TEXT("Intro clock resets on HUD owner change"), IntroClk.Advance(&DummyHudB, 4, 10.7f), 0.f);
    TestEqual(TEXT("Intro clock resets on clock rewind"), IntroClk.Advance(&DummyHudB, 4, 1.0f), 0.f);

    for (int32 C = 0; C < LogoCharCount; ++C)
    {
        const FLogoCharState Hidden = EvaluateLogoChar(0.f, C);
        TestEqual(TEXT("Logo char starts hidden at t=0"), Hidden.Alpha, 0.f);
        TestFalse(TEXT("Logo char has not impacted at t=0"), Hidden.bImpacted);

        const FLogoCharState Flight = EvaluateLogoChar(Chars[C].StartDelay + 0.05f, C);
        TestTrue(TEXT("Logo char zooms down mid-flight"), Flight.Alpha > 0.f && Flight.ScaleX > 1.3f && Flight.OffsetY < -0.1f);

        const FLogoCharState Squash = EvaluateLogoChar(Chars[C].StartDelay + 0.24f, C);
        TestTrue(TEXT("Logo char squashes wide/short on impact"), Squash.bImpacted && Squash.ScaleX > 1.05f && Squash.ScaleY < 0.95f);
        TestTrue(TEXT("Logo char shows impact flash immediately after landing"), Squash.ImpactFlash > 0.3f);

        const FLogoCharState Settled = EvaluateLogoChar(1.50f, C);
        TestEqual(TEXT("Logo char fully opaque after settling"), Settled.Alpha, 1.f);
        TestEqual(TEXT("Logo char impact flash decays to 0"), Settled.ImpactFlash, 0.f);
        TestTrue(TEXT("Logo char idle stays tight around rest pose"),
                 FMath::Abs(Settled.OffsetX) < 0.001f && FMath::Abs(Settled.OffsetY) <= 0.01f &&
                 FMath::Abs(Settled.Angle) < 0.001f && Settled.ScaleX >= 0.99f && Settled.ScaleX <= 1.05f);

        const FLogoSpark MidSp = EvaluateLogoSpark(0.10f, C, 0, 6);
        TestTrue(TEXT("Logo impact spark active mid-burst"), MidSp.WidthH > 0.f && MidSp.HeightH > 0.f && MidSp.Alpha > 0.f && MidSp.Alpha <= 1.f);
        const FLogoSpark DeadSp = EvaluateLogoSpark(0.45f, C, 0, 6);
        TestEqual(TEXT("Logo impact spark fades out completely"), DeadSp.Alpha, 0.f);
    }

    TestTrue(TEXT("Staggered arrival: char 0 visible before char 1"),
             EvaluateLogoChar(Chars[0].StartDelay + 0.05f, 0).Alpha > 0.f &&
             EvaluateLogoChar(Chars[0].StartDelay + 0.05f, 1).Alpha == 0.f);
    TestTrue(TEXT("Staggered arrival: char 2 impacted before char 3"),
             EvaluateLogoChar(Chars[2].StartDelay + 0.22f, 2).bImpacted &&
             !EvaluateLogoChar(Chars[2].StartDelay + 0.22f, 3).bImpacted);
    return true;
}
#endif
