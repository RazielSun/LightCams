// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Camera/CameraComponent.h"
#include "LightCamsRuntime.h"
#include "LightCamsWorldSweeper.h"
#include "LightCamsComponent.generated.h"

USTRUCT()
struct LIGHTCAMS_API FLightCamsSnapshotEntry
{
	GENERATED_BODY()

	FName Name;
	float Weight = 0.0f;
};

USTRUCT()
struct LIGHTCAMS_API FLightCamsSnapshot
{
	GENERATED_BODY()

	TArray<FLightCamsSnapshotEntry> Live;
	TArray<TPair<FGameplayTag, float>> Params;
	FLightCamsMemoryProbe Memory;
	FLightCamsRuntimeCounters Counters;
};

UCLASS(ClassGroup=Camera, meta=(BlueprintSpawnableComponent))
class LIGHTCAMS_API ULightCamsComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	ULightCamsComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	void SetRig(ULightCamsRigAsset* InRig);
	void RequestMode(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority);
	void ClearRequest(UObject* Requester);
	void ClearAllRequests();
	void SetParam(FGameplayTag Name, float Value);
	void AddViewKick(const FRotator& Kick);
	void AddFovPunch(float Degrees);
	/** Advances the effective pitch limits once per engine frame; the player camera manager calls this. */
	bool AdvancePitchLimits(float DeltaTime, uint64 FrameCounter);
	FLightCamsPitchLimits GetEffectivePitchLimits() const;
	FLightCamsPitchLimits GetDesiredPitchLimits() const;
	/** Engine frame counter of the last successful view evaluation; zero before the first. */
	uint64 GetLastEvaluationFrame() const { return LastEvaluationFrame; }
	bool HasBasePose() const;
	bool TryGetBasePose(FLightCamsPose& OutPose) const;
	ULightCamsModeAsset* GetTopMode() const;
	void GetSnapshot(FLightCamsSnapshot& Out) const;
	/** Logs this component's bounded snapshot; used by the world-scoped diagnostic command. */
	void DumpToLog() const;
	void GetMemoryProbe(FLightCamsMemoryProbe& Out) const;
	const ULightCamsRigAsset* GetRig() const;
	/** The rig assigned by authoring or SetRig, before the invalid-rig fallback; null when none was assigned. */
	ULightCamsRigAsset* GetConfiguredRig() const { return ConfiguredRig; }
	/** The mode the live requests resolve to, ignoring the rig default; null when no request is valid. */
	ULightCamsModeAsset* GetRequestedModeDiagnostic();
	uint64 GetCollisionQueryCount() const { return WorldSweeper.GetQueryCount(); }
	void ResetCollisionQueryCount() { WorldSweeper.ResetCounters(); }

	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

protected:
	virtual void OnRegister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;

	UPROPERTY(EditDefaultsOnly, Category="LightCams")
	TObjectPtr<ULightCamsRigAsset> ConfiguredRig = nullptr;

private:
	FLightCamsRuntime Runtime;
	FLightCamsParams Params;
	FLightCamsWorldSweeper WorldSweeper;
	UPROPERTY(Transient) TObjectPtr<ULightCamsModeAsset> FallbackMode = nullptr;
	UPROPERTY(Transient) TObjectPtr<ULightCamsRigAsset> FallbackRig = nullptr;
	uint64 LastEvaluationFrame = 0;
	bool bEnded = false;
	bool bWarnedInvalidRig = false;

	bool IsMutationThread() const;
	void BuildFallback();
};
