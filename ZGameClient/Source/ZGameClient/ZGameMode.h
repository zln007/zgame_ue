#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZGameMode.generated.h"

UCLASS()
class AZGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AZGameMode();
    virtual void BeginPlay() override;
};
