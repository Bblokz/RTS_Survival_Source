// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisMap.h"
#include "RTS_Survival/Game/Coop/Paris/Growth/CoopParisGrowthLink.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "Subsystems/WorldSubsystem.h"

#include "CoopParisDirector.generated.h"

class ACoopParisMissionManager;
class ACoopParisStatus;
class ACPPController;
class FCoopParisHost;
class UCoopBerlinArrival;
class UCoopParisData;
class UCoopParisFilmCatalogue;
class UCoopParisFilms;
class UCoopParisGifts;
class UCoopParisHud;
struct FCoopParisSnapshot;
struct FRTSMatchStart;

/** @brief Paris as the Soviet AI knows it: the start positions, without the rules of a skirmish. */
UCLASS(Transient)
class UCoopParisMapDefinition : public USkirmishMapDefinition
{
	GENERATED_BODY()

public:
	virtual bool GetUsesSkirmishAI() const override { return false; }
};

/**
 * @brief Runs a match on Coop_Paris on both PCs. The host plays the match (FCoopParisHost); both show what the status
 * actor says. It sleeps in every other world.
 */
UCLASS()
class UCoopParisDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return bM_IsParisMatch; }
	virtual TStatId GetStatId() const override;

	/** @return Whether this world plays Paris with the settings of a lobby. */
	static bool GetIsParisMatch(const UWorld& World);

	/** @brief Goes back to the menu. A host that leaves before the end first tells the guest why the match stops. */
	void LeaveMatch();

	const ACoopParisStatus* GetStatus() const { return M_Status; }
	/** @return Null on the guest and before the match runs. */
	FCoopParisHost* GetHost() const { return M_Host.Get(); }
	const FCoopParisMap& GetMap() const { return M_Map; }
	UCoopParisFilms* GetFilms() const { return M_Films; }

private:
	bool GetIsValidStatus() const;
	void LoadParts();
	/** @return False while this PC has no controller of its own yet. */
	bool TryStartView(FRTSMatchStart& Match);
	void StartHud(const FRTSMatchStart& Match);
	void StartHost(FRTSMatchStart& Match);
	void MakeDefinition();
	/** Both PCs: the local camera may not look far past the edge of play. */
	void LimitCamera(ACPPController& Controller);
	/** A jump, for example a click on the minimap, can put the camera outside the limit, where it would refuse to move. */
	void KeepCameraInside() const;
	void Show(FRTSMatchStart& Match, int64 Now);
	void ShowCatacombs(const FCoopParisSnapshot& Snapshot) const;
	void LeaveNow() const;

	FCoopParisMap M_Map;
	FCoopParisGrowthLink M_GrowthLink;
	TSharedPtr<FCoopParisHost> M_Host;

	UPROPERTY()
	TObjectPtr<ACoopParisStatus> M_Status = nullptr;
	UPROPERTY()
	TObjectPtr<ACoopParisMissionManager> M_Manager = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopParisData> M_Data = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopBerlinArrival> M_ArrivalUnits = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopParisFilmCatalogue> M_FilmCatalogue = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopParisFilms> M_Films = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopParisGifts> M_Gifts = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopParisHud> M_Hud = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopParisMapDefinition> M_Definition = nullptr;

	FString M_MapError;
	FTimerHandle M_LeaveTimer;
	// Carries the limits; the camera reads them once.
	UPROPERTY()
	TObjectPtr<AActor> M_CameraBox = nullptr;
	TWeakObjectPtr<ACPPController> M_Viewer;
	bool bM_IsParisMatch = false;
	bool bM_HasView = false;
	bool bM_HasHud = false;
	bool bM_ShowsMetroOpen = false;
};
