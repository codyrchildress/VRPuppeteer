// Recording a take (raw input, stage path, stack, resolved puppet frames) and re-performing it
// through a different profile. Rig-free puppet; nothing is saved (the recorder's save is off).
// Run: -ExecCmds="Automation RunTests VRPuppeteer; Quit"

#include "Misc/AutomationTest.h"

#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetInputComponent.h"
#include "PuppetProfile.h"
#include "PuppetProfileSubsystem.h"
#include "PuppetScriptedInputSource.h"
#include "PuppetTake.h"
#include "PuppetTakeRecorder.h"
#include "PuppeteerHandsComponent.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetTakeRecordReperformTest, "VRPuppeteer.Take.RecordReperform", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetTakeRecordReperformTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PuppetTakeTestWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	auto Step = [World](int32 Count = 1)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			const float Dt = 1.f / 60.f;
			++GFrameCounter;
			FApp::SetCurrentTime(FApp::GetCurrentTime() + Dt);
			FCoreDelegates::OnBeginFrame.Broadcast();
			FTSTicker::GetCoreTicker().Tick(Dt);
			World->Tick(LEVELTICK_All, Dt);
			FCoreDelegates::OnEndFrame.Broadcast();
		}
	};
	UPuppetProfileSubsystem* Profiles = World->GetSubsystem<UPuppetProfileSubsystem>();
	UPuppetSystemProfile* System = NewObject<UPuppetSystemProfile>(GetTransientPackage());
	System->ProfileFolder.Empty();
	Profiles->SetSystemProfile(System);
	UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(World);
	if (!TestNotNull(TEXT("the take recorder exists in a game world"), Recorder))
	{
		return false;
	}
	Recorder->SetSaveTakes(false);

	// The puppeteer: VR front end, scripted source, hands.
	AActor* Puppeteer = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Puppeteer, TEXT("Root"));
	Puppeteer->SetRootComponent(Root);
	Root->RegisterComponent();
	UPuppetInputComponent* Input = NewObject<UPuppetInputComponent>(Puppeteer, TEXT("Input"));
	UPuppetScriptedInputSource* Script = NewObject<UPuppetScriptedInputSource>(Input, TEXT("Script"));
	Input->FrontEnd = EPuppetFrontEnd::VR;
	Input->VRSources = { Script };
	Input->bLogSessionSummary = false;
	Input->RegisterComponent();
	UPuppeteerHandsComponent* Hands = NewObject<UPuppeteerHandsComponent>(Puppeteer, TEXT("Hands"));
	Hands->bDrawGrabDebug = false;
	Hands->RegisterComponent();
	Script->Left.bTracked = Script->Right.bTracked = true;
	Script->Left.Pose = FTransform(FVector(-500, -50, 100));
	Script->Right.Pose = FTransform(FVector(-500, 50, 100));

	// One rig-free puppet with a Jaw binding.
	const FTransform Start(FRotator(0, 90, 0), FVector(200, 0, 0));
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), Start);
	USceneComponent* PRoot = NewObject<USceneComponent>(Actor, TEXT("Root"));
	Actor->SetRootComponent(PRoot);
	PRoot->RegisterComponent();
	Actor->SetActorTransform(Start);
	UPuppetDefinition* Definition = NewObject<UPuppetDefinition>(GetTransientPackage());
	FPuppetControlBinding& Jaw = Definition->Controls.AddDefaulted_GetRef();
	Jaw.ContractName = TEXT("Jaw");
	Jaw.RigControl = TEXT("Jaw");
	UPuppetComponent* Puppet = NewObject<UPuppetComponent>(Actor, TEXT("Puppet"));
	Puppet->Driver = nullptr;
	Puppet->LatencyContract = NAME_None;
	Puppet->Definition = Definition;
	Puppet->RegisterComponent();

	// Two profiles: A opens the jaw fully with the trigger, B only halfway.
	auto MakeProfile = [](const TCHAR* Name, float JawMax)
	{
		UPuppetProfile* P = NewObject<UPuppetProfile>(GetTransientPackage(), Name);
		P->Eyes.bAutoBlink = false;
		P->Eyes.SaccadeAmount = 0.f;
		FPuppetMapping& M = P->Mappings.AddDefaulted_GetRef();
		M.SourceA = TEXT("R.Trigger");
		M.TargetControl = TEXT("Jaw");
		M.OutputMax = JawMax;
		return P;
	};
	UPuppetProfile* A = MakeProfile(TEXT("TakeProfileA"), 1.f);
	UPuppetProfile* B = MakeProfile(TEXT("TakeProfileB"), 0.5f);
	Profiles->SetBaseProfile(A, TEXT("test"));
	Step(3);

	// Record: the trigger ramps 0 -> 1 over a second, then holds.
	Profiles->ToggleRecord();
	TestTrue(TEXT("the record toggle starts a take"), Recorder->IsRecording());
	TestTrue(TEXT("take name Take_<date>"), Recorder->GetTakeName().StartsWith(TEXT("Take_")));
	TArray<float> Triggers;
	for (int32 I = 0; I < 90; ++I)
	{
		Script->Right.Trigger = FMath::Min(1.f, I / 60.f);
		Triggers.Add(Script->Right.Trigger);
		Step();
	}
	Profiles->ToggleRecord();
	UPuppetTakeAsset* Take = Recorder->GetLastTake();
	TestFalse(TEXT("the toggle stops it"), Recorder->IsRecording());
	if (!TestNotNull(TEXT("a take was made"), Take))
	{
		return false;
	}
	TestEqual(TEXT("one input frame per tick"), Take->InputFrames.Num(), 90);
	TestEqual(TEXT("a stage and a view per input frame"), Take->StageToWorld.Num() + Take->View.Num(), 180);
	TestTrue(FString::Printf(TEXT("duration about 1.5 s (%.2f)"), Take->Duration), FMath::IsNearlyEqual(Take->Duration, 1.483, 0.03));
	TestTrue(TEXT("input times rise"), Take->InputTimes.Num() == 90 && Take->InputTimes[89] > Take->InputTimes[0]);
	TestTrue(TEXT("the stack is recorded (Profile A)"), Take->Stack.Num() >= 1 && Take->Stack[0].BaseProfile.Get() == A);
	TestEqual(TEXT("one puppet track"), Take->Puppets.Num(), 1);
	if (Take->Puppets.Num() == 1)
	{
		const FPuppetTakePuppetTrack& Track = Take->Puppets[0];
		TestEqual(TEXT("a puppet frame per tick"), Track.Frames.Num(), 90);
		TestEqual(TEXT("the track names the actor"), Track.ActorLabel, Actor->GetActorNameOrLabel());
		TestTrue(TEXT("the actor transform is recorded"), Track.Frames.Num() > 0 && Track.Frames[0].ActorTransform.Equals(Start, 0.01f));
		TestEqual(TEXT("the jaw is recorded, fully open at the end"), Track.Frames.Num() ? Track.Frames.Last().Floats.FindRef(TEXT("Jaw")) : -1.f, 1.f, 0.01f);
		TestEqual(TEXT("squash is recorded (neutral)"), Track.Frames.Num() ? Track.Frames.Last().Squash : -1.f, 1.f, 0.001f);
	}

	// Re-perform through B: the puppet starts where the take did, the hardware is ignored, the trigger replays.
	Actor->SetActorLocation(FVector(900, 900, 0));
	Script->Right.Trigger = 0.f; // ignored during the replay
	TestTrue(TEXT("re-perform starts"), Recorder->StartReperform(Take, B));
	TestTrue(TEXT("the replay is running"), Input->IsReplaying());
	TestTrue(TEXT("the system bindings are suspended"), Profiles->AreSystemBindingsSuspended());
	TestEqual(TEXT("the base is B"), Profiles->GetBaseProfile(), B);
	TestTrue(TEXT("the puppet is back where the take started"), Actor->GetActorTransform().Equals(Start, 0.01f));
	TestTrue(TEXT("re-perform records a new take"), Recorder->IsRecording() && Recorder->GetTakeName().StartsWith(Take->TakeName + TEXT("_re_")));
	float MaxJaw = 0.f;
	int32 Ticks = 0;
	for (; Ticks < 200 && Input->IsReplaying(); ++Ticks)
	{
		Step();
		MaxJaw = FMath::Max(MaxJaw, Puppet->GetLastFrame().Floats.FindRef(TEXT("Jaw")));
	}
	TestFalse(TEXT("the replay ends by itself"), Input->IsReplaying());
	TestTrue(FString::Printf(TEXT("it lasts as long as the take (%d ticks)"), Ticks), Ticks >= 88 && Ticks <= 92);
	TestFalse(TEXT("the system bindings are back"), Profiles->AreSystemBindingsSuspended());
	TestFalse(TEXT("recording stopped with the replay"), Recorder->IsRecording() || Profiles->IsRecording());
	TestTrue(FString::Printf(TEXT("through B the jaw opens only halfway (max %.2f)"), MaxJaw), FMath::IsNearlyEqual(MaxJaw, 0.5f, 0.02f));
	UPuppetTakeAsset* Re = Recorder->GetLastTake();
	if (TestTrue(TEXT("the re-performed take was made"), Re && Re != Take))
	{
		TestEqual(TEXT("it names its source"), Re->SourceTake, Take->TakeName);
		TestTrue(TEXT("it names the profile"), Re->ReperformProfile.Contains(TEXT("TakeProfileB")));
		int32 Same = 0;
		for (int32 I = 0; I < FMath::Min(Re->InputFrames.Num(), Take->InputFrames.Num()); ++I)
		{
			const int32 J = Take->FindInputFrame(Re->InputTimes[I]);
			Same += FMath::IsNearlyEqual(Re->InputFrames[I].Right.Trigger, Take->InputFrames[J].Right.Trigger, 1e-4f) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("its input is the take's input (%d of %d frames match)"), Same, Re->InputFrames.Num()), Same >= Re->InputFrames.Num() - 1 && Re->InputFrames.Num() >= 88);
		TestTrue(TEXT("its jaw track reaches 0.5"), Re->Puppets.Num() == 1 && FMath::IsNearlyEqual(Re->Puppets[0].Frames.Last().Floats.FindRef(TEXT("Jaw")), 0.5f, 0.02f));
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
