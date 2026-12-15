#include "PuppetTakeBakeLibrary.h"

#include "PuppetActor.h"
#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetPlaybackActor.h"
#include "PuppetTake.h"
#include "PuppetTakeRecorder.h"
#include "VRPuppeteerLog.h"

#include "Algo/BinarySearch.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Channels/MovieSceneDoubleChannel.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Channels/MovieSceneBoolChannel.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigAssetReference.h"
#include "ControlRigComponent.h"
#include "ControlRigSequencerEditorLibrary.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "LevelSequence.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/PackageName.h"
#include "MovieScene.h"
#include "MovieSceneBindingProxy.h"
#include "ObjectTools.h"
#include "Rigs/RigHierarchy.h"
#include "Sections/MovieScene3DTransformSection.h"
#include "Sections/MovieSceneFloatSection.h"
#include "Sequencer/MovieSceneControlRigParameterSection.h"
#include "Sequencer/MovieSceneControlRigParameterTrack.h"
#include "Tracks/MovieScene3DTransformTrack.h"
#include "Tracks/MovieSceneFloatTrack.h"
#include "Tracks/MovieSceneSpawnTrack.h"
#include "Sections/MovieSceneSpawnSection.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace PuppetBake
{
	/** The recorded frames around Time: Index and the blend toward Index + 1. */
	void Locate(const TArray<FPuppetTakePuppetFrame>& Frames, double Time, int32& OutIndex, float& OutAlpha)
	{
		const int32 Upper = Algo::UpperBoundBy(Frames, Time, [](const FPuppetTakePuppetFrame& F) { return F.Time; });
		OutIndex = FMath::Clamp(Upper - 1, 0, Frames.Num() - 1);
		OutAlpha = 0.f;
		if (Frames.IsValidIndex(OutIndex + 1))
		{
			const double Span = Frames[OutIndex + 1].Time - Frames[OutIndex].Time;
			OutAlpha = Span > 1e-6 ? float(FMath::Clamp((Time - Frames[OutIndex].Time) / Span, 0.0, 1.0)) : 0.f;
		}
	}

	FTransform BlendTransform(const FTransform& A, const FTransform& B, float Alpha)
	{
		FTransform Out;
		Out.Blend(A, B, Alpha);
		return Out;
	}

	/** One recorded tick at Time: floats and transforms blended between the frames around it (a contract only one of them sent keeps that frame's value). */
	FPuppetControlFrame Sample(const FPuppetTakePuppetTrack& Track, double Time)
	{
		int32 I;
		float Alpha;
		Locate(Track.Frames, Time, I, Alpha);
		const FPuppetTakePuppetFrame& A = Track.Frames[I];
		const FPuppetTakePuppetFrame& B = Track.Frames.IsValidIndex(I + 1) ? Track.Frames[I + 1] : A;
		FPuppetControlFrame Out;
		Out.Timestamp = Time;
		for (const TPair<FName, float>& Pair : A.Floats)
		{
			const float* Next = B.Floats.Find(Pair.Key);
			Out.Floats.Add(Pair.Key, Next ? FMath::Lerp(Pair.Value, *Next, Alpha) : Pair.Value);
		}
		for (const TPair<FName, FTransform>& Pair : A.Transforms)
		{
			const FTransform* Next = B.Transforms.Find(Pair.Key);
			Out.Transforms.Add(Pair.Key, Next ? BlendTransform(Pair.Value, *Next, Alpha) : Pair.Value);
		}
		return Out;
	}

	/** Drop keys the neighbouring kept keys already reproduce (linear) within Tolerance on every component. */
	template <typename T, typename FDist>
	void Reduce(TArray<FFrameNumber>& Frames, TArray<T>& Values, float Tolerance, FDist Dist)
	{
		if (Values.Num() < 3)
		{
			return;
		}
		TArray<FFrameNumber> KeptFrames = { Frames[0] };
		TArray<T> KeptValues = { Values[0] };
		for (int32 I = 1; I < Values.Num() - 1; ++I)
		{
			const float Span = float(Frames[I + 1].Value - KeptFrames.Last().Value);
			const float Alpha = Span > 0.f ? float(Frames[I].Value - KeptFrames.Last().Value) / Span : 0.f;
			if (Dist(KeptValues.Last(), Values[I + 1], Alpha, Values[I]) > Tolerance)
			{
				KeptFrames.Add(Frames[I]);
				KeptValues.Add(Values[I]);
			}
		}
		KeptFrames.Add(Frames.Last());
		KeptValues.Add(Values.Last());
		Frames = MoveTemp(KeptFrames);
		Values = MoveTemp(KeptValues);
	}

	float EulerDist(const FEulerTransform& A, const FEulerTransform& B, float Alpha, const FEulerTransform& V)
	{
		const FVector L = FMath::Lerp(A.Location, B.Location, Alpha);
		const FVector R = FMath::Lerp(FVector(A.Rotation.Pitch, A.Rotation.Yaw, A.Rotation.Roll), FVector(B.Rotation.Pitch, B.Rotation.Yaw, B.Rotation.Roll), Alpha);
		const FVector S = FMath::Lerp(A.Scale, B.Scale, Alpha);
		return FMath::Max3((L - V.Location).GetAbsMax(), (R - FVector(V.Rotation.Pitch, V.Rotation.Yaw, V.Rotation.Roll)).GetAbsMax(), (S - V.Scale).GetAbsMax());
	}

	/** A hidden copy of the puppet (mesh, rig, definition, the same direct driver) to turn recorded frames into control values. */
	struct FEvalPuppet
	{
		UWorld* World = nullptr;
		APuppetActor* Actor = nullptr;
		UControlRigComponent* Rig = nullptr;

		bool Make(USkeletalMesh* Mesh, UObject* RigAsset, UPuppetDefinition* Definition)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PuppetBakeWorld"));
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			Actor = World->SpawnActorDeferred<APuppetActor>(APuppetActor::StaticClass(), FTransform::Identity);
			Actor->GetMesh()->SetSkeletalMesh(Mesh);
			Actor->RigAsset = RigAsset;
			Actor->GetPuppet()->Definition = Definition;
			Actor->GetPuppet()->LatencyContract = NAME_None;
			Actor->GetPuppet()->bDriveInEditor = false;
			Actor->FinishSpawning(FTransform::Identity);
			if (!World->HasBegunPlay())
			{
				World->GetWorldSettings()->NotifyBeginPlay(); // starts the puppet, whose driver binds the rig component
			}
			Rig = Actor->GetRig();
			if (Rig)
			{
				Rig->Update(0.f);
			}
			return Rig && Rig->GetControlRig() && Actor->GetPuppet()->IsDriving();
		}
		void Destroy()
		{
			if (World)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
				World = nullptr;
			}
		}
	};

	/** A float property track on a binding, keyed linearly. */
	void KeyFloatProperty(UMovieScene* MovieScene, const FGuid& Binding, const FName Property, const TArray<FFrameNumber>& Ticks, const TArray<float>& Values)
	{
		UMovieSceneFloatTrack* Track = MovieScene->AddTrack<UMovieSceneFloatTrack>(Binding);
		Track->SetPropertyNameAndPath(Property, Property.ToString());
		UMovieSceneFloatSection* Section = Cast<UMovieSceneFloatSection>(Track->CreateNewSection());
		Section->SetRange(TRange<FFrameNumber>::All());
		Track->AddSection(*Section);
		FMovieSceneFloatChannel& Channel = Section->GetChannel();
		for (int32 I = 0; I < Ticks.Num(); ++I)
		{
			Channel.AddLinearKey(Ticks[I], Values[I]);
		}
	}
}

TArray<UPuppetTakeAsset*> UPuppetTakeBakeLibrary::ListTakes()
{
	TArray<UPuppetTakeAsset*> Out;
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	Registry.ScanPathsSynchronous({ UPuppetTakeRecorder::TakeFolder }, true);
	TArray<FAssetData> Assets;
	Registry.GetAssetsByClass(UPuppetTakeAsset::StaticClass()->GetClassPathName(), Assets);
	for (const FAssetData& Asset : Assets)
	{
		if (UPuppetTakeAsset* Take = Cast<UPuppetTakeAsset>(Asset.GetAsset()))
		{
			Out.Add(Take);
		}
	}
	Out.Sort([](const UPuppetTakeAsset& A, const UPuppetTakeAsset& B) { return A.RecordedAt > B.RecordedAt; });
	return Out;
}

ULevelSequence* UPuppetTakeBakeLibrary::FindBakedSequence(const UPuppetTakeAsset* Take)
{
	return Take ? LoadObject<ULevelSequence>(nullptr, *FString::Printf(TEXT("%s/%s_Seq.%s_Seq"), UPuppetTakeRecorder::TakeFolder, *Take->TakeName, *Take->TakeName), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
}

ULevelSequence* UPuppetTakeBakeLibrary::BakeTake(UPuppetTakeAsset* Take, FString& OutReport, bool bReduceKeys, float Tolerance, int32 SampleRate)
{
	OutReport.Reset();
	if (!Take)
	{
		OutReport = TEXT("no take");
		return nullptr;
	}
	// Replace an earlier bake of this take.
	if (ULevelSequence* Old = FindBakedSequence(Take))
	{
		ObjectTools::DeleteObjectsUnchecked({ Old });
	}
	const FString Name = Take->TakeName + TEXT("_Seq");
	UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/%s"), UPuppetTakeRecorder::TakeFolder, *Name));
	ULevelSequence* Sequence = NewObject<ULevelSequence>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
	Sequence->Initialize();
	if (!BakeInto(Take, Sequence, bReduceKeys, Tolerance, SampleRate, OutReport))
	{
		return nullptr;
	}
	FAssetRegistryModule::AssetCreated(Sequence);
	Package->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, Sequence, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	OutReport += FString::Printf(TEXT("\n%s %s/%s"), bSaved ? TEXT("saved") : TEXT("NOT saved:"), UPuppetTakeRecorder::TakeFolder, *Name);
	UE_LOG(LogVRPuppeteer, Log, TEXT("Bake of %s:\n%s"), *Take->TakeName, *OutReport);
	return Sequence;
}

bool UPuppetTakeBakeLibrary::BakeInto(UPuppetTakeAsset* Take, ULevelSequence* Sequence, bool bReduceKeys, float Tolerance, int32 SampleRate, FString& OutReport)
{
	using namespace PuppetBake;
	UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	UWorld* EditorWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!Take || !MovieScene || !EditorWorld || Take->Duration <= 0.0)
	{
		OutReport += TEXT("nothing to bake (empty take, or no editor world)");
		return false;
	}
	const FFrameRate Display(FMath::Clamp(SampleRate, 1, 240), 1);
	MovieScene->SetDisplayRate(Display);
	const FFrameRate Ticks = MovieScene->GetTickResolution();
	const int32 NumSamples = FMath::FloorToInt(Take->Duration * Display.AsDecimal()) + 1;
	MovieScene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), FFrameRate::TransformTime(FFrameTime(NumSamples - 1), Display, Ticks).CeilToFrame() + 1));
	TArray<FFrameNumber> DisplayFrames, TickFrames;
	for (int32 S = 0; S < NumSamples; ++S)
	{
		DisplayFrames.Add(FFrameNumber(S));
		TickFrames.Add(FFrameRate::TransformTime(FFrameTime(S), Display, Ticks).RoundToFrame());
	}
	auto TimeOf = [&](int32 S) { return double(S) / Display.AsDecimal(); };

	bool bAny = false;
	for (const FPuppetTakePuppetTrack& Track : Take->Puppets)
	{
		USkeletalMesh* Mesh = Track.Mesh.LoadSynchronous();
		UObject* RigAsset = Track.RigAsset.LoadSynchronous();
		UPuppetDefinition* Definition = Track.Definition.LoadSynchronous();
		if (!Mesh || !RigAsset || !Definition || Track.Frames.Num() == 0)
		{
			OutReport += FString::Printf(TEXT("%s: skipped (%s)\n"), *Track.ActorLabel, Track.Frames.Num() == 0 ? TEXT("no frames") : TEXT("mesh, rig or definition missing"));
			continue;
		}

		// 1. The spawnable: a playback actor with the puppet's mesh and squash deformer.
		APuppetPlaybackActor* Template = EditorWorld->SpawnActor<APuppetPlaybackActor>(APuppetPlaybackActor::StaticClass(), Track.Frames[0].ActorTransform);
		Template->GetMesh()->SetSkeletalMesh(Mesh);
		if (Definition->SquashDeformer)
		{
			Template->GetMesh()->SetMeshDeformer(Definition->SquashDeformer);
		}
		Template->SquashPivotBone = Definition->SquashPivotBone;
		Template->BakedFrom = FString::Printf(TEXT("%s / %s"), *Take->TakeName, *Track.ActorLabel);
		Template->SetActorLabel(Track.ActorLabel);
		// A classic spawnable (template + binding): works without an open Sequencer, in 5.8 and 5.9.
		FMovieSceneBindingProxy Binding;
		if (UObject* SpawnTemplate = Sequence->MakeSpawnableTemplateFromInstance(*Template, FName(*Track.ActorLabel)))
		{
			Binding = FMovieSceneBindingProxy(MovieScene->AddSpawnable(Track.ActorLabel, *SpawnTemplate), Sequence);
		}
		EditorWorld->DestroyActor(Template);
		if (Binding.BindingID.IsValid())
		{
			// A spawnable needs a Spawn track (spawned the whole time) to appear in playback; Sequencer's UI adds it itself.
			UMovieSceneSpawnTrack* SpawnTrack = MovieScene->AddTrack<UMovieSceneSpawnTrack>(Binding.BindingID);
			UMovieSceneSpawnSection* SpawnSection = Cast<UMovieSceneSpawnSection>(SpawnTrack->CreateNewSection());
			SpawnSection->GetChannel().SetDefault(true);
			SpawnSection->SetRange(TRange<FFrameNumber>::All());
			SpawnTrack->AddSection(*SpawnSection);
		}
		if (!Binding.BindingID.IsValid())
		{
			OutReport += FString::Printf(TEXT("%s: could not add a spawnable\n"), *Track.ActorLabel);
			continue;
		}

		// 2. The Control Rig track.
#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 9, 0)
		UMovieSceneTrack* RigTrack = UControlRigSequencerEditorLibrary::FindOrCreateControlRigTrackFromReference(EditorWorld, Sequence, FControlRigAssetStrongReference(RigAsset), Binding);
#else
		const UClass* RigClass = RigAsset->IsA<UClass>() ? Cast<UClass>(RigAsset) : (Cast<UBlueprint>(RigAsset) ? Cast<UBlueprint>(RigAsset)->GeneratedClass.Get() : nullptr);
		UMovieSceneTrack* RigTrack = UControlRigSequencerEditorLibrary::FindOrCreateControlRigTrack(EditorWorld, Sequence, RigClass, Binding);
#endif
		UControlRig* SeqRig = Cast<UMovieSceneControlRigParameterTrack>(RigTrack) ? Cast<UMovieSceneControlRigParameterTrack>(RigTrack)->GetControlRig() : nullptr;
		if (!SeqRig)
		{
			OutReport += FString::Printf(TEXT("%s: could not add a Control Rig track for %s\n"), *Track.ActorLabel, *RigAsset->GetName());
			continue;
		}

		// 3. Control values: the recorded frames through a hidden copy of the puppet.
		FEvalPuppet Eval;
		if (!Eval.Make(Mesh, RigAsset, Definition))
		{
			Eval.Destroy();
			OutReport += FString::Printf(TEXT("%s: the rig did not initialise\n"), *Track.ActorLabel);
			continue;
		}
		URigHierarchy* Hierarchy = Eval.Rig->GetControlRig()->GetHierarchy();
		TArray<FName> Controls;
		auto AddControl = [&](const FName& C) { if (!C.IsNone() && Eval.Rig->DoesElementExist(C, ERigElementType::Control)) { Controls.AddUnique(C); } };
		for (const FPuppetControlBinding& B : Definition->Controls)
		{
			AddControl(B.RigControl);
			AddControl(B.EnableBoolWhileDriven);
		}
		const bool bLegs = Definition->FloatLegControls.Num() > 0 && Track.LegBones.Num() > 0;
		if (bLegs)
		{
			for (const FPuppetFloatLegControl& L : Definition->FloatLegControls) { AddControl(L.Control); }
			for (const FName& S : Definition->FloatLegSwitches) { AddControl(S); }
		}
		TMap<FName, bool> SwitchRest;
		for (const FName& S : Definition->FloatLegSwitches)
		{
			if (Controls.Contains(S)) { SwitchRest.Add(S, Eval.Rig->GetControlBool(S)); }
		}
		// Each float-leg control's fixed offset from its bone, measured at rest with the legs in FK: Bone = K * Control.
		TMap<FName, FTransform> LegOffset;
		if (bLegs)
		{
			for (const TPair<FName, bool>& Switch : SwitchRest)
			{
				Eval.Rig->SetControlBool(Switch.Key, Definition->FloatLegSwitchValue);
			}
			Eval.Rig->Update(0.f);
			Eval.Rig->Update(0.f);
			for (const FPuppetFloatLegControl& L : Definition->FloatLegControls)
			{
				if (Controls.Contains(L.Control))
				{
					const FTransform BoneRest = Eval.Rig->GetBoneTransform(L.Bone, EControlRigComponentSpace::ComponentSpace);
					const FTransform ControlRest = Eval.Rig->GetControlTransform(L.Control, EControlRigComponentSpace::ComponentSpace);
					LegOffset.Add(L.Control, BoneRest.GetRelativeTransform(ControlRest));
				}
			}
			for (const TPair<FName, bool>& Switch : SwitchRest)
			{
				Eval.Rig->SetControlBool(Switch.Key, Switch.Value);
			}
			Eval.Rig->Update(0.f);
		}
		struct FChannelKeys
		{
			ERigControlType Type = ERigControlType::Float;
			TArray<float> Floats;
			TArray<bool> Bools;
			TArray<FEulerTransform> Eulers;
			TArray<FTransform> Transforms;
		};
		TMap<FName, FChannelKeys> Keys;
		for (const FName& C : Controls)
		{
#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 9, 0)
			Keys.Add(C).Type = Hierarchy->GetControlSettings(FRigElementKey(C, ERigElementType::Control)).ControlType;
#else
			const FRigControlElement* Element = Hierarchy->Find<FRigControlElement>(FRigElementKey(C, ERigElementType::Control));
			Keys.Add(C).Type = Element ? Element->Settings.ControlType : ERigControlType::Float;
#endif
		}
		TArray<float> Squash, AxisX, AxisY, AxisZ;
		TArray<FTransform> Root;
		int32 FloatSamples = 0;
		for (int32 S = 0; S < NumSamples; ++S)
		{
			const double T = TimeOf(S);
			Eval.Actor->GetPuppet()->ApplyRecordedFrame(Sample(Track, T));
			int32 I;
			float Alpha;
			Locate(Track.Frames, T, I, Alpha);
			const FPuppetTakePuppetFrame& A = Track.Frames[I];
			const FPuppetTakePuppetFrame& B = Track.Frames.IsValidIndex(I + 1) ? Track.Frames[I + 1] : A;
			// Floating legs: the recorded (simulated) pose onto the float-leg controls, parents first, and the switches flipped.
			const bool bFloating = bLegs && A.LegPose.Num() == Track.LegBones.Num();
			if (bLegs)
			{
				for (const TPair<FName, bool>& Switch : SwitchRest)
				{
					Eval.Rig->SetControlBool(Switch.Key, bFloating ? Definition->FloatLegSwitchValue : Switch.Value);
				}
			}
			if (bFloating)
			{
				++FloatSamples;
				Eval.Rig->Update(0.f); // the legs' FK spaces follow the body
				for (const FPuppetFloatLegControl& L : Definition->FloatLegControls)
				{
					const int32 BoneIndex = Track.LegBones.IndexOfByKey(L.Bone);
					const FTransform* K = LegOffset.Find(L.Control);
					if (BoneIndex != INDEX_NONE && K)
					{
						const FTransform Pose = B.LegPose.Num() == A.LegPose.Num() ? BlendTransform(A.LegPose[BoneIndex], B.LegPose[BoneIndex], Alpha) : A.LegPose[BoneIndex];
						Eval.Rig->SetControlTransform(L.Control, K->Inverse() * Pose, EControlRigComponentSpace::ComponentSpace);
					}
				}
			}
			for (TPair<FName, FChannelKeys>& Pair : Keys)
			{
				FChannelKeys& K = Pair.Value;
				switch (K.Type)
				{
				case ERigControlType::Float:
				case ERigControlType::ScaleFloat:
					K.Floats.Add(Eval.Rig->GetControlFloat(Pair.Key));
					break;
				case ERigControlType::Bool:
					K.Bools.Add(Eval.Rig->GetControlBool(Pair.Key));
					break;
				case ERigControlType::EulerTransform:
				{
					const FTransform L = Eval.Rig->GetControlTransform(Pair.Key, EControlRigComponentSpace::LocalSpace);
					K.Eulers.Add(FEulerTransform(L.GetLocation(), L.Rotator(), L.GetScale3D()));
					break;
				}
				default:
					K.Transforms.Add(Eval.Rig->GetControlTransform(Pair.Key, EControlRigComponentSpace::LocalSpace));
					break;
				}
			}
			Root.Add(BlendTransform(A.ActorTransform, B.ActorTransform, Alpha));
			Squash.Add(FMath::Lerp(A.Squash, B.Squash, Alpha));
			const FVector Axis = FMath::Lerp(A.SquashAxis, B.SquashAxis, Alpha).GetSafeNormal();
			AxisX.Add(Axis.X);
			AxisY.Add(Axis.Y);
			AxisZ.Add(Axis.Z);
		}
		Eval.Destroy();

		// 4. Key the Control Rig track: straight into the section's channels (the library's setters key through an open
		//    Sequencer, so they do nothing in a bake run without one). ControlChannelMap says where each control starts.
		UMovieSceneControlRigParameterSection* RigSection = RigTrack->GetAllSections().Num() ? Cast<UMovieSceneControlRigParameterSection>(RigTrack->GetAllSections()[0]) : nullptr;
		if (!RigSection)
		{
			OutReport += FString::Printf(TEXT("%s: the Control Rig track has no section\n"), *Track.ActorLabel);
			continue;
		}
		RigSection->Modify();
		TArrayView<FMovieSceneFloatChannel*> FloatChannels = RigSection->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>();
		TArrayView<FMovieSceneBoolChannel*> BoolChannels = RigSection->GetChannelProxy().GetChannels<FMovieSceneBoolChannel>();
		int32 Keyed = 0, Skipped = 0, KeyCount = 0;
		// Several float channels from Info->ChannelIndex on, one value row per sample; rotations unwound so they don't jump at +-180.
		auto KeyRows = [&](int32 First, int32 Count, TArray<TArray<float>>& Rows, const TArray<int32>& AngleChannels)
		{
			for (const int32 A : AngleChannels)
			{
				for (int32 S = 1; S < Rows.Num(); ++S)
				{
					Rows[S][A] = Rows[S - 1][A] + FRotator::NormalizeAxis(Rows[S][A] - Rows[S - 1][A]);
				}
			}
			TArray<FFrameNumber> Frames = TickFrames;
			if (bReduceKeys)
			{
				Reduce(Frames, Rows, Tolerance, [](const TArray<float>& A, const TArray<float>& B, float Alpha, const TArray<float>& V)
				{
					float Worst = 0.f;
					for (int32 I = 0; I < V.Num(); ++I) { Worst = FMath::Max(Worst, FMath::Abs(FMath::Lerp(A[I], B[I], Alpha) - V[I])); }
					return Worst;
				});
			}
			for (int32 C = 0; C < Count; ++C)
			{
				if (!FloatChannels.IsValidIndex(First + C))
				{
					return false;
				}
				FMovieSceneFloatChannel* Channel = FloatChannels[First + C];
				Channel->Reset();
				for (int32 S = 0; S < Frames.Num(); ++S)
				{
					Channel->AddLinearKey(Frames[S], Rows[S][C]);
				}
				Channel->SetDefault(Rows.Num() ? Rows[0][C] : 0.f);
			}
			KeyCount += Frames.Num() * Count;
			return true;
		};
		for (TPair<FName, FChannelKeys>& Pair : Keys)
		{
			FChannelKeys& K = Pair.Value;
			const FChannelMapInfo* Info = RigSection->ControlChannelMap.Find(Pair.Key);
			bool bOk = Info != nullptr;
			if (bOk)
			{
				TArray<TArray<float>> Rows;
				switch (K.Type)
				{
				case ERigControlType::Float:
				case ERigControlType::ScaleFloat:
					for (const float V : K.Floats) { Rows.Add({ V }); }
					bOk = KeyRows(Info->ChannelIndex, 1, Rows, {});
					break;
				case ERigControlType::Bool:
				{
					bOk = BoolChannels.IsValidIndex(Info->ChannelIndex);
					if (bOk)
					{
						FMovieSceneBoolChannel* Channel = BoolChannels[Info->ChannelIndex];
						Channel->Reset();
						for (int32 S = 0; S < K.Bools.Num(); ++S)
						{
							if (S == 0 || K.Bools[S] != K.Bools[S - 1]) // a key where the value changes
							{
								Channel->GetData().AddKey(TickFrames[S], K.Bools[S]);
								++KeyCount;
							}
						}
						Channel->SetDefault(K.Bools.Num() ? K.Bools[0] : false);
					}
					break;
				}
				case ERigControlType::EulerTransform:
					// Channels: location XYZ, rotation XYZ (roll, pitch, yaw), scale XYZ.
					for (const FEulerTransform& E : K.Eulers)
					{
						Rows.Add({ float(E.Location.X), float(E.Location.Y), float(E.Location.Z), float(E.Rotation.Roll), float(E.Rotation.Pitch), float(E.Rotation.Yaw),
							float(E.Scale.X), float(E.Scale.Y), float(E.Scale.Z) });
					}
					bOk = KeyRows(Info->ChannelIndex, 9, Rows, { 3, 4, 5 });
					break;
				case ERigControlType::Transform:
				case ERigControlType::TransformNoScale:
				{
					const bool bScale = K.Type == ERigControlType::Transform;
					for (const FTransform& T : K.Transforms)
					{
						const FRotator R = T.Rotator();
						TArray<float> Row = { float(T.GetLocation().X), float(T.GetLocation().Y), float(T.GetLocation().Z), float(R.Roll), float(R.Pitch), float(R.Yaw) };
						if (bScale) { Row.Append({ float(T.GetScale3D().X), float(T.GetScale3D().Y), float(T.GetScale3D().Z) }); }
						Rows.Add(Row);
					}
					bOk = KeyRows(Info->ChannelIndex, bScale ? 9 : 6, Rows, { 3, 4, 5 });
					break;
				}
				default:
					bOk = false;
					break;
				}
			}
			if (bOk)
			{
				++Keyed;
			}
			else
			{
				++Skipped;
				OutReport += FString::Printf(TEXT("%s: control %s skipped (%s)\n"), *Track.ActorLabel, *Pair.Key.ToString(), Info ? TEXT("type not keyed") : TEXT("no channel on the track"));
			}
		}
		// What actually landed on the Control Rig section's channels.
		int32 ChannelKeys = 0, Sections = 0, ChannelCount = 0;
		FString SectionRange;
		for (UMovieSceneSection* Section : RigTrack->GetAllSections())
		{
			++Sections;
			SectionRange = Section->GetRange().HasLowerBound() ? FString::Printf(TEXT("%d..%s"), Section->GetInclusiveStartFrame().Value, Section->GetRange().HasUpperBound() ? *FString::FromInt(Section->GetExclusiveEndFrame().Value) : TEXT("inf")) : FString(TEXT("all"));
			ChannelCount += Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>().Num();
			for (const FMovieSceneFloatChannel* Channel : Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>()) { ChannelKeys += Channel->GetNumKeys(); }
			for (const FMovieSceneBoolChannel* Channel : Section->GetChannelProxy().GetChannels<FMovieSceneBoolChannel>()) { ChannelKeys += Channel->GetNumKeys(); }
		}
		OutReport += FString::Printf(TEXT("%s: Control Rig track has %d section(s) (range %s), %d float channels, %d keys on its channels; its rig has %d controls\n"), *Track.ActorLabel, Sections, *SectionRange, ChannelCount, ChannelKeys, SeqRig->GetHierarchy() ? SeqRig->GetHierarchy()->Num(ERigElementType::Control) : -1);
		// 5. The actor root and the squash.
		UMovieScene3DTransformTrack* TransformTrack = MovieScene->AddTrack<UMovieScene3DTransformTrack>(Binding.BindingID);
		UMovieScene3DTransformSection* TransformSection = Cast<UMovieScene3DTransformSection>(TransformTrack->CreateNewSection());
		TransformSection->SetRange(TRange<FFrameNumber>::All());
		TransformTrack->AddSection(*TransformSection);
		TArrayView<FMovieSceneDoubleChannel*> Channels = TransformSection->GetChannelProxy().GetChannels<FMovieSceneDoubleChannel>();
		FRotator Previous = Root.Num() ? Root[0].Rotator() : FRotator::ZeroRotator;
		for (int32 S = 0; S < Root.Num() && Channels.Num() >= 9; ++S)
		{
			const FVector L = Root[S].GetLocation(), Sc = Root[S].GetScale3D();
			FRotator R = Root[S].Rotator();
			// Keep the angles continuous so the curves don't spin through +-180.
			R.Roll = Previous.Roll + FRotator::NormalizeAxis(R.Roll - Previous.Roll);
			R.Pitch = Previous.Pitch + FRotator::NormalizeAxis(R.Pitch - Previous.Pitch);
			R.Yaw = Previous.Yaw + FRotator::NormalizeAxis(R.Yaw - Previous.Yaw);
			Previous = R;
			const double Values[9] = { L.X, L.Y, L.Z, R.Roll, R.Pitch, R.Yaw, Sc.X, Sc.Y, Sc.Z };
			for (int32 C = 0; C < 9; ++C)
			{
				Channels[C]->AddLinearKey(TickFrames[S], Values[C]);
			}
		}
		KeyFloatProperty(MovieScene, Binding.BindingID, GET_MEMBER_NAME_CHECKED(APuppetPlaybackActor, Squash), TickFrames, Squash);
		KeyFloatProperty(MovieScene, Binding.BindingID, GET_MEMBER_NAME_CHECKED(APuppetPlaybackActor, SquashAxisX), TickFrames, AxisX);
		KeyFloatProperty(MovieScene, Binding.BindingID, GET_MEMBER_NAME_CHECKED(APuppetPlaybackActor, SquashAxisY), TickFrames, AxisY);
		KeyFloatProperty(MovieScene, Binding.BindingID, GET_MEMBER_NAME_CHECKED(APuppetPlaybackActor, SquashAxisZ), TickFrames, AxisZ);
		OutReport += FString::Printf(TEXT("%s: %d controls keyed (%d keys%s), %d skipped; %d samples at %d fps over %.1f s; floating legs keyed on %d samples%s; root and squash keyed\n"),
			*Track.ActorLabel, Keyed, KeyCount, bReduceKeys ? TEXT(", reduced") : TEXT(""), Skipped, NumSamples, int32(Display.AsDecimal()), Take->Duration, FloatSamples,
			bLegs ? TEXT("") : TEXT(" (no float-leg controls in the definition)"));
		bAny = true;
	}
	Sequence->MarkPackageDirty();
	return bAny;
}
