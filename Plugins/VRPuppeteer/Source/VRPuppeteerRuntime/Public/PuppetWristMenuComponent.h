// VRPuppeteer — the wrist menu. While the system menu binding is held (long-press left stick
// click), a column of 3D text items floats above the left hand, facing the viewer: the base profiles, then Camera mode
// (monitor only), Record, Reset face and Recenter. Pull the right trigger to pick the highlighted item. In VR, point the right-hand
// laser at it. In monitor mode, move the right hand over it as seen on screen (the laser can't reach a menu at hand depth
// pointing away from the camera); the menu is also scaled up by the stage scale there. Picks go through
// UPuppetProfileSubsystem.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "PuppetWristMenuComponent.generated.h"

class UPuppetProfile;
class UTextRenderComponent;
class UPuppetInputComponent;
struct FPuppetInputFrame;

UCLASS(ClassGroup = (Puppet), meta = (BlueprintSpawnableComponent))
class VRPUPPETEERRUNTIME_API UPuppetWristMenuComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UPuppetWristMenuComponent();

	/** Height of the menu's lowest item above the left hand, cm (stage scale applies in monitor mode). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Wrist Menu")
	float HeightAboveHand = 8.f;

	/** Distance between items, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Wrist Menu")
	float RowHeight = 3.2f;

	/** Text height, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Wrist Menu")
	float TextSize = 2.2f;

	/** Half the width of an item's pick area, cm, used only when the text's own bounds aren't available. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Wrist Menu")
	float ItemHalfWidth = 12.f;

	/** Extra pick margin around each item's text, cm (stage scale applies in monitor mode). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Wrist Menu", meta = (ClampMin = 0))
	float PickMargin = 1.5f;

	/** The right trigger picks at or above this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Wrist Menu", meta = (ClampMin = 0, ClampMax = 1))
	float PickThreshold = 0.6f;

	/** Channels the menu takes from the profiles while open (so picking doesn't also open a jaw). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Wrist Menu")
	TArray<FString> ConsumedWhileOpen = { TEXT("R.Trigger"), TEXT("R.Trigger.Click") };

	UFUNCTION(BlueprintPure, Category = "Puppet|Wrist Menu")
	bool IsOpen() const { return bOpen; }

	/** The item under the right laser (VR) or the right hand (monitor), or INDEX_NONE. */
	int32 GetHoveredItem() const { return Hovered; }

	/** World centre of an item's text, from its bounds (for tests). */
	FVector GetItemCenter(int32 Index) const;

	/** True when the menu picks with the right hand's on-screen position rather than its laser (monitor mode). */
	bool IsPickingByHand() const { return bPickByHand; }

	/** Item labels, top to bottom (for tests and the readout). */
	TArray<FString> GetItemLabels() const;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	enum class EAction : uint8 { Header, Profile, CameraMode, Record, ResetFace, CalibrateFace, Recenter };
	struct FItem
	{
		EAction Action = EAction::Header;
		TWeakObjectPtr<UPuppetProfile> Profile;
		FString Label;
	};

	void Rebuild(bool bMonitor);
	void Pick(const FItem& Item);
	void SetItemsVisible(bool bShow);
	UPuppetInputComponent* ResolveInput() const;

	TArray<FItem> Items;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextRenderComponent>> Texts;
	bool bOpen = false;
	bool bTriggerWasDown = false;
	bool bPickByHand = false;
	int32 Hovered = INDEX_NONE;
	int32 LoggedHover = INDEX_NONE;
};
