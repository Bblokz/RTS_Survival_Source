// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "ShieldRailShellRules.h"
#include "ShieldRailShellReceiver.generated.h"

class AShieldRailCar;
class UShieldRailTrafficComponent;

/**
 * @brief What a shell cart talks to: a gun that can take special shells for its next salvo. A new sort of defence takes part by
 * having weapons; if it is supplied in its own way, it brings a subclass of this component, which FindOrAdd then finds.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailShellReceiver : public UActorComponent
{
	GENERATED_BODY()

public:
	/** @return The receiver of a building or of the turret on a car; null for one without weapons. */
	static UShieldRailShellReceiver* FindOrAdd(AActor& Gun);

	/** @return Whether it has a weapon for the kind and fires no special shells now. */
	virtual bool GetWantsShells(EShieldRailShellKind Kind) const;
	/** @return Whether it wants them as soon as its own car has brought the load that is on its way. */
	virtual bool GetWantsShellsSoon(EShieldRailShellKind Kind) const { return false; }
	/**
	 * @brief Finds where the cart stands to unload.
	 * @param ReachCentimetres How far that may be from the gun.
	 * @return Unset when no such place is free.
	 */
	virtual TOptional<FVector> FindUnloadPlace(const UShieldRailTrafficComponent& Traffic, double ReachCentimetres) const;
	/** @return Whether it is a heavy gun with a dead end of its own. */
	virtual bool GetIsHeavy() const { return false; }
	/** A cart is on its way, or not any more. */
	virtual void SetIsCartComing(bool bIsComing) {}
	/** The shells are at the gun: its next salvo uses them. */
	virtual void Receive(EShieldRailShellKind Kind);

	bool GetIsLoaded() const { return not M_Loaded.IsEmpty(); }
	/** @return How many special shots its first weapon still has. */
	int32 GetShotsLeft() const { return M_Loaded.IsEmpty() ? 0 : FMath::Max(0, M_Loaded[0].Salvo.ShotsLeft); }

protected:
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	TArray<UWeaponState*> GetWeapons() const;

private:
	/** @brief A weapon with special shells, and what to put back afterwards. */
	struct FLoaded
	{
		TWeakObjectPtr<UWeaponState> Weapon;
		FShieldRailSalvo Salvo;
		FBehaviourWeaponAttributes Extra;
		FRTSGroundFireSettings UsualGroundFire;
		EWeaponShellType UsualShell = EWeaponShellType::Shell_None;
		EWeaponShellType Shell = EWeaponShellType::Shell_None;
		FDelegateHandle Watch;
		bool bIsDone = false;
	};

	TArray<FLoaded> M_Loaded;
	FTimerHandle M_LookTimer;
	EShieldRailShellKind M_LoadedKind = EShieldRailShellKind::ArmourPiercing;

	void LoadWeapon(UWeaponState& Weapon, EShieldRailShellKind Kind, EWeaponShellType Shell);
	void OnRounds(int32 Rounds, TWeakObjectPtr<UWeaponState> Weapon);
	static void PutBack(const FLoaded& Loaded);
	/** Changes the shells of a weapon; one whose usual shells are no plain armour-piercing ones keeps its effects. */
	static void ChangeShell(UWeaponState& Weapon, EWeaponShellType Shell, EWeaponShellType UsualShell);
	/** Puts weapons back that are done; the last one takes the sign off the gun. */
	void CleanUp();
	void ShowSign(bool bIsLoaded) const;
};
