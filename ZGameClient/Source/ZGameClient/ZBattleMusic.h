#pragma once

#include "CoreMinimal.h"

class AActor;
class UAudioComponent;

namespace ZGame
{
// One local music voice per HUD, independent of the unit mixer and simulation speed.
class FBattleMusic
{
  public:
    void Update(AActor& Owner, bool InProgress, bool Paused);
    void UpdateTrack(AActor& Owner, const TCHAR* EventKey, bool Paused = false);
    void PlayResult(AActor& Owner, bool bVictory);
    void Stop();

  private:
    void StopMusic();
    void StopResult();

    TWeakObjectPtr<UAudioComponent> Player;
    TWeakObjectPtr<UAudioComponent> ResultPlayer;
    bool Requested = false;
};
}
