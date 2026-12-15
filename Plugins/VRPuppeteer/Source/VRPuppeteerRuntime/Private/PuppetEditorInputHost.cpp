#include "PuppetEditorInputHost.h"

#include "PuppetComponent.h"
#include "PuppetInputComponent.h"

#include "Components/TextRenderComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"

APuppetEditorInputHost::APuppetEditorInputHost()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bIsEditorOnlyActor = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	PuppetInput = CreateDefaultSubobject<UPuppetInputComponent>(TEXT("PuppetInput"));
	PuppetInput->FrontEnd = EPuppetFrontEnd::Monitor;
	PuppetInput->bRunInPlay = false;
	PuppetInput->bRunInEditor = true;
	// Raw Index keys from the editor module's read-only key tap; not Enhanced Input's editor subsystem.
	PuppetInput->DefaultMonitorButtonSourceClass = FSoftClassPath(TEXT("/Script/VRPuppeteerEditor.PuppetEditorKeyInputSource"));

	Readout = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Readout"));
	Readout->SetupAttachment(Root);
	Readout->SetHorizontalAlignment(EHTA_Left);
	Readout->SetVerticalAlignment(EVRTA_TextTop);
	Readout->SetWorldSize(4.f);
	Readout->SetTextRenderColor(FColor(220, 255, 220));
	Readout->SetCastShadow(false);
	Readout->SetText(FText::FromString(TEXT("VRPuppeteer editor input host\n(launch the editor with -xrtrackingonly)")));
}

void APuppetEditorInputHost::Recenter()
{
	PuppetInput->Recenter();
}

void APuppetEditorInputHost::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const UWorld* World = GetWorld();
	const bool bEditor = World && World->WorldType == EWorldType::Editor;
	Readout->SetVisibility(bShowReadout && bEditor);
	if (bEditor && bDrawHands && PuppetInput->IsRunning())
	{
		const FTransform StageToWorld = PuppetInput->GetStageToWorld();
		for (const FPuppetHandState* Hand : { &PuppetInput->GetCurrentFrame().Left, &PuppetInput->GetCurrentFrame().Right })
		{
			if (Hand->bTracked)
			{
				const FTransform HandWorld = Hand->Pose * StageToWorld;
				DrawDebugSphere(GetWorld(), HandWorld.GetLocation(), 6.f, 12, FColor::Green, false, -1.f, 0, 0.4f);
				DrawDebugCoordinateSystem(GetWorld(), HandWorld.GetLocation(), HandWorld.Rotator(), 10.f, false, -1.f, 0, 0.6f);
			}
		}
	}
	if (!bShowReadout || !bEditor)
	{
		return;
	}

	ReadoutTimer += DeltaSeconds;
	if (ReadoutTimer < ReadoutRefreshInterval)
	{
		return;
	}
	ReadoutTimer = 0.f;

	FString Text = PuppetInput->IsRunning() ? PuppetInput->GetDebugText() : FString(TEXT("Editor input host: input not running\n"));
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (const UPuppetComponent* Puppet = It->FindComponentByClass<UPuppetComponent>())
		{
			Text += Puppet->GetDebugText() + TEXT("\n");
		}
	}
	Readout->SetText(FText::FromString(Text));
}
