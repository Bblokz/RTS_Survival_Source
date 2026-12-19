#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "../Journal/CoopMissionJournal.h"
#include "CoopMissionView.generated.h"

class USoundBase;

USTRUCT(BlueprintType)
struct FCoopCueDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText Subtitle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName Portrait;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<USoundBase> Audio;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName MapAnchor;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName Icon;
};

/** @brief Resolve local presentation assets from the frozen numeric catalogue on each viewer. */
UCLASS(BlueprintType)
class UCoopCueCatalogue : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TMap<int32, FCoopCueDefinition> Entries;

	bool Validate() const;
};

struct FCoopMissionPicture
{
	uint32 Revision = 0;
	uint32 Stamp = 0;
	TArray<FCoopRow> Persistent;
	TArray<FCoopRow> Live;
};

using FCoopCanShow = TFunctionRef<bool(uint64, uint32, uint32)>;

/** @brief Keep with the local HUD. Re-evaluate visibility against the current roster on each presentation refresh. */
UCLASS()
class UCoopMissionView : public UObject
{
	GENERATED_BODY()

public:
	void Bind(uint64 Generation);
	ECoopRead Receive(uint64 Generation, const TArray<uint8>& Body);
	ECoopRead Gap();
	/**
	 * @brief Apply a frozen cut without replaying prior edges.
	 * @param Generation New admitted connection.
	 * @param Parts Full section in W order.
	 * @param ExpectedDigest Canonical host row CRC.
	 * @return True after atomic replacement.
	 */
	bool Restore(uint64 Generation, const CoopMissionWire::FParts& Parts, uint32 ExpectedDigest);
	/**
	 * @brief Build the same ordered model without requiring viewport, UMG or an audio device.
	 * @param Now Estimated unpaused host simulation stamp.
	 * @param CanShow Resolve a current address, incarnation and S6 policy without revealing hidden actors.
	 * @param Out Replaces the previous visible model. Live contains new edges only.
	 * @return False when dependent presentation must stay fenced.
	 */
	bool Sample(uint32 Now, FCoopCanShow CanShow, FCoopMissionPicture& Out);
	const FCoopMissionReader& Reader() const;

private:
	uint64 M_Generation = 0;
	FCoopMissionReader M_Reader;
};
