#include "PuppetRigUnits.h"

#include "Rigs/RigHierarchy.h"
#include "TwoBoneIK.h"
#include "Units/RigUnitContext.h"


FRigUnit_PuppetAimAt_Execute()
{
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	if (!Hierarchy || Weight <= 0.f || !Hierarchy->Contains(Item) || !Hierarchy->Contains(Target))
	{
		return;
	}
	const bool bOrigin = Hierarchy->Contains(Origin);
	const FVector From0 = (bOrigin ? Hierarchy->GetGlobalTransform(Origin, true) : Hierarchy->GetGlobalTransform(Item, true)).GetLocation();
	const FVector From = (bOrigin ? Hierarchy->GetGlobalTransform(Origin, false) : Hierarchy->GetGlobalTransform(Item, false)).GetLocation();
	const FVector Rest = (Hierarchy->GetGlobalTransform(Target, true).GetLocation() - From0).GetSafeNormal();
	const FVector Now = (Hierarchy->GetGlobalTransform(Target, false).GetLocation() - From).GetSafeNormal();
	if (Rest.IsNearlyZero() || Now.IsNearlyZero())
	{
		return;
	}
	// The rest direction as it is now: carried along by the item's parent motion (the head turning).
	FTransform ItemNow = Hierarchy->GetGlobalTransform(Item, false);
	const FTransform ItemRest = Hierarchy->GetGlobalTransform(Item, true);
	const FQuat Carry = ItemNow.GetRotation() * ItemRest.GetRotation().Inverse();
	const FVector RestNow = Carry.RotateVector(Rest);
	const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(RestNow, Now), FMath::Clamp(Weight, 0.f, 1.f));
	ItemNow.SetRotation((Turn * ItemNow.GetRotation()).GetNormalized());
	Hierarchy->SetGlobalTransform(Item, ItemNow, false, true);
}

FRigUnit_PuppetCloseLid_Execute()
{
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	const FVector LocalAxis = Axis.GetSafeNormal();
	if (!Hierarchy || FMath::Abs(Amount * Angle) < 1e-3f || LocalAxis.IsNearlyZero() || !Hierarchy->Contains(Pivot))
	{
		return;
	}
	const FTransform PivotNow = Hierarchy->GetGlobalTransform(Pivot, false);
	const FQuat SwingLocal(LocalAxis, FMath::DegreesToRadians(Angle * Amount));
	const FQuat Swing = PivotNow.GetRotation() * SwingLocal * PivotNow.GetRotation().Inverse();
	const FVector Centre = PivotNow.GetLocation();
	for (const FRigElementKey& Lid : Lids)
	{
		if (!Hierarchy->Contains(Lid))
		{
			continue;
		}
		FTransform T = Hierarchy->GetGlobalTransform(Lid, false);
		T.SetLocation(Centre + Swing.RotateVector(T.GetLocation() - Centre));
		T.SetRotation((Swing * T.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransform(Lid, T, false, true);
	}
}

FRigUnit_PuppetReach_Execute()
{
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	if (!Hierarchy || !Hierarchy->Contains(Upper) || !Hierarchy->Contains(Lower) || !Hierarchy->Contains(End) || !Hierarchy->Contains(Target))
	{
		return;
	}
	FTransform A = Hierarchy->GetGlobalTransform(Upper, false);
	FTransform B = Hierarchy->GetGlobalTransform(Lower, false);
	FTransform C = Hierarchy->GetGlobalTransform(End, false);
	const FTransform Goal = Hierarchy->GetGlobalTransform(Target, false);
	const double Length = FVector::Dist(A.GetLocation(), B.GetLocation()) + FVector::Dist(B.GetLocation(), C.GetLocation());
	if (Length < KINDA_SMALL_NUMBER)
	{
		return;
	}
	// The elbow keeps to the side it already bends to; a straight arm takes Bend, carried by the upper bone's parents.
	const FVector Along = (C.GetLocation() - A.GetLocation()).GetSafeNormal();
	FVector Side = B.GetLocation() - A.GetLocation();
	Side -= Along * FVector::DotProduct(Side, Along);
	if (Side.Size() < Length * 0.02)
	{
		const FQuat Carry = A.GetRotation() * Hierarchy->GetGlobalTransform(Upper, true).GetRotation().Inverse();
		Side = Carry.RotateVector(Bend);
	}
	const FVector Elbow = B.GetLocation() + Side.GetSafeNormal() * Length;
	AnimationCore::SolveTwoBoneIK(A, B, C, Elbow, Goal.GetLocation(), false, 1.0, 1.0);
	C.SetRotation(Goal.GetRotation());
	Hierarchy->SetGlobalTransform(Upper, A, false, true);
	Hierarchy->SetGlobalTransform(Lower, B, false, true);
	Hierarchy->SetGlobalTransform(End, C, false, true);
}

FRigUnit_PuppetDriveShapes_Execute()
{
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	if (!Hierarchy)
	{
		return;
	}
	auto Drive = [&](TConstArrayView<FName> Shapes, float Value)
	{
		for (const FName Shape : Shapes)
		{
			const FRigElementKey Curve(Shape, ERigElementType::Curve);
			if (Hierarchy->Contains(Curve))
			{
				const float Base = bAdd ? Hierarchy->GetCurveValue(Curve) : 0.f;
				Hierarchy->SetCurveValue(Curve, FMath::Min(Base + FMath::Clamp(Value, 0.f, 1.f), 1.f));
			}
		}
	};
	Drive(Positive, Amount);
	Drive(Negative, -Amount);
}
