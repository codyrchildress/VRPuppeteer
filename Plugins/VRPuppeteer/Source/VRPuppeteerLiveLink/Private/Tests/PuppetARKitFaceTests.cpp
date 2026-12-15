// Automation tests, device side: the Live Link Face (ARKit) packet format, the UDP listener over loopback, and the
// face source turning a packet into Face.* values (radians to degrees). No phone needed.
// Run: -ExecCmds="Automation RunTests VRPuppeteer.Face; Quit"

#include "Misc/AutomationTest.h"

#include "Common/UdpSocketBuilder.h"
#include "HAL/PlatformProcess.h"
#include "IPAddress.h"
#include "PuppetARKitFaceReceiver.h"
#include "PuppetARKitFaceSource.h"
#include "PuppetFaceCapture.h"
#include "PuppetInputTypes.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PuppetARKitFaceTest
{
	/** Ports well away from the app's 11111, so a running editor listening for the real phone is not disturbed. */
	constexpr int32 ReceiverPort = 21311;
	constexpr int32 SourcePort = 21312;

	FPuppetARKitFacePacket MakePacket(const FString& Subject, float Jaw, float HeadYawRadians)
	{
		FPuppetARKitFacePacket P;
		P.DeviceId = TEXT("TEST-DEVICE");
		P.SubjectName = Subject;
		P.FrameNumber = 1234;
		P.RateNumerator = 60;
		P.Values.Init(0.f, FPuppetARKitFacePacket::NumCurves);
		P.Values[(int32)EPuppetFaceCurve::JawOpen] = Jaw;
		P.Values[(int32)EPuppetFaceCurve::EyeBlinkLeft] = 0.75f;
		P.Values[(int32)EPuppetFaceCurve::HeadYaw] = HeadYawRadians;
		P.Values[(int32)EPuppetFaceCurve::HeadRoll] = FMath::DegreesToRadians(10.f); // the app's sense: top to the right
		return P;
	}

	/** Send a datagram to localhost:Port from a throwaway socket. */
	bool SendLoopback(const TArray<uint8>& Bytes, int32 Port)
	{
		ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		FSocket* Sender = FUdpSocketBuilder(TEXT("VRPuppeteer face test sender")).Build();
		if (!Subsystem || !Sender)
		{
			return false;
		}
		TSharedRef<FInternetAddr> To = Subsystem->CreateInternetAddr();
		bool bValid = false;
		To->SetIp(TEXT("127.0.0.1"), bValid);
		To->SetPort(Port);
		int32 Sent = 0;
		const bool bOk = Sender->SendTo(Bytes.GetData(), Bytes.Num(), Sent, *To) && Sent == Bytes.Num();
		Sender->Close();
		Subsystem->DestroySocket(Sender);
		return bOk;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetARKitPacketTest, "VRPuppeteer.Face.Packet", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetARKitPacketTest::RunTest(const FString& Parameters)
{
	using namespace PuppetARKitFaceTest;
	TestEqual(TEXT("the app's curve count matches the face state's"), FPuppetARKitFacePacket::NumCurves, FPuppetFaceState::NumCurves);

	const FPuppetARKitFacePacket Sent = MakePacket(TEXT("Sample iPhone"), 0.42f, 0.3f);
	const TArray<uint8> Bytes = Sent.Serialize();
	// 1 version + (4 + 11) device + (4 + 13) subject + 16 frame time + 1 count + 61 * 4 floats.
	TestEqual(TEXT("packet size"), Bytes.Num(), 1 + 15 + 17 + 16 + 1 + 61 * 4);
	TestEqual(TEXT("version byte first"), (int32)Bytes[0], 6);
	TestEqual(TEXT("big-endian string length"), (int32)Bytes[4], 11);

	FPuppetARKitFacePacket Got;
	FString Why;
	TestTrue(TEXT("round trip parses"), FPuppetARKitFacePacket::Parse(Bytes.GetData(), Bytes.Num(), Got, &Why));
	TestEqual(TEXT("subject (UTF-8, with an apostrophe)"), Got.SubjectName, Sent.SubjectName);
	TestEqual(TEXT("device id"), Got.DeviceId, Sent.DeviceId);
	TestEqual(TEXT("frame number"), Got.FrameNumber, 1234);
	TestEqual(TEXT("JawOpen"), Got.Values[(int32)EPuppetFaceCurve::JawOpen], 0.42f);
	TestEqual(TEXT("HeadYaw (radians, as sent)"), Got.Values[(int32)EPuppetFaceCurve::HeadYaw], 0.3f);

	TArray<uint8> Bad = Bytes;
	Bad[0] = 5;
	TestFalse(TEXT("another version is refused"), FPuppetARKitFacePacket::Parse(Bad.GetData(), Bad.Num(), Got, &Why));
	AddInfo(TEXT("version 5: ") + Why);
	TestFalse(TEXT("a cut-short packet is refused"), FPuppetARKitFacePacket::Parse(Bytes.GetData(), Bytes.Num() - 3, Got, &Why));
	AddInfo(TEXT("cut short: ") + Why);
	TArray<uint8> Huge = Bytes;
	Huge[1] = 0x7f; // a string length of ~2 GB must not be trusted
	TestFalse(TEXT("an absurd string length is refused"), FPuppetARKitFacePacket::Parse(Huge.GetData(), Huge.Num(), Got, &Why));
	TestFalse(TEXT("an empty packet is refused"), FPuppetARKitFacePacket::Parse(Bytes.GetData(), 0, Got, &Why));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetARKitReceiverTest, "VRPuppeteer.Face.Receiver", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetARKitReceiverTest::RunTest(const FString& Parameters)
{
	using namespace PuppetARKitFaceTest;
	TSharedRef<FPuppetARKitFaceReceiver> Receiver = FPuppetARKitFaceReceiver::Acquire(ReceiverPort);
	if (!TestTrue(TEXT("listening on the test port"), Receiver->IsListening()))
	{
		AddInfo(Receiver->GetError());
		return true;
	}
	TestTrue(TEXT("a second Acquire shares the listener"), &FPuppetARKitFaceReceiver::Acquire(ReceiverPort).Get() == &Receiver.Get());

	TestTrue(TEXT("sent phone A"), SendLoopback(MakePacket(TEXT("PhoneA"), 0.2f, 0.f).Serialize(), ReceiverPort));
	TestTrue(TEXT("sent a junk datagram"), SendLoopback({ 1, 2, 3 }, ReceiverPort));
	TestTrue(TEXT("sent phone B"), SendLoopback(MakePacket(TEXT("PhoneB"), 0.9f, 0.f).Serialize(), ReceiverPort));
	for (int32 Try = 0; Try < 50 && Receiver->GetDevices().Num() < 2; ++Try)
	{
		FPlatformProcess::Sleep(0.01f);
		++GFrameCounter; // Poll reads once per engine frame
		Receiver->Poll();
	}
	TestEqual(TEXT("both phones heard"), Receiver->GetDevices().Num(), 2);
	const FPuppetARKitFaceReceiver::FDevice* A = Receiver->FindDevice(TEXT("PhoneA"));
	TestTrue(TEXT("phone A's jaw"), A && FMath::IsNearlyEqual(A->Values[(int32)EPuppetFaceCurve::JawOpen], 0.2f));
	const FPuppetARKitFaceReceiver::FDevice* Latest = Receiver->FindDevice(FString());
	TestTrue(TEXT("no subject named: the phone heard last (B)"), Latest && Latest->SubjectName == TEXT("PhoneB"));
	TestEqual(TEXT("the junk datagram was counted, not used"), Receiver->GetBadPackets(), (int64)1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetARKitSourceTest, "VRPuppeteer.Face.Source", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetARKitSourceTest::RunTest(const FString& Parameters)
{
	using namespace PuppetARKitFaceTest;
	// The shared calibration may hold the performer's neutral face; set it aside (in memory only) for the test.
	FPuppetFaceCalibration& Calibration = FPuppetFaceCalibration::Get();
	const TArray<float> SavedNeutral = Calibration.Neutral;
	const bool bSavedMirror = Calibration.bMirror;
	Calibration.Neutral.Reset();
	Calibration.bMirror = false;

	UPuppetARKitFaceSource* Source = NewObject<UPuppetARKitFaceSource>(GetTransientPackage());
	Source->Input = EPuppetFaceInput::Receiver;
	Source->Port = SourcePort;
	Source->Timeout = 0.5f;
	Source->BeginSource(nullptr);

	FPuppetInputFrame Frame;
	++GFrameCounter;
	Source->FillFrame(Frame, 1.f / 60.f);
	TestFalse(TEXT("nothing sent yet: no face"), Frame.Face.bTracked);

	TestTrue(TEXT("sent a face"), SendLoopback(MakePacket(TEXT("TestPhone"), 0.5f, FMath::DegreesToRadians(30.f)).Serialize(), SourcePort));
	for (int32 Try = 0; Try < 50 && !Frame.Face.bTracked; ++Try)
	{
		FPlatformProcess::Sleep(0.01f);
		++GFrameCounter;
		Frame = FPuppetInputFrame();
		Source->FillFrame(Frame, 1.f / 60.f);
	}
	TestTrue(TEXT("the face arrives"), Frame.Face.bTracked);
	TestEqual(TEXT("Face.JawOpen"), Frame.Face.Get(EPuppetFaceCurve::JawOpen), 0.5f, 1e-4f);
	TestEqual(TEXT("Face.EyeBlinkLeft"), Frame.Face.Get(EPuppetFaceCurve::EyeBlinkLeft), 0.75f, 1e-4f);
	TestEqual(TEXT("Face.HeadYaw in degrees"), Frame.Face.Get(EPuppetFaceCurve::HeadYaw), 30.f, 0.01f);
	TestEqual(TEXT("Face.HeadRoll flipped from the app's sense (+ = top toward the performer's left)"), Frame.Face.Get(EPuppetFaceCurve::HeadRoll), -10.f, 0.01f);
	AddInfo(Source->GetDebugStatus());

	// Mirror: the left blink now comes from the right eye (0), yaw flips.
	Calibration.bMirror = true;
	TestTrue(TEXT("sent again"), SendLoopback(MakePacket(TEXT("TestPhone"), 0.5f, FMath::DegreesToRadians(30.f)).Serialize(), SourcePort));
	FPlatformProcess::Sleep(0.05f);
	++GFrameCounter;
	Frame = FPuppetInputFrame();
	Source->FillFrame(Frame, 1.f / 60.f);
	TestEqual(TEXT("mirrored: left blink from the right eye"), Frame.Face.Get(EPuppetFaceCurve::EyeBlinkLeft), 0.f, 1e-4f);
	TestEqual(TEXT("mirrored: right blink from the left eye"), Frame.Face.Get(EPuppetFaceCurve::EyeBlinkRight), 0.75f, 1e-4f);
	TestEqual(TEXT("mirrored: yaw flips"), Frame.Face.Get(EPuppetFaceCurve::HeadYaw), -30.f, 0.01f);
	TestEqual(TEXT("mirrored: roll flips too"), Frame.Face.Get(EPuppetFaceCurve::HeadRoll), 10.f, 0.01f);
	Calibration.bMirror = false;

	// Silence: after the timeout the face is lost, and the last values stay for the readout.
	FPlatformProcess::Sleep(0.6f);
	++GFrameCounter;
	Frame = FPuppetInputFrame();
	Source->FillFrame(Frame, 1.f / 60.f);
	TestFalse(TEXT("no packet for longer than the timeout: lost"), Frame.Face.bTracked);
	TestEqual(TEXT("lost: last values kept"), Frame.Face.Curves.Num(), FPuppetFaceState::NumCurves);

	Source->EndSource();
	Calibration.Neutral = SavedNeutral;
	Calibration.bMirror = bSavedMirror;
	return true;
}

#endif
