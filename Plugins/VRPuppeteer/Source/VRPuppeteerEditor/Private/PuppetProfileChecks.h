// VRPuppeteer — profile checks for the panel: channel conflicts and settings that can't work, following the rules the
// profile subsystem applies at run time:
//   - a system binding's channel (menu, recentre, record, next / previous) never reaches profiles, except that a
//     recentre half clicked on its own still fires a profile's ResetPoseChannel (a tap);
//   - while a chord's overlay is held, profiles below it don't see the hold channel;
//   - grab, grab modifier and the locomotion stick read their channels alongside any mapping that uses them;
//   - an Override mapping hides earlier mappings of the same puppet and target.

#pragma once

#include "CoreMinimal.h"

class UPuppetProfile;
class UPuppetSystemProfile;

enum class EPuppetIssueSeverity : uint8
{
	/** It won't work as set. */
	Problem,
	/** It works, but probably not as intended. */
	Warning,
	/** Shared on purpose in some setups; worth knowing. */
	Note
};

struct FPuppetProfileIssue
{
	EPuppetIssueSeverity Severity = EPuppetIssueSeverity::Warning;
	FString Text;
};

/** Every issue found in Profile, problems first. System may be null (system bindings are then not checked). */
TArray<FPuppetProfileIssue> CheckPuppetProfile(const UPuppetProfile& Profile, const UPuppetSystemProfile* System);
