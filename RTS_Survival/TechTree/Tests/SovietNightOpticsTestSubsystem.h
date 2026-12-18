// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SovietNightOpticsTestSubsystem.generated.h"

class ABuildingExpansion;
class ASquadController;
struct FSovietNightOpticsLoadout;

enum class ESovietNightOpticsPhase : uint8
{
	Starting,
	BeforeConstruction,
	AfterConstruction,
	AfterDestruction,
	AfterMissionCall,
	Finished
};

USTRUCT()
struct FSovietNightOpticsTestSquad
{
	GENERATED_BODY()

	FString Label;
	uint8 Player = 0;
	FName RequiredWeapon;
	FString DefaultMesh;
	bool bMissionTarget = false;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> Squad;
};

/**
 * @brief Run -SovietNightOpticsValidate on RTS_ToCopySmall to check owner and squad unlocks on live weapons.
 * Read RTS_SOVIET_NIGHT_OPTICS in the log after the game quits.
 */
UCLASS()
class USovietNightOpticsTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override
	{
		return true;
	}

private:
	ESovietNightOpticsPhase M_Phase = ESovietNightOpticsPhase::Starting;
	double M_PhaseStart = 0.0;
	double M_ReadySince = 0.0;
	int32 M_Passed = 0;
	int32 M_Failed = 0;

	UPROPERTY()
	TArray<FSovietNightOpticsTestSquad> M_Squads;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_ResearchCenter;

	bool GetIsValidResearchCenter() const;
	void Check(bool bSuccess, const FString& Description);
	void Finish();
	void EnterPhase(ESovietNightOpticsPhase Phase);
	void SpawnInitialSquads();
	void BuildResearchCenter();
	void DestroyResearchCenter();
	void EquipMissionSquad();
	bool AreSquadsReady() const;
	void CheckSquads();
	void CheckSquad(const FSovietNightOpticsTestSquad& Entry);

	/**
	 * @brief Keep each side out of range while exercising normal soldier loading under a specific owner.
	 * @param Label Identifies this spawn in every phase.
	 * @param Loadout Squad Blueprint and weapon required for coverage.
	 * @param Player Owner assigned before BeginPlay.
	 * @param Offset Ground trace offset from the test anchor.
	 * @param bMissionTarget Only this squad should respond to the mission call.
	 */
	void SpawnSquad(const FString& Label, const FSovietNightOpticsLoadout& Loadout, uint8 Player,
	                const FVector2D& Offset, bool bMissionTarget = false);
};
