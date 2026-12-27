#include "ZBattle.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
FString FUnitSpec::Action(int32 Track) const
{
    static const TCHAR* Basic[] = {TEXT("idle"), TEXT("run"), TEXT("attack")};
    if (Track == SteelTrack())
        return TEXT("attack2");
    return Track < 3 ? FString(Basic[Track]) : SkillClips[Track - 3].Action;
}

int32 FUnitSpec::ActionTrack(const FSoldier& U, bool Moving, int32 ClockMs, int32 AttackMs) const
{
    const int32 Age = ClockMs - U.SkillStartMs;
    const int32 Swing = SteelOffset.IsSet() && !U.Oni.EnchantedSwing ? SteelTrack() : 2;
    // Enchant is instant. Never slide the planted ritual along a path or mask a new swing.
    if (Oni.Enabled() && U.SkillSlot == FOniRules::Blade)
    {
        if (AttackMs >= 0 && AttackMs < Age && !Frames[2].IsEmpty() && AttackMs < Frames[2].Last())
            return Swing;
        if (Moving && !Frames[1].IsEmpty())
            return 1;
    }
    if (U.SkillSlot && Age >= 0)
        for (int32 I = 0; I < SkillClips.Num(); ++I)
        {
            const auto& Skill = SkillClips[I];
            if (Skill.Finish != U.ChargeFinish || !Skill.Slots.Contains(U.SkillSlot))
                continue;
            const int32 End = U.Fireball.Cell != INDEX_NONE || U.Mage.Slot ? Fireball.CastTicks * BattleTime::Ms : Skill.Ends.Last();
            const bool Loop = U.LoopsSkill(Skill);
            if (U.BlizzardCell != INDEX_NONE || (Loop ? Moving : Age < End))
                return 3 + I;
            // A charge finisher replaces this strike. Never splice in the tail of the older basic attack.
            if (!Loop && Age <= AttackMs)
                AttackMs = INDEX_NONE;
            break;
        }
    if (!Frames[2].IsEmpty() && AttackMs >= 0 && AttackMs < Frames[2].Last())
        return Swing;
    return Moving && !Frames[1].IsEmpty() ? 1 : 0;
}

FUnitFrame FUnitSpec::Sample(const FSoldier& U, bool Moving, float Phase, int32 ClockMs, int32 AttackMs) const
{
    const int32 Track = ActionTrack(U, Moving, ClockMs, AttackMs);
    // Without a dedicated skill clip, fit the staff gesture into the cast window.
    if (Track < 3 && Necromancer.Enabled() && U.SkillSlot && U.CastingUntil && !Frames[2].IsEmpty())
    {
        const auto& Gesture = Frames[2];
        const int32 Duration = FNecromancerRules::CastTicks * BattleTime::Ms;
        const int32 Age = FMath::Clamp(ClockMs - U.SkillStartMs, 0, Duration - 1);
        const int32 Time = int32(int64(Age) * Gesture.Last() / Duration);
        return {2, Gesture.IndexOfByPredicate([Time](int32 End) { return End > Time; }), false};
    }
    const auto& Times = Ends(Track);
    const auto* Skill = IsSkillTrack(Track) ? &SkillClips[Track - 3] : nullptr;
    int32 Ms = Skill ? ClockMs - U.SkillStartMs : Track >= 2 ? AttackMs : ClockMs;
    if (Skill && (U.Fireball.Cell != INDEX_NONE || U.Mage.Slot) && Times.IsValidIndex(Fireball.ReleaseFrame))
    {
        // Fit the two staff gestures around the same simulation release, keeping all recovery poses.
        const int32 Release = Times[Fireball.ReleaseFrame - 1], Windup = Fireball.ReleaseTicks * BattleTime::Ms;
        const int32 Recovery = (Fireball.CastTicks - Fireball.ReleaseTicks) * BattleTime::Ms;
        Ms = Ms < Windup ? Ms * Release / Windup : Release + (Ms - Windup) * (Times.Last() - Release) / Recovery;
    }
    else if (Skill && U.BlizzardCell != INDEX_NONE)
    {
        // The preceding frame still has the staff behind the caster. Loop only the forward poses.
        const int32 Peak = FMath::Min(Dir == TEXT("archmage_v2") ? 11 : 8, Times.Num() - 1);
        const int32 Raise = (Times[Peak] + (Peak ? Times[Peak - 1] : 0)) / 2;
        const int32 Windup = FMath::Max(1, Blizzard.ReleaseTicks * BattleTime::Ms);
        const int32 Last = FMath::Min(Peak + 3, Times.Num() - 1);
        const float Sway = .5f - .5f * FMath::Cos((Ms - Windup) * (2 * PI / 840));
        Ms = Ms < Windup ? Ms * Raise / Windup : Raise + FMath::RoundToInt((Times[Last] - Raise - 1) * Sway);
        Ms = FMath::Clamp(Ms, 0, Times.Last() - 1);
    }
    if (Track < 2 || (Skill && U.LoopsSkill(*Skill)))
    {
        // One complete ground stride follows the distance travelled, including a mounted charge.
        Ms = Moving && !Flying ? FMath::Clamp(int32(Phase * Times.Last()), 0, Times.Last() - 1)
                               : FMath::Max(0, Ms) % Times.Last();
    }
    const int32 Index = Times.IndexOfByPredicate([Ms](int32 End) { return End > Ms; });
    return {Track, Index, Skill ? Skill->Finish || Id == 2004 : Track >= 2};
}

bool FBattleFrames::Load(const FString& Unit)
{
    Dir = Folder(Unit);
    FString Json, Name;
    FRow Set;
    int32 Size = 0;
    const FRow* Tracks = nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Pivot = nullptr;
    if (!FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("B") / Dir / TEXT("animation.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Set) || !Set ||
        !Set->TryGetStringField(TEXT("unit"), Name) || Name != Unit ||
        !Set->TryGetNumberField(TEXT("size"), Size) || Size != 137 ||
        !Set->TryGetNumberField(TEXT("density"), Density) || !(Density > 0 && Density <= 4) ||
        !Set->TryGetNumberField(TEXT("effectScale"), EffectScale) || !(EffectScale > 0) ||
        !Set->TryGetObjectField(TEXT("actions"), Tracks) || !*Tracks ||
        !Set->TryGetArrayField(TEXT("pivot"), Pivot) || Pivot->Num() != 2)
        return false;
    Actions = *Tracks;
    Foot = FVector2D((*Pivot)[0]->AsNumber(), (*Pivot)[1]->AsNumber());
    return true;
}

bool FBattleFrames::Read(const FString& Action, TArray<FMotionFrame>& Poses, TArray<int32>& Ends, int32* Impact) const
{
    const FRow* Clip = nullptr;
    const TArray<TSharedPtr<FJsonValue>> *Boxes = nullptr, *Times = nullptr, *Origin = nullptr;
    if (!Actions || !Actions->TryGetObjectField(Action, Clip) || !*Clip ||
        !(*Clip)->TryGetArrayField(TEXT("frameCropBoxes"), Boxes) ||
        !(*Clip)->TryGetArrayField(TEXT("durationMs"), Times) || Times->IsEmpty() || Times->Num() != Boxes->Num())
        return false;

    // A charge trail can shift the registration window without moving the feet.
    FVector2D Pivot = Foot;
    if ((*Clip)->TryGetArrayField(TEXT("canvasOrigin"), Origin))
    {
        if (Origin->Num() != 2)
            return false;
        Pivot -= FVector2D((*Origin)[0]->AsNumber(), (*Origin)[1]->AsNumber());
    }
    float Scale = Density;
    if ((*Clip)->HasField(TEXT("density")) && !(*Clip)->TryGetNumberField(TEXT("density"), Scale))
        return false;
    if (!(Scale > 0 && Scale <= 4))
        return false;
    const int32 Size = FMath::RoundToInt(137.f * Scale);
    const FString Path = Dir / Action;
    const FString Root = FPaths::ProjectContentDir() / TEXT("B");
    Poses.Reset(Times->Num());
    Ends.Reset(Times->Num());
    int32 End = 0;
    for (int32 I = 0; I < Times->Num(); ++I)
    {
        const TArray<TSharedPtr<FJsonValue>>* Box = nullptr;
        const int32 Duration = (*Times)[I]->AsNumber();
        if (Duration <= 0 || !(*Boxes)[I]->TryGetArray(Box) || Box->Num() != 4)
            return false;
        const FIntRect Bounds((*Box)[0]->AsNumber(), (*Box)[1]->AsNumber(), (*Box)[2]->AsNumber(), (*Box)[3]->AsNumber());
        const FString File = Path / FString::FromInt(I + 1);
        if (Bounds.Min.X < 0 || Bounds.Min.Y < 0 || Bounds.Max.X > Size || Bounds.Max.Y > Size ||
            Bounds.Width() <= 0 || Bounds.Height() <= 0 || !FPaths::FileExists(Root / (File + TEXT(".png"))))
            return false;
        // The PNG is already cropped. Translate the common pivot into local pixel coordinates.
        Poses.Add({File, FIntRect(0, 0, Bounds.Width(), Bounds.Height()),
                   Pivot * Scale - FVector2D(Bounds.Min), Scale, EffectScale});
        End += Duration;
        Ends.Add(End);
    }
    if (Impact)
    {
        int32 Hit = 0;
        if (!(*Clip)->TryGetNumberField(TEXT("hitFrame"), Hit) || !Ends.IsValidIndex(Hit - 1) ||
            !(*Clip)->TryGetNumberField(TEXT("hitTimeMs"), *Impact) || *Impact != (Hit > 1 ? Ends[Hit - 2] : 0))
            return false;
    }
    return true;
}

bool FBodyMotion::Load(const FString& UnitDir, const FString& Skin)
{
    FBattleFrames Set;
    return Set.Load(UnitDir / Skin) && Set.Read(TEXT("idle"), Poses[0], Ends[0]) &&
           Set.Read(TEXT("run"), Poses[1], Ends[1]) && Set.Read(TEXT("attack"), Poses[2], Ends[2], &ImpactMs);
}

bool FBodyMotion::Attacking(int32 AgeMs) const
{
    return AgeMs >= 0 && AgeMs < Ends[2].Last();
}

const FMotionFrame& FBodyMotion::Sample(bool Moving, int32 AgeMs, int32 LoopMs) const
{
    const int32 K = Attacking(AgeMs) ? 2 : Moving ? 1 : 0;
    const int32 Ms = K == 2 ? AgeMs : FMath::Max(0, LoopMs) % Ends[K].Last();
    const int32 Index = Ends[K].IndexOfByPredicate([Ms](int32 End) { return Ms < End; });
    return Poses[K][Index];
}
} // namespace ZGame
