#include "ZBattle.h"

namespace ZGame
{
static bool CanWeigh(const FBattle& Game, int32 Cell, const FJudgmentRules& Rules, const FSoldier& U)
{
    return U.Side != NeutralSide && U.HP > 0 && !U.Invincible(Game.Tick) && !U.BlocksHeal(Game.Tick) &&
           Game.Distance(Cell, U.Cell) <= Rules.Radius;
}

TPair<const FSoldier*, const FSoldier*> FBattle::JudgmentExtremes(int32 Cell, const FJudgmentRules& Rules,
                                                                 const FScaleTrial* Trial) const
{
    const auto Nearer = [&](const FSoldier& A, const FSoldier& B)
    {
        const int32 DA = Distance(Cell, A.Cell), DB = Distance(Cell, B.Cell);
        return DA != DB ? DA < DB : A.Cell != B.Cell ? A.Cell < B.Cell : A.Serial < B.Serial;
    };
    const auto Ratio = [&](const FSoldier& U) { return U.HP / MaxHP(U); };
    const auto Eligible = [&](const FSoldier& U)
    {
        return CanWeigh(*this, Cell, Rules, U) && (!Trial || !Trial->Judged.Contains(U.Serial));
    };
    const auto Pick = [&](const FSoldier*& Best, const FSoldier& U, bool WantHigh)
    {
        if (!Best || (Ratio(U) == Ratio(*Best) ? Nearer(U, *Best) :
            WantHigh ? Ratio(U) > Ratio(*Best) : Ratio(U) < Ratio(*Best))) Best = &U;
    };

    if (!Rules.ReplayGap)
    {
        // The second pass excludes the first pick, including when every ratio is tied.
        const FSoldier *Lowest = nullptr, *Highest = nullptr;
        for (const auto& U : Army)
            if (Eligible(U)) Pick(Lowest, U, false);
        for (const auto& U : Army)
            if (&U != Lowest && Eligible(U)) Pick(Highest, U, true);
        return {Lowest, Highest};
    }

    // Archived 101–104 games used team-indexed slots and a minimum difference.
    const FSoldier* Low[2] = {};
    const FSoldier* High[2] = {};
    for (const auto& U : Army)
    {
        if (!Eligible(U)) continue;
        Pick(Low[U.Side], U, false);
        Pick(High[U.Side], U, true);
    }
    if (!Low[0] || !Low[1]) return {nullptr, nullptr};
    const int64 D0 = FMath::Abs((Ratio(*Low[0]) - Ratio(*High[1])).Raw());
    const int64 D1 = FMath::Abs((Ratio(*Low[1]) - Ratio(*High[0])).Raw());
    if (FMath::Max(D0, D1) < FFixed::Percent(Rules.ReplayGap).Raw()) return {nullptr, nullptr};
    if (D1 > D0 || (D1 == D0 && Nearer(*Low[1], *Low[0]))) return {High[0], Low[1]};
    return {Low[0], High[1]};
}

void FBattle::ResolveJudgments()
{
    ScaleTrials.RemoveAll([&](const FScaleTrial& Trial) { return !Soldier(Trial.Caster); });
    for (auto& Trial : ScaleTrials)
    {
        auto& Judge = *Army.FindByPredicate([&](const FSoldier& U) { return U.Serial == Trial.Caster; });
        const auto& Rules = Cards[Judge.Card].Judgment;
        const int32 Age = Tick - Judge.AI.Born;
        const bool SelectNow = Age >= Rules.First && (Age - Rules.First) % Rules.Interval == 0;
        if (!SelectNow && Trial.Release == INDEX_NONE) continue;

        if (Trial.Release != INDEX_NONE)
        {
            // Keep the original two serials through the warning, independent of team or changes in HP.
            FSoldier* Pair[2] = {};
            for (auto& U : Army)
            {
                const int32 Slot = U.Serial == Trial.Targets[0] ? 0 : U.Serial == Trial.Targets[1] ? 1 : INDEX_NONE;
                if (Slot < 0 || !CanWeigh(*this, Judge.Cell, Rules, U)) continue;
                if (Rules.ReplayGap ? U.Side != Slot : U.PossessedAt >= Trial.Release - Rules.Windup) continue;
                Pair[Slot] = &U;
            }
            if (Pair[0] && Pair[1])
            {
                if (Tick < Trial.Release) continue;
                auto& A = *Pair[0];
                auto& B = *Pair[1];
                const FFixed HPA = A.HP, HPB = B.HP, MaxA = MaxHP(A), MaxB = MaxHP(B);
                if (!Rules.ReplayGap || FMath::Abs((HPA / MaxA - HPB / MaxB).Raw()) >= FFixed::Percent(Rules.ReplayGap).Raw())
                {
                    // Direct reassignment: no damage, healing, ward consumption or death triggers.
                    A.HP = FMath::Clamp(HPB * MaxA / MaxB, FFixed(1), MaxA);
                    B.HP = FMath::Clamp(HPA * MaxB / MaxA, FFixed(1), MaxB);
                    A.RevealHealth(Tick);
                    B.RevealHealth(Tick);
                    Trial.Judged.Add(A.Serial);
                    Trial.Judged.Add(B.Serial);
                    Trial.LastExchange = Tick;
                }
            }
            Trial.Release = Trial.Targets[0] = Trial.Targets[1] = INDEX_NONE;
            continue;
        }
        if (Judge.ExpiresAt >= 0 && Tick + Rules.Windup >= Judge.ExpiresAt) continue;
        const auto Pair = JudgmentExtremes(Judge.Cell, Rules, &Trial);
        if (!Pair.Key || !Pair.Value) continue;
        Trial.Targets[0] = Pair.Key->Serial;
        Trial.Targets[1] = Pair.Value->Serial;
        Trial.Release = Tick + Rules.Windup;
        Judge.PlaySkill(5, Tick);
    }
}
}
