#include "PuppetGrabPoint.h"

#include "PuppetComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	TArray<TWeakObjectPtr<UPuppetGrabPoint>>& Registry()
	{
		static TArray<TWeakObjectPtr<UPuppetGrabPoint>> Points;
		return Points;
	}
}

UPuppetGrabPoint::UPuppetGrabPoint()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UPuppetComponent* UPuppetGrabPoint::GetPuppet() const
{
	const AActor* Actor = GetOwner();
	return Actor ? Actor->FindComponentByClass<UPuppetComponent>() : nullptr;
}

void UPuppetGrabPoint::GetAll(const UWorld* World, TArray<UPuppetGrabPoint*>& Out)
{
	Out.Reset();
	Registry().RemoveAll([](const TWeakObjectPtr<UPuppetGrabPoint>& W) { return !W.IsValid(); });
	for (const TWeakObjectPtr<UPuppetGrabPoint>& Weak : Registry())
	{
		if (UPuppetGrabPoint* Point = Weak.Get())
		{
			if (Point->GetWorld() == World)
			{
				Out.Add(Point);
			}
		}
	}
}

void UPuppetGrabPoint::OnRegister()
{
	Super::OnRegister();
	Registry().AddUnique(this);
}

void UPuppetGrabPoint::OnUnregister()
{
	Registry().RemoveAll([this](const TWeakObjectPtr<UPuppetGrabPoint>& W) { return !W.IsValid() || W.Get() == this; });
	Super::OnUnregister();
}

bool FPuppetGrabMath::RayNearSphere(const FVector& Origin, const FVector& Direction, float Length, const FVector& Center, float SphereRadius, float RayRadius, float& OutDistance)
{
	const FVector ToCenter = Center - Origin;
	const float Along = FVector::DotProduct(ToCenter, Direction);
	if (Along < 0.f || Along > Length + SphereRadius)
	{
		return false;
	}
	const float Off = (ToCenter - Direction * Along).Size();
	static const float WidenPerCm = FMath::Tan(FMath::DegreesToRadians(1.5f));
	if (Off > SphereRadius + RayRadius + Along * WidenPerCm)
	{
		return false;
	}
	OutDistance = Along;
	return true;
}

FTransform FPuppetGrabMath::Follow(const FTransform& Hand, const FTransform& HandAtGrab, const FTransform& TargetAtGrab, bool bClutch, float ClutchScale)
{
	if (!bClutch)
	{
		// Absolute: keep the target's pose relative to the hand from grab time.
		const FTransform Offset = TargetAtGrab.GetRelativeTransform(HandAtGrab);
		FTransform Result = Offset * Hand;
		Result.SetScale3D(TargetAtGrab.GetScale3D());
		return Result;
	}
	// Clutch: scaled translation since the grab; the hand's rotation change applied 1:1 about the target's own pivot.
	const FQuat DeltaRotation = Hand.GetRotation() * HandAtGrab.GetRotation().Inverse();
	return FTransform(
		(DeltaRotation * TargetAtGrab.GetRotation()).GetNormalized(),
		TargetAtGrab.GetLocation() + (Hand.GetLocation() - HandAtGrab.GetLocation()) * ClutchScale,
		TargetAtGrab.GetScale3D());
}
