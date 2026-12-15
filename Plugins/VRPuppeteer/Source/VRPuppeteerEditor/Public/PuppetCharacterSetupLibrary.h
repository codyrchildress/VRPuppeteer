// VRPuppeteer — setting up a new character. Creates the puppet definition and a puppet actor from a skeletal mesh and a
// Control Rig, guesses the bindings from the rig's control names (measuring which way the jaw opens), and checks a
// puppet for the mistakes that otherwise only show up in Play. The panel's Character setup section sits on top of this;
// Python and Blueprint can call it too.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PuppetCharacterSetupLibrary.generated.h"

class APuppetActor;
class USkeletalMesh;

UENUM(BlueprintType)
enum class EPuppetSetupSeverity : uint8
{
	/** It won't work until this is fixed. */
	Problem,
	/** It will run, but probably not as intended. */
	Warning,
	/** Optional: a feature this character doesn't have yet. */
	Note,
	/** Found and working. */
	Good
};

USTRUCT(BlueprintType)
struct VRPUPPETEEREDITOR_API FPuppetSetupResult
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	EPuppetSetupSeverity Severity = EPuppetSetupSeverity::Note;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	FString Text;
};

UCLASS()
class VRPUPPETEEREDITOR_API UPuppetCharacterSetupLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Create DA_<Name> in Folder, place a puppet actor using it in the open level, and fill the definition in by guessing.
	 * Stops without creating anything if DA_<Name> already exists. Neither the definition nor the level is saved.
	 * @param RigAsset  A Control Rig or modular rig built on Mesh's skeleton.
	 * @return The new actor, or null (Results says why).
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static APuppetActor* CreatePuppet(const FString& Name, USkeletalMesh* Mesh, UObject* RigAsset, const FString& Folder, FVector Location, TArray<FPuppetSetupResult>& Results);

	/**
	 * Fill in the puppet's definition from its rig and mesh: bindings, grab points, eye bones and the squash deformer.
	 * Replaces what the definition had. Not saved.
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static void GuessDefinition(APuppetActor* Puppet, TArray<FPuppetSetupResult>& Results);

	/**
	 * Build CR_<Name> in Folder: a small Control Rig on the mesh's own bones, with whatever the mesh has of a head, a jaw,
	 * eyes, arms, and blendshapes for blinks, brows and a smile (Content/Python/puppet_starter_rig.py). For a character
	 * that has no rig yet. Saved.
	 * @return The Control Rig asset, or null (Results says why).
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static UObject* MakeStarterRig(const FString& Name, USkeletalMesh* Mesh, const FString& Folder, TArray<FPuppetSetupResult>& Results);

	/**
	 * The mesh's bone for a body part, whatever its naming (Unreal, Mixamo, VRoid, Character Creator, Blender). Parts:
	 * Head, Jaw, Body, Eye_L, UpperArm_L, LowerArm_L, Hand_L, Thigh_L, and the same with _R. None when there isn't one.
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static FName FindBodyBone(const USkeletalMesh* Mesh, FName Part);

	/** True when the project lists the plugin's input mapping context, without which VR gets no buttons. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static bool IsProjectSetUp();

	/** Add the plugin's input mapping context to the project's Enhanced Input defaults (DefaultInput.ini). Restart after. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static bool SetUpProject();

	/** Everything wrong or missing on a puppet, problems first. Changes nothing. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static TArray<FPuppetSetupResult> CheckPuppet(APuppetActor* Puppet);

	/** Every control on the puppet's rig as "Name  (Type)": the names a binding's Rig Control takes. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Character Setup")
	static TArray<FString> ListRigControls(APuppetActor* Puppet);
};
