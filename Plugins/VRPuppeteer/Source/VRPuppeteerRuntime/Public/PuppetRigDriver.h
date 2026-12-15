// VRPuppeteer — rig drivers: how a puppet's resolved control frame reaches its Control Rig.
// The spec names this IPuppetRigDriver. It is an abstract instanced UObject rather than a UINTERFACE so a driver
// can be picked and configured inline on the UPuppetComponent.
//   Driver A (Live Link) lives in the VRPuppeteerLiveLink module.
//   Driver B (direct) is UPuppetDirectRigDriver below.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PuppetDefinition.h"
#include "PuppetRigDriver.generated.h"

class UControlRigComponent;
class UPuppetComponent;

UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced, CollapseCategories)
class VRPUPPETEERRUNTIME_API UPuppetRigDriver : public UObject
{
	GENERATED_BODY()

public:
	/** Called when the puppet component starts driving (BeginPlay, or activation in the editor). */
	virtual void BeginDriver(UPuppetComponent* InOwner) { Owner = InOwner; }

	/** Called when the puppet component stops driving. */
	virtual void EndDriver() {}

	/** Push one resolved frame toward the rig. Called once per puppet per tick. */
	virtual void ApplyFrame(const FPuppetControlFrame& Frame) {}

	/** One-line status for debug readouts and the log summary. */
	virtual FString GetDebugStatus() const { return GetClass()->GetName(); }

	/** The Control Rig component this driver's rig runs on, if any. Used for tick ordering and latency checks. */
	virtual UControlRigComponent* GetRigComponent() const { return nullptr; }

	/**
	 * The current transform of the control a transform contract drives, in the rig component's space.
	 * Lets a grab start from where the control already is, so nothing pops. False if this driver can't tell.
	 */
	virtual bool GetContractTransform(FName ContractName, FTransform& OutRigSpace) const { return false; }

	virtual UWorld* GetWorld() const override;

protected:
	UPROPERTY(Transient)
	TObjectPtr<UPuppetComponent> Owner;

	/** Warn once per contract name that has no binding in the definition. */
	void WarnUnmappedOnce(FName ContractName);

private:
	TSet<FName> WarnedUnmapped;
};

/**
 * Driver B: sets controls by name on the running rig instance of a UControlRigComponent on the puppet's actor.
 * The rig evaluates after this driver writes (a tick prerequisite is added), so a value lands on the same frame.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Direct (Control Rig component)"))
class VRPUPPETEERRUNTIME_API UPuppetDirectRigDriver : public UPuppetRigDriver
{
	GENERATED_BODY()

public:
	/** Name of the Control Rig component to drive. None = the first Control Rig component on the actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Driver")
	FName RigComponentName;

	virtual void BeginDriver(UPuppetComponent* InOwner) override;
	virtual void EndDriver() override;
	virtual void ApplyFrame(const FPuppetControlFrame& Frame) override;
	virtual FString GetDebugStatus() const override;
	virtual UControlRigComponent* GetRigComponent() const override { return RigComponent.Get(); }
	virtual bool GetContractTransform(FName ContractName, FTransform& OutRigSpace) const override;

private:
	UControlRigComponent* ResolveRigComponent() const;
	/** Binding for a contract name, warning once if it is missing, or if its control doesn't exist (after warm-up). */
	const FPuppetControlBinding* ResolveBinding(FName ContractName);
	/** Every usable binding for a contract (warns once if there are none, skips controls the rig lacks). */
	void ResolveBindings(FName ContractName, TArray<const FPuppetControlBinding*>& Out);
	bool IsControlUsable(const FPuppetControlBinding& Binding, FName ContractName);

	TWeakObjectPtr<UControlRigComponent> RigComponent;
	/** Rest local rotation of rotation-kind controls, captured the first time each is written. */
	TMap<FName, FRotator> RestRotations;
	/** Rest local transforms of controls driven by translation kinds, captured at their first write. */
	TMap<FName, FTransform> RestTransforms;
	int64 FramesApplied = 0;
	int32 MissingControlCount = 0;
	FString LastError;
};
