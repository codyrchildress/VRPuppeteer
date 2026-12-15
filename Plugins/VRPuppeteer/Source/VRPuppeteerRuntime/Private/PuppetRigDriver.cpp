#include "PuppetRigDriver.h"

#include "PuppetComponent.h"
#include "VRPuppeteerLog.h"

#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "GameFramework/Actor.h"

UWorld* UPuppetRigDriver::GetWorld() const
{
	return Owner ? Owner->GetWorld() : nullptr;
}

void UPuppetRigDriver::WarnUnmappedOnce(FName ContractName)
{
	if (!WarnedUnmapped.Contains(ContractName))
	{
		WarnedUnmapped.Add(ContractName);
		// Walk_Velocity, Ground and Airborne are informational (recording, other rigs); a rig that doesn't read them is
		// normal (e.g. a legless puppet ignores Airborne).
		// Squash and Squash_Axis go to the squash deformer when the character has one, not to a rig control.
		const bool bToDeformer = (ContractName == PuppetContracts::Squash || ContractName == PuppetContracts::SquashAxis)
			&& Owner && Owner->Definition && Owner->Definition->SquashDeformer;
		// Eye_Look_X / _Y are read by the puppet itself (they become Eye_Target).
		// Head_Yaw / _Pitch / _Roll likewise (they turn the Head contract).
		const bool bToEyes = ContractName == PuppetContracts::EyeLookX || ContractName == PuppetContracts::EyeLookY
			|| ContractName == PuppetContracts::HeadYaw || ContractName == PuppetContracts::HeadPitch || ContractName == PuppetContracts::HeadRoll;
		const bool bInformational = ContractName == PuppetContracts::WalkVelocity || ContractName == PuppetContracts::Ground || ContractName == PuppetContracts::Airborne || bToDeformer || bToEyes;
		if (bInformational)
		{
			UE_LOG(LogVRPuppeteer, Log, TEXT("%s: contract name '%s' has no binding in the puppet definition; skipped."),
				Owner ? *Owner->GetReadableName() : TEXT("?"), *ContractName.ToString());
		}
		else
		{
			UE_LOG(LogVRPuppeteer, Warning, TEXT("%s: contract name '%s' has no binding in the puppet definition; skipped."),
				Owner ? *Owner->GetReadableName() : TEXT("?"), *ContractName.ToString());
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Driver B: direct

UControlRigComponent* UPuppetDirectRigDriver::ResolveRigComponent() const
{
	const AActor* Actor = Owner ? Owner->GetOwner() : nullptr;
	if (!Actor)
	{
		return nullptr;
	}
	TArray<UControlRigComponent*> Components;
	Actor->GetComponents(Components);
	for (UControlRigComponent* Component : Components)
	{
		if (RigComponentName.IsNone() || Component->GetFName() == RigComponentName)
		{
			return Component;
		}
	}
	return nullptr;
}

void UPuppetDirectRigDriver::BeginDriver(UPuppetComponent* InOwner)
{
	Super::BeginDriver(InOwner);
	RestRotations.Reset();
	RestTransforms.Reset();
	FramesApplied = 0;
	MissingControlCount = 0;
	LastError.Reset();

	UControlRigComponent* Rig = ResolveRigComponent();
	RigComponent = Rig;
	if (!Rig)
	{
		LastError = TEXT("no Control Rig component on the actor");
		UE_LOG(LogVRPuppeteer, Warning, TEXT("Direct rig driver on %s: %s"), *InOwner->GetReadableName(), *LastError);
		return;
	}
	// Our writes must land before the rig evaluates this frame.
	Rig->PrimaryComponentTick.AddPrerequisite(InOwner, InOwner->PrimaryComponentTick);
}

void UPuppetDirectRigDriver::EndDriver()
{
	if (UControlRigComponent* Rig = RigComponent.Get())
	{
		if (Owner)
		{
			Rig->PrimaryComponentTick.RemovePrerequisite(Owner, Owner->PrimaryComponentTick);
		}
	}
	RigComponent.Reset();
	Super::EndDriver();
}

const FPuppetControlBinding* UPuppetDirectRigDriver::ResolveBinding(FName ContractName)
{
	UControlRigComponent* Rig = RigComponent.Get();
	const UPuppetDefinition* Definition = Owner ? Owner->Definition.Get() : nullptr;
	const FPuppetControlBinding* Binding = Definition ? Definition->FindBinding(ContractName) : nullptr;
	if (!Binding)
	{
		WarnUnmappedOnce(ContractName);
		return nullptr;
	}
	return IsControlUsable(*Binding, ContractName) ? Binding : nullptr;
}

bool UPuppetDirectRigDriver::IsControlUsable(const FPuppetControlBinding& Binding, FName ContractName)
{
	UControlRigComponent* Rig = RigComponent.Get();
	if (!Rig || !Rig->DoesElementExist(Binding.RigControl, ERigElementType::Control))
	{
		// The rig builds its controls on its first evaluation; give it a few frames before calling a name missing.
		if (FramesApplied >= 5 && MissingControlCount++ == 0)
		{
			UE_LOG(LogVRPuppeteer, Warning, TEXT("Direct rig driver on %s: control '%s' (for %s) does not exist on the rig."),
				*Owner->GetReadableName(), *Binding.RigControl.ToString(), *ContractName.ToString());
		}
		return false;
	}
	return true;
}

void UPuppetDirectRigDriver::ResolveBindings(FName ContractName, TArray<const FPuppetControlBinding*>& Out)
{
	Out.Reset();
	const UPuppetDefinition* Definition = Owner ? Owner->Definition.Get() : nullptr;
	TArray<const FPuppetControlBinding*> All;
	if (Definition)
	{
		Definition->FindBindings(ContractName, All);
	}
	if (All.Num() == 0)
	{
		WarnUnmappedOnce(ContractName);
		return;
	}
	for (const FPuppetControlBinding* Binding : All)
	{
		if (IsControlUsable(*Binding, ContractName))
		{
			Out.Add(Binding);
		}
	}
}

void UPuppetDirectRigDriver::ApplyFrame(const FPuppetControlFrame& Frame)
{
	UControlRigComponent* Rig = RigComponent.Get();
	if (!Rig || !Owner || !Owner->Definition)
	{
		return;
	}
	if (!Rig->GetControlRig())
	{
		LastError = TEXT("rig instance not created yet");
		return;
	}
	LastError.Reset();

	// Float contracts: every binding of each contract contributes. Rotation and translation offsets on the same
	// control add up (e.g. Mouth_Smile and Mouth_Corner_L both lift Face/Corner L), then each control is written once.
	struct FOffsets
	{
		FRotator Rotation = FRotator::ZeroRotator;
		FVector Translation = FVector::ZeroVector;
		bool bTranslation = false;
	};
	TMap<FName, FOffsets> Offsets;
	TArray<const FPuppetControlBinding*> Bindings;
	for (const TPair<FName, float>& Value : Frame.Floats)
	{
		ResolveBindings(Value.Key, Bindings);
		for (const FPuppetControlBinding* Binding : Bindings)
		{
			const float RigValue = Binding->MapToRig(Value.Value);
			switch (Binding->ValueKind)
			{
			case EPuppetRigValueKind::Float: Rig->SetControlFloat(Binding->RigControl, RigValue); break;
			case EPuppetRigValueKind::Transform: break; // a transform binding fed a float: nothing sensible to do
			case EPuppetRigValueKind::RotationPitch: Offsets.FindOrAdd(Binding->RigControl).Rotation.Pitch += RigValue; break;
			case EPuppetRigValueKind::RotationYaw: Offsets.FindOrAdd(Binding->RigControl).Rotation.Yaw += RigValue; break;
			case EPuppetRigValueKind::RotationRoll: Offsets.FindOrAdd(Binding->RigControl).Rotation.Roll += RigValue; break;
			case EPuppetRigValueKind::TranslationX:
			case EPuppetRigValueKind::TranslationY:
			case EPuppetRigValueKind::TranslationZ:
			{
				FOffsets& O = Offsets.FindOrAdd(Binding->RigControl);
				O.Translation[(int32)Binding->ValueKind - (int32)EPuppetRigValueKind::TranslationX] += RigValue;
				O.bTranslation = true;
				break;
			}
			}
		}
	}
	for (const TPair<FName, FOffsets>& Pair : Offsets)
	{
		const FName Control = Pair.Key;
		if (!Pair.Value.bTranslation && !RestTransforms.Contains(Control))
		{
			// Rotation only (a jaw): add to the rest rotator.
			const FRotator* Rest = RestRotations.Find(Control);
			if (!Rest)
			{
				Rest = &RestRotations.Add(Control, Rig->GetControlRotator(Control, EControlRigComponentSpace::LocalSpace));
			}
			Rig->SetControlRotator(Control, *Rest + Pair.Value.Rotation, EControlRigComponentSpace::LocalSpace);
			continue;
		}
		const FTransform* Rest = RestTransforms.Find(Control);
		if (!Rest)
		{
			Rest = &RestTransforms.Add(Control, Rig->GetControlTransform(Control, EControlRigComponentSpace::LocalSpace));
		}
		FTransform Out = *Rest;
		Out.SetTranslation(Rest->GetTranslation() + Pair.Value.Translation);
		Out.SetRotation(FQuat(Rest->Rotator() + Pair.Value.Rotation));
		Rig->SetControlTransform(Control, Out, EControlRigComponentSpace::LocalSpace);
	}

	for (const TPair<FName, FTransform>& Value : Frame.Transforms)
	{
		const FPuppetControlBinding* Binding = ResolveBinding(Value.Key);
		if (Binding && Binding->ValueKind == EPuppetRigValueKind::Transform)
		{
			if (!Binding->EnableBoolWhileDriven.IsNone() && Rig->DoesElementExist(Binding->EnableBoolWhileDriven, ERigElementType::Control))
			{
				Rig->SetControlBool(Binding->EnableBoolWhileDriven, true);
			}
			Rig->SetControlTransform(Binding->RigControl, Value.Value, EControlRigComponentSpace::ComponentSpace);
		}
	}
	++FramesApplied;
}

bool UPuppetDirectRigDriver::GetContractTransform(FName ContractName, FTransform& OutRigSpace) const
{
	UControlRigComponent* Rig = RigComponent.Get();
	const UPuppetDefinition* Definition = Owner ? Owner->Definition.Get() : nullptr;
	const FPuppetControlBinding* Binding = Definition ? Definition->FindBinding(ContractName) : nullptr;
	if (!Rig || !Rig->GetControlRig() || !Binding || Binding->ValueKind != EPuppetRigValueKind::Transform
		|| !Rig->DoesElementExist(Binding->RigControl, ERigElementType::Control))
	{
		return false;
	}
	OutRigSpace = Rig->GetControlTransform(Binding->RigControl, EControlRigComponentSpace::ComponentSpace);
	return true;
}

FString UPuppetDirectRigDriver::GetDebugStatus() const
{
	const UControlRigComponent* Rig = RigComponent.Get();
	return FString::Printf(TEXT("Direct driver: rig component %s, frames applied %lld%s%s"),
		Rig ? *Rig->GetName() : TEXT("NONE"), FramesApplied,
		MissingControlCount ? *FString::Printf(TEXT(", missing-control writes %d"), MissingControlCount) : TEXT(""),
		LastError.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", %s"), *LastError));
}
