#include "PuppetProfileChecks.h"

#include "PuppetChannels.h"
#include "PuppetNamePickerCustomization.h"
#include "PuppetProfile.h"

namespace
{
	/** Comparable spelling of a channel: the canonical name when it parses ("r.trigger" -> "R.Trigger"), else as typed. */
	FString Canon(const FString& Channel)
	{
		const FString Trimmed = Channel.TrimStartAndEnd();
		bool bOk = false;
		const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Trimmed, bOk);
		return bOk ? Id.ToString() : Trimmed;
	}

	bool Same(const FString& A, const FString& B)
	{
		return !A.IsEmpty() && !B.IsEmpty() && Canon(A).Equals(Canon(B), ESearchCase::IgnoreCase);
	}

	/** True for a pose channel (L.Pose, R.Pose.SinceGrab, Head.Pose). */
	bool IsTransformChannel(const FString& Channel)
	{
		bool bOk = false;
		const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Channel, bOk);
		return bOk && Id.GetType() == EPuppetChannelType::Transform;
	}

	struct FNamedChannel
	{
		FString Channel;
		FString What;
	};
}

TArray<FPuppetProfileIssue> CheckPuppetProfile(const UPuppetProfile& Profile, const UPuppetSystemProfile* System)
{
	TArray<FPuppetProfileIssue> Issues;
	auto Add = [&Issues](EPuppetIssueSeverity Severity, const FString& Text) { Issues.Add({ Severity, Text }); };

	// What else reads channels: system bindings, the profile's own grab / chord / stick / reset settings.
	TArray<FNamedChannel> SystemChannels;
	if (System)
	{
		SystemChannels = {
			{ System->MenuChannel, TEXT("the wrist menu") },
			{ System->RecenterChannelA, TEXT("recentre (with ") + System->RecenterChannelB + TEXT(")") },
			{ System->RecenterChannelB, TEXT("recentre (with ") + System->RecenterChannelA + TEXT(")") },
			{ System->RecordChannelA, TEXT("record (with ") + System->RecordChannelB + TEXT(")") },
			{ System->RecordChannelB, TEXT("record (with ") + System->RecordChannelA + TEXT(")") },
			{ System->NextBaseChannel, TEXT("next profile") },
			{ System->PreviousBaseChannel, TEXT("previous profile") },
		};
		SystemChannels.RemoveAll([](const FNamedChannel& C) { return C.Channel.IsEmpty(); });
	}
	auto SystemUse = [&SystemChannels](const FString& Channel) -> const FNamedChannel*
	{
		return SystemChannels.FindByPredicate([&Channel](const FNamedChannel& C) { return Same(C.Channel, Channel); });
	};
	auto IsRecenterHalf = [System](const FString& Channel)
	{
		return System && (Same(System->RecenterChannelA, Channel) || Same(System->RecenterChannelB, Channel));
	};

	TArray<FNamedChannel> Shared; // read alongside mappings
	if (!Profile.bOverlayOnly)
	{
		Shared.Add({ Profile.LeftGrab.GrabChannel, TEXT("left grab") });
		Shared.Add({ Profile.RightGrab.GrabChannel, TEXT("right grab") });
		if (Profile.Locomotion.bOverridePuppet && Profile.Locomotion.Source != EPuppetLocomotionSource::HandMotion)
		{
			Shared.Add({ Profile.Locomotion.StickChannel, TEXT("stick walking") });
		}
		// Lock on and the face buttons.
		Shared.Add({ Profile.LeftGrab.LockChannel, TEXT("left lock on") });
		Shared.Add({ Profile.RightGrab.LockChannel, TEXT("right lock on") });
		Shared.Add({ Profile.LeftGrab.FaceToggleChannel, TEXT("left face button") });
		Shared.Add({ Profile.RightGrab.FaceToggleChannel, TEXT("right face button") });
		Shared.Add({ Profile.LeftGrab.ResetFaceChannel, TEXT("left face reset") });
		Shared.Add({ Profile.RightGrab.ResetFaceChannel, TEXT("right face reset") });
	}
	Shared.Add({ Profile.ResetPoseChannel, TEXT("pose reset") });
	Shared.RemoveAll([](const FNamedChannel& C) { return C.Channel.IsEmpty(); });

	// --- Names that don't resolve ---------------------------------------------------------------------------------
	auto CheckName = [&Add](const FString& Channel, const FString& Filter, const FString& Where)
	{
		const FText Why = ValidatePuppetChannel(Channel, Filter);
		if (!Why.IsEmpty())
		{
			Add(EPuppetIssueSeverity::Problem, Where + TEXT(": ") + Why.ToString());
		}
	};
	if (!Profile.bOverlayOnly)
	{
		CheckName(Profile.LeftGrab.GrabChannel, TEXT("Button"), TEXT("Left grab"));
		CheckName(Profile.LeftGrab.ModifierChannel, TEXT("Button"), TEXT("Left grab modifier"));
		CheckName(Profile.RightGrab.GrabChannel, TEXT("Button"), TEXT("Right grab"));
		CheckName(Profile.RightGrab.ModifierChannel, TEXT("Button"), TEXT("Right grab modifier"));
		CheckName(Profile.Locomotion.StickChannel, TEXT("Stick"), TEXT("Locomotion stick"));
		CheckName(Profile.LeftGrab.LockChannel, TEXT("Button"), TEXT("Left lock"));
		CheckName(Profile.RightGrab.LockChannel, TEXT("Button"), TEXT("Right lock"));
		CheckName(Profile.LeftGrab.FaceToggleChannel, TEXT("Button"), TEXT("Left face button"));
		CheckName(Profile.RightGrab.FaceToggleChannel, TEXT("Button"), TEXT("Right face button"));
		CheckName(Profile.LeftGrab.ResetFaceChannel, TEXT("Button"), TEXT("Left face reset"));
		CheckName(Profile.RightGrab.ResetFaceChannel, TEXT("Button"), TEXT("Right face reset"));
		// A system channel never reaches the hands, except a recentre half clicked on its own (a tap) for the face buttons.
		const FNamedChannel HandButtons[] = {
			{ Profile.LeftGrab.LockChannel, TEXT("Left lock") }, { Profile.RightGrab.LockChannel, TEXT("Right lock") },
			{ Profile.LeftGrab.FaceToggleChannel, TEXT("Left face button") }, { Profile.RightGrab.FaceToggleChannel, TEXT("Right face button") },
			{ Profile.LeftGrab.ResetFaceChannel, TEXT("Left face reset") }, { Profile.RightGrab.ResetFaceChannel, TEXT("Right face reset") },
		};
		for (int32 i = 0; i < UE_ARRAY_COUNT(HandButtons); ++i)
		{
			const FNamedChannel& Button = HandButtons[i];
			const bool bTap = i >= 2; // face buttons are taps; the lock reads the channel's level
			if (const FNamedChannel* Sys = SystemUse(Button.Channel); Sys && !(bTap && IsRecenterHalf(Button.Channel)))
			{
				Add(EPuppetIssueSeverity::Problem, FString::Printf(TEXT("%s %s is %s, so it never fires."), *Button.What, *Button.Channel, *Sys->What));
			}
		}
		for (const FPuppetGrabSettings* Grab : { &Profile.LeftGrab, &Profile.RightGrab })
		{
			if (!Grab->LockChannel.IsEmpty() && (Same(Grab->LockChannel, Grab->FaceToggleChannel) || Same(Grab->LockChannel, Grab->ModifierChannel)))
			{
				Add(EPuppetIssueSeverity::Warning, FString::Printf(TEXT("%s both locks on and does something else on the same hand."), *Grab->LockChannel));
			}
		}
	}
	CheckName(Profile.ResetPoseChannel, TEXT("Button"), TEXT("Reset pose channel"));

	// --- System bindings ----------------------------------------------------------------------------------------
	if (!Profile.bOverlayOnly)
	{
		for (const FNamedChannel& Grab : { FNamedChannel{ Profile.LeftGrab.GrabChannel, TEXT("Left grab") }, FNamedChannel{ Profile.RightGrab.GrabChannel, TEXT("Right grab") } })
		{
			if (const FNamedChannel* Sys = SystemUse(Grab.Channel))
			{
				Add(EPuppetIssueSeverity::Note, FString::Printf(TEXT("%s uses %s, which is also %s."), *Grab.What, *Grab.Channel, *Sys->What));
			}
		}
	}
	if (const FNamedChannel* Sys = SystemUse(Profile.ResetPoseChannel); Sys && !IsRecenterHalf(Profile.ResetPoseChannel))
	{
		Add(EPuppetIssueSeverity::Problem, FString::Printf(TEXT("Reset pose channel %s is %s, so the profile never sees it."), *Profile.ResetPoseChannel, *Sys->What));
	}

	// --- Chords -------------------------------------------------------------------------------------------------
	for (int32 i = 0; i < Profile.Chords.Num(); ++i)
	{
		const FPuppetChord& Chord = Profile.Chords[i];
		const FString Name = FString::Printf(TEXT("Chord %d (%s)"), i, Chord.Overlay ? *Chord.Overlay->GetDisplayNameOrAsset().ToString() : TEXT("no overlay"));
		if (!Chord.Overlay)
		{
			Add(EPuppetIssueSeverity::Problem, Name + TEXT(" has no overlay profile set."));
		}
		CheckName(Chord.HoldChannel, TEXT("Button"), Name);
		if (const FNamedChannel* Sys = SystemUse(Chord.HoldChannel))
		{
			Add(EPuppetIssueSeverity::Problem, FString::Printf(TEXT("%s holds %s, which is %s, so it never fires."), *Name, *Chord.HoldChannel, *Sys->What));
		}
		for (int32 j = 0; j < i; ++j)
		{
			if (Same(Profile.Chords[j].HoldChannel, Chord.HoldChannel))
			{
				Add(EPuppetIssueSeverity::Warning, FString::Printf(TEXT("%s and chord %d both hold %s: both overlays push together."), *Name, j, *Chord.HoldChannel));
			}
		}
		if (!Profile.bOverlayOnly)
		{
			for (const FPuppetGrabSettings* Grab : { &Profile.LeftGrab, &Profile.RightGrab })
			{
				if (Same(Grab->ModifierChannel, Chord.HoldChannel))
				{
					Add(EPuppetIssueSeverity::Note, FString::Printf(TEXT("%s holds %s, which also switches grab mode while that hand holds a puppet."), *Name, *Chord.HoldChannel));
				}
			}
		}
		if (Chord.Overlay == &Profile)
		{
			Add(EPuppetIssueSeverity::Warning, Name + TEXT(" pushes this same profile as its own overlay."));
		}
	}

	// --- Mappings -----------------------------------------------------------------------------------------------
	for (int32 i = 0; i < Profile.Mappings.Num(); ++i)
	{
		const FPuppetMapping& M = Profile.Mappings[i];
		if (!M.bEnabled)
		{
			continue;
		}
		const FString Name = FString::Printf(TEXT("Mapping %d \"%s\""), i, *M.GetLabel());

		CheckName(M.SourceA, FString(), Name + TEXT(" source A"));
		if (M.Op != EPuppetSourceOp::Single)
		{
			if (M.SourceB.IsEmpty())
			{
				Add(EPuppetIssueSeverity::Problem, Name + TEXT(" combines two sources but source B is empty."));
			}
			CheckName(M.SourceB, FString(), Name + TEXT(" source B"));
		}
		CheckName(M.ActiveWhile, TEXT("Button"), Name + TEXT(" Active While"));
		const FText ContractWhy = ValidatePuppetContract(M.TargetControl.ToString());
		if (M.TargetControl.IsNone())
		{
			Add(EPuppetIssueSeverity::Problem, Name + TEXT(" has no target control."));
		}
		else if (!ContractWhy.IsEmpty())
		{
			Add(EPuppetIssueSeverity::Warning, Name + TEXT(": ") + ContractWhy.ToString());
		}

		// Pose sources drive transform contracts, everything else floats.
		const TOptional<bool> bTransformTarget = IsTransformContract(M.TargetControl);
		if (bTransformTarget.IsSet() && !M.SourceA.IsEmpty() && ValidatePuppetChannel(M.SourceA).IsEmpty())
		{
			const bool bPose = IsTransformChannel(M.SourceA);
			if (bTransformTarget.GetValue() && !bPose)
			{
				Add(EPuppetIssueSeverity::Problem, FString::Printf(TEXT("%s: %s is a transform contract and needs a pose source such as R.Pose, not %s."), *Name, *M.TargetControl.ToString(), *M.SourceA));
			}
			else if (!bTransformTarget.GetValue() && bPose)
			{
				Add(EPuppetIssueSeverity::Problem, FString::Printf(TEXT("%s: %s is a pose, but %s takes a single value."), *Name, *M.SourceA, *M.TargetControl.ToString()));
			}
		}

		TArray<FString> Sources = { M.SourceA };
		if (M.Op != EPuppetSourceOp::Single)
		{
			Sources.Add(M.SourceB);
		}
		for (const FString& Source : Sources)
		{
			if (const FNamedChannel* Sys = SystemUse(Source))
			{
				Add(EPuppetIssueSeverity::Problem, FString::Printf(TEXT("%s reads %s, which is %s, so it never moves."), *Name, *Source, *Sys->What));
			}
			for (const FNamedChannel& Other : Shared)
			{
				if (Same(Other.Channel, Source))
				{
					Add(EPuppetIssueSeverity::Warning, FString::Printf(TEXT("%s reads %s, which also does %s."), *Name, *Source, *Other.What));
				}
			}
			for (int32 c = 0; c < Profile.Chords.Num(); ++c)
			{
				if (Same(Profile.Chords[c].HoldChannel, Source))
				{
					Add(EPuppetIssueSeverity::Warning, FString::Printf(TEXT("%s reads %s, the hold for chord %d: it goes idle while that overlay is held."), *Name, *Source, c));
				}
			}
			if (!Profile.bOverlayOnly)
			{
				for (const FPuppetGrabSettings* Grab : { &Profile.LeftGrab, &Profile.RightGrab })
				{
					if (Same(Grab->ModifierChannel, Source))
					{
						Add(EPuppetIssueSeverity::Note, FString::Printf(TEXT("%s reads %s, which also switches grab mode while that hand holds a puppet."), *Name, *Source));
					}
				}
			}
		}
		if (const FNamedChannel* Sys = SystemUse(M.ActiveWhile))
		{
			Add(EPuppetIssueSeverity::Problem, FString::Printf(TEXT("%s is only active while %s, which is %s, so it never updates."), *Name, *M.ActiveWhile, *Sys->What));
		}

		// A later full-strength Override for the same puppet and target hides this one.
		for (int32 j = i + 1; j < Profile.Mappings.Num(); ++j)
		{
			const FPuppetMapping& Later = Profile.Mappings[j];
			if (Later.bEnabled && Later.TargetControl == M.TargetControl && Later.TargetPuppet == M.TargetPuppet
				&& Later.BlendMode == EPuppetMappingBlend::Override && Later.Weight >= 1.f && Later.ActiveWhile.IsEmpty() && !M.TargetControl.IsNone())
			{
				Add(EPuppetIssueSeverity::Warning, FString::Printf(TEXT("%s is hidden by mapping %d \"%s\", which overrides %s at full weight. Use Max as the operator, or Additive / a lower weight on the later one."),
					*Name, j, *Later.GetLabel(), *M.TargetControl.ToString()));
				break;
			}
		}
	}

	Issues.StableSort([](const FPuppetProfileIssue& A, const FPuppetProfileIssue& B) { return A.Severity < B.Severity; });
	return Issues;
}
