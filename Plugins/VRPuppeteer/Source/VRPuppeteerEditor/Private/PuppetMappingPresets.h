// VRPuppeteer — mapping presets for the panel's "Add mapping" menu: ready-made mappings (one or a few) with the shaping,
// behaviour and hold settings the shipped profiles use (Scripts/create_profiles.py), so a new profile starts from
// something that already feels right. Sources and targets can then be changed with the pickers.

#pragma once

#include "CoreMinimal.h"
#include "PuppetProfile.h"

struct FPuppetMappingPreset
{
	/** Menu section, e.g. "Mouth". */
	FText Group;
	/** Menu entry, e.g. "Jaw: right trigger or middle finger". */
	FText Name;
	/** What it does and how it feels. */
	FText Description;
	/** The mappings it adds, in order. */
	TArray<FPuppetMapping> Mappings;
};

/** Every preset, in menu order. */
const TArray<FPuppetMappingPreset>& GetPuppetMappingPresets();
