// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ShieldRailNetPart.generated.h"

class AShieldRailBase;

/** @brief Carries one platform or stretch of a rail base to the guest of a co-op match, as a runtime actor. Shows nothing. */
UCLASS()
class RTS_SURVIVAL_API AShieldRailNetPart : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailNetPart();

	const TArray<uint8>& GetBytes() const { return M_Bytes; }
	int32 GetOwningPlayer() const { return M_Player; }
	/** On the host. */
	void SetBytes(int32 Player, const TArray<uint8>& Bytes);
	/** On the guest. */
	void NetCopy_SetBytes(int32 Player, const TArray<uint8>& Bytes);

protected:
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	int32 M_Player = INDEX_NONE;
	TArray<uint8> M_Bytes;
};

/** @brief Sends the rail base it belongs to on the host, and puts it together on a guest. Idle outside a co-op match. */
UCLASS()
class RTS_SURVIVAL_API UShieldRailNetComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Call after a part of this base came, changed or went on a guest. */
	void NetCopy_NotePart();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	// By part key.
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<AShieldRailNetPart>> M_Parts;

	FTimerHandle M_ShowTimer;

	void SendParts(AShieldRailBase& Base);
	void ShowParts();
};
