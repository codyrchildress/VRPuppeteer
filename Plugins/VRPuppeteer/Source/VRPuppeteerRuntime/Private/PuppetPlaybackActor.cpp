#include "PuppetPlaybackActor.h"

#include "Animation/MeshDeformerInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "OptimusDeformerInstance.h"

bool PuppetSquash::SetDeformerVariables(USkeletalMeshComponent* Mesh, float Squash, const FVector& Axis, const FVector& Pivot)
{
	UMeshDeformerInstance* Instance = Mesh ? Mesh->GetMeshDeformerInstance() : nullptr;
	if (Instance)
	{
		Instance = Instance->GetInstanceForSourceDeformer(); // the dynamic instance manager wraps the graph's own instance
	}
	UOptimusDeformerInstance* Deformer = Cast<UOptimusDeformerInstance>(Instance);
	return Deformer && Deformer->SetFloatVariable(TEXT("Squash"), Squash) && Deformer->SetVectorVariable(TEXT("Axis"), Axis)
		&& Deformer->SetVectorVariable(TEXT("Pivot"), Pivot);
}

APuppetPlaybackActor::APuppetPlaybackActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // after Sequencer has set this frame's values
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
}

void APuppetPlaybackActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FVector Pivot = FVector::ZeroVector;
	if (!SquashPivotBone.IsNone() && Mesh && Mesh->GetBoneIndex(SquashPivotBone) != INDEX_NONE)
	{
		Pivot = Mesh->GetSocketTransform(SquashPivotBone, RTS_Component).GetLocation();
	}
	const FVector Axis = FVector(SquashAxisX, SquashAxisY, SquashAxisZ).GetSafeNormal();
	PuppetSquash::SetDeformerVariables(Mesh, Squash, Axis.IsNearlyZero() ? FVector::UpVector : Axis, Pivot);
}
