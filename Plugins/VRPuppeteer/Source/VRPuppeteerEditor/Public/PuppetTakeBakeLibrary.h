// VRPuppeteer — bake a take to Sequencer. The post-take command behind the panel's Bake button, and the Python
// entry point for agents: unreal.PuppetTakeBakeLibrary.bake_take(take).
//
// For each recorded puppet the bake adds a spawnable APuppetPlaybackActor (self-contained, the level's
// puppets are untouched) with:
//   - a Control Rig track of the puppet's rig, every control the puppet drove keyed by its real rig name. The values
//     come from running the recorded frames through a hidden copy of the puppet (same definition, same driver), so
//     they are exactly what the live rig got;
//   - while the legs floated (the ragdoll), the legs' simulated pose keyed onto the definition's float-leg controls;
//   - a transform track (the actor root) and Squash / SquashAxis tracks (the playback actor drives DG_PuppetSquash).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PuppetTakeBakeLibrary.generated.h"

class ULevelSequence;
class UPuppetTakeAsset;

UCLASS()
class VRPUPPETEEREDITOR_API UPuppetTakeBakeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Bake a take into a Level Sequence next to it (<TakeFolder>/<TakeName>_Seq, replacing an earlier bake of the same
	 * take). Keys are sampled at SampleRate frames per second.
	 * @param bReduceKeys   Drop keys that the neighbouring keys already reproduce within Tolerance (linear). On by default
	 *                      a control that never moves keeps two keys instead of one per frame.
	 * @param OutReport     One line per puppet: what was keyed, and anything skipped.
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Takes")
	static ULevelSequence* BakeTake(UPuppetTakeAsset* Take, FString& OutReport, bool bReduceKeys = true, float Tolerance = 0.001f, int32 SampleRate = 60);

	/** Every take in the take folder, newest first. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Takes")
	static TArray<UPuppetTakeAsset*> ListTakes();

	/** The baked sequence of a take, if it has been baked. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Takes")
	static ULevelSequence* FindBakedSequence(const UPuppetTakeAsset* Take);

	/** Bake into an existing (e.g. transient) sequence instead of the take folder; used by BakeTake and the tests. */
	static bool BakeInto(UPuppetTakeAsset* Take, ULevelSequence* Sequence, bool bReduceKeys, float Tolerance, int32 SampleRate, FString& OutReport);
};
