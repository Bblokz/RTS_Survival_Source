// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertCapturePost.generated.h"

class AVelbertCapturePost;
class UPointLightComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVelbertPostCaptured, AVelbertCapturePost*, Post, int32, Player);

/** @brief The states of VEL_ControlBunker and VEL_ObservationPost in the build contract. */
UENUM(BlueprintType)
enum class EVelbertPostState : uint8
{
	Shield = 0,
	Ours = 1
};

/**
 * @brief Control bunker and observation post: infantry takes them with the normal capture order. The building stays, his
 * things go and ours come. Taken once, it stays taken; only a checkpoint gives it back.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertCapturePost : public ACaptureActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertCapturePost(const FObjectInitializer& ObjectInitializer);

	// IVelbertStateful
	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }
	// ~IVelbertStateful

	// ICaptureInterface
	// Once a capture started, more units than any squad has: further capture orders are refused instead of costing units.
	virtual int32 GetCaptureUnitAmountNeeded() const override;
	virtual void OnCaptureByPlayer(const int32 Player) override;
	// ~ICaptureInterface

	// Fires once, when infantry has taken the post; not for a checkpoint.
	UPROPERTY(BlueprintAssignable, Category = "Velbert|Post")
	FOnVelbertPostCaptured OnPostCaptured;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TObjectPtr<USceneComponent> PostRoot;

	// The building. Shell holes work on this mesh.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	// Earth at its foot; no collision.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TObjectPtr<UStaticMeshComponent> BanksMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TObjectPtr<UStaticMeshComponent> ShieldMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TObjectPtr<UStaticMeshComponent> OursMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TObjectPtr<UPointLightComponent> DoorLamp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TObjectPtr<UPointLightComponent> RoomLamp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert|Post")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	// The same in both states, so that taking the post never rebuilds the navigation.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert|Post")
	TArray<FWarsawNavBlock> NavBlocks;

	// Capturing infantry walks to the sockets of the building whose name contains this.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert|Post")
	FName EntranceSocketFilter = TEXT("entrance");

private:
	void SetupCollision() const;
	void ShowState() const;
	void KeepHolesAtZeroHealth() const;
	void OnCaptureDone(const int32 Player);

	EVelbertPostState M_State = EVelbertPostState::Shield;
	// ACaptureActor has no way to cancel, so a started capture always completes.
	bool bM_IsCaptureLocked = false;
	// The base only reports completion to Blueprint, so this runs beside its timer.
	FTimerHandle M_CaptureDoneTimer;
};
