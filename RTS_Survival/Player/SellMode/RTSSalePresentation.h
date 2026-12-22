// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTSSalePresentation.generated.h"

class USoundBase;
struct FRTSNetCue;

namespace RTSSalePresentation
{
	enum class EStage : uint8
	{
		Sink,
		Dust
	};

	// End carries the line order in grid-aligned units. Reliable cues can arrive in separate batches.
	constexpr int32 GridUnit = 4;
	constexpr int32 MaxLines = int32(ERTSResourceType::Blueprint_Construction) + 1;

	struct FRefund
	{
		TArray<TPair<ERTSResourceType, int32>> Lines;
		int32 Received = 0;

		bool Add(const FRTSNetCue& Cue);
	};
}

/** @brief Holds the guest's sale visuals across independent delivery of removals and sale cues. */
UCLASS()
class URTSSalePresentation : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	void PlaySink(AActor* Target, const FRTSNetCue& Cue);
	void PlayRefund(const FRTSNetCue& Cue);
	/** @brief Client: pictures a building copy that is about to lose its attachments, a sale can still be told. */
	static void BeforeRemoval(AActor& Copy);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void OnRemoved(AActor* Actor);
	void PlaySaleSound(USoundBase* Sound, const FVector& Location) const;

	struct FSnapshot
	{
		TWeakObjectPtr<AActor> Copy;
		FBox LocalBox = FBox(ForceInit);
		int32 ClassKey = 0;
		TWeakObjectPtr<USoundBase> Sound;
	};

	FDelegateHandle M_Removed;
	TArray<FSnapshot> M_Snapshots;
	// Pictured before its attachments went. Its own removal follows at once.
	TWeakObjectPtr<AActor> M_Pictured;
	TMap<int32, RTSSalePresentation::FRefund> M_Refunds;
};
