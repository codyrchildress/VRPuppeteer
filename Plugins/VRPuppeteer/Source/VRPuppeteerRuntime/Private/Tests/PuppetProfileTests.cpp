// Mapping shaping and button behaviours, the profile stack (chord overlays with blend times and a
// consumed channel), mapping targets, system bindings, the wrist menu and transform mappings. No project content.
// Run: -ExecCmds="Automation RunTests VRPuppeteer; Quit"

#include "Misc/AutomationTest.h"

#include "PuppetComponent.h"
#include "PuppetGrabPoint.h"
#include "PuppetInputComponent.h"
#include "PuppetMapping.h"
#include "PuppetProfile.h"
#include "PuppetProfileSubsystem.h"
#include "PuppetScriptedInputSource.h"
#include "PuppetWristMenuComponent.h"
#include "PuppeteerHandsComponent.h"

#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetMappingShapingTest, "VRPuppeteer.Profile.Shaping", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetMappingShapingTest::RunTest(const FString& Parameters)
{
	const float Dt = 1.f / 60.f;
	{
		FPuppetMapping M;
		M.Deadzone = 0.1f;
		M.InputMin = -1.f;
		M.InputMax = 1.f;
		M.OutputMin = -2.f;
		M.OutputMax = 2.f;
		TestEqual(TEXT("deadzone: 0.05 counts as 0 -> middle of the output"), FPuppetMappingMath::Shape(M, 0.05f), 0.f);
		TestEqual(TEXT("remap: 0.5 of -1..1 -> 1 of -2..2"), FPuppetMappingMath::Shape(M, 0.5f), 1.f);
		TestEqual(TEXT("remap clamps"), FPuppetMappingMath::Shape(M, 3.f), 2.f);
		M.bInvert = true;
		TestEqual(TEXT("invert"), FPuppetMappingMath::Shape(M, 0.5f), -1.f);
		FPuppetMapping Rev;
		Rev.InputMin = 0.f;
		Rev.InputMax = -1.f;
		TestEqual(TEXT("reversed input range: -0.5 -> 0.5"), FPuppetMappingMath::Shape(Rev, -0.5f), 0.5f);
		TestEqual(TEXT("reversed input range: +0.5 -> 0"), FPuppetMappingMath::Shape(Rev, 0.5f), 0.f);
	}
	TestEqual(TEXT("Max"), FPuppetMappingMath::CombineSources(EPuppetSourceOp::Max, 0.3f, 0.8f), 0.8f);
	TestEqual(TEXT("Sum"), FPuppetMappingMath::CombineSources(EPuppetSourceOp::Sum, 0.3f, 0.5f), 0.8f);
	TestEqual(TEXT("Difference"), FPuppetMappingMath::CombineSources(EPuppetSourceOp::Difference, 0.3f, 0.5f), -0.2f);

	// Analog with return to rest when the source goes idle.
	{
		FPuppetMapping M;
		M.ReturnTime = 0.5f; // full range per 0.5 s
		FPuppetMappingState S;
		TestEqual(TEXT("analog follows"), FPuppetMappingMath::StepFloat(M, S, 0.8f, true, Dt), 0.8f);
		const float AfterOne = FPuppetMappingMath::StepFloat(M, S, 0.8f, false, Dt);
		TestTrue(FString::Printf(TEXT("idle: starts returning (%.3f)"), AfterOne), AfterOne < 0.8f && AfterOne > 0.7f);
		float V = AfterOne;
		for (int32 I = 0; I < 30; ++I) { V = FPuppetMappingMath::StepFloat(M, S, 0.8f, false, Dt); }
		TestEqual(TEXT("idle: settled to rest within ReturnTime"), V, 0.f);
	}
	// Momentary.
	{
		FPuppetMapping M;
		M.Button = EPuppetButtonBehavior::Momentary;
		FPuppetMappingState S;
		TestEqual(TEXT("momentary: pressed -> 1"), FPuppetMappingMath::StepFloat(M, S, 0.9f, true, Dt), 1.f);
		TestEqual(TEXT("momentary: released -> rest"), FPuppetMappingMath::StepFloat(M, S, 0.1f, true, Dt), 0.f);
	}
	// Toggle.
	{
		FPuppetMapping M;
		M.Button = EPuppetButtonBehavior::Toggle;
		FPuppetMappingState S;
		TestEqual(TEXT("toggle: first press on"), FPuppetMappingMath::StepFloat(M, S, 1.f, true, Dt), 1.f);
		TestEqual(TEXT("toggle: stays on when released"), FPuppetMappingMath::StepFloat(M, S, 0.f, true, Dt), 1.f);
		TestEqual(TEXT("toggle: second press turns it off"), FPuppetMappingMath::StepFloat(M, S, 1.f, true, Dt), 0.f);
		TestEqual(TEXT("toggle: stays off when released"), FPuppetMappingMath::StepFloat(M, S, 0.f, true, Dt), 0.f);
	}
	// Pulse (a blink): one press -> 1 for PulseHoldTime, then back to rest over ReturnTime, even while held.
	{
		FPuppetMapping M;
		M.Button = EPuppetButtonBehavior::Pulse;
		M.PulseHoldTime = 0.1f;
		M.ReturnTime = 0.1f;
		FPuppetMappingState S;
		TestEqual(TEXT("pulse: fires on press"), FPuppetMappingMath::StepFloat(M, S, 1.f, true, Dt), 1.f);
		int32 FramesAtOne = 1, FramesToRest = 0;
		float V = 1.f;
		for (int32 I = 0; I < 60 && V > 0.f; ++I)
		{
			V = FPuppetMappingMath::StepFloat(M, S, 1.f, true, Dt); // still held: no second pulse
			(V >= 1.f ? FramesAtOne : FramesToRest)++;
		}
		TestTrue(FString::Printf(TEXT("pulse: held at 1 for ~0.1 s (%d frames)"), FramesAtOne), FramesAtOne >= 6 && FramesAtOne <= 8);
		TestTrue(FString::Printf(TEXT("pulse: back to rest in ~0.1 s (%d frames)"), FramesToRest), FramesToRest >= 5 && FramesToRest <= 8);
		TestEqual(TEXT("pulse: held button doesn't re-fire"), FPuppetMappingMath::StepFloat(M, S, 1.f, true, Dt), 0.f);
		FPuppetMappingMath::StepFloat(M, S, 0.f, true, Dt);
		TestEqual(TEXT("pulse: a new press fires again"), FPuppetMappingMath::StepFloat(M, S, 1.f, true, Dt), 1.f);
	}
	// One Euro: steady input converges; jitter is reduced.
	{
		FPuppetMapping M;
		M.SmoothingMinCutoff = 1.f;
		M.SmoothingBeta = 0.f;
		FPuppetMappingState S;
		float V = 0.f;
		FPuppetMappingMath::StepFloat(M, S, 0.f, true, Dt);
		for (int32 I = 0; I < 180; ++I) { V = FPuppetMappingMath::StepFloat(M, S, 1.f, true, Dt); }
		TestTrue(FString::Printf(TEXT("smoothing converges (%.3f)"), V), V > 0.99f);
		float MaxDev = 0.f;
		for (int32 I = 0; I < 120; ++I)
		{
			V = FPuppetMappingMath::StepFloat(M, S, (I % 2) ? 1.1f : 0.9f, true, Dt);
			MaxDev = FMath::Max(MaxDev, FMath::Abs(V - 1.f));
		}
		TestTrue(FString::Printf(TEXT("smoothing (1 Hz cutoff): +-0.1 jitter at 30 Hz at least halved (%.3f)"), MaxDev), MaxDev < 0.06f);
	}
	// Blend modes.
	TestEqual(TEXT("override, half weight"), FPuppetMappingMath::Blend(EPuppetMappingBlend::Override, true, 0.8f, 0.2f, 0.5f, 0.f), 0.5f);
	TestEqual(TEXT("additive"), FPuppetMappingMath::Blend(EPuppetMappingBlend::Additive, true, 0.5f, 0.4f, 0.5f, 0.f), 0.7f);
	TestEqual(TEXT("multiply"), FPuppetMappingMath::Blend(EPuppetMappingBlend::Multiply, true, 0.8f, 0.5f, 1.f, 0.f), 0.4f);
	TestEqual(TEXT("override with nothing below starts from rest"), FPuppetMappingMath::Blend(EPuppetMappingBlend::Override, false, 0.f, 1.f, 0.25f, 0.f), 0.25f);
	return true;
}

namespace PuppetProfileTest
{
	struct FRig
	{
		UWorld* World = nullptr;
		UPuppetScriptedInputSource* Script = nullptr;
		UPuppetInputComponent* Input = nullptr;
		UPuppeteerHandsComponent* Hands = nullptr;
		UPuppetProfileSubsystem* Profiles = nullptr;
		AActor* Puppeteer = nullptr;

		void Step(int32 Count = 1)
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
		}
		void Destroy()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	FRig MakeRig(const TCHAR* Name, bool bWithMenu = false, bool bMonitor = false)
	{
		FRig R;
		R.World = UWorld::CreateWorld(EWorldType::Game, false, Name);
		FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
		Context.SetCurrentWorld(R.World);
		R.World->InitializeActorsForPlay(FURL());
		R.World->BeginPlay();
		R.World->GetWorldSettings()->NotifyBeginPlay();

		R.Profiles = R.World->GetSubsystem<UPuppetProfileSubsystem>();
		UPuppetSystemProfile* System = NewObject<UPuppetSystemProfile>(GetTransientPackage());
		System->ProfileFolder.Empty();
		R.Profiles->SetSystemProfile(System);

		R.Puppeteer = R.World->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(R.Puppeteer, TEXT("Root"));
		R.Puppeteer->SetRootComponent(Root);
		Root->RegisterComponent();
		R.Input = NewObject<UPuppetInputComponent>(R.Puppeteer, TEXT("Input"));
		R.Script = NewObject<UPuppetScriptedInputSource>(R.Input, TEXT("Script"));
		if (bMonitor)
		{
			// Monitor mode: a camera at the origin looking +X; the stage hangs in front of it.
			UCameraComponent* Camera = NewObject<UCameraComponent>(R.Puppeteer, TEXT("Camera"));
			Camera->SetupAttachment(Root);
			Camera->RegisterComponent();
			R.Input->FrontEnd = EPuppetFrontEnd::Monitor;
			R.Input->MonitorSources = { R.Script };
		}
		else
		{
			R.Input->FrontEnd = EPuppetFrontEnd::VR;
			R.Input->VRSources = { R.Script };
		}
		R.Input->bLogSessionSummary = false;
		R.Input->RegisterComponent();
		R.Hands = NewObject<UPuppeteerHandsComponent>(R.Puppeteer, TEXT("Hands"));
		R.Hands->bDrawGrabDebug = false;
		R.Hands->RegisterComponent();
		if (bWithMenu)
		{
			UPuppetWristMenuComponent* Menu = NewObject<UPuppetWristMenuComponent>(R.Puppeteer, TEXT("WristMenu"));
			Menu->SetupAttachment(Root);
			Menu->RegisterComponent();
		}
		R.Script->Left.bTracked = R.Script->Right.bTracked = true;
		return R;
	}

	/** A rig-free puppet whose resolved frame is read back through GetLastFrame. */
	UPuppetComponent* MakePuppet(UWorld* World, const FVector& Location, const TCHAR* Name)
	{
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location));
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorLocation(Location);
		UPuppetComponent* Puppet = NewObject<UPuppetComponent>(Actor, TEXT("Puppet"));
		Puppet->Driver = nullptr;
		Puppet->LatencyContract = NAME_None;
		Puppet->RegisterComponent();
		UPuppetGrabPoint* Point = NewObject<UPuppetGrabPoint>(Actor, TEXT("GrabRoot"));
		Point->bIsRoot = true;
		Point->SetupAttachment(Root);
		Point->RegisterComponent();
		return Puppet;
	}

	FPuppetMapping Map(const TCHAR* Source, const TCHAR* Target, EPuppetTargetPuppet Puppet = EPuppetTargetPuppet::Primary)
	{
		FPuppetMapping M;
		M.SourceA = Source;
		M.TargetControl = Target;
		M.TargetPuppet = Puppet;
		return M;
	}

	float Value(const UPuppetComponent* Puppet, FName Contract)
	{
		const float* V = Puppet->GetLastFrame().Floats.Find(Contract);
		return V ? *V : -999.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetProfileStackTest, "VRPuppeteer.Profile.Stack", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetProfileStackTest::RunTest(const FString& Parameters)
{
	using namespace PuppetProfileTest;
	FRig R = MakeRig(TEXT("PuppetStackTestWorld"));
	UPuppetComponent* A = MakePuppet(R.World, FVector(200, 0, 0), TEXT("PuppetA"));
	UPuppetComponent* B = MakePuppet(R.World, FVector(200, 300, 0), TEXT("PuppetB"));

	// Base: R.Trigger -> Jaw; L.B -> Custom_Base (to see whether the base sees the chord button).
	UPuppetProfile* Overlay = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestOverlay"));
	Overlay->bOverlayOnly = true;
	{
		FPuppetMapping Quiet = Map(TEXT("R.Trigger"), TEXT("Jaw"));
		Quiet.OutputMax = 0.2f; // the overlay damps the jaw to 20%
		Overlay->Mappings.Add(Quiet);
		FPuppetMapping Extra = Map(TEXT("R.A"), TEXT("Custom_Overlay"));
		Overlay->Mappings.Add(Extra);
	}
	UPuppetProfile* Base = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestBase"));
	Base->Mappings.Add(Map(TEXT("R.Trigger"), TEXT("Jaw")));
	{
		FPuppetMapping SeesB = Map(TEXT("L.B"), TEXT("Custom_Base"));
		SeesB.Button = EPuppetButtonBehavior::Momentary;
		Base->Mappings.Add(SeesB);
	}
	FPuppetChord& Chord = Base->Chords.AddDefaulted_GetRef();
	Chord.HoldChannel = TEXT("L.B");
	Chord.Overlay = Overlay;
	Chord.BlendInTime = 0.2f;
	Chord.BlendOutTime = 0.3f;
	R.Profiles->SetBaseProfile(Base, TEXT("test"));

	R.Script->Right.Trigger = 0.7f;
	R.Step(2);
	TestEqual(TEXT("base: jaw follows the trigger"), Value(A, TEXT("Jaw")), 0.7f);
	TestEqual(TEXT("nothing grabbed yet: Primary drives every puppet"), Value(B, TEXT("Jaw")), 0.7f);

	// Momentary L.B without the chord would read 1; check the base sees it before any chord exists... then hold it.
	R.Script->Left.B.bPressed = true;
	R.Step();
	TestEqual(TEXT("chord pushes the overlay"), R.Profiles->GetStack().Num(), 2);
	TestEqual(TEXT("chord button is consumed: the base never sees L.B"), Value(A, TEXT("Custom_Base")), 0.f);
	const float WeightAfterOne = R.Profiles->GetStack().Num() > 1 ? R.Profiles->GetStack()[1].Weight : -1.f;
	TestTrue(FString::Printf(TEXT("overlay blends in (weight %.3f after one frame of 0.2 s)"), WeightAfterOne), WeightAfterOne > 0.05f && WeightAfterOne < 0.15f);
	const float JawBlending = Value(A, TEXT("Jaw"));
	TestTrue(FString::Printf(TEXT("jaw mid-blend between 0.7 and 0.14 (%.3f)"), JawBlending), JawBlending < 0.7f && JawBlending > 0.14f);
	R.Step(12);
	TestEqual(TEXT("overlay fully in after 0.2 s"), R.Profiles->GetStack()[1].Weight, 1.f);
	TestEqual(TEXT("overlay overrides the jaw (0.7 x 0.2)"), Value(A, TEXT("Jaw")), 0.14f, 0.001f);
	R.Script->Right.A.bPressed = true;
	R.Step();
	TestEqual(TEXT("overlay's own mapping works"), Value(A, TEXT("Custom_Overlay")), 1.f);
	R.Script->Right.A.bPressed = false;
	AddInfo(TEXT("stack while held: ") + R.Profiles->DescribeStack());

	// Release: blends out over 0.3 s, then leaves the stack; the base sees L.B again only when it's pressed again.
	R.Script->Left.B.bPressed = false;
	R.Step();
	TestTrue(TEXT("released: still in the stack, blending out"), R.Profiles->GetStack().Num() == 2 && R.Profiles->GetStack()[1].Weight < 1.f);
	R.Step(18);
	TestEqual(TEXT("blended out after 0.3 s and popped"), R.Profiles->GetStack().Num(), 1);
	TestEqual(TEXT("jaw back to the base's 0.7"), Value(A, TEXT("Jaw")), 0.7f, 0.001f);
	TestEqual(TEXT("one chord push counted"), R.Profiles->GetChordPushCount(), 1);

	// Targets: grab A with the right hand -> Primary is A; B's jaw settles to rest and stops being written.
	R.Script->Right.Pose = FTransform(FVector(200, 0, 5));
	R.Script->Right.GripValue = 0.f;
	R.Step();
	R.Script->Right.GripValue = 1.f;
	R.Step(2);
	TestTrue(TEXT("right hand owns A"), R.Hands->GetOwnedPuppet(1) == A);
	TestEqual(TEXT("Primary: A's jaw still driven"), Value(A, TEXT("Jaw")), 0.7f, 0.001f);
	TestTrue(TEXT("Primary: B no longer gets the jaw"), Value(B, TEXT("Jaw")) == 0.f || Value(B, TEXT("Jaw")) == -999.f);

	// OwnedByLeft / OwnedByRight.
	UPuppetProfile* Dialogue = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestDialogue"));
	Dialogue->Mappings.Add(Map(TEXT("L.Trigger"), TEXT("Jaw"), EPuppetTargetPuppet::OwnedByLeft));
	Dialogue->Mappings.Add(Map(TEXT("R.Trigger"), TEXT("Jaw"), EPuppetTargetPuppet::OwnedByRight));
	R.Profiles->SetBaseProfile(Dialogue, TEXT("test"));
	R.Script->Left.Pose = FTransform(FVector(200, 300, 5));
	R.Script->Left.GripValue = 0.f;
	R.Step();
	R.Script->Left.GripValue = 1.f;
	R.Script->Left.Trigger = 0.3f;
	R.Script->Right.Trigger = 0.9f;
	R.Step(2);
	TestTrue(TEXT("left hand owns B"), R.Hands->GetOwnedPuppet(0) == B);
	TestEqual(TEXT("OwnedByRight: A's jaw = right trigger"), Value(A, TEXT("Jaw")), 0.9f, 0.001f);
	TestEqual(TEXT("OwnedByLeft: B's jaw = left trigger"), Value(B, TEXT("Jaw")), 0.3f, 0.001f);

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetSystemBindingsTest, "VRPuppeteer.Profile.System", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetSystemBindingsTest::RunTest(const FString& Parameters)
{
	using namespace PuppetProfileTest;
	FRig R = MakeRig(TEXT("PuppetSystemTestWorld"), true);
	UPuppetComponent* A = MakePuppet(R.World, FVector(200, 0, 0), TEXT("PuppetA"));
	UPuppetProfile* P1 = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("ProfileOne"));
	P1->DisplayName = FText::FromString(TEXT("One"));
	P1->Mappings.Add(Map(TEXT("R.Trigger"), TEXT("Jaw")));
	P1->Mappings.Add(Map(TEXT("L.Thumbstick.Click"), TEXT("Custom_Click")));
	UPuppetProfile* P2 = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("ProfileTwo"));
	P2->DisplayName = FText::FromString(TEXT("Two"));
	R.Profiles->SetBaseProfile(P1, TEXT("test"));
	// The menu lists the subsystem's available profiles; give it these two.
	R.Profiles->SetAvailableProfiles({ P1, P2 });

	// A short click opens nothing; it isn't a profile input either (system channel).
	R.Script->Left.ThumbstickClick.bPressed = true;
	R.Step(5);
	TestFalse(TEXT("short press: menu not open yet"), R.Profiles->IsMenuHeld());
	TestEqual(TEXT("system channel never reaches profiles"), Value(A, TEXT("Custom_Click")), 0.f);
	R.Step(25);
	TestTrue(TEXT("long press (0.4 s): menu open"), R.Profiles->IsMenuHeld());

	// Wrist menu: items above the left hand; point the right laser at "Two" and pull the trigger.
	UPuppetWristMenuComponent* Menu = R.Puppeteer->FindComponentByClass<UPuppetWristMenuComponent>();
	R.Script->Left.Pose = FTransform(FVector(0, 0, 100));
	R.Script->Head.bTracked = true;
	R.Script->Head.Pose = FTransform(FVector(-100, 0, 150));
	R.Step();
	TestTrue(TEXT("wrist menu is open"), Menu && Menu->IsOpen());
	const TArray<FString> Labels = Menu ? Menu->GetItemLabels() : TArray<FString>();
	AddInfo(TEXT("menu items: ") + FString::Join(Labels, TEXT(" | ")));
	const int32 Two = Labels.IndexOfByPredicate([](const FString& L) { return L.TrimStart() == TEXT("Two"); });
	TestTrue(TEXT("menu lists profile Two"), Two != INDEX_NONE);
	TestFalse(TEXT("VR: picks with the laser"), Menu->IsPickingByHand());
	const FVector TwoCenter = Menu->GetItemCenter(Two);
	AddInfo(FString::Printf(TEXT("item Two's text centre: %s"), *TwoCenter.ToString()));
	R.Script->Right.Pose = FTransform(FRotator::ZeroRotator, FVector(-50, TwoCenter.Y, TwoCenter.Z));
	R.Script->Right.Trigger = 0.f;
	R.Step();
	TestEqual(TEXT("laser hovers Two"), Menu->GetHoveredItem(), Two);
	R.Script->Right.Trigger = 1.f;
	R.Step();
	TestTrue(TEXT("trigger picks Two as the base profile"), R.Profiles->GetBaseProfile() == P2);
	R.Profiles->SetBaseProfile(P1, TEXT("test"));
	R.Step();
	TestEqual(TEXT("while the menu is open the trigger doesn't reach the jaw"), Value(A, TEXT("Jaw")), 0.f);
	R.Script->Right.Trigger = 0.f;
	R.Script->Left.ThumbstickClick.bPressed = false;
	R.Step(2);
	TestFalse(TEXT("release: menu closed"), Menu->IsOpen());
	R.Script->Right.Trigger = 0.6f;
	R.Step();
	TestEqual(TEXT("menu closed: trigger reaches the jaw again"), Value(A, TEXT("Jaw")), 0.6f, 0.001f);

	// Recentre: both stick clicks together, once per press. Record is no longer on them.
	const int32 RecentresBefore = R.Profiles->GetRecenterCount();
	R.Script->Left.ThumbstickClick.bPressed = R.Script->Right.ThumbstickClick.bPressed = true;
	R.Step(3);
	TestEqual(TEXT("both stick clicks: recentre"), R.Profiles->GetRecenterCount(), RecentresBefore + 1);
	R.Step(40);
	TestTrue(TEXT("holding them doesn't recentre again, doesn't open the menu, doesn't record"),
		R.Profiles->GetRecenterCount() == RecentresBefore + 1 && !R.Profiles->IsMenuHeld() && !R.Profiles->IsRecording());
	R.Script->Left.ThumbstickClick.bPressed = R.Script->Right.ThumbstickClick.bPressed = false;
	R.Step();
	R.Script->Left.ThumbstickClick.bPressed = R.Script->Right.ThumbstickClick.bPressed = true;
	R.Step();
	TestEqual(TEXT("second press: recentre again"), R.Profiles->GetRecenterCount(), RecentresBefore + 2);
	R.Script->Left.ThumbstickClick.bPressed = R.Script->Right.ThumbstickClick.bPressed = false;
	R.Step();

	// Record: unbound by default; a bound pair still toggles it once per press.
	UPuppetSystemProfile* System = const_cast<UPuppetSystemProfile*>(R.Profiles->GetSystemProfile());
	System->RecordChannelA = TEXT("L.A");
	System->RecordChannelB = TEXT("R.A");
	R.Script->Left.A.bPressed = R.Script->Right.A.bPressed = true;
	R.Step(3);
	TestTrue(TEXT("bound record pair: record on"), R.Profiles->IsRecording());
	R.Script->Left.A.bPressed = R.Script->Right.A.bPressed = false;
	R.Step();
	R.Script->Left.A.bPressed = R.Script->Right.A.bPressed = true;
	R.Step();
	TestFalse(TEXT("second press: record off"), R.Profiles->IsRecording());
	R.Script->Left.A.bPressed = R.Script->Right.A.bPressed = false;
	R.Step();

	// A pushed stick + click is not a system press (camera-mode boost).
	R.Script->Left.Thumbstick = FVector2D(0, 1);
	R.Script->Left.ThumbstickClick.bPressed = true;
	R.Step(40);
	TestFalse(TEXT("pushed stick + long click: no menu"), R.Profiles->IsMenuHeld());

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetWristMenuMonitorTest, "VRPuppeteer.Profile.WristMenuMonitor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetWristMenuMonitorTest::RunTest(const FString& Parameters)
{
	// Monitor mode: the menu is scaled by the stage scale, and the right hand picks the item it covers on screen,
	// whatever way its laser points.
	using namespace PuppetProfileTest;
	FRig R = MakeRig(TEXT("PuppetMenuMonitorTestWorld"), true, true);
	UPuppetProfile* P1 = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("MonitorOne"));
	P1->DisplayName = FText::FromString(TEXT("One"));
	UPuppetProfile* P2 = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("MonitorTwo"));
	P2->DisplayName = FText::FromString(TEXT("Two"));
	R.Profiles->SetAvailableProfiles({ P1, P2 });
	R.Profiles->SetBaseProfile(P1, TEXT("test"));

	// Hands side by side at the desk: the first frame anchors the stage on them (facing +X).
	R.Script->Left.Pose = FTransform(FVector(0, -10, 0));
	R.Script->Right.Pose = FTransform(FVector(0, 10, 0));
	R.Step();
	TestTrue(TEXT("monitor stage anchored"), R.Input->IsUsingMonitorStage());

	R.Script->Left.ThumbstickClick.bPressed = true;
	R.Step(30);
	UPuppetWristMenuComponent* Menu = R.Puppeteer->FindComponentByClass<UPuppetWristMenuComponent>();
	TestTrue(TEXT("menu open"), Menu && Menu->IsOpen());
	if (!Menu || !Menu->IsOpen())
	{
		R.Destroy();
		return true;
	}
	TestTrue(TEXT("monitor: picks with the hand"), Menu->IsPickingByHand());
	const TArray<FString> Labels = Menu->GetItemLabels();
	const int32 Two = Labels.IndexOfByPredicate([](const FString& L) { return L.TrimStart() == TEXT("Two"); });
	TestTrue(TEXT("menu lists Two"), Two != INDEX_NONE);
	TestEqual(TEXT("nothing hovered with the hand away from the menu"), Menu->GetHoveredItem(), (int32)INDEX_NONE);

	// Put the right hand on the camera ray through Two's text, nearer the camera than the menu, laser pointing ahead.
	const FVector Camera = FVector::ZeroVector;
	const FVector Target = Menu->GetItemCenter(Two);
	const FVector HandWorld = Camera + (Target - Camera) * 0.85f;
	const FTransform StageToWorld = R.Input->GetStageToWorld();
	const FVector Tracking = StageToWorld.InverseTransformPosition(HandWorld) / R.Input->MonitorStage.Scale;
	AddInfo(FString::Printf(TEXT("Two at %s; right hand world %s (desk %s)"), *Target.ToString(), *HandWorld.ToString(), *Tracking.ToString()));
	R.Script->Right.Pose = FTransform(FRotator(0, 0, 0), Tracking);
	R.Step();
	TestEqual(TEXT("the hand covering Two on screen hovers it"), Menu->GetHoveredItem(), Two);
	R.Script->Right.Trigger = 1.f;
	R.Step();
	TestTrue(TEXT("trigger picks Two"), R.Profiles->GetBaseProfile() == P2);

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetHoldPoseTest, "VRPuppeteer.Profile.HoldPose", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetHoldPoseTest::RunTest(const FString& Parameters)
{
	// The face holds its pose. Brows: rate (push moves, release holds). Mouth: follows the thumb, holds on lift.
	// Both stay after the overlay is released; a solo right stick click (or the menu) eases them back; the recentre pair
	// (both stick clicks) does not.
	using namespace PuppetProfileTest;
	FRig R = MakeRig(TEXT("PuppetHoldPoseTestWorld"));
	UPuppetComponent* A = MakePuppet(R.World, FVector(200, 0, 0), TEXT("PuppetA"));
	UPuppetProfile* Face = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("HoldFace"));
	Face->bOverlayOnly = true;
	Face->ResetPoseChannel = TEXT("R.Thumbstick.Click");
	{
		FPuppetMapping Brow = Map(TEXT("R.Thumbstick.Y"), TEXT("Brow_L"));
		Brow.InputMin = -1.f;
		Brow.OutputMin = -1.f;
		Brow.Deadzone = 0.15f;
		Brow.Drive = EPuppetMappingDrive::Rate;
		Brow.RateTime = 0.6f;
		Brow.bHoldPose = true;
		Face->Mappings.Add(Brow);
		FPuppetMapping Smile = Map(TEXT("R.Trackpad.Y"), TEXT("Mouth_Smile"));
		Smile.InputMin = -1.f;
		Smile.OutputMin = -1.f;
		Smile.ActiveWhile = TEXT("R.Trackpad.Touch");
		Smile.bHoldPose = true;
		Face->Mappings.Add(Smile);
	}
	UPuppetProfile* Base = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("HoldBase"));
	Base->Mappings.Add(Map(TEXT("R.Trigger"), TEXT("Jaw")));
	FPuppetChord& Chord = Base->Chords.AddDefaulted_GetRef();
	Chord.HoldChannel = TEXT("L.B");
	Chord.Overlay = Face;
	R.Profiles->SetBaseProfile(Base, TEXT("test"));
	R.Step(2);

	// A held contract that has settled back to rest stops being sent (the rig keeps its last value, rest): read as 0.
	auto Sent = [&](const TCHAR* Contract) { const float V = Value(A, Contract); return V == -999.f ? 0.f : V; };
	auto Brow = [&]() { return Sent(TEXT("Brow_L")); };
	auto Smile = [&]() { return Sent(TEXT("Mouth_Smile")); };

	// Hold L.B; push the stick up for 0.3 s: the brows rise about halfway (a full push covers 0..1 in 0.6 s).
	R.Script->Left.B.bPressed = true;
	R.Step(15);
	R.Script->Right.Thumbstick = FVector2D(0, 1);
	R.Step(18);
	const float Raised = Brow();
	TestTrue(FString::Printf(TEXT("rate: 0.3 s of full push raises the brows about halfway (%.3f)"), Raised), Raised > 0.4f && Raised < 0.6f);
	R.Script->Right.Thumbstick = FVector2D::ZeroVector;
	R.Step(10);
	TestEqual(TEXT("rate: stick released, the brows stay"), Brow(), Raised, 0.01f);

	// Trackpad: follows the thumb while touching; lifting holds.
	R.Script->Right.bTrackpadTouched = true;
	R.Script->Right.Trackpad = FVector2D(0, 0.6);
	R.Step(2);
	TestEqual(TEXT("gate: the smile follows the thumb"), Smile(), 0.6f, 0.01f);
	R.Script->Right.bTrackpadTouched = false;
	R.Script->Right.Trackpad = FVector2D::ZeroVector;
	R.Step(5);
	TestEqual(TEXT("gate: thumb lifted, the smile stays"), Smile(), 0.6f, 0.01f);

	// Release L.B: the overlay blends out and leaves; the pose stays, without dipping on the way.
	R.Script->Left.B.bPressed = false;
	float MinBrow = 10.f;
	for (int32 I = 0; I < 30; ++I)
	{
		R.Step();
		MinBrow = FMath::Min(MinBrow, Brow());
	}
	TestEqual(TEXT("overlay gone"), R.Profiles->GetStack().Num(), 1);
	TestTrue(FString::Printf(TEXT("pose held through the blend-out (lowest %.3f of %.3f)"), MinBrow, Raised), MinBrow > Raised - 0.01f);
	TestEqual(TEXT("brows still held with the overlay off"), Brow(), Raised, 0.01f);
	TestEqual(TEXT("smile still held with the overlay off"), Smile(), 0.6f, 0.01f);
	R.Script->Right.Thumbstick = FVector2D(0, 1);
	R.Step(10);
	TestEqual(TEXT("overlay off: the stick no longer moves the brows"), Brow(), Raised, 0.01f);
	R.Script->Right.Thumbstick = FVector2D::ZeroVector;

	// Back on: still where it was (no jump), and the recentre pair doesn't reset the face.
	R.Script->Left.B.bPressed = true;
	R.Step(15);
	TestEqual(TEXT("overlay back on: brows where they were"), Brow(), Raised, 0.01f);
	const int32 Resets = R.Profiles->GetPoseResetCount();
	const int32 Recentres = R.Profiles->GetRecenterCount();
	R.Script->Left.ThumbstickClick.bPressed = R.Script->Right.ThumbstickClick.bPressed = true;
	R.Step(3);
	R.Script->Left.ThumbstickClick.bPressed = R.Script->Right.ThumbstickClick.bPressed = false;
	R.Step(20);
	TestEqual(TEXT("both stick clicks recentre"), R.Profiles->GetRecenterCount(), Recentres + 1);
	TestEqual(TEXT("both stick clicks don't reset the face"), R.Profiles->GetPoseResetCount(), Resets);
	TestEqual(TEXT("brows untouched by the recentre"), Brow(), Raised, 0.01f);

	// A right stick click on its own (B held): the face eases back to neutral (0.25 s).
	R.Script->Right.ThumbstickClick.bPressed = true;
	R.Step(3);
	R.Script->Right.ThumbstickClick.bPressed = false;
	R.Step(2);
	TestEqual(TEXT("solo right stick click: a pose reset"), R.Profiles->GetPoseResetCount(), Resets + 1);
	const float Easing = Brow();
	TestTrue(FString::Printf(TEXT("reset eases rather than snaps (%.3f)"), Easing), Easing > 0.05f && Easing < Raised);
	R.Step(20);
	TestEqual(TEXT("reset: brows at neutral"), Brow(), 0.f, 0.01f);
	TestEqual(TEXT("reset: smile at neutral"), Smile(), 0.f, 0.01f);

	// Menu reset with the overlay off, then the overlay back on: no old pose coming back.
	R.Script->Right.Thumbstick = FVector2D(0, 1);
	R.Step(18);
	R.Script->Right.Thumbstick = FVector2D::ZeroVector;
	R.Script->Left.B.bPressed = false;
	R.Step(30);
	TestTrue(FString::Printf(TEXT("posed again (%.3f)"), Brow()), Brow() > 0.3f);
	R.Profiles->ResetPoses(true);
	R.Step(30);
	TestEqual(TEXT("menu reset with the overlay off: neutral"), Brow(), 0.f, 0.01f);
	R.Script->Left.B.bPressed = true;
	float MaxAfter = 0.f;
	for (int32 I = 0; I < 15; ++I)
	{
		R.Step();
		MaxAfter = FMath::Max(MaxAfter, FMath::Abs(Brow()));
	}
	TestTrue(FString::Printf(TEXT("overlay back on after a reset: the old pose doesn't return (max %.3f)"), MaxAfter), MaxAfter < 0.01f);

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetTransformMappingTest, "VRPuppeteer.Profile.Transform", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetTransformMappingTest::RunTest(const FString& Parameters)
{
	using namespace PuppetProfileTest;
	FRig R = MakeRig(TEXT("PuppetTransformTestWorld"));
	UPuppetComponent* A = MakePuppet(R.World, FVector(200, 0, 0), TEXT("PuppetA"));
	UPuppetProfile* Body = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestBodyPose"));
	Body->LeftGrab.GrabChannel.Empty();
	Body->RightGrab.GrabChannel.Empty();
	FPuppetMapping Arm = Map(TEXT("L.Pose"), TEXT("Arm_L_IK"));
	Arm.Space = EPuppetTransformSpace::PuppetLocal;
	Body->Mappings.Add(Arm);
	FPuppetMapping Half = Map(TEXT("R.Pose"), TEXT("Arm_R_IK"));
	Half.Space = EPuppetTransformSpace::PuppetLocal;
	Half.Scale = 0.5f;
	Half.bLocationZ = false;
	Body->Mappings.Add(Half);
	R.Profiles->SetBaseProfile(Body, TEXT("test"));

	R.Script->Left.Pose = FTransform(FVector(100, 50, 100));
	R.Script->Right.Pose = FTransform(FVector(100, -50, 100));
	R.Step(2);
	const FTransform* L0 = A->GetLastFrame().Transforms.Find(TEXT("Arm_L_IK"));
	const FTransform* R0 = A->GetLastFrame().Transforms.Find(TEXT("Arm_R_IK"));
	TestTrue(TEXT("arm contracts are sent"), L0 && R0);
	if (L0 && R0)
	{
		const FVector StartL = L0->GetLocation(), StartR = R0->GetLocation();
		R.Script->Left.Pose = FTransform(FVector(110, 50, 120));
		R.Script->Right.Pose = FTransform(FVector(110, -50, 120));
		R.Step();
		const FVector MovedL = A->GetLastFrame().Transforms.FindRef(TEXT("Arm_L_IK")).GetLocation() - StartL;
		const FVector MovedR = A->GetLastFrame().Transforms.FindRef(TEXT("Arm_R_IK")).GetLocation() - StartR;
		TestTrue(FString::Printf(TEXT("PuppetLocal: the arm target moves with the hand (%s)"), *MovedL.ToString()), MovedL.Equals(FVector(10, 0, 20), 0.01));
		TestTrue(FString::Printf(TEXT("scale 0.5, Z masked out (%s)"), *MovedR.ToString()), MovedR.Equals(FVector(5, 0, 0), 0.01));
	}
	R.Destroy();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
