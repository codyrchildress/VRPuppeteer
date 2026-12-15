// Automation tests for the input layer pieces that can be checked without hardware.
// Run: Session Frontend > Automation > "VRPuppeteer", or
//   UnrealEditor-Cmd.exe <project> -ExecCmds="Automation RunTests VRPuppeteer; Quit" -unattended -nullrhi

#include "Misc/AutomationTest.h"

#include "HeadMountedDisplayTypes.h"
#include "PuppetChannels.h"
#include "PuppetInputSessionStats.h"
#include "PuppetInputSource.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetChannelParseTest, "VRPuppeteer.Input.ChannelParse", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetChannelParseTest::RunTest(const FString& Parameters)
{
	// Every registered name parses and round-trips to itself.
	for (const FString& Name : UPuppetChannelLibrary::GetAllChannelNames())
	{
		bool bOk = false;
		const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Name, bOk);
		TestTrue(FString::Printf(TEXT("parse %s"), *Name), bOk);
		TestEqual(FString::Printf(TEXT("round trip %s"), *Name), Id.ToString(), Name);
	}

	// Spec examples, case-insensitivity and aliases.
	const TCHAR* Good[] = { TEXT("L.Trigger"), TEXT("R.Curl.Middle"), TEXT("R.Thumbstick.X"), TEXT("L.Pose"), TEXT("Head.Pose"),
		TEXT("R.Velocity"), TEXT("R.Speed"), TEXT("R.Pose.SinceGrab"), TEXT("Hands.Distance"), TEXT("r.gripforce"), TEXT("R.GripValue"), TEXT("Custom.Foo") };
	for (const TCHAR* Name : Good)
	{
		bool bOk = false;
		UPuppetChannelLibrary::ParseChannel(Name, bOk);
		TestTrue(FString::Printf(TEXT("parse %s"), Name), bOk);
	}

	// Fields in the wrong scope and junk are rejected.
	const TCHAR* Bad[] = { TEXT("Head.Trigger"), TEXT("Hands.Pose"), TEXT("L.Distance"), TEXT("X.Trigger"), TEXT("Trigger"), TEXT("R.Nope") };
	for (const TCHAR* Name : Bad)
	{
		bool bOk = true;
		UPuppetChannelLibrary::ParseChannel(Name, bOk);
		TestFalse(FString::Printf(TEXT("reject %s"), Name), bOk);
	}

	// Resolve against a frame.
	FPuppetInputFrame Frame;
	Frame.Right.Trigger = 0.7f;
	Frame.Right.Curl.Middle = 0.9f;
	Frame.Right.bCurlValid = true;
	Frame.Right.Thumbstick = FVector2D(0.25, -0.5);
	Frame.Left.bTracked = Frame.Right.bTracked = true;
	Frame.Left.Pose.SetLocation(FVector(0, 0, 0));
	Frame.Right.Pose.SetLocation(FVector(30, 40, 0));
	Frame.Custom.Add(TEXT("Foo"), 2.5f);

	TestEqual(TEXT("R.Trigger"), UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, TEXT("R.Trigger")), 0.7f);
	TestEqual(TEXT("R.Curl.Middle"), UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, TEXT("R.Curl.Middle")), 0.9f);
	TestEqual(TEXT("R.Thumbstick.Y"), UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, TEXT("R.Thumbstick.Y")), -0.5f);
	TestEqual(TEXT("Hands.Distance"), UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, TEXT("Hands.Distance")), 50.f, 0.01f);
	TestEqual(TEXT("Custom.Foo"), UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, TEXT("Custom.Foo")), 2.5f);

	bool bOk = false;
	const FPuppetChannelId LeftCurl = UPuppetChannelLibrary::ParseChannel(TEXT("L.Curl.Index"), bOk);
	TestFalse(TEXT("curl invalid when bCurlValid is false"), UPuppetChannelLibrary::ResolveChannel(Frame, LeftCurl, FPuppetChannelContext()).bValid);

	return true;
}

namespace
{
	// Synthetic hand: each finger is a chain of 4 bones along +X; every joint bends by the same angle about Y.
	TArray<FVector> MakeHand(float BendPerJointDeg)
	{
		TArray<FVector> K;
		K.SetNumZeroed(EHandKeypointCount);

		auto Chain = [&K, BendPerJointDeg](std::initializer_list<EHandKeypoint> Joints, const FVector& Base)
		{
			FVector P = Base;
			FVector Dir = FVector::ForwardVector;
			bool bFirst = true;
			for (EHandKeypoint J : Joints)
			{
				K[static_cast<int32>(J)] = P;
				if (!bFirst)
				{
					Dir = Dir.RotateAngleAxis(BendPerJointDeg, FVector::RightVector);
				}
				bFirst = false;
				P += Dir * 3.f;
			}
		};

		Chain({ EHandKeypoint::ThumbMetacarpal, EHandKeypoint::ThumbProximal, EHandKeypoint::ThumbDistal, EHandKeypoint::ThumbTip }, FVector(0, -4, 0));
		Chain({ EHandKeypoint::IndexMetacarpal, EHandKeypoint::IndexProximal, EHandKeypoint::IndexIntermediate, EHandKeypoint::IndexDistal, EHandKeypoint::IndexTip }, FVector(0, -2, 0));
		Chain({ EHandKeypoint::MiddleMetacarpal, EHandKeypoint::MiddleProximal, EHandKeypoint::MiddleIntermediate, EHandKeypoint::MiddleDistal, EHandKeypoint::MiddleTip }, FVector(0, 0, 0));
		Chain({ EHandKeypoint::RingMetacarpal, EHandKeypoint::RingProximal, EHandKeypoint::RingIntermediate, EHandKeypoint::RingDistal, EHandKeypoint::RingTip }, FVector(0, 2, 0));
		Chain({ EHandKeypoint::LittleMetacarpal, EHandKeypoint::LittleProximal, EHandKeypoint::LittleIntermediate, EHandKeypoint::LittleDistal, EHandKeypoint::LittleTip }, FVector(0, 4, 0));
		return K;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetCurlTest, "VRPuppeteer.Input.FingerCurl", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetCurlTest::RunTest(const FString& Parameters)
{
	const float ThumbMax = 110.f, FingerMax = 230.f, Open = 10.f;
	FPuppetFingerCurl Curl;

	// Straight hand -> all open.
	TestTrue(TEXT("compute open"), UPuppetHandCurlSource::ComputeCurl(MakeHand(0.f), ThumbMax, FingerMax, Open, Curl));
	TestEqual(TEXT("open index"), Curl.Index, 0.f, 0.01f);
	TestEqual(TEXT("open thumb"), Curl.Thumb, 0.f, 0.01f);

	// Fingers: 3 bent joints. 80 deg each = 240 total >= max -> closed. Thumb: 2 bent joints, 160 > 110 -> closed.
	TestTrue(TEXT("compute fist"), UPuppetHandCurlSource::ComputeCurl(MakeHand(80.f), ThumbMax, FingerMax, Open, Curl));
	TestEqual(TEXT("fist middle"), Curl.Middle, 1.f, 0.01f);
	TestEqual(TEXT("fist pinky"), Curl.Pinky, 1.f, 0.01f);
	TestEqual(TEXT("fist thumb"), Curl.Thumb, 1.f, 0.01f);

	// Half: 40 deg per joint -> fingers (120-10)/(230-10) = 0.5; thumb (80-10)/(110-10) = 0.7.
	TestTrue(TEXT("compute half"), UPuppetHandCurlSource::ComputeCurl(MakeHand(40.f), ThumbMax, FingerMax, Open, Curl));
	TestEqual(TEXT("half ring"), Curl.Ring, 0.5f, 0.01f);
	TestEqual(TEXT("half thumb"), Curl.Thumb, 0.7f, 0.01f);

	// Incomplete joint data is rejected.
	TArray<FVector> Short;
	Short.SetNumZeroed(10);
	TestFalse(TEXT("reject short joint array"), UPuppetHandCurlSource::ComputeCurl(Short, ThumbMax, FingerMax, Open, Curl));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetSessionStatsTest, "VRPuppeteer.Input.SessionStats", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetSessionStatsTest::RunTest(const FString& Parameters)
{
	// 100 frames: the right trigger sweeps 0 -> 1, A is pressed twice, right curl is valid and the index finger sweeps.
	// Everything on the left stays at rest and untracked.
	FPuppetInputSessionStats Stats;
	for (int32 I = 0; I < 100; ++I)
	{
		FPuppetInputFrame F;
		// Head drops out for frames 30..39. Right moves 1 cm a frame, then holds still from frame 80.
		F.Head.bTracked = I < 30 || I >= 40;
		F.Head.Pose.SetLocation(FVector(0, 0, 160 + I * 0.1));
		F.Right.bTracked = true;
		F.Right.Pose.SetLocation(FVector(FMath::Min(I, 80), 0, 100));
		F.Right.Trigger = I / 99.f;
		F.Right.A.bPressed = (I >= 10 && I < 20) || (I >= 50 && I < 60);
		F.Right.A.bTouched = I >= 5 && I < 70;
		F.Right.bCurlValid = true;
		F.Right.Curl.Index = I / 99.f;
		Stats.AddFrame(F, I / 90.0);
	}

	TestEqual(TEXT("frame count"), Stats.GetFrameCount(), (int64)100);
	const FPuppetInputSessionStats::FHandStats& R = Stats.GetHand(EPuppetHand::Right);
	TestEqual(TEXT("right tracked frames"), R.Pose.TrackedFrames, (int64)100);
	TestTrue(TEXT("right largest jump is 1 cm"), FMath::IsNearlyEqual(R.Pose.MaxJump, 1.f, 1e-3f));
	TestEqual(TEXT("right unchanged-pose frames"), R.Pose.StaleFrames, (int64)19);
	TestEqual(TEXT("right dropouts"), R.Pose.Dropouts, 0);
	TestEqual(TEXT("head dropouts"), Stats.GetHead().Dropouts, 1);
	TestEqual(TEXT("head tracked frames"), Stats.GetHead().TrackedFrames, (int64)90);
	TestTrue(TEXT("head jump ignores the gap"), Stats.GetHead().MaxJump < 0.2f);
	TestEqual(TEXT("A presses counted on rising edges"), R.A.Presses, 2);
	TestEqual(TEXT("A touches"), R.A.Touches, 1);
	TestTrue(TEXT("trigger range"), FMath::IsNearlyEqual(R.Trigger.Min, 0.f) && FMath::IsNearlyEqual(R.Trigger.Max, 1.f));
	TestEqual(TEXT("curl valid frames"), R.CurlValidFrames, (int64)100);
	TestTrue(TEXT("index curl moved"), R.Curl[(int32)EPuppetFinger::Index].Moved());
	TestFalse(TEXT("middle curl did not move"), R.Curl[(int32)EPuppetFinger::Middle].Moved());

	const FString Summary = Stats.BuildSummary();
	TestTrue(TEXT("summary lists untracked left"), Summary.Contains(TEXT("L.Tracked")));
	TestTrue(TEXT("summary lists unmoved right grip"), Summary.Contains(TEXT("R.Grip,")));
	TestTrue(TEXT("summary lists right middle curl"), Summary.Contains(TEXT("R.Curl.middle")));
	TestFalse(TEXT("summary does not list right trigger"), Summary.Contains(TEXT("R.Trigger,")));
	TestFalse(TEXT("summary does not list right A press"), Summary.Contains(TEXT("R.A.Press")));
	TestFalse(TEXT("summary does not list right index curl"), Summary.Contains(TEXT("R.Curl.index")));
	TestFalse(TEXT("head was tracked"), Summary.Contains(TEXT("Head.Tracked")));
	AddInfo(Summary);

	Stats.Reset();
	TestEqual(TEXT("reset clears frames"), Stats.GetFrameCount(), (int64)0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
