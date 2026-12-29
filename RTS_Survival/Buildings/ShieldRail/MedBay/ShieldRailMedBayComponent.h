// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBay.h"
#include "ShieldRailMedCycle.h"
#include "ShieldRailMedPatient.h"
#include "ShieldRailMedRig.h"
#include "ShieldRailMedBayComponent.generated.h"

class ABuildingExpansion;
class ASquadController;

/**
 * @brief The med bay "Folding hood" of the HQ of a Shield rail base. A hurt squad walks in, a canvas hood folds down over it, every
 * soldier who is alive is healed, the hood opens and the squad walks out. One squad at a time; the others wait beside the bay.
 * Squads with a team weapon and squads too large for the places are healed beside the bay, with the hood open.
 *
 * Nobody is ever locked in: the soldiers stand free on ordinary places, so any other order simply walks them out, and the hood
 * springs open when that happens. Belongs on the Blueprint of the bay; on the clients of a networked match the hood stays open.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UShieldRailMedBayComponent : public UActorComponent, public IShieldRailHQBay
{
	GENERATED_BODY()

public:
	UShieldRailMedBayComponent();

	// IShieldRailHQBay
	virtual bool GetCanServe(const AActor& Unit) const override;
	virtual bool OrderInto(AActor& Unit) override;
	virtual void Release(AActor& Unit) override;
	virtual FText GetRefusal(const AActor& Unit) const override;
	virtual bool GetIsWorking() const override;

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	const FShieldRailMedCycle& GetCycle() const { return M_Cycle; }
	const FShieldRailMedRig& GetRig() const { return M_Rig; }
	/** @return The squad whose turn it is; null without one. */
	ASquadController* GetPatient() const { return M_Patient.GetSquad(); }
	int32 GetWaitingCount() const { return M_Waiting.Num(); }
	/** @return A place in the world in the axes of the bay. */
	FVector ToBay(const FVector& World) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	FShieldRailMedCycle M_Cycle;
	FShieldRailMedRig M_Rig;
	FShieldRailMedPatient M_Patient;
	// In the order in which they came.
	TArray<FShieldRailMedPatient> M_Waiting;
	// Squads that got another order do not come back by themselves before they have been away.
	TSet<TWeakObjectPtr<ASquadController>> M_LeftAlone;

	double M_NextLook = 0.0;
	// When nobody else stood where the hood comes down.
	double M_LastFree = 0.0;
	double M_NextSearch = 0.0;
	double M_HealSeconds = 0.0;
	double M_ShownAngle = -1.0;
	bool bM_IsPatientBeside = false;
	bool bM_IsHoodFree = true;
	// Whether the hood can come down over the patients without touching one of them.
	bool bM_ArePatientsClear = false;
	bool bM_ShowsWork = false;
	bool bM_WasClosing = false;

	ABuildingExpansion* GetBuilding() const;
	bool GetIsReady() const;
	bool GetIsOwn(const ASquadController& Squad) const;
	double GetNow() const;
	/** @return A place in the axes of the bay, on the ground of the world. */
	FVector ToGround(const FVector& InBay) const;
	TArray<FVector> ToGround(const TArray<FVector>& InBay) const;

	/** Swaps the mesh of the finished building for the one with its moving parts. */
	void Raise();
	void Show();

	bool SendIn(ASquadController& Squad);
	/** Beside the bay, until it is free. */
	bool SendToWait(ASquadController& Squad);
	void SendOut();
	/** The squad of the bay has another order or is dead: the bay opens and has nothing more to do with it. */
	void LetGo();
	void LetEverybodyGo();
	/** The other squads: forgets those that got another order, and calls the next one when the bay is free. */
	void LookAfterWaiting();
	void SearchHurtSquads();
	bool GetMayComeByItself(ASquadController& Squad) const;

	FShieldRailMedSigns ReadSigns() const;
	/** @return Whether nobody but the squad of the bay stands where the hood comes down. */
	bool GetIsHoodFree() const;
	bool GetArePatientsClear() const;
	void HealPatient(double Seconds);

	void OnBuildingDies();
};
