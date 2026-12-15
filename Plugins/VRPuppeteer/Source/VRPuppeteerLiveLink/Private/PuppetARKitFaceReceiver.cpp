#include "PuppetARKitFaceReceiver.h"

#include "Common/UdpSocketBuilder.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "VRPuppeteerLog.h"

namespace PuppetARKitWire
{
	/** Big-endian reader that stops (and stays stopped) at the end of the buffer. */
	struct FReader
	{
		const uint8* Data;
		int32 Num;
		int32 Offset = 0;
		bool bOverflow = false;

		bool Need(int32 Bytes)
		{
			if (bOverflow || Bytes < 0 || Offset + Bytes > Num)
			{
				bOverflow = true;
				return false;
			}
			return true;
		}
		uint8 U8()
		{
			return Need(1) ? Data[Offset++] : 0;
		}
		uint32 U32()
		{
			if (!Need(4))
			{
				return 0;
			}
			const uint32 V = (uint32(Data[Offset]) << 24) | (uint32(Data[Offset + 1]) << 16) | (uint32(Data[Offset + 2]) << 8) | uint32(Data[Offset + 3]);
			Offset += 4;
			return V;
		}
		int32 I32() { return int32(U32()); }
		float F32()
		{
			const uint32 Bits = U32();
			float V;
			FMemory::Memcpy(&V, &Bits, 4);
			return V;
		}
		FString Str()
		{
			const int32 Len = I32();
			if (!Need(Len))
			{
				return FString();
			}
			const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Data + Offset), Len);
			Offset += Len;
			return FString(Converted.Length(), Converted.Get());
		}
	};

	struct FWriter
	{
		TArray<uint8> Bytes;
		void U8(uint8 V) { Bytes.Add(V); }
		void U32(uint32 V)
		{
			Bytes.Add(uint8(V >> 24)); Bytes.Add(uint8(V >> 16)); Bytes.Add(uint8(V >> 8)); Bytes.Add(uint8(V));
		}
		void F32(float V)
		{
			uint32 Bits;
			FMemory::Memcpy(&Bits, &V, 4);
			U32(Bits);
		}
		void Str(const FString& S)
		{
			const FTCHARToUTF8 Converted(*S);
			U32(uint32(Converted.Length()));
			Bytes.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
		}
	};
}

bool FPuppetARKitFacePacket::Parse(const uint8* Data, int32 NumBytes, FPuppetARKitFacePacket& Out, FString* OutError)
{
	auto Fail = [OutError](const FString& Why)
	{
		if (OutError)
		{
			*OutError = Why;
		}
		return false;
	};
	PuppetARKitWire::FReader R{ Data, NumBytes };
	const uint8 PacketVersion = R.U8();
	if (R.bOverflow)
	{
		return Fail(TEXT("empty packet"));
	}
	if (PacketVersion != Version)
	{
		return Fail(FString::Printf(TEXT("packet version %d (this reads version %d: Live Link Face in Live Link (ARKit) mode)"), PacketVersion, Version));
	}
	Out.DeviceId = R.Str();
	Out.SubjectName = R.Str();
	Out.FrameNumber = R.I32();
	Out.SubFrame = R.F32();
	Out.RateNumerator = R.I32();
	Out.RateDenominator = R.I32();
	const uint8 Count = R.U8();
	if (R.bOverflow)
	{
		return Fail(FString::Printf(TEXT("packet cut short in its header (%d bytes)"), NumBytes));
	}
	if (Count != NumCurves)
	{
		return Fail(FString::Printf(TEXT("%d curves (expected %d)"), Count, NumCurves));
	}
	Out.Values.SetNumUninitialized(NumCurves);
	for (int32 I = 0; I < NumCurves; ++I)
	{
		Out.Values[I] = R.F32();
	}
	if (R.bOverflow)
	{
		return Fail(FString::Printf(TEXT("packet cut short in its curves (%d bytes)"), NumBytes));
	}
	return true;
}

TArray<uint8> FPuppetARKitFacePacket::Serialize() const
{
	PuppetARKitWire::FWriter W;
	W.U8(Version);
	W.Str(DeviceId);
	W.Str(SubjectName);
	W.U32(uint32(FrameNumber));
	W.F32(SubFrame);
	W.U32(uint32(RateNumerator));
	W.U32(uint32(RateDenominator));
	W.U8(uint8(NumCurves));
	for (int32 I = 0; I < NumCurves; ++I)
	{
		W.F32(Values.IsValidIndex(I) ? Values[I] : 0.f);
	}
	return MoveTemp(W.Bytes);
}

// ---------------------------------------------------------------------------------------------------------------------

namespace
{
	TMap<int32, TWeakPtr<FPuppetARKitFaceReceiver>>& Receivers()
	{
		static TMap<int32, TWeakPtr<FPuppetARKitFaceReceiver>> Map;
		return Map;
	}
}

TSharedRef<FPuppetARKitFaceReceiver> FPuppetARKitFaceReceiver::Acquire(int32 Port)
{
	if (TSharedPtr<FPuppetARKitFaceReceiver> Existing = Receivers().FindRef(Port).Pin())
	{
		return Existing.ToSharedRef();
	}
	TSharedRef<FPuppetARKitFaceReceiver> Receiver = MakeShareable(new FPuppetARKitFaceReceiver(Port));
	Receivers().Add(Port, Receiver);
	return Receiver;
}

FPuppetARKitFaceReceiver::FPuppetARKitFaceReceiver(int32 InPort)
	: Port(InPort)
{
	Buffer.SetNumUninitialized(64 * 1024);
	Open();
}

bool FPuppetARKitFaceReceiver::Open()
{
	if (Socket)
	{
		return true;
	}
	// Not reusable: if another listener (the Live Link panel's Apple ARKit source) owns the port, binding fails here
	// and the face source reads that source's Live Link subject instead, rather than both silently splitting packets.
	Socket = FUdpSocketBuilder(TEXT("VRPuppeteer ARKit face"))
		.AsNonBlocking()
		.BoundToPort(Port)
		.WithReceiveBufferSize(256 * 1024)
		.Build();
	if (Socket)
	{
		Error.Reset();
		UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: listening for Live Link Face (ARKit) on UDP port %d"), Port);
		return true;
	}
	const FString Why = FString::Printf(TEXT("could not open UDP port %d (in use? the Live Link panel's Apple ARKit source takes it)"), Port);
	if (Why != Error)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: %s"), *Why);
	}
	Error = Why;
	return false;
}

FPuppetARKitFaceReceiver::~FPuppetARKitFaceReceiver()
{
	if (Socket)
	{
		Socket->Close();
		if (ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
		{
			Subsystem->DestroySocket(Socket);
		}
		Socket = nullptr;
		UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: stopped listening on UDP port %d"), Port);
	}
	Receivers().Remove(Port);
}

void FPuppetARKitFaceReceiver::Poll()
{
	if (!Socket || LastPollFrame == GFrameCounter)
	{
		return;
	}
	LastPollFrame = GFrameCounter;
	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!Subsystem)
	{
		return;
	}
	TSharedRef<FInternetAddr> From = Subsystem->CreateInternetAddr();
	uint32 Pending = 0;
	int32 Guard = 0;
	while (Socket->HasPendingData(Pending) && Guard++ < 512)
	{
		int32 Read = 0;
		if (!Socket->RecvFrom(Buffer.GetData(), Buffer.Num(), Read, *From) || Read <= 0)
		{
			break;
		}
		ReceiveDatagram(Buffer.GetData(), Read, From->ToString(false));
	}
}

void FPuppetARKitFaceReceiver::ReceiveDatagram(const uint8* Data, int32 NumBytes, const FString& FromAddress)
{
	FPuppetARKitFacePacket Packet;
	FString Why;
	if (!FPuppetARKitFacePacket::Parse(Data, NumBytes, Packet, &Why))
	{
		if (BadPackets++ == 0 || Why != LastPacketError)
		{
			UE_LOG(LogVRPuppeteer, Warning, TEXT("Face capture: ignored a packet from %s on port %d: %s"), *FromAddress, Port, *Why);
		}
		LastPacketError = Why;
		return;
	}
	const double Now = FPlatformTime::Seconds();
	FDevice& Device = Devices.FindOrAdd(Packet.SubjectName);
	if (Device.Packets == 0)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: first packet from '%s' (device %s, %s) on port %d"),
			*Packet.SubjectName, *Packet.DeviceId, *FromAddress, Port);
	}
	else if (Device.LastReceiveTime > 0.0)
	{
		const double Interval = Now - Device.LastReceiveTime;
		if (Interval > 0.0 && Interval < 1.0)
		{
			const float Instant = float(1.0 / Interval);
			Device.RateHz = Device.RateHz <= 0.f ? Instant : FMath::Lerp(Device.RateHz, Instant, 0.05f);
		}
	}
	Device.SubjectName = Packet.SubjectName;
	Device.DeviceId = Packet.DeviceId;
	Device.Address = FromAddress;
	Device.Values = MoveTemp(Packet.Values);
	Device.LastReceiveTime = Now;
	++Device.Packets;
}

const FPuppetARKitFaceReceiver::FDevice* FPuppetARKitFaceReceiver::FindDevice(const FString& SubjectName) const
{
	if (!SubjectName.IsEmpty())
	{
		return Devices.Find(SubjectName);
	}
	const FDevice* Latest = nullptr;
	for (const TPair<FString, FDevice>& Pair : Devices)
	{
		if (!Latest || Pair.Value.LastReceiveTime > Latest->LastReceiveTime)
		{
			Latest = &Pair.Value;
		}
	}
	return Latest;
}
