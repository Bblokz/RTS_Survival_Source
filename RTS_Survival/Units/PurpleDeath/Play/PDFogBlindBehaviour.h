// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "PDFogBlindBehaviour.generated.h"

/** @brief Put on hostile units in a Spore Fog: they see much less far until they are out of it. Fogs do not add up. */
UCLASS()
class RTS_SURVIVAL_API UPDFogBlindBehaviour : public UBehaviour
{
	GENERATED_BODY()

public:
	UPDFogBlindBehaviour();

	/** @brief Starts it or keeps it going. @param Unit A vehicle, a soldier (blinds his squad) or a building. */
	static void ApplyTo(AActor& Unit);

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;

private:
	static void SetVision(const AActor* Unit, float Share);
};
