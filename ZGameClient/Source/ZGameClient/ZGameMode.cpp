#include "ZGameMode.h"
#include "ZBattleHUD.h"

AZGameMode::AZGameMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = AZBattleHUD::StaticClass();
}
