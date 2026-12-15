// Character setup: body parts are found whatever the skeleton's naming, and bad input is refused without making anything.

#include "Misc/AutomationTest.h"

#include "PuppetCharacterSetupLibrary.h"
#include "PuppetActor.h"

#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	USkeletalMesh* MeshWithBones(std::initializer_list<const TCHAR*> Names)
	{
		USkeletalMesh* Mesh = NewObject<USkeletalMesh>(GetTransientPackage(), NAME_None, RF_Transient);
		FReferenceSkeletonModifier Modifier(Mesh->GetRefSkeleton(), nullptr);
		int32 Parent = INDEX_NONE;
		for (const TCHAR* Name : Names)
		{
			Modifier.Add(FMeshBoneInfo(FName(Name), Name, Parent), FTransform(FVector(0, 0, 10)));
			++Parent;
		}
		return Mesh;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetBodyBoneTest, "VRPuppeteer.Editor.CharacterSetup.BodyBones", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetBodyBoneTest::RunTest(const FString& Parameters)
{
	struct FCase { const TCHAR* Style; USkeletalMesh* Mesh; const TCHAR* Head; const TCHAR* HandL; const TCHAR* UpperR; };
	const FCase Cases[] = {
		{ TEXT("Unreal"), MeshWithBones({ TEXT("root"), TEXT("pelvis"), TEXT("head"), TEXT("upperarm_twist_01_r"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("hand_l") }), TEXT("head"), TEXT("hand_l"), TEXT("upperarm_r") },
		{ TEXT("Mixamo"), MeshWithBones({ TEXT("mixamorig_Hips"), TEXT("mixamorig_Head"), TEXT("mixamorig_HeadTop_End"), TEXT("mixamorig_RightArm"), TEXT("mixamorig_LeftForeArm"), TEXT("mixamorig_LeftHand"), TEXT("mixamorig_LeftHandIndex1") }), TEXT("mixamorig_Head"), TEXT("mixamorig_LeftHand"), TEXT("mixamorig_RightArm") },
		{ TEXT("VRoid"), MeshWithBones({ TEXT("J_Bip_C_Hips"), TEXT("J_Bip_C_Head"), TEXT("J_Bip_R_UpperArm"), TEXT("J_Bip_L_LowerArm"), TEXT("J_Bip_L_Hand") }), TEXT("J_Bip_C_Head"), TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_UpperArm") },
		{ TEXT("Character Creator"), MeshWithBones({ TEXT("CC_Base_Hip"), TEXT("CC_Base_Head"), TEXT("CC_Base_R_Upperarm"), TEXT("CC_Base_L_Forearm"), TEXT("CC_Base_L_Hand") }), TEXT("CC_Base_Head"), TEXT("CC_Base_L_Hand"), TEXT("CC_Base_R_Upperarm") },
		{ TEXT("Blender"), MeshWithBones({ TEXT("hips"), TEXT("head"), TEXT("upper_arm_R"), TEXT("forearm_L"), TEXT("hand_L") }), TEXT("head"), TEXT("hand_L"), TEXT("upper_arm_R") },
	};
	for (const FCase& C : Cases)
	{
		TestEqual(FString::Printf(TEXT("%s head"), C.Style), UPuppetCharacterSetupLibrary::FindBodyBone(C.Mesh, TEXT("Head")), FName(C.Head));
		TestEqual(FString::Printf(TEXT("%s left hand"), C.Style), UPuppetCharacterSetupLibrary::FindBodyBone(C.Mesh, TEXT("Hand_L")), FName(C.HandL));
		TestEqual(FString::Printf(TEXT("%s right upper arm"), C.Style), UPuppetCharacterSetupLibrary::FindBodyBone(C.Mesh, TEXT("UpperArm_R")), FName(C.UpperR));
		TestNotEqual(FString::Printf(TEXT("%s body"), C.Style), UPuppetCharacterSetupLibrary::FindBodyBone(C.Mesh, TEXT("Body")), FName(NAME_None));
		TestEqual(FString::Printf(TEXT("%s has no jaw"), C.Style), UPuppetCharacterSetupLibrary::FindBodyBone(C.Mesh, TEXT("Jaw")), FName(NAME_None));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetSetupRefusalTest, "VRPuppeteer.Editor.CharacterSetup.Refusals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetSetupRefusalTest::RunTest(const FString& Parameters)
{
	TArray<FPuppetSetupResult> Results;
	auto Problem = [&Results]() { return Results.Num() > 0 && Results[0].Severity == EPuppetSetupSeverity::Problem; };
	TestNull(TEXT("no name"), UPuppetCharacterSetupLibrary::CreatePuppet(TEXT(" "), nullptr, nullptr, TEXT("/Game/Puppets"), FVector::ZeroVector, Results));
	TestTrue(TEXT("no name is a problem"), Problem());
	TestNull(TEXT("no mesh"), UPuppetCharacterSetupLibrary::MakeStarterRig(TEXT("Nobody"), nullptr, TEXT("/Game/Puppets"), Results));
	TestTrue(TEXT("no mesh is a problem"), Problem());
	TestNull(TEXT("bad folder"), UPuppetCharacterSetupLibrary::MakeStarterRig(TEXT("Nobody"), MeshWithBones({ TEXT("head") }), TEXT("not a folder"), Results));
	TestTrue(TEXT("bad folder is a problem"), Problem());
	const TArray<FPuppetSetupResult> None = UPuppetCharacterSetupLibrary::CheckPuppet(nullptr);
	TestTrue(TEXT("checking nothing says so"), None.Num() == 1 && None[0].Severity == EPuppetSetupSeverity::Problem);
	return true;
}

#endif
