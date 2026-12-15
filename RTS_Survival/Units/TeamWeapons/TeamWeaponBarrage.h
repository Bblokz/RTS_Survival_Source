// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "TeamWeaponBarrage.generated.h"

enum class ESquadSubtype : uint8;

/** Targeted command for crewed artillery. Only the mounted unit receives the temporary effect. */
UCLASS()
class UTeamWeaponBarrage : public UAimAbilityComponent
{
	GENERATED_BODY()

public:
	UTeamWeaponBarrage();
	static TOptional<EAimAbilityType> GetBarrageType(ESquadSubtype Subtype);
	void InitBarrage(EAimAbilityType Type);
	void PrepareBarrage();
	void StartDeployedBarrage(const FVector& TargetLocation);

protected:
	virtual bool CollectWeaponStates(TArray<UWeaponState*>& OutWeaponStates, float& OutMaxRange) const override;
	virtual void SetWeaponsDisabled() override;
	virtual void SetWeaponsAutoEngage(bool bUseLastTarget) override;
	virtual void FireWeaponsAtLocation(const FVector& TargetLocation) override;

private:
	class ATeamWeapon* GetMountedUnit() const;
};
