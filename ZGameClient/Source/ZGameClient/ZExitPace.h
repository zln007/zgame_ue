#pragma once

#include "ZBattleTime.h"

namespace ZGame
{
// The first cell is a real march reservation. Only the action inside the
// building is timed. From the threshold onwards the simulation owns progress.
struct FCampMarch
{
    static constexpr int32 ContactMs(int32 Id)
    {
        switch (Id)
        {
        case 1001: case 1002: case 1003: case 1004: case 2005: return 290;
        case 1005: return 240;
        case 1006: case 2007: return 200;
        case 1007: case 2006: return 350;
        case 1008: case 2003: case 2004: return 315;
        case 2001: return 410;
        case 2002: return 485;
        case 2010: return 720;
        default: return 0;
        }
    }
    static constexpr int32 ReadyTicks(int32 Id)
    {
        return (ContactMs(Id) + BattleTime::Ms - 1) / BattleTime::Ms;
    }
};
}
