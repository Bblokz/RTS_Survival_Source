// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/ApplyBehaviourAbilityComponent.h"
#include "ShieldRailShells.h"
#include "ShieldRailShellBehaviours.generated.h"

/** @brief Shows that a gun has special shells for its next salvo. UShieldRailShellReceiver changes the weapon and removes this. */
UCLASS(Abstract)
class RTS_SURVIVAL_API UBehShieldRailLoaded : public UBehaviour
{
	GENERATED_BODY()

public:
	static TSubclassOf<UBehaviour> GetClassOfKind(EShieldRailShellKind Kind);

protected:
	void Setup(EBehaviourIcon Icon, const TCHAR* Title, const TCHAR* Text);
};

UCLASS()
class RTS_SURVIVAL_API UBehShieldRailLoadedAP : public UBehShieldRailLoaded
{
	GENERATED_BODY()

public:
	UBehShieldRailLoadedAP();
};

UCLASS()
class RTS_SURVIVAL_API UBehShieldRailLoadedHE : public UBehShieldRailLoaded
{
	GENERATED_BODY()

public:
	UBehShieldRailLoadedHE();
};

UCLASS()
class RTS_SURVIVAL_API UBehShieldRailLoadedRadixite : public UBehShieldRailLoaded
{
	GENERATED_BODY()

public:
	UBehShieldRailLoadedRadixite();
};

/** @brief Shows which kind a sunken magazine gives out, and chooses it when a button of the magazine adds this. */
UCLASS(Abstract)
class RTS_SURVIVAL_API UBehShieldRailKind : public UBehaviour
{
	GENERATED_BODY()

public:
	static TSubclassOf<UBehaviour> GetClassOfKind(EShieldRailShellKind Kind);
	virtual void OnAdded(AActor* BehaviourOwner) override;

protected:
	EShieldRailShellKind M_Kind = EShieldRailShellKind::ArmourPiercing;

	void Setup(EShieldRailShellKind Kind, EBehaviourIcon Icon, const TCHAR* Title);
};

UCLASS()
class RTS_SURVIVAL_API UBehShieldRailKindAP : public UBehShieldRailKind
{
	GENERATED_BODY()

public:
	UBehShieldRailKindAP();
};

UCLASS()
class RTS_SURVIVAL_API UBehShieldRailKindHE : public UBehShieldRailKind
{
	GENERATED_BODY()

public:
	UBehShieldRailKindHE();
};

UCLASS()
class RTS_SURVIVAL_API UBehShieldRailKindRadixite : public UBehShieldRailKind
{
	GENERATED_BODY()

public:
	UBehShieldRailKindRadixite();
};

/** @brief One of the three buttons of a sunken magazine. */
UCLASS()
class RTS_SURVIVAL_API UShieldRailKindAbility : public UApplyBehaviourAbilityComponent
{
	GENERATED_BODY()

public:
	/** Gives a magazine its buttons, once. */
	static void AddAll(AActor& Building);

private:
	void SetKind(EShieldRailShellKind Kind);
};
