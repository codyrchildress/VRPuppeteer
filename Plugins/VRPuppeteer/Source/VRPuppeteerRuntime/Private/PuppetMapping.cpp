#include "PuppetMapping.h"

#include "Curves/CurveFloat.h"
#include "PuppetGrabPoint.h"

namespace
{
	float SmoothingAlpha(float Cutoff, float DeltaTime)
	{
		const float Tau = 1.f / (2.f * PI * FMath::Max(Cutoff, 1e-4f));
		return 1.f / (1.f + Tau / FMath::Max(DeltaTime, 1e-5f));
	}
}

float FPuppetOneEuro::Filter(float Sample, float DeltaTime, float MinCutoff, float Beta, float DerivativeCutoff)
{
	if (MinCutoff <= 0.f || DeltaTime <= 0.f)
	{
		bInitialized = true;
		Value = Sample;
		Derivative = 0.f;
		return Sample;
	}
	if (!bInitialized)
	{
		bInitialized = true;
		Value = Sample;
		Derivative = 0.f;
		return Sample;
	}
	const float RawDerivative = (Sample - Value) / DeltaTime;
	Derivative = FMath::Lerp(Derivative, RawDerivative, SmoothingAlpha(DerivativeCutoff, DeltaTime));
	const float Cutoff = MinCutoff + Beta * FMath::Abs(Derivative);
	Value = FMath::Lerp(Value, Sample, SmoothingAlpha(Cutoff, DeltaTime));
	return Value;
}

float FPuppetMappingMath::Shape(const FPuppetMapping& M, float Raw)
{
	float V = FMath::Abs(Raw) < M.Deadzone ? 0.f : Raw;
	const float Span = M.InputMax - M.InputMin;
	float Alpha = FMath::IsNearlyZero(Span) ? 0.f : FMath::Clamp((V - M.InputMin) / Span, 0.f, 1.f);
	if (M.ResponseCurve)
	{
		Alpha = M.ResponseCurve->GetFloatValue(Alpha);
	}
	if (M.bInvert)
	{
		Alpha = 1.f - Alpha;
	}
	return FMath::Lerp(M.OutputMin, M.OutputMax, Alpha);
}

float FPuppetMappingMath::OnValue(const FPuppetMapping& M)
{
	return M.bInvert ? M.OutputMin : M.OutputMax;
}

float FPuppetMappingMath::CombineSources(EPuppetSourceOp Op, float A, float B)
{
	switch (Op)
	{
	case EPuppetSourceOp::Max: return FMath::Max(A, B);
	case EPuppetSourceOp::Sum: return A + B;
	case EPuppetSourceOp::Difference: return A - B;
	default: return A;
	}
}

float FPuppetMappingMath::StepFloat(const FPuppetMapping& M, FPuppetMappingState& S, float Raw, bool bValid, float Dt)
{
	if (!S.bHaveValue)
	{
		S.Value = M.RestValue;
		S.bHaveValue = true;
	}
	const bool bPressed = bValid && Raw >= M.ButtonThreshold;
	const bool bRising = bPressed && !S.bWasPressed;
	S.bWasPressed = bPressed;

	// What the value wants to be this frame, and whether it gets there at once (driven) or settles (returning).
	float Target = M.RestValue;
	bool bDriven = false;
	switch (M.Button)
	{
	case EPuppetButtonBehavior::Analog:
		if (bValid)
		{
			Target = Shape(M, Raw);
			bDriven = true;
		}
		break;
	case EPuppetButtonBehavior::Momentary:
		if (bPressed)
		{
			Target = OnValue(M);
			bDriven = true;
		}
		break;
	case EPuppetButtonBehavior::Toggle:
		if (bRising)
		{
			S.bToggleOn = !S.bToggleOn;
		}
		if (S.bToggleOn)
		{
			Target = OnValue(M);
			bDriven = true;
		}
		break;
	case EPuppetButtonBehavior::Pulse:
		if (bRising)
		{
			S.PulseTimer = M.PulseHoldTime;
			S.Value = OnValue(M);
		}
		if (S.PulseTimer > 0.f)
		{
			S.PulseTimer -= Dt;
			Target = OnValue(M);
			bDriven = true;
		}
		break;
	}

	if (bDriven || M.ReturnTime <= 0.f)
	{
		S.Value = Target;
	}
	else
	{
		const float Rate = FMath::Max(FMath::Abs(M.OutputMax - M.OutputMin), KINDA_SMALL_NUMBER) / M.ReturnTime;
		S.Value = FMath::FInterpConstantTo(S.Value, Target, Dt, Rate);
	}
	return S.Smoothing.Filter(S.Value, Dt, M.SmoothingMinCutoff, M.SmoothingBeta);
}

float FPuppetMappingMath::StepFloatHeld(const FPuppetMapping& M, FPuppetMappingState& S, float Raw, bool bValid, bool bGateOff, float Dt)
{
	if (!S.bHaveValue)
	{
		S.Value = M.RestValue;
		S.bHaveValue = true;
	}
	// A pose reset eases the value back to rest first; input applies again once it is there.
	if (S.bReturning)
	{
		S.Value = S.ReturnSpeed > 0.f ? FMath::FInterpConstantTo(S.Value, M.RestValue, Dt, S.ReturnSpeed) : M.RestValue;
		if (FMath::IsNearlyEqual(S.Value, M.RestValue, 1e-4f))
		{
			S.Value = M.RestValue;
			S.bReturning = false;
		}
		S.bWasPressed = bValid && Raw >= M.ButtonThreshold;
		return S.Smoothing.Filter(S.Value, Dt, M.SmoothingMinCutoff, M.SmoothingBeta);
	}
	if (bGateOff)
	{
		S.bWasPressed = false;
		return S.Smoothing.Filter(S.Value, Dt, M.SmoothingMinCutoff, M.SmoothingBeta);
	}
	if (M.Drive == EPuppetMappingDrive::Rate)
	{
		if (bValid)
		{
			const float Lo = FMath::Min(M.OutputMin, M.OutputMax), Hi = FMath::Max(M.OutputMin, M.OutputMax);
			const float Push = Shape(M, Raw) - M.RestValue; // 0 inside the deadzone
			S.Value = FMath::Clamp(S.Value + Push / FMath::Max(M.RateTime, 0.01f) * Dt, Lo, Hi);
		}
		return S.Smoothing.Filter(S.Value, Dt, M.SmoothingMinCutoff, M.SmoothingBeta);
	}
	return StepFloat(M, S, Raw, bValid, Dt);
}

float FPuppetMappingMath::Blend(EPuppetMappingBlend Mode, bool bHasBelow, float Below, float Value, float Weight, float Rest)
{
	const float Base = bHasBelow ? Below : Rest;
	switch (Mode)
	{
	case EPuppetMappingBlend::Additive: return (bHasBelow ? Below : 0.f) + Value * Weight;
	case EPuppetMappingBlend::Multiply: return Base * FMath::Lerp(1.f, Value, Weight);
	default: return FMath::Lerp(Base, Value, Weight);
	}
}

FTransform FPuppetMappingMath::ApplyMask(const FPuppetMapping& M, const FTransform& Below, const FTransform& Target)
{
	FTransform Out = Below;
	FVector L = Below.GetLocation();
	const FVector T = Target.GetLocation();
	if (M.bLocationX) { L.X = T.X; }
	if (M.bLocationY) { L.Y = T.Y; }
	if (M.bLocationZ) { L.Z = T.Z; }
	Out.SetLocation(L);
	if (M.bRotation)
	{
		Out.SetRotation(Target.GetRotation());
	}
	return Out;
}

bool FPuppetMappingMath::StepTransform(const FPuppetMapping& M, FPuppetMappingState& S, bool bValid, const FTransform& Hand,
	const FTransform& CurrentTarget, bool bGrabbing, const FTransform& GrabStart, FTransform& OutWorld)
{
	const bool bActive = bValid && (M.Space != EPuppetTransformSpace::SinceGrab || bGrabbing);
	if (!bActive)
	{
		S.bEngaged = false;
		return false;
	}
	if (!S.bEngaged)
	{
		S.bEngaged = true;
		S.HandAtEngage = M.Space == EPuppetTransformSpace::SinceGrab ? GrabStart : Hand;
		S.TargetAtEngage = CurrentTarget;
	}
	FTransform Target;
	if (M.Space == EPuppetTransformSpace::Stage)
	{
		Target = Hand;
	}
	else
	{
		// The hand's move since engaging, carried onto the target (scaled moves keep rotation 1:1, like the clutch).
		const bool bScaled = !FMath::IsNearlyEqual(M.Scale, 1.f);
		Target = FPuppetGrabMath::Follow(Hand, S.HandAtEngage, S.TargetAtEngage, bScaled, M.Scale);
	}
	OutWorld = ApplyMask(M, S.TargetAtEngage, Target);
	return true;
}
