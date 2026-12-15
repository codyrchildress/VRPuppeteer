#include "PuppetCharacterSetupLibrary.h"

#include "PuppetActor.h"
#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetRigDriver.h"

#include "Animation/MeshDeformer.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "EnhancedInputDeveloperSettings.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "IPythonScriptPlugin.h"
#include "InputMappingContext.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "Rigs/RigHierarchy.h"

namespace PuppetCharacterSetup
{
	constexpr float JawOpenDegrees = 22.f;
	const TCHAR* MappingContextPath = TEXT("/VRPuppeteer/Input/IMC_Puppeteer.IMC_Puppeteer");
	const TCHAR* SquashDeformerPath = TEXT("/VRPuppeteer/Deformers/DG_PuppetSquash.DG_PuppetSquash");

	void Report(TArray<FPuppetSetupResult>& Out, EPuppetSetupSeverity Severity, const FString& Text)
	{
		FPuppetSetupResult R;
		R.Severity = Severity;
		R.Text = Text;
		Out.Add(R);
	}

	void SortResults(TArray<FPuppetSetupResult>& Results)
	{
		Results.StableSort([](const FPuppetSetupResult& A, const FPuppetSetupResult& B) { return A.Severity < B.Severity; });
	}

	bool IsTransformLike(ERigControlType Type)
	{
		return Type == ERigControlType::Transform || Type == ERigControlType::TransformNoScale || Type == ERigControlType::EulerTransform;
	}

	bool IsFloatLike(ERigControlType Type)
	{
		return Type == ERigControlType::Float || Type == ERigControlType::ScaleFloat;
	}

	/** One rig control, with its module and its name split into lower-case words ("Arm L/Ik Fk Switch" -> arm l | ik fk switch). */
	struct FControl
	{
		FName Name;
		ERigControlType Type = ERigControlType::Float;
		float Max = 1.f;
		FString Module;
		TSet<FString> Leaf;
		TSet<FString> All;

		bool Has(const TCHAR* Word) const { return All.Contains(Word); }
		bool HasAny(std::initializer_list<const TCHAR*> Words) const
		{
			for (const TCHAR* Word : Words)
			{
				if (All.Contains(Word))
				{
					return true;
				}
			}
			return false;
		}
		bool IsSide(TCHAR Side) const { return Side == TEXT('L') ? HasAny({ TEXT("l"), TEXT("left") }) : HasAny({ TEXT("r"), TEXT("right") }); }
		bool HasSide() const { return IsSide(TEXT('L')) || IsSide(TEXT('R')); }
	};

	TSet<FString> SplitWords(const FString& Text)
	{
		FString Spaced;
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			const TCHAR C = Text[i];
			const bool bCamel = i > 0 && FChar::IsUpper(C) && FChar::IsLower(Text[i - 1]);
			if (bCamel || !FChar::IsAlnum(C))
			{
				Spaced += TEXT(' ');
			}
			if (FChar::IsAlnum(C))
			{
				Spaced += FChar::ToLower(C);
			}
		}
		TArray<FString> Words;
		Spaced.ParseIntoArrayWS(Words);
		TSet<FString> Out;
		for (const FString& Word : Words)
		{
			if (Word != TEXT("ctrl") && Word != TEXT("ctl") && Word != TEXT("control") && Word != TEXT("anim"))
			{
				Out.Add(Word);
			}
		}
		return Out;
	}

	/** Build the rig on the actor if it isn't running yet. Modular rigs only have all their controls inside a component. */
	UControlRigComponent* ReadyRig(APuppetActor* Puppet)
	{
		UControlRigComponent* Rig = Puppet ? Puppet->GetRig() : nullptr;
		if (!Rig || !Puppet->RigAsset)
		{
			return nullptr;
		}
		if (!Rig->GetControlRig())
		{
			Rig->Initialize();
		}
		if (!Rig->GetControlRig())
		{
			return nullptr;
		}
		Rig->Update(0.f);
		Rig->Update(0.f);
		return Rig;
	}

	TArray<FControl> ReadControls(UControlRigComponent* Rig)
	{
		TArray<FControl> Out;
		URigHierarchy* Hierarchy = Rig && Rig->GetControlRig() ? Rig->GetControlRig()->GetHierarchy() : nullptr;
		if (!Hierarchy)
		{
			return Out;
		}
		for (const FRigElementKey& Key : Hierarchy->GetAllKeys(false, ERigElementType::Control))
		{
			const FRigControlElement* Element = Hierarchy->Find<FRigControlElement>(Key);
			if (!Element)
			{
				continue;
			}
			FControl C;
			C.Name = Key.Name;
			C.Type = Hierarchy->GetControlType(Element);
			if (IsFloatLike(C.Type))
			{
				const float Max = Hierarchy->GetControlValue(Key, ERigControlValueType::Maximum).Get<float>();
				C.Max = Max > KINDA_SMALL_NUMBER && Max <= 1000.f ? Max : 1.f;
			}
			FString Leaf = Key.Name.ToString();
			int32 Slash = INDEX_NONE;
			if (Leaf.FindLastChar(TEXT('/'), Slash))
			{
				C.Module = Leaf.Left(Slash);
				Leaf = Leaf.Mid(Slash + 1);
			}
			C.Leaf = SplitWords(Leaf);
			C.All = SplitWords(C.Module).Union(C.Leaf);
			Out.Add(MoveTemp(C));
		}
		return Out;
	}

	/** The matching control with the fewest words: "Arm L/IK" wins over "Arm L/IK Offset Local". */
	const FControl* FindControl(const TArray<FControl>& Controls, TFunctionRef<bool(const FControl&)> Matches)
	{
		const FControl* Best = nullptr;
		for (const FControl& C : Controls)
		{
			if (Matches(C) && (!Best || C.All.Num() < Best->All.Num()))
			{
				Best = &C;
			}
		}
		return Best;
	}

	FPuppetControlBinding Bind(const TCHAR* Contract, FName Control, EPuppetRigValueKind Kind, float RigMin = 0.f, float RigMax = 1.f, float ContractMin = 0.f)
	{
		FPuppetControlBinding B;
		B.ContractName = FName(Contract);
		B.RigControl = Control;
		B.ValueKind = Kind;
		B.ContractMin = ContractMin;
		B.RigMin = RigMin;
		B.RigMax = RigMax;
		return B;
	}

	/**
	 * Match a body part against bone names from the usual sources: hand_l, LeftHand, mixamorig_LeftHand, J_Bip_L_Hand,
	 * CC_Base_L_Hand, hand.L and Bip001 L Hand all come down to "hand" on the left.
	 */
	FName FindPart(const USkeletalMesh& Mesh, TCHAR Side, std::initializer_list<const TCHAR*> Names)
	{
		static const TSet<FString> Noise = { TEXT("mixamorig"), TEXT("j"), TEXT("bip"), TEXT("bip001"), TEXT("bip01"), TEXT("cc"), TEXT("base"), TEXT("facial"), TEXT("adj"), TEXT("def"), TEXT("bone"), TEXT("c") };
		const FReferenceSkeleton& Skeleton = Mesh.GetRefSkeleton();
		TArray<TPair<TCHAR, FString>> Plain;
		for (int32 Index = 0; Index < Skeleton.GetNum(); ++Index)
		{
			TCHAR BoneSide = TEXT(' ');
			FString Rest;
			for (const FString& Word : SplitWords(Skeleton.GetBoneName(Index).ToString())) // a TSet keeps the order words were added in
			{
				if (Word == TEXT("l") || Word == TEXT("left")) { BoneSide = TEXT('L'); }
				else if (Word == TEXT("r") || Word == TEXT("right")) { BoneSide = TEXT('R'); }
				else if (!Noise.Contains(Word)) { Rest += Word; }
			}
			Plain.Emplace(BoneSide, Rest);
		}
		for (const TCHAR* Name : Names)
		{
			const int32 Index = Plain.IndexOfByPredicate([&](const TPair<TCHAR, FString>& P) { return P.Key == Side && P.Value == Name; });
			if (Index != INDEX_NONE)
			{
				return Skeleton.GetBoneName(Index);
			}
		}
		return NAME_None;
	}

	FTransform RestBone(const USkeletalMesh& Mesh, FName Bone)
	{
		const FReferenceSkeleton& Skeleton = Mesh.GetRefSkeleton();
		FTransform Out = FTransform::Identity;
		for (int32 Index = Skeleton.FindBoneIndex(Bone); Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
		{
			Out = Out * Skeleton.GetRefBonePose()[Index];
		}
		return Out;
	}

	float MeshHeight(const USkeletalMesh& Mesh)
	{
		return FMath::Max(static_cast<float>(Mesh.GetBounds().BoxExtent.Z) * 2.f, 1.f);
	}

	/**
	 * Which rotation of the jaw control opens the mouth: turn it 20 degrees each way about each axis, exactly as the rig
	 * driver writes it, and keep the one that drops a point ahead of the jaw bone (the chin) the most.
	 */
	bool MeasureJaw(UControlRigComponent& Rig, FName Control, FName JawBone, const FVector& Forward, float Height, EPuppetRigValueKind& OutKind, float& OutSign)
	{
		const FTransform Rest = Rig.GetBoneTransform(JawBone, EControlRigComponentSpace::ComponentSpace);
		const FVector Chin = Rest.GetLocation() + Forward * Height * 0.06f;
		const FVector ChinInBone = Rest.InverseTransformPosition(Chin);
		const FRotator RestRotator = Rig.GetControlRotator(Control, EControlRigComponentSpace::LocalSpace);
		float BestDrop = 0.f;
		for (const EPuppetRigValueKind Kind : { EPuppetRigValueKind::RotationPitch, EPuppetRigValueKind::RotationYaw, EPuppetRigValueKind::RotationRoll })
		{
			for (const float Sign : { 1.f, -1.f })
			{
				FRotator Turn = FRotator::ZeroRotator;
				switch (Kind)
				{
				case EPuppetRigValueKind::RotationPitch: Turn.Pitch = 20.f * Sign; break;
				case EPuppetRigValueKind::RotationYaw: Turn.Yaw = 20.f * Sign; break;
				default: Turn.Roll = 20.f * Sign; break;
				}
				Rig.SetControlRotator(Control, RestRotator + Turn, EControlRigComponentSpace::LocalSpace);
				Rig.Update(0.f);
				Rig.Update(0.f);
				const float Drop = Chin.Z - Rig.GetBoneTransform(JawBone, EControlRigComponentSpace::ComponentSpace).TransformPosition(ChinInBone).Z;
				if (Drop > BestDrop)
				{
					BestDrop = Drop;
					OutKind = Kind;
					OutSign = Sign;
				}
			}
		}
		Rig.SetControlRotator(Control, RestRotator, EControlRigComponentSpace::LocalSpace);
		Rig.Update(0.f);
		Rig.Update(0.f);
		return BestDrop > Height * 0.003f;
	}

	/** What the shipped profiles drive, and what a character without it misses. */
	struct FWanted { const TCHAR* Contract; const TCHAR* Without; };
	const FWanted WantedContracts[] = {
		{ TEXT("Jaw"), TEXT("the trigger won't open the mouth") },
		{ TEXT("Head"), TEXT("neither a hand nor the iPhone can turn the head") },
		{ TEXT("Eye_Target"), TEXT("the eyes won't look around") },
		{ TEXT("Blink_L"), TEXT("the left eye won't blink") },
		{ TEXT("Blink_R"), TEXT("the right eye won't blink") },
		{ TEXT("Arm_L_IK"), TEXT("the left arm can't be grabbed or posed") },
		{ TEXT("Arm_R_IK"), TEXT("the right arm can't be grabbed or posed") },
		{ TEXT("Brow_L"), TEXT("the left brow won't move") },
		{ TEXT("Brow_R"), TEXT("the right brow won't move") },
		{ TEXT("Mouth_Smile"), TEXT("no smile or frown") },
		{ TEXT("Airborne"), TEXT("the feet won't step (needs the CRM_PuppetLocomotion rig module)") },
	};
}

using namespace PuppetCharacterSetup;

FName UPuppetCharacterSetupLibrary::FindBodyBone(const USkeletalMesh* Mesh, FName Part)
{
	if (!Mesh)
	{
		return NAME_None;
	}
	FString Name = Part.ToString();
	TCHAR Side = TEXT(' ');
	if (Name.RemoveFromEnd(TEXT("_L"))) { Side = TEXT('L'); }
	else if (Name.RemoveFromEnd(TEXT("_R"))) { Side = TEXT('R'); }
	if (Name == TEXT("Head")) { return FindPart(*Mesh, Side, { TEXT("head"), TEXT("head01") }); }
	if (Name == TEXT("Jaw")) { return FindPart(*Mesh, Side, { TEXT("jaw"), TEXT("jaw01"), TEXT("jawroot"), TEXT("lowerjaw"), TEXT("mandible") }); }
	if (Name == TEXT("Body")) { return FindPart(*Mesh, Side, { TEXT("pelvis"), TEXT("hips"), TEXT("hip"), TEXT("spine"), TEXT("spine01"), TEXT("root") }); }
	if (Name == TEXT("Eye")) { return FindPart(*Mesh, Side, { TEXT("eye"), TEXT("eyeball"), TEXT("faceeye") }); }
	if (Name == TEXT("UpperArm")) { return FindPart(*Mesh, Side, { TEXT("upperarm"), TEXT("uparm"), TEXT("arm") }); }
	if (Name == TEXT("LowerArm")) { return FindPart(*Mesh, Side, { TEXT("lowerarm"), TEXT("forearm"), TEXT("elbow") }); }
	if (Name == TEXT("Hand")) { return FindPart(*Mesh, Side, { TEXT("hand"), TEXT("wrist") }); }
	if (Name == TEXT("Thigh")) { return FindPart(*Mesh, Side, { TEXT("thigh"), TEXT("upleg"), TEXT("upperleg") }); }
	return NAME_None;
}

UObject* UPuppetCharacterSetupLibrary::MakeStarterRig(const FString& Name, USkeletalMesh* Mesh, const FString& Folder, TArray<FPuppetSetupResult>& Results)
{
	Results.Reset();
	const FString CleanName = ObjectTools::SanitizeObjectName(Name.TrimStartAndEnd());
	auto Fail = [&Results](const FString& Text) -> UObject*
	{
		Report(Results, EPuppetSetupSeverity::Problem, Text);
		return nullptr;
	};
	if (CleanName.IsEmpty()) { return Fail(TEXT("Give the character a name.")); }
	if (!Mesh) { return Fail(TEXT("Pick the character's skeletal mesh.")); }
	const FString AssetName = TEXT("CR_") + CleanName;
	const FString PackageName = Folder / AssetName;
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(PackageName, false, &Reason))
	{
		return Fail(FString::Printf(TEXT("'%s' isn't a usable folder: %s"), *Folder, *Reason.ToString()));
	}
	if (FPackageName::DoesPackageExist(PackageName) || FindObject<UPackage>(nullptr, *PackageName))
	{
		return Fail(FString::Printf(TEXT("%s already exists. Pick it as the Control Rig, or use another name."), *PackageName));
	}
	IPythonScriptPlugin* Python = IPythonScriptPlugin::Get();
	if (!Python || !Python->IsPythonAvailable())
	{
		return Fail(TEXT("Python isn't available. Turn on the Python Editor Script Plugin and restart."));
	}
	FPythonCommandEx Command;
	Command.ExecutionMode = EPythonCommandExecutionMode::ExecuteStatement;
	Command.Command = FString::Printf(TEXT("import puppet_starter_rig; puppet_starter_rig.make('%s', '%s')"), *Mesh->GetPathName(), *PackageName);
	const bool bRan = Python->ExecPythonCommandEx(Command);
	for (const FPythonLogOutputEntry& Line : Command.LogOutput)
	{
		FString Text = Line.Output.TrimStartAndEnd();
		if (Text.RemoveFromStart(TEXT("[starter rig] ")))
		{
			Report(Results, Text.RemoveFromStart(TEXT("note: ")) ? EPuppetSetupSeverity::Note : EPuppetSetupSeverity::Good, Text);
		}
	}
	UObject* Rig = bRan ? LoadObject<UObject>(nullptr, *(PackageName + TEXT(".") + AssetName)) : nullptr;
	if (!Rig)
	{
		return Fail(TEXT("The starter rig couldn't be built. The Output Log says why."));
	}
	return Rig;
}

bool UPuppetCharacterSetupLibrary::IsProjectSetUp()
{
	const UEnhancedInputDeveloperSettings* Settings = GetDefault<UEnhancedInputDeveloperSettings>();
	return Settings->bEnableDefaultMappingContexts && Settings->DefaultMappingContexts.ContainsByPredicate([](const FDefaultContextSetting& S)
	{
		return S.InputMappingContext.ToSoftObjectPath().ToString() == MappingContextPath;
	});
}

bool UPuppetCharacterSetupLibrary::SetUpProject()
{
	if (IsProjectSetUp())
	{
		return true;
	}
	UEnhancedInputDeveloperSettings* Settings = GetMutableDefault<UEnhancedInputDeveloperSettings>();
	Settings->bEnableDefaultMappingContexts = true;
	FDefaultContextSetting Setting;
	Setting.InputMappingContext = TSoftObjectPtr<const UInputMappingContext>(FSoftObjectPath(MappingContextPath));
	Setting.bAddImmediately = true;
	Settings->DefaultMappingContexts.Add(Setting);
	return Settings->TryUpdateDefaultConfigFile();
}

TArray<FString> UPuppetCharacterSetupLibrary::ListRigControls(APuppetActor* Puppet)
{
	TArray<FString> Out;
	for (const FControl& C : ReadControls(ReadyRig(Puppet)))
	{
		Out.Add(FString::Printf(TEXT("%s  (%s)"), *C.Name.ToString(), *StaticEnum<ERigControlType>()->GetNameStringByValue((int64)C.Type)));
	}
	Out.Sort();
	return Out;
}

void UPuppetCharacterSetupLibrary::GuessDefinition(APuppetActor* Puppet, TArray<FPuppetSetupResult>& Results)
{
	Results.Reset();
	UPuppetComponent* Component = Puppet ? Puppet->GetPuppet() : nullptr;
	UPuppetDefinition* Definition = Component ? Component->Definition.Get() : nullptr;
	const USkeletalMesh* Mesh = Puppet && Puppet->GetMesh() ? Puppet->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	UControlRigComponent* Rig = ReadyRig(Puppet);
	if (!Definition || !Mesh || !Rig)
	{
		Report(Results, EPuppetSetupSeverity::Problem, TEXT("The puppet needs a mesh, a Control Rig and a definition before its bindings can be guessed."));
		return;
	}
	const TArray<FControl> Controls = ReadControls(Rig);
	const float Height = MeshHeight(*Mesh);
	TArray<FPuppetControlBinding> Bindings;
	auto Found = [&Results](const FString& Text) { Report(Results, EPuppetSetupSeverity::Good, Text); };

	// Jaw: the axis is measured, because every rig orients it differently.
	const FName JawBone = FindBodyBone(Mesh, TEXT("Jaw"));
	if (const FControl* Jaw = FindControl(Controls, [](const FControl& C)
	{
		return C.Leaf.Contains(TEXT("jaw")) && !C.HasSide() && !C.HasAny({ TEXT("reverse"), TEXT("offset") }) && C.Type != ERigControlType::Bool;
	}))
	{
		EPuppetRigValueKind Kind = EPuppetRigValueKind::RotationPitch;
		float Sign = 1.f;
		if (IsFloatLike(Jaw->Type))
		{
			Bindings.Add(Bind(TEXT("Jaw"), Jaw->Name, EPuppetRigValueKind::Float, 0.f, Jaw->Max));
			Found(FString::Printf(TEXT("Jaw: '%s' (0 to %g)"), *Jaw->Name.ToString(), Jaw->Max));
		}
		else if ((IsTransformLike(Jaw->Type) || Jaw->Type == ERigControlType::Rotator) && !JawBone.IsNone()
			&& MeasureJaw(*Rig, Jaw->Name, JawBone, FRotator(0.f, Component->ForwardYaw, 0.f).Vector(), Height, Kind, Sign))
		{
			Bindings.Add(Bind(TEXT("Jaw"), Jaw->Name, Kind, 0.f, Sign * JawOpenDegrees));
			Found(FString::Printf(TEXT("Jaw: '%s' opens with %s %+.0f degrees (measured)"), *Jaw->Name.ToString(),
				*StaticEnum<EPuppetRigValueKind>()->GetDisplayNameTextByValue((int64)Kind).ToString(), Sign * JawOpenDegrees));
		}
		else
		{
			Report(Results, EPuppetSetupSeverity::Warning, FString::Printf(TEXT("Found a jaw control '%s', but turning it didn't move a jaw bone. Bind Jaw by hand."), *Jaw->Name.ToString()));
		}
	}

	if (const FControl* Head = FindControl(Controls, [](const FControl& C)
	{
		const bool bNamedHead = C.Leaf.Contains(TEXT("head")) && C.Leaf.Num() <= 2 && !C.HasAny({ TEXT("fk"), TEXT("offset"), TEXT("top"), TEXT("squash") });
		const bool bNeckEnd = C.Has(TEXT("neck")) && C.Leaf.Contains(TEXT("end")) && C.Leaf.Contains(TEXT("ik"));
		return IsTransformLike(C.Type) && !C.HasSide() && (bNamedHead || bNeckEnd);
	}))
	{
		Bindings.Add(Bind(TEXT("Head"), Head->Name, EPuppetRigValueKind::Transform));
		Found(FString::Printf(TEXT("Head: '%s'"), *Head->Name.ToString()));
	}
	// Eye aim: one target both eyes look at.
	if (const FControl* Aim = FindControl(Controls, [](const FControl& C)
	{
		return IsTransformLike(C.Type) && !C.HasSide() && C.HasAny({ TEXT("eye"), TEXT("eyes") }) && C.HasAny({ TEXT("aim"), TEXT("target"), TEXT("look"), TEXT("lookat") });
	}))
	{
		Bindings.Add(Bind(TEXT("Eye_Target"), Aim->Name, EPuppetRigValueKind::Transform));
		Found(FString::Printf(TEXT("Eye_Target: '%s'"), *Aim->Name.ToString()));
	}
	if (const FControl* Smile = FindControl(Controls, [](const FControl& C) { return IsFloatLike(C.Type) && !C.HasSide() && C.Leaf.Contains(TEXT("smile")); }))
	{
		Bindings.Add(Bind(TEXT("Mouth_Smile"), Smile->Name, EPuppetRigValueKind::Float, -Smile->Max, Smile->Max, -1.f));
		Found(FString::Printf(TEXT("Mouth_Smile: '%s' (-%g to %g)"), *Smile->Name.ToString(), Smile->Max, Smile->Max));
	}
	if (const FControl* Airborne = FindControl(Controls, [](const FControl& C) { return IsFloatLike(C.Type) && C.Leaf.Contains(TEXT("airborne")); }))
	{
		Bindings.Add(Bind(TEXT("Airborne"), Airborne->Name, EPuppetRigValueKind::Float));
		Found(FString::Printf(TEXT("Airborne: '%s' (walking feet)"), *Airborne->Name.ToString()));
	}
	for (const TCHAR Side : { TEXT('L'), TEXT('R') })
	{
		if (const FControl* Blink = FindControl(Controls, [Side](const FControl& C) { return IsFloatLike(C.Type) && C.IsSide(Side) && C.Has(TEXT("blink")); }))
		{
			const FString Contract = FString::Printf(TEXT("Blink_%c"), Side);
			Bindings.Add(Bind(*Contract, Blink->Name, EPuppetRigValueKind::Float, 0.f, Blink->Max));
			Found(FString::Printf(TEXT("%s: '%s' (0 to %g)"), *Contract, *Blink->Name.ToString(), Blink->Max));
		}
		// Brow_L moves the whole brow; Brow_Inner_L and Brow_Outer_L its two ends.
		for (const TCHAR* Part : { TEXT(""), TEXT("Inner_"), TEXT("Outer_") })
		{
			const FString Word = FString(Part).LeftChop(1).ToLower();
			if (const FControl* Brow = FindControl(Controls, [Side, &Word](const FControl& C)
			{
				const bool bPart = Word.IsEmpty() ? !C.HasAny({ TEXT("inner"), TEXT("outer") }) : C.Has(*Word);
				return IsFloatLike(C.Type) && C.IsSide(Side) && C.HasAny({ TEXT("brow"), TEXT("eyebrow") }) && bPart;
			}))
			{
				const FString Contract = FString::Printf(TEXT("Brow_%s%c"), Part, Side);
				Bindings.Add(Bind(*Contract, Brow->Name, EPuppetRigValueKind::Float, -Brow->Max, Brow->Max, -1.f));
				Found(FString::Printf(TEXT("%s: '%s' (-%g to %g)"), *Contract, *Brow->Name.ToString(), Brow->Max, Brow->Max));
			}
		}
		if (const FControl* Arm = FindControl(Controls, [Side](const FControl& C)
		{
			return IsTransformLike(C.Type) && C.IsSide(Side) && C.Has(TEXT("ik")) && C.HasAny({ TEXT("arm"), TEXT("hand"), TEXT("wrist") })
				&& !C.HasAny({ TEXT("fk"), TEXT("pole"), TEXT("pv"), TEXT("vector"), TEXT("elbow"), TEXT("shoulder"), TEXT("offset"), TEXT("leg"), TEXT("foot") });
		}))
		{
			const FString Contract = FString::Printf(TEXT("Arm_%c_IK"), Side);
			FPuppetControlBinding B = Bind(*Contract, Arm->Name, EPuppetRigValueKind::Transform);
			const FControl* Switch = FindControl(Controls, [Arm, Side](const FControl& C)
			{
				return C.Type == ERigControlType::Bool && C.Module == Arm->Module && C.IsSide(Side) && C.Has(TEXT("ik"))
					&& (!Arm->Module.IsEmpty() || C.HasAny({ TEXT("arm"), TEXT("hand"), TEXT("wrist") }));
			});
			B.EnableBoolWhileDriven = Switch ? Switch->Name : NAME_None;
			Bindings.Add(B);
			Found(FString::Printf(TEXT("%s: '%s'%s"), *Contract, *Arm->Name.ToString(), Switch ? *FString::Printf(TEXT(", with the switch '%s'"), *Switch->Name.ToString()) : TEXT("")));
		}
	}

	// Grab points: the body carries the whole puppet; the head and hands only where a binding can follow the hand.
	TArray<FPuppetGrabPointSpec> Grabs;
	auto AddGrab = [&](FName Bone, const TCHAR* Contract, float Share)
	{
		if (Bone.IsNone() || (Contract && !Bindings.ContainsByPredicate([Contract](const FPuppetControlBinding& B) { return B.ContractName == FName(Contract); })))
		{
			return;
		}
		FPuppetGrabPointSpec G;
		G.Bone = Bone;
		G.bIsRoot = Contract == nullptr;
		G.Contract = Contract ? FName(Contract) : NAME_None;
		G.Radius = FMath::RoundToFloat(FMath::Clamp(Height * Share, 4.f, 60.f));
		Grabs.Add(G);
		Found(FString::Printf(TEXT("Grab point: %s at '%s', radius %.0f cm"), Contract ? Contract : TEXT("whole body"), *Bone.ToString(), G.Radius));
	};
	const FName HeadBone = FindBodyBone(Mesh, TEXT("Head"));
	AddGrab(FindBodyBone(Mesh, TEXT("Body")), nullptr, 0.2f);
	AddGrab(HeadBone, TEXT("Head"), 0.13f);
	AddGrab(FindBodyBone(Mesh, TEXT("Hand_L")), TEXT("Arm_L_IK"), 0.08f);
	AddGrab(FindBodyBone(Mesh, TEXT("Hand_R")), TEXT("Arm_R_IK"), 0.08f);

	TArray<FName> EyeBones;
	for (const FName Bone : { FindBodyBone(Mesh, TEXT("Eye_L")), FindBodyBone(Mesh, TEXT("Eye_R")) })
	{
		if (!Bone.IsNone())
		{
			EyeBones.Add(Bone);
		}
	}

	Definition->Modify();
	Definition->Controls = Bindings;
	Definition->GrabPoints = Grabs;
	Definition->EyeBone = HeadBone;
	Definition->EyeCenterBones = EyeBones;
	Definition->SquashDeformer = LoadObject<UMeshDeformer>(nullptr, SquashDeformerPath);
	Definition->PostEditChange();
	Definition->MarkPackageDirty();

	Component->Modify();
	Component->LatencyBone = JawBone;
	Component->LegRagdoll.bEnabled = Mesh->GetPhysicsAsset() != nullptr && !FindBodyBone(Mesh, TEXT("Thigh_L")).IsNone() && !FindBodyBone(Mesh, TEXT("Thigh_R")).IsNone();
}

APuppetActor* UPuppetCharacterSetupLibrary::CreatePuppet(const FString& Name, USkeletalMesh* Mesh, UObject* RigAsset, const FString& Folder, FVector Location, TArray<FPuppetSetupResult>& Results)
{
	Results.Reset();
	const FString CleanName = ObjectTools::SanitizeObjectName(Name.TrimStartAndEnd());
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	auto Fail = [&Results](const FString& Text) -> APuppetActor*
	{
		Report(Results, EPuppetSetupSeverity::Problem, Text);
		return nullptr;
	};
	if (CleanName.IsEmpty()) { return Fail(TEXT("Give the character a name.")); }
	if (!Mesh) { return Fail(TEXT("Pick the character's skeletal mesh.")); }
	if (!RigAsset) { return Fail(TEXT("Pick the character's Control Rig.")); }
	if (!World || GEditor->PlayWorld) { return Fail(TEXT("Open a level and stop Play first.")); }

	const FString AssetName = TEXT("DA_") + CleanName;
	const FString PackageName = Folder / AssetName;
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(PackageName, false, &Reason))
	{
		return Fail(FString::Printf(TEXT("'%s' isn't a usable folder: %s"), *Folder, *Reason.ToString()));
	}
	if (FPackageName::DoesPackageExist(PackageName) || FindObject<UPackage>(nullptr, *PackageName))
	{
		return Fail(FString::Printf(TEXT("%s already exists. Pick another name, or select its puppet and press Guess bindings."), *PackageName));
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transactional;
	// Characters face +Y in their own space; yaw 90 turns them toward a player start that looks along +X.
	APuppetActor* Actor = World->SpawnActor<APuppetActor>(APuppetActor::StaticClass(), FTransform(FRotator(0.f, 90.f, 0.f), Location), Params);
	if (!Actor)
	{
		return Fail(TEXT("The puppet actor could not be placed in this level."));
	}
	UPackage* Package = CreatePackage(*PackageName);
	UPuppetDefinition* Definition = NewObject<UPuppetDefinition>(Package, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	Definition->PuppetName = FName(*CleanName);
	FAssetRegistryModule::AssetCreated(Definition);
	Definition->MarkPackageDirty();

	Actor->SetActorLabel(CleanName);
	Actor->GetMesh()->SetSkeletalMeshAsset(Mesh);
	Actor->RigAsset = RigAsset;
	Actor->GetPuppet()->Definition = Definition;
	Actor->RerunConstructionScripts();
	Actor->MarkPackageDirty();

	GuessDefinition(Actor, Results);
	TArray<FPuppetSetupResult> Checks = CheckPuppet(Actor);
	Checks.RemoveAll([](const FPuppetSetupResult& R) { return R.Severity == EPuppetSetupSeverity::Good; });
	Results.Append(Checks);
	SortResults(Results);
	return Actor;
}

TArray<FPuppetSetupResult> UPuppetCharacterSetupLibrary::CheckPuppet(APuppetActor* Puppet)
{
	using S = EPuppetSetupSeverity;
	TArray<FPuppetSetupResult> Out;
	if (!Puppet || !Puppet->GetPuppet())
	{
		Report(Out, S::Problem, TEXT("Select a puppet actor in the level."));
		return Out;
	}
	const UPuppetComponent* Component = Puppet->GetPuppet();
	const USkeletalMesh* Mesh = Puppet->GetMesh() ? Puppet->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	const UPuppetDefinition* Definition = Component->Definition;
	if (!Mesh) { Report(Out, S::Problem, TEXT("No skeletal mesh on the Mesh component.")); }
	if (!Puppet->RigAsset) { Report(Out, S::Problem, TEXT("No Rig Asset set on the puppet actor.")); }
	if (!Definition) { Report(Out, S::Problem, TEXT("No Definition set on the Puppet component.")); }
	if (!Component->Driver) { Report(Out, S::Problem, TEXT("No Driver on the Puppet component. Choose Puppet Direct Rig Driver.")); }
	if (Out.Num())
	{
		return Out;
	}
	UControlRigComponent* Rig = ReadyRig(Puppet);
	const TArray<FControl> Controls = ReadControls(Rig);
	if (Controls.Num() == 0)
	{
		Report(Out, S::Problem, TEXT("The Control Rig has no controls, or failed to start. Open it and check that it compiles."));
		return Out;
	}
	auto Find = [&Controls](FName Name) { return Controls.FindByPredicate([Name](const FControl& C) { return C.Name == Name; }); };
	auto BoneExists = [Mesh](FName Bone) { return Mesh->GetRefSkeleton().FindBoneIndex(Bone) != INDEX_NONE; };

	int32 Working = 0;
	for (const FPuppetControlBinding& B : Definition->Controls)
	{
		const FString Label = FString::Printf(TEXT("%s -> '%s'"), *B.ContractName.ToString(), *B.RigControl.ToString());
		const FControl* C = Find(B.RigControl);
		if (B.ContractName.IsNone())
		{
			Report(Out, S::Problem, FString::Printf(TEXT("A binding to '%s' has no contract name."), *B.RigControl.ToString()));
			continue;
		}
		if (!C)
		{
			Report(Out, S::Problem, FString::Printf(TEXT("%s: the rig has no control with that name. Names include the module, e.g. Face/jaw."), *Label));
			continue;
		}
		bool bFits = false;
		switch (B.ValueKind)
		{
		case EPuppetRigValueKind::Float: bFits = IsFloatLike(C->Type); break;
		case EPuppetRigValueKind::Transform: bFits = IsTransformLike(C->Type); break;
		case EPuppetRigValueKind::RotationPitch:
		case EPuppetRigValueKind::RotationYaw:
		case EPuppetRigValueKind::RotationRoll: bFits = IsTransformLike(C->Type) || C->Type == ERigControlType::Rotator; break;
		default: bFits = IsTransformLike(C->Type) || C->Type == ERigControlType::Position; break;
		}
		if (!bFits)
		{
			Report(Out, S::Problem, FString::Printf(TEXT("%s: Value Kind is %s, but the control is a %s."), *Label,
				*StaticEnum<EPuppetRigValueKind>()->GetDisplayNameTextByValue((int64)B.ValueKind).ToString(), *StaticEnum<ERigControlType>()->GetNameStringByValue((int64)C->Type)));
			continue;
		}
		if (B.ValueKind != EPuppetRigValueKind::Transform && (FMath::IsNearlyEqual(B.RigMin, B.RigMax) || FMath::IsNearlyEqual(B.ContractMin, B.ContractMax)))
		{
			Report(Out, S::Warning, FString::Printf(TEXT("%s: its range is empty, so it never moves."), *Label));
		}
		if (!B.EnableBoolWhileDriven.IsNone() && !Find(B.EnableBoolWhileDriven))
		{
			Report(Out, S::Warning, FString::Printf(TEXT("%s: the switch '%s' isn't on the rig."), *Label, *B.EnableBoolWhileDriven.ToString()));
		}
		++Working;
	}
	for (const FWanted& W : WantedContracts)
	{
		if (!Definition->FindBinding(FName(W.Contract)))
		{
			Report(Out, S::Note, FString::Printf(TEXT("%s isn't bound: %s."), W.Contract, W.Without));
		}
	}

	bool bRoot = false;
	for (const FPuppetGrabPointSpec& G : Definition->GrabPoints)
	{
		bRoot |= G.bIsRoot;
		if (!G.Bone.IsNone() && !BoneExists(G.Bone) && !Mesh->FindSocket(G.Bone))
		{
			Report(Out, S::Problem, FString::Printf(TEXT("Grab point '%s': the mesh has no bone or socket with that name."), *G.Bone.ToString()));
		}
		if (!G.bIsRoot && !Definition->FindBinding(G.Contract))
		{
			Report(Out, S::Warning, FString::Printf(TEXT("Grab point '%s' drives '%s', which isn't bound."), *G.Bone.ToString(), *G.Contract.ToString()));
		}
	}
	if (!bRoot)
	{
		Report(Out, S::Problem, TEXT("No grab point has Is Root on, so the puppet can't be picked up."));
	}
	if (!Definition->EyeBone.IsNone() && !BoneExists(Definition->EyeBone))
	{
		Report(Out, S::Warning, FString::Printf(TEXT("Eye Bone '%s' isn't on the mesh."), *Definition->EyeBone.ToString()));
	}
	for (const FName Bone : Definition->EyeCenterBones)
	{
		if (!BoneExists(Bone))
		{
			Report(Out, S::Warning, FString::Printf(TEXT("Eye Center Bone '%s' isn't on the mesh."), *Bone.ToString()));
		}
	}

	// A rig built for another character runs, but drags this mesh to the other one's proportions.
	const FName HeadBone = FindBodyBone(Mesh, TEXT("Head"));
	if (!HeadBone.IsNone() && Rig->DoesElementExist(HeadBone, ERigElementType::Bone))
	{
		const float RigZ = Rig->GetInitialBoneTransform(HeadBone, EControlRigComponentSpace::ComponentSpace).GetLocation().Z;
		const float MeshZ = RestBone(*Mesh, HeadBone).GetLocation().Z;
		if (FMath::Abs(RigZ - MeshZ) > MeshHeight(*Mesh) * 0.1f)
		{
			Report(Out, S::Warning, FString::Printf(TEXT("The rig's head is at %.0f cm but the mesh's is at %.0f cm. The rig looks built for a different character."), RigZ, MeshZ));
		}
	}
	else if (!HeadBone.IsNone())
	{
		Report(Out, S::Warning, TEXT("The rig doesn't have the mesh's head bone. Check that it was built on this mesh's skeleton."));
	}
	if (!Definition->SquashDeformer)
	{
		Report(Out, S::Note, TEXT("No Squash Deformer: the body won't squash when it lands."));
	}
	if (Component->LegRagdoll.bEnabled && !Mesh->GetPhysicsAsset())
	{
		Report(Out, S::Warning, TEXT("Leg Ragdoll is on, but the mesh has no physics asset, so the legs won't swing."));
	}
	Report(Out, S::Good, FString::Printf(TEXT("%d of %d bindings reach a control; the rig has %d controls."), Working, Definition->Controls.Num(), Controls.Num()));
	SortResults(Out);
	return Out;
}
