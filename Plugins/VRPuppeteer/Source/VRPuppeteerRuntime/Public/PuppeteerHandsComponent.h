// VRPuppeteer — the puppeteer's two hands: grab, carry and release puppets.
// Reads the input frame (any front end), finds grab points within reach, and per hand:
//   - the first grab on a free puppet takes its root (the whole puppet follows the hand);
//   - a second hand on the same puppet takes the nearest other grab point and drives its contract (e.g. Arm_R_IK);
//   - a hand that grabs a different puppet owns it (up to two owned puppets).
// Absolute follow or scaled clutch, flipped live by the profile's modifier channel without a pop.
// Release runs the active profile's release behaviour on the puppet.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PuppetProfile.h"
#include "PuppeteerHandsComponent.generated.h"

class UPuppetComponent;
class UPuppetGrabPoint;
class UPuppetInputComponent;
struct FPuppetHandState;
struct FPuppetInputFrame;

UCLASS(ClassGroup = (Puppet), meta = (BlueprintSpawnableComponent))
class VRPUPPETEERRUNTIME_API UPuppeteerHandsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPuppeteerHandsComponent();

	/** Draw grab spheres on the hands and on every grab point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bDrawGrabDebug = true;

	/** The base profile in use (from the profile subsystem), else built-in defaults. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Hands")
	const UPuppetProfile* GetProfile() const;

	/** True while a hand holds a grab; OutWorld is the hand's world pose when that grab started. */
	bool GetGrabStart(int32 HandIndex, FTransform& OutWorld) const;

	/** The puppet a hand owns (0 left, 1 right), if any. Ownership moves to the hand that last took the puppet's root. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Hands")
	UPuppetComponent* GetOwnedPuppet(int32 HandIndex) const;

	/** The puppet either hand took last, kept after release: stick auto-walk drives it. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Hands")
	UPuppetComponent* GetLastOwnedPuppet() const { return LastOwned.Get(); }

	/** Multi-line status for the readout. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Hands")
	FString GetDebugText() const;

	/** True while the pawn's camera mode has the sticks (they fly the camera, not the puppets). */
	bool IsCameraMode() const;

	/** Let go of everything both hands hold (re-perform starts from empty hands). */
	void ReleaseAll();

	// --- Lock on ---

	/** True while a hand is locked on to what it holds (it follows without the grab channel held). */
	UFUNCTION(BlueprintPure, Category = "Puppet|Hands")
	bool IsLocked(int32 HandIndex) const;

	/** The puppet a hand is locked on to (or will lock on to next tick, after a re-perform restored it), and the part:
	 *  None = the root, else a contract such as Arm_R_IK. False when the hand isn't locked. */
	bool GetLock(int32 HandIndex, UPuppetComponent*& OutPuppet, FName& OutContract) const;

	/** Re-perform: lock this hand on to a puppet's root (Contract None) or a contract from the next tick, with the
	 *  hand where the replayed input puts it, as it was when the take started. */
	void LockOnNextTick(int32 HandIndex, UPuppetComponent* Puppet, FName Contract);

	/** The input switched under the hands (a re-perform ended): on the first live frame, whatever they hold follows on
	 *  from where the hands are then, instead of jumping to the live controllers. The frame that ended the replay is
	 *  still a replayed one, so the re-anchor waits for the frame after it. */
	void ReanchorOnNextTick();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FHandGrab
	{
		bool bGrabbing = false;
		TWeakObjectPtr<UPuppetComponent> Puppet;
		bool bRoot = false;
		FName Contract;
		bool bClutch = false;
		FTransform HandAtGrab;
		FTransform TargetAtGrab; // world space
		float LastGrabValue = 0.f;
		bool bByRay = false;
		/** Lock on: keeps following without the grab channel held. */
		bool bLocked = false;
		/** Locked, and the grab channel closed again: the hand moves without the puppet until it opens. */
		bool bSlipping = false;
	};

	/** Lock / unlock this hand's grab (logs, and runs Face Follows Lock). */
	void SetLocked(int32 HandIndex, bool bLock, const FTransform& HandWorld, const FPuppetGrabSettings& Settings);
	/** Start holding a puppet part directly (no candidate search): root when Contract is None. */
	void BeginHold(int32 HandIndex, UPuppetComponent* Puppet, FName Contract, const FTransform& HandWorld, bool bClutch);
	/** The face button: give / take / pass the iPhone face for this hand's puppet. */
	void ToggleFace(int32 HandIndex, const FPuppetGrabSettings& Settings);
	/** The puppet a hand's face / reset buttons act on: the one it holds, else the one it owns. */
	UPuppetComponent* GetHandPuppet(int32 HandIndex) const;

	/** Lock channel state per hand (with hysteresis), so one squeeze is one press. */
	bool LockDown[2] = { false, false };
	/** A re-perform's restored lock, taken on the next tick. */
	struct FPendingLock
	{
		TWeakObjectPtr<UPuppetComponent> Puppet;
		FName Contract;
	};
	FPendingLock PendingLock[2];
	bool bReanchor[2] = { false, false };
	/** Re-anchor only on input frames after this one (the last replayed frame). */
	int64 ReanchorAfterFrame = -1;

	UPuppetInputComponent* ResolveInput();
	/** The laser's world origin and direction for a hand. */
	static void AimRay(const FTransform& HandWorld, const FPuppetGrabSettings& Settings, FVector& OutOrigin, FVector& OutDirection);
	/** What this hand would grab now: a point in touch reach, else the first point along the laser. Optionally only on one puppet / no roots. */
	UPuppetGrabPoint* FindCandidate(const FTransform& HandWorld, const FPuppetGrabSettings& Settings, const UPuppetComponent* OnlyPuppet, bool bAllowRoot, bool& bOutByRay) const;
	void DrawHandDebug(int32 HandIndex, const FPuppetHandState& Hand, const FTransform& StageToWorld);
	void TickHand(int32 HandIndex, const FPuppetInputFrame& Frame, const FTransform& StageToWorld);
	bool TryGrab(int32 HandIndex, const FTransform& HandWorld, const FPuppetGrabSettings& Settings, bool bClutch);
	void Release(int32 HandIndex, const FVector& HandVelocityWorld);
	FTransform CurrentTargetWorld(const FHandGrab& Grab) const;
	void ApplyTarget(FHandGrab& Grab, const FTransform& TargetWorld);
	const FPuppetGrabSettings& GetSettings(int32 HandIndex) const;

	/** Camera mode: a grip on empty space drags the world (the camera moves so the hand stays on its world point). */
	struct FWorldDrag
	{
		bool bActive = false;
		FVector PrevStage = FVector::ZeroVector;
	};
	void ApplyWorldDrag(const FPuppetInputFrame& Frame, const FTransform& StageToWorld);

	FHandGrab Hands[2];
	FWorldDrag Drags[2];
	TWeakObjectPtr<UPuppetComponent> Owned[2];
	TWeakObjectPtr<UPuppetComponent> LastOwned;
	TWeakObjectPtr<UPuppetInputComponent> Input;

	UPROPERTY(Transient)
	TObjectPtr<UPuppetProfile> DefaultProfile;
};
