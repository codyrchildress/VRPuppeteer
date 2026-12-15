// VRPuppeteer — the Live Link source that publishes puppets (rig driver A).
// One source for the whole process ("VRPuppeteer"); each puppet pushes one Animation-role subject, Puppet_<Name>.
// Contract floats travel as property values, contract transforms as bones under a "root" bone.

#pragma once

#include "CoreMinimal.h"
#include "ILiveLinkSource.h"
#include "LiveLinkTypes.h"

class ILiveLinkClient;

class FPuppetLiveLinkSource : public ILiveLinkSource
{
public:
	/** The shared source, created and added to the Live Link client on first use. Null if no client exists. */
	static TSharedPtr<FPuppetLiveLinkSource> Get();
	/** Remove the shared source from the client (module shutdown). */
	static void Shutdown();

	/** Push one puppet frame. Static data is re-sent whenever the property or bone name list changes. */
	void PushPuppet(FName SubjectName, const TArray<FName>& PropertyNames, const TArray<float>& PropertyValues,
		const TArray<FName>& TransformNames, const TArray<FTransform>& Transforms);

	/** Remove a puppet's subject (driver ended). */
	void RemovePuppet(FName SubjectName);

	int64 GetFramesPushed() const { return FramesPushed; }
	bool IsConnected() const { return Client != nullptr; }

	// ILiveLinkSource
	virtual void ReceiveClient(ILiveLinkClient* InClient, FGuid InSourceGuid) override;
	virtual void InitializeSettings(ULiveLinkSourceSettings* Settings) override;
	virtual bool IsSourceStillValid() const override { return Client != nullptr; }
	virtual bool RequestSourceShutdown() override;
	virtual FText GetSourceType() const override;
	virtual FText GetSourceMachineName() const override;
	virtual FText GetSourceStatus() const override;

private:
	ILiveLinkClient* Client = nullptr;
	FGuid SourceGuid;

	struct FSubjectLayout
	{
		TArray<FName> PropertyNames;
		TArray<FName> BoneNames;
	};
	TMap<FName, FSubjectLayout> Layouts;
	int64 FramesPushed = 0;
};
