#include "PuppetChannels.h"

namespace PuppetChannels
{
	enum EScopeMask : uint8
	{
		MaskHand = 1 << 0,
		MaskHead = 1 << 1,
		MaskHands = 1 << 2,
		MaskFace = 1 << 3,
	};

	struct FFieldInfo
	{
		const TCHAR* Name;
		EPuppetChannelField Field;
		uint8 Scopes;
		EPuppetChannelType Type;
	};

	// The registry. A new device field means one row here plus a case in ResolveChannel.
	static const FFieldInfo GFields[] =
	{
		{ TEXT("Pose"),             EPuppetChannelField::Pose,            MaskHand | MaskHead, EPuppetChannelType::Transform },
		{ TEXT("Tracked"),          EPuppetChannelField::Tracked,         MaskHand | MaskHead | MaskFace, EPuppetChannelType::Scalar },
		{ TEXT("Velocity"),         EPuppetChannelField::Velocity,        MaskHand,            EPuppetChannelType::Vector },
		{ TEXT("AngularVelocity"),  EPuppetChannelField::AngularVelocity, MaskHand,            EPuppetChannelType::Vector },
		{ TEXT("Speed"),            EPuppetChannelField::Speed,           MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Pose.SinceGrab"),   EPuppetChannelField::PoseSinceGrab,   MaskHand,            EPuppetChannelType::Transform },
		{ TEXT("Trigger"),          EPuppetChannelField::Trigger,         MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Trigger.Click"),    EPuppetChannelField::TriggerClick,    MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Trigger.Touch"),    EPuppetChannelField::TriggerTouch,    MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Grip"),             EPuppetChannelField::Grip,            MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("GripForce"),        EPuppetChannelField::GripForce,       MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("TrackpadForce"),    EPuppetChannelField::TrackpadForce,   MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Thumbstick"),       EPuppetChannelField::Thumbstick,      MaskHand,            EPuppetChannelType::Vector2 },
		{ TEXT("Thumbstick.X"),     EPuppetChannelField::ThumbstickX,     MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Thumbstick.Y"),     EPuppetChannelField::ThumbstickY,     MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Thumbstick.Click"), EPuppetChannelField::ThumbstickClick, MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Thumbstick.Touch"), EPuppetChannelField::ThumbstickTouch, MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Trackpad"),         EPuppetChannelField::Trackpad,        MaskHand,            EPuppetChannelType::Vector2 },
		{ TEXT("Trackpad.X"),       EPuppetChannelField::TrackpadX,       MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Trackpad.Y"),       EPuppetChannelField::TrackpadY,       MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Trackpad.Touch"),   EPuppetChannelField::TrackpadTouch,   MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("A"),                EPuppetChannelField::A,               MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("A.Touch"),          EPuppetChannelField::ATouch,          MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("B"),                EPuppetChannelField::B,               MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("B.Touch"),          EPuppetChannelField::BTouch,          MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Curl.Thumb"),       EPuppetChannelField::CurlThumb,       MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Curl.Index"),       EPuppetChannelField::CurlIndex,       MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Curl.Middle"),      EPuppetChannelField::CurlMiddle,      MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Curl.Ring"),        EPuppetChannelField::CurlRing,        MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Curl.Pinky"),       EPuppetChannelField::CurlPinky,       MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Curl.Valid"),       EPuppetChannelField::CurlValid,       MaskHand,            EPuppetChannelType::Scalar },
		{ TEXT("Distance"),         EPuppetChannelField::Distance,        MaskHands,           EPuppetChannelType::Scalar },
	};

	// Accepted alternative spellings.
	struct FAlias { const TCHAR* Alias; const TCHAR* Canonical; };
	static const FAlias GAliases[] =
	{
		{ TEXT("GripValue"), TEXT("Grip") },
		{ TEXT("Curl.Little"), TEXT("Curl.Pinky") },
	};

	static const FFieldInfo* FindField(EPuppetChannelField Field)
	{
		for (const FFieldInfo& Info : GFields)
		{
			if (Info.Field == Field)
			{
				return &Info;
			}
		}
		return nullptr;
	}

	static uint8 ScopeToMask(EPuppetChannelScope Scope)
	{
		switch (Scope)
		{
		case EPuppetChannelScope::Left:
		case EPuppetChannelScope::Right: return MaskHand;
		case EPuppetChannelScope::Head:  return MaskHead;
		case EPuppetChannelScope::Hands: return MaskHands;
		case EPuppetChannelScope::Face:  return MaskFace;
		default:                         return 0;
		}
	}

	static const TCHAR* ScopePrefix(EPuppetChannelScope Scope)
	{
		switch (Scope)
		{
		case EPuppetChannelScope::Left:   return TEXT("L");
		case EPuppetChannelScope::Right:  return TEXT("R");
		case EPuppetChannelScope::Head:   return TEXT("Head");
		case EPuppetChannelScope::Hands:  return TEXT("Hands");
		case EPuppetChannelScope::Custom: return TEXT("Custom");
		case EPuppetChannelScope::Face:   return TEXT("Face");
		default:                          return TEXT("");
		}
	}

	static float Bool(bool b) { return b ? 1.f : 0.f; }
}

FName FPuppetFaceState::CurveName(int32 Index)
{
	static const TArray<FName> Names = []
	{
		TArray<FName> Out;
		const UEnum* Enum = StaticEnum<EPuppetFaceCurve>();
		for (int32 I = 0; I < NumCurves; ++I)
		{
			Out.Add(FName(*Enum->GetNameStringByValue(I)));
		}
		return Out;
	}();
	return Names.IsValidIndex(Index) ? Names[Index] : NAME_None;
}

int32 FPuppetFaceState::FindCurve(FName Name)
{
	static const TMap<FName, int32> Lookup = [] // FName compares case-insensitively
	{
		TMap<FName, int32> Out;
		for (int32 I = 0; I < NumCurves; ++I)
		{
			Out.Add(CurveName(I), I);
		}
		return Out;
	}();
	const int32* Found = Lookup.Find(Name);
	return Found ? *Found : INDEX_NONE;
}

float FPuppetFingerCurl::Get(EPuppetFinger Finger) const
{
	switch (Finger)
	{
	case EPuppetFinger::Thumb:  return Thumb;
	case EPuppetFinger::Index:  return Index;
	case EPuppetFinger::Middle: return Middle;
	case EPuppetFinger::Ring:   return Ring;
	case EPuppetFinger::Pinky:  return Pinky;
	default:                    return 0.f;
	}
}

void FPuppetFingerCurl::Set(EPuppetFinger Finger, float Value)
{
	switch (Finger)
	{
	case EPuppetFinger::Thumb:  Thumb = Value; break;
	case EPuppetFinger::Index:  Index = Value; break;
	case EPuppetFinger::Middle: Middle = Value; break;
	case EPuppetFinger::Ring:   Ring = Value; break;
	case EPuppetFinger::Pinky:  Pinky = Value; break;
	default: break;
	}
}

FString FPuppetChannelId::ToString() const
{
	if (Scope == EPuppetChannelScope::Custom)
	{
		return FString::Printf(TEXT("Custom.%s"), *CustomName.ToString());
	}
	if (Scope == EPuppetChannelScope::Face && Field == EPuppetChannelField::FaceCurve)
	{
		return FString::Printf(TEXT("Face.%s"), *FPuppetFaceState::CurveName(FPuppetFaceState::FindCurve(CustomName)).ToString());
	}
	const PuppetChannels::FFieldInfo* Info = PuppetChannels::FindField(Field);
	if (Scope == EPuppetChannelScope::None || !Info)
	{
		return TEXT("<invalid>");
	}
	return FString::Printf(TEXT("%s.%s"), PuppetChannels::ScopePrefix(Scope), Info->Name);
}

EPuppetChannelType FPuppetChannelId::GetType() const
{
	if (Scope == EPuppetChannelScope::Custom || Field == EPuppetChannelField::FaceCurve)
	{
		return EPuppetChannelType::Scalar;
	}
	const PuppetChannels::FFieldInfo* Info = PuppetChannels::FindField(Field);
	return Info ? Info->Type : EPuppetChannelType::Scalar;
}

FPuppetChannelId UPuppetChannelLibrary::ParseChannel(const FString& ChannelName, bool& bSuccess)
{
	using namespace PuppetChannels;

	bSuccess = false;
	FPuppetChannelId Id;

	FString ScopeStr, FieldStr;
	if (!ChannelName.TrimStartAndEnd().Split(TEXT("."), &ScopeStr, &FieldStr))
	{
		return Id;
	}

	if (ScopeStr.Equals(TEXT("L"), ESearchCase::IgnoreCase) || ScopeStr.Equals(TEXT("Left"), ESearchCase::IgnoreCase))
	{
		Id.Scope = EPuppetChannelScope::Left;
	}
	else if (ScopeStr.Equals(TEXT("R"), ESearchCase::IgnoreCase) || ScopeStr.Equals(TEXT("Right"), ESearchCase::IgnoreCase))
	{
		Id.Scope = EPuppetChannelScope::Right;
	}
	else if (ScopeStr.Equals(TEXT("Head"), ESearchCase::IgnoreCase) || ScopeStr.Equals(TEXT("HMD"), ESearchCase::IgnoreCase))
	{
		Id.Scope = EPuppetChannelScope::Head;
	}
	else if (ScopeStr.Equals(TEXT("Hands"), ESearchCase::IgnoreCase))
	{
		Id.Scope = EPuppetChannelScope::Hands;
	}
	else if (ScopeStr.Equals(TEXT("Face"), ESearchCase::IgnoreCase))
	{
		Id.Scope = EPuppetChannelScope::Face;
		if (FieldStr.Equals(TEXT("Tracked"), ESearchCase::IgnoreCase))
		{
			Id.Field = EPuppetChannelField::Tracked;
			bSuccess = true;
			return Id;
		}
		const int32 Curve = FPuppetFaceState::FindCurve(FName(*FieldStr));
		if (Curve == INDEX_NONE)
		{
			return FPuppetChannelId();
		}
		Id.Field = EPuppetChannelField::FaceCurve;
		Id.CustomName = FPuppetFaceState::CurveName(Curve);
		bSuccess = true;
		return Id;
	}
	else if (ScopeStr.Equals(TEXT("Custom"), ESearchCase::IgnoreCase))
	{
		Id.Scope = EPuppetChannelScope::Custom;
		Id.Field = EPuppetChannelField::CustomValue;
		Id.CustomName = FName(*FieldStr);
		bSuccess = !FieldStr.IsEmpty();
		return Id;
	}
	else
	{
		return FPuppetChannelId();
	}

	for (const FAlias& Alias : GAliases)
	{
		if (FieldStr.Equals(Alias.Alias, ESearchCase::IgnoreCase))
		{
			FieldStr = Alias.Canonical;
			break;
		}
	}

	const uint8 Mask = ScopeToMask(Id.Scope);
	for (const FFieldInfo& Info : GFields)
	{
		if ((Info.Scopes & Mask) && FieldStr.Equals(Info.Name, ESearchCase::IgnoreCase))
		{
			Id.Field = Info.Field;
			bSuccess = true;
			return Id;
		}
	}

	return FPuppetChannelId();
}

FString UPuppetChannelLibrary::ChannelToString(const FPuppetChannelId& Channel)
{
	return Channel.ToString();
}

FPuppetChannelValue UPuppetChannelLibrary::ResolveChannel(const FPuppetInputFrame& Frame, const FPuppetChannelId& Channel, const FPuppetChannelContext& Context)
{
	using namespace PuppetChannels;

	FPuppetChannelValue Out;
	Out.Type = Channel.GetType();
	if (!Channel.IsValid())
	{
		return Out;
	}
	Out.bValid = true;

	auto SetScalar = [&Out](float V) { Out.Scalar = V; };
	auto SetVec2 = [&Out](const FVector2D& V) { Out.Vector2 = V; Out.Scalar = V.Size(); };
	auto SetVec = [&Out](const FVector& V) { Out.Vector = V; Out.Scalar = V.Size(); };
	auto SetXform = [&Out](const FTransform& T) { Out.Transform = T; Out.Scalar = T.GetLocation().Size(); };

	switch (Channel.Scope)
	{
	case EPuppetChannelScope::Custom:
	{
		const float* Value = Frame.Custom.Find(Channel.CustomName);
		Out.bValid = Value != nullptr;
		SetScalar(Value ? *Value : 0.f);
		return Out;
	}

	case EPuppetChannelScope::Head:
		switch (Channel.Field)
		{
		case EPuppetChannelField::Pose:    SetXform(Frame.Head.Pose); Out.bValid = Frame.Head.bTracked; break;
		case EPuppetChannelField::Tracked: SetScalar(Bool(Frame.Head.bTracked)); break;
		default: Out.bValid = false; break;
		}
		return Out;

	case EPuppetChannelScope::Face:
		if (Channel.Field == EPuppetChannelField::Tracked)
		{
			SetScalar(Bool(Frame.Face.bTracked));
		}
		else
		{
			// Untracked reads as invalid, so mappings settle to rest instead of holding the last face.
			const int32 Curve = FPuppetFaceState::FindCurve(Channel.CustomName);
			SetScalar(Curve == INDEX_NONE ? 0.f : Frame.Face.Get((EPuppetFaceCurve)Curve));
			Out.bValid = Curve != INDEX_NONE && Frame.Face.bTracked;
		}
		return Out;

	case EPuppetChannelScope::Hands:
		if (Channel.Field == EPuppetChannelField::Distance)
		{
			SetScalar(FVector::Dist(Frame.Left.Pose.GetLocation(), Frame.Right.Pose.GetLocation()));
			Out.bValid = Frame.Left.bTracked && Frame.Right.bTracked;
		}
		else
		{
			Out.bValid = false;
		}
		return Out;

	case EPuppetChannelScope::Left:
	case EPuppetChannelScope::Right:
		break;

	default:
		Out.bValid = false;
		return Out;
	}

	const bool bLeft = Channel.Scope == EPuppetChannelScope::Left;
	const FPuppetHandState& H = bLeft ? Frame.Left : Frame.Right;

	switch (Channel.Field)
	{
	case EPuppetChannelField::Pose:            SetXform(H.Pose); Out.bValid = H.bTracked; break;
	case EPuppetChannelField::Tracked:         SetScalar(Bool(H.bTracked)); break;
	case EPuppetChannelField::Velocity:        SetVec(H.LinearVelocity); break;
	case EPuppetChannelField::AngularVelocity: SetVec(H.AngularVelocity); break;
	case EPuppetChannelField::Speed:           SetScalar(H.LinearVelocity.Size()); break;
	case EPuppetChannelField::PoseSinceGrab:
	{
		const bool bGrabbing = bLeft ? Context.bLeftGrabbing : Context.bRightGrabbing;
		const FTransform& Start = bLeft ? Context.LeftGrabStartPose : Context.RightGrabStartPose;
		SetXform(bGrabbing ? H.Pose.GetRelativeTransform(Start) : FTransform::Identity);
		Out.bValid = bGrabbing && H.bTracked;
		break;
	}
	case EPuppetChannelField::Trigger:         SetScalar(H.Trigger); break;
	case EPuppetChannelField::TriggerClick:    SetScalar(Bool(H.TriggerClick.bPressed)); break;
	case EPuppetChannelField::TriggerTouch:    SetScalar(Bool(H.TriggerClick.bTouched)); break;
	case EPuppetChannelField::Grip:            SetScalar(H.GripValue); break;
	case EPuppetChannelField::GripForce:       SetScalar(H.GripForce); break;
	case EPuppetChannelField::TrackpadForce:   SetScalar(H.TrackpadForce); break;
	case EPuppetChannelField::Thumbstick:      SetVec2(H.Thumbstick); break;
	case EPuppetChannelField::ThumbstickX:     SetScalar(H.Thumbstick.X); break;
	case EPuppetChannelField::ThumbstickY:     SetScalar(H.Thumbstick.Y); break;
	case EPuppetChannelField::ThumbstickClick: SetScalar(Bool(H.ThumbstickClick.bPressed)); break;
	case EPuppetChannelField::ThumbstickTouch: SetScalar(Bool(H.ThumbstickClick.bTouched)); break;
	case EPuppetChannelField::Trackpad:        SetVec2(H.Trackpad); Out.bValid = H.bTrackpadTouched; break;
	case EPuppetChannelField::TrackpadX:       SetScalar(H.Trackpad.X); Out.bValid = H.bTrackpadTouched; break;
	case EPuppetChannelField::TrackpadY:       SetScalar(H.Trackpad.Y); Out.bValid = H.bTrackpadTouched; break;
	case EPuppetChannelField::TrackpadTouch:   SetScalar(Bool(H.bTrackpadTouched)); break;
	case EPuppetChannelField::A:               SetScalar(Bool(H.A.bPressed)); break;
	case EPuppetChannelField::ATouch:          SetScalar(Bool(H.A.bTouched)); break;
	case EPuppetChannelField::B:               SetScalar(Bool(H.B.bPressed)); break;
	case EPuppetChannelField::BTouch:          SetScalar(Bool(H.B.bTouched)); break;
	case EPuppetChannelField::CurlThumb:       SetScalar(H.Curl.Thumb); Out.bValid = H.bCurlValid; break;
	case EPuppetChannelField::CurlIndex:       SetScalar(H.Curl.Index); Out.bValid = H.bCurlValid; break;
	case EPuppetChannelField::CurlMiddle:      SetScalar(H.Curl.Middle); Out.bValid = H.bCurlValid; break;
	case EPuppetChannelField::CurlRing:        SetScalar(H.Curl.Ring); Out.bValid = H.bCurlValid; break;
	case EPuppetChannelField::CurlPinky:       SetScalar(H.Curl.Pinky); Out.bValid = H.bCurlValid; break;
	case EPuppetChannelField::CurlValid:       SetScalar(Bool(H.bCurlValid)); break;
	default: Out.bValid = false; break;
	}

	return Out;
}

float UPuppetChannelLibrary::ResolveChannelScalarByName(const FPuppetInputFrame& Frame, const FString& ChannelName)
{
	bool bOk = false;
	const FPuppetChannelId Id = ParseChannel(ChannelName, bOk);
	return bOk ? ResolveChannel(Frame, Id, FPuppetChannelContext()).Scalar : 0.f;
}

TArray<FString> UPuppetChannelLibrary::GetAllChannelNames()
{
	using namespace PuppetChannels;

	TArray<FString> Names;
	const EPuppetChannelScope Scopes[] = { EPuppetChannelScope::Left, EPuppetChannelScope::Right, EPuppetChannelScope::Head, EPuppetChannelScope::Hands };
	for (EPuppetChannelScope Scope : Scopes)
	{
		const uint8 Mask = ScopeToMask(Scope);
		for (const FFieldInfo& Info : GFields)
		{
			if (Info.Scopes & Mask)
			{
				Names.Add(FString::Printf(TEXT("%s.%s"), ScopePrefix(Scope), Info.Name));
			}
		}
	}
	Names.Add(TEXT("Face.Tracked"));
	for (int32 I = 0; I < FPuppetFaceState::NumCurves; ++I)
	{
		Names.Add(FString::Printf(TEXT("Face.%s"), *FPuppetFaceState::CurveName(I).ToString()));
	}
	return Names;
}
