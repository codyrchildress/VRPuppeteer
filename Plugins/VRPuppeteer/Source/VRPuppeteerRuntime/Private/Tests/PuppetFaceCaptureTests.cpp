// Face-capture channels, neutral calibration and the mirror, and the Face Capture auto overlay
// (pushed while Face.Tracked, kept across base switches, not consuming its channel, turning the automatic blink off on
// the puppet it drives). No project content and no phone; the device side is in VRPuppeteerLiveLink's tests.
// Run: -ExecCmds="Automation RunTests VRPuppeteer.Face; Quit"

#include "Misc/AutomationTest.h"

#include "PuppetChannels.h"
#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetFaceCapture.h"
#include "PuppetGrabPoint.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetFaceChannelsTest, "VRPuppeteer.Face.Channels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetFaceChannelsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("61 face curves (52 blendshapes + 9 angles)"), FPuppetFaceState::NumCurves, 61);
	TestEqual(TEXT("curve 17 is JawOpen (the app's order)"), FPuppetFaceState::CurveName(17), FName(TEXT("JawOpen")));
	TestEqual(TEXT("angles start at HeadYaw (52)"), FPuppetFaceState::FirstAngle, 52);

	bool bOk = false;
	FPuppetChannelId Jaw = UPuppetChannelLibrary::ParseChannel(TEXT("face.jawopen"), bOk);
	TestTrue(TEXT("Face.JawOpen parses (case-insensitive)"), bOk && Jaw.Scope == EPuppetChannelScope::Face && Jaw.Field == EPuppetChannelField::FaceCurve);
	TestEqual(TEXT("and prints canonically"), Jaw.ToString(), FString(TEXT("Face.JawOpen")));
	FPuppetChannelId Tracked = UPuppetChannelLibrary::ParseChannel(TEXT("Face.Tracked"), bOk);
	TestTrue(TEXT("Face.Tracked parses"), bOk && Tracked.Field == EPuppetChannelField::Tracked);
	UPuppetChannelLibrary::ParseChannel(TEXT("Face.NotACurve"), bOk);
	TestFalse(TEXT("an unknown face curve does not parse"), bOk);
	UPuppetChannelLibrary::ParseChannel(TEXT("L.JawOpen"), bOk);
	TestFalse(TEXT("face curves only live in the Face scope"), bOk);

	FPuppetInputFrame Frame;
	Frame.Face.Set(EPuppetFaceCurve::JawOpen, 0.4f);
	Frame.Face.Set(EPuppetFaceCurve::HeadYaw, -12.f);
	FPuppetChannelValue V = UPuppetChannelLibrary::ResolveChannel(Frame, Jaw, FPuppetChannelContext());
	TestFalse(TEXT("untracked: the curve reads invalid (mappings settle to rest)"), V.bValid);
	Frame.Face.bTracked = true;
	V = UPuppetChannelLibrary::ResolveChannel(Frame, Jaw, FPuppetChannelContext());
	TestTrue(TEXT("tracked: valid"), V.bValid);
	TestEqual(TEXT("tracked: the value"), V.Scalar, 0.4f);
	TestEqual(TEXT("angles resolve in degrees as stored"), UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, TEXT("Face.HeadYaw")), -12.f);
	TestEqual(TEXT("Face.Tracked"), UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, TEXT("Face.Tracked")), 1.f);

	const TArray<FString> Names = UPuppetChannelLibrary::GetAllChannelNames();
	TestTrue(TEXT("pickers list Face.Tracked and every curve"), Names.Contains(TEXT("Face.Tracked")) && Names.Contains(TEXT("Face.RightEyeRoll")) && Names.Contains(TEXT("Face.EyeBlinkLeft")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetFaceCalibrationTest, "VRPuppeteer.Face.Calibration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetFaceCalibrationTest::RunTest(const FString& Parameters)
{
	auto Idx = [](EPuppetFaceCurve C) { return (int32)C; };
	TArray<float> Raw;
	Raw.Init(0.f, FPuppetFaceState::NumCurves);
	Raw[Idx(EPuppetFaceCurve::JawOpen)] = 0.6f;
	Raw[Idx(EPuppetFaceCurve::EyeBlinkLeft)] = 0.9f;
	Raw[Idx(EPuppetFaceCurve::EyeBlinkRight)] = 0.1f;
	Raw[Idx(EPuppetFaceCurve::HeadYaw)] = 30.f;
	Raw[Idx(EPuppetFaceCurve::HeadPitch)] = 10.f;
	Raw[Idx(EPuppetFaceCurve::LeftEyeYaw)] = 5.f;
	Raw[Idx(EPuppetFaceCurve::RightEyeYaw)] = 7.f;

	FPuppetFaceCalibration C; // a local one: the shared calibration (and its file) is not touched
	TArray<float> Out;
	C.Apply(Raw, Out);
	TestEqual(TEXT("no neutral: values pass through"), Out[Idx(EPuppetFaceCurve::JawOpen)], 0.6f);

	TArray<float> Neutral;
	Neutral.Init(0.f, FPuppetFaceState::NumCurves);
	Neutral[Idx(EPuppetFaceCurve::JawOpen)] = 0.2f;
	Neutral[Idx(EPuppetFaceCurve::EyeBlinkRight)] = 0.2f;
	Neutral[Idx(EPuppetFaceCurve::HeadYaw)] = 5.f;
	C.Neutral = Neutral;
	C.Apply(Raw, Out);
	TestEqual(TEXT("neutral 0.2: 0.6 -> 0.5 ((0.6 - 0.2) / 0.8)"), Out[Idx(EPuppetFaceCurve::JawOpen)], 0.5f, 1e-4f);
	TestEqual(TEXT("below neutral clamps at 0"), Out[Idx(EPuppetFaceCurve::EyeBlinkRight)], 0.f);
	TestEqual(TEXT("angles subtract: 30 - 5"), Out[Idx(EPuppetFaceCurve::HeadYaw)], 25.f, 1e-4f);
	Raw[Idx(EPuppetFaceCurve::JawOpen)] = 1.f;
	C.Apply(Raw, Out);
	TestEqual(TEXT("a full shape still reads 1"), Out[Idx(EPuppetFaceCurve::JawOpen)], 1.f, 1e-4f);

	C.Neutral.Reset();
	C.bMirror = true;
	C.Apply(Raw, Out);
	TestEqual(TEXT("mirror: left blink takes the right eye's value"), Out[Idx(EPuppetFaceCurve::EyeBlinkLeft)], 0.1f);
	TestEqual(TEXT("mirror: right blink takes the left eye's value"), Out[Idx(EPuppetFaceCurve::EyeBlinkRight)], 0.9f);
	TestEqual(TEXT("mirror: yaw turns the other way"), Out[Idx(EPuppetFaceCurve::HeadYaw)], -30.f);
	TestEqual(TEXT("mirror: pitch (a nod) does not"), Out[Idx(EPuppetFaceCurve::HeadPitch)], 10.f);
	TestEqual(TEXT("mirror: eye yaws swap and flip"), Out[Idx(EPuppetFaceCurve::LeftEyeYaw)], -7.f);
	TestEqual(TEXT("mirror: the jaw stays"), Out[Idx(EPuppetFaceCurve::JawOpen)], 1.f);
	bool bNegate = false;
	TestEqual(TEXT("MouthLeft pairs with MouthRight"), FPuppetFaceCalibration::MirrorIndex(Idx(EPuppetFaceCurve::MouthLeft), bNegate), Idx(EPuppetFaceCurve::MouthRight));

	FPuppetFaceCalibration Capture;
	Capture.RequestNeutralCapture();
	TestTrue(TEXT("a capture request waits for a sample"), Capture.IsCaptureRequested());
	// ConsumeCaptureRequest saves to disk, so only check the no-sample case here.
	TestFalse(TEXT("a short sample is not taken as neutral"), Capture.ConsumeCaptureRequest(TArray<float>({ 1.f, 2.f })));
	return true;
}

namespace PuppetFaceCaptureTest
{
	struct FRig
	{
		UWorld* World = nullptr;
		UPuppetInputComponent* Input = nullptr;
		UPuppetScriptedInputSource* Script = nullptr;
		UPuppetProfileSubsystem* Profiles = nullptr;
		UPuppetSystemProfile* System = nullptr;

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

	FRig MakeRig()
	{
		FRig R;
		R.World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PuppetFaceCaptureTestWorld"));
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
		R.Input->DefaultFaceSourceClass.Reset(); // the scripted source supplies the face; no phone, no socket
		R.Input->bLogSessionSummary = false;
		R.Input->RegisterComponent();
		UPuppeteerHandsComponent* Hands = NewObject<UPuppeteerHandsComponent>(Puppeteer, TEXT("Hands"));
		Hands->bDrawGrabDebug = false;
		Hands->RegisterComponent();
		return R;
	}

	UPuppetComponent* MakePuppet(UWorld* World, const FVector& Location, UPuppetDefinition* Definition)
	{
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location));
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorLocation(Location);
		UPuppetComponent* Puppet = NewObject<UPuppetComponent>(Actor, TEXT("Puppet"));
		Puppet->Driver = nullptr;
		Puppet->Definition = Definition;
		Puppet->LatencyContract = NAME_None;
		Puppet->RegisterComponent();
		return Puppet;
	}

	FPuppetMapping Map(const TCHAR* Source, const TCHAR* Target)
	{
		FPuppetMapping M;
		M.SourceA = Source;
		M.TargetControl = Target;
		return M;
	}

	float Value(const UPuppetComponent* Puppet, FName Contract)
	{
		const float* V = Puppet->GetLastFrame().Floats.Find(Contract);
		return V ? *V : -999.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetFaceAutoOverlayTest, "VRPuppeteer.Face.AutoOverlay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetFaceAutoOverlayTest::RunTest(const FString& Parameters)
{
	using namespace PuppetFaceCaptureTest;
	FRig R = MakeRig();

	// The lids are bound, so the automatic blink runs on this puppet (every 0.1 s, to see it quickly).
	UPuppetDefinition* Definition = NewObject<UPuppetDefinition>(GetTransientPackage(), TEXT("FaceTestDefinition"));
	for (const TCHAR* Lid : { TEXT("Blink_L"), TEXT("Blink_R") })
	{
		FPuppetControlBinding& B = Definition->Controls.AddDefaulted_GetRef();
		B.ContractName = Lid;
		B.RigControl = Lid;
	}
	UPuppetComponent* Puppet = MakePuppet(R.World, FVector(200, 0, 0), Definition);

	UPuppetProfile* Face = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestFaceCapture"));
	Face->bOverlayOnly = true;
	Face->bSuppressAutoBlink = true;
	Face->bSuppressSaccades = true;
	Face->Mappings.Add(Map(TEXT("Face.JawOpen"), TEXT("Jaw")));
	Face->Mappings.Add(Map(TEXT("Face.EyeBlinkLeft"), TEXT("Blink_L")));
	Face->Mappings.Add(Map(TEXT("Face.EyeBlinkRight"), TEXT("Blink_R")));
	FPuppetChord& Auto = R.System->AutoOverlays.AddDefaulted_GetRef();
	Auto.HoldChannel = TEXT("Face.Tracked");
	Auto.Overlay = Face;
	Auto.BlendInTime = 0.2f;
	Auto.BlendOutTime = 0.2f;

	UPuppetProfile* Base = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestBase"));
	Base->Mappings.Add(Map(TEXT("R.Trigger"), TEXT("Jaw")));
	Base->Mappings.Add(Map(TEXT("Face.Tracked"), TEXT("Custom_SeesTracked")));
	Base->Eyes.AutoBlinkInterval = FVector2D(0.1, 0.1);
	Base->Eyes.AutoBlinkDuration = 0.1f;
	R.Profiles->SetBaseProfile(Base, TEXT("test"));

	// No face: the trigger has the jaw, and the automatic blink closes the lids now and then.
	R.Script->Right.Trigger = 0.7f;
	float MaxAutoBlink = 0.f;
	for (int32 I = 0; I < 40; ++I)
	{
		R.Step();
		MaxAutoBlink = FMath::Max(MaxAutoBlink, Value(Puppet, TEXT("Blink_L")));
	}
	TestEqual(TEXT("no face: the stack is the base alone"), R.Profiles->GetStack().Num(), 1);
	TestEqual(TEXT("no face: the trigger opens the jaw"), Value(Puppet, TEXT("Jaw")), 0.7f, 0.001f);
	TestTrue(FString::Printf(TEXT("no face: the automatic blink runs (peak %.2f)"), MaxAutoBlink), MaxAutoBlink > 0.5f);

	// The phone sees a face: Face Capture comes on by itself and takes the jaw and the lids.
	R.Script->Face.bTracked = true;
	R.Script->Face.Set(EPuppetFaceCurve::JawOpen, 0.25f);
	R.Script->Face.Set(EPuppetFaceCurve::EyeBlinkLeft, 0.f);
	R.Script->Face.Set(EPuppetFaceCurve::EyeBlinkRight, 0.f);
	R.Step();
	TestTrue(TEXT("tracked: the auto overlay is pushed"), R.Profiles->GetStack().Num() == 2 && R.Profiles->GetStack()[1].bAuto);
	R.Step(15);
	TestEqual(TEXT("tracked: fully blended in after 0.2 s"), R.Profiles->GetStack().Num() > 1 ? R.Profiles->GetStack()[1].Weight : -1.f, 1.f);
	TestEqual(TEXT("tracked: the face has the jaw"), Value(Puppet, TEXT("Jaw")), 0.25f, 0.001f);
	TestEqual(TEXT("its channel is not consumed: the base still sees Face.Tracked"), Value(Puppet, TEXT("Custom_SeesTracked")), 1.f);
	float MaxWhileFace = 0.f;
	for (int32 I = 0; I < 40; ++I)
	{
		R.Step();
		MaxWhileFace = FMath::Max(MaxWhileFace, Value(Puppet, TEXT("Blink_L")));
	}
	TestTrue(FString::Printf(TEXT("tracked, eyes open: no automatic blink (peak %.3f)"), MaxWhileFace), MaxWhileFace < 0.01f);
	R.Script->Face.Set(EPuppetFaceCurve::EyeBlinkLeft, 1.f);
	R.Step();
	TestEqual(TEXT("tracked: the performer's wink closes the left lid"), Value(Puppet, TEXT("Blink_L")), 1.f, 0.001f);
	TestEqual(TEXT("tracked: ... and only the left"), Value(Puppet, TEXT("Blink_R")), 0.f, 0.001f);

	// Switching the base keeps it (auto overlays are not the old base's chords).
	UPuppetProfile* Other = NewObject<UPuppetProfile>(GetTransientPackage(), TEXT("TestOtherBase"));
	Other->Mappings.Add(Map(TEXT("R.Trigger"), TEXT("Jaw")));
	R.Profiles->SetBaseProfile(Other, TEXT("test"));
	R.Step(2);
	TestTrue(TEXT("base switch: Face Capture stays in"), R.Profiles->GetStack().Num() == 2 && R.Profiles->GetStack()[1].bActive);
	AddInfo(TEXT("stack with a face: ") + R.Profiles->DescribeStack());

	// Face lost: it blends out and leaves; the trigger has the jaw again.
	R.Script->Face.bTracked = false;
	R.Step(20);
	TestEqual(TEXT("lost: Face Capture blended out and popped"), R.Profiles->GetStack().Num(), 1);
	TestEqual(TEXT("lost: the trigger has the jaw again"), Value(Puppet, TEXT("Jaw")), 0.7f, 0.001f);

	// Re-perform clears overlays; with the face still tracked it comes straight back.
	R.Script->Face.bTracked = true;
	R.Step(2);
	R.Profiles->ClearOverlays();
	R.Step(2);
	TestTrue(TEXT("after ClearOverlays, a tracked face re-pushes it"), R.Profiles->GetStack().Num() == 2);

	R.Destroy();
	return true;
}

#endif
