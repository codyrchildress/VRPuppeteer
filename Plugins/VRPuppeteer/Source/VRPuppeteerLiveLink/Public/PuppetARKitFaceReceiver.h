// VRPuppeteer — a listener for the Live Link Face app's ARKit stream.
// The iPhone app ("Live Link (ARKit)" mode) sends one UDP packet per captured frame to port 11111: the packet version,
// the phone's device id and subject name, a frame time, then 61 big-endian floats (52 blendshapes, head and eye
// angles in radians). The engine's own receiver (Apple ARKit Face Support) ships only as an editor library, so a
// packaged Windows game could not use it; this one works in the editor, in Play and in a packaged build.

#pragma once

#include "CoreMinimal.h"

class FSocket;

/** One decoded packet. */
struct VRPUPPETEERLIVELINK_API FPuppetARKitFacePacket
{
	/** The packet layout this parser reads (the Live Link Face app's, since UE 4.25). */
	static constexpr uint8 Version = 6;
	/** Curves per packet: ARKit's 52 blendshapes + head yaw / pitch / roll + each eye's yaw / pitch / roll. */
	static constexpr int32 NumCurves = 61;

	FString DeviceId;
	FString SubjectName;
	int32 FrameNumber = 0;
	float SubFrame = 0.f;
	int32 RateNumerator = 60;
	int32 RateDenominator = 1;
	/** NumCurves values in EPuppetFaceCurve order; angles in radians as sent. */
	TArray<float> Values;

	/** Decode a packet. False (with a reason) for anything that isn't a complete version-6 packet. */
	static bool Parse(const uint8* Data, int32 NumBytes, FPuppetARKitFacePacket& Out, FString* OutError = nullptr);
	/** Encode a packet exactly as the app does (tests and the fake phone use this). */
	TArray<uint8> Serialize() const;
};

/**
 * One UDP listener per port, shared by every face source that asks for that port (the editor input host's and the
 * play pawn's). Poll it each frame; it drains the socket once per engine frame and keeps each phone's latest sample.
 */
class VRPUPPETEERLIVELINK_API FPuppetARKitFaceReceiver
{
public:
	/** A phone, keyed by subject name. */
	struct FDevice
	{
		FString SubjectName;
		FString DeviceId;
		FString Address;
		/** The latest values (radians for angles). */
		TArray<float> Values;
		double LastReceiveTime = 0.0;
		int64 Packets = 0;
		/** Packets per second, smoothed. */
		float RateHz = 0.f;
	};

	/** The shared receiver for a port, opening its socket if nobody holds it yet. Check IsListening(). */
	static TSharedRef<FPuppetARKitFaceReceiver> Acquire(int32 Port);

	~FPuppetARKitFaceReceiver();

	bool IsListening() const { return Socket != nullptr; }
	int32 GetPort() const { return Port; }
	/** Why the socket could not open (e.g. the port is taken by the Live Link panel's Apple ARKit source). */
	const FString& GetError() const { return Error; }

	/** Try to open the socket again if it failed (the other listener may be gone). True if listening. */
	bool Open();

	/** Read every waiting packet (once per engine frame, however many sources call it). */
	void Poll();

	const TMap<FString, FDevice>& GetDevices() const { return Devices; }
	/** A device by subject name; empty = the one heard from most recently. Null if none. */
	const FDevice* FindDevice(const FString& SubjectName) const;

	int64 GetBadPackets() const { return BadPackets; }
	const FString& GetLastPacketError() const { return LastPacketError; }

	/** Feed a datagram as if it had arrived (tests). */
	void ReceiveDatagram(const uint8* Data, int32 NumBytes, const FString& From);

private:
	explicit FPuppetARKitFaceReceiver(int32 InPort);

	int32 Port = 0;
	FSocket* Socket = nullptr;
	FString Error;
	TArray<uint8> Buffer;
	TMap<FString, FDevice> Devices;
	uint64 LastPollFrame = MAX_uint64;
	int64 BadPackets = 0;
	FString LastPacketError;
};
