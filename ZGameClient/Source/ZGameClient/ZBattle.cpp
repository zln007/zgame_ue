#include "ZBattle.h"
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
            Link.Buff = Row->GetStringField(TEXT("kind")) == TEXT("buff");
            Link.Title = Row->GetStringField(TEXT("title"));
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

bool FCardIdle::Load(const FRow& Row)
{
    Dir = Row->GetStringField(TEXT("dir"));
    HDIdle = FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("B/battleunits") / Dir / TEXT("hd/idle/1.png"));
    const auto& Layout = Row->GetObjectField(TEXT("idleLayout"));
    IdleSize = {Layout->GetNumberField(TEXT("width")), Layout->GetNumberField(TEXT("height"))};
    FootX = Layout->GetNumberField(TEXT("footX"));
    FootWidth = Layout->GetNumberField(TEXT("footWidth"));
    for (const auto& Offset : Layout->GetArrayField(TEXT("offsets")))
    {
        const auto& Pair = Offset->AsArray();
        if (Pair.Num() != 2)
            return false;
        IdleOffsets.Emplace(Pair[0]->AsNumber(), Pair[1]->AsNumber());
    }
    int32 Time = 0;
    for (const auto& Value : Row->GetObjectField(TEXT("clips"))->GetArrayField(TEXT("idle")))
    {
        Time += Value->AsNumber();
        Ends.Add(Time);
    }
    return Time > 0 && IdleOffsets.Num() == Ends.Num() && IdleSize.X > 0 && IdleSize.Y > 0;
}

void FCardIdle::UsePortrait(const FRow& Catalog)
{
    // A card can use a different registration from the battlefield. Fall back
    // as a whole clip if a new unit has yet to receive its UI art.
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
            Hooves.Emplace(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber());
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
    if (!Row->TryGetArrayField(TEXT("starStats"), Levels) || Levels->Num() != 4)
        return false;
    StarStats.Reset(4);
    for (const auto& Level : *Levels)
    {
        const auto& Stats = Level->AsObject();
        auto& Mul = StarStats.AddDefaulted_GetRef();
        if (!Stats || !Stats->TryGetNumberField(TEXT("hp"), Mul.HP) ||
            !Stats->TryGetNumberField(TEXT("atk"), Mul.Attack) ||
            !Stats->TryGetNumberField(TEXT("def"), Mul.Defense) ||
            !Stats->TryGetNumberField(TEXT("speed"), Mul.Speed) ||
            Mul.HP <= 0 || Mul.Attack <= 0 || Mul.Defense <= 0 || Mul.Speed <= 0)
            return false;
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
        !(*Charge)->TryGetNumberField(TEXT("moveMul"), Cavalry.ChargeMoveMul) ||
        !(*Charge)->TryGetNumberField(TEXT("attackMul"), Cavalry.ChargeAttackMul) ||
        !(*Stats)->TryGetNumberField(TEXT("atk"), Cavalry.AttackMul) ||
        !(*Stats)->TryGetNumberField(TEXT("speed"), Cavalry.SpeedMul) ||
        !(*Stats)->TryGetNumberField(TEXT("def"), Cavalry.DefenseMul) ||
        !Row->TryGetNumberField(TEXT("infantryStrikeMul"), Cavalry.InfantryStrikeMul))
        return false;
    ChargeMs = FMath::RoundToInt(Seconds * 1000);
    return ChargeMs > 0 && Cavalry.ChargeMoveMul > 0 && Cavalry.ChargeAttackMul > 0 &&
           Cavalry.AttackMul > 0 && Cavalry.SpeedMul > 0 && Cavalry.DefenseMul > 0 && Cavalry.InfantryStrikeMul >= 1;
}

void FUnitSpec::LoadClips(const FRow& Row)
{
    Dir = Row->GetStringField(TEXT("dir"));
    // Advanced specs start as a copy of the base form. Do not retain its skill tracks.
    SkillClips.Reset();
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
        for (const auto& Clip : Records(Row, TEXT("skillClips")))
        {
            FSkillClip Skill;
            Skill.Action = Clip->GetStringField(TEXT("action"));
            Skill.Loop = Clip->GetBoolField(TEXT("loop"));
            Skill.Finish = Clip->GetBoolField(TEXT("finish"));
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
            const auto Root = FPaths::ProjectContentDir() / TEXT("B/battleunits") / Dir / Skill.Action;
            int32 Count = 0;
            while (Count < Skill.Ends.Num() && FPaths::FileExists(Root / FString::Printf(TEXT("%d.png"), Count + 1)))
                ++Count;
            if (Count != Skill.Ends.Num() || !FPaths::FileExists(Root / TEXT("animation.json")))
            {
                UE_LOG(LogTemp, Warning, TEXT("Incomplete skill animation, keeping basic actions: %s"), *Root);
                continue;
            }
            if (Skill.Finish && Skill.Slots.Contains(5))
                Clip->TryGetNumberField(TEXT("hitTimeMs"), Cavalry.FinishImpactMs);
            if (End > 0)
                SkillClips.Add(MoveTemp(Skill));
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
}

void FCard::LoadBattleScales(const FRow& Row)
{
    // Older Landscape exports omit both fields. A blank advanced value inherits the base.
    if (!Row->TryGetNumberField(TEXT("scale"), BaseScale) || BaseScale <= 0)
        BaseScale = 1.f;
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
    case 2007: return 0;
    case 2010: return BattleTime::FromTenths(6);
    default: return 0;
    }
}

bool FBattle::Load(bool WithArt)
{
    FString Text;
    if (!AI.Load() || !FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("B/config/Landscape.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Data))
        return false;
    ConfigHash = RulesHash(Data, AI.SourceHash);
    Maps = Records(Data, TEXT("maps"));
    Towers = Records(Data, TEXT("towers"));
    Skills = Records(Data, TEXT("skills"));
    Mines = Records(Data, TEXT("mines"));
    for (auto Row : Records(Data, TEXT("terrain")))
        Terrain.Add(Row->GetIntegerField(TEXT("id")), Row);
    if (WithArt)
    {
        const auto& FlightRule = Data->GetObjectField(TEXT("flight"));
        if (!FlightRule || !FlightRule->TryGetStringField(TEXT("name"), Flight.Name) ||
            !FlightRule->TryGetStringField(TEXT("detail"), Flight.Detail) || Flight.Detail.IsEmpty())
            return false;
        for (auto Row : Records(Data, TEXT("properties")))
            Properties.Add(Row->GetIntegerField(TEXT("id")), Row);
        for (int32 Key = 1; Key <= 9; ++Key)
            if (!Properties.Contains(Key))
                return false;
        for (const auto& Row : Records(Data, TEXT("buffs")))
            Buffs.Add(Row->GetIntegerField(TEXT("id")),
                      FBuffDisplay{Row->GetStringField(TEXT("name")), Row->GetStringField(TEXT("sprite"))});
    }
    FRow CardArt;
    FString ArtJson;
    if (WithArt && FFileHelper::LoadFileToString(ArtJson, *(FPaths::ProjectContentDir() / TEXT("B/card_hd/layout.json"))))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ArtJson), CardArt);
    FRow Framing;
    if (WithArt && FFileHelper::LoadFileToString(ArtJson, *(FPaths::ProjectContentDir() / TEXT("B/card_hd/cardsbg/framing.json"))))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ArtJson), Framing);
    for (auto Row : Records(Data, TEXT("units")))
    {
        FCard& C = Cards.AddDefaulted_GetRef();
        if (WithArt)
        {
            C.Name = Row->GetStringField(TEXT("name"));
            if (!C.Idle.Load(Row) || (Row->HasField(TEXT("advPortrait")) && !C.AdvIdle.Load(Row->GetObjectField(TEXT("advPortrait")))))
                return false;
            C.Idle.UsePortrait(CardArt);
            C.AdvIdle.UsePortrait(CardArt);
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
            C.FootRatio = Row->GetNumberField(TEXT("footRatio"));
            C.Body = Row->GetStringField(TEXT("body"));
            C.AdvBody = C.Body;
            C.AdvFootRatio = C.FootRatio;
            Row->TryGetStringField(TEXT("advBody"), C.AdvBody);
            Row->TryGetNumberField(TEXT("advFootRatio"), C.AdvFootRatio);
            const FString Backdrop = Row->GetObjectField(TEXT("art"))->GetStringField(TEXT("backdrop"));
            C.Background = TEXT("cardsbg/") + Backdrop;
            if (Framing)
                Framing->TryGetNumberField(Backdrop, C.DetailCenterY);
            C.Shadow = TEXT("cardsbg/") + Row->GetObjectField(TEXT("art"))->GetStringField(TEXT("shadow"));
        }
        C.JobId = Row->GetIntegerField(TEXT("job"));
        C.RaceId = Row->GetIntegerField(TEXT("race"));
        C.Stars = Row->GetIntegerField(TEXT("stars"));
        C.Advanced = C.Stars == 4 && Row->GetBoolField(TEXT("advanced"));
        C.Knowledge = Row->GetIntegerField(TEXT("knowledge"));
        if (WithArt)
        {
            C.Race = Row->GetStringField(TEXT("raceName"));
            C.Job = Row->GetStringField(TEXT("jobName"));
            C.Shards = Row->GetIntegerField(TEXT("shards"));
            C.AdvCost = Row->GetIntegerField(TEXT("advCost"));
            C.AdvMats = Row->GetIntegerField(TEXT("advMats"));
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
            for (auto& Cost : Row->GetArrayField(TEXT("costs")))
                C.Costs.Add(Cost->AsNumber());
            if (C.AdvCost <= 0 || C.AdvMats < 0 || C.Traits.Num() != 2 || C.StarSkills.Num() != 4 || C.Costs.Num() < 3)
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
        C.BuildingHP = Row->GetIntegerField(TEXT("buildingHp"));
        Row->TryGetNumberField(TEXT("campUpgradePrice"), C.CampUpgradePrice);
        C.HP = Row->GetNumberField(TEXT("hp"));
        C.Attack = Row->GetNumberField(TEXT("atk"));
        C.Defense = Row->GetNumberField(TEXT("defense"));
        C.Crit = Row->GetNumberField(TEXT("critChance"));
        C.Interval = Row->GetNumberField(TEXT("interval"));
        C.Range = Row->GetNumberField(TEXT("range")) - 1;
        C.Speed = Row->GetNumberField(TEXT("speed"));
        C.Spawn = Row->GetNumberField(TEXT("spawnInterval"));
        C.Flying = Row->GetBoolField(TEXT("flying"));
        C.LeavesCorpse = Row->GetBoolField(TEXT("corpse"));
        const auto& Stats = Row->GetObjectField(TEXT("advStats"));
        auto& Adv = C.AdvancedSpec;
        Adv = C;
        if ((C.Id == 2001 || C.Id == 2002 || C.Id == 2003 || C.Id == 2004 || C.Id == 2005) && (!C.LoadStarStats(Row) || !Adv.LoadStarStats(Stats)))
            return false;
        if (C.Id == 2004 && (!C.Gargoyle.Load(Row) || !Adv.Gargoyle.Load(Stats)))
            return false;
        if (C.Id == 2005 && (!C.Vampire.Load(Row, false) || !Adv.Vampire.Load(Stats, true)))
            return false;
        if (C.Id == 2003 && (!C.Ghost.Load(Row, false) || !Adv.Ghost.Load(Stats, true)))
            return false;
        if (C.Id == 2002 && (!C.Zombie.Load(Row, false) || !Adv.Zombie.Load(Stats, true)))
            return false;
        if (C.Id == 1006 && (!C.LoadCavalry(Row) || !Adv.LoadCavalry(Stats)))
            return false;
        Stats->TryGetBoolField(TEXT("fortified"), Adv.Fortified);
        if (C.Id == 1005 && (!C.Bomber.Load(Row) || !Adv.Bomber.Load(Stats)))
            return false;
        if (C.Id == 1007 && (!C.Blizzard.Load(Row) || !Adv.Blizzard.Load(Stats) ||
            !C.Mage.Load(Row, false) || !Adv.Mage.Load(Stats, true)))
            return false;
        if (C.Id == 1008 && (!C.Angel.Load(Row, false) || !Adv.Angel.Load(Stats, true)))
            return false;
        if (C.Id == 1004 && (!C.Monk.Load(Row, false) || !Adv.Monk.Load(Stats, true)))
            return false;
        Adv.HP = Stats->GetNumberField(TEXT("hp"));
        Adv.Attack = Stats->GetNumberField(TEXT("atk"));
        Adv.Knowledge = Stats->GetIntegerField(TEXT("knowledge"));
        Adv.Defense = Stats->GetNumberField(TEXT("def"));
        Adv.Interval = 1. / Stats->GetNumberField(TEXT("atkSpeed"));
        Adv.Crit = Stats->GetNumberField(TEXT("crit")) / 100.;
        Stats->TryGetNumberField(TEXT("pierceChance"), Adv.PierceChance);
        Adv.Range = Stats->GetNumberField(TEXT("range")) - 1;
        Adv.Speed = Stats->GetNumberField(TEXT("moveSpeed"));
        Adv.Spawn = Stats->GetNumberField(TEXT("spawnInterval"));
        // Older exports carry only the advanced portrait. Keep a complete base clip set as fallback.
        if (WithArt && !C.AdvancedMotion && Row->HasField(TEXT("advPortrait")))
        {
            const auto& Art = Row->GetObjectField(TEXT("advPortrait"));
            if (Art->GetArrayField(TEXT("offsets")).Num() == 3)
                Adv.LoadClips(Art);
        }
        if (C.Id == 1007 && (!C.Fireball.Load(Row, WithArt ? Row : FRow{}) ||
            !Adv.Fireball.Load(Stats, WithArt ? Row->GetObjectField(TEXT("advPortrait")) : FRow{})))
            return false;
        if (C.Rank < 1 || C.Rank > 4 || C.Stars < 1 || C.Stars > 4)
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
    for (int32 I = 0; I < Cards.Num(); ++I)
    {
        const int32 Faction = Cards[I].Id / 1000;
        if (Faction == 1 || Faction == 2)
            Deck[Faction - 1].Add(I);
    }
    return ValidDeck(Deck[0]) && ValidDeck(Deck[1]) && Skills.Num() == 3 && MapFor(false) >= 0 && MapFor(true) >= 0;
}

bool FBattle::ValidDeck(const TArray<int32>& List) const
{
    int32 Legendaries = 0;
    if (List.Num() != 8)
        return false;
    for (int32 I = 0; I < 8; ++I)
    {
        if (!Cards.IsValidIndex(List[I]) || List.Find(List[I]) != I)
            return false;
        if (Cards[List[I]].Rank == LegendaryRank && ++Legendaries > MaxLegendaries)
            return false;
    }
    return true;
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
    int32 Pick = Random.RandRange(1, Sum);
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
bool FBattle::CanSelectMap(int32 Index, bool Mobile) const
{
    if (!Maps.IsValidIndex(Index))
        return false;
    const auto& M = Maps[Index];
    return !M->GetBoolField(TEXT("horizontal")) || M->GetIntegerField(TEXT("id")) == SunkenPassId ||
           Index == MapFor(Mobile);
}

int32 FBattle::NextMap(int32 Current, bool Mobile) const
{
    for (int32 Step = 1; Step <= Maps.Num(); ++Step)
    {
        const int32 Index = (Current + Step) % Maps.Num();
        if (CanSelectMap(Index, Mobile))
            return Index;
    }
    return Current;
}

void FBattle::Start(int32 Map, int32 Seed)
{
    Random.Initialize(Seed);
    UnitRandom.Initialize(Seed ^ 0x165667b1);
    MeteorRandom.Initialize(Seed ^ 1056);
    Tick = -BattleTime::Countdown;
    Winner = -2;
    GMUsed = false;
    Auto = false;
    RedAuto = true;
    Haste = Slow = RedHaste = BlueSlow = 0;
    NextSerial = 0;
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
    Teleports.Reset();
    Blizzards.Reset();
    HolyFields.Reset();
    Revivals.Reset();
    Fallen.Reset();
    PendingRevives.Reset();
    Impacts.Reset();
    SpiritLinks.Reset();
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
        T.Cube = {Q, R, -Q - R};
        T.Side = Horizontal ? int32(C >= Cols / 2) : int32(R < Rows / 2);
        for (int32 Y = FMath::Max(0, R - 1); Y <= FMath::Min(Rows - 1, R + 1); ++Y)
            for (int32 X = FMath::Max(0, C - 1); X <= FMath::Min(Cols - 1, C + 1); ++X)
            {
                int32 DX = X - Y / 2 - Q, DY = Y - R;
                if (FMath::Max3(FMath::Abs(DX), FMath::Abs(DY), FMath::Abs(DX + DY)) == 1)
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
        Gold[S] = 100;
        Kills[S] = 0;
        auto& T = Tiles[Castle[S]];
        T.Site = ESite::Castle;
        T.HP = T.MaxHP = Base->GetNumberField(TEXT("hp"));
        T.Income = Base->GetIntegerField(TEXT("goldPerSecond"));
        auto Ring = T.Adjacent;
        for (int32 I = Ring.Num() - 1; I > 0; --I)
            Ring.Swap(I, Random.RandRange(0, I));
        for (int32 N : Ring)
            Tiles[N].Marker = Roll(Weights);
        Tiles[Ring[0]].Marker = 0;
        Tiles[Ring[1]].Marker = 2;
    }
}

int32 FBattle::Distance(int32 A, int32 B) const
{
    const auto D = Tiles[A].Cube - Tiles[B].Cube;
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
    if (Tick < 0 || Winner != -2 || !Tiles.IsValidIndex(Cell))
        return TEXT("尚未开战");
    auto& T = Tiles[Cell];
    if (T.Side != Side || T.Marker < 0 || T.Site != ESite::Empty)
        return TEXT("请选择己方建造标识");
    const int32 M = T.Marker;
    if (M == 1 && (!Towers.IsValidIndex(Tower) || Towers[Tower]->GetIntegerField(TEXT("level")) != 1))
        return TEXT("请选择塔种");
    int32 Cost = M == 1 ? Towers[Tower]->GetIntegerField(TEXT("price")) : Prices[M];
    if (Gold[Side] < Cost)
        return TEXT("金币不足");
    Gold[Side] -= Cost;
    T.Marker = -1;
    if (M < 2)
        CreateSite(Side, Cell, M == 0 ? ESite::Mine : ESite::Tower, Tower, false);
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
        CreateSite(Side, Cell, ESite::Camp, Choices[Random.RandRange(0, Choices.Num() - 1)], false);
    }
    Expand(Cell);
    return {};
}

void FBattle::CreateSite(int32 Side, int32 Cell, ESite Site, int32 Option, bool GM)
{
    auto& T = Tiles[Cell];
    T.Side = Side;
    T.Marker = INDEX_NONE;
    T.Ruin = false;
    T.Site = Site;
    T.Level = 1;
    T.Timer = T.Cooldown = 0;
    T.PaidTick = INDEX_NONE;
    T.PaidGold = 0;
    T.Card = Site == ESite::Camp ? Option : INDEX_NONE;
    T.Tower = Site == ESite::Tower ? Option : 0;
    T.Income = Site == ESite::Mine ? Mines[0]->GetIntegerField(TEXT("goldPerSecond")) : 0;
    T.HP = T.MaxHP = Site == ESite::Camp ? Cards[Option].BuildingHP
                      : (Site == ESite::Mine ? Mines[0] : Towers[Option])->GetNumberField(TEXT("hp"));
    // A paused clock would freeze the normal build animation at zero opacity.
    T.BuiltTick = GM ? INDEX_NONE : Tick;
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
    if (Site == ESite::Tower && (!Towers.IsValidIndex(Option) || Towers[Option]->GetIntegerField(TEXT("level")) != 1))
        return TEXT("请选择一级防御塔");
    if (Site == ESite::Camp && !Cards.IsValidIndex(Option))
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
    if (T.Level >= 2)
        return TEXT("兵营已满级");
    T.Level = 2;
    GMUsed = true;
    return {};
}

FCampUpgrade FBattle::CampUpgrade(const FTile& T) const
{
    if (T.Site != ESite::Camp || T.Level != 1 || T.HP <= 0 || !Cards.IsValidIndex(T.Card))
        return {};
    const auto& Card = Cards[T.Card];
    // Only blue has saved card progress. Red and both direct-match decks use base cards.
    if (T.Side != 0 || !Card.Advanced)
        return {Card.CampUpgradePrice, TEXT("未突破")};
    if (!Deck[0].Contains(T.Card))
        return {Card.CampUpgradePrice, TEXT("未出战")};
    return {Card.CampUpgradePrice};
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
    if (T.Site == ESite::Tower && (Next = NextTower(T.Tower, Branch)) >= 0)
        Row = Towers[Next];
    if (!Row)
        return TEXT("没有可用升级");
    const int32 Price = Row->GetIntegerField(TEXT("price"));
    if (Gold[Side] < Price)
        return TEXT("金币不足");
    Gold[Side] -= Price;
    if (Next >= 0)
        T.Tower = Next;
    else
        T.Income = Row->GetIntegerField(TEXT("goldPerSecond"));
    ++T.Level;
    T.HP += Row->GetNumberField(TEXT("hp")) - T.MaxHP;
    T.MaxHP = Row->GetNumberField(TEXT("hp"));
    return {};
}

void FBattle::IndexArmy()
{
    for (auto& T : Tiles)
    {
        T.Occupants.Reset();
        T.Count[0] = T.Count[1] = 0;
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
    auto& T = Tiles[Cell];
    if (T.Terrain || T.Site != ESite::Empty || T.Side == Side)
        return;
    for (int32 I : T.Occupants)
        if (Army[I].HP > 0 && Army[I].Side != Side)
            return;
    T.Side = Side;
    T.Marker = -1;
}

bool FBattle::CanSpawn(int32 Side, int32 Cell, int32 Card) const
{
    const auto& T = Tiles[Cell];
    return T.Site == ESite::Empty && T.Count[Side] < 5 && (Cards[Card].Flying || T.Terrain != 102);
}

void FBattle::Place(int32 Side, int32 Cell, int32 Card, int32 Home, EUnitForm Form)
{
    auto& T = Tiles[Cell];
    const int32 I = Army.Add(FSoldier{Side, Card, Cell, Home, Cards[Card].BattleHP(Side, Form)});
    Army[I].Form = Form;
    if (Cards[Card].Spec(Form).Bomber.DecayFraction > 0)
        Army[I].Bomber.DecayAt = FMath::Max(0, Tick) + BattleTime::Hz;
    SyncTerrain(Army[I]);
    Army[I].Serial = NextSerial++;
    Army[I].AI.Born = FMath::Max(0, Tick);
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
    if (!Cards.IsValidIndex(Card))
        return TEXT("未知兵种");
    if (!Tiles.IsValidIndex(Cell))
        return TEXT("请点地图上的格子");
    IndexArmy();
    int32 Best = INDEX_NONE, Nearest = MAX_int32;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const int32 D = Distance(Cell, I);
        if (D < Nearest && CanSpawn(Side, I, Card))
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

void FBattle::Spawn(int32 Home)
{
    auto& T = Tiles[Home];
    const auto& C = Cards[T.Card].Spec(T.CampForm());
    T.Timer += BattleTime::Seconds;
    if (T.Timer + 0.0001f < C.Spawn)
        return;
    T.Timer = C.Spawn;
    int32 Alive = 0;
    for (auto& U : Army)
        Alive += U.Home == Home && U.HP > 0;
    // Keep the reserved soldier's camp slot free until its caster releases or is interrupted.
    for (const auto& F : Fallen)
        Alive += F.Home == Home && F.ReservedBy >= 0;
    if (Alive >= Cards[T.Card].Cap)
        return;
    int32 Best = -1, Score = MAX_int32;
    for (int32 N : T.Adjacent)
    {
        auto& Dest = Tiles[N];
        if (!CanSpawn(T.Side, N, T.Card))
            continue;
        int32 Cost = Distance(N, Castle[1 - T.Side]) * 6 + Dest.Count[T.Side];
        if (Cost < Score)
        {
            Score = Cost;
            Best = N;
        }
    }
    if (Best < 0)
        return;
    T.Timer = 0;
    Place(T.Side, Best, T.Card, Home, T.CampForm());
    const int32 Replaced = Fallen.IndexOfByPredicate([&](const FFallenUnit& F)
        { return F.Home == Home && F.ReservedBy < 0 && F.Form == Army.Last().Form; });
    if (Replaced >= 0)
        Fallen.RemoveAt(Replaced, 1, EAllowShrinking::No);
}

void FBattle::Impact(FImpact Event, const FSoldier* Attacker)
{
    // Damage is resolved now. Time the visible hit to the swing or the projectile's arrival.
    if (Attacker)
    {
        Event.Source = Attacker->Serial;
        Event.SourceCard = Attacker->Card;
        Event.SourceForm = Attacker->Form;
    }
    if (Attacker && !Event.Smite && !Event.Blizzard)
    {
        const auto& Card = Cards[Attacker->Card];
        const auto& Body = Card.Spec(Attacker->Form);
        Event.Blast = Body.Bomber.Enabled();
        Event.Melee = AttackRange(*Attacker) <= 0 && !Event.Blast;
        // Keep the shot even if the attacker is removed before the next draw.
        if (Body.Id == 1003)
            Event.Projectile = Attacker->Form == EUnitForm::Advanced ? EAttackProjectile::IronArrow
                                                                    : EAttackProjectile::WoodArrow;
        else if (Body.Id == 1004)
            Event.Projectile = EAttackProjectile::HolyBolt;
        else if (Body.Id == 1007)
            Event.Projectile = EAttackProjectile::MageOrb;
        else if (Body.Ghost.SealSlot)
            Event.Projectile = EAttackProjectile::GhostFire;
        if (Body.Sonic(Card.BattleStars(Attacker->RosterSide(), Attacker->Form)))
        {
            Event.Projectile = EAttackProjectile::Sonic;
            Event.DelayMs = Body.Gargoyle.ReleaseMs + Event.FlightMs();
        }
        else if (Event.Projectile != EAttackProjectile::None)
            Event.DelayMs = Body.ImpactMs + Event.FlightMs();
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
    if (Event.Critical)
        for (const auto& Other : Impacts)
            if (Other.Critical && Other.Target == Event.Target && (Event.Target != INDEX_NONE || Other.To == Event.To))
                Event.Lane = (Other.Lane + 1) % 5;
    Impacts.Add(Event);
}

void FBattle::RecordDeath(FSoldier& Unit, int32 ContactMs)
{
    // 3052 replaces any pending windup with a single immediate death blast. 1015 alone is interrupted.
    const auto& Card = Cards[Unit.Card];
    const auto& Spec = Card.Spec(Unit.Form);
    if (Spec.Bomber.DeathBlast)
    {
        // Decide here so a death-triggered chain is resolved in the same blast batch.
        const int32 Stars = Card.BattleStars(Unit.RosterSide(), Unit.Form);
        const auto Order = Spec.CastMode(FBomberRules::OnDeath, Stars) == ECastMode::AI
            ? FUnitBrain(*this, Unit).Decide(true) : FAIOrder{};
        if (Spec.AllowsCast(FBomberRules::OnDeath, Stars, Order))
        {
            Unit.Bomber.BlastAt = Tick;
            return;
        }
    }
    Unit.Bomber.BlastAt = INDEX_NONE;
    if (Deaths.Num() >= FUnitDeath::Limit)
        Deaths.RemoveAt(0, 1, EAllowShrinking::No);
    Deaths.Add({ContactMs, Unit});
}

float FBattle::Strike(int32 Target, float Power, float DefenseScale, const FSoldier* Attacker, bool Critical,
                     int32 Source, bool Smite, const FMageSource* Spell, EMageHit Hit, EDamageKind Kind)
{
    auto& U = Army[Target];
    if (U.HP <= 0 || U.Invincible(Tick))
        return 0;
    const auto& Spirit = Cards[U.Card].Spec(U.Form).Ghost;
    if (Kind == EDamageKind::Physical && Spirit.ImmunePhysical)
        return 0; // Includes splash. Never spend ward, roll pierce or apply on-hit effects.
    if ((Kind == EDamageKind::NonPhysical || Kind == EDamageKind::Magic) && !Smite)
        Power *= Spirit.NonPhysical;
    // Only unit targets can proc 1031. Resolve it once, independently of the critical roll.
    const float Chance = Attacker ? Cards[Attacker->Card].Spec(Attacker->Form).PierceChance : 0.f;
    const bool Pierce = Chance > 0 && Random.FRand() < Chance;
    const auto& Card = Cards[U.Card];
    const auto& Body = Card.Spec(U.Form);
    if (Kind == EDamageKind::Magic)
    {
        Power *= Body.Gargoyle.MagicTaken;
        if (Body.Gargoyle.Duration && DefenseScale > 0)
            DefenseScale = .8f;
    }
    const float Defense = Pierce ? 0.f : DefenseScale * (Body.Armor(Card.BattleStars(U.RosterSide(), U.Form)) +
        (U.Petrified(Tick) ? Body.Gargoyle.Armor : 0.f));
    const float Raw = Smite ? U.HP : U.Ward.Absorb(Power, Tick);
    // 1030 still takes the ordinary physical hit, with its 20% reduction after armor.
    const bool BlockedRider = Card.Spec(U.Form).Fortified && Attacker && Cards[Attacker->Card].ChargeMs;
    const float AfterArmor = (Raw - Defense) * (BlockedRider ? .8f : 1.f);
    const float Amount = Smite ? U.HP : Raw > 0 ? FMath::Min(U.HP, FMath::Max(1.f, AfterArmor)) : 0.f;
    U.HP -= Amount;
    if (Amount > 0 && Attacker && Attacker->Side != U.Side &&
        Cards[Attacker->Card].Spec(Attacker->Form).Zombie.InfectTicks)
        ZombieHit(*Attacker, U);
    if (Attacker)
        Reports[Attacker->Side][Attacker->Card].Record(Tick, Amount);
    Reports[U.Side][U.Card].Taken += Amount;
    FImpact Event{Tick, Attacker ? Attacker->Cell : Source, U.Cell, Amount, Critical && Amount > 0, U.Serial};
    Event.PierceShot = Pierce;
    Event.Blizzard = Attacker && Attacker->BlizzardCell != INDEX_NONE;
    Event.Smite = Smite;
    if (Spell)
    {
        Event.MageHit = Hit;
        Event.Source = Spell->Serial;
        Event.SourceForm = Spell->Form;
        Reports[Spell->Side][Spell->Card].Record(Tick, Amount);
    }
    Impact(Event, Attacker);
    if (Amount > 0)
        U.RevealHealth(Tick);
    if (U.HP <= 0 && !TryImmortal(U, Impacts.Last().ContactMs()))
    {
        ++Kills[1 - U.Side];
        RecordDeath(U, Impacts.Last().ContactMs());
    }
    return Amount;
}

static int32 TerrainTicks(const FRow& Rule, const TCHAR* Field)
{
    return FMath::Max(0, BattleTime::FromSeconds(Rule->GetNumberField(Field)));
}

FBattle::FBuffIcons FBattle::BuffIcons(const FSoldier& U) const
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
    if (U.Angel.Sword(Tick))
        Add(115);
    if (U.Invincible(Tick))
        Add(116);
    if (U.Burn.Active(Tick))
        Add(Terrain[103]->GetIntegerField(TEXT("buffId")));
    if (U.Poison.Active(Tick))
        Add(Terrain[101]->GetIntegerField(TEXT("buffId")));
    if (U.Infection.Active(Tick))
        Add(105);
    if (U.Diseased(Tick))
        Add(107);
    if (U.Sealed(Tick))
        Add(118);
    return Icons;
}

void FBattle::SyncTerrain(FSoldier& U)
{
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
        const float MaxHP = this->MaxHP(U);
        const float Damage = Rule->GetNumberField(TEXT("damage")) + MaxHP * Rule->GetNumberField(TEXT("maxHpPercent")) / 100;
        if (U.Invincible(Tick))
            return;
        const float Taken = FMath::Min(U.HP, U.Ward.Absorb(Damage, Tick));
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
    Apply(U.Poison, 101);
}

bool FBattle::MovementLocked(const FSoldier& U) const
{
    if ((U.CastingUntil > 0 && U.CastingUntil > Tick) || U.Petrified(Tick) || U.Frost.Frozen(Tick) ||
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

float FBattle::MoveRate(const FSoldier& U) const
{
    if (U.HoldEdge || MovementLocked(U))
        return 0;
    float Rate = 1.f;
    if (Tick >= 0 && Tick < HasteEnd(U.Side))
        Rate *= 1.5f;
    if (Tick >= 0 && Tick < SlowEnd(U.Side))
        Rate *= .5f;
    const auto& Card = Cards[U.Card];
    const int32 Stars = Card.BattleStars(U.RosterSide(), U.Form);
    const auto& Spec = Card.Spec(U.Form);
    if (U.Frost.Chilled(Tick))
        Rate *= U.Frost.ChillMove;
    Rate *= Spec.MoveScale(Stars, U.Bomber.RunTicks, U.ChargeTicks);
    const int32 Ground = Tiles[U.Cell].Terrain;
    if (Ground && (U.Petrified(Tick) || !Cards[U.Card].Spec(U.Form).Flying || Terrain[Ground]->GetBoolField(TEXT("flyingAffected"))) &&
        Terrain[Ground]->GetNumberField(TEXT("slowFactor")) < 1)
        Rate *= Terrain[Ground]->GetNumberField(TEXT("slowFactor"));
    else if (U.Poison.Active(Tick))
        Rate *= Terrain[101]->GetNumberField(TEXT("slowFactor"));
    return Rate;
}

void FBattle::Fight(FSoldier& U)
{
    if (U.HP <= 0)
        return;
    const auto& C = Cards[U.Card].Spec(U.Form);
    SyncTerrain(U);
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
    if (U.HP <= 0)
        return;
    U.Cooldown = FMath::Max(0.f, U.Cooldown - BattleTime::Seconds * AttackRate(U));
    // Include the final one-second pulse before resuming flight. Healing uses world time even on ice.
    if (U.StoneStart >= 0 && Tick <= U.StoneUntil && Tick > U.StoneStart &&
        (Tick - U.StoneStart) % BattleTime::Hz == 0)
        Heal(U, MaxHP(U) * C.Gargoyle.HealPercent / 100.f);
    if (Ice.Frozen(Tick))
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
    if (U.Bomber.BlastAt != INDEX_NONE)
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
    U.AimCell = INDEX_NONE;
    FUnitBrain(*this, U).Run();
}

EAIOutcome FBattle::Execute(FSoldier& U, const FAIOrder& Order, bool NewDecision)
{
    using E = EAIOutcome;
    using I = EAIIntent;
    const auto& C = Cards[U.Card].Spec(U.Form);
    auto& Here = Tiles[U.Cell];
    if (C.Vampire.Slot && NewDecision && TrySwarm(U))
        return E::Cast;
    if (C.Gargoyle.Duration && Order.Kind == I::Cast && Order.Slot == 5 && U.StoneReady <= Tick &&
        !U.Sealed(Tick) && CanLand(U))
    {
        if (U.Next >= 0)
            --Tiles[U.Next].Count[U.Side];
        U.Next = U.AimCell = INDEX_NONE;
        U.HoldEdge = false;
        U.Progress = 0;
        U.AttackAge = 10;
        U.SkillSlot = U.Recovery = 0;
        U.StoneStart = Tick;
        U.StoneUntil = Tick + C.Gargoyle.Duration;
        U.StoneReady = Tick + C.Gargoyle.Cooldown;
        U.RevealHealth(Tick);
        SyncTerrain(U);
        return E::Cast;
    }
    if (C.Ghost.SealSlot && Order.Kind == I::Cast && TrySeal(U, Order))
        return E::Cast;
    if ((C.Fireball.Enabled() && TryMageCast(U, Order)) || (C.Id == 1004 && TryMonkCast(U, Order)) ||
        (C.Angel.Enabled() && TryAngelCast(U, Order)))
        return E::Cast;
    if (C.Bomber.Enabled() && !U.Sealed(Tick) && U.Next < 0 && StartBlast(U, Order))
        return E::Cast;
    const int32 Stars = Cards[U.Card].BattleStars(U.RosterSide(), U.Form);
    // A charge starts on a movement tick. It never replaces that tick's travel.
    if (Order.Kind == I::Cast && !(C.ChargeMs && U.Next >= 0 && C.AllowsCast(C.Cavalry.Slot, Stars, Order)))
        return E::Invalid;

    if (Order.Kind == I::Attack && Order.Step < 0 && !C.Bomber.Enabled())
    {
        const int32 Enemy = Order.Target.Kind == EAITarget::Unit ? Order.Target.Index : INDEX_NONE;
        const int32 Site = Order.Target.Cell;
        U.AimCell = Site;
        U.HoldEdge = U.Next >= 0;
        if (Order.Wait || U.Cooldown > .0001f)
        {
            U.InterruptCharge();
            return E::None;
        }
        U.Cooldown = C.Interval;
        U.AttackAge = 0;
        const FCard* Target = Enemy >= 0 ? &Cards[Army[Enemy].Card] : nullptr;
        const bool Fortified = Target && Target->Spec(Army[Enemy].Form).Fortified;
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
        const bool Crit = Random.FRand() < C.Crit;
        const float Hit = C.AttackPower(Stars, Charged && !Fortified, Target && !Fortified ? Target->JobId : 0) *
                          (1 + ArcaneAura(U)) * U.AttackMul(Tick) * (Crit ? 1.5f : 1.f);
        const bool Sword = U.Angel.Sword(Tick);
        const int32 BeforeHits = Impacts.Num();
        const float Drain = Enemy >= 0 && U.HP < MaxHP(U) ? C.Vampire.Drain + BloodAura(U) : 0.f;
        auto DrainHit = [&](int32 Index, float Amount)
        {
            const int32 Race = Cards[Army[Index].Card].RaceId;
            if (Drain > 0 && Race != 2 && Race != 4)
                Heal(U, Amount * Drain, false);
        };
        if (Sword && Enemy >= 0)
        {
            // One critical roll per swing. Lifesteal uses HP actually lost after wards and overkill.
            float Dealt = 0;
            for (int32 I : Tiles[Site].Occupants)
            {
                auto& T = Army[I];
                if (T.Side == U.Side || T.HP <= 0)
                    continue;
                const float Amount = Strike(I, Hit * (Cards[T.Card].RaceId == 2 ? C.Angel.UndeadMul : 1.f), .8f, &U, Crit,
                    INDEX_NONE, false, nullptr, EMageHit::None, EDamageKind::Magic);
                Dealt += Amount;
                DrainHit(I, Amount);
            }
            Heal(U, Dealt * C.Angel.Lifesteal);
        }
        else if (Enemy >= 0)
            DrainHit(Enemy, Strike(Enemy, Hit, C.Angel.Enabled() || C.Sonic(Stars) ? .8f : 1.f, &U, Crit, INDEX_NONE, false, nullptr,
                   EMageHit::None, AttackKind(U)));
        else
        {
            float Amount = FMath::Min(Tiles[Site].HP, FMath::Max(1.f, Hit));
            Tiles[Site].HP -= Amount;
            Impact({Tick, U.Cell, Site, Amount, Crit}, &U);
            Reports[U.Side][U.Card].Record(Tick, Amount);
            if (Sword)
                Heal(U, Amount * C.Angel.Lifesteal);
        }
        if (C.Ghost.DrainSlot && Stars >= C.Ghost.DrainSlot && U.SealReady > Tick &&
            Impacts.Num() > BeforeHits && Impacts.Last().Amount > 0)
        {
            U.SealReady = FMath::Max(Tick, U.SealReady - C.Ghost.Drain);
            Impacts.Last().SoulDrain = true;
        }
        return E::Attacked;
    }
    if (U.Next >= 0)
    {
        U.HoldEdge = false;
        const float Rate = MoveRate(U);
        if (Rate <= 0 || C.Speed <= 0)
        {
            U.InterruptCharge();
            return E::None; // Preserve the reservation and progress without accumulating charge.
        }
        U.Progress += C.Speed * Rate * BattleTime::Seconds;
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
        if (U.Progress >= 1.f - .00001f)
        {
            int32 Index = int32(&U - Army.GetData());
            Here.Occupants.RemoveSingleSwap(Index);
            --Here.Count[U.Side];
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
    if (MovementLocked(U) || C.Speed <= 0)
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

void FBattle::Computer(int32 Side)
{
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

FString FBattle::Cast(int32 Index, int32 Side)
{
    if ((Side != 0 && Side != 1) || Tick < 0 || Winner != -2 || !Skills.IsValidIndex(Index))
        return TEXT("当前不能释放");
    auto& Remaining = Side ? RedUses[Index] : Uses[Index];
    auto& ReadyAt = Side ? RedReady[Index] : Ready[Index];
    auto& HasteUntil = Side ? RedHaste : Haste;
    auto& SlowUntil = Side ? BlueSlow : Slow;
    if (Remaining <= 0 || ReadyAt > Tick)
        return TEXT("次数不足或冷却中");
    --Remaining;
    ReadyAt = Tick + BattleTime::Hz * Skills[Index]->GetIntegerField(TEXT("cooldown"));
    for (auto E : Records(Skills[Index], TEXT("effects")))
    {
        FString Kind = E->GetStringField(TEXT("kind"));
        int32 Duration = BattleTime::Hz * E->GetIntegerField(TEXT("seconds"));
        float Value = E->GetNumberField(TEXT("value"));
        if (Kind == TEXT("haste"))
            HasteUntil = FMath::Max(Tick, HasteUntil) + Duration;
        if (Kind == TEXT("slow"))
            SlowUntil = Tick + Duration;
        if (Kind == TEXT("heal"))
        {
            for (auto& U : Army)
                if (U.Side == Side && U.HP > 0)
                {
                    const float MaxHP = this->MaxHP(U);
                    U.HP = FMath::Min(MaxHP, U.HP + MaxHP * Value / 100);
                }
            for (auto& T : Tiles)
                if (T.Side == Side && T.HP > 0)
                    T.HP = FMath::Min(T.MaxHP, T.HP + T.MaxHP * Value / 100);
        }
        if (Kind == TEXT("damage"))
        {
            for (int32 I = 0; I < Army.Num(); ++I)
                if (Army[I].Side != Side)
                    Strike(I, Value, 0.8f);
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
    SpiritLinks.RemoveAll([this](const FSpiritLink& L) { return Tick * BattleTime::Ms - L.StartMs >= 850; });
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
    IndexArmy();
    ApplyPlagueAuras();
    if (Tick % BattleTime::Hz == 1)
    {
        if (RedAuto)
            Computer(1);
        if (Auto)
            Computer(0);
    }
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        auto& T = Tiles[I];
        if (T.Site == ESite::Empty)
            continue;
        if (T.Income && ++T.Timer >= FTile::IncomeTicks)
        {
            Gold[T.Side] += T.Income;
            T.PaidTick = Tick;
            T.PaidGold = T.Income;
            T.Timer = 0;
        }
        if (T.Site == ESite::Camp)
            Spawn(I);
        if ((T.Site != ESite::Tower && T.Site != ESite::Castle) || (T.Cooldown -= BattleTime::Seconds) > 0.0001f)
            continue;
        bool Tower = T.Site == ESite::Tower;
        auto Row = Tower ? Towers[T.Tower] : Data->GetObjectField(TEXT("castle"));
        const bool Physical = !Tower || Row->GetArrayField(TEXT("damageTypes")).ContainsByPredicate(
            [](const auto& Type) { return Type->AsNumber() == 101; });
        float Range = Row->GetNumberField(TEXT("range"));
        int32 Enemy = -1;
        for (int32 J = 0; J < Army.Num(); ++J)
        {
            auto& U = Army[J];
            if (U.Side == T.Side || U.HP <= 0 || U.Invincible(Tick) ||
                (Physical && Cards[U.Card].Spec(U.Form).Ghost.ImmunePhysical))
                continue;
            int32 D = Distance(I, U.Cell);
            if (D <= Range)
            {
                Range = D;
                Enemy = J;
            }
        }
        if (Enemy >= 0)
        {
            float Splash = Tower ? Row->GetNumberField(TEXT("splash")) : 0;
            for (int32 J = 0; J < Army.Num(); ++J)
                if (J == Enemy ||
                    (Splash > 0 && Army[J].Side != T.Side && Distance(Army[J].Cell, Army[Enemy].Cell) <= Splash))
                    Strike(J, Row->GetNumberField(TEXT("atk")), 1, nullptr, false, I, false, nullptr,
                           EMageHit::None, Physical ? EDamageKind::Physical :
                           Row->GetArrayField(TEXT("damageTypes")).ContainsByPredicate(
                               [](const auto& Type) { return Type->AsNumber() == 102; }) ? EDamageKind::Magic : EDamageKind::NonPhysical);
            T.Cooldown = Tower ? 1. / Row->GetNumberField(TEXT("atkSpeed")) : Row->GetNumberField(TEXT("interval"));
        }
    }
    for (auto& U : Army)
        Fight(U);
    ResolveSwarms();
    ResolveBlasts();
    // Resolve after normal damage and movement, before removing casualties. Revalidate all targets.
    for (auto& U : Army)
        if (U.Monk.Slot && U.HP > 0 && !U.Frost.Frozen(Tick) &&
            Tick == U.Monk.Start + Cards[U.Card].Spec(U.Form).Monk.ReleaseTicks)
            ReleaseMonkCast(U);
    ResolveMageCasts();
    ResolveFireballs();
    TickBlizzards();
    TickHolyFields();
    ResolveBlasts();
    ResolveAngels();
    // Resolve death triggers after damage/interrupts, while serials still refer to this army.
    // A voluntary or passive bomber blast is already completely handled by ResolveBlasts.
    for (auto& U : Army)
        if (U.HP <= 0 && !Cards[U.Card].Spec(U.Form).Bomber.Enabled())
            FUnitBrain(*this, U).OnDeath();
    // Transfer survivors after all death triggers, before reindexing reservations and territory.
    for (const auto& U : Army)
        if (U.HP <= 0 && Cards[U.Card].Spec(U.Form).Ghost.PossessRank)
            Possess(U);
    // Resolve conversions before registering remains. Never append to Army while iterating it.
    struct FConversion { int32 Side, Card, Cell, Victim; };
    TArray<FConversion, TInlineAllocator<4>> Conversions;
    for (const auto& U : Army)
    {
        if (U.HP > 0)
            continue;
        const int32 Landing = ConversionCell(U);
        if (Landing >= 0)
            Conversions.Add({U.Infection.Owner.Side, U.Infection.Owner.Card, Landing, U.Serial});
        else if (Cards[U.Card].LeavesCorpse)
            Fallen.Add({U.Side, U.Card, U.Cell, U.Home, U.Form, INDEX_NONE, U.PossessedAt});
    }
    Army.RemoveAll([](const FSoldier& U) { return U.HP <= 0; });
    IndexArmy();
    for (const auto& Spawned : Conversions)
    {
        Place(Spawned.Side, Spawned.Cell, Spawned.Card, INDEX_NONE, EUnitForm::Base);
        Army.Last().ConvertedAt = Tick;
        // A culled death or a bomber with a dedicated exit has no shatter to replace.
        if (auto* Death = Deaths.FindByPredicate([&](const FUnitDeath& D)
            { return Spawned.Victim >= 0 && D.Unit.Serial == Spawned.Victim; }))
            Death->ConvertedSerial = Army.Last().Serial;
    }
    for (int32 Serial : PendingRevives)
        ReviveAllies(Serial);
    PendingRevives.Reset();
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        auto& T = Tiles[I];
        if (T.Site != ESite::Empty && T.Site != ESite::Castle && T.HP <= 0)
        {
            int32 Side = 1 - T.Side;
            if (T.Site == ESite::Camp)
                for (auto& F : Fallen)
                    if (F.Home == I)
                        F.Home = INDEX_NONE;
            T.Site = ESite::Empty;
            T.Ruin = true;
            T.Income = 0;
            Capture(I, Side);
        }
        if (!T.Occupants.IsEmpty())
            Capture(I, Army[T.Occupants[0]].Side);
    }
    float A = Tiles[Castle[0]].HP, B = Tiles[Castle[1]].HP;
    if (A <= 0 || B <= 0 || Tick >= BattleTime::Limit)
    {
        float Delta = Tick >= BattleTime::Limit && A > 0 && B > 0 ? Area(0) - Area(1) : 0;
        if (!Delta)
            Delta = A - B;
        Winner = Delta == 0 ? -1 : Delta > 0 ? 0 : 1;
    }
}
} // namespace ZGame
