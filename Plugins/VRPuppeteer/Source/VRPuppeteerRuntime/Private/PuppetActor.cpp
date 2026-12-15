#include "PuppetActor.h"

#include "PuppetComponent.h"
#include "VRPuppeteerLog.h"

#include "Animation/AnimCurveMetadata.h"
#include "Animation/MorphTarget.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRigAssetReference.h"
#include "ControlRigComponent.h"
#include "Engine/SkeletalMesh.h"

APuppetActor::APuppetActor()
{
	PrimaryActorTick.bCanEverTick = true;

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	// The rig writes bones every tick; keep the pose refreshed even when nothing is rendering (headless tests, monitor mode).
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	Rig = CreateDefaultSubobject<UControlRigComponent>(TEXT("Rig"));
	Rig->SetupAttachment(Mesh);
	Rig->bUpdateInEditor = true;

	Puppet = CreateDefaultSubobject<UPuppetComponent>(TEXT("Puppet"));
}

void APuppetActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	FlagBlendshapes();
	if (Rig && RigAsset)
	{
		const FControlRigAssetStrongReference Wanted(RigAsset);
		if (!(Rig->ControlRigAssetReference == Wanted))
		{
			Rig->SetControlRigAssetReference(Wanted);
		}
	}
	if (bMapRigToMesh && Rig && Mesh)
	{
		Rig->ClearMappedElements();
		Rig->AddMappedCompleteSkeletalMesh(Mesh, EControlRigComponentMapDirection::Output);
	}
	FixTickOrder();
}

void APuppetActor::FlagBlendshapes()
{
#if WITH_EDITOR
	// A rig curve only reaches a blendshape when the mesh's curve metadata says that name is a morph target. Importing a
	// mesh sets that up; shapes added inside Unreal often lack it, and then the rig moves and the face doesn't.
	USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Asset || Asset->GetMorphTargets().Num() == 0)
	{
		return;
	}
	const USkeleton* Skeleton = Asset->GetSkeleton();
	UAnimCurveMetaData* Meta = Asset->GetAssetUserData<UAnimCurveMetaData>();
	int32 Added = 0;
	for (const UMorphTarget* Morph : Asset->GetMorphTargets())
	{
		const FName Name = Morph ? Morph->GetFName() : NAME_None;
		if (Name.IsNone() || (Meta && Meta->GetCurveMetaDataMorphTarget(Name)) || (Skeleton && Skeleton->GetCurveMetaDataMorphTarget(Name)))
		{
			continue;
		}
		if (!Meta)
		{
			Meta = NewObject<UAnimCurveMetaData>(Asset, NAME_None, RF_Transactional);
			Asset->AddAssetUserData(Meta);
		}
		Meta->AddCurveMetaData(Name, false);
		Meta->SetCurveMetaDataMorphTarget(Name, true);
		++Added;
	}
	if (Added)
	{
		Asset->MarkPackageDirty();
		UE_LOG(LogVRPuppeteer, Display, TEXT("%s: marked %d blendshapes as morph target curves so the rig can drive them. Save the mesh to keep this."), *Asset->GetName(), Added);
	}
#endif
}

void APuppetActor::BeginPlay()
{
	Super::BeginPlay();
	FlagBlendshapes();
	FixTickOrder();
}

void APuppetActor::FixTickOrder()
{
	if (!Rig || !Mesh)
	{
		return;
	}
	// The Control Rig component makes itself wait for meshes it maps. With an output-only mapping that order shows
	// the rig's bones a frame late, so flip it: the rig writes first, then the mesh refreshes its pose this frame.
	// Removing the rig's wait first avoids a prerequisite cycle (which the engine breaks, with a warning per frame).
	Rig->PrimaryComponentTick.RemovePrerequisite(Mesh, Mesh->PrimaryComponentTick);
	Mesh->PrimaryComponentTick.AddPrerequisite(Rig, Rig->PrimaryComponentTick);
}
