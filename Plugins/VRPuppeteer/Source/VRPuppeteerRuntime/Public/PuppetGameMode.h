// VRPuppeteer — game mode for L_PuppetTest: spawns the puppeteer pawn.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PuppetGameMode.generated.h"

UCLASS(Blueprintable)
class VRPUPPETEERRUNTIME_API APuppetGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APuppetGameMode();
};
