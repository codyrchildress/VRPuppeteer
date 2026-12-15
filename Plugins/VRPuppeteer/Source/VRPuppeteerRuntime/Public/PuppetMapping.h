// VRPuppeteer — evaluating one profile mapping: shaping, button behaviours, return-to-rest, One Euro smoothing
// and blending. Kept free of actors and worlds so it can be tested on its own.

#pragma once

#include "CoreMinimal.h"
#include "PuppetProfile.h"

/** One Euro filter (Casiez et al. 2012): adaptive low-pass, smooth when still, responsive when moving. */
struct VRPUPPETEERRUNTIME_API FPuppetOneEuro
{
	bool bInitialized = false;
	float Value = 0.f;
	float Derivative = 0.f;

	/** Filter one sample. MinCutoff <= 0 passes the value through. */
	float Filter(float Sample, float DeltaTime, float MinCutoff, float Beta, float DerivativeCutoff = 1.f);
	void Reset() { bInitialized = false; }
};

/** Per-mapping, per-puppet running state. */
struct VRPUPPETEERRUNTIME_API FPuppetMappingState
{
	/** Last output value (floats). */
	float Value = 0.f;
	bool bHaveValue = false;
	bool bWasPressed = false;
	bool bToggleOn = false;
	float PulseTimer = 0.f;
	FPuppetOneEuro Smoothing;
	/** True while this mapping writes its target on this puppet: when it targets it, and afterwards until it has settled to rest. */
	bool bContributing = false;
	/** Engine frame this state was last evaluated; a gap (its profile left the stack) restarts it. */
	uint64 LastFrame = 0;
	/** Pose reset in progress: the value eases to RestValue at ReturnSpeed (units / s), then input applies again. */
	bool bReturning = false;
	float ReturnSpeed = 0.f;

	/** Start over: no engagement, pulse or smoothing history (the value is kept). */
	void Restart() { bEngaged = false; PulseTimer = 0.f; bWasPressed = false; Smoothing.Reset(); }

	/** Transform mappings: engaged since the source became usable. */
	bool bEngaged = false;
	FTransform HandAtEngage = FTransform::Identity;
	FTransform TargetAtEngage = FTransform::Identity; // world space
};

struct VRPUPPETEERRUNTIME_API FPuppetMappingMath
{
	/** Deadzone -> input range -> curve -> invert -> output range. */
	static float Shape(const FPuppetMapping& Mapping, float Raw);

	/** The value a pressed button produces (the output at full input). */
	static float OnValue(const FPuppetMapping& Mapping);

	/** Combine two source values with the mapping's operator. */
	static float CombineSources(EPuppetSourceOp Op, float A, float B);

	/**
	 * One frame of a float mapping. Raw is the combined source; bValid false means idle (untracked, consumed or not
	 * targeting this puppet), which settles the value to RestValue over ReturnTime.
	 */
	static float StepFloat(const FPuppetMapping& Mapping, FPuppetMappingState& State, float Raw, bool bValid, float DeltaTime);

	/**
	 * As StepFloat, with the hold options: bGateOff (ActiveWhile's channel is off) holds the value; Rate drive
	 * integrates the source and holds when idle; a pose reset (State.bReturning) eases to rest first.
	 */
	static float StepFloatHeld(const FPuppetMapping& Mapping, FPuppetMappingState& State, float Raw, bool bValid, bool bGateOff, float DeltaTime);

	/** Blend a mapping's value over what is below it for the same target. Weight already includes the layer weight. */
	static float Blend(EPuppetMappingBlend Mode, bool bHasBelow, float Below, float Value, float Weight, float Rest);

	/**
	 * One frame of a transform mapping, world space. Hand is the hand's world pose; CurrentTarget the contract's
	 * current world pose (used when it engages). For SinceGrab, GrabStart is the hand's world pose when its grab began.
	 * Returns false (and disengages) when inactive.
	 */
	static bool StepTransform(const FPuppetMapping& Mapping, FPuppetMappingState& State, bool bValid, const FTransform& Hand,
		const FTransform& CurrentTarget, bool bGrabbing, const FTransform& GrabStart, FTransform& OutWorld);

	/** Apply the location / rotation mask: masked-out parts come from Below. */
	static FTransform ApplyMask(const FPuppetMapping& Mapping, const FTransform& Below, const FTransform& Target);
};
