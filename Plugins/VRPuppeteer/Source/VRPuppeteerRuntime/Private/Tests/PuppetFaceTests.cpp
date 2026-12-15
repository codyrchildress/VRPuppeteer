// Eye targets (HMD, other controller, stick offset, world point), micro-saccades, the automatic
// blink, and squash and stretch (manual, auto stretch along travel, landing spring). Rig-free puppets; no project content.
// Run: -ExecCmds="Automation RunTests VRPuppeteer; Quit"

#include "Misc/AutomationTest.h"

#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetInputComponent.h"
#include "PuppetProfile.h"
#include "PuppetProfileSubsystem.h"
#include "PuppetScriptedInputSource.h"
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

namespace PuppetFaceTest
{
	struct FRig
	{
		UWorld* World = nullptr;
		UPuppetScriptedInputSource* Script = nullptr;
		UPuppetInputComponent* Input = nullptr;
		UPuppetProfileSubsystem* Profiles = nullptr;
		UPuppetComponent* Puppet = nullptr;
		UPuppetProfile* Base = nullptr;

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
		float Float(FName Contract) const
		{
			const float* V = Puppet->GetLastFrame().Floats.Find(Contract);
			return V ? *V : -999.f;
		}
	};

	FPuppetControlBinding Bind(const TCHAR* Contract, EPuppetRigValueKind Kind = EPuppetRigValueKind::Float)
	{
		FPuppetControlBinding B;
		B.ContractName = Contract;
		B.RigControl = Contract; // no rig: the binding only says the character has the contract
		B.ValueKind = Kind;
		return B;
	}

	/** A puppeteer (VR front end, scripted source) and one rig-free puppet at PuppetLocation with eye, blink and squash bindings. */
	FRig MakeRig(const TCHAR* Name, const FVector& PuppetLocation)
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

		AActor* Puppeteer = R.World->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Puppeteer, TEXT("Root"));
		Puppeteer->SetRootComponent(Root);
		Root->RegisterComponent();
		R.Input = NewObject<UPuppetInputComponent>(Puppeteer, TEXT("Input"));
		R.Script = NewObject<UPuppetScriptedInputSource>(R.Input, TEXT("Script"));
		R.Input->FrontEnd = EPuppetFrontEnd::VR;
		R.Input->VRSources = { R.Script };
		R.Input->bLogSessionSummary = false;
		R.Input->RegisterComponent();
		UPuppeteerHandsComponent* Hands = NewObject<UPuppeteerHandsComponent>(Puppeteer, TEXT("Hands"));
		Hands->bDrawGrabDebug = false;
		Hands->RegisterComponent();
		R.Script->Left.bTracked = R.Script->Right.bTracked = true;
		R.Script->Left.Pose = FTransform(FVector(-500, -50, 100)); // hands far away: no grabs
		R.Script->Right.Pose = FTransform(FVector(-500, 50, 100));

		AActor* Actor = R.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(PuppetLocation));
		USceneComponent* PRoot = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(PRoot);
		PRoot->RegisterComponent();
		Actor->SetActorLocation(PuppetLocation);
		UPuppetDefinition* Definition = NewObject<UPuppetDefinition>(GetTransientPackage());
		Definition->EyeBone = NAME_None;
		Definition->Controls = { Bind(TEXT("Eye_Target"), EPuppetRigValueKind::Transform), Bind(TEXT("Eye_Offset_X")), Bind(TEXT("Eye_Offset_Y")),
			Bind(TEXT("Blink_L")), Bind(TEXT("Blink_R")), Bind(TEXT("Squash")) };
		R.Puppet = NewObject<UPuppetComponent>(Actor, TEXT("Puppet"));
		R.Puppet->Driver = nullptr;
		R.Puppet->LatencyContract = NAME_None;
		R.Puppet->Definition = Definition;
		R.Puppet->SetFaceRandomSeed(1234);
		R.Puppet->RegisterComponent();

		R.Base = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("FaceBase"));
		R.Base->Eyes.SaccadeAmount = 0.f;
		R.Base->Eyes.bAutoBlink = false;
		R.Profiles->SetBaseProfile(R.Base, TEXT("test"));
		return R;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetEyesTest, "VRPuppeteer.Puppet.Eyes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetEyesTest::RunTest(const FString& Parameters)
{
	using namespace PuppetFaceTest;
	FRig R = MakeRig(TEXT("PuppetEyesTestWorld"), FVector(200, 0, 0));
	const FTransform StageToWorld = R.Input->GetStageToWorld();
	auto EyeTarget = [&]() { FVector V; return R.Puppet->GetEyeTargetWorld(V) ? V : FVector(-1e9); };

	// The eyes start 100 cm above the root here (no head bone) and face the actor's ForwardYaw (90: +Y); the default
	// look range is 35 deg left / right, 25 up, 25 down. +X is the puppet's own left.
	const FVector Eye(200, 0, 100);
	auto Angles = [&](const FVector& T) { const FVector D = T - Eye; return FVector2D(FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y)),
		FMath::RadiansToDegrees(FMath::Atan2(D.Z, FMath::Sqrt(D.X * D.X + D.Y * D.Y)))); };

	// Look (the default): Eye_Look_X / _Y sweep the whole range in the character's space.
	TestEqual(TEXT("the default eye target is Look"), FPuppetEyeSettings().Target, EPuppetEyeTarget::Look);
	for (const TCHAR* Axis : { TEXT("X"), TEXT("Y") })
	{
		FPuppetMapping& M = R.Base->Mappings.AddDefaulted_GetRef();
		M.SourceA = FString(TEXT("R.Thumbstick.")) + Axis;
		M.TargetControl = FName(*(FString(TEXT("Eye_Look_")) + Axis));
		M.InputMin = M.OutputMin = -1.f;
	}
	R.Profiles->SetBaseProfile(R.Base, TEXT("test"));
	R.Step(2);
	TestTrue(FString::Printf(TEXT("Look: straight ahead at rest (%s)"), *(EyeTarget() - Eye).ToString()), (EyeTarget() - Eye).Equals(FVector(0, 150, 0), 0.5f));
	const FVector2D Cases[][2] = { { FVector2D(1, 0), FVector2D(35, 0) }, { FVector2D(-1, 0), FVector2D(-35, 0) }, { FVector2D(0, 1), FVector2D(0, 25) },
		{ FVector2D(0, -1), FVector2D(0, -25) }, { FVector2D(0.5, 0), FVector2D(17.5, 0) } };
	for (const auto& Case : Cases)
	{
		R.Script->Right.Thumbstick = Case[0];
		R.Step(2);
		const FVector2D A = Angles(EyeTarget());
		TestTrue(FString::Printf(TEXT("Look: stick %s -> yaw %.0f pitch %.0f (%.1f, %.1f)"), *Case[0].ToString(), Case[1].X, Case[1].Y, A.X, A.Y), A.Equals(Case[1], 0.5f));
	}
	R.Script->Right.Thumbstick = FVector2D::ZeroVector;
	R.Base->Mappings.Reset();

	// HMD: the headset, in world space; Eye_Target goes out in the rig's space (the actor's, with no rig).
	R.Base->Eyes.Target = EPuppetEyeTarget::HMD;
	R.Script->Head.bTracked = true;
	R.Script->Head.Pose = FTransform(FVector(200, 300, 130));
	R.Step(3);
	const FVector Head = StageToWorld.TransformPosition(FVector(200, 300, 130));
	TestTrue(FString::Printf(TEXT("HMD: the eyes look at the headset ahead (%s vs %s)"), *EyeTarget().ToString(), *Head.ToString()), EyeTarget().Equals(Head, 0.1f));
	const FTransform* Sent = R.Puppet->GetLastFrame().Transforms.Find(TEXT("Eye_Target"));
	TestTrue(TEXT("HMD: Eye_Target is sent in rig space"), Sent && Sent->GetLocation().Equals(Head - FVector(200, 0, 0), 0.1f));
	// Behind the head: the eyes stop at the edge of their range instead of turning into the head.
	R.Script->Head.Pose = FTransform(FVector(190, -300, 100));
	R.Step(2);
	const FVector2D Behind = Angles(EyeTarget());
	TestTrue(FString::Printf(TEXT("HMD behind the head: held at the range edge (yaw %.1f, pitch %.1f)"), Behind.X, Behind.Y), FMath::IsNearlyEqual(FMath::Abs(Behind.X), 35.f, 0.5f) && (EyeTarget() - Eye).Y > 0.f);
	R.Script->Head.Pose = FTransform(FVector(200, 30, 600));
	R.Step(2);
	TestTrue(FString::Printf(TEXT("HMD overhead: held at the top of the range (pitch %.1f)"), Angles(EyeTarget()).Y), FMath::IsNearlyEqual(Angles(EyeTarget()).Y, 25.f, 0.5f));

	// World point.
	R.Base->Eyes.Target = EPuppetEyeTarget::WorldPoint;
	R.Base->Eyes.WorldPoint = FVector(230, 400, 120);
	R.Step(2);
	TestTrue(TEXT("WorldPoint: the eyes look at the point"), EyeTarget().Equals(FVector(230, 400, 120), 0.1f));

	// The other controller: the right one when nobody holds the puppet.
	R.Base->Eyes.Target = EPuppetEyeTarget::OtherController;
	R.Script->Right.Pose = FTransform(FVector(250, 300, 110));
	R.Step(2);
	const FVector RightHand = StageToWorld.TransformPosition(FVector(250, 300, 110));
	TestTrue(FString::Printf(TEXT("OtherController: the right hand when not held (%s)"), *EyeTarget().ToString()), EyeTarget().Equals(RightHand, 0.1f));
	R.Script->Right.Pose = FTransform(FVector(-500, 50, 100));

	// None: no Eye_Target at all.
	R.Base->Eyes.Target = EPuppetEyeTarget::None;
	R.Step(2);
	TestFalse(TEXT("None: no Eye_Target"), R.Puppet->GetLastFrame().Transforms.Contains(TEXT("Eye_Target")));

	// Micro-saccades: small random darts on Eye_Offset, within SaccadeAmount, changing every so often.
	R.Base->Eyes.SaccadeAmount = 0.1f;
	R.Base->Eyes.SaccadeInterval = FVector2D(0.2, 0.4);
	TSet<int32> Seen;
	float Largest = 0.f;
	for (int32 I = 0; I < 180; ++I)
	{
		R.Step();
		const FVector2D O(R.Float(TEXT("Eye_Offset_X")), R.Float(TEXT("Eye_Offset_Y")));
		Largest = FMath::Max(Largest, float(O.Size()));
		Seen.Add(FMath::RoundToInt(O.X * 10000.f));
	}
	TestTrue(FString::Printf(TEXT("saccades stay within the amount (largest %.3f)"), Largest), Largest > 0.f && Largest <= 0.1f + 1e-4f);
	TestTrue(FString::Printf(TEXT("saccades dart every 0.2-0.4 s: %d distinct offsets in 3 s"), Seen.Num()), Seen.Num() >= 7 && Seen.Num() <= 16);
	R.Base->Eyes.SaccadeAmount = 0.f;
	R.Step(2);
	TestEqual(TEXT("saccades off: no offset"), R.Puppet->GetLastFrame().Floats.Contains(TEXT("Eye_Offset_X")), false);

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetAutoBlinkTest, "VRPuppeteer.Puppet.AutoBlink", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetAutoBlinkTest::RunTest(const FString& Parameters)
{
	using namespace PuppetFaceTest;
	FRig R = MakeRig(TEXT("PuppetAutoBlinkTestWorld"), FVector(200, 0, 0));
	R.Base->Eyes.bAutoBlink = true;
	R.Base->Eyes.AutoBlinkInterval = FVector2D(1.0, 1.0);
	R.Base->Eyes.AutoBlinkDuration = 0.2f;

	// Nothing driving the lids: a blink every second, closing fully and opening again.
	float Peak = 0.f;
	int32 ClosedFrames = 0;
	for (int32 I = 0; I < 210; ++I)
	{
		R.Step();
		const float B = R.Float(TEXT("Blink_L"));
		Peak = FMath::Max(Peak, B);
		ClosedFrames += B > 0.9f ? 1 : 0;
		TestTrue(TEXT("both lids together"), FMath::IsNearlyEqual(B, R.Float(TEXT("Blink_R")), 1e-4f));
	}
	TestEqual(FString::Printf(TEXT("3.5 s: three automatic blinks (%d)"), R.Puppet->GetAutoBlinkCount()), R.Puppet->GetAutoBlinkCount(), 3);
	TestTrue(FString::Printf(TEXT("each closes fully (peak %.2f)"), Peak), Peak > 0.99f);
	TestTrue(FString::Printf(TEXT("and only briefly (%d frames over 0.9 in 3 blinks)"), ClosedFrames), ClosedFrames >= 3 && ClosedFrames <= 12);
	R.Step(20);
	TestTrue(TEXT("open between blinks"), R.Float(TEXT("Blink_L")) < 0.01f);

	// A mapped blink held closed: no automatic blinks on top, and the lids stay at the mapped value.
	FPuppetMapping Hand;
	Hand.SourceA = TEXT("R.A");
	Hand.TargetControl = TEXT("Blink_L");
	Hand.Button = EPuppetButtonBehavior::Momentary;
	R.Base->Mappings.Add(Hand);
	R.Profiles->SetBaseProfile(R.Base, TEXT("test")); // re-resolve with the new mapping
	R.Script->Right.A.bPressed = true;
	const int32 Before = R.Puppet->GetAutoBlinkCount();
	R.Step(150);
	TestEqual(TEXT("held mapped blink: no automatic blinks"), R.Puppet->GetAutoBlinkCount(), Before);
	TestTrue(TEXT("held mapped blink: the lid stays shut"), R.Float(TEXT("Blink_L")) > 0.99f);

	// Auto blink off: the lids aren't touched.
	R.Script->Right.A.bPressed = false;
	R.Base->Mappings.Reset();
	R.Base->Eyes.bAutoBlink = false;
	R.Step(90);
	TestEqual(TEXT("auto blink off: Blink not sent"), R.Puppet->GetLastFrame().Floats.Contains(TEXT("Blink_L")), false);

	R.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetSquashTest, "VRPuppeteer.Puppet.Squash", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetSquashTest::RunTest(const FString& Parameters)
{
	using namespace PuppetFaceTest;
	FRig R = MakeRig(TEXT("PuppetSquashTestWorld"), FVector(200, 0, 0));
	AActor* Actor = R.Puppet->GetOwner();
	R.Step(5);
	TestEqual(TEXT("at rest: neutral"), R.Float(TEXT("Squash")), 1.f, 1e-3f);

	// Auto stretch is off by default, and never while held.
	for (int32 I = 0; I < 30; ++I)
	{
		Actor->SetActorLocation(Actor->GetActorLocation() + FVector(5, 0, 0));
		R.Step();
	}
	TestEqual(TEXT("default profile: no auto stretch when moving fast"), R.Float(TEXT("Squash")), 1.f, 1e-3f);
	R.Base->Squash.AutoGain = 0.0012f;
	R.Puppet->BeginRootHold(1);
	for (int32 I = 0; I < 30; ++I)
	{
		R.Puppet->SetHeldWorldTransform(FTransform(Actor->GetActorLocation() + FVector(5, 0, 0)));
		R.Step();
	}
	TestEqual(TEXT("held and swung at 300 cm/s: no auto stretch"), R.Float(TEXT("Squash")), 1.f, 1e-3f);
	R.Puppet->EndRootHold(EPuppetReleaseBehavior::HoverInPlace, FVector::ZeroVector);
	R.Step(60);

	// With AutoGain set, a puppet moving on its own at 300 cm/s along +X stretches by (300 - 60) x 0.0012 = 0.288.
	for (int32 I = 0; I < 60; ++I)
	{
		Actor->SetActorLocation(Actor->GetActorLocation() + FVector(5, 0, 0)); // 300 cm/s at 60 Hz
		R.Step();
	}
	const float Stretched = R.Float(TEXT("Squash"));
	const FVector Axis = R.Puppet->GetSquashAxis();
	TestTrue(FString::Printf(TEXT("auto stretch at 300 cm/s: 1.288 (%.3f)"), Stretched), FMath::IsNearlyEqual(Stretched, 1.288f, 0.01f));
	TestTrue(FString::Printf(TEXT("stretch axis follows the travel, +X (%s)"), *Axis.ToString()), Axis.X > 0.98f);
	const FTransform* SentAxis = R.Puppet->GetLastFrame().Transforms.Find(TEXT("Squash_Axis"));
	TestTrue(TEXT("Squash_Axis is sent"), SentAxis && SentAxis->GetLocation().Equals(Axis, 1e-3f));
	R.Base->Squash.MaxAutoStretch = 0.1f;
	R.Step();
	Actor->SetActorLocation(Actor->GetActorLocation() + FVector(5, 0, 0));
	R.Step();
	TestTrue(TEXT("auto stretch is clamped (MaxAutoStretch 0.1)"), R.Float(TEXT("Squash")) <= 1.1f + 1e-3f);
	R.Base->Squash.MaxAutoStretch = 0.3f;
	R.Step(60); // stopped: back to neutral, axis back to up
	TestEqual(TEXT("stopped: neutral again"), R.Float(TEXT("Squash")), 1.f, 1e-3f);
	TestTrue(TEXT("stopped: the axis eases back to up"), R.Puppet->GetSquashAxis().Z > 0.98f);

	// Landing: a hard landing (the full-squash speed) dips to 0.7, then the spring settles back to 1.
	// At 3.5 Hz, damping 0.35, the dip comes 0.06 s after touchdown and the overshoot (31% of it: 1.09) 0.15 s later.
	R.Puppet->AddLandingSquash(400.f);
	float Lowest = 2.f, Highest = 0.f;
	for (int32 I = 0; I < 8; ++I)
	{
		R.Step();
		Lowest = FMath::Min(Lowest, R.Float(TEXT("Squash")));
	}
	for (int32 I = 0; I < 22; ++I)
	{
		R.Step();
		Highest = FMath::Max(Highest, R.Float(TEXT("Squash")));
	}
	TestTrue(FString::Printf(TEXT("landing at 400 cm/s squashes to 0.70 (%.3f)"), Lowest), FMath::IsNearlyEqual(Lowest, 0.7f, 0.01f));
	TestTrue(FString::Printf(TEXT("then overshoots to about 1.09, jiggly (%.3f)"), Highest), FMath::IsNearlyEqual(Highest, 1.093f, 0.015f));
	TestTrue(TEXT("landing squashes along up"), R.Puppet->GetSquashAxis().Z > 0.98f);
	R.Step(120);
	TestEqual(TEXT("the spring settles back to neutral"), R.Float(TEXT("Squash")), 1.f, 0.005f);
	R.Puppet->AddLandingSquash(100.f);
	Lowest = 2.f;
	for (int32 I = 0; I < 30; ++I)
	{
		R.Step();
		Lowest = FMath::Min(Lowest, R.Float(TEXT("Squash")));
	}
	TestTrue(FString::Printf(TEXT("a gentle landing (100 cm/s) squashes a quarter as much (%.3f)"), Lowest), FMath::IsNearlyEqual(Lowest, 0.925f, 0.01f));
	R.Step(120);

	// Manual: the profile's Squash mapping (e.g. grip force), weighted by ManualBlendWeight, on top of the rest.
	FPuppetMapping Grip;
	Grip.SourceA = TEXT("R.Trigger");
	Grip.TargetControl = TEXT("Squash");
	Grip.OutputMin = 1.f;
	Grip.OutputMax = 0.7f;
	Grip.RestValue = 1.f;
	R.Base->Mappings.Add(Grip);
	R.Profiles->SetBaseProfile(R.Base, TEXT("test"));
	R.Script->Right.Trigger = 1.f;
	R.Step(3);
	TestEqual(TEXT("manual squash: full trigger -> 0.7"), R.Float(TEXT("Squash")), 0.7f, 1e-3f);
	R.Base->Squash.ManualBlendWeight = 0.5f;
	R.Step(2);
	TestEqual(TEXT("manual squash at half weight -> 0.85"), R.Float(TEXT("Squash")), 0.85f, 1e-3f);

	// No squash deformer and no Squash binding: the contract isn't produced.
	R.Script->Right.Trigger = 0.f;
	R.Base->Mappings.Reset();
	R.Puppet->Definition->Controls.RemoveAll([](const FPuppetControlBinding& B) { return B.ContractName == TEXT("Squash"); });
	R.Step(3);
	TestFalse(TEXT("a character with no way to show squash gets none"), R.Puppet->GetLastFrame().Floats.Contains(TEXT("Squash")));

	R.Destroy();
	return true;
}

#endif
