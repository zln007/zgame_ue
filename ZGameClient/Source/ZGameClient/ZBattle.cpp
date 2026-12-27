#include "ZBattle.h"
#include "ZExitPace.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
static TArray<FRow> Records(const FRow& Parent, const TCHAR* Key)
{
    TArray<FRow> Result;
    for (auto& Value : Parent->GetArrayField(Key))
        Result.Add(Value->AsObject());
    return Result;
}

// Offsets are relative to this exact rendered text, including line breaks and repeated names.
static bool ReadTipSpans(const FRow& Source, const FString& Text, TArray<FCardLink>& Links,
                         TArray<FCardSpan>& Spans, bool Nested = false)
{
    const TCHAR* LinkKey = Nested ? TEXT("bodyLinks") : TEXT("links");
    const TCHAR* ValueKey = Nested ? TEXT("bodyValueRanges") : TEXT("valueRanges");
    if (Source->HasField(LinkKey))
    {
        for (const auto& Row : Records(Source, LinkKey))
        {
            Spans.Add({Row->GetIntegerField(TEXT("start")), Row->GetIntegerField(TEXT("end")), Links.Num()});
            auto& Link = Links.AddDefaulted_GetRef();
            const FString Kind = Row->GetStringField(TEXT("kind"));
            Link.Buff = Kind == TEXT("buff");
            if (Kind == TEXT("range"))
            {
                static const TMap<FString, ESkillArea> Shapes{
                    {TEXT("圆形"), ESkillArea::Circle}, {TEXT("脚点圆"), ESkillArea::Feet},
                    {TEXT("方形"), ESkillArea::Square}, {TEXT("邻格"), ESkillArea::Ring},
                    {TEXT("单体"), ESkillArea::Single}, {TEXT("直线"), ESkillArea::Line},
                    {TEXT("射线"), ESkillArea::Rays}, {TEXT("全场"), ESkillArea::Global}};
                FString Center, Shape;
                if (!Row->TryGetStringField(TEXT("center"), Center) || (Center != TEXT("自身") && Center != TEXT("目标")) ||
                    !Row->TryGetStringField(TEXT("shape"), Shape) || !Shapes.Contains(Shape) ||
                    !Row->TryGetNumberField(TEXT("radius"), Link.Radius) || !FMath::IsWithinInclusive(Link.Radius, 0.f, 64.f))
                    return false;
                Link.Shape = Shapes.FindChecked(Shape);
                Link.Self = Center == TEXT("自身");
                if (Row->HasField(TEXT("impactRadius")) &&
                    (Link.Shape != ESkillArea::Circle || !Row->TryGetNumberField(TEXT("impactRadius"), Link.ImpactRadius) ||
                     !FMath::IsWithinInclusive(Link.ImpactRadius, .01f, 8.f)))
                    return false;
            }
            Link.Title = Row->GetStringField(TEXT("title"));
            // Range links also carry a compact grid for clients that can only draw text.
            if (Kind != TEXT("range") || !Row->TryGetStringField(TEXT("diagramBody"), Link.Body))
                Link.Body = Row->GetStringField(TEXT("body"));
            if (!ReadTipSpans(Row, Link.Body, Link.Children, Link.BodySpans, true))
                return false;
        }
    }
    if (Source->HasField(ValueKey))
        for (const auto& Row : Records(Source, ValueKey))
            Spans.Add({Row->GetIntegerField(TEXT("start")), Row->GetIntegerField(TEXT("end"))});
    // Merge once on load. Link indices must stay stable when values precede a clickable word.
    Spans.Sort([](const FCardSpan& A, const FCardSpan& B) { return A.Start < B.Start; });
    int32 Cursor = 0;
    for (const auto& Span : Spans)
    {
        if (Span.Start < Cursor || Span.Start >= Span.End || Span.End > Text.Len())
            return false;
        const FString Part = Text.Mid(Span.Start, Span.End - Span.Start);
        if (Span.LinkIndex == INDEX_NONE ? !Part.IsNumeric() : Part != Links[Span.LinkIndex].Title)
            return false;
        Cursor = Span.End;
    }
    return true;
}

bool FCardIdle::Load(const FRow& Row, const FRow& Catalog)
{
    Dir = Row->GetStringField(TEXT("dir"));
    int32 Time = 0;
    for (const auto& Value : Row->GetObjectField(TEXT("clips"))->GetArrayField(TEXT("idle")))
    {
        Time += Value->AsNumber();
        Ends.Add(Time);
    }
    if (Time <= 0)
        return false;
    UsePortrait(Catalog);
    if (!CardDir.IsEmpty())
        return IdleSize.X > 0 && IdleSize.Y > 0;

    // A missing portrait uses one complete idle track with its own crop offsets.
    FBattleFrames Set;
    TArray<FMotionFrame> Poses;
    TArray<int32> Times;
    if (!Set.Load(Dir) || !Set.Read(TEXT("idle"), Poses, Times) || Times != Ends)
        return false;
    FBox2D Bounds(ForceInit);
    for (const auto& Pose : Poses)
    {
        Bounds += -Pose.Pivot;
        Bounds += FVector2D(Pose.Box.Size()) - Pose.Pivot;
    }
    const FVector2D Origin(Bounds.GetCenter().X, Bounds.Max.Y);
    for (const auto& Pose : Poses)
        IdleOffsets.Add(-Pose.Pivot - Origin);
    IdleSize = Bounds.GetSize();
    FootX = -Origin.X;
    FootWidth = IdleSize.X * .5f;
    return true;
}

void FCardIdle::UsePortrait(const FRow& Catalog)
{
    if (!Catalog || !Catalog->HasField(Dir))
        return;
    const auto& Layout = Catalog->GetObjectField(Dir);
    if (!Layout || Layout->GetIntegerField(TEXT("frames")) != Ends.Num())
        return;
    const FString Folder = Layout->GetStringField(TEXT("path"));
    for (int32 I = 1; I <= Ends.Num(); ++I)
        if (!FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("B") / Folder /
                                FString::Printf(TEXT("%d.png"), I)))
            return;
    CardDir = Folder;
    IdleSize = {Layout->GetNumberField(TEXT("width")), Layout->GetNumberField(TEXT("height"))};
    IdleOffsets.Init(FVector2D(-Layout->GetNumberField(TEXT("center")), -Layout->GetNumberField(TEXT("baseline"))),
                     Ends.Num());
    FootX = Layout->GetNumberField(TEXT("footX"));
    FootWidth = Layout->GetNumberField(TEXT("footWidth"));
    Overhang = Layout->GetNumberField(TEXT("overhang"));
    for (const auto& Contact : Layout->GetArrayField(TEXT("contacts")))
    {
        const auto& P = Contact->AsArray();
        if (P.Num() == 3)
            GroundContacts.Emplace(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber());
    }
}

int32 FCardIdle::IdleFrame(float Seconds) const
{
    const int32 Ms = FMath::FloorToInt(Seconds * 1000) % Ends.Last();
    return Ends.IndexOfByPredicate([Ms](int32 End) { return Ms < End; });
}

bool FUnitSpec::LoadStarStats(const FRow& Row)
{
    const TArray<TSharedPtr<FJsonValue>>* Levels = nullptr;
    const bool HasTraitStats = Id >= 1001 && Id <= 1003;
    if (!Row->TryGetArrayField(TEXT("starStats"), Levels) || Levels->Num() != (HasTraitStats ? 5 : 4))
        return false;
    StarStats.Reset(5);
    if (!HasTraitStats)
        StarStats.AddDefaulted(); // The first exported undead level is one star.
    for (const auto& Level : *Levels)
    {
        const auto& Stats = Level->AsObject();
        auto& Mul = StarStats.AddDefaulted_GetRef();
        if (!Stats || !TryReadFixed(*Stats, TEXT("hp"), Mul.HP) ||
            !TryReadFixed(*Stats, TEXT("atk"), Mul.Attack) ||
            !TryReadFixed(*Stats, TEXT("def"), Mul.Defense) ||
            !TryReadFixed(*Stats, TEXT("speed"), Mul.Speed) ||
            (Id == 2006 && (!TryReadFixed(*Stats, TEXT("knowledge"), Mul.Knowledge) || Mul.Knowledge <= 0)) ||
            Mul.HP <= 0 || Mul.Attack <= 0 || Mul.Defense <= 0 || Mul.Speed <= 0)
            return false;
        if (HasTraitStats &&
            (!TryReadFixed(*Stats, TEXT("physicalTaken"), Mul.PhysicalTaken) ||
             !Stats->TryGetNumberField(TEXT("targetJob"), Mul.TargetJob) ||
             !TryReadFixed(*Stats, TEXT("jobMul"), Mul.JobMul) ||
             !TryReadFixed(*Stats, TEXT("critBonus"), Mul.CritBonus) ||
             !TryReadFixed(*Stats, TEXT("rangeBonus"), Mul.RangeBonus) ||
             !FMath::IsWithinInclusive(Mul.PhysicalTaken, FFixed(0), FFixed(1)) || Mul.JobMul < 1 || Mul.TargetJob <= 0 ||
             Mul.CritBonus < 0 || Mul.RangeBonus < 0))
            return false;
        if (HasTraitStats && Stats->HasField(TEXT("cavalryTaken")) &&
            (!TryReadFixed(*Stats, TEXT("cavalryTaken"), Mul.CavalryTaken) ||
             !FMath::IsWithinInclusive(Mul.CavalryTaken, FFixed(0), FFixed(1))))
            return false;
    }
    return true;
}

bool FRaiseShieldRules::Load(const FRow& Row)
{
    *this = {};
    // The roster can omit the entire active list when the trait is disabled.
    if (!Row->HasField(TEXT("skills")))
        return true;
    for (const auto& Skill : Records(Row, TEXT("skills")))
    {
        if (Skill->GetIntegerField(TEXT("id")) != 3037 || !Skill->GetBoolField(TEXT("active")))
            continue;
        const FRow* Shield = nullptr;
        double Seconds = 0, CD = 0;
        if (Skill->GetIntegerField(TEXT("slot")) != Slot || Skill->GetStringField(TEXT("targets")) != TEXT("self") ||
            !Skill->TryGetNumberField(TEXT("duration"), Seconds) || Seconds <= 0 ||
            !Skill->TryGetNumberField(TEXT("cooldown"), CD) || CD < 0 ||
            !Skill->TryGetObjectField(TEXT("shield"), Shield) ||
            !TryReadFixed(**Shield, TEXT("moveMul"), MoveMul) || !FMath::IsWithinInclusive(MoveMul, FFixed(0), FFixed(1)) ||
            !TryReadFixed(**Shield, TEXT("rangedTakenMul"), RangedTakenMul) || !FMath::IsWithinInclusive(RangedTakenMul, FFixed(0), FFixed(1)))
            return false;
        Duration = BattleTime::FromSeconds(Seconds);
        Cooldown = BattleTime::FromSeconds(CD);
        return Enabled();
    }
    return true;
}

bool FUnitSpec::LoadCavalry(const FRow& Row)
{
    // The compiled roster selects 1016 or 1034. Art fallback must never change the active trait.
    const FRow *Charge = nullptr, *Stats = nullptr;
    double Seconds = 0;
    if (!Row->TryGetObjectField(TEXT("charge"), Charge) || !Row->TryGetObjectField(TEXT("statMul"), Stats) ||
        !(*Charge)->TryGetBoolField(TEXT("active"), Cavalry.Active) ||
        !(*Charge)->TryGetNumberField(TEXT("slot"), Cavalry.Slot) ||
        (Cavalry.Slot != 5 && Cavalry.Slot != 6) ||
        !(*Charge)->TryGetNumberField(TEXT("runSeconds"), Seconds) ||
        !TryReadFixed(**Charge, TEXT("moveMul"), Cavalry.ChargeMoveMul) ||
        !TryReadFixed(**Charge, TEXT("attackMul"), Cavalry.ChargeAttackMul) ||
        !TryReadFixed(**Stats, TEXT("atk"), Cavalry.AttackMul) ||
        !TryReadFixed(**Stats, TEXT("speed"), Cavalry.SpeedMul) ||
        !TryReadFixed(**Stats, TEXT("def"), Cavalry.DefenseMul) ||
        !TryReadFixed(*Row, TEXT("infantryStrikeMul"), Cavalry.InfantryStrikeMul))
        return false;
    ChargeMs = (FFixed(Seconds) * 1000).Round();
    return ChargeMs > 0 && Cavalry.ChargeMoveMul > 0 && Cavalry.ChargeAttackMul > 0 &&
           Cavalry.AttackMul > 0 && Cavalry.SpeedMul > 0 && Cavalry.DefenseMul > 0 && Cavalry.InfantryStrikeMul >= 1;
}

void FUnitSpec::LoadClips(const FRow& Row)
{
    Dir = Row->GetStringField(TEXT("dir"));
    // Advanced specs start as a copy of the base form. Do not retain its skill tracks.
    SkillClips.Reset();
    SteelOffset.Reset();
    ImpactMs = 0;
    Cavalry.FinishImpactMs = INDEX_NONE;
    Row->TryGetNumberField(TEXT("impactMs"), ImpactMs);
    GhostSockets.Reset();
    if (Row->HasField(TEXT("ghostSockets")))
        for (const auto& Value : Row->GetArrayField(TEXT("ghostSockets")))
        {
            const auto& XY = Value->AsArray();
            if (XY.Num() == 2)
                GhostSockets.Emplace(XY[0]->AsNumber(), XY[1]->AsNumber());
        }
    if (Row->HasField(TEXT("skillClips")))
    {
        FBattleFrames Set;
        const bool Loaded = Set.Load(Dir);
        for (const auto& Clip : Records(Row, TEXT("skillClips")))
        {
            FSkillClip Skill;
            Skill.Action = Clip->GetStringField(TEXT("action"));
            Skill.Loop = Clip->GetBoolField(TEXT("loop"));
            Skill.Finish = Clip->GetBoolField(TEXT("finish"));
            Clip->TryGetNumberField(TEXT("releaseMs"), Skill.ReleaseMs);
            const auto& OffsetPx = Clip->GetArrayField(TEXT("spriteOffset"));
            if (OffsetPx.Num() != 2)
                continue;
            Skill.Offset = {OffsetPx[0]->AsNumber(), OffsetPx[1]->AsNumber()};
            for (const auto& Slot : Clip->GetArrayField(TEXT("slots")))
                Skill.Slots.Add(Slot->AsNumber());
            int32 End = 0;
            for (const auto& Duration : Clip->GetArrayField(TEXT("durationMs")))
            {
                End += Duration->AsNumber();
                Skill.Ends.Add(End);
            }
            // An optional missing skill must not abort the entire board atlas.
            TArray<FMotionFrame> Poses;
            TArray<int32> Times;
            if (!Loaded || !Set.Read(Skill.Action, Poses, Times) || Times != Skill.Ends)
            {
                UE_LOG(LogTemp, Warning, TEXT("Incomplete skill animation, keeping basic actions: %s/%s"), *Dir, *Skill.Action);
                continue;
            }
            if (Skill.Finish && Skill.Slots.Contains(5))
                Clip->TryGetNumberField(TEXT("hitTimeMs"), Cavalry.FinishImpactMs);
            if (End > 0)
                SkillClips.Add(MoveTemp(Skill));
        }
    }
    int32 K = 0;
    for (const TCHAR* Key : {TEXT("idle"), TEXT("run"), TEXT("attack")})
    {
        auto& Pair = Row->GetArrayField(TEXT("offsets"))[K]->AsArray();
        Offset[K] = FVector2D(Pair[0]->AsNumber(), Pair[1]->AsNumber());
        int32 Time = 0;
        Frames[K].Reset();
        for (auto Value : Row->GetObjectField(TEXT("clips"))->GetArrayField(Key))
        {
            Time += Value->AsNumber();
            Frames[K].Add(Time);
        }
        ++K;
    }
    const auto& Clips = Row->GetObjectField(TEXT("clips"));
    const auto& Offsets = Row->GetArrayField(TEXT("offsets"));
    if (Clips->HasField(TEXT("attack2")) && Offsets.IsValidIndex(K))
    {
        const auto& Pair = Offsets[K]->AsArray();
        if (Pair.Num() == 2)
            SteelOffset = FVector2D(Pair[0]->AsNumber(), Pair[1]->AsNumber());
    }
}

void FCard::LoadBattleScales(const FRow& Row)
{
    // Older Landscape exports omit both fields. A blank advanced value inherits the base.
    if (!Row->TryGetNumberField(TEXT("scale"), BaseScale) || BaseScale <= 0)
        BaseScale = 1;
    if (!Row->TryGetNumberField(TEXT("advScale"), AdvScale) || AdvScale <= 0)
        AdvScale = BaseScale;
}

// Recovery windows are authored in tenths of a second independently of sprite files.
// Missing clips, replacements, or slower cosmetic attacks never grant or remove an action.
int32 FUnitSpec::RecoveryTicks(EUnitForm Form, bool Finisher) const
{
    const bool Advanced = Form == EUnitForm::Advanced;
    switch (Id)
    {
    case 1001: return BattleTime::FromTenths(6);
    case 1002: return BattleTime::FromTenths(5);
    case 1003: return BattleTime::FromTenths(4);
    case 1004: return BattleTime::FromTenths(9);
    case 1005: return BattleTime::FromTenths(11);
    case 1006: return BattleTime::FromTenths(Finisher ? 7 : 9);
    case 1007: return BattleTime::FromTenths(5);
    case 1008: return BattleTime::FromTenths(7);
    case 2001: return BattleTime::FromTenths(Advanced ? 8 : 6);
    case 2002: return BattleTime::FromTenths(Advanced ? 9 : 6);
    case 2003: return BattleTime::FromTenths(8);
    case 2004: return BattleTime::FromTenths(7);
    case 2005: return BattleTime::FromTenths(6);
    case 2006: return BattleTime::FromTenths(32);
    // Complete the mounted swing before pursuing, even if the first hit kills.
    // The commander's 760 ms recovery ends on the next 50 ms simulation step.
    case 2007: return BattleTime::FromTenths(Advanced ? 8 : 9);
    case 2010: return BattleTime::FromTenths(6);
    case 2011: return BattleTime::FromTenths(9);
    case 2013:
    case 2014: return BattleTime::FromTenths(7);
    default: return 0;
    }
}

bool FUnitSpec::LoadCampTiming(const FRow& Row)
{
    double Duration = 0;
    if (!TryReadFixed(*Row, TEXT("spawnInterval"), Spawn) || Spawn <= 0 ||
        !Row->TryGetNumberField(TEXT("campDuration"), Duration) ||
        Duration < BattleTime::Step || Duration > BattleTime::Limit * BattleTime::Step)
        return false;
    CampDuration = BattleTime::FromSeconds(Duration);
    return true;
}

bool FBattleSources::Read(const FString& Folder)
{
    const FString Dir = FPaths::ProjectContentDir() / Folder;
    // The editor treats newly added .json files under Content as DataTable imports.
    const TCHAR* Table = Folder == TEXT("B/config") ? TEXT("Landscape.json") : TEXT("Landscape.rules");
    return FFileHelper::LoadFileToString(Landscape, *(Dir / Table)) &&
           FFileHelper::LoadFileToString(Hand, *(Dir / TEXT("Hand.rules"))) &&
           FFileHelper::LoadFileToString(Equipment, *(Dir / TEXT("Equipment.rules"))) &&
           FFileHelper::LoadFileToArray(AI, *(Dir / TEXT("AiRules.bin")));
}

bool FBattle::Load(bool WithArt)
{
    auto Input = MakeShared<FBattleSources>();
    return Input->Read() && LoadSources(Input, WithArt);
}

bool FBattle::LoadSources(TSharedPtr<const FBattleSources> InSources, bool WithArt, bool Archive)
{
    Sources = MoveTemp(InSources);
    WithArtLoaded = WithArt;
    if (!Sources || !AI.Decode(Sources->AI) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Sources->Landscape), Data) || !Data)
        return false;
    if (!HandConfig.Load(Sources->Hand, Archive))
    {
        UE_LOG(LogTemp, Error, TEXT("Invalid B/config/Hand.rules. Export hand.xlsx before starting Play."));
        return false;
    }
    if ((!TryReadFixed(*Data, TEXT("targetRadius"), TargetRadius) && !Archive) || TargetRadius <= 0 || TargetRadius > 5)
        return false;
    if (Data->HasField(TEXT("skillRadii")))
    {
        const FRow* Radii = nullptr;
        if (!Data->TryGetObjectField(TEXT("skillRadii"), Radii)) return false;
        for (const auto& Pair : (*Radii)->Values)
        {
            const bool Circle = (!RevisedSkillAreas() && Pair.Key == TEXT("3035")) ||
                Pair.Key == TEXT("1056") || Pair.Key == TEXT("1017") ||
                Pair.Key == TEXT("1056_hit") || Pair.Key == TEXT("1048") || Pair.Key == TEXT("1053") ||
                Pair.Key == TEXT("1036") || Pair.Key == TEXT("3043") || Pair.Key == TEXT("1068") ||
                Pair.Key == TEXT("1069") || Pair.Key == TEXT("3056") ||
                (RevisedSkillAreas() && (Pair.Key == TEXT("1039") || Pair.Key == TEXT("1043")));
            double R;
            if (!Pair.Value->TryGetNumber(R) || !FMath::IsWithinInclusive(R, 0., 8.) ||
                (Circle ? R < .01 : R != int32(R))) return false;
        }
    }
    ConfigHash = RulesHash(Data, AI.SourceHash);
    Maps = Records(Data, TEXT("maps"));
    Towers = Records(Data, TEXT("towers"));
    if (!LoadTowerRoutes()) return false;
    for (const auto& Route : TowerRoutes)
        if (!HandConfig.TowerKindLimits.Contains(Route.Kind))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing hand.xlsx tower limit for kind %d."), Route.Kind);
            return false;
        }
    Skills = Records(Data, TEXT("skills"));
    if (Skills.Num() != 3) return false;
    const auto Horn = Records(Skills[0], TEXT("effects"));
    if (Horn.IsEmpty() || Horn[0]->GetStringField(TEXT("kind")) != TEXT("haste")) return false;
    HornMove = Horn[0]->GetNumberField(TEXT("value"));
    HornAttack = Horn[0]->GetNumberField(TEXT("value2"));
    const auto Frost = Records(Skills[2], TEXT("effects"));
    const auto* SlowEffect = Frost.FindByPredicate([](const FRow& E) { return E->GetStringField(TEXT("kind")) == TEXT("slow"); });
    if (!SlowEffect || !TryReadFixed(**SlowEffect, TEXT("value"), FrostMove) ||
        !FMath::IsWithinInclusive(FrostMove, FFixed(0), FFixed(1)))
        return false;
    auto UnitRows = Records(Data, TEXT("units"));
    PlayerCardCount = UnitRows.Num();
    if (Data->HasField(TEXT("neutralUnits")))
        UnitRows.Append(Records(Data, TEXT("neutralUnits")));
    if (!LoadEquipmentText(UnitRows))
    {
        UE_LOG(LogTemp, Error, TEXT("Invalid B/config/Equipment.rules. Export equipcard.xlsx and equipbuff.xlsx before starting Play."));
        return false;
    }
    Mines = Records(Data, TEXT("mines"));
    for (auto Row : Records(Data, TEXT("terrain")))
        Terrain.Add(Row->GetIntegerField(TEXT("id")), Row);
    if (WithArt)
    {
        auto ReadRuleTip = [&](const TCHAR* Key, FCardAbility& Tip)
        {
            const FRow* Rule = nullptr;
            return Data->TryGetObjectField(Key, Rule) &&
                (*Rule)->TryGetStringField(TEXT("name"), Tip.Name) && !Tip.Name.IsEmpty() &&
                (*Rule)->TryGetStringField(TEXT("detail"), Tip.Detail) && !Tip.Detail.IsEmpty();
        };
        if (!ReadRuleTip(TEXT("flight"), Flight) || !ReadRuleTip(TEXT("magicAttackTip"), MagicAttackTip) ||
            !ReadRuleTip(TEXT("siegeAttackTip"), SiegeAttackTip))
            return false;
        for (auto Row : Records(Data, TEXT("properties")))
            Properties.Add(Row->GetIntegerField(TEXT("id")), Row);
        for (int32 Key = 1; Key <= 9; ++Key)
            if (!Properties.Contains(Key))
                return false;
        for (const auto& Row : Records(Data, TEXT("buffs")))
        {
            auto& Buff = Buffs.Add(Row->GetIntegerField(TEXT("id")));
            Buff.Name = Row->GetStringField(TEXT("name"));
            Buff.Sprite = Row->GetStringField(TEXT("sprite"));
            Row->TryGetStringField(TEXT("detail"), Buff.Detail);
        }
    }
    FRow CardArt;
    FString ArtJson;
    if (WithArt && FFileHelper::LoadFileToString(ArtJson, *(FPaths::ProjectContentDir() / TEXT("B/card_hd/layout.json"))))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ArtJson), CardArt);
    FRow Framing;
    if (WithArt && FFileHelper::LoadFileToString(ArtJson, *(FPaths::ProjectContentDir() / TEXT("B/card_hd/cardsbg/framing.json"))))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ArtJson), Framing);
    const FRow* FormBackdrops = nullptr;
    if (Framing)
        Framing->TryGetObjectField(TEXT("forms"), FormBackdrops);
    for (int32 Index = 0; Index < UnitRows.Num(); ++Index)
    {
        const auto& Row = UnitRows[Index];
        const bool Neutral = !IsPlayerCard(Index);
        FCard& C = (Neutral ? NeutralUnits : Cards).AddDefaulted_GetRef();
        if (WithArt)
        {
            C.Name = Row->GetStringField(TEXT("name"));
            if (!C.Idle.Load(Row, CardArt) ||
                (Row->HasField(TEXT("advPortrait")) && !C.AdvIdle.Load(Row->GetObjectField(TEXT("advPortrait")), CardArt)))
                return false;
            if (C.AdvIdle.Dir == TEXT("zombie_v2"))
            {
                auto Motion = MakeShared<FBodyMotion>();
                if (Motion->Load(C.AdvIdle.Dir, TEXT("decay")))
                    C.AdvancedMotion = MoveTemp(Motion);
                else
                    UE_LOG(LogTemp, Warning, TEXT("Zombie king art incomplete, keeping base clips"));
            }
            C.LoadClips(Row);
            C.LoadBattleScales(Row);
            if (Neutral)
                C.Shadow = TEXT("cardsbg/card-unit-shadow");
        }
        if (WithArt && !Neutral)
        {
            C.FootRatio = Row->GetNumberField(TEXT("footRatio"));
            C.Body = Row->GetStringField(TEXT("body"));
            C.AdvBody = C.Body;
            C.AdvFootRatio = C.FootRatio;
            Row->TryGetStringField(TEXT("advBody"), C.AdvBody);
            Row->TryGetNumberField(TEXT("advFootRatio"), C.AdvFootRatio);
            const auto& Art = Row->GetObjectField(TEXT("art"));
            for (FCardIdle* Portrait : {&C.Idle, &C.AdvIdle})
            {
                FString Backdrop;
                if (!FormBackdrops || !(*FormBackdrops)->TryGetStringField(Portrait->Dir, Backdrop))
                    Backdrop = Art->GetStringField(TEXT("backdrop"));
                Portrait->Background = TEXT("cardsbg/") + Backdrop;
                if (Framing)
                    Framing->TryGetNumberField(Backdrop, Portrait->DetailCenterY);
            }
            C.Shadow = TEXT("cardsbg/") + Art->GetStringField(TEXT("shadow"));
        }
        C.JobId = Row->GetIntegerField(TEXT("job"));
        C.RaceId = Row->GetIntegerField(TEXT("race"));
        C.Stars = Neutral ? 1 : Row->GetIntegerField(TEXT("stars"));
        C.Advanced = C.Stars == 4 && Row->GetBoolField(TEXT("advanced"));
        C.Knowledge = Row->GetIntegerField(TEXT("knowledge"));
        if (WithArt)
        {
            C.Race = Row->GetStringField(TEXT("raceName"));
            C.Job = Row->GetStringField(TEXT("jobName"));
            C.Shards = Neutral ? 0 : Row->GetIntegerField(TEXT("shards"));
            C.AdvCost = Neutral ? 0 : Row->GetIntegerField(TEXT("advCost"));
            C.AdvMats = Neutral ? 0 : Row->GetIntegerField(TEXT("advMats"));
            C.Bio = Row->GetStringField(TEXT("bio"));
            auto Abilities = [&](const TCHAR* Key, TArray<FCardAbility>& Out)
            {
                for (const auto& Ability : Records(Row, Key))
                {
                    auto& Item = Out.AddDefaulted_GetRef();
                    Item.Name = Ability->GetStringField(TEXT("name"));
                    Item.Detail = Ability->GetStringField(TEXT("detail"));
                    Ability->TryGetNumberField(TEXT("baseCooldown"), Item.BaseCooldown);
                    if (!ReadTipSpans(Ability, Item.Detail, Item.Links, Item.Spans))
                        return false;
                }
                return true;
            };
            if (!Abilities(TEXT("traits"), C.Traits) || !Abilities(TEXT("starSkills"), C.StarSkills))
                return false;
            C.AdvName = Row->GetStringField(TEXT("advName"));
            if (!Neutral)
            {
                for (auto& Cost : Row->GetArrayField(TEXT("costs")))
                    C.Costs.Add(Cost->AsNumber());
                if (C.AdvCost <= 0 || C.AdvMats < 0 || C.Costs.Num() < 3)
                    return false;
            }
            if (C.Traits.Num() != 2 || C.StarSkills.Num() != 4)
                return false;
        }
        C.Id = Row->GetIntegerField(TEXT("id"));
        // Some advanced forms have a single approved lobby portrait but no battle clip yet.
        if (WithArt && C.AdvIdle.Ends.IsEmpty())
        {
            const FString Folder = FString::Printf(TEXT("card_hd/%d_v2"), C.Id);
            if (FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("B") / Folder / TEXT("1.png")))
                C.AdvIdle.CardDir = Folder;
        }
        C.Rank = Row->GetIntegerField(TEXT("rank"));
        C.Cap = Row->GetIntegerField(TEXT("cap"));
        if (!Row->TryGetNumberField(TEXT("buildingHp"), C.BuildingHP) || C.BuildingHP <= 0) return false;
        Row->TryGetNumberField(TEXT("campUpgradePrice"), C.CampUpgradePrice);
        C.HP = Row->GetNumberField(TEXT("hp"));
        C.Attack = Row->GetNumberField(TEXT("atk"));
        C.Defense = Row->GetNumberField(TEXT("defense"));
        C.Crit = Row->GetNumberField(TEXT("critChance"));
        C.Interval = Row->GetNumberField(TEXT("interval"));
        C.Range = FFixed(Row->GetNumberField(TEXT("range"))) - 1;
        if ((!TryReadFixed(*Row, TEXT("collisionRadius"), C.CollisionRadius) && !Archive) ||
            C.CollisionRadius < .05 || C.CollisionRadius > .45) return false;
        C.Speed = Row->GetNumberField(TEXT("speed"));
        if (!C.LoadCampTiming(Row)) return false;
        C.Flying = Row->GetBoolField(TEXT("flying"));
        double AttackType = 0;
        if (!Row->TryGetNumberField(TEXT("attackType"), AttackType) ||
            (AttackType != 1 && AttackType != 2 && AttackType != 3))
            return false;
        C.AttackType = static_cast<EDamageKind>(static_cast<uint8>(AttackType));
        if (Neutral)
        {
            const auto Traits = Records(Row, TEXT("traits"));
            if (Traits.Num() != 2) return false;
            if (Traits[0]->GetIntegerField(TEXT("id")) == 3072)
            {
                auto& J = C.Judgment;
                const FRow* Rules = nullptr;
                if (!Row->TryGetObjectField(TEXT("judgment"), Rules) ||
                    !(*Rules)->TryGetNumberField(TEXT("radius"), J.Radius) ||
                    !(*Rules)->TryGetNumberField(TEXT("first"), J.First) ||
                    !(*Rules)->TryGetNumberField(TEXT("interval"), J.Interval) ||
                    !(*Rules)->TryGetNumberField(TEXT("windup"), J.Windup) ||
                    !FMath::IsWithinInclusive(J.Radius, 1, 180) ||
                    !FMath::IsWithinInclusive(J.First, 1, 180) || !FMath::IsWithinInclusive(J.Windup, 1, 180) ||
                    !FMath::IsWithinInclusive(J.Interval, J.Windup + 1, 180)) return false;
                if (Archive && (*Rules)->HasField(TEXT("gap")) &&
                    (!(*Rules)->TryGetNumberField(TEXT("gap"), J.ReplayGap) ||
                     !FMath::IsWithinInclusive(J.ReplayGap, 1, 100))) return false;
                J.First *= BattleTime::Hz;
                J.Windup *= BattleTime::Hz;
                J.Interval *= BattleTime::Hz;
            }
            C.ReapSoul = Traits[0]->GetIntegerField(TEXT("id")) == 3057;
            C.VoidBody = Traits[1]->GetIntegerField(TEXT("id")) == 3058;
            if (C.ReapSoul && (!TryReadFixed(*Row, TEXT("reapChance"), C.ReapChance) ||
                               !FMath::IsWithinInclusive(C.ReapChance, FFixed(0), FFixed(1)) ||
                               !Row->TryGetNumberField(TEXT("reapRadius"), C.ReapRadius) || C.ReapRadius < 0))
                return false;
        }
        if (!Neutral && C.Id == 1001 && !C.RaiseShield.Load(Row))
            return false; // Both forms share the same base trait.
        if (!Neutral && C.Id == 2010 && !C.Oni.Load(Row))
            return false;
        if (!Neutral && C.Id == 2013 && (!Archive || Row->HasField(TEXT("ghostTamer"))))
            if (!C.GhostTamer.Load(Row, false, Archive))
                return false;
        if (!Neutral && C.Id == 2014 && (!Archive || Row->HasField(TEXT("ghostFleet"))))
        {
            C.Fleet = MakeShared<FGhostFleetRules>();
            if (!C.Fleet->Load(Row)) return false;
        }
        C.LeavesCorpse = Row->GetBoolField(TEXT("corpse"));
        if (!Neutral && C.Id == 2006 && !C.Necromancer.Load(Row))
            return false;
        const auto& Stats = Row->GetObjectField(TEXT("advStats"));
        auto& Adv = C.AdvancedSpec;
        Adv = C;
        if (C.Oni.Enabled() && !Adv.Oni.LoadMask(Stats))
            return false;
        if (C.GhostTamer.Enabled() && !Adv.GhostTamer.Load(Stats, true, Archive))
            return false;
        Adv.Necromancer.Promoted = C.Necromancer.Enabled();
        if ((!Neutral && !Row->TryGetNumberField(TEXT("buildingDamageMask"), Adv.BuildingDamageMask)) ||
            !FMath::IsWithinInclusive(Adv.BuildingDamageMask, 0, 63))
            return false;
        C.BuildingDamageMask = Adv.BuildingDamageMask & 31; // Slot 6 only exists after promotion.
        if (!Neutral && ((C.Id >= 1001 && C.Id <= 1003) || (C.Id >= 2001 && C.Id <= 2006)) &&
            (!C.LoadStarStats(Row) || !Adv.LoadStarStats(Stats)))
            return false;
        if (!Neutral && C.Id == 2007 && (!C.Knight.Load(Row) || !Adv.Knight.Load(Stats)))
            return false;
        if (!Neutral && C.Id == 2004 && (!C.Gargoyle.Load(Row) || !Adv.Gargoyle.Load(Stats)))
            return false;
        if (!Neutral && C.Id == 2005 && (!C.Vampire.Load(Row, false) || !Adv.Vampire.Load(Stats, true)))
            return false;
        if (!Neutral && C.Id == 2003 && (!C.Ghost.Load(Row, false) || !Adv.Ghost.Load(Stats, true)))
            return false;
        if (!Neutral && C.Id == 2002 && (!C.Zombie.Load(Row, false) || !Adv.Zombie.Load(Stats, true)))
            return false;
        if (!Neutral && C.Id == 1006 && (!C.LoadCavalry(Row) || !Adv.LoadCavalry(Stats)))
            return false;
        Stats->TryGetBoolField(TEXT("fortified"), Adv.Fortified);
        if (!Neutral && C.Id == 1005 && (!C.Bomber.Load(Row) || !Adv.Bomber.Load(Stats)))
            return false;
        if (!Neutral && C.Id == 1007 && (!C.Blizzard.Load(Row) || !Adv.Blizzard.Load(Stats) ||
            !C.Mage.Load(Row, false) || !Adv.Mage.Load(Stats, true)))
            return false;
        if (!Neutral && C.Id == 1008 && (!C.Angel.Load(Row, false) || !Adv.Angel.Load(Stats, true)))
            return false;
        if (!Neutral && C.Id == 1004 && (!C.Monk.Load(Row, false) || !Adv.Monk.Load(Stats, true)))
            return false;
        Adv.HP = Stats->GetNumberField(TEXT("hp"));
        Adv.Attack = Stats->GetNumberField(TEXT("atk"));
        Adv.Knowledge = Stats->GetIntegerField(TEXT("knowledge"));
        Adv.Defense = Stats->GetNumberField(TEXT("def"));
        Adv.Interval = FFixed(1) / Stats->GetNumberField(TEXT("atkSpeed"));
        Adv.Crit = FFixed(Stats->GetNumberField(TEXT("crit"))) / 100;
        TryReadFixed(*Stats, TEXT("pierceChance"), Adv.PierceChance);
        Adv.Range = FFixed(Stats->GetNumberField(TEXT("range"))) - 1;
        if ((!TryReadFixed(*Stats, TEXT("collisionRadius"), Adv.CollisionRadius) && !Archive) ||
            Adv.CollisionRadius < .05 || Adv.CollisionRadius > .45) return false;
        Adv.Speed = Stats->GetNumberField(TEXT("moveSpeed"));
        if (!Adv.LoadCampTiming(Stats)) return false;
        // Older exports carry only the advanced portrait. Keep a complete base clip set as fallback.
        if (WithArt && !C.AdvancedMotion && Row->HasField(TEXT("advPortrait")))
        {
            const auto& Art = Row->GetObjectField(TEXT("advPortrait"));
            if (Art->GetArrayField(TEXT("offsets")).Num() >= 3)
                Adv.LoadClips(Art);
        }
        if (!Neutral && C.Id == 1007 && (!C.Fireball.Load(Row, WithArt ? Row : FRow{}) ||
            !Adv.Fireball.Load(Stats, WithArt ? Row->GetObjectField(TEXT("advPortrait")) : FRow{})))
            return false;
        if (C.Rank < 1 || C.Rank > (Neutral ? 5 : 4) || C.Stars < 1 || C.Stars > 4)
            return false;
    }
    for (const TCHAR* Key :
         {TEXT("mine"), TEXT("tower"), TEXT("barracks50"), TEXT("barracks100"), TEXT("barracks250"), TEXT("mystery")})
    {
        Prices.Add(Data->GetObjectField(TEXT("BUILD_MARKER_COST"))->GetIntegerField(Key));
        Weights.Add(Data->GetObjectField(TEXT("BUILD_MARKER_WEIGHTS"))->GetIntegerField(Key));
        auto& Odds = Draw.AddDefaulted_GetRef();
        if (Prices.Num() > 2)
        {
            for (auto V : Data->GetObjectField(TEXT("BUILD_DRAW_WEIGHTS"))->GetArrayField(Key))
                Odds.Add(V->AsNumber());
            if (Odds.Num() != 5 || !Odds.ContainsByPredicate([](int32 W) { return W > 0; }))
                return false;
        }
    }
    for (auto& Special : HandConfig.Specials)
    {
        if (Special.Effect != ESpecialEffect::SummonNeutral) continue;
        Special.NeutralIndex = NeutralUnits.IndexOfByPredicate([&](const FCard& Card)
            { return Card.Id == Special.Params[0]; });
        if (Special.NeutralIndex < 0 || !FMath::IsWithinInclusive(Special.Params[1], 1, 180)) return false;
        if (NeutralUnits[Special.NeutralIndex].Judgment.Enabled())
            Special.Icon = FString::Printf(TEXT("card_hd/%d/1"), Special.Params[0]);
    }
    DefaultDeck(0);
    DefaultDeck(1);
    return ValidDeck(Deck[0]) && ValidDeck(Deck[1]) && Skills.Num() == 3 && MapFor(false) >= 0 && MapFor(true) >= 0;
}

namespace
{
struct FDeckRanks
{
    FDeckLimits Limits;
    int32 Counts[LegendaryRank + 1] = {};

    int32 Missing() const
    {
        return int32(!Counts[CommonRank]) + int32(!Counts[RareRank]) + int32(!Counts[EpicRank]);
    }

    bool Take(int32 Rank)
    {
        if ((Rank == EpicRank && Counts[Rank] >= Limits.MaxEpics) ||
            (Rank == LegendaryRank && Counts[Rank] >= Limits.MaxLegendaries)) return false;
        ++Counts[Rank];
        return true;
    }
};
}

void FBattle::DefaultDeck(int32 Side)
{
    Deck[Side].Reset();
    CompleteDeck(Deck[Side], Side + 1);
}

void FBattle::CompleteDeck(TArray<int32>& List, int32 PreferredFaction) const
{
    const auto Limits = DeckLimits();
    FDeckRanks Ranks{Limits};
    // Preserve the chosen length when only the rarity limits invalidate a smaller preset.
    const int32 TargetSize = List.Num() >= MinDeckSize ? FMath::Min(List.Num(), Limits.Size) : Limits.Size;
    // Keep the tail of a larger preset as the first choices for any needed replacements.
    TArray<int32> Overflow;
    if (List.Num() > TargetSize)
    {
        Overflow.Append(List.GetData() + TargetSize, List.Num() - TargetSize);
        List.SetNum(TargetSize);
    }
    int32 Free = TargetSize;
    for (int32 I = 0; I < List.Num(); ++I)
    {
        if (!IsPlayerCard(List[I]) || List.Find(List[I]) != I || !Ranks.Take(Cards[List[I]].Rank))
            List[I] = INDEX_NONE;
        else
            --Free;
    }
    for (int32 I = List.Num() - 1; I >= 0 && Free < Ranks.Missing(); --I)
    {
        if (List[I] == INDEX_NONE) continue;
        const int32 Rank = Cards[List[I]].Rank;
        if (Rank <= EpicRank && Ranks.Counts[Rank] == 1) continue;
        --Ranks.Counts[Rank];
        List[I] = INDEX_NONE;
        ++Free;
    }
    while (List.Num() < TargetSize) List.Add(INDEX_NONE);
    int32 Slot = List.Find(INDEX_NONE);
    auto Fill = [&](int32 I)
    {
        if (!IsPlayerCard(I) || List.Contains(I)) return;
        const int32 Rank = Cards[I].Rank;
        if (Free == Ranks.Missing() && (Rank > EpicRank || Ranks.Counts[Rank])) return;
        if (!Ranks.Take(Rank)) return;
        List[Slot] = I;
        --Free;
        Slot = List.Find(INDEX_NONE);
    };
    for (int32 I : Overflow)
    {
        if (Slot == INDEX_NONE) break;
        Fill(I);
    }
    for (bool Preferred : {true, false})
        for (int32 I = 0; I < PlayerCardCount && Slot != INDEX_NONE; ++I)
            if ((Cards[I].Id / 1000 == PreferredFaction) == Preferred) Fill(I);
}

FString FBattle::DeckError(const TArray<int32>& List, EReplayRules Rules) const
{
    const bool Legacy = !FlexibleDeck(Rules);
    const auto Limits = DeckLimits(Rules);
    const int32 Minimum = Legacy ? Limits.Size : MinDeckSize;
    if (List.Num() < Minimum) return FString::Printf(TEXT("至少上阵 %d 张兵种卡"), Minimum);
    if (List.Num() > Limits.Size) return FString::Printf(TEXT("最多上阵 %d 张兵种卡"), Limits.Size);
    FDeckRanks Ranks{Limits};
    for (int32 I = 0; I < List.Num(); ++I)
    {
        if (!IsPlayerCard(List[I])) return TEXT("无效的兵种卡");
        if (List.Find(List[I]) != I) return TEXT("同一兵种不能重复上阵");
        const int32 Rank = Cards[List[I]].Rank;
        if (!Ranks.Take(Rank))
            return Rank == EpicRank ? FString::Printf(TEXT("史诗卡最多上阵 %d 张"), Limits.MaxEpics)
                                    : FString::Printf(TEXT("传说卡最多上阵 %d 张"), Limits.MaxLegendaries);
    }
    if (!Legacy)
    {
        if (!Ranks.Counts[CommonRank]) return TEXT("至少上阵 1 张普通卡");
        if (!Ranks.Counts[RareRank]) return TEXT("至少上阵 1 张稀有卡");
        if (!Ranks.Counts[EpicRank]) return TEXT("至少上阵 1 张史诗卡");
    }
    return {};
}

FBuildOdds FBattle::BuildOdds(int32 Side, int32 Marker) const
{
    const auto& Base = Draw[Marker];
    int32 Counts[4] = {};
    for (int32 Card : Deck[Side])
        ++Counts[Cards[Card].Rank - 1];

    FBuildOdds Odds;
    int32 All = 0, Available = 0;
    for (int32 I = 0; I < 4; ++I)
    {
        All += Base[I];
        Odds.Weights[I] = Counts[I] ? Base[I] : 0;
        Available += Odds.Weights[I];
    }
    // If all represented ranks have zero weight, choose uniformly across the deck.
    if (!Available && All)
    {
        for (int32 I = 0; I < 4; ++I)
            Odds.Weights[I] = Counts[I];
        Available = Deck[Side].Num();
    }
    Odds.Weights[4] = Base[4];
    Odds.Total = Available + Base[4];
    if (Base[4] && Available != All)
    {
        // Redistribute only the successful draws. Keep the configured miss chance exact.
        for (int32 I = 0; I < 4; ++I)
            Odds.Weights[I] *= All;
        Odds.Weights[4] *= Available;
        Odds.Total = (All + Base[4]) * Available;
    }
    return Odds;
}

int32 FBattle::Roll(TConstArrayView<int32> Odds)
{
    int32 Sum = 0;
    for (int32 W : Odds)
        Sum += W;
    int32 Pick = BattleRandom::Range(Random, 1, Sum);
    for (int32 I = 0; I < Odds.Num(); ++I)
        if ((Pick -= Odds[I]) <= 0)
            return I;
    return INDEX_NONE;
}

int32 FBattle::Population(int32 Side) const
{
    int32 Count = 0;
    for (auto& U : Army)
        Count += U.Side == Side && U.HP > 0;
    return Count;
}
const FSoldier* FBattle::Soldier(int32 Serial) const
{
    if (Serial == INDEX_NONE)
        return nullptr;
    return Army.FindByPredicate([Serial](const FSoldier& U) { return U.Serial == Serial && U.HP > 0; });
}

int32 FBattle::MapFor(bool Mobile) const
{
    return Maps.IndexOfByPredicate([Mobile](const FRow& Map)
                                   { return Map->GetIntegerField(TEXT("id")) == (Mobile ? 102 : 101); });
}

int32 FBattle::NextMap(int32 Current) const
{
    if (Maps.IsEmpty())
        return INDEX_NONE;
    return Maps.IsValidIndex(Current) ? (Current + 1) % Maps.Num() : 0;
}

void FBattle::RegisterNeutralUnits()
{
    if (Cards.Num() != PlayerCardCount) return;
    Cards.Append(NeutralUnits);
    for (auto& Team : Reports) Team.SetNum(Cards.Num());
}

void FBattle::ClearNeutralUnits()
{
    if (Cards.Num() > PlayerCardCount)
    {
        Cards.SetNum(PlayerCardCount);
        for (auto& Side : Reports)
            Side.SetNum(PlayerCardCount);
    }
}

bool FBattle::ToggleCommand(int32 Side, int32 Index)
{
    if ((Side != 0 && Side != 1) || !Commands[Side].IsValidIndex(Index)) return false;
    const auto& Name = Commands[Side][Index];
    if (!ActiveCommands[Side].Remove(Name))
        ActiveCommands[Side].Add(Name);
    // Discard the cached half-step only for units whose rule chain changed.
    for (auto& U : Army)
        if (U.Side == Side && ProgramFor(Side, U.Card).Rules.ContainsByPredicate(
            [&](const FAIRule& R) { return R.CommandName == Name; }))
            U.AI.NextDecision = INDEX_NONE;
    return true;
}

void FBattle::Start(int32 Map, int32 Seed, bool UseHand, EReplayRules Rules)
{
    ClearNeutralUnits();
    ReplayRules = Rules;
    HandMode = UseHand;
    for (int32 Side : {0, 1})
    {
        ActiveCommands[Side].Reset();
        Commands[Side].Reset();
        for (int32 Card : Deck[Side])
            if (Cards.IsValidIndex(Card))
                ProgramFor(Side, Card).AppendCommands(Commands[Side]);
    }
    SpecialPool.Reset();
    HandZones.Reset();
    RuleEffects.Reset();
    ScaleTrials.Reset();
    for (auto& History : RecentLosses) History.Reset();
    if (HandMode && HandConfig.SpecialCount)
    {
        // A separate stream keeps the board, opening hands and both players' rolls independent.
        FRandomStream PoolRandom(Seed ^ 0x252deb97);
        for (int32 I = 0; I < HandConfig.Specials.Num(); ++I) SpecialPool.Add(I);
        for (int32 I = 0; I < HandConfig.SpecialCount; ++I)
            SpecialPool.Swap(I, BattleRandom::Range(PoolRandom, I, SpecialPool.Num() - 1));
        SpecialPool.SetNum(HandConfig.SpecialCount);
    }
    Random.Initialize(Seed);
    UnitRandom.Initialize(Seed ^ 0x165667b1);
    MeteorRandom.Initialize(Seed ^ 1056);
    Tick = -BattleTime::Countdown;
    Winner = -2;
    GMUsed = HandMode && (Loadouts[0].HasGMRanks() || Loadouts[1].HasGMRanks());
    Auto = false;
    RedAuto = true;
    Haste = Slow = RedHaste = BlueSlow = 0;
    NextSerial = 0;
    NextTowerToken = 1;
    Army.Reset();
    Tiles.Reset();
    for (int32 I = 0; I < 3; ++I)
    {
        RedUses[I] = Uses[I] = Skills[I]->GetIntegerField(TEXT("uses"));
        RedReady[I] = Ready[I] = 0;
    }
    Fireballs.Reset();
    Volleys.Reset();
    Meteors.Reset();
    SnowStart = SnowEnd = INDEX_NONE;
    Teleports.Reset();
    Blizzards.Reset();
    GhostDomains.Reset();
    FleetCues.Reset();
    GhostAbsorbs.Reset();
    HolyFields.Reset();
    Revivals.Reset();
    Fallen.Reset();
    PendingRevives.Reset();
    PendingSummons.Reset();
    PendingArmies.Reset();
    ArmyBanners.Reset();
    SoulTrails.Reset();
    FearBursts.Reset();
    Impacts.Reset();
    TowerCues.Reset();
    TowerSales.Reset();
    MortarFires.Reset();
    SpiritLinks.Reset();
    ReapedSouls.Reset();
    PoisonBursts.Reset();
    Deaths.Reset();
    TerminalAttacks.Reset();
    for (auto& Side : Reports)
        Side.Init(FReport(), Cards.Num());
    auto M = Maps[Map];
    MapId = M->GetIntegerField(TEXT("id"));
    Horizontal = M->GetBoolField(TEXT("horizontal"));
    Cols = M->GetIntegerField(TEXT("cols"));
    Rows = M->GetIntegerField(TEXT("rows"));
    Tiles.SetNum(Cols * Rows);
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const int32 R = I / Cols, C = I % Cols, Q = C - R / 2;
        FTile& T = Tiles[I];
        T.Square = RTS();
        T.Adjacent.Reset();
        T.Cube = RTS() ? FIntVector(C,R,0) : FIntVector(Q,R,-Q-R);
        T.Side = Horizontal ? int32(C >= Cols / 2) : int32(R < Rows / 2);
        for (int32 Y = FMath::Max(0, R - 1); Y <= FMath::Min(Rows - 1, R + 1); ++Y)
            for (int32 X = FMath::Max(0, C - 1); X <= FMath::Min(Cols - 1, C + 1); ++X)
            {
                int32 DX = X - Y / 2 - Q, DY = Y - R;
                if (RTS() ? (X != C || Y != R) : FMath::Max3(FMath::Abs(DX), FMath::Abs(DY), FMath::Abs(DX + DY)) == 1)
                    T.Adjacent.Add(Y * Cols + X);
            }
    }
    for (auto P : Records(M, TEXT("cells")))
    {
        auto& T = Tiles[P->GetIntegerField(TEXT("row")) * Cols + P->GetIntegerField(TEXT("col"))];
        T.Side = -1;
        T.Terrain = P->GetIntegerField(TEXT("terrainId"));
        T.Variant = P->GetIntegerField(TEXT("variant"));
    }
    for (auto& T : Tiles)
        T.InitialSide = T.Side;
    Castle[0] = M->GetIntegerField(TEXT("playerRow")) * Cols + M->GetIntegerField(TEXT("playerCol"));
    Castle[1] = M->GetIntegerField(TEXT("enemyRow")) * Cols + M->GetIntegerField(TEXT("enemyCol"));
    auto Base = Data->GetObjectField(TEXT("castle"));
    for (int32 S : {0, 1})
    {
        Gold[S] = HandMode ? HandConfig.InitialGold : 100;
        Kills[S] = 0;
        auto& T = Tiles[Castle[S]];
        T.Site = ESite::Castle;
        T.HP = T.MaxHP = Base->GetNumberField(TEXT("hp"));
        T.Income = Base->GetIntegerField(TEXT("goldPerSecond"));
        Hands[S] = {};
        if (HandMode)
        {
            using E = Equipment::EEffect;
            if (const int32 Rank = Loadouts[S].PassiveRank(E::Income))
                T.Income += HandConfig.CastleBonus + int32(HandConfig.EquipmentRules[int32(E::Income)].Bonus(0, Rank));
            Gold[S] += int32(Passive(S, E::Purse, 2));
            T.MaxHP *= 1 + Passive(S, E::Emblem) / 100;
            T.HP = T.MaxHP;
            auto& Charges = S ? RedUses : Uses;
            for (int32& N : Charges) N = 0;
            const E Active = Loadouts[S].Active();
            // Only the healing codex still has charges in live hand battles.
            int32& UsesLeft = Charges[Loadouts[S].Skill()];
            UsesLeft = Active == E::Heal ? int32(ActiveParam(S, Active, 2)) : INDEX_NONE;
            if (LegacyEquipment() && Active == E::Haste) UsesLeft = int32(ActiveParam(S, Active, 3));
            if (LegacyEquipment() && Active == E::Frost) UsesLeft = Skills[2]->GetIntegerField(TEXT("uses"));
            Hands[S].SpecialRandom.Initialize(Seed ^ (S ? 0x30ad241b : 0x50ae86db));
            Hands[S].Random.Initialize(Seed ^ (S ? 0x76f74a27 : 0x42d5ac19));
            for (int32 I = 0; I < HandConfig.Opening; ++I)
                DrawTroop(S);
            for (int32& Credits : Hands[S].TowerCredits) Credits = HandConfig.TowerQuota.Opening;
            for (int32 I = 0; I < HandConfig.MineQuota.Opening; ++I)
                Hands[S].AddMine(Tick);
            continue;
        }
        auto Ring = T.Adjacent;
        for (int32 I = Ring.Num() - 1; I > 0; --I)
            Ring.Swap(I, BattleRandom::Range(Random, 0, I));
        for (int32 N : Ring)
            Tiles[N].Marker = Roll(Weights);
        Tiles[Ring[0]].Marker = 0;
        Tiles[Ring[1]].Marker = 2;
    }
}

int32 FBattle::Distance(int32 A, int32 B) const
{
    const auto D = Tiles[A].Cube - Tiles[B].Cube;
    if (RTS()) return FMath::Max(FMath::Abs(D.X), FMath::Abs(D.Y)); // Square neighbourhood rings only.
    return FMath::Max3(FMath::Abs(D.X), FMath::Abs(D.Y), FMath::Abs(D.Z));
}

int32 FBattle::Area(int32 Side) const
{
    int32 N = 0;
    for (auto& T : Tiles)
        N += T.Side == Side;
    return N;
}

void FBattle::Expand(int32 Cell)
{
    const int32 S = Tiles[Cell].Side;
    int32 MinesBuilt = 0;
    for (auto& T : Tiles)
        if (T.Side == S)
            MinesBuilt += T.Marker == 0 ? 2 : int32(T.Site == ESite::Mine);
    for (int32 N : Tiles[Cell].Adjacent)
    {
        auto& T = Tiles[N];
        if (T.Side != S || T.Terrain || T.Ruin || T.Site != ESite::Empty || T.Marker >= 0)
            continue;
        T.Marker = MinesBuilt < 2 ? 0 : Roll(Weights);
        if (T.Marker == 0)
            MinesBuilt = 2;
    }
}

FString FBattle::Build(int32 Side, int32 Cell, int32 Tower)
{
    if (HandMode)
        return TEXT("请使用手牌");
    if (Tick < 0 || Winner != -2 || !Tiles.IsValidIndex(Cell))
        return TEXT("尚未开战");
    auto& T = Tiles[Cell];
    if (T.Side != Side || T.Marker < 0 || T.Site != ESite::Empty || (RTS() && !SiteClear(Cell)))
        return TEXT("请选择己方建造标识");
    const int32 M = T.Marker;
    if (M == 1 && (!Towers.IsValidIndex(Tower) || TowerStats[Tower].Portal() || Towers[Tower]->GetIntegerField(TEXT("level")) != 1))
        return TEXT("请选择塔种");
    int32 Cost = M == 1 ? Towers[Tower]->GetIntegerField(TEXT("price")) : Prices[M];
    if (Gold[Side] < Cost)
        return TEXT("金币不足");
    Gold[Side] -= Cost;
    T.Marker = -1;
    if (M < 2)
    {
        CreateSite(Side, Cell, M == 0 ? ESite::Mine : ESite::Tower, Tower, false);
        if (M == 1) T.TowerState.SpentGold = Cost;
    }
    else
    {
        const auto Odds = BuildOdds(Side, M);
        const int32 Rank = Roll(Odds.Weights) + 1;
        if (Rank == 5)
        {
            T.Ruin = true;
            return TEXT("神秘地块落空");
        }
        TArray<int32> Choices;
        for (int32 C : Deck[Side])
            if (Cards[C].Rank == Rank)
                Choices.Add(C);
        CreateSite(Side, Cell, ESite::Camp, Choices[BattleRandom::Range(Random, 0, Choices.Num() - 1)], false);
    }
    Expand(Cell);
    return {};
}

static void StartTowerSkills(FTile& T, const FTowerStats& Stats, int32 Tick, int32 CompletedTick)
{
    if (Stats.Portal())
    {
        // Keep the current cooldown across upgrades. A smaller configured cap may exhaust this round.
        auto& State = T.TowerState;
        State.ReadyAt[0] = FMath::Max(State.ReadyAt[0], CompletedTick);
        State.ReadyAt[1] = FMath::Max(0, CompletedTick);
        if (State.PortalUsed >= Stats.PortalCapacity())
        {
            State.PortalUsed = 0;
            State.ReadyAt[0] = Tick + Stats.Trait.Ticks(2);
        }
        return;
    }
    // The black hole and laser start charging when the final form is acquired.
    for (int32 Slot : {0, 1})
    {
        const auto& Skill = Stats.Skills[Slot];
        T.TowerState.ReadyAt[Slot] = FMath::Max(0, Skill.Id == 3071 ? Tick : CompletedTick) + Skill.Cooldown;
    }
    if (Stats.Skill(3023)) T.TowerState.LaserStart = FMath::Max(0, Tick);
}

void FBattle::CreateSite(int32 Side, int32 Cell, ESite Site, int32 Option, bool GM, int32 GuardSerial)
{
    auto& T = Tiles[Cell];
    T.Side = Side;
    UpdateFlags(Cell, Side);
    T.Marker = INDEX_NONE;
    T.Ruin = false;
    T.CampExpired = false;
    T.Site = Site;
    T.Level = 1;
    T.Timer = T.Cooldown = 0;
    T.PaidTick = INDEX_NONE;
    T.PaidGold = 0;
    T.Card = Site == ESite::Camp ? Option : INDEX_NONE;
    T.CampRule = T.CampStars = T.CampRefreshedUntil = INDEX_NONE;
    T.Tower = Site == ESite::Tower ? Option : 0;
    T.TowerFocus = {};
    T.TowerState = {};
    T.TowerState.GuardSerial = GuardSerial;
    if (Site == ESite::Tower && !T.Garrisoned()) T.TowerState.SaleToken = NextTowerToken++;
    T.Income = Site == ESite::Mine ? Mines[0]->GetIntegerField(TEXT("goldPerSecond")) + int32(Passive(Side, Equipment::EEffect::Pick)) : 0;
    T.HP = T.MaxHP = T.Garrisoned() ? HandConfig.GuardHP : Site == ESite::Camp ? Cards[Option].BuildingHP
                      : (Site == ESite::Mine ? Mines[0] : Towers[Option])->GetNumberField(TEXT("hp"));
    // A paused clock would freeze the normal build animation at zero opacity.
    T.BuiltTick = GM ? INDEX_NONE : Tick;
    if (GM && Site == ESite::Tower)
    {
        T.Level = Towers[Option]->GetIntegerField(TEXT("level"));
        T.BuiltTick = FMath::Max(0, Tick);
        T.TowerState.GMPlaced = true;
        StartTowerSkills(T, TowerStats[Option], Tick, T.BuiltTick);
    }
}

FString FBattle::GMBuild(int32 Side, int32 Cell, ESite Site, int32 Option)
{
    if (Winner != -2)
        return TEXT("对局已结束");
    if (Side != 0 && Side != 1)
        return TEXT("无效阵营");
    if (!Tiles.IsValidIndex(Cell))
        return TEXT("请点地图上的格子");
    const auto& T = Tiles[Cell];
    if (T.Terrain)
        return TEXT("中立地形不可建造");
    if (T.Site != ESite::Empty)
        return TEXT("该格已有建筑");
    if (RTS() && !SiteClear(Cell)) return TEXT("建筑范围内有士兵");
    if (Site == ESite::Tower && !Towers.IsValidIndex(Option))
        return TEXT("请选择防御塔");
    if (HandMode && Site == ESite::Mine && !MineRoom(Side)) return TEXT("金矿额度已满");
    if (Site == ESite::Camp && !IsPlayerCard(Option))
        return TEXT("未知兵种");
    if (Site != ESite::Mine && Site != ESite::Tower && Site != ESite::Camp)
        return TEXT("未知建筑");
    for (const auto& U : Army)
        if (U.HP > 0 && U.Side != Side && (U.Cell == Cell || U.Next == Cell))
            return TEXT("该格有敌军或敌军正在进入");
    // A rebuilt camp on a ruin cannot inherit the destroyed camp's quota.
    if (T.Ruin)
        for (auto& U : Army)
            if (U.Home == Cell)
                U.Home = INDEX_NONE;
    CreateSite(Side, Cell, Site, Option, true);
    GMUsed = true;
    return {};
}

FString FBattle::GMUpgradeCamp(int32 Cell)
{
    if (Winner != -2)
        return TEXT("对局已结束");
    if (!Tiles.IsValidIndex(Cell) || Tiles[Cell].Site != ESite::Camp || Tiles[Cell].HP <= 0)
        return TEXT("请选择地图上的兵营");
    auto& T = Tiles[Cell];
    if (T.TemporaryCamp()) return TEXT("临时兵营不可升级");
    if (T.Level >= 2)
        return TEXT("兵营已满级");
    T.Level = 2;
    GMUsed = true;
    return {};
}

FCampUpgrade FBattle::CampUpgrade(const FTile& T) const
{
    if (T.Site != ESite::Camp || T.TemporaryCamp() || T.Level != 1 || T.HP <= 0 || !Cards.IsValidIndex(T.Card))
        return {};
    const auto& Card = Cards[T.Card];
    // Only blue has saved card progress. Red and both direct-match decks use base cards.
    if (T.Side != 0 || !Card.Advanced)
        return {Card.CampUpgradePrice, TEXT("未突破")};
    if (!Deck[0].Contains(T.Card))
        return {Card.CampUpgradePrice, TEXT("未出战")};
    return {Card.CampUpgradePrice};
}

// Follow the same prerequisite edges as Upgrade. Table order only controls the list of roots.
bool FBattle::LoadTowerRoutes()
{
    TowerRoutes.Reset();
    TowerStats.Reset(Towers.Num());
    int32 Forms = 0;
    for (int32 I = 0; I < Towers.Num(); ++I)
    {
        const auto& Root = Towers[I];
        auto Reject = [&](const TCHAR* Reason)
        {
            UE_LOG(LogTemp, Error, TEXT("B/config/Landscape.json towers[%d] id=%d trait=%d: %s"),
                   I, Root->GetIntegerField(TEXT("id")), Root->GetIntegerField(TEXT("trait")), Reason);
            return false;
        };
        auto& Stats = TowerStats.AddDefaulted_GetRef();
        if (!Stats.Load(Root))
            return Reject(TEXT("Invalid or unsupported abilities. Check the tower/skill export and loaded client version."));
        const auto& Abilities = Root->GetArrayField(TEXT("abilities"));
        for (int32 Slot = 0; Slot < Abilities.Num(); ++Slot)
        {
            const auto& Row = Abilities[Slot]->AsObject();
            auto& Ability = Slot ? Stats.Skills[Slot - 1] : Stats.Trait;
            if (!ReadTipSpans(Row, Row->GetStringField(TEXT("detail")), Ability.Links, Ability.Spans))
                return Reject(TEXT("Invalid tower ability link or value range."));
        }
        if (!AI.ValidTowerTarget({Root->GetIntegerField(TEXT("seek"))}))
            return Reject(TEXT("Invalid tower target (seek)."));
        if (Root->GetIntegerField(TEXT("level")) != 1) continue;
        const int32 Kind = Root->GetIntegerField(TEXT("kind"));
        if (Kind < 1 || Kind > 255 || TowerRoot(Kind) >= 0 || Root->GetIntegerField(TEXT("prereq")) != 0 ||
            Root->GetIntegerField(TEXT("branch")) != 0)
            return Reject(TEXT("Invalid level 1 root. Check kind, prereq and branch."));
        auto Child = [&](int32 Parent, int32 Level, int32 Branch) -> int32
        {
            if (Parent < 0) return INDEX_NONE;
            const int32 At = NextTower(Parent, Branch);
            return At >= 0 && Towers[At]->GetIntegerField(TEXT("kind")) == Kind &&
                   Towers[At]->GetIntegerField(TEXT("level")) == Level ? At : INDEX_NONE;
        };
        FTowerRoute R;
        R.Kind = Kind;
        R.Base = I;
        R.Second = Child(R.Base, 2, 0);
        R.Third = Child(R.Second, 3, 0);
        for (int32 Branch = 1; Branch <= 9; ++Branch)
        {
            const int32 Index = Child(R.Third, 4, Branch);
            if (Index < 0) break;
            R.Branches.Add(Index);
        }
        if (R.Branches.Num() < 2)
            return Reject(TEXT("Incomplete upgrade route. Expected levels 2 and 3 followed by at least two branches."));
        Forms += 3 + R.Branches.Num();
        TowerRoutes.Add(MoveTemp(R));
    }
    if (Towers.Num() != Forms)
    {
        UE_LOG(LogTemp, Error, TEXT("B/config/Landscape.json: upgrade routes cover %d of %d tower rows. Check prereq and branch."),
               Forms, Towers.Num());
        return false;
    }
    if (!ValidTowers(FTowerLoadout{}))
    {
        UE_LOG(LogTemp, Error, TEXT("B/config/Landscape.json: default tower loadout does not match the available routes."));
        return false;
    }
    return true;
}

int32 FBattle::TowerRoot(int32 Kind) const
{
    for (const auto& Route : TowerRoutes)
        if (Route.Kind == Kind) return Route.Base;
    return INDEX_NONE;
}

bool FBattle::TowerAllowed(int32 Kind, ECastleRace Race) const
{
    const int32 Root = TowerRoot(Kind);
    if (!CastleTraits::Valid(Race) || !Towers.IsValidIndex(Root)) return false;
    const int32 Required = Towers[Root]->GetIntegerField(TEXT("race"));
    return Required == 0 || Required == int32(Race);
}

int32 FBattle::RemoveForeignTowers(FTowerLoadout& Set, ECastleRace Race) const
{
    int32 Removed = 0;
    for (int32& Kind : Set.Kinds)
        if (Kind && !TowerAllowed(Kind, Race))
        {
            Kind = 0;
            ++Removed;
        }
    return Removed;
}

bool FBattle::ValidTowers(const FTowerLoadout& Set, TOptional<ECastleRace> Race) const
{
    if (Race.IsSet() && !CastleTraits::Valid(*Race)) return false;
    for (int32 I = 0; I < HandRules::MaxTowerSlots; ++I)
    {
        const int32 Kind = Set.Kinds[I];
        if (Kind && (Set.Find(Kind) != I || (Race.IsSet() ? !TowerAllowed(Kind, *Race) : TowerRoot(Kind) < 0)))
            return false;
    }
    return true;
}

int32 FBattle::NextTower(int32 Tower, int32 Branch) const
{
    const int32 Id = Towers[Tower]->GetIntegerField(TEXT("id"));
    return Towers.IndexOfByPredicate(
        [=](const FRow& R)
        { return R->GetIntegerField(TEXT("prereq")) == Id && R->GetIntegerField(TEXT("branch")) == Branch; });
}

FString FBattle::Upgrade(int32 Side, int32 Cell, int32 Branch)
{
    if (!Tiles.IsValidIndex(Cell) || Tick < 0 || Winner != -2)
        return TEXT("当前不能升级");
    auto& T = Tiles[Cell];
    if ((Side != 0 && Side != 1) || Side != T.Side)
        return TEXT("请选择己方建筑");
    if (T.Ship()) return TEXT("幽灵船通过吸收灵魂升级");
    if (TowerBuilding(T))
        return TEXT("防御塔建造中");
    if (T.Site == ESite::Camp)
    {
        const auto Offer = CampUpgrade(T);
        if (Branch != 0 || Offer.Price <= 0)
            return TEXT("没有可用升级");
        if (Offer.LockedReason)
            return Offer.LockedReason;
        if (Gold[Side] < Offer.Price)
            return TEXT("金币不足");
        Gold[Side] -= Offer.Price;
        ++T.Level;
        return {};
    }
    FRow Row;
    int32 Next = -1;
    if (T.Site == ESite::Mine && T.Level == 1)
        Row = Mines[1];
    if (T.Site == ESite::Tower && !T.Garrisoned() && (Next = NextTower(T.Tower, Branch)) >= 0)
        Row = Towers[Next];
    if (!Row)
        return TEXT("没有可用升级");
    const int32 Price = Next < 0 ? MineUpgradePrice() : Row->GetIntegerField(TEXT("price"));
    if (Gold[Side] < Price)
        return TEXT("金币不足");
    Gold[Side] -= Price;
    if (Next >= 0)
    {
        T.Tower = Next;
        T.TowerState.SpentGold += Price;
        T.TowerState.SaleToken = NextTowerToken++;
        StartTowerSkills(T, TowerStats[Next], Tick, T.BuiltTick + TowerBuildDuration(T));
    }
    else
        T.Income = Row->GetIntegerField(TEXT("goldPerSecond")) + int32(Passive(Side, Equipment::EEffect::Pick));
    ++T.Level;
    // The sniper branch has less health than its prerequisite. A paid upgrade cannot kill the tower.
    const FFixed NewMax = Row->GetNumberField(TEXT("hp"));
    // Multiply first so rounding an intermediate ratio cannot change a full tower's HP.
    if (NewMax < T.MaxHP)
        T.HP = T.HP > 0 ? FMath::Max(FFixed::FromRaw(1), T.HP * NewMax / T.MaxHP) : 0;
    else
        T.HP += NewMax - T.MaxHP;
    T.MaxHP = NewMax;
    return {};
}

void FTile::ClearSite()
{
    // Leave ownership, terrain, troops and movement reservations on the cell.
    Site = ESite::Empty;
    Card = BuiltTick = CampRule = CampStars = CampRefreshedUntil = PaidTick = INDEX_NONE;
    HP = MaxHP = Timer = Cooldown = 0;
    Tower = Income = PaidGold = 0;
    Level = 1;
    TowerFocus = {};
    TowerState = {};
}

int32 FBattle::TowerRefund(int32 Side, int32 Cell) const
{
    if (Tick < 0 || Winner != -2 || (Side != 0 && Side != 1) || !Tiles.IsValidIndex(Cell))
        return INDEX_NONE;
    const auto& T = Tiles[Cell];
    if (T.Side != Side || T.Site != ESite::Tower || T.HP <= 0 || T.Garrisoned() || !T.TowerState.SaleToken)
        return INDEX_NONE;
    // Round down once, after summing all payments for this tower.
    return T.TowerState.SpentGold * 7 / 10;
}

FString FBattle::SellTower(int32 Side, int32 Cell, int32 SaleToken)
{
    const int32 Refund = TowerRefund(Side, Cell);
    if (Refund < 0 || Tiles[Cell].TowerState.SaleToken != SaleToken)
        return TEXT("防御塔已变化，请重新选择");
    auto& T = Tiles[Cell];
    // Only a regular construction lot gets its marker back. Hand credits refill on schedule.
    if (!HandMode && !T.TowerState.GMPlaced) T.Marker = 1;
    T.ClearSite();
    if (RTS()) T.Side = T.InitialSide;
    T.PaidTick = Tick;
    T.PaidGold = CreditGold(Side, Refund);
    if (T.PaidGold > 0)
        TowerSales.Add({Tick * BattleTime::Ms, Cell, Side, T.PaidGold});
    return {};
}

void FBattle::IndexArmy()
{
    for (auto& T : Tiles)
    {
        T.Occupants.Reset();
        for (int32& Count : T.Count) Count = 0;
    }
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        auto& U = Army[I];
        if (U.HP <= 0)
            continue;
        auto& T = Tiles[U.Cell];
        U.Slot = T.Count[U.Side]++;
        T.Occupants.Add(I);
        if (U.Next >= 0)
            ++Tiles[U.Next].Count[U.Side];
    }
}

void FBattle::Capture(int32 Cell, int32 Side)
{
    if (RTS()) return;
    auto& T = Tiles[Cell];
    if (Side == NeutralSide || T.Terrain || T.Site != ESite::Empty || T.Side == Side)
        return;
    for (int32 I : T.Occupants)
        if (Army[I].HP > 0 && Army[I].Side != NeutralSide && Army[I].Side != Side)
            return;
    T.Side = Side;
    UpdateFlags(Cell, Side);
    T.Marker = -1;
}

bool FBattle::CanSpawn(int32 Side, int32 Cell, int32 Card) const
{
    FIntPoint Foot;
    return Tiles[Cell].CanStand(Side, Cards[Card].Flying) && (!RTS() || FindFoot(Cell, Cards[Card], Foot));
}

int32 FBattle::RaiseCell(int32 Side, const FFallenUnit& F) const
{
    if (CanSpawn(Side, F.Cell, F.Card))
        return F.Cell;
    const auto* Near = Tiles[F.Cell].Adjacent.FindByPredicate([&](int32 N) { return CanSpawn(Side, N, F.Card); });
    return Near ? *Near : INDEX_NONE;
}

void FBattle::Place(int32 Side, int32 Cell, int32 Card, int32 Home, EUnitForm Form, int32 HandStars)
{
    if (Side == NeutralSide) RegisterNeutralUnits();
    const int32 I = Army.Add(FSoldier{Side, Card, Cell, Home, 0});
    Army[I].Form = Form;
    Army[I].VoidBody = Form == EUnitForm::Advanced && Cards[Card].VoidBody;
    Army[I].HandStars = HandStars;
    Army[I].HP = MaxHP(Army[I]);
    if (Cards[Card].Spec(Form).Bomber.DecayFraction > 0)
        Army[I].Bomber.DecayAt = FMath::Max(0, Tick) + BattleTime::Hz;
    if (Cards[Card].Id == 1001 &&
        FUnitGear::Grant(Army[I].Gear.Entry, Passive(Side, Equipment::EEffect::CourageSword),
                         Tick, FMath::Max(0, Tick) + 6 * BattleTime::Hz))
        Army[I].WardEffectAt = Tick;
    if (Cards[Card].Spec(Form).Oni.Enabled() &&
        FUnitGear::Grant(Army[I].Gear.Entry, Passive(Side, Equipment::EEffect::YomiArmor),
                         Tick, FMath::Max(0, Tick) + 8 * BattleTime::Hz))
        Army[I].WardEffectAt = Tick;
    SyncTerrain(Army[I]);
    Army[I].Serial = NextSerial++;
    if (Cards[Card].Judgment.Enabled())
        ScaleTrials.AddDefaulted_GetRef().Caster = Army[I].Serial;
    Army[I].AI.Born = FMath::Max(0, Tick);
    if (Cards[Card].Id == 2001 && Passive(Side, Equipment::EEffect::SoulFlute) > 0)
        Army[I].Gear.FluteUntil = Army[I].AI.Born + BattleTime::FromSeconds(Passive(Side, Equipment::EEffect::SoulFlute));
    if (RTS()) ResetFoot(Army[I]);
    auto& T = Tiles[Army[I].Cell];
    Army[I].Slot = T.Count[Side]++;
    T.Occupants.Add(I);
    Capture(Cell, Side);
}

FString FBattle::GMSpawn(int32 Side, int32 Cell, int32 Card, bool Advanced)
{
    if (Winner != -2)
        return TEXT("对局已结束");
    if (Side != 0 && Side != 1)
        return TEXT("无效阵营");
    if (Card < 0 || Card >= DeployCount())
        return TEXT("未知兵种");
    if (!IsPlayerCard(Card))
    {
        Side = NeutralSide;
        Advanced = true;
    }
    if (!Tiles.IsValidIndex(Cell))
        return TEXT("请点地图上的格子");
    IndexArmy();
    int32 Best = INDEX_NONE, Nearest = MAX_int32;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const int32 D = Distance(Cell, I);
        if (D < Nearest && Tiles[I].CanStand(Side, DeployUnit(Card).Flying))
        {
            Best = I;
            Nearest = D;
            if (!D)
                break;
        }
    }
    if (Best == INDEX_NONE)
        return TEXT("没有可放置的空格");
    Place(Side, Best, Card, INDEX_NONE, Advanced ? EUnitForm::Advanced : EUnitForm::Base);
    GMUsed = true;
    return {};
}

FString FBattle::GMSpawnDeck()
{
    if (Winner != -2)
        return TEXT("对局已结束");
    const auto& Roster = Deck[0];
    if (!ValidDeck(Roster))
        return TEXT("无效的出战卡组");

    // Reserve both waves before placing anyone. IndexArmy includes soldiers already moving into a cell.
    IndexArmy();
    TArray<int32> Cells[2], Reserved;
    Reserved.Init(0, Tiles.Num());
    for (int32 Side : {0, 1})
    {
        // Center the formation two cells in front of the castle on either map orientation.
        const int32 Front = Castle[Side] + (Side ? -2 : 2) * (Horizontal ? 1 : -Cols);
        const int32 Enemy = Castle[1 - Side];
        for (int32 Card : Roster)
        {
            int32 Best = INDEX_NONE, BestCost = MAX_int32;
            for (int32 I = 0; I < Tiles.Num(); ++I)
            {
                const auto& T = Tiles[I];
                if (T.Side != Side || T.Terrain || !T.CanStand(Side, Cards[Card].Flying, Reserved[I]))
                    continue;
                // Prefer free cells within two rings before stacking soldiers.
                const int32 Cost = Distance(Front, I) + 3 * (T.Count[Side] + Reserved[I]);
                if (Cost < BestCost || (Cost == BestCost && Distance(I, Enemy) < Distance(Best, Enemy)))
                {
                    Best = I;
                    BestCost = Cost;
                }
            }
            if (Best == INDEX_NONE)
                return Side ? TEXT("敌方空位不足，未出兵") : TEXT("我方空位不足，未出兵");
            Cells[Side].Add(Best);
            ++Reserved[Best];
        }
    }

    for (int32 I = 0; I < Roster.Num(); ++I)
    {
        const auto& Card = Cards[Roster[I]];
        for (int32 Side : {0, 1})
            Place(Side, Cells[Side][I], Roster[I], INDEX_NONE, Card.LobbyForm(), Card.Stars);
    }
    GMUsed = true;
    return {};
}

void FBattle::Spawn(int32 Home, bool Bonus)
{
    auto& T = Tiles[Home];
    const auto& C = Cards[T.Card].Spec(T.CampForm());
    const auto Recruit = [&](int32 Cell)
    {
        const int32 Side = IsPlayerCard(T.Card) ? T.Side : NeutralSide;
        const bool Walk = !RTS() && FCampMarch::ContactMs(C.Id) > 0;
        Place(Side, Walk ? Home : Cell, T.Card, Home, T.CampForm(), T.TemporaryCamp() ? T.CampStars : INDEX_NONE);
        auto& U = Army.Last();
        if (Side == NeutralSide)
            U.ExpiresAt = Tick + HandConfig.Specials[T.CampRule].Params[1] * BattleTime::Hz;
        if (T.TemporaryCamp() && Home <= MAX_int16)
            U.SpawnCamp = static_cast<int16>(Home);
        if (Walk)
        {
            U.LeavingCamp = true;
            U.Next = Cell;
            ++Tiles[Cell].Count[Side];
        }
    };
    if (T.TemporaryCamp())
    {
        // Anchor each wave to completion, including a wave exactly at expiry. Blocked waves are lost.
        const int32 Age = Tick - CampStart(T);
        if (T.HP <= 0 || Age < 0 || Tick > CampEnd(T, C) || (!Bonus && (Age <= 0 || Age % C.SpawnTicks()))) return;
        const int32 Cell = SpawnCell(Home);
        if (Cell >= 0) Recruit(Cell);
        return;
    }
    int32 Alive = 0;
    for (auto& U : Army)
        Alive += U.Home == Home && U.HP > 0;
    if (Alive >= Cards[T.Card].Cap)
    {
        T.Timer = 0;
        return;
    }
    T.Timer += BattleTime::FixedStep;
    if (T.Timer < C.Spawn)
        return;
    T.Timer = C.Spawn;
    // Keep the reserved soldier's camp slot free until its caster releases or is interrupted.
    for (const auto& F : Fallen)
        Alive += F.Home == Home && F.ReservedBy >= 0;
    if (Alive >= Cards[T.Card].Cap)
        return;
    const int32 Cell = SpawnCell(Home);
    if (Cell < 0) return;
    T.Timer = 0;
    Recruit(Cell);
    const int32 Replaced = Fallen.IndexOfByPredicate([&](const FFallenUnit& F)
        { return F.Home == Home && F.ReservedBy < 0 && F.Form == Army.Last().Form; });
    if (Replaced >= 0)
        Fallen.RemoveAt(Replaced, 1, EAllowShrinking::No);
}

int32 FBattle::SpawnCell(int32 Home) const
{
    const auto& T = Tiles[Home];
    // The camp owner determines direction. The recruit uses its own side's reservations.
    const int32 Side = IsPlayerCard(T.Card) ? T.Side : NeutralSide;
    // A walking recruit needs room at both ends, including allied units
    // passing through the camp and incoming reservations.
    if (!RTS() && FCampMarch::ContactMs(Cards[T.Card].Id) && T.Count[Side] >= 5)
        return INDEX_NONE;
    int32 Best = -1, Score = MAX_int32;
    for (int32 N : T.Adjacent)
    {
        auto& Dest = Tiles[N];
        if (!CanSpawn(Side, N, T.Card))
            continue;
        int32 Cost = Distance(N, Castle[1 - T.Side]) * 6 + Dest.Count[Side];
        if (Cost < Score)
        {
            Score = Cost;
            Best = N;
        }
    }
    return Best;
}

void FBattle::Impact(FImpact Event, const FSoldier* Attacker)
{
    // Damage is resolved now. Time the visible hit to the swing or the projectile's arrival.
    if (Attacker)
    {
        Event.Source = Attacker->Serial;
        Event.SourceCard = Attacker->Card;
        Event.SourceForm = Attacker->Form;
        Event.EnchantedBlade = Attacker->Oni.BladeActive(Tick);
    }
    if (Attacker && !Event.Smite && !Event.Blizzard && Event.MageHit != EMageHit::GhostExecution)
    {
        const auto& Card = Cards[Attacker->Card];
        const auto& Body = Card.Spec(Attacker->Form);
        Event.Blast = Body.Bomber.Enabled() && (!Attacker->OnTower() || Tiles[Attacker->Cell].HP <= 0);
        Event.Melee = AttackRange(*Attacker) <= 0 && !Event.Blast;
        // Keep the shot even if the attacker is removed before the next draw.
        if (Body.Id == 1003)
            Event.Projectile = Attacker->Form == EUnitForm::Advanced ? EAttackProjectile::IronArrow
                                                                    : EAttackProjectile::WoodArrow;
        else if (Body.Id == 1004)
            Event.Projectile = EAttackProjectile::HolyBolt;
        else if (Body.Id == 1007)
            Event.Projectile = EAttackProjectile::MageOrb;
        else if (Body.Id == 2006 && Event.MageHit == EMageHit::None)
            Event.Projectile = EAttackProjectile::SoulBolt;
        else if (Body.Ghost.SealSlot)
            Event.Projectile = EAttackProjectile::GhostFire;
        if (Body.Sonic(Attacker->Stars(Card)))
        {
            Event.Projectile = EAttackProjectile::Sonic;
            Event.DelayMs = Body.Gargoyle.ReleaseMs + Event.FlightMs();
        }
        else if (Event.Projectile != EAttackProjectile::None)
            Event.DelayMs = Body.ImpactMs + Event.FlightMs();
        else if (Attacker->OnTower() && !Event.Blast)
            Event.Projectile = EAttackProjectile::IronArrow;
        else if (Attacker->ChargeFinish && Attacker->SkillStartMs == Attacker->MotionMs(Tick) &&
                 Body.Cavalry.FinishImpactMs != INDEX_NONE)
            Event.DelayMs = Body.Cavalry.FinishImpactMs;
        else if (Event.Melee)
        {
            const auto* Motion = Card.Motion(Attacker->Side, Attacker->Form);
            Event.DelayMs = Motion ? Motion->ImpactMs : Body.ImpactMs;
        }
    }
    // Keep a critical's lane fixed after older hits expire. Buildings use their cell as the target.
    if (Event.Critical && Event.HasDamageNumber())
        for (const auto& Other : Impacts)
            if (Other.Critical && Other.HasDamageNumber() && Other.Target == Event.Target &&
                (Event.Target != INDEX_NONE || Other.To == Event.To))
                Event.Lane = (Other.Lane + 1) % 5;
    Impacts.Add(Event);
}

static FFallenUnit FallenSnapshot(const FSoldier& U, int32 Tick)
{
    const int32 Contact = U.DeathContactMs == INDEX_NONE ? Tick * BattleTime::Ms : U.DeathContactMs;
    return {U.Side, U.Card, U.Cell, U.Home, U.Form, INDEX_NONE, U.PossessedAt, U.HandStars,
            U.Serial, Contact, U.Slot, U.Gear.Direct, Tick};
}

void FBattle::RecordDeath(FSoldier& Unit, int32 ContactMs, bool Absorbed)
{
    BreakLink(Unit, ContactMs);
    // 3052 replaces any pending windup with a single immediate death blast. 1015 alone is interrupted.
    const auto& Card = Cards[Unit.Card];
    const auto& Spec = Card.Spec(Unit.Form);
    if (Spec.Bomber.DeathBlast)
    {
        // Decide here so a death-triggered chain is resolved in the same blast batch.
        const int32 Stars = Unit.Stars(Card);
        const auto Order = Spec.CastMode(FBomberRules::OnDeath, Stars) == ECastMode::AI
            ? FUnitBrain(*this, Unit).Decide(true) : FAIOrder{};
        if (Spec.AllowsCast(FBomberRules::OnDeath, Stars, Order))
        {
            Unit.Bomber.BlastAt = Tick;
            return;
        }
    }
    Unit.Bomber.BlastAt = INDEX_NONE;
    Unit.DeathContactMs = ContactMs;
    // Use the actual range at death, before a tamer can move or blink away this step.
    if (HasExecutions() && !Unit.Consumed && Race(Unit) == 2)
        GatherUndeadSouls(FallenSnapshot(Unit, Tick));
    if (Deaths.Num() >= FUnitDeath::Limit)
        Deaths.RemoveAt(0, 1, EAllowShrinking::No);
    Deaths.Add({ContactMs, Unit, INDEX_NONE, Tick, Absorbed});
}

int32 FBattle::FortuneTicks(int32 Side) const
{
    if (!HandMode || Tick < 0 || Side < 0 || Side >= CombatSides) return 0;
    // Either player can empower neutrals. Overlapping windows share one buff.
    const int32 End = Side == NeutralSide ? FMath::Max(Hands[0].FortuneEnd, Hands[1].FortuneEnd) : Hands[Side].FortuneEnd;
    return FMath::Max(0, End - Tick);
}

bool FBattle::RollSkill(int32 SourceSide, FFixed Chance)
{
    // Keep the usual draw even on guaranteed skills so unrelated rolls stay in sequence.
    return BattleRandom::Roll(Random, Chance) || FortuneTicks(SourceSide) > 0;
}

FStrikeResult FBattle::Strike(int32 Target, FFixed Power, FFixed DefenseScale, const FSoldier* Attacker, bool Critical,
                     int32 Source, bool Smite, const FMageSource* Spell, EMageHit Hit, EDamageKind Kind, int32 DelayMs,
                     int32 TowerSkill)
{
    const bool Tower = TowerSkill != INDEX_NONE; // Zero denotes a tower's basic attack.
    const bool Execute = Smite || Hit == EMageHit::GhostExecution;
    auto& U = Army[Target];
    if (U.HP <= 0 || U.Invincible(Tick))
        return {};
    const auto& Spirit = Cards[U.Card].Spec(U.Form).Ghost;
    if (Kind == EDamageKind::Physical && Spirit.ImmunePhysical)
        return {}; // Includes splash. Never spend ward, roll pierce or apply on-hit effects.
    if (Attacker)
        Power = EquipmentDamage(Power, Attacker->Side, Attacker->Card) * (1 + ShipBonus(*Attacker, U));
    else if (Spell)
    {
        Power = EquipmentDamage(Power, Spell->Side, Spell->Card);
        if (const auto* Caster = Soldier(Spell->Serial); Caster && Caster->Side == Spell->Side)
            Power *= 1 + ShipBonus(*Caster, U);
        if ((Hit == EMageHit::Fireball || Hit == EMageHit::Meteor) && Cards[Spell->Card].Id == 1007)
            Power *= 1 + Passive(Spell->Side, Equipment::EEffect::StarCompass) / 100;
    }
    if (Kind == EDamageKind::Siege)
    {
        // Siege is a distinct damage tag. Scale the hit before wards, without normal defense.
        Power *= FFixed::Percent(50);
        DefenseScale = 0;
    }
    if (Kind != EDamageKind::Physical && Kind != EDamageKind::Untyped && !Execute)
        Power *= Spirit.NonPhysical;
    // Only unit targets can proc 1031. Resolve it once, independently of the critical roll.
    const FFixed Chance = Attacker ? Cards[Attacker->Card].Spec(Attacker->Form).PierceChance : 0;
    const bool Pierce = Chance > 0 && RollSkill(Attacker->Side, Chance);
    const auto& Card = Cards[U.Card];
    const auto& Body = Card.Spec(U.Form);
    if (Kind == EDamageKind::Magic)
    {
        Power *= Body.Gargoyle.MagicTaken;
        if (Body.Gargoyle.Duration && DefenseScale > 0)
            DefenseScale = FFixed::Percent(80);
    }
    const FFixed Defense = Pierce ? 0 : DefenseScale * Armor(U);
    if (!Execute && !U.OnTower() && Body.Bomber.Enabled() && !U.Gear.FuseUsed && Hit == EMageHit::None &&
        ((Attacker && Attacker->Side != U.Side && AttackRange(*Attacker) > 0 && Attacker->BlizzardCell < 0) ||
         (!Attacker && !Spell && Source >= 0 && TowerSkill <= 0)) && Passive(U.Side, Equipment::EEffect::DryFuse) > 0)
    {
        U.Gear.FuseUsed = true;
        Power = FMath::Max(FFixed(0), Power - Passive(U.Side, Equipment::EEffect::DryFuse));
    }
    const FFixed Raw = Execute ? U.HP : U.Absorb(Power, Tick);
    // 1030 and 3038 reduce all physical hits after armor, including tower shots.
    FFixed AfterArmor = Raw - Defense;
    const auto TargetStats = Body.Multipliers(U.Stars(Card));
    if (Kind == EDamageKind::Physical)
        AfterArmor *= TargetStats.PhysicalTaken;
    // 3073 reduces all damage taken from cavalry (job 3) after armor; stacks multiplicatively with 1030.
    const int32 SourceCard = Attacker ? Attacker->Card : (Spell ? Spell->Card : INDEX_NONE);
    if (Cards.IsValidIndex(SourceCard) && Cards[SourceCard].JobId == 3)
        AfterArmor *= TargetStats.CavalryTaken;
    if (U.Guarding(Tick))
    {
        // Use the attacker's reach even at point blank. Area ticks and burn are not projectiles.
        const bool Shot = Hit == EMageHit::None && (Attacker ?
            Attacker->BlizzardCell == INDEX_NONE && AttackRange(*Attacker) > 0 : Source != INDEX_NONE);
        if (Shot || (Spell && (Hit == EMageHit::Fireball || Hit == EMageHit::Meteor)))
            AfterArmor *= Body.RaiseShield.RangedTakenMul;
    }
    // Roll 3057 separately for each damaging hit. Ordinary lethal damage also releases a soul.
    const bool Reap = Raw > 0 && Attacker && Cards[Attacker->Card].ReapSoul;
    const bool InstantDeath = Reap && RollSkill(Attacker->Side, Cards[Attacker->Card].ReapChance);
    const FFixed Amount = Execute || InstantDeath ? U.HP : Raw > 0 ? FMath::Min(U.HP, FMath::Max(FFixed(1), AfterArmor)) : 0;
    U.HP -= Amount;
    if (Amount > 0 && Attacker && Attacker->Side != U.Side &&
        Cards[Attacker->Card].Spec(Attacker->Form).Zombie.InfectTicks)
        ZombieHit(*Attacker, U);
    if (Attacker)
        Reports[Attacker->Side][Attacker->Card].Record(Tick, Amount);
    Reports[U.Side][U.Card].Taken += Amount;
    FImpact Event{Tick, Attacker ? Attacker->Cell : Source, U.Cell, Amount, Critical && Amount > 0, U.Serial};
    Event.InstantDeath = InstantDeath;
    Event.PierceShot = Pierce;
    Event.Blizzard = Attacker && Attacker->BlizzardCell != INDEX_NONE;
    Event.Smite = Smite;
    Event.MageHit = Hit;
    Event.Tower = Tower;
    if (Tower) Event.DelayMs = DelayMs;
    if (Spell)
    {
        Event.DelayMs = DelayMs;
        Event.Source = Spell->Serial;
        Event.SourceForm = Spell->Form;
        Reports[Spell->Side][Spell->Card].Record(Tick, Amount);
    }
    Impact(Event, Attacker);
    if (Amount > 0)
        U.RevealHealth(Tick);
    const int32 ContactMs = Impacts.Last().ContactMs();
    const bool Revived = U.HP <= 0 && TryImmortal(U, ContactMs);
    if (Amount > 0 && Attacker && Attacker->Side != U.Side && Cards[Attacker->Card].Knight.Enabled())
    {
        const FFixed Drain = Passive(Attacker->Side, Equipment::EEffect::BloodBlade);
        if (Drain > 0)
        {
            if (auto* Rider = Army.FindByPredicate([&](const FSoldier& T) { return T.Serial == Attacker->Serial; }))
                Heal(*Rider, Amount * Drain / 100, true, false);
            if (U.HP <= 0 && !Revived && U.Side != NeutralSide)
            {
                U.Gear.BladeCard = Attacker->Card;
                U.Gear.BladeForm = Attacker->Form;
            }
        }
    }
    if (U.HP <= 0 && !Revived)
    {
        if (U.Side != NeutralSide && (!Attacker || Attacker->Side != NeutralSide) &&
            !(Tower && Tiles.IsValidIndex(Source) && Tiles[Source].Side == U.Side))
            ++Kills[1 - U.Side];
        if (Reap)
            ReapedSouls.Add({ContactMs, U.Serial, U.Cell, U.Side, U.Slot, InstantDeath});
        if ((Smite && TowerSkill == 3013) || Hit == EMageHit::GhostExecution)
            Impacts.Last().InstantDeath = true;
        RecordDeath(U, ContactMs);
    }
    // Two independent hits may share the same animation contact. Only the hit
    // which triggered revival suppresses its own secondary effects.
    return {Amount, LegacyReplay() ? U.RevivedMs == ContactMs : Revived};
}

static int32 TerrainTicks(const FRow& Rule, const TCHAR* Field)
{
    return FMath::Max(0, BattleTime::FromSeconds(Rule->GetNumberField(Field)));
}

FBattle::FBuffIcons FBattle::BuffIcons(const FSoldier& U, int32 AtMs) const
{
    FBuffIcons Icons;
    if (U.HP <= 0)
        return Icons;
    auto Add = [&](int32 Id)
    {
        if (const auto* Buff = Buffs.Find(Id); Buff && !Buff->Sprite.IsEmpty())
            Icons.AddUnique(Buff);
    };
    if (U.Frost.OnIce() || U.Frost.Chilled(Tick))
        Add(108); // Ice slow is separate from the freeze in the terrain rule.
    if (U.Frost.Frozen(Tick))
        Add(Terrain[104]->GetIntegerField(TEXT("buffId")));
    if (!U.SpellBurns.IsEmpty())
        Add(101);
    if (U.Mage.Marks(Tick))
        Add(113);
    const auto Marks = U.VisibleMarks(Tick, AtMs);
    if (Marks.Cursed)
        Add(110);
    if (Marks.Stacks)
        Add(111);
    if (U.Oni.Stacks(Tick))
        Add(112);
    if (U.Oni.BladeActive(Tick))
        Add(114);
    if (U.Angel.Sword(Tick))
        Add(115);
    if (U.Shielded(Tick))
        Add(116);
    if (U.Guarding(Tick))
        Add(109);
    if (U.Burn.Active(Tick))
        Add(Terrain[103]->GetIntegerField(TEXT("buffId")));
    if (U.Poison.Active(Tick))
        Add(Terrain[101]->GetIntegerField(TEXT("buffId")));
    if (U.SpellPoison.Active(Tick))
        Add(104);
    if (U.Infection.Active(Tick))
        Add(105);
    if (U.TowerDebuffs.Aged(Tick))
        Add(106);
    if (U.Diseased(Tick))
        Add(107);
    if (U.Sealed(Tick))
        Add(118);
    if (const auto* Fear = Buffs.Find(120); Fear && !Fear->Sprite.IsEmpty() &&
        (U.Fear.Active(Tick) || TowerAuras(U).BellFear.FromAura()))
        Icons.AddUnique(Fear);
    if (FortuneTicks(U.Side) > 0)
        Add(121);
    return Icons;
}

void FBattle::SyncTerrain(FSoldier& U, bool Entered)
{
    if (U.OnTower()) return; // Ground effects must not build up on the platform.
    if (!MortarFires.IsEmpty()) TouchMortarFire(U, Entered);
    const int32 Ground = Tiles[U.Cell].Terrain;
    const bool Affected = Ground && (U.Petrified(Tick) || !Cards[U.Card].Spec(U.Form).Flying ||
                                     Terrain[Ground]->GetBoolField(TEXT("flyingAffected")));
    const int32 Now = FMath::Max(0, Tick);
    auto SyncDot = [&](FTerrainDot& Dot, int32 Id)
    {
        if (Affected && Ground == Id)
        {
            if (!Dot.Active(Now))
                Dot.NextHit = Now + FMath::Max(1, TerrainTicks(Terrain[Id], TEXT("interval")));
            Dot.Until = MAX_int32;
        }
        else if (Dot.Occupying())
            Dot.Until = Now + TerrainTicks(Terrain[Id], TEXT("linger"));
    };
    SyncDot(U.Burn, 103);
    SyncDot(U.Poison, 101);
    auto& Ice = U.Frost;
    const bool OnIce = Affected && Ground == 104;
    if (Ice.OnIce() == OnIce)
        return; // Adjacent ice cells share a single stay.
    if (OnIce)
    {
        Ice.Entered = Now; // GM placement during the countdown.
        Ice.Left = INDEX_NONE;
        // A unit displaced back onto ice while frozen starts its next stay on thaw.
        Ice.NextFreeze = Ice.Frozen(Now) ? Ice.Until + TerrainTicks(Terrain[Ground], TEXT("refreezeDelay"))
                                         : Now + TerrainTicks(Terrain[Ground], TEXT("freezeDelay"));
    }
    else
    {
        Ice.Left = Now;
        Ice.Entered = Ice.NextFreeze = INDEX_NONE;
    }
}

void FBattle::TickTerrainDamage(FSoldier& U)
{
    auto Apply = [&](FTerrainDot& Dot, int32 Id)
    {
        if (U.HP <= 0 || !Dot.Active(Tick) || Tick < Dot.NextHit)
            return;
        const auto& Rule = Terrain[Id];
        Dot.NextHit += FMath::Max(1, TerrainTicks(Rule, TEXT("interval")));
        const FFixed MaxHP = this->MaxHP(U);
        const FFixed Damage = FFixed(Rule->GetNumberField(TEXT("damage"))) + MaxHP * FFixed(Rule->GetNumberField(TEXT("maxHpPercent"))) / 100;
        if (U.Invincible(Tick))
            return;
        const FFixed Taken = FMath::Min(U.HP, U.Absorb(Damage, Tick));
        if (Taken <= 0)
            return;
        U.HP -= Taken;
        U.RevealHealth(Tick);
        Reports[U.Side][U.Card].Taken += Taken;
        FImpact Event{Tick, INDEX_NONE, U.Cell, Taken, false, U.Serial};
        Event.Terrain = Id;
        Impact(Event, nullptr);
        if (U.HP <= 0 && !TryImmortal(U, Tick * BattleTime::Ms))
            RecordDeath(U, Tick * BattleTime::Ms);
    };
    Apply(U.Burn, 103);
    if (U.HP > 0 && U.SpellPoison.Active(Tick))
        TickSpellPoison(U);
    else
        Apply(U.Poison, 101);
}

bool FBattle::MovementLocked(const FSoldier& U) const
{
    if ((U.CastingUntil > 0 && U.CastingUntil > Tick) || U.Petrified(Tick) || U.Frost.Disabled(Tick) ||
        U.BlizzardCell != INDEX_NONE || U.Bomber.BlastAt != INDEX_NONE)
        return true;
    const auto& Card = Cards[U.Card];
    if ((U.Fireball.Cell != INDEX_NONE && Tick < U.Fireball.Start + Card.Spec(U.Form).Fireball.CastTicks) ||
        (U.Mage.Slot && Tick < U.Mage.Start + Card.Spec(U.Form).Fireball.CastTicks))
        return true;
    if (U.Angel.Slot && Tick < U.Angel.Start + Card.Spec(U.Form).Angel.CastTicks)
        return true;
    if (U.Monk.Slot && Tick < U.Monk.Start + Card.Spec(U.Form).Monk.CastTicks)
        return true;
    return U.Recovery > 0;
}

FFixed FBattle::MoveRate(const FSoldier& U) const
{
    if (U.OnTower() || U.HoldEdge || U.TowerDebuffs.Rooted(Tick) || MovementLocked(U))
        return 0;
    FFixed Rate = U.TowerDebuffs.Slow(Tick) * (1 - TowerAuras(U).Gravity);
    if (U.TowerDebuffs.Frog(Tick)) Rate *= U.TowerDebuffs.FrogMove;
    if (Tick >= 0 && Tick < HasteEnd(U.Side))
        Rate *= HandMode ? 1 + ActiveParam(U.Side, Equipment::EEffect::Haste, 0) / 100 : HornMove;
    if (Tick >= 0 && Tick < SlowEnd(U.Side))
        Rate *= HandMode ? 1 - ActiveParam(1 - U.Side, Equipment::EEffect::Frost, 1) / 100 : FrostMove;
    const auto& Card = Cards[U.Card];
    const int32 Stars = U.Stars(Card);
    const auto& Spec = Card.Spec(U.Form);
    if (U.Gear.FluteUntil > 0 && Tick < U.Gear.FluteUntil)
        Rate *= 1 + Passive(U.Side, Equipment::EEffect::SoulFlute, 1) / 100;
    if (U.Gear.WaxUntil > 0 && Tick < U.Gear.WaxUntil)
        Rate *= 1 - U.Gear.WaxSlow;
    if (U.Frost.Chilled(Tick))
        Rate *= U.Frost.ChillMove;
    if (U.Guarding(Tick))
        Rate *= Spec.RaiseShield.MoveMul;
    Rate *= EquipmentMove(U.Side, Race(U), Spec.Speed);
    Rate *= Spec.MoveScale(Stars, U.Bomber.RunTicks, U.ChargeTicks) * (1 + U.Oni.Stacks(Tick) * Spec.Oni.Move) *
            (1 - GhostDomainDebuff(U).SlowFraction);
    const int32 Ground = Tiles[U.Cell].Terrain;
    if (Ground && (U.Petrified(Tick) || !Cards[U.Card].Spec(U.Form).Flying || Terrain[Ground]->GetBoolField(TEXT("flyingAffected"))) &&
        FFixed(Terrain[Ground]->GetNumberField(TEXT("slowFactor"))) < 1)
        Rate *= Terrain[Ground]->GetNumberField(TEXT("slowFactor"));
    else if (U.Poison.Active(Tick))
        Rate *= Terrain[101]->GetNumberField(TEXT("slowFactor"));
    return Rate;
}

void FBattle::Fight(FSoldier& U)
{
    if (U.HP <= 0 || Cards[U.Card].Judgment.Enabled() || (U.OnTower() && Tiles[U.Cell].HP <= 0))
        return;
    const auto& C = Cards[U.Card].Spec(U.Form);
    if (!U.Knight.Pacts.IsEmpty())
        U.Knight.Pacts.RemoveAll([&](const FDeathKnightCast::FStack& S) { return Tick >= S.Until; });
    if (U.GuardUntil && Tick >= U.GuardUntil)
        U.GuardUntil = U.SkillSlot = 0;
    SyncTerrain(U, false);
    auto& Ice = U.Frost;
    if (Ice.OnIce() && Tick >= Ice.NextFreeze && !Ice.Frozen(Tick))
    {
        const auto& Rule = Terrain[Tiles[U.Cell].Terrain];
        Ice.FrozenAt = Tick;
        Ice.Until = Tick + FMath::Max(1, TerrainTicks(Rule, TEXT("freezeDuration")));
        Ice.NextFreeze = Ice.Until + TerrainTicks(Rule, TEXT("refreezeDelay"));
    }
    if (U.Bomber.DecayAt != INDEX_NONE && Tick >= U.Bomber.DecayAt)
        TickBomberDecay(U);
    TickTerrainDamage(U);
    if (!U.SpellBurns.IsEmpty() && U.HP > 0)
        TickSpellBurns(U);
    if (U.HP > 0 && (U.Infection.Start >= 0 || C.Zombie.RegenSlot))
        TickZombieEffects(U);
    if (U.HP > 0 && C.GhostTamer.Enabled())
        TickGhostTamer(U);
    if (U.HP <= 0)
        return;
    U.Cooldown = FMath::Max(FFixed(0), U.Cooldown - BattleTime::FixedStep * AttackRate(U));
    // Include the final one-second pulse before resuming flight. Healing uses world time even on ice.
    if (U.StoneStart >= 0 && Tick <= U.StoneUntil && Tick > U.StoneStart &&
        (Tick - U.StoneStart) % BattleTime::Hz == 0)
        Heal(U, MaxHP(U) * C.Gargoyle.HealPercent / 100);
    if (Ice.Disabled(Tick))
    {
        ++Ice.PausedTicks;
        U.InterruptCharge();
        return; // Keep the route reservation, facing and action pose. Cooldowns still run.
    }
    if (U.Petrified(Tick))
        return;
    U.AttackAge += BattleTime::Seconds;
    if (U.Recovery > 0)
        --U.Recovery;
    // While the blade is recovering no new order can execute. Do not acquire the assassin's
    // persistent attack lock before the landing tile can be evaluated for awakening or split.
    if (U.FleetRelease >= 0 && Tick >= U.FleetRelease) ReleaseFleet(U);
    if (U.Bomber.BlastAt != INDEX_NONE || ((C.Oni.Enabled() || C.GhostTamer.Enabled() || C.Fleet) && U.Recovery > 0))
        return;
    if (U.Angel.Slot)
    {
        if (Tick < U.Angel.Start + C.Angel.CastTicks)
            return;
        U.Angel.Slot = U.SkillSlot = 0;
    }
    if (U.CastingUntil > Tick)
        return;
    if (U.CastingUntil)
    {
        U.CastingUntil = 0;
        U.SkillSlot = 0;
    }
    // Running an already committed cast is not a second AI success.
    if (U.BlizzardCell >= 0 || (U.Mage.Slot && Tick < U.Mage.Start + C.Fireball.CastTicks) ||
        (U.Fireball.Cell >= 0 && Tick < U.Fireball.Start + C.Fireball.CastTicks) ||
        (U.Monk.Slot && Tick < U.Monk.Start + C.Monk.CastTicks))
        return;
    if (U.LeavingCamp)
    {
        // Do not issue a second route or cast while the first edge is reserved.
        if (Tick - U.AI.Born > FCampMarch::ReadyTicks(C.Id))
            AdvanceLeg(U, FAIOrder{});
        return;
    }
    U.AimCell = INDEX_NONE;
    if (!U.TowerDebuffs.Frog(Tick) && U.Side != NeutralSide && HandMode && !HandZones.IsEmpty() && AttackDecoy(U)) return;
    FUnitBrain(*this, U).Run();
}

EAIOutcome FBattle::Execute(FSoldier& U, const FAIOrder& Order, bool NewDecision)
{
    using E = EAIOutcome;
    using I = EAIIntent;
    const auto& C = Cards[U.Card].Spec(U.Form);
    auto& Here = Tiles[U.Cell];
    const int32 Stars = U.Stars(Cards[U.Card]);
    const bool Frog = U.TowerDebuffs.Frog(Tick);
    // Skill helpers return false when no effect starts. A consumed contract still counts for the AI.
    const bool HadContract = !LegacyContract() && U.Gear.Contract(Tick);
    if (Frog && (Order.Kind == I::Cast || (Order.Kind == I::Attack && Order.Step < 0)))
    {
        U.InterruptCharge();
        return E::Invalid;
    }
    if (C.Oni.Enabled() && Order.Kind == I::Cast && TryOniCast(U, Order))
        return E::Cast;
    if (C.GhostTamer.Enabled() && Order.Kind == I::Cast && TryGhostTamerCast(U, Order))
        return E::Cast;
    if (!Frog && C.Fleet && NewDecision && !Order.Focused && TryCaptainCast(U, Order))
        return E::Cast;
    // Automatic skills may also fire while processing a move order.
    if (!Frog && C.Vampire.Slot && NewDecision && !Order.Focused && C.AllowsCast(C.Vampire.Slot, Stars, Order) && TrySwarm(U))
        return E::Cast;
    if (!Frog && C.Knight.Enabled() && NewDecision && !Order.Focused && TryKnightCast(U, Order))
        return E::Cast;
    if (!Frog && C.Necromancer.Enabled() && NewDecision && !Order.Focused && TryNecromancerCast(U, Order))
        return E::Cast;
    if (C.Gargoyle.Duration && Order.Kind == I::Cast && Order.Slot == 5 && U.StoneReady <= Tick &&
        !U.Sealed(Tick) && CanLand(U))
    {
        if (BlockedByContract(U, 5, C.Gargoyle.Cooldown, U.StoneReady)) return HadContract ? E::Cast : E::Invalid;
        if (U.Next >= 0)
            --Tiles[U.Next].Count[U.Side];
        U.Next = U.AimCell = INDEX_NONE;
        U.HoldEdge = false;
        U.Progress = 0;
        U.AttackAge = 10;
        U.SkillSlot = U.Recovery = 0;
        U.StoneStart = Tick;
        U.StoneUntil = Tick + C.Gargoyle.Duration;
        U.StoneReady = StartCooldown(U, 5, C.Gargoyle.Cooldown);
        U.RevealHealth(Tick);
        SyncTerrain(U);
        return E::Cast;
    }
    if (C.Ghost.SealSlot && Order.Kind == I::Cast && TrySeal(U, Order))
        return E::Cast;
    if (!Frog && ((C.Fireball.Enabled() && TryMageCast(U, Order)) || (C.Id == 1004 && TryMonkCast(U, Order)) ||
                  (C.Angel.Enabled() && TryAngelCast(U, Order))))
        return E::Cast;
    if (!Frog && C.Bomber.Enabled() && !U.Sealed(Tick) && U.Next < 0 && StartBlast(U, Order))
        return E::Cast;
    // A charge starts on a movement tick. It never replaces that tick's travel.
    if (Order.Kind == I::Cast)
    {
        if (HadContract && !U.Gear.Contract(Tick)) return E::Cast;
        if (C.RaiseShield.Enabled())
        {
            if (!C.AllowsCast(FRaiseShieldRules::Slot, Stars, Order) || !U.CanRaiseShield(Tick) || Tick < U.GuardReady)
                return E::Invalid;
            if (BlockedByContract(U, FRaiseShieldRules::Slot, C.RaiseShield.Cooldown, U.GuardReady))
                return HadContract ? E::Cast : E::Invalid;
            U.GuardUntil = Tick + C.RaiseShield.Duration;
            if (FUnitGear::Grant(U.Gear.Guard, Passive(U.Side, Equipment::EEffect::HollowShield), Tick, U.GuardUntil))
                U.WardEffectAt = Tick;
            U.GuardReady = StartCooldown(U, FRaiseShieldRules::Slot, C.RaiseShield.Cooldown);
            U.PlaySkill(FRaiseShieldRules::Slot, Tick);
            if (U.Next < 0)
                return E::Cast;
            // Already on an edge: keep the reservation and take this step at the reduced rate.
        }
        else if (!(C.ChargeMs && (U.Next >= 0 || (RTS() && U.PathGoal >= 0)) && C.AllowsCast(C.Cavalry.Slot, Stars, Order)))
            return E::Invalid;
    }

    if (Order.Kind == I::Attack && Order.Step < 0 && (!C.Bomber.Enabled() || U.OnTower()))
    {
        const int32 Enemy = Order.Target.Kind == EAITarget::Unit ? Order.Target.Index : INDEX_NONE;
        const bool Reaper = Cards[U.Card].ReapSoul;
        if (Enemy >= 0 && RankProtected(U, Army[Enemy])) return E::Invalid;
        if (Reaper && Enemy < 0)
            return E::Invalid;
        const int32 Site = Order.Target.Cell;
        U.AimCell = Site;
        U.HoldEdge = U.Next >= 0;
        if (Order.Wait || U.Cooldown > 0)
        {
            U.InterruptCharge();
            return E::None;
        }
        U.Cooldown = C.Interval;
        const auto Bonuses = Auras(U);
        const auto Fear = Bonuses.FearOn(U, Tick);
        if (Fear.Active(Tick) && RollSkill(Fear.SourceSide, Fear.Chance))
        {
            // Spend this swing once. Do not roll again on every decision tick.
            U.Fear.MissedAt = Tick;
            U.InterruptCharge();
            return E::None;
        }
        U.AttackAge = 0;
        const FSoldier* Target = Enemy >= 0 ? &Army[Enemy] : nullptr;
        const bool Fortified = Target && Cards[Target->Card].Spec(Target->Form).Fortified;
        const bool Charged = C.Charged(U.ChargeTicks);
        U.Recovery = C.RecoveryTicks(U.Form, Charged && !Fortified);
        U.InterruptCharge(); // A normal hit also breaks a partial run.
        if (Charged)
        {
            if (!Fortified)
                U.PlaySkill(5, Tick, true);
            U.ChargeTicks = INDEX_NONE;
        }
        // Four-star sonic strikes replace the normal gargoyle attack. The advanced form shares attack art.
        if (C.Sonic(Stars))
            U.PlaySkill(4, Tick);
        const bool Crit = BattleRandom::Roll(Random, CritChance(U));
        const FFixed Attack = EffectiveAttack(U, Bonuses, Charged && !Fortified, Target);
        FFixed Hit = Attack * (Crit ? FFixed::Percent(150) : 1);
        if (LegacyCourageBow() && Enemy >= 0 && C.Id == 1003 && Passive(U.Side, Equipment::EEffect::CourageBow) > 0 &&
            Tiles[Site].Occupants.ContainsByPredicate([&](int32 I)
                { return Army[I].Side == U.Side && Army[I].HP > 0 && Army[I].Serial != U.Serial; }))
            Hit *= 1 + Passive(U.Side, Equipment::EEffect::CourageBow) / 100;
        const bool Sword = U.Angel.Sword(Tick);
        const EDamageKind Kind = AttackKind(U);
        auto BasicHit = [&](int32 Index, FFixed Power)
        {
            return Strike(Index, Power, Kind == EDamageKind::Magic ? FFixed::Percent(80) : 1, &U, Crit,
                          INDEX_NONE, false, nullptr, EMageHit::None, Kind);
        };
        const int32 BeforeHits = Impacts.Num();
        const FFixed Drain = Enemy >= 0 && U.HP < MaxHP(U) ? C.Vampire.Drain + Bonuses.Blood : 0;
        auto DrainHit = [&](int32 Index, FFixed Amount)
        {
            const int32 Race = this->Race(Army[Index]);
            if (Drain > 0 && Race != 2 && Race != 4)
                Heal(U, Amount * Drain, false);
        };
        const bool Cleave = Enemy >= 0 && U.Oni.BladeActive(Tick) && Stars >= FOniRules::Cleave && (RTS() || Site == U.Cell) &&
            RollSkill(U.Side, C.Oni.Chance + U.Oni.Stacks(Tick) * C.Oni.Bonus);
        U.Oni.EnchantedSwing = U.Oni.BladeActive(Tick);
        U.Oni.Cleaved = Cleave;
        if (Enemy >= 0 && (Reaper || Sword || Cleave))
        {
            // One critical roll per swing. Lifesteal uses HP actually lost after wards and overkill.
            FFixed Dealt = 0;
            auto HitGroup = InTarget(Site);
            if (RTS()) HitGroup.AddUnique(Enemy);
            for (int32 I : HitGroup)
            {
                auto& T = Army[I];
                if (T.Side == U.Side || T.HP <= 0 || RankProtected(U, T))
                    continue;
                const FStrikeResult Result = BasicHit(I, Hit * (Sword && Race(T) == 2 ? C.Angel.UndeadMul : 1));
                if (Cleave)
                    OniHit(U, I, Result, Attack);
                Dealt += Result.Amount;
                DrainHit(I, Result.Amount);
            }
            if (Sword)
                Heal(U, Dealt * C.Angel.Lifesteal, true, false);
        }
        else if (Enemy >= 0)
        {
            const FStrikeResult Result = BasicHit(Enemy, Hit);
            DrainHit(Enemy, Result.Amount);
            if (C.Oni.Enabled())
                OniHit(U, Enemy, Result, Attack);
        }
        else
        {
            Hit = EquipmentDamage(Hit, U.Side, U.Card);
            const FFixed Amount = DamageBuilding(Tiles[Site], FMath::Max(FFixed(1), Hit), Kind);
            if (U.Side == NeutralSide && Amount > 0 && Tiles[Site].HP <= 0)
                Tiles[Site].DestroyedByNeutral = true;
            Impact({Tick, U.Cell, Site, Amount, Crit}, &U);
            Reports[U.Side][U.Card].Record(Tick, Amount);
            if (Sword)
                Heal(U, Amount * C.Angel.Lifesteal, true, false);
            if (C.Knight.Enabled())
                Heal(U, Amount * Passive(U.Side, Equipment::EEffect::BloodBlade) / 100, true, false);
        }
        if (Enemy >= 0 && C.Id == 1002 && Passive(U.Side, Equipment::EEffect::CourageSpear) > 0 && ++U.Gear.SpearHits == 3)
        {
            U.Gear.SpearHits = 0;
            const FFixed Power = Attack * Passive(U.Side, Equipment::EEffect::CourageSpear) / 100;
            const FMageSource Owner{U.Serial, U.Side, U.Card, U.Cell, U.Form};
            // An immune primary may leave no impact. Keep the splash on the same contact frame either way.
            const int32 DelayMs = Impacts.Num() > BeforeHits ? Impacts[BeforeHits].DelayMs : C.ImpactMs;
            for (int32 I : InTarget(U.Cell))
                if (I != Enemy && Army[I].Side != U.Side && Army[I].HP > 0 && !RankProtected(U, Army[I]))
                    Strike(I, Power, 1, nullptr, false, U.Cell, false, &Owner, EMageHit::None, EDamageKind::Physical, DelayMs);
            if (Impacts.Num() > BeforeHits)
                Impacts[BeforeHits].SpearSweep = true;
        }
        if (C.Ghost.DrainSlot && Stars >= C.Ghost.DrainSlot && U.SealReady > Tick &&
            !U.CooldownWait(C.Ghost.SealSlot, U.SealReady - Tick) &&
            Impacts.Num() > BeforeHits && Impacts.Last().Amount > 0)
        {
            U.SealReady = FMath::Max(Tick, U.SealReady - C.Ghost.Drain);
            Impacts.Last().SoulDrain = true;
        }
        return E::Attacked;
    }
    if (RTS())
    {
        if ((Order.Kind == I::Attack && Order.Step >= 0) || Order.Kind == I::Move)
            return WalkTo(U, Order, Order.Target.Cell);
        if (Order.Kind == I::Cast && C.ChargeMs && U.PathGoal >= 0)
            return WalkTo(U, Order, U.PathGoal);
        U.InterruptCharge();
        return E::None;
    }
    if (U.Next >= 0)
        return AdvanceLeg(U, Order);
    if (U.OnTower() || U.TowerDebuffs.Rooted(Tick) || MovementLocked(U) || C.Speed <= 0)
    {
        U.InterruptCharge();
        return E::None;
    }
    int32 Step = Order.Step;
    if (Order.Kind == I::Move)
    {
        const int32 Dest = Order.Target.Cell;
        const int32 Range = Tiles[Dest].Site == ESite::Empty ? 0 : 1;
        if (Here.Site == ESite::Empty && Distance(U.Cell, Dest) <= Range)
        {
            U.InterruptCharge();
            return E::Arrived;
        }
        if (Step < 0)
            Step = Route(U, Dest, Range, true);
    }
    if (Step >= 0)
    {
        U.Next = Step;
        ++Tiles[Step].Count[U.Side];
        if (C.Bomber.Enabled())
            ++U.Bomber.RunTicks;
        return E::None;
    }
    // An edge can end on a decision step with no order beyond it. Waiting for
    // the next scan neither adds travel nor interrupts the accumulated run.
    if (NewDecision || Order.Kind != I::Default)
        U.InterruptCharge();
    return Order.Kind == I::Move ? E::Invalid : E::None;
}

EAIOutcome FBattle::AdvanceLeg(FSoldier& U, const FAIOrder& Order)
{
    using E = EAIOutcome;
    using I = EAIIntent;
    const auto& C = Cards[U.Card].Spec(U.Form);
    const int32 Stars = U.Stars(Cards[U.Card]);
    auto& Here = Tiles[U.Cell];
    U.HoldEdge = false;
    const FFixed Rate = MoveRate(U);
    if (Rate <= 0 || C.Speed <= 0)
    {
        U.InterruptCharge();
        return E::None; // Preserve the reservation and progress without accumulating charge.
    }
    const FFixed Travel = C.Speed * Rate * BattleTime::FixedStep;
    if (Order.Kind == I::Attack && Order.Step == U.Cell)
    {
        // Retrace the existing edge at normal speed. The departure cell remains occupied
        // throughout, and the abandoned destination is never captured.
        U.InterruptCharge();
        U.Progress = FMath::Max(FFixed(0), U.Progress - Travel);
        if (U.Progress > 0)
            return E::None;
        --Tiles[U.Next].Count[U.Side];
        U.Next = INDEX_NONE;
        return E::Stepped;
    }
    U.Progress += Travel;
    if (C.ChargeMs && U.ChargeTicks >= 0 && !C.Charged(U.ChargeTicks))
    {
        if (!C.Charged(U.ChargeTicks + 1))
            ++U.ChargeTicks;
        else if (C.AllowsCast(C.Cavalry.Slot, Stars, Order))
        {
            ++U.ChargeTicks;
            U.PlaySkill(5, Tick); // Both forms share the charge track.
        }
    }
    if (C.Bomber.Enabled())
        ++U.Bomber.RunTicks;
    if (U.Progress >= 1)
    {
        int32 Index = int32(&U - Army.GetData());
        Here.Occupants.RemoveSingleSwap(Index);
        --Here.Count[U.Side];
        U.LeavingCamp = false;
        U.Cell = U.Next;
        U.Next = -1;
        U.Progress = 0;
        SyncTerrain(U);
        Tiles[U.Cell].Occupants.Add(Index);
        Capture(U.Cell, U.Side);
        if (Order.Kind == I::Cast)
            return E::Cast;
        if (Order.Kind == I::Move && Tiles[U.Cell].Site == ESite::Empty &&
            Distance(U.Cell, Order.Target.Cell) <= int32(Tiles[Order.Target.Cell].Site != ESite::Empty))
            return E::Arrived;
        return E::Stepped;
    }
    return Order.Kind == I::Cast ? E::Cast : E::None;
}

void FBattle::Computer(int32 Side)
{
    if (HandMode)
    {
        PlayComputerHand(Side);
        // Spend surplus after ordinary plays. Reserve another recruit's price for deployment or construction.
        if (Tick >= HandConfig.RecruitUnlock && Tick >= Hands[Side].RecruitReady &&
            Gold[Side] >= 2 * HandConfig.RecruitCost && Hands[Side].FreeSlot(HandConfig) >= 0)
            Recruit(Side);
        return;
    }
    int32 Best = -1, Score = MAX_int32, MinesBuilt = 0;
    for (auto& T : Tiles)
        MinesBuilt += T.Side == Side && T.Site == ESite::Mine;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        auto& T = Tiles[I];
        if (T.Side != Side || T.Marker < 0 || Gold[Side] < Prices[T.Marker])
            continue;
        int32 Cost = Distance(I, Castle[1 - Side]) + (T.Marker == 0   ? (MinesBuilt < 2 ? -30 : 40)
                                                      : T.Marker == 1 ? 6
                                                                      : 0);
        if (Cost < Score)
        {
            Score = Cost;
            Best = I;
        }
    }
    if (Best >= 0)
        Build(Side, Best);
}

void FBattle::SkillBuildings(const FSoldier& U, FAIAbility& Spell) const
{
    if (!Cards[U.Card].Spec(U.Form).CanDamageBuildings(Spell.Slot))
        return;
    for (int32 Cell = 0; Cell < Tiles.Num(); ++Cell)
        if (Tiles[Cell].IsEnemySkillBuilding(U.Side) && Distance(U.Cell, Cell) <= Spell.Range)
            Spell.Buildings.Add(Cell);
}

void FBattle::StrikeSkillBuilding(const FMageSource& Owner, int32 Slot, int32 Cell, FFixed Power,
                                  EDamageKind Kind, EMageHit Hit)
{
    const auto& Body = Cards[Owner.Card].Spec(Owner.Form);
    auto& Tile = Tiles[Cell];
    // Recheck the current occupant. Projectiles can outlive the caster or the original building.
    const bool Blast = Body.Bomber.Enabled() && (Slot == FBomberRules::Blast || Slot == FBomberRules::Upgrade);
    const bool ValidTarget = Blast ? Tile.IsEnemyBuilding(Owner.Side) : Tile.IsEnemySkillBuilding(Owner.Side);
    if (!Body.CanDamageBuildings(Slot) || !ValidTarget || Power <= 0)
        return;
    const FFixed Amount = DamageBuilding(Tile, EquipmentDamage(Power, Owner.Side, Owner.Card), Kind);
    Reports[Owner.Side][Owner.Card].Record(Tick, Amount);
    FImpact Event{Tick, Owner.Cell, Cell, Amount, false};
    Event.Source = Owner.Serial;
    Event.SourceCard = Owner.Card;
    Event.SourceForm = Owner.Form;
    Event.MageHit = Hit;
    Event.Blast = Blast;
    Event.Blizzard = Body.Blizzard.Slot == Slot;
    Impact(Event, nullptr);
}

FFixed FBattle::DamageBuilding(FTile& Tile, FFixed Power, EDamageKind Kind)
{
    if (Kind == EDamageKind::Magic)
        Power *= FFixed::Percent(50);
    else if (Kind == EDamageKind::Siege)
        Power *= 2;
    if (HandMode && Tile.Site == ESite::Castle && Loadouts[Tile.Side].Has(Equipment::EEffect::Fortify))
        Power *= (100 - Passive(Tile.Side, Equipment::EEffect::Fortify)) / 100;
    if (Tile.Ship() && Power > 0 && Kind != EDamageKind::Siege && Kind != EDamageKind::Untyped)
        Power = FMath::Max(FFixed(1), Power - ShipRules(Tile).Levels[Tile.Level - 1].Defense *
                          (Kind == EDamageKind::Magic ? FFixed::Percent(80) : 1));
    // A guard is never hit a second time by the unit portion of the same area attack.
    if (Tile.Garrisoned() && Power > 0 && Kind != EDamageKind::Untyped && Kind != EDamageKind::Siege)
        Power = FMath::Max(FFixed(1), Power - HandConfig.GuardDefense * (Kind == EDamageKind::Magic ? FFixed::Percent(80) : 1));
    const FFixed Lost = FMath::Min(Tile.HP, Power);
    Tile.HP -= Lost;
    if (Tile.Garrisoned())
        for (int32 I : Tile.Occupants)
            if (Army[I].Serial == Tile.TowerState.GuardSerial)
                Army[I].HP = FMath::Max(FFixed(1), Tile.HP); // Keep the guard alive until building cleanup.
    return Lost;
}

FString FBattle::Cast(int32 Index, int32 Side, int32 Cell)
{
    if (HandMode && Index != 0) return TEXT("被动技能自动生效");
    if ((Side != 0 && Side != 1) || Tick < 0 || Winner != -2 || !Skills.IsValidIndex(Index))
        return TEXT("当前不能释放");
    // In hand mode the command addresses the single active slot, including Q and recorded inputs.
    if (HandMode) Index = Loadouts[Side].Skill();
    auto& Remaining = Side ? RedUses[Index] : Uses[Index];
    auto& ReadyAt = Side ? RedReady[Index] : Ready[Index];
    auto& HasteUntil = Side ? RedHaste : Haste;
    auto& SlowUntil = Side ? BlueSlow : Slow;
    if (!Remaining) return TEXT("次数不足");
    if (ReadyAt > Tick) return TEXT("冷却中");
    using E = Equipment::EEffect;
    const auto Active = HandMode ? Loadouts[Side].Active() : E::Haste;
    const auto Param = [&](int32 I) { return ActiveParam(Side, Active, I); };
    if (Active != E::DeathBook && Cell != INDEX_NONE) return TEXT("无需选择目标");
    if (Active == E::Muramasa)
    {
        bool Found = false;
        for (auto& U : Army)
        {
            if (U.Side != Side || U.HP <= 0 || !Cards[U.Card].Spec(U.Form).Oni.Enabled()) continue;
            Found = true;
            if (U.Stars(Cards[U.Card]) >= FOniRules::Blink && U.Oni.BlinkReady > Tick)
                U.Oni.BlinkReady = Tick;
            U.Gear.MuramasaUntil = Tick + BattleTime::FromSeconds(Param(1));
        }
        if (!Found) return TEXT("场上没有己方鬼武者或黄泉将军");
        ReadyAt = Tick + BattleTime::FromSeconds(Param(2));
        return {};
    }
    if (Active == E::Draw || Active == E::Purse || Active == E::DeathBook)
    {
        int32 CooldownParam = 0;
        if (Active == E::Draw)
        {
            if (Hands[Side].FreeSlot(HandConfig) < 0) return TEXT("兵牌已满");
            DrawTroop(Side);
        }
        else if (Active == E::Purse)
        {
            CreditGold(Side, int32(Param(0)));
            CooldownParam = 1;
        }
        else
        {
            const FString Error = CastDeathBook(Side, Cell);
            if (!Error.IsEmpty()) return Error;
            CooldownParam = 2;
        }
        ReadyAt = Tick + BattleTime::FromSeconds(Param(CooldownParam));
        return {};
    }
    if (Remaining > 0) --Remaining;
    const FFixed Cooldown = !HandMode ? Skills[Index]->GetNumberField(TEXT("cooldown")) :
                           Active == E::Heal ? Param(1) :
                           Active == E::Haste && LegacyEquipment() ? 0 : Param(3);
    ReadyAt = Tick + BattleTime::FromSeconds(Cooldown);
    for (auto E : Records(Skills[Index], TEXT("effects")))
    {
        FString Kind = E->GetStringField(TEXT("kind"));
        int32 Duration = BattleTime::FromSeconds(E->GetNumberField(TEXT("seconds")));
        FFixed Value = E->GetNumberField(TEXT("value"));
        if (HandMode)
        {
            if (Active != E::Heal) Duration = BattleTime::FromSeconds(Param(2));
            Value = Param(0);
        }
        if (Kind == TEXT("haste"))
        {
            HasteUntil = FMath::Max(Tick, HasteUntil) + Duration;
            if (HasSet(Side, Equipment::Dawn))
                for (int32 I = 0; I < HandConfig.DawnDraw && Hands[Side].FreeSlot(HandConfig) >= 0; ++I)
                    DrawTroop(Side);
        }
        if (Kind == TEXT("slow"))
            SlowUntil = FMath::Max(SlowUntil, Tick + Duration);
        if (Kind == TEXT("heal"))
        {
            for (auto& U : Army)
                if (!U.OnTower() && U.Side == Side && U.HP > 0 && !U.BlocksHeal(Tick) && (HandMode || E->GetBoolField(TEXT("units"))))
                {
                    const FFixed MaxHP = this->MaxHP(U);
                    const FFixed HealMul = 1 - GhostDomainDebuff(U).HealReduceFraction;
                    if (HealMul > 0)
                        U.HP = FMath::Min(MaxHP, U.HP + MaxHP * Value / 100 * HealMul);
                }
            for (auto& T : Tiles)
                if (T.Side == Side && T.HP > 0 && (HandMode ? T.Site != ESite::Tower : E->GetBoolField(TEXT("buildings"))))
                {
                    T.HP = FMath::Min(T.MaxHP, T.HP + T.MaxHP * Value / 100);
                    if (T.Garrisoned())
                        for (int32 I : T.Occupants)
                            if (Army[I].Serial == T.TowerState.GuardSerial) Army[I].HP = T.HP;
                }
        }
        if (Kind == TEXT("damage"))
        {
            const bool Freeze = HasSet(Side, Equipment::FrostGuard);
            const int32 Type = HandMode ? 102 : E->GetIntegerField(TEXT("damageType"));
            const auto DamageKind = DamageKindFromTag(Type);
            const FFixed DefenseScale = Type == 101 ? 1 : Type == 102 ? FFixed::Percent(80) : Type == 106 ? FFixed::Percent(70) : 0;
            for (int32 I = 0; I < Army.Num(); ++I)
            {
                auto& U = Army[I];
                if (U.Side == Side) continue;
                Strike(I, Value, DefenseScale, nullptr, false, INDEX_NONE, false, nullptr, EMageHit::None, DamageKind);
                if (Freeze && U.HP > 0 && !U.Invincible(Tick))
                {
                    if (!U.Frost.Frozen(Tick)) U.Frost.FrozenAt = Tick;
                    U.Frost.Until = FMath::Max(U.Frost.Until, Tick + HandConfig.FrostGuardTicks);
                }
            }
            ResolveBlasts();
        }
    }
    return {};
}

void FBattle::Step()
{
    if (Winner != -2 || ++Tick <= 0)
        return;
    Impacts.RemoveAll([this](const FImpact& E) { return Tick * BattleTime::Ms - E.ContactMs() >= 800; });
    TowerCues.RemoveAll([this](const FTowerCue& E) { return Tick * BattleTime::Ms - E.StartMs >= 1200; });
    TowerSales.RemoveAll([this](const FTowerSale& E) { return Tick * BattleTime::Ms - E.StartMs >= E.LifetimeMs; });
    // An incoming shell must not extinguish the current fire before it actually lands.
    for (const auto& NewFire : MortarFires)
        if (NewFire.Start == Tick)
            for (auto& Old : MortarFires)
                if (Old.Start < Tick && Old.Cell == NewFire.Cell && Old.Side == NewFire.Side) Old.End = Tick;
    MortarFires.RemoveAll([this](const FMortarFire& F) { return Tick >= F.End; });
    SpiritLinks.RemoveAll([this](const FSpiritLink& L) { return Tick * BattleTime::Ms - L.StartMs >= 850; });
    ReapedSouls.RemoveAll([this](const FReapedSoul& S) { return Tick * BattleTime::Ms - S.StartMs >= S.LifetimeMs; });
    PoisonBursts.RemoveAll([this](const FPoisonBurst& B) { return Tick * BattleTime::Ms - B.StartMs >= B.LifetimeMs; });
    GhostAbsorbs.RemoveAll([this](const FGhostAbsorb& A) { return Tick * BattleTime::Ms - A.StartMs >= A.LifetimeMs; });
    GhostDomains.RemoveAll([this](const FGhostDomain& D) { return Tick >= D.End; });
    FleetCues.RemoveAll([this](const FFleetCue& Cue) { return Tick - Cue.At > BattleTime::FromTenths(14); });
    Deaths.RemoveAll([this](const FUnitDeath& D) { return Tick * BattleTime::Ms - D.ContactMs >= D.LifetimeMs(); });
    TerminalAttacks.RemoveAll([this](const FTerminalAttack& E)
    {
        const auto& Spec = Cards[E.Unit.Card].Spec(E.Unit.Form);
        const auto& Ends = Spec.Frames[2];
        return Ends.IsEmpty() || Spec.ImpactMs + (Tick - E.Tick) * BattleTime::Ms >= Ends.Last();
    });
    for (auto& Side : Reports)
        for (auto& R : Side)
            R.Window[Tick % UE_ARRAY_COUNT(R.Window)] = 0;
    // Expiry is not a death. Release both standing and reserved slots before targeting or recasting.
    ExpireSummons();
    IndexArmy();
    if (RTS())
        for (auto& U : Army)
        {
            if (U.HP <= 0) continue;
            if (U.Cell != U.FeetCell) ResetFoot(U);
            U.PreviousFeet = U.Feet;
            U.Walking = false;
        }
    if (HandMode)
    {
        TickRuleCards();
        TickHandEffects();
    }
    ApplyPlagueAuras();
    AbsorbGhostCorpses();
    if (HasExecutions())
        ResolveGhostExecutions();
    if (HandMode)
        for (int32 Side : {0, 1})
        {
            RefreshBuildQuotas(Side);
            TickCastle(Side);
            RefillHand(Side);
        }
    if (Tick % BattleTime::Hz == 1)
    {
        if (RedAuto)
            Computer(1);
        if (Auto)
            Computer(0);
    }
    TickBuildings();
    // Tick existing stacks before new hits, independently of soldier order, including the last pulse.
    for (auto& U : Army)
        if (U.HP > 0 && U.Yomi.Stacks)
            TickYomi(U);
    // Place can reallocate Army. Finish the brain's work before appending either clone.
    for (int32 I = 0, Count = Army.Num(); I < Count; ++I)
    {
        const int32 RunBefore = Army[I].Bomber.RunTicks;
        Fight(Army[I]);
        // Only a self-propelled step advances 3051. A blocked path, root or
        // passive push must not bank a charged sprint for the next opening.
        if (BomberContact(ReplayRules) && RunBefore > 0 && Army[I].Bomber.RunTicks == RunBefore)
            Army[I].Bomber.RunTicks = 0;
        if (PendingClones.Y != INDEX_NONE)
            SpawnClones(I);
    }
    ResolveSwarms();
    ResolveBlasts();
    // Resolve after normal damage and movement, before removing casualties. Revalidate all targets.
    for (auto& U : Army)
        if (U.Monk.Slot && U.HP > 0 && !U.Frost.Disabled(Tick) &&
            Tick == U.Monk.Start + Cards[U.Card].Spec(U.Form).Monk.ReleaseTicks)
            ReleaseMonkCast(U);
    ResolveMageCasts();
    ResolveFireballs();
    TickBlizzards();
    TickHolyFields();
    // Catch movement and damage that crossed 3074's threshold before resolving death blasts.
    if (HasExecutions())
        ResolveGhostExecutions();
    ResolveBlasts();
    ResolveKnights();
    ResolveAngels();
    ResolveNecromancers();
    if (!ScaleTrials.IsEmpty()) ResolveJudgments();
    // Late sacrifices and judgments can kill a shield carrier after the ordinary blast pass.
    if (HasSet(0, Equipment::ShieldCharge) || HasSet(1, Equipment::ShieldCharge)) ResolveBlasts();
    // Resolve death triggers after damage/interrupts, while serials still refer to this army.
    // A voluntary or passive bomber blast is already completely handled by ResolveBlasts.
    for (auto& U : Army)
        if (U.Side != NeutralSide && U.HP <= 0 && !Cards[U.Card].Spec(U.Form).Bomber.Enabled() &&
            !(RevisedSkillAreas() && Cards[U.Card].Spec(U.Form).Ghost.PossessRank))
            FUnitBrain(*this, U).OnDeath();
    // Transfer survivors after all death triggers, before reindexing reservations and territory.
    for (auto& U : Army)
        if (U.HP <= 0 && Cards[U.Card].Spec(U.Form).Ghost.PossessRank)
        {
            if (RevisedSkillAreas()) FUnitBrain(*this, U).OnDeath();
            else Possess(U);
        }
    // Resolve conversions before registering remains. Never append to Army while iterating it.
    struct FConversion { int32 Side, Card, Cell, Victim, HandStars; };
    TArray<FConversion, TInlineAllocator<4>> Conversions;
    struct FRecruit { FRaisedArmy Cast; FFallenUnit Body; FFixed Life; bool LeavesBody; };
    TArray<FRecruit, TInlineAllocator<4>> Recruits;
    ArmyBanners.RemoveAll([&](const FArmyBanner& Flag) { return Tick > Flag.End; });
    for (const auto& U : Army)
    {
        if (U.HP > 0)
            continue;
        const FFallenUnit Body = FallenSnapshot(U, Tick);
        // Direct deaths (e.g. a raised bomber detonating) bypass RecordDeath. Expiry is removed earlier.
        const bool Undead = HasExecutions() && Race(U) == 2;
        if (Undead && !U.Consumed && U.DeathContactMs == INDEX_NONE)
            GatherUndeadSouls(Body);
        if (U.Side == NeutralSide)
            continue;
        // Count every real casualty, including revived/camp soldiers. Expiry and soul exchanges never enter here.
        if (!U.Consumed) BrotherhoodLoss(U);
        GatherSouls(U);
        GatherTowerSouls(U);
        if (U.Consumed)
            continue;
        const bool Blade = U.Gear.BladeCard != INDEX_NONE;
        if (U.Raised() && !Blade) continue;
        const bool LeavesBody = !Undead && !U.Raised() && Cards[U.Card].LeavesCorpse;
        // A personal kill wins over a banner. Oldest banner wins overlapping coverage.
        const auto* Flag = !Blade && LeavesBody ? ArmyBanners.FindByPredicate([&](const FArmyBanner& B)
            { return B.Owner.Side != U.Side && Distance(B.Owner.Cell, U.Cell) <= ArmyBannerRules().Radius; }) : nullptr;
        if (Blade || Flag)
        {
            const FRaisedArmy Owner = Blade ? FRaisedArmy{INDEX_NONE, 1-U.Side, U.Gear.BladeCard, U.Gear.BladeForm} : Flag->Owner;
            const FFixed Life = Blade ? Passive(Owner.Side, Equipment::EEffect::BloodBlade, 1) / 100 : 1;
            Recruits.Add({Owner, Body, Life, LeavesBody});
            continue;
        }
        if (HandMode && !U.Oni.Clone()) RememberLoss(U);
        const int32 Landing = ConversionCell(U);
        if (Landing >= 0)
        {
            const auto& Owner = U.Infection.Owner;
            const int32 Stars = ZombieStars(Owner.Side, Owner.Card);
            Conversions.Add({Owner.Side, Owner.Card, Landing, U.Serial, Stars});
        }
        else if (!ClaimSoul(U) && LeavesBody) Fallen.Add(Body);
    }
    Army.RemoveAll([](const FSoldier& U) { return U.HP <= 0; });
    IndexArmy();
    for (const auto& Spawned : Conversions)
    {
        Place(Spawned.Side, Spawned.Cell, Spawned.Card, INDEX_NONE, EUnitForm::Base, Spawned.HandStars);
        Army.Last().ConvertedAt = Tick;
        // A culled death or a bomber with a dedicated exit has no shatter to replace.
        if (auto* Death = Deaths.FindByPredicate([&](const FUnitDeath& D)
            { return Spawned.Victim >= 0 && D.Unit.Serial == Spawned.Victim; }))
            Death->ConvertedSerial = Army.Last().Serial;
    }
    for (const auto& Recruit : Recruits)
        if (!RaiseSoldier(Recruit.Cast, Recruit.Body, Recruit.Life) && Recruit.LeavesBody)
            Fallen.Add(Recruit.Body);
    for (int32 Serial : PendingRevives)
        ReviveAllies(Serial);
    PendingRevives.Reset();
    SpawnSummons();
    SpawnArmies();
    AbsorbGhostCorpses();
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        auto& T = Tiles[I];
        const bool Expired = T.TemporaryCamp() && Tick >= CampEnd(T, Cards[T.Card].Spec(T.CampForm()));
        if (Expired || (T.Site != ESite::Empty && T.Site != ESite::Castle && T.HP <= 0))
        {
            int32 Side = 1 - T.Side;
            const bool Destroyed = T.HP <= 0;
            if (T.TemporaryCamp())
            {
                // A later camp on the same hex must not inherit live units or revival reservations.
                for (auto& U : Army)
                    if (U.Home == I) U.Home = INDEX_NONE;
                T.CampRule = T.CampStars = T.CampRefreshedUntil = T.Card = T.BuiltTick = INDEX_NONE;
                T.HP = T.MaxHP = 0;
                T.Level = 1;
            }
            if (T.Site == ESite::Camp)
                for (auto& F : Fallen)
                    if (F.Home == I)
                        F.Home = INDEX_NONE;
            if (T.Garrisoned())
            {
                // Keep the same soldier, serial, skills and cooldowns. Only the building was destroyed.
                for (int32 Index : T.Occupants)
                {
                    auto& U = Army[Index];
                    if (U.Serial != T.TowerState.GuardSerial) continue;
                    U.TowerBonus = 0;
                    U.HP = MaxHP(U);
                    U.Bomber.BlastAt = INDEX_NONE;
                    if (U.Bomber.DecayAt != INDEX_NONE) U.Bomber.DecayAt = Tick + BattleTime::Hz;
                    // Recheck range on the ground without retriggering spawn rules or clearing AI cooldowns.
                    U.AI.Plan = {};
                    U.AI.NextDecision = INDEX_NONE;
                    U.AimCell = INDEX_NONE;
                    U.RevealHealth(Tick);
                }
                T.TowerState = {};
            }
            T.Site = ESite::Empty;
            T.Ruin = Destroyed;
            T.CampExpired = Expired && !Destroyed;
            T.Income = 0;
            if (RTS()) T.Side = T.Terrain ? -1 : T.InitialSide;
            else if (Destroyed && !T.DestroyedByNeutral) Capture(I, Side);
            T.DestroyedByNeutral = false;
        }
        if (RTS()) continue;
        for (int32 Occupant : T.Occupants)
            if (Army[Occupant].Side != NeutralSide)
            {
                Capture(I, Army[Occupant].Side);
                break;
            }
    }
    if (!RuleEffects.IsEmpty())
    {
        CheckLinks();
        ResolveFlags();
    }
    FFixed A = Tiles[Castle[0]].HP, B = Tiles[Castle[1]].HP;
    if (A <= 0 || B <= 0 || Tick >= BattleTime::Limit)
    {
        if (RTS())
        {
            // Compare remaining fractions without rounding close finishes to a tie.
            const int64 L = FMath::Max<int64>(0, A.Raw()) * Tiles[Castle[1]].MaxHP.Raw();
            const int64 R = FMath::Max<int64>(0, B.Raw()) * Tiles[Castle[0]].MaxHP.Raw();
            Winner = L == R ? -1 : L > R ? 0 : 1;
            return;
        }
        FFixed Delta = Tick >= BattleTime::Limit && A > 0 && B > 0 ? Area(0) - Area(1) : 0;
        if (!Delta)
            Delta = A - B;
        Winner = Delta == 0 ? -1 : Delta > 0 ? 0 : 1;
    }
}
} // namespace ZGame
