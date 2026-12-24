#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSNetSquadFittings.generated.h"

/**
 * @brief Keep the squad's slot look independent of which puppets are currently drawn. During live play a
 * roster message can arrive before the first movement sample that creates the corresponding soldier.
 */
UCLASS()
class URTSNetSquadFittings : public UActorComponent
{
	GENERATED_BODY()

public:
	URTSNetSquadFittings();
	void Show(TConstArrayView<uint8> Bytes);
	int32 Read(TArrayView<uint8> Out) const;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	void DressAvailableWeapons();

	// The snapshot checks the last applied slot list even if a soldier has since entered cargo.
	TArray<uint8> M_Received;
};
