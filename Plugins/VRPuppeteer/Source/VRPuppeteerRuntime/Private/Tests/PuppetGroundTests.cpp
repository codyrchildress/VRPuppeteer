// Ground states, the Airborne blend and its hysteresis, release and landing, and stick auto-walk
// over a table edge, a step, a wall and a ramp. Scripted input, a rig-free puppet; no project content needed.
// Run: -ExecCmds="Automation RunTests VRPuppeteer; Quit"

#include "Misc/AutomationTest.h"

#include "PuppetComponent.h"
#include "PuppetGrabPoint.h"
#include "PuppetInputComponent.h"
#include "PuppetProfile.h"
#include "PuppetProfileSubsystem.h"
#include "PuppetScriptedInputSource.h"
#include "PuppeteerHandsComponent.h"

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

namespace PuppetGroundTest
{
	void AddBox(UWorld* World, const FVector& Center, const FVector& SizeCm, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		const FTransform Xf(Rotation, Center, SizeCm / 100.f);
		AStaticMeshActor* Box = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xf);
		Box->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Box->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->FinishSpawning(Xf);
	}

	FPuppetHandState Hand(const FVector& Location, float Grip)
	{
		FPuppetHandState H;
		H.bTracked = true;
		H.Pose = FTransform(Location);
		H.GripValue = Grip;
		return H;
	}

	const TCHAR* StateName(EPuppetGroundState State)
	{
		switch (State)
		{
		case EPuppetGroundState::Grounded: return TEXT("Grounded");
		case EPuppetGroundState::HeldNearGround: return TEXT("HeldNearGround");
		case EPuppetGroundState::HeldAirborne: return TEXT("HeldAirborne");
		case EPuppetGroundState::Released: return TEXT("Released");
		default: return TEXT("Landing");
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetGroundSessionTest, "VRPuppeteer.Ground.Session", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetGroundSessionTest::RunTest(const FString& Parameters)
{
	using namespace PuppetGroundTest;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PuppetGroundTestWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();

	// Floor (top Z 0); a table (top Z 40, X 0..200); a 10 cm step (X 400..500); a 60 cm wall (X 700..720);
	// and, off to the side at Y 400, a 15 degree ramp rising toward +X.
	AddBox(World, FVector(0, 0, -50), FVector(4000, 4000, 100));
	AddBox(World, FVector(100, 0, 20), FVector(200, 200, 40));
	AddBox(World, FVector(450, 0, 5), FVector(100, 200, 10));
	AddBox(World, FVector(710, 0, 30), FVector(20, 200, 60));
	AddBox(World, FVector(300, 400, 0), FVector(300, 200, 20), FRotator(15, 0, 0));

	// The puppet, standing on the table.
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(100, 0, 40)));
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Actor->SetActorLocation(FVector(100, 0, 40));
	UPuppetComponent* Puppet = NewObject<UPuppetComponent>(Actor, TEXT("Puppet"));
	Puppet->Driver = nullptr;
	Puppet->LatencyContract = NAME_None;
	Puppet->bUseOverrideValues = true;
	Puppet->RegisterComponent();
	UPuppetGrabPoint* RootPoint = NewObject<UPuppetGrabPoint>(Actor, TEXT("GrabRoot"));
	RootPoint->bIsRoot = true;
	RootPoint->SetupAttachment(Root);
	RootPoint->RegisterComponent();

	// The puppeteer: scripted input and hands.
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
	Profile->Release = EPuppetReleaseBehavior::DropAndLand;
	Profile->bInheritReleaseVelocity = false;
	UPuppeteerHandsComponent* Hands = NewObject<UPuppeteerHandsComponent>(Puppeteer, TEXT("Hands"));
	Hands->bDrawGrabDebug = false;
	// Profiles come from the profile subsystem: no folder, this test's profile as the base.
	UPuppetSystemProfile* SystemProfile = NewObject<UPuppetSystemProfile>(GetTransientPackage());
	SystemProfile->ProfileFolder.Empty();
	UPuppetProfileSubsystem* ProfileSys = World->GetSubsystem<UPuppetProfileSubsystem>();
	ProfileSys->SetSystemProfile(SystemProfile);
	ProfileSys->SetBaseProfile(Profile, TEXT("test"));
	Hands->RegisterComponent();

	TArray<FString> Transitions;
	EPuppetGroundState Last = Puppet->GetGroundState();
	auto Step = [&](int32 Count = 1)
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
			if (Puppet->GetGroundState() != Last)
			{
				Last = Puppet->GetGroundState();
				Transitions.Add(StateName(Last));
			}
		}
	};
	auto StateIs = [&](const TCHAR* What, EPuppetGroundState Expected)
	{
		TestEqual(FString::Printf(TEXT("%s: state (got %s)"), What, StateName(Puppet->GetGroundState())), (int32)Puppet->GetGroundState(), (int32)Expected);
	};

	// 1. Standing on the table.
	Step(5);
	StateIs(TEXT("on the table"), EPuppetGroundState::Grounded);
	TestEqual(TEXT("on the table: Airborne 0"), Puppet->GetAirborne(), 0.f);

	// 2. Grab the root and slide along the table top: the feet walk.
	Script->Right = Hand(FVector(100, 0, 45), 0.f);
	Step();
	Script->Right.GripValue = 1.f;
	Step();
	TestEqual(TEXT("right hand holds the root"), Puppet->GetRootHolder(), 1);
	for (int32 I = 0; I < 30; ++I)
	{
		Script->Right.Pose.SetLocation(FVector(100 + I * 1.5f, 0, 45));
		Step();
	}
	StateIs(TEXT("sliding on the table"), EPuppetGroundState::HeldNearGround);
	TestEqual(TEXT("sliding: Airborne 0"), Puppet->GetAirborne(), 0.f);

	// 3. Hysteresis: 10 cm up (between WalkHeight 8 and 8 + 4) keeps walking; 13 cm floats; back to 10 keeps floating;
	//    7 walks again. A height wobbling around the threshold must not flicker.
	auto HoldAt = [&](float HeightAboveTable, int32 Frames)
	{
		Script->Right.Pose.SetLocation(FVector(145, 0, 45 + HeightAboveTable));
		Step(Frames);
	};
	HoldAt(10.f, 10);
	StateIs(TEXT("10 cm up after walking"), EPuppetGroundState::HeldNearGround);
	HoldAt(13.f, 10);
	StateIs(TEXT("13 cm up"), EPuppetGroundState::HeldAirborne);
	HoldAt(10.f, 10);
	StateIs(TEXT("back to 10 cm after floating"), EPuppetGroundState::HeldAirborne);
	HoldAt(7.f, 20);
	StateIs(TEXT("7 cm up"), EPuppetGroundState::HeldNearGround);
	const int32 TransitionsBefore = Transitions.Num();
	for (int32 I = 0; I < 60; ++I)
	{
		HoldAt(8.f + FMath::Sin(I * 0.7f) * 2.5f, 1); // 5.5 .. 10.5 cm: inside the hysteresis band
	}
	TestEqual(TEXT("no flicker while wobbling between 5.5 and 10.5 cm"), Transitions.Num(), TransitionsBefore);

	// 3b. Crouch: pushing the root down into the table top (up to MaxCrouchDepth, 30 cm) keeps it walking.
	for (float Depth = 0.f; Depth <= 25.f; Depth += 1.f)
	{
		HoldAt(-Depth, 1);
		if (Puppet->GetGroundState() != EPuppetGroundState::HeldNearGround)
		{
			AddError(FString::Printf(TEXT("crouch: stopped walking %.0f cm into the table (state %s)"), Depth, StateName(Puppet->GetGroundState())));
			break;
		}
	}
	TestEqual(TEXT("crouched 25 cm: Airborne 0"), Puppet->GetAirborne(), 0.f);
	HoldAt(0.f, 5);
	StateIs(TEXT("back up from the crouch"), EPuppetGroundState::HeldNearGround);

	// 4. Lift well clear: floating, Airborne reaches 1 within the blend time.
	HoldAt(60.f, 1);
	Step(FMath::CeilToInt(Puppet->AirborneBlendTime * 60.f) + 1);
	StateIs(TEXT("lifted 60 cm"), EPuppetGroundState::HeldAirborne);
	TestTrue(FString::Printf(TEXT("lifted: Airborne 1 after the blend time (got %.2f)"), Puppet->GetAirborne()), Puppet->GetAirborne() > 0.99f);

	// 5. Drop: released, lands on the table, back to grounded with Airborne 0.
	Script->Right.GripValue = 0.f;
	Step();
	StateIs(TEXT("let go"), EPuppetGroundState::Released);
	Step(60);
	StateIs(TEXT("after the drop"), EPuppetGroundState::Grounded);
	TestTrue(TEXT("landed on the table top"), FMath::IsNearlyEqual(Actor->GetActorLocation().Z, 40.0, 0.5));
	TestEqual(TEXT("after the drop: Airborne 0"), Puppet->GetAirborne(), 0.f);
	AddInfo(TEXT("held / drop transitions: ") + FString::Join(Transitions, TEXT(" -> ")));
	Transitions.Reset();

	// 6. Stick auto-walk toward +X (the view faces +X): off the table edge (falls 40 cm), across the floor, up and
	//    over the 10 cm step, and into the 60 cm wall, which stops it.
	Script->Right = Hand(FVector(-500, 0, 300), 0.f); // hand out of the way
	Script->Left = Hand(FVector(-500, 0, 300), 0.f);
	Script->Left.Thumbstick = FVector2D(0, 1);
	TestTrue(TEXT("stick walk drives the last-owned puppet"), Hands->GetLastOwnedPuppet() == Puppet);
	bool bFell = false, bOnStep = false;
	double MaxZOnStep = -1e9;
	for (int32 I = 0; I < 60 * 12; ++I)
	{
		Step();
		bFell |= Puppet->GetGroundState() == EPuppetGroundState::Released;
		const FVector L = Actor->GetActorLocation();
		if (L.X > 420 && L.X < 480 && Puppet->GetGroundState() == EPuppetGroundState::Grounded)
		{
			bOnStep = true;
			MaxZOnStep = FMath::Max(MaxZOnStep, L.Z);
		}
	}
	const FVector End = Actor->GetActorLocation();
	TestTrue(TEXT("walked off the table edge and fell"), bFell);
	TestTrue(FString::Printf(TEXT("walked onto the step (top at 10, got %.1f)"), MaxZOnStep), bOnStep && FMath::IsNearlyEqual(MaxZOnStep, 10.0, 0.5));
	TestTrue(FString::Printf(TEXT("stopped by the wall (x %.1f, wall at 700)"), End.X), End.X < 700.0 && End.X > 600.0);
	TestTrue(FString::Printf(TEXT("back on the floor past the step (z %.1f)"), End.Z), FMath::IsNearlyEqual(End.Z, 0.0, 0.5));
	TestTrue(FString::Printf(TEXT("turned to face the way it walks (yaw %.1f, expect -90)"), Actor->GetActorRotation().Yaw), FMath::IsNearlyEqual(Actor->GetActorRotation().Yaw, -90.0, 1.0));
	StateIs(TEXT("at the wall"), EPuppetGroundState::Grounded);
	AddInfo(FString::Printf(TEXT("stick walk transitions: %s; ended at %s"), *FString::Join(Transitions, TEXT(" -> ")), *End.ToString()));

	// 7. The ramp: walk up it from the floor.
	Script->Left.Thumbstick = FVector2D::ZeroVector;
	Step(30);
	Actor->SetActorLocation(FVector(180, 400, 0));
	Step(2);
	Script->Left.Thumbstick = FVector2D(0, 1);
	double PrevZ = -1.0;
	bool bMonotonic = true;
	for (int32 I = 0; I < 60 * 3; ++I)
	{
		Step();
		const double Z = Actor->GetActorLocation().Z;
		bMonotonic &= Z >= PrevZ - 0.01;
		PrevZ = Z;
	}
	const FVector RampEnd = Actor->GetActorLocation();
	TestTrue(FString::Printf(TEXT("walked up the ramp (ended at %s)"), *RampEnd.ToString()), RampEnd.Z > 20.0 && RampEnd.X > 350.0);
	TestTrue(TEXT("ramp: height only rises"), bMonotonic);
	StateIs(TEXT("on the ramp"), EPuppetGroundState::Grounded);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
