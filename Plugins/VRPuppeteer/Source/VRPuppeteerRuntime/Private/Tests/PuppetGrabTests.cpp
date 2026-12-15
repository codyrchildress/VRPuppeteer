// Grab follow math, and a scripted grab / carry / release session in a game world.
// No project content needed. Run: -ExecCmds="Automation RunTests VRPuppeteer; Quit"

#include "Misc/AutomationTest.h"

#include "PuppetComponent.h"
#include "PuppetGrabPoint.h"
#include "PuppetInputComponent.h"
#include "PuppetProfile.h"
#include "PuppetProfileSubsystem.h"
#include "PuppetScriptedInputSource.h"
#include "PuppeteerHandsComponent.h"
#include "PuppeteerPawn.h"

#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetGrabMathTest, "VRPuppeteer.Grab.FollowMath", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetGrabMathTest::RunTest(const FString& Parameters)
{
	const FTransform HandAtGrab(FQuat::Identity, FVector(100, 0, 100));
	const FTransform TargetAtGrab(FQuat::Identity, FVector(100, 50, 0));

	// Absolute: translate with the hand, orbit about the hand when it turns.
	{
		const FTransform Moved(FQuat::Identity, FVector(110, 0, 100));
		TestTrue(TEXT("absolute translate"), FPuppetGrabMath::Follow(Moved, HandAtGrab, TargetAtGrab, false, 3.f).GetLocation().Equals(FVector(110, 50, 0), 0.01));
		const FTransform Turned(FRotator(0, 90, 0).Quaternion(), FVector(100, 0, 100));
		const FTransform Out = FPuppetGrabMath::Follow(Turned, HandAtGrab, TargetAtGrab, false, 3.f);
		TestTrue(TEXT("absolute orbits about the hand"), Out.GetLocation().Equals(FVector(50, 0, 0), 0.01));
		TestTrue(TEXT("absolute rotation follows"), Out.GetRotation().Equals(FRotator(0, 90, 0).Quaternion(), 1e-4));
	}
	// Clutch: scaled translation, rotation 1:1 about the target's own pivot.
	{
		const FTransform Moved(FQuat::Identity, FVector(110, 0, 100));
		TestTrue(TEXT("clutch scales translation"), FPuppetGrabMath::Follow(Moved, HandAtGrab, TargetAtGrab, true, 3.f).GetLocation().Equals(FVector(130, 50, 0), 0.01));
		const FTransform Turned(FRotator(0, 90, 0).Quaternion(), FVector(100, 0, 100));
		const FTransform Out = FPuppetGrabMath::Follow(Turned, HandAtGrab, TargetAtGrab, true, 3.f);
		TestTrue(TEXT("clutch keeps the target's pivot"), Out.GetLocation().Equals(FVector(100, 50, 0), 0.01));
		TestTrue(TEXT("clutch rotation 1:1"), Out.GetRotation().Equals(FRotator(0, 90, 0).Quaternion(), 1e-4));
	}
	// Re-capture at a mode switch: on that frame the target must not move, in either mode.
	{
		const FTransform Hand(FRotator(10, 20, 30).Quaternion(), FVector(123, -45, 67));
		const FTransform Current(FRotator(-5, 40, 0).Quaternion(), FVector(10, 20, 30));
		TestTrue(TEXT("no pop entering clutch"), FPuppetGrabMath::Follow(Hand, Hand, Current, true, 3.f).Equals(Current, 0.01));
		TestTrue(TEXT("no pop entering absolute"), FPuppetGrabMath::Follow(Hand, Hand, Current, false, 3.f).Equals(Current, 0.01));
	}
	// Laser: hit near a point, miss off to the side, miss behind the hand.
	{
		float Along = 0.f;
		TestTrue(TEXT("laser hits a point 10 cm off the line at 5 m"), FPuppetGrabMath::RayNearSphere(FVector::ZeroVector, FVector::ForwardVector, 2000.f, FVector(500, 10, 0), 12.f, 3.f, Along));
		TestTrue(TEXT("laser hit distance"), FMath::IsNearlyEqual(Along, 500.f, 0.01f));
		TestFalse(TEXT("laser misses a point 40 cm off at 5 m"), FPuppetGrabMath::RayNearSphere(FVector::ZeroVector, FVector::ForwardVector, 2000.f, FVector(500, 40, 0), 12.f, 3.f, Along));
		TestFalse(TEXT("laser ignores points behind"), FPuppetGrabMath::RayNearSphere(FVector::ZeroVector, FVector::ForwardVector, 2000.f, FVector(-100, 0, 0), 12.f, 3.f, Along));
		TestFalse(TEXT("laser length limit"), FPuppetGrabMath::RayNearSphere(FVector::ZeroVector, FVector::ForwardVector, 300.f, FVector(500, 0, 0), 12.f, 3.f, Along));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetMonitorStageTest, "VRPuppeteer.Input.MonitorStage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetMonitorStageTest::RunTest(const FString& Parameters)
{
	// Anchor: hands side by side. Facing +X: left at -Y, right at +Y.
	FVector Anchor;
	float Yaw = 0.f;
	FPuppetMonitorStage::AnchorFromHands(FVector(0, -20, 100), FVector(0, 20, 100), Anchor, Yaw);
	TestTrue(TEXT("anchor is the midpoint"), Anchor.Equals(FVector(0, 0, 100), 0.01));
	TestTrue(TEXT("facing +X"), FMath::IsNearlyEqual(Yaw, 0.f, 0.01f));
	// Facing +Y: right hand is at -X.
	FPuppetMonitorStage::AnchorFromHands(FVector(20, 0, 100), FVector(-20, 0, 100), Anchor, Yaw);
	TestTrue(TEXT("facing +Y"), FMath::IsNearlyEqual(Yaw, 90.f, 0.01f));

	// Desk -> stage: 10 cm forward of the anchor (for a user facing +Y) is 25 cm stage-forward at scale 2.5.
	const FTransform Pose(FRotator(0, 90, 0).Quaternion(), Anchor + FVector(0, 10, 0));
	const FTransform Stage = FPuppetMonitorStage::ToStage(Pose, Anchor, Yaw, 2.5f);
	TestTrue(TEXT("scaled and re-faced"), Stage.GetLocation().Equals(FVector(25, 0, 0), 0.01));
	TestTrue(TEXT("rotation re-faced"), Stage.GetRotation().Equals(FQuat::Identity, 1e-4));

	// Stage -> world: level camera frame, 120 ahead, 40 down; the camera's pitch is ignored.
	const FTransform View(FRotator(-20, 30, 0).Quaternion(), FVector(100, 0, 200));
	const FTransform ToWorld = FPuppetMonitorStage::StageToWorld(View, 120.f, 40.f);
	const FVector Expected = FVector(100, 0, 200) + FRotator(0, 30, 0).Vector() * 120.f - FVector(0, 0, 40);
	TestTrue(TEXT("stage origin ahead of and below the camera"), ToWorld.GetLocation().Equals(Expected, 0.01));
	TestTrue(TEXT("stage is level"), FMath::IsNearlyEqual(ToWorld.Rotator().Pitch, 0.f, 0.01f) && FMath::IsNearlyEqual(ToWorld.Rotator().Yaw, 30.f, 0.01f));

	// Orientation reset: however the controller was held at recentre, it then points straight ahead (identity), and a
	// turn of the real controller is the same turn of the hand in stage space.
	const FQuat Held = FRotator(-50, 20, 35).Quaternion(); // pointing down, a little right, rolled
	TestTrue(TEXT("reset: the held pose reads as straight ahead"), FPuppetMonitorStage::ResetRotation(Held, Held).Equals(FQuat::Identity, 1e-4));
	const FQuat TurnLeft = FRotator(0, -30, 0).Quaternion();
	const FRotator AfterYaw = FPuppetMonitorStage::ResetRotation(TurnLeft * Held, Held).Rotator();
	TestTrue(TEXT("reset: turning the controller 30 deg left turns the hand 30 deg left"), FMath::IsNearlyEqual(AfterYaw.Yaw, -30.f, 0.01f)
		&& FMath::IsNearlyEqual(AfterYaw.Pitch, 0.f, 0.01f) && FMath::IsNearlyEqual(AfterYaw.Roll, 0.f, 0.01f));
	const FQuat TiltUp = FRotator(25, 0, 0).Quaternion();
	TestTrue(TEXT("reset: tilting the controller up 25 deg points the hand up 25 deg"),
		FMath::IsNearlyEqual(FPuppetMonitorStage::ResetRotation(TiltUp * Held, Held).Rotator().Pitch, 25.f, 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetWorldDragTest, "VRPuppeteer.Camera.WorldDrag", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetWorldDragTest::RunTest(const FString& Parameters)
{
	// Stage turned 90 degrees in the world, 100 cm ahead: stage +X is world +Y.
	const FTransform StageToWorld(FRotator(0, 90, 0).Quaternion(), FVector(0, 100, 150));

	// One hand moves 10 cm along stage +X: the camera moves 10 cm along world -Y, so the hand stays on its world point.
	const FVector Move = FPuppetWorldDragMath::OneHand(FVector(0, 0, 0), FVector(10, 0, 0), StageToWorld);
	TestTrue(TEXT("one hand: camera moves opposite, in world space"), Move.Equals(FVector(0, -10, 0), 0.01));

	// Two hands turn 90 degrees counter-clockwise about their midpoint: the camera turns -90 about that point, no move.
	FVector Move2, Pivot;
	float Yaw = 0.f;
	FPuppetWorldDragMath::TwoHand(FVector(-10, 0, 0), FVector(10, 0, 0), FVector(0, -10, 0), FVector(0, 10, 0), StageToWorld, Move2, Yaw, Pivot);
	TestTrue(TEXT("two hands: camera turns the opposite way"), FMath::IsNearlyEqual(Yaw, -90.f, 0.01f));
	TestTrue(TEXT("two hands: about the point between the hands"), Pivot.Equals(StageToWorld.GetLocation(), 0.01));
	TestTrue(TEXT("two hands: no move when the midpoint stays"), Move2.IsNearlyZero(0.01));

	// Two hands both move 10 cm along stage +X without turning: camera moves opposite, no turn.
	FPuppetWorldDragMath::TwoHand(FVector(-10, 0, 0), FVector(10, 0, 0), FVector(0, 0, 0), FVector(20, 0, 0), StageToWorld, Move2, Yaw, Pivot);
	TestTrue(TEXT("two hands: translate"), Move2.Equals(FVector(0, -10, 0), 0.01));
	TestTrue(TEXT("two hands: no turn"), FMath::IsNearlyZero(Yaw, 0.01f));

	// Turning across the +-180 seam takes the short way round.
	FPuppetWorldDragMath::TwoHand(FVector(10, 1, 0), FVector(-10, -1, 0), FVector(10, -1, 0), FVector(-10, 1, 0), StageToWorld, Move2, Yaw, Pivot);
	TestTrue(TEXT("two hands: short way across the seam"), FMath::Abs(Yaw) < 15.f);
	return true;
}

namespace PuppetGrabTest
{
	AActor* SpawnPuppet(UWorld* World, const FVector& Location, const TCHAR* Name)
	{
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location));
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorLocation(Location);

		UPuppetComponent* Puppet = NewObject<UPuppetComponent>(Actor, TEXT("Puppet"));
		Puppet->Driver = nullptr; // no rig in this test; contract grabs fall back to the hand pose
		Puppet->LatencyContract = NAME_None;
		Puppet->bUseOverrideValues = true;
		Puppet->RegisterComponent();

		UPuppetGrabPoint* RootPoint = NewObject<UPuppetGrabPoint>(Actor, TEXT("GrabRoot"));
		RootPoint->bIsRoot = true;
		RootPoint->SetupAttachment(Root);
		RootPoint->RegisterComponent();

		UPuppetGrabPoint* Arm = NewObject<UPuppetGrabPoint>(Actor, TEXT("GrabArmR"));
		Arm->ContractName = TEXT("Arm_R_IK");
		Arm->SetupAttachment(Root);
		Arm->SetRelativeLocation(FVector(0, 40, 100));
		Arm->RegisterComponent();
		return Actor;
	}

	FPuppetHandState Hand(const FVector& Location, float Grip, bool bModifier = false)
	{
		FPuppetHandState H;
		H.bTracked = true;
		H.Pose = FTransform(Location);
		H.GripValue = Grip;
		H.B.bPressed = bModifier;
		return H;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetGrabSessionTest, "VRPuppeteer.Grab.Session", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetGrabSessionTest::RunTest(const FString& Parameters)
{
	using namespace PuppetGrabTest;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PuppetGrabTestWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();

	// Floor: top surface at Z = 0.
	// A static-mobility component refuses mesh changes in a game world, so the floor is movable; the mesh is set before
	// spawning finishes, so its collision body is created when the component registers.
	const FTransform FloorTransform(FQuat::Identity, FVector(0, 0, -50), FVector(40, 40, 1));
	AStaticMeshActor* Floor = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FloorTransform);
	Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Floor->FinishSpawning(FloorTransform);
	TestTrue(TEXT("test floor has collision"), Floor->GetStaticMeshComponent()->IsPhysicsStateCreated());

	AActor* A = SpawnPuppet(World, FVector(200, 0, 0), TEXT("PuppetA"));
	AActor* B = SpawnPuppet(World, FVector(200, 300, 0), TEXT("PuppetB"));
	UPuppetComponent* PA = A->FindComponentByClass<UPuppetComponent>();
	UPuppetComponent* PB = B->FindComponentByClass<UPuppetComponent>();

	// The puppeteer: scripted input feeding the VR front end, plus the hands.
	AActor* Puppeteer = World->SpawnActor<AActor>();
	USceneComponent* PRoot = NewObject<USceneComponent>(Puppeteer, TEXT("Root"));
	Puppeteer->SetRootComponent(PRoot);
	PRoot->RegisterComponent();
	UPuppetInputComponent* Input = NewObject<UPuppetInputComponent>(Puppeteer, TEXT("Input"));
	UPuppetScriptedInputSource* Script = NewObject<UPuppetScriptedInputSource>(Input, TEXT("Script"));
	Input->FrontEnd = EPuppetFrontEnd::VR;
	Input->VRSources = { Script };
	Input->bLogSessionSummary = false;
	Input->RegisterComponent();

	UPuppetProfile* Profile = NewObject<UPuppetProfile>(GetTransientPackage());
	UPuppeteerHandsComponent* Hands = NewObject<UPuppeteerHandsComponent>(Puppeteer, TEXT("Hands"));
	Hands->bDrawGrabDebug = false;
	// Profiles come from the profile subsystem: no folder, this test's profile as the base.
	UPuppetSystemProfile* SystemProfile = NewObject<UPuppetSystemProfile>(GetTransientPackage());
	SystemProfile->ProfileFolder.Empty();
	UPuppetProfileSubsystem* ProfileSys = World->GetSubsystem<UPuppetProfileSubsystem>();
	ProfileSys->SetSystemProfile(SystemProfile);
	ProfileSys->SetBaseProfile(Profile, TEXT("test"));
	Hands->RegisterComponent();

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
	auto Near = [](const FVector& V, const FVector& Expected) { return V.Equals(Expected, 0.5); };
	auto Grab = [&](const FVector& At, bool bRightHand)
	{
		FPuppetHandState& H = bRightHand ? Script->Right : Script->Left;
		H = Hand(At, 0.f);
		Step();
		H.GripValue = 1.f;
		Step();
	};

	// 1. Right hand grabs A's root; absolute carry.
	Grab(FVector(200, 0, 5), true);
	TestEqual(TEXT("right hand holds A's root"), PA->GetRootHolder(), 1);
	TestTrue(TEXT("right hand owns A"), Hands->GetOwnedPuppet(1) == PA);
	Script->Right = Hand(FVector(250, 0, 5), 1.f);
	Step();
	TestTrue(TEXT("absolute: A follows the hand"), Near(A->GetActorLocation(), FVector(250, 0, 0)));

	// 2. Modifier flips to clutch: no pop on the flip frame, then 3x movement.
	Script->Right = Hand(FVector(250, 0, 5), 1.f, true);
	Step();
	TestTrue(TEXT("clutch flip: no pop"), Near(A->GetActorLocation(), FVector(250, 0, 0)));
	Script->Right = Hand(FVector(260, 0, 5), 1.f, true);
	Step();
	TestTrue(TEXT("clutch: 3x hand movement"), Near(A->GetActorLocation(), FVector(280, 0, 0)));
	Script->Right = Hand(FVector(260, 0, 5), 1.f, false);
	Step();
	TestTrue(TEXT("back to absolute: no pop"), Near(A->GetActorLocation(), FVector(280, 0, 0)));
	Script->Right = Hand(FVector(270, 0, 5), 1.f, false);
	Step();
	TestTrue(TEXT("absolute again: 1x"), Near(A->GetActorLocation(), FVector(290, 0, 0)));

	// 3. Second hand on the same puppet takes the arm point and drives Arm_R_IK.
	Grab(FVector(290, 40, 100), false);
	FTransform ArmStart;
	TestTrue(TEXT("second hand drives Arm_R_IK"), PA->GetCurrentContractTransform(TEXT("Arm_R_IK"), ArmStart));
	TestEqual(TEXT("root stays with the first hand"), PA->GetRootHolder(), 1);
	Script->Left = Hand(FVector(290, 40, 110), 1.f);
	Step();
	FTransform ArmMoved;
	PA->GetCurrentContractTransform(TEXT("Arm_R_IK"), ArmMoved);
	TestTrue(TEXT("Arm_R_IK follows the left hand"), Near(ArmMoved.GetLocation() - ArmStart.GetLocation(), FVector(0, 0, 10)));
	Script->Left.GripValue = 0.f;
	Step();
	FTransform Unused;
	TestFalse(TEXT("left release stops driving Arm_R_IK"), PA->GetCurrentContractTransform(TEXT("Arm_R_IK"), Unused));

	// Sanity: the floor must be traceable for the drop and snap checks.
	{
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, FVector(290, 0, 200), FVector(290, 0, -500), ECC_Visibility);
		AddInfo(FString::Printf(TEXT("floor trace: hit=%d at %s (%s); floor collision %d, body %d"), bHit ? 1 : 0, *Hit.ImpactPoint.ToString(), *GetNameSafe(Hit.GetActor()),
			(int32)Floor->GetStaticMeshComponent()->GetCollisionEnabled(), Floor->GetStaticMeshComponent()->GetBodyInstance() && Floor->GetStaticMeshComponent()->GetBodyInstance()->IsValidBodyInstance() ? 1 : 0));
	}

	// 4. Release behaviours, each from 1 m up.
	auto LiftAndRelease = [&](EPuppetReleaseBehavior Behavior)
	{
		Profile->Release = Behavior;
		Script->Right = Hand(A->GetActorLocation() + FVector(0, 0, 5), 0.f);
		Step();
		Script->Right.GripValue = 1.f;
		Step();
		Script->Right.Pose = FTransform(A->GetActorLocation() + FVector(0, 0, 105));
		Step();
		Script->Right.GripValue = 0.f;
		Step();
	};

	LiftAndRelease(EPuppetReleaseBehavior::HoverInPlace);
	Step(30);
	TestTrue(TEXT("hover: state"), PA->GetCarryState() == EPuppetCarryState::Hovering);
	TestTrue(TEXT("hover: stays 1 m up"), FMath::IsNearlyEqual(A->GetActorLocation().Z, 100.f, 0.5f));

	// Hovering at 1 m; grab it there (hand at its root), lower to the floor, then test the drop from 1 m.
	Script->Right = Hand(A->GetActorLocation() + FVector(0, 0, 5), 0.f);
	Step();
	Script->Right.GripValue = 1.f;
	Step();
	Script->Right.Pose = FTransform(FVector(A->GetActorLocation().X, 0, 5));
	Step();
	Script->Right.GripValue = 0.f;
	Profile->Release = EPuppetReleaseBehavior::HoverInPlace;
	Step();

	LiftAndRelease(EPuppetReleaseBehavior::DropAndLand);
	TestTrue(TEXT("drop: falling"), PA->GetCarryState() == EPuppetCarryState::Falling);
	Step(90);
	TestTrue(TEXT("drop: landed on the floor"), FMath::IsNearlyEqual(A->GetActorLocation().Z, 0.f, 1.f));
	TestTrue(TEXT("drop: back to idle"), PA->GetCarryState() == EPuppetCarryState::Idle);

	LiftAndRelease(EPuppetReleaseBehavior::SnapToGround);
	TestTrue(TEXT("snap: on the floor at once"), FMath::IsNearlyEqual(A->GetActorLocation().Z, 0.f, 1.f));
	TestTrue(TEXT("snap: landing"), PA->GetCarryState() == EPuppetCarryState::Landing);

	// 5. A different puppet goes to the other hand: two owned puppets.
	Script->Right = Hand(A->GetActorLocation() + FVector(0, 0, 5), 0.f);
	Step();
	Script->Right.GripValue = 1.f;
	Step();
	Grab(FVector(200, 300, 5), false);
	TestEqual(TEXT("left hand holds B's root"), PB->GetRootHolder(), 0);
	TestTrue(TEXT("left owns B"), Hands->GetOwnedPuppet(0) == PB);
	TestTrue(TEXT("right still owns A"), Hands->GetOwnedPuppet(1) == PA);
	AddInfo(Hands->GetDebugText());

	// 6. Point to grab: let both go, then the left hand, 4 m from B, points straight at B's root and grabs it.
	Script->Right.GripValue = 0.f;
	Script->Left.GripValue = 0.f;
	Profile->Release = EPuppetReleaseBehavior::HoverInPlace;
	Step();
	const FVector BRoot = B->GetActorLocation();
	const FVector Far = BRoot + FVector(-400, 0, 0);
	Script->Left = Hand(Far, 0.f);
	Script->Left.Pose.SetRotation(FQuat::Identity); // forward = +X, at B
	Step();
	Script->Left.GripValue = 1.f;
	Step();
	TestEqual(TEXT("ray: left hand holds B's root from 4 m"), PB->GetRootHolder(), 0);
	Script->Left.Pose.SetLocation(Far + FVector(0, 50, 0));
	Step();
	TestTrue(TEXT("ray: B keeps its 4 m offset and follows"), Near(B->GetActorLocation(), BRoot + FVector(0, 50, 0)));
	Script->Left.GripValue = 0.f;
	Step();
	// Pointing away from everything grabs nothing.
	Script->Left = Hand(Far, 0.f);
	Script->Left.Pose.SetRotation(FRotator(0, 180, 0).Quaternion());
	Step();
	Script->Left.GripValue = 1.f;
	Step();
	TestEqual(TEXT("ray: pointing away grabs nothing"), PB->GetRootHolder(), (int32)INDEX_NONE);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
