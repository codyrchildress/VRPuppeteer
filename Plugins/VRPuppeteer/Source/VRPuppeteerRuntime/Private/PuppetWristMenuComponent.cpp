#include "PuppetWristMenuComponent.h"
#include "PuppetFaceCapture.h"

#include "PuppetInputComponent.h"
#include "PuppetProfile.h"
#include "PuppetProfileSubsystem.h"
#include "PuppeteerHandsComponent.h"
#include "PuppeteerPawn.h"
#include "VRPuppeteerLog.h"

#include "Components/TextRenderComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UPuppetWristMenuComponent::UPuppetWristMenuComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UPuppetWristMenuComponent::BeginPlay()
{
	Super::BeginPlay();
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
}

UPuppetInputComponent* UPuppetWristMenuComponent::ResolveInput() const
{
	UPuppetInputComponent* In = GetOwner() ? GetOwner()->FindComponentByClass<UPuppetInputComponent>() : nullptr;
	return In && In->IsRunning() ? In : UPuppetInputComponent::FindRunning(this);
}

FVector UPuppetWristMenuComponent::GetItemCenter(int32 Index) const
{
	if (!Texts.IsValidIndex(Index) || !Texts[Index])
	{
		return FVector::ZeroVector;
	}
	const UTextRenderComponent* Text = Texts[Index];
	const FBox Local = Text->CalcBounds(FTransform::Identity).GetBox();
	return Text->GetComponentTransform().TransformPosition(Local.IsValid ? Local.GetCenter() : FVector::ZeroVector);
}

TArray<FString> UPuppetWristMenuComponent::GetItemLabels() const
{
	TArray<FString> Out;
	for (const FItem& Item : Items)
	{
		Out.Add(Item.Label);
	}
	return Out;
}

void UPuppetWristMenuComponent::Rebuild(bool bMonitor)
{
	Items.Reset();
	const UPuppetProfileSubsystem* Sys = UPuppetProfileSubsystem::Get(this);
	if (!Sys)
	{
		return;
	}
	FItem& Header = Items.AddDefaulted_GetRef();
	Header.Action = EAction::Header;
	Header.Label = Sys->GetStack().Num() > 1 ? FString::Printf(TEXT("Profiles  [%s]"), *Sys->DescribeStack()) : FString(TEXT("Profiles"));
	const UPuppetProfile* Base = Sys->GetBaseProfile();
	for (UPuppetProfile* Profile : Sys->GetBaseProfiles())
	{
		FItem& Item = Items.AddDefaulted_GetRef();
		Item.Action = EAction::Profile;
		Item.Profile = Profile;
		Item.Label = FString::Printf(TEXT("%s%s"), Profile == Base ? TEXT("> ") : TEXT("   "), *Profile->GetDisplayNameOrAsset().ToString());
	}
	const APuppeteerPawn* Pawn = Cast<APuppeteerPawn>(GetOwner());
	if (bMonitor && Pawn)
	{
		FItem& Item = Items.AddDefaulted_GetRef();
		Item.Action = EAction::CameraMode;
		Item.Label = FString::Printf(TEXT("   Camera mode: %s"), Pawn->IsCameraMode() ? TEXT("ON") : TEXT("off"));
	}
	FItem& Record = Items.AddDefaulted_GetRef();
	Record.Action = EAction::Record;
	Record.Label = FString::Printf(TEXT("   Record: %s"), Sys->IsRecording() ? TEXT("ON") : TEXT("off"));
	FItem& ResetFace = Items.AddDefaulted_GetRef();
	ResetFace.Action = EAction::ResetFace;
	ResetFace.Label = TEXT("   Reset face");
	// Face capture: relax, look at the phone, pick this; that face becomes neutral.
	FItem& Calibrate = Items.AddDefaulted_GetRef();
	Calibrate.Action = EAction::CalibrateFace;
	Calibrate.Label = FString::Printf(TEXT("   Calibrate face (iPhone)%s"), UPuppetFaceCaptureLibrary::HasFaceNeutral() ? TEXT(": set") : TEXT(""));
	FItem& Recenter = Items.AddDefaulted_GetRef();
	Recenter.Action = EAction::Recenter;
	Recenter.Label = TEXT("   Recenter (both stick clicks)");

	// One text component per item.
	while (Texts.Num() < Items.Num())
	{
		UTextRenderComponent* Text = NewObject<UTextRenderComponent>(GetOwner(), NAME_None, RF_Transient);
		Text->SetupAttachment(this);
		Text->SetHorizontalAlignment(EHTA_Left);
		Text->SetVerticalAlignment(EVRTA_TextCenter);
		Text->SetCastShadow(false);
		Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Text->RegisterComponent();
		Texts.Add(Text);
	}
	for (int32 I = 0; I < Texts.Num(); ++I)
	{
		Texts[I]->SetText(FText::FromString(I < Items.Num() ? Items[I].Label : FString()));
		Texts[I]->SetVisibility(I < Items.Num());
	}
}

void UPuppetWristMenuComponent::SetItemsVisible(bool bShow)
{
	for (UTextRenderComponent* Text : Texts)
	{
		if (Text)
		{
			Text->SetVisibility(bShow);
		}
	}
}

void UPuppetWristMenuComponent::Pick(const FItem& Item)
{
	UPuppetProfileSubsystem* Sys = UPuppetProfileSubsystem::Get(this);
	switch (Item.Action)
	{
	case EAction::Profile:
		if (Sys && Item.Profile.IsValid())
		{
			Sys->SetBaseProfile(Item.Profile.Get(), TEXT("wrist menu"));
		}
		break;
	case EAction::CameraMode:
		if (APuppeteerPawn* Pawn = Cast<APuppeteerPawn>(GetOwner()))
		{
			Pawn->SetCameraMode(!Pawn->IsCameraMode());
		}
		break;
	case EAction::Record:
		if (Sys)
		{
			Sys->ToggleRecord();
		}
		break;
	case EAction::CalibrateFace:
		UPuppetFaceCaptureLibrary::CalibrateFaceNeutral();
		break;
	case EAction::ResetFace:
		if (Sys)
		{
			UE_LOG(LogVRPuppeteer, Log, TEXT("Face pose reset (wrist menu): %d puppet(s)"), Sys->ResetPoses(true));
		}
		break;
	case EAction::Recenter:
		if (UPuppetInputComponent* In = ResolveInput())
		{
			In->Recenter();
			UE_LOG(LogVRPuppeteer, Log, TEXT("Recentre (wrist menu)"));
		}
		break;
	default:
		break;
	}
}

void UPuppetWristMenuComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UPuppetProfileSubsystem* Sys = UPuppetProfileSubsystem::Get(this);
	UPuppetInputComponent* In = ResolveInput();
	if (Sys)
	{
		Sys->UpdateFrame();
	}
	const bool bWantOpen = Sys && In && Sys->IsMenuHeld();
	if (!bWantOpen)
	{
		if (bOpen)
		{
			SetItemsVisible(false);
			if (Sys)
			{
				Sys->SetMenuConsumedChannels({});
			}
		}
		bOpen = false;
		Hovered = LoggedHover = INDEX_NONE;
		return;
	}

	const FPuppetInputFrame& Frame = In->GetCurrentFrame();
	const bool bMonitor = In->GetActiveFrontEnd() == EPuppetFrontEnd::Monitor;
	if (!bOpen)
	{
		Sys->SetMenuConsumedChannels(ConsumedWhileOpen);
		bTriggerWasDown = Frame.Right.Trigger >= PickThreshold; // a trigger already held doesn't pick
	}
	Rebuild(bMonitor);
	if (!bOpen)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Wrist menu: %d items, picking with %s"), Items.Num(),
			In->IsUsingMonitorStage() ? TEXT("the right hand over an item (monitor)") : TEXT("the right laser"));
	}
	bOpen = true;

	// Lay the items out in a column above the left hand, facing the viewer. In monitor mode, scale it like the hands' moves.
	const FTransform StageToWorld = In->GetStageToWorld();
	bPickByHand = In->IsUsingMonitorStage();
	const float Scale = StageToWorld.GetScale3D().X * (bPickByHand ? In->MonitorStage.Scale : 1.f);
	const FTransform LeftHand = Frame.Left.Pose * StageToWorld;
	FTransform View;
	if (!In->GetViewTransform(View))
	{
		View = Frame.Head.bTracked ? Frame.Head.Pose * StageToWorld : StageToWorld; // no camera: the headset pose
	}
	const FVector Up = FVector::UpVector;
	const FVector Base = LeftHand.GetLocation() + Up * HeightAboveHand * Scale;
	FVector ToViewer = View.GetLocation() - Base;
	ToViewer.Z = 0.f;
	ToViewer = ToViewer.GetSafeNormal(KINDA_SMALL_NUMBER, FVector::ForwardVector);
	const FQuat Facing = FRotationMatrix::MakeFromXZ(ToViewer, Up).ToQuat();
	const FVector Right = Facing.GetRightVector();
	SetWorldLocationAndRotation(Base, Facing);

	const int32 N = Items.Num();
	auto ItemCenter = [&](int32 I) { return Base + Up * RowHeight * Scale * (N - 1 - I); };

	for (int32 I = 0; I < N && I < Texts.Num(); ++I)
	{
		UTextRenderComponent* Text = Texts[I];
		Text->SetWorldLocationAndRotation(ItemCenter(I), Facing);
		Text->SetWorldSize(TextSize * Scale * (Items[I].Action == EAction::Header ? 0.8f : 1.f));
	}

	// The pointer ray. VR: the right laser, from the hand along its forward axis (pitched like the profile's grab ray).
	// Monitor: from the camera through the right hand, so the item the hand covers on screen is the one picked.
	const FTransform RightHand = Frame.Right.Pose * StageToWorld;
	FVector Origin = RightHand.GetLocation();
	FVector Dir;
	if (bPickByHand)
	{
		Dir = (Origin - View.GetLocation()).GetSafeNormal();
		Origin = View.GetLocation();
	}
	else
	{
		const UPuppeteerHandsComponent* HandsComp = GetOwner() ? GetOwner()->FindComponentByClass<UPuppeteerHandsComponent>() : nullptr;
		const float Pitch = HandsComp && HandsComp->GetProfile() ? HandsComp->GetProfile()->RightGrab.RayPitchOffset : 0.f;
		Dir = RightHand.TransformVectorNoScale(FRotator(Pitch, 0.f, 0.f).Vector()).GetSafeNormal();
	}
	Hovered = INDEX_NONE;
	FVector HitPoint = Origin + Dir * 200.f * Scale;
	const float Denominator = FVector::DotProduct(Dir, ToViewer);
	if (Frame.Right.bTracked && FMath::Abs(Denominator) > 1e-3f)
	{
		const float T = FVector::DotProduct(Base - Origin, ToViewer) / Denominator;
		if (T > 0.f)
		{
			HitPoint = Origin + Dir * T;
			const float Margin = PickMargin * Scale;
			for (int32 I = 0; I < N && I < Texts.Num(); ++I)
			{
				if (Items[I].Action == EAction::Header || !Texts[I])
				{
					continue;
				}
				// Test against the text's own extent (its local Y), whichever way the glyphs run; rows split the height.
				const FVector Local = Texts[I]->GetComponentTransform().InverseTransformPosition(HitPoint);
				const FBox Box = Texts[I]->CalcBounds(FTransform::Identity).GetBox();
				const float MinY = Box.IsValid ? Box.Min.Y : -ItemHalfWidth * Scale;
				const float MaxY = Box.IsValid ? Box.Max.Y : ItemHalfWidth * Scale;
				if (Local.Y >= MinY - Margin && Local.Y <= MaxY + Margin && FMath::Abs(Local.Z) <= RowHeight * Scale * 0.5f)
				{
					Hovered = I;
				}
			}
		}
	}

	if (Hovered != LoggedHover)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Wrist menu hover: %s"), Items.IsValidIndex(Hovered) ? *Items[Hovered].Label.TrimStart() : TEXT("none"));
		LoggedHover = Hovered;
	}
	for (int32 I = 0; I < N && I < Texts.Num(); ++I)
	{
		Texts[I]->SetTextRenderColor(I == Hovered ? FColor(255, 220, 40) : (Items[I].Action == EAction::Header ? FColor(150, 200, 255) : FColor::White));
	}
	if (UWorld* World = GetWorld(); World && Frame.Right.bTracked && !bPickByHand)
	{
		DrawDebugLine(World, Origin, HitPoint, Hovered != INDEX_NONE ? FColor(255, 220, 40) : FColor(160, 160, 160), false, -1.f, 0, 0.3f * Scale);
	}

	// Pick on the trigger's rising edge.
	const bool bTrigger = Frame.Right.Trigger >= PickThreshold;
	if (bTrigger && !bTriggerWasDown && Items.IsValidIndex(Hovered))
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Wrist menu pick: %s"), *Items[Hovered].Label.TrimStart());
		Pick(Items[Hovered]);
	}
	bTriggerWasDown = bTrigger;
}
