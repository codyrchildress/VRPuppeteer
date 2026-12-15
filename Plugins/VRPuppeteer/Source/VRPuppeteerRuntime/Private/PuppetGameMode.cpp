#include "PuppetGameMode.h"

#include "PuppeteerPawn.h"

APuppetGameMode::APuppetGameMode()
{
	DefaultPawnClass = APuppeteerPawn::StaticClass();
}
