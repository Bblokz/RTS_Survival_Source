#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSFlarePlayCheck.generated.h"

class UGlobalAbilitiesManager;
class UGlobalAbility;
class UNiagaraComponent;
class UNiagaraSystem;

/**
 * @brief Two-player check of the marker smoke of global abilities, started with -NetSmokeFlareCheck.
 * The host casts both players' kits. Each side logs the smoke it really has in its own world; compare_flares.py
 * then compares the two logs. Give the players different commanders, or the guest has every ability loaded anyway.
 */
UCLASS()
class URTSFlarePlayCheck : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

#if RTS_WITH_MAP_TESTS
private:
	struct FSeen
	{
		TWeakObjectPtr<UNiagaraComponent> Smoke;
		FVector Location;
		float At = 0;
		bool bHeldLogged = false;
	};

	TArray<FSeen> M_Seen;
	TSet<TWeakObjectPtr<UNiagaraSystem>> M_MarkerSystems;
	float M_Elapsed = 0;
	int32 M_NextCast = 0;
	float M_NextOrder = 0;
	bool bM_Ordered = false;

	void FindMarkerSystems();
	void Scan(const TCHAR* Side);
	void LogHeld(const TCHAR* Side);
	void CastNext();
	void CastAbility(UGlobalAbility& Ability, int32 Seat);
	// @return Whether the order went out. A film blocks input, so the caller tries again later.
	bool TryOrderOwnAbility();
	bool GetTarget(int32 Index, FVector& OutTarget) const;
#endif
};
