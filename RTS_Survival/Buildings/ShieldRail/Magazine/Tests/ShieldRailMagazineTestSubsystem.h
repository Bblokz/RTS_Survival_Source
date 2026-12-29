// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShieldRailMagazineTestSubsystem.generated.h"

class ABuildingExpansion;
class ACPPController;
class ACameraActor;
class ANomadicVehicle;
class AShieldRailBase;
class UShieldRailAmmoComponent;
class UShieldRailMagazineComponent;
class UShieldRailShellCartComponent;
class UShieldRailShellReceiver;
class UWeaponState;
enum class EBuildingExpansionType : uint8;
struct FShieldRailShellCart;

/**
 * @brief -ShieldRailMagazineValidate: buys a sunken magazine, a gun car and a shell cart through the menu of the HQ, and watches
 * whole rounds of the cart: the magazine is shut before and after, the gun fires a stronger salvo and is as before after it. Then
 * it breaks a load off in the middle, and blows the magazine up with a cart in it.
 * -ShieldRailMagazineShots=<folder> takes pictures on the way (needs a graphics card).
 * Log: RTS_SHIELD_RAIL_MAGAZINE RESULT PASS or FAIL.
 */
UCLASS()
class UShieldRailMagazineTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	enum class EStep : uint8
	{
		Start,
		UnfoldHQ,
		BuyBarracks,
		BuyFactory,
		BuyMagazine,
		BuyGunCar,
		BuyCart,
		FirstLoad,
		Delivery,
		Salvo,
		SecondLoad,
		BrokenOff,
		Resumed,
		BuyCannon,
		CannonDelivery,
		LastLoad,
		BlownUp,
		Done
	};

	EStep M_Step = EStep::Start;
	double M_StepStart = -1.0;
	double M_FirstTick = 0.0;
	int32 M_FaultCount = 0;
	int32 M_ShotCount = 0;
	bool bM_HasBought = false;
	bool bM_HasOpened = false;
	bool bM_HasClosedAgain = false;
	bool bM_IsCannonLoaded = false;
	int32 M_CannonDeliveries = 0;
	double M_NextDescription = 0.0;
	float M_UsualDamage = 0.f;
	uint8 M_UsualShell = 0;
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	TWeakObjectPtr<UShieldRailMagazineComponent> M_Magazine;
	TWeakObjectPtr<UShieldRailShellReceiver> M_Gun;
	TWeakObjectPtr<ABuildingExpansion> M_Cannon;

	// Pictures that were asked for and are not taken yet: what, and from where.
	TArray<TPair<FString, int32>> M_Pictures;
	TSet<FString> M_PicturesDone;
	double M_PictureStagedAt = 0.0;
	bool bM_IsPictureTaken = false;
	double M_ViewSetAt = 0.0;
	int32 M_BuyTry = 0;
	// Where the magazine stands or stood, for the pictures.
	FTransform M_MagazinePlace;
	// Track that others had cut before the magazine blew up.
	TArray<FShieldRailCut> M_CutsBeforeBlast;
	TWeakObjectPtr<ACameraActor> M_Camera;

	double GetStepSeconds() const;
	void EnterStep(EStep Step);
	void Check(bool bIsRight, const FString& What);
	void DoStep();
	void StartGame() const;
	/** Only a match from the lobby with the Director of Shield (Rails) has the entries of the rail base in its menu. */
	void LaunchLobbySetup();
	bool GetIsInMatch();
	void FindHeadquarters();
	void KeepAlive() const;
	void WaitForHeadquarters();
	/** Buys a building once, waits until it stands and goes on. */
	void BuyAndWait(EBuildingExpansionType Type, EStep Next);
	bool TryBuyPlate(EBuildingExpansionType Type);
	void ClickMenu(EBuildingExpansionType Type) const;
	void FillStorage() const;
	/** The materials of the building that the blueprint was copied from may not stay on it. */
	void CheckMaterials(const AActor& Building);
	void WatchMagazineStand();
	void BuyGunCar();
	void BuyCart();
	void WatchFirstLoad();
	void WatchDelivery();
	/** Once the loaded cart has left: shut again, with everything under the hatches. */
	void WatchClosedAgain();
	void WatchSalvo();
	void WatchSecondLoad();
	void WatchBrokenOff();
	void WatchResumed();
	/** A cart brings the next load of a special cannon, and its own car stays away meanwhile. */
	void WatchCannonDelivery();
	/** Writes where the own car of the cannon is and what keeps it, every few seconds. */
	void DescribeCannon(const UShieldRailAmmoComponent& Ammo);
	void WatchLastLoad();
	void WatchBlownUp();
	void CheckPose();
	void Finish();

	ACPPController* GetPlayer() const;
	AShieldRailBase* GetBase() const;
	UShieldRailShellCartComponent* GetCarts() const;
	const FShieldRailShellCart* GetCart() const;
	ABuildingExpansion* FindBuilding(EBuildingExpansionType Type) const;
	UWeaponState* GetWeapon() const;
	bool GetIsPutAway() const;

	/** Asks for pictures of this moment, once per name. */
	void Shoot(const FString& Name, const TArray<int32>& Views);
	/** @return Whether time stands still for a picture. */
	bool HoldForPicture();
	void StageView(int32 View);
	/** No fog of war and white light from above: the evening light of a map turns brown into red. */
	void MakePicturesClear() const;
#endif
};
