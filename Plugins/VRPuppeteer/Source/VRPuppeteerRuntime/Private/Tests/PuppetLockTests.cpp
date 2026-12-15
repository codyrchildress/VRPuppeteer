// Lock on (lock, follow without the grip, slip, unlock, lock from a distance, a profile without
// locking), the iPhone face given to puppets one by one (the FaceLive target: give, take and hold, swap, pass, reset,
// the automatic blink per puppet, listeners looking at the speaker, the global Face Capture overlay kept out), and a
// take that starts locked on and face-live being re-performed the same way. Rig-free puppets; no phone.
// Run: -ExecCmds="Automation RunTests VRPuppeteer.Lock; Quit"

#include "Misc/AutomationTest.h"

#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetGrabPoint.h"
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

namespace PuppetLockTest
{
	struct FRig
	{
		UWorld* World = nullptr;
		UPuppetInputComponent* Input = nullptr;
		UPuppetScriptedInputSource* Script = nullptr;
		UPuppetProfileSubsystem* Profiles = nullptr;
		UPuppetSystemProfile* System = nullptr;
		UPuppeteerHandsComponent* Hands = nullptr;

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

	FRig MakeRig(const TCHAR* Name)
	{
		FRig R;
		R.World = UWorld::CreateWorld(EWorldType::Game, false, Name);
		FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
		Context.SetCurrentWorld(R.World);
		R.World->InitializeActorsForPlay(FURL());
		R.World->BeginPlay();
		R.World->GetWorldSettings()->NotifyBeginPlay();

		R.Profiles = R.World->GetSubsystem<UPuppetProfileSubsystem>();
		R.System = NewObject<UPuppetSystemProfile>(GetTransientPackage());
		R.System->ProfileFolder.Empty();
		R.Profiles->SetSystemProfile(R.System);

		AActor* Puppeteer = R.World->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Puppeteer, TEXT("Root"));
		Puppeteer->SetRootComponent(Root);
		Root->RegisterComponent();
		R.Input = NewObject<UPuppetInputComponent>(Puppeteer, TEXT("Input"));
		R.Script = NewObject<UPuppetScriptedInputSource>(R.Input, TEXT("Script"));
		R.Input->FrontEnd = EPuppetFrontEnd::VR;
		R.Input->VRSources = { R.Script };
		R.Input->DefaultFaceSourceClass.Reset(); // the scripted source supplies the face
		R.Input->bLogSessionSummary = false;
		R.Input->RegisterComponent();
		R.Hands = NewObject<UPuppeteerHandsComponent>(Puppeteer, TEXT("Hands"));
		R.Hands->bDrawGrabDebug = false;
		R.Hands->RegisterComponent();
		R.Script->Left.bTracked = R.Script->Right.bTracked = true;
		R.Script->Left.Pose = FTransform(FVector(-500, -50, 100));
		R.Script->Right.Pose = FTransform(FVector(-500, 50, 100));
		return R;
	}

	/** A rig-free puppet with a root grab point at its feet. */
	UPuppetComponent* MakePuppet(UWorld* World, const FVector& Location, const TCHAR* Name, UPuppetDefinition* Definition = nullptr, float ForwardYaw = 90.f)
	{
		FActorSpawnParameters Params;
		Params.Name = FName(Name);
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location), Params);
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorLocation(Location);
		UPuppetComponent* Puppet = NewObject<UPuppetComponent>(Actor, TEXT("Puppet"));
		Puppet->Driver = nullptr;
		Puppet->Definition = Definition;
		Puppet->LatencyContract = NAME_None;
		Puppet->ForwardYaw = ForwardYaw;
		Puppet->RegisterComponent();
		UPuppetGrabPoint* RootPoint = NewObject<UPuppetGrabPoint>(Actor, TEXT("GrabRoot"));
		RootPoint->bIsRoot = true;
		RootPoint->SetupAttachment(Root);
		RootPoint->RegisterComponent();
		return Puppet;
	}

	FPuppetMapping Map(const TCHAR* Source, const TCHAR* Target, EPuppetTargetPuppet Puppet = EPuppetTargetPuppet::Primary, bool bHold = false)
	{
		FPuppetMapping M;
		M.SourceA = Source;
		M.TargetControl = Target;
		M.TargetPuppet = Puppet;
		M.bHoldPose = bHold;
		M.ReturnTime = 0.1f;
		return M;
	}

	float Value(const UPuppetComponent* Puppet, FName Contract)
	{
		const float* V = Puppet->GetLastFrame().Floats.Find(Contract);
		return V ? *V : -999.f;
	}

	FVector Loc(const UPuppetComponent* Puppet) { return Puppet->GetOwner()->GetActorLocation(); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetLockSessionTest, "VRPuppeteer.Lock.Session", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetLockSessionTest::RunTest(const FString& Parameters)
{
	using namespace PuppetLockTest;
	FRig R = MakeRig(TEXT("PuppetLockTestWorld"));
	UPuppetComponent* A = MakePuppet(R.World, FVector(200, 0, 0), TEXT("LockPuppetA"));
	UPuppetComponent* B = MakePuppet(R.World, FVector(200, 300, 0), TEXT("LockPuppetB"));

	UPuppetProfile* Locking = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("LockProfile"));
	Locking->Release = EPuppetReleaseBehavior::HoverInPlace;
	for (FPuppetGrabSettings* G : { &Locking->LeftGrab, &Locking->RightGrab })
	{
		G->ModifierChannel.Empty();
	}
	Locking->LeftGrab.LockChannel = TEXT("L.GripForce");
	Locking->RightGrab.LockChannel = TEXT("R.GripForce");
	R.Profiles->SetBaseProfile(Locking, TEXT("test"));
	auto Near = [](const FVector& V, const FVector& Expected) { return V.Equals(Expected, 0.5); };
	FPuppetHandState& Right = R.Script->Right;

	// 1. Grab A by its root, squeeze hard: locked.
	Right.Pose = FTransform(FVector(200, 0, 5));
	R.Step();
	Right.GripValue = 1.f;
	R.Step();
	TestEqual(TEXT("grip: the right hand holds A's root"), A->GetRootHolder(), 1);
	TestFalse(TEXT("grip alone doesn't lock"), R.Hands->IsLocked(1));
	Right.GripForce = 0.8f;
	R.Step();
	TestTrue(TEXT("squeeze hard: locked on"), R.Hands->IsLocked(1));

	// 2. Let go of the grip entirely: A still follows the hand.
	Right.GripForce = 0.f;
	Right.GripValue = 0.f;
	R.Step();
	TestEqual(TEXT("grip open: A is still held"), A->GetRootHolder(), 1);
	Right.Pose = FTransform(FVector(250, 0, 5));
	R.Step();
	TestTrue(TEXT("locked: A follows the open hand"), Near(Loc(A), FVector(250, 0, 0)));

	// 3. Slip: close the grip, move the hand: A stays. Open it, move: A follows from there.
	Right.GripValue = 1.f;
	R.Step();
	Right.Pose = FTransform(FVector(280, 0, 5));
	R.Step();
	TestTrue(TEXT("slip: A stays while the closed hand moves"), Near(Loc(A), FVector(250, 0, 0)));
	AddInfo(R.Hands->GetDebugText());
	Right.GripValue = 0.f;
	R.Step();
	Right.Pose = FTransform(FVector(290, 0, 5));
	R.Step();
	TestTrue(TEXT("after the slip: A follows the hand's moves from where it was (250 + 10)"), Near(Loc(A), FVector(260, 0, 0)));
	TestTrue(TEXT("after the slip: still locked"), R.Hands->IsLocked(1));

	// 4. Unlock: grip, squeeze hard. Still held while the grip is closed (and follows again), dropped when it opens.
	Right.GripValue = 1.f;
	R.Step();
	Right.GripForce = 0.8f;
	R.Step();
	TestFalse(TEXT("squeeze hard again: unlocked"), R.Hands->IsLocked(1));
	TestEqual(TEXT("unlocked with the grip closed: still held"), A->GetRootHolder(), 1);
	Right.Pose = FTransform(FVector(300, 0, 5));
	R.Step();
	TestTrue(TEXT("unlocked, held: A follows (no slip)"), Near(Loc(A), FVector(270, 0, 0)));
	Right.GripForce = 0.f;
	Right.GripValue = 0.f;
	R.Step();
	TestEqual(TEXT("grip open after unlocking: A is let go"), A->GetRootHolder(), (int32)INDEX_NONE);

	// 5. Lock from a distance: 4 m from B, pointing at it, squeeze hard with nothing held.
	const FVector BRoot = Loc(B);
	Right.Pose = FTransform(FQuat::Identity, BRoot + FVector(-400, 0, 0));
	R.Step();
	Right.GripForce = 0.8f;
	R.Step();
	TestTrue(TEXT("point and squeeze hard: locked on to B by the laser"), R.Hands->IsLocked(1) && B->GetRootHolder() == 1);
	Right.GripForce = 0.f;
	R.Step();
	Right.Pose.SetLocation(BRoot + FVector(-400, 40, 0));
	R.Step();
	TestTrue(TEXT("B follows from 4 m, with no grip held"), Near(Loc(B), BRoot + FVector(0, 40, 0)));
	TestTrue(TEXT("the right hand owns B"), R.Hands->GetOwnedPuppet(1) == B);

	// 6. A base without locking: the lock comes off, and with the grip open B is let go.
	UPuppetProfile* Plain = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("NoLockProfile"));
	Plain->Release = EPuppetReleaseBehavior::HoverInPlace;
	R.Profiles->SetBaseProfile(Plain, TEXT("test"));
	R.Step();
	TestFalse(TEXT("a base without locking unlocks"), R.Hands->IsLocked(1));
	TestEqual(TEXT("... and lets B go (the grip is open)"), B->GetRootHolder(), (int32)INDEX_NONE);

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetFaceLiveTest, "VRPuppeteer.Lock.FaceLive", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetFaceLiveTest::RunTest(const FString& Parameters)
{
	using namespace PuppetLockTest;
	FRig R = MakeRig(TEXT("PuppetFaceLiveTestWorld"));

	// Bound lids so the automatic blink runs (every 0.1 s, to see it quickly).
	UPuppetDefinition* Definition = NewObject<UPuppetDefinition>(GetTransientPackage(), TEXT("FaceLiveDefinition"));
	for (const TCHAR* Lid : { TEXT("Blink_L"), TEXT("Blink_R") })
	{
		FPuppetControlBinding& Binding = Definition->Controls.AddDefaulted_GetRef();
		Binding.ContractName = Lid;
		Binding.RigControl = Lid;
	}
	// A faces +Y (toward B), B faces -Y (toward A).
	UPuppetComponent* A = MakePuppet(R.World, FVector(200, 0, 0), TEXT("FacePuppetA"), Definition, 90.f);
	UPuppetComponent* B = MakePuppet(R.World, FVector(200, 300, 0), TEXT("FacePuppetB"), Definition, -90.f);

	// The global Face Capture auto overlay, to the primary puppet: a lock-on base keeps it out.
	UPuppetProfile* Global = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("GlobalFaceCapture"));
	Global->bOverlayOnly = true;
	Global->Mappings.Add(Map(TEXT("Face.JawOpen"), TEXT("Custom_GlobalFace")));
	FPuppetChord& Auto = R.System->AutoOverlays.AddDefaulted_GetRef();
	Auto.HoldChannel = TEXT("Face.Tracked");
	Auto.Overlay = Global;
	Auto.BlendInTime = Auto.BlendOutTime = 0.f;

	// Face Live: the phone drives FaceLive puppets. The brow holds; the jaw and lid don't.
	UPuppetProfile* FaceLive = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestFaceLive"));
	FaceLive->bOverlayOnly = true;
	FaceLive->bSuppressAutoBlink = true;
	FaceLive->Mappings.Add(Map(TEXT("Face.JawOpen"), TEXT("Jaw"), EPuppetTargetPuppet::FaceLive));
	FaceLive->Mappings.Add(Map(TEXT("Face.BrowInnerUp"), TEXT("Brow_Inner_L"), EPuppetTargetPuppet::FaceLive, true));
	FaceLive->Mappings.Add(Map(TEXT("Face.EyeBlinkLeft"), TEXT("Blink_L"), EPuppetTargetPuppet::FaceLive));

	UPuppetProfile* Duo = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestDuo"));
	Duo->bSuppressAutoOverlays = true;
	Duo->FaceBlendTime = 0.1f;
	Duo->Release = EPuppetReleaseBehavior::HoverInPlace;
	Duo->Eyes.Target = EPuppetEyeTarget::Speaker;
	Duo->Eyes.SaccadeAmount = 0.f;
	Duo->Eyes.AutoBlinkInterval = FVector2D(0.1, 0.1);
	Duo->Eyes.AutoBlinkDuration = 0.1f;
	Duo->LeftGrab.ModifierChannel.Empty();
	Duo->RightGrab.ModifierChannel.Empty();
	Duo->LeftGrab.FaceToggleChannel = TEXT("L.B");
	Duo->RightGrab.FaceToggleChannel = TEXT("R.B");
	Duo->RightGrab.ResetFaceChannel = TEXT("R.A");
	Duo->Mappings.Add(Map(TEXT("L.Trigger"), TEXT("Jaw"), EPuppetTargetPuppet::OwnedByLeft));
	Duo->Mappings.Add(Map(TEXT("R.Trigger"), TEXT("Jaw"), EPuppetTargetPuppet::OwnedByRight));
	FPuppetChord& FaceChord = Duo->Chords.AddDefaulted_GetRef();
	FaceChord.HoldChannel = TEXT("Face.Tracked");
	FaceChord.Overlay = FaceLive;
	FaceChord.BlendInTime = FaceChord.BlendOutTime = 0.f;
	R.Profiles->SetBaseProfile(Duo, TEXT("test"));

	FPuppetHandState& Left = R.Script->Left;
	FPuppetHandState& Right = R.Script->Right;
	auto Grab = [&](FPuppetHandState& Hand, const FVector& At)
	{
		Hand.Pose = FTransform(At);
		R.Step();
		Hand.GripValue = 1.f;
		R.Step();
		Hand.GripValue = 0.f; // let go (it hovers); the hand keeps owning it
		R.Step();
	};
	auto Tap = [&](bool bLeft, bool bRight)
	{
		Left.B.bPressed = bLeft;
		Right.B.bPressed = bRight;
		R.Step();
		Left.B.bPressed = Right.B.bPressed = false;
		R.Step();
	};
	Grab(Right, FVector(200, 0, 5));
	Grab(Left, FVector(200, 300, 5));
	TestTrue(TEXT("each hand owns its own puppet"), R.Hands->GetOwnedPuppet(1) == A && R.Hands->GetOwnedPuppet(0) == B);

	// 1. The phone sees a face; nobody's face is live yet: the triggers have the jaws, the global overlay stays out.
	Right.Trigger = 0.3f;
	Left.Trigger = 0.f;
	R.Script->Face.bTracked = true;
	R.Script->Face.Set(EPuppetFaceCurve::JawOpen, 0.5f);
	R.Script->Face.Set(EPuppetFaceCurve::BrowInnerUp, 0.8f);
	R.Step(3);
	TestFalse(TEXT("the global Face Capture auto overlay is kept out"), R.Profiles->GetStack().ContainsByPredicate([](const FPuppetStackLayer& L) { return L.bAuto; }));
	TestEqual(TEXT("the base's own face chord pushed Face Live"), R.Profiles->GetStack().Num(), 2);
	TestEqual(TEXT("nobody live: A's jaw is the right trigger"), Value(A, TEXT("Jaw")), 0.3f, 0.001f);
	TestEqual(TEXT("nobody live: no brow on A"), Value(A, TEXT("Brow_Inner_L")), -999.f);

	// 2. R.B gives A the face.
	Tap(false, true);
	R.Step(8);
	TestTrue(TEXT("R.B: A's face is live"), A->IsFaceLive() && A->GetFaceLiveWeight() == 1.f);
	TestEqual(TEXT("live: the phone has A's jaw"), Value(A, TEXT("Jaw")), 0.5f, 0.001f);
	TestEqual(TEXT("live: the phone has A's brow"), Value(A, TEXT("Brow_Inner_L")), 0.8f, 0.001f);
	TestEqual(TEXT("B is untouched: its jaw is the left trigger"), Value(B, TEXT("Jaw")), 0.f, 0.001f);
	TestFalse(TEXT("B has no brow"), B->GetLastFrame().Floats.Contains(TEXT("Brow_Inner_L")));
	float PeakA = 0.f, PeakB = 0.f;
	for (int32 I = 0; I < 40; ++I)
	{
		R.Step();
		PeakA = FMath::Max(PeakA, Value(A, TEXT("Blink_L")));
		PeakB = FMath::Max(PeakB, Value(B, TEXT("Blink_L")));
	}
	TestTrue(FString::Printf(TEXT("A (live, eyes open) doesn't blink on its own (peak %.2f)"), PeakA), PeakA < 0.01f);
	TestTrue(FString::Printf(TEXT("B (not live) still blinks on its own (peak %.2f)"), PeakB), PeakB > 0.5f);

	// Listeners look at the speaker: B's gaze goes toward A's eyes (100 cm above its root, no mesh).
	FVector Gaze;
	const bool bGaze = B->GetEyeTargetWorld(Gaze);
	TestTrue(FString::Printf(TEXT("B looks at A, the speaker (%s)"), *Gaze.ToString()), bGaze && Gaze.Equals(FVector(200, 0, 100), 1.0));
	// The speaker itself falls back to Look: straight ahead with Eye_Look at rest, not at B.
	TestTrue(TEXT("A, the speaker, looks with Eye_Look, not at B"), A->GetEyeTargetWorld(Gaze) && !Gaze.Equals(FVector(200, 300, 100), 10.0));

	// 3. Both B's: swap. A's face holds, B's goes live.
	Tap(true, true);
	R.Step(10);
	TestTrue(TEXT("both B's: B live, A held"), B->IsFaceLive() && !A->IsFaceLive());
	R.Script->Face.Set(EPuppetFaceCurve::JawOpen, 0.4f);
	R.Script->Face.Set(EPuppetFaceCurve::BrowInnerUp, 0.2f);
	R.Step(5);
	TestEqual(TEXT("swapped: the phone has B's jaw"), Value(B, TEXT("Jaw")), 0.4f, 0.001f);
	TestEqual(TEXT("swapped: the phone has B's brow"), Value(B, TEXT("Brow_Inner_L")), 0.2f, 0.001f);
	TestEqual(TEXT("swapped: A holds the brow it had"), Value(A, TEXT("Brow_Inner_L")), 0.8f, 0.01f);
	TestEqual(TEXT("swapped: A's jaw is the right trigger again"), Value(A, TEXT("Jaw")), 0.3f, 0.001f);
	TestTrue(TEXT("now A looks at B"), A->GetEyeTargetWorld(Gaze) && Gaze.Equals(FVector(200, 300, 100), 1.0));

	// 4. The right hand's face reset eases A's held brow back to neutral.
	Right.A.bPressed = true;
	R.Step();
	Right.A.bPressed = false;
	R.Step(30);
	TestTrue(FString::Printf(TEXT("R.A: A's held brow is back at rest (%.3f)"), Value(A, TEXT("Brow_Inner_L"))), FMath::Abs(Value(A, TEXT("Brow_Inner_L"))) < 0.01f || Value(A, TEXT("Brow_Inner_L")) == -999.f);
	TestEqual(TEXT("... and B's live brow is untouched"), Value(B, TEXT("Brow_Inner_L")), 0.2f, 0.001f);

	// 5. Pass the face: one press moves it.
	Duo->LeftGrab.bFacePasses = Duo->RightGrab.bFacePasses = true;
	Tap(false, true);
	R.Step(10);
	TestTrue(TEXT("pass: R.B moves the face to A; B holds"), A->IsFaceLive() && !B->IsFaceLive());
	TestEqual(TEXT("pass: B keeps the brow it had"), Value(B, TEXT("Brow_Inner_L")), 0.2f, 0.01f);
	Tap(false, true);
	TestFalse(TEXT("pass: R.B on the live puppet takes the face back"), A->IsFaceLive() || B->IsFaceLive());

	// 6. Face lost: Face Live leaves; the triggers have the jaws.
	Tap(false, true);
	R.Script->Face.bTracked = false;
	R.Step(10);
	TestEqual(TEXT("lost: only the base is left"), R.Profiles->GetStack().Num(), 1);
	TestEqual(TEXT("lost: A's jaw is the right trigger"), Value(A, TEXT("Jaw")), 0.3f, 0.001f);

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetLockReperformTest, "VRPuppeteer.Lock.Reperform", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetLockReperformTest::RunTest(const FString& Parameters)
{
	using namespace PuppetLockTest;
	FRig R = MakeRig(TEXT("PuppetLockReperformWorld"));
	UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(R.World);
	if (!TestNotNull(TEXT("the take recorder exists"), Recorder))
	{
		R.Destroy();
		return false;
	}
	Recorder->SetSaveTakes(false);
	UPuppetComponent* A = MakePuppet(R.World, FVector(200, 0, 0), TEXT("ReperformPuppetA"));

	UPuppetProfile* Locking = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("ReperformLockProfile"));
	Locking->Release = EPuppetReleaseBehavior::HoverInPlace;
	Locking->RightGrab.ModifierChannel.Empty();
	Locking->RightGrab.LockChannel = TEXT("R.GripForce");
	Locking->RightGrab.FaceToggleChannel = TEXT("R.B");
	Locking->Eyes.bAutoBlink = false;
	R.Profiles->SetBaseProfile(Locking, TEXT("test"));
	FPuppetHandState& Right = R.Script->Right;

	// Lock on to A, give it the face, and hold a brow on it.
	Right.Pose = FTransform(FVector(200, 0, 5));
	R.Step();
	Right.GripValue = 1.f;
	Right.GripForce = 0.8f;
	R.Step();
	Right.GripValue = Right.GripForce = 0.f;
	Right.B.bPressed = true;
	R.Step();
	Right.B.bPressed = false;
	R.Step();
	A->RestoreHeldPose({ { FName(TEXT("Brow_Inner_L")), 0.7f } });
	TestTrue(TEXT("set-up: locked, face live"), R.Hands->IsLocked(1) && A->IsFaceLive());

	// Record half a second carrying it 40 cm along X.
	const FVector Start = Loc(A);
	Recorder->StartTake(TEXT("LockTake"));
	for (int32 I = 1; I <= 30; ++I)
	{
		Right.Pose = FTransform(FVector(200 + 40.f * I / 30.f, 0, 5));
		R.Step();
	}
	UPuppetTakeAsset* Take = Recorder->StopTake();
	if (!TestNotNull(TEXT("the take"), Take))
	{
		R.Destroy();
		return false;
	}
	TestTrue(TEXT("the take records the right hand locked on to A's root"), Take->LocksAtStart.Num() == 1 && Take->LocksAtStart[0].Hand == 1
		&& Take->LocksAtStart[0].ActorLabel == A->GetOwner()->GetActorNameOrLabel() && Take->LocksAtStart[0].Contract.IsNone());
	const FPuppetTakePuppetTrack* Track = Take->Puppets.FindByPredicate([A](const FPuppetTakePuppetTrack& T) { return T.ActorLabel == A->GetOwner()->GetActorNameOrLabel(); });
	TestTrue(TEXT("... A's face live at the start"), Track && Track->bFaceLiveAtStart);
	TestTrue(TEXT("... and its held brow"), Track && FMath::IsNearlyEqual(Track->HeldPoseAtStart.FindRef(TEXT("Brow_Inner_L")), 0.7f));

	// Undo it all: unlock, drop, face off, brow reset; the hand goes elsewhere.
	Right.GripValue = 1.f;
	Right.GripForce = 0.8f;
	R.Step();
	Right.GripValue = Right.GripForce = 0.f;
	R.Step();
	A->SetFaceLive(false, 0.f);
	A->ResetHeldPose(0.01f);
	Right.Pose = FTransform(FVector(-500, 50, 100));
	R.Step(5);
	TestFalse(TEXT("undone: not locked"), R.Hands->IsLocked(1));

	// Re-perform: A back at the start, locked on again, face live, brow held; then carried 40 cm by the replay.
	TestTrue(TEXT("re-perform starts"), Recorder->StartReperform(Take, nullptr));
	R.Step(2);
	TestTrue(TEXT("re-perform: the right hand is locked on to A again"), R.Hands->IsLocked(1) && A->GetRootHolder() == 1);
	TestTrue(TEXT("re-perform: A's face is live again"), A->IsFaceLive());
	const float* Brow = A->FindHeldPose(TEXT("Brow_Inner_L"));
	TestTrue(TEXT("re-perform: A holds the brow it had"), Brow && FMath::IsNearlyEqual(*Brow, 0.7f, 0.01f));
	R.Step(40);
	TestTrue(FString::Printf(TEXT("re-perform: A was carried 40 cm along X as in the take (%s)"), *Loc(A).ToString()), Loc(A).Equals(Start + FVector(40, 0, 0), 1.0));

	R.Destroy();
	return true;
}

#endif
