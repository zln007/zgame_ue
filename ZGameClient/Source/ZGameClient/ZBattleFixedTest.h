#pragma once

#include "ZBattleFixed.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ZGame
{
inline bool FixedNear(FFixed Actual, FFixed Expected, FFixed Tolerance = 0)
{
    return FMath::Abs(Actual.Raw() - Expected.Raw()) <= Tolerance.Raw();
}

inline bool TestFixedEqual(FAutomationTestBase& Test, const TCHAR* What, FFixed Actual, FFixed Expected,
                           FFixed Tolerance = 0)
{
    if (FixedNear(Actual, Expected, Tolerance)) return true;
    Test.AddError(FString::Printf(TEXT("%s expected %.4f +/- %.4f, got %.4f"), What,
                                  double(Expected), double(Tolerance), double(Actual)));
    return false;
}
}
#endif
