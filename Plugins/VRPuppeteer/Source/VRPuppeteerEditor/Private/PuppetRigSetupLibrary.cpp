#include "PuppetRigSetupLibrary.h"

#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "MeshDescription.h"
#include "SkeletalMeshAttributes.h"

namespace
{
	FTransform RefComponentSpace(const FReferenceSkeleton& Ref, int32 Bone)
	{
		FTransform T = FTransform::Identity;
		for (int32 B = Bone; B != INDEX_NONE; B = Ref.GetParentIndex(B))
		{
			T = T * Ref.GetRefBonePose()[B];
		}
		return T;
	}
}

FString UPuppetRigSetupLibrary::MeasureLidClosure(USkeletalMesh* Mesh, FName Pivot, FName UpperLidBone, FName LowerLidBone, FVector& OutAxis, float& OutAngle, float MinWeight)
{
	OutAxis = FVector::ZeroVector;
	OutAngle = 0.f;
	FString OutReport;
	if (!Mesh || !Mesh->GetImportedModel() || Mesh->GetImportedModel()->LODModels.Num() == 0)
	{
		OutReport = TEXT("no mesh or no imported model");
		return OutReport;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const int32 PivotIndex = Ref.FindBoneIndex(Pivot), UpperIndex = Ref.FindBoneIndex(UpperLidBone), LowerIndex = Ref.FindBoneIndex(LowerLidBone);
	if (PivotIndex == INDEX_NONE || UpperIndex == INDEX_NONE || LowerIndex == INDEX_NONE)
	{
		OutReport = FString::Printf(TEXT("missing bone (%s %d, %s %d, %s %d)"), *Pivot.ToString(), PivotIndex, *UpperLidBone.ToString(), UpperIndex, *LowerLidBone.ToString(), LowerIndex);
		return OutReport;
	}
	const FTransform PivotCS = RefComponentSpace(Ref, PivotIndex);
	const FVector Centre = PivotCS.GetLocation();
	TArray<FVector> Upper, Lower;
	// The source skin: the mesh description (its bone indices are the reference skeleton's). A mesh imported straight into
	// 5.9 can have an imported model whose sections carry only the root, so the model is the fallback.
	const FSkeletalMeshLODModel& LOD = Mesh->GetImportedModel()->LODModels[0];
	FString Source = TEXT("mesh description");
	if (const FMeshDescription* Description = Mesh->HasMeshDescription(0) ? Mesh->GetMeshDescription(0) : nullptr)
	{
		const FSkeletalMeshConstAttributes Attributes(*Description);
		const FSkinWeightsVertexAttributesConstRef Weights = Attributes.GetVertexSkinWeights();
		const TVertexAttributesConstRef<FVector3f> Positions = Description->GetVertexPositions();
		for (const FVertexID V : Description->Vertices().GetElementIDs())
		{
			for (const UE::AnimationCore::FBoneWeight W : Weights.Get(V))
			{
				const int32 Bone = W.GetBoneIndex();
				if (W.GetWeight() >= MinWeight && (Bone == UpperIndex || Bone == LowerIndex))
				{
					(Bone == UpperIndex ? Upper : Lower).Add(FVector(Positions[V]) - Centre);
				}
			}
		}
	}
	if (Upper.IsEmpty() && Lower.IsEmpty())
	{
		Source = TEXT("imported model");
		for (const FSkelMeshSection& Section : LOD.Sections)
		{
			for (const FSoftSkinVertex& V : Section.SoftVertices)
			{
				for (int32 I = 0; I < MAX_TOTAL_INFLUENCES; ++I)
				{
					if (V.InfluenceWeights[I] == 0 || !Section.BoneMap.IsValidIndex(V.InfluenceBones[I]))
					{
						continue;
					}
					const int32 Bone = Section.BoneMap[V.InfluenceBones[I]];
					if (V.InfluenceWeights[I] / 65535.f < MinWeight || (Bone != UpperIndex && Bone != LowerIndex))
					{
						continue;
					}
					(Bone == UpperIndex ? Upper : Lower).Add(FVector(V.Position) - Centre);
				}
			}
		}
	}
	if (Upper.Num() < 3 || Lower.Num() < 3)
	{
		// Which bones do skin the vertices around the eye centre?
		TMap<int32, int32> Near, All;
		int32 Total = 0, Close = 0;
		for (const FSkelMeshSection& Section : LOD.Sections)
		{
			for (const FSoftSkinVertex& V : Section.SoftVertices)
			{
				++Total;
				for (int32 I = 0; I < MAX_TOTAL_INFLUENCES; ++I)
				{
					if (V.InfluenceWeights[I] > 0 && Section.BoneMap.IsValidIndex(V.InfluenceBones[I]))
					{
						All.FindOrAdd(Section.BoneMap[V.InfluenceBones[I]])++;
					}
				}
				if (FVector::Dist(FVector(V.Position), Centre) > 4.f)
				{
					continue;
				}
				++Close;
				for (int32 I = 0; I < MAX_TOTAL_INFLUENCES; ++I)
				{
					if (V.InfluenceWeights[I] > 0 && Section.BoneMap.IsValidIndex(V.InfluenceBones[I]))
					{
						Near.FindOrAdd(Section.BoneMap[V.InfluenceBones[I]])++;
					}
				}
			}
		}
		Near.ValueSort([](int32 A, int32 B) { return A > B; });
		TArray<FString> Top;
		for (const TPair<int32, int32>& P : Near)
		{
			if (Top.Num() < 16) { Top.Add(FString::Printf(TEXT("%s %d"), *Ref.GetBoneName(P.Key).ToString(), P.Value)); }
		}
		All.ValueSort([](int32 A, int32 B) { return A > B; });
		TArray<FString> AllTop;
		for (const TPair<int32, int32>& P : All)
		{
			if (AllTop.Num() < 12) { AllTop.Add(FString::Printf(TEXT("%s %d"), *Ref.GetBoneName(P.Key).ToString(), P.Value)); }
		}
		TArray<FString> SectionInfo;
		for (const FSkelMeshSection& Section : LOD.Sections)
		{
			SectionInfo.Add(FString::Printf(TEXT("%d verts / %d bones"), Section.SoftVertices.Num(), Section.BoneMap.Num()));
		}
		OutReport = FString::Printf(TEXT("too few weighted vertices (upper %d, lower %d at weight >= %.2f); %d vertices in %d sections (%s), %d within 4 cm of %s, skinned to: %s; whole mesh: %s"),
			Upper.Num(), Lower.Num(), MinWeight, Total, LOD.Sections.Num(), *FString::Join(SectionInfo, TEXT(", ")), Close, *Pivot.ToString(), *FString::Join(Top, TEXT(", ")), *FString::Join(AllTop, TEXT(", ")));
		return OutReport;
	}
	auto Mean = [](const TArray<FVector>& A) { FVector S = FVector::ZeroVector; for (const FVector& P : A) { S += P; } return S / A.Num(); };
	const FVector Cu = Mean(Upper), Cl = Mean(Lower);
	const FVector Axis = FVector::CrossProduct(Cu, Cl).GetSafeNormal();
	if (Axis.IsNearlyZero())
	{
		OutReport = TEXT("the upper and lower lids lie on one line through the eye centre");
		return OutReport;
	}
	// Angles in the swing plane, from the upper lid's centre toward the lower lid's.
	const FVector X = Cu.GetSafeNormal();
	const FVector Y = FVector::CrossProduct(Axis, X);
	auto Angle = [&](const FVector& P) { return FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(P, Y), FVector::DotProduct(P, X))); };
	TArray<float> Ua, La;
	for (const FVector& P : Upper) { Ua.Add(Angle(P)); }
	for (const FVector& P : Lower) { La.Add(Angle(P)); }
	Ua.Sort();
	La.Sort();
	// The margins, ignoring the outermost 5% of each group (stray weights).
	const float UpperMargin = Ua[FMath::Clamp(FMath::RoundToInt(Ua.Num() * 0.95f), 0, Ua.Num() - 1)];
	const float LowerMargin = La[FMath::Clamp(FMath::RoundToInt(La.Num() * 0.05f), 0, La.Num() - 1)];
	OutAngle = LowerMargin - UpperMargin;
	OutAxis = PivotCS.InverseTransformVectorNoScale(Axis).GetSafeNormal();
	OutReport = FString::Printf(TEXT("[%s] %s: %d upper vertices (%.1f..%.1f deg, margin %.1f), %d lower (%.1f..%.1f, margin %.1f), lower centre at %.1f deg; closes %.1f deg about %s (component %s)"),
		*Source, *UpperLidBone.ToString(), Upper.Num(), Ua[0], Ua.Last(), UpperMargin, Lower.Num(), La[0], La.Last(), LowerMargin, Angle(Cl), OutAngle,
		*OutAxis.ToCompactString(), *Axis.ToCompactString());
	if (OutAngle <= 0.f)
	{
		OutAngle = 0.f;
		OutReport += TEXT(" -- the margins overlap, not measured");
	}
	return OutReport;
}
