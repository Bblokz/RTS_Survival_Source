// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Components/StaticMeshComponent.h"
#include "TeamWeaponCrewPropNotify.generated.h"

class UStaticMesh;

/**
 * @brief Mesh a crew member carries while a crew clip shows it (shell, mortar bomb, binoculars).
 * Created and removed by UAnimNotifyState_TeamWeaponCrewProp; counts the notify windows that use it so a loop seam
 * or a blend between two clips with the same prop keeps one mesh alive instead of flickering.
 */
UCLASS()
class RTS_SURVIVAL_API UTeamWeaponCrewPropComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UTeamWeaponCrewPropComponent();

	void AddUser();

	/** Drops one user; the prop destroys itself on the next tick when no notify window picked it up again. */
	void RemoveUser();

	bool GetMatches(const UStaticMesh* Mesh, const FName AttachBone) const;

	/** Removes every crew prop of the actor at once, for deaths and other hard animation stops. */
	static void DestroyAllOnActor(AActor* Owner);

private:
	// Notify windows currently showing this prop.
	int32 M_UserCount = 0;

	void DestroyIfUnused();
};

/**
 * @brief Shows a static mesh on a bone of the crew member for the length of the notify window.
 * The clip animates the bone (an otherwise unused IK bone), so the prop's whole path, in the hands or not, is
 * authored with the animation and follows any play rate the reload stretch gives the montage.
 */
UCLASS(meta = (DisplayName = "Team Weapon Crew Prop"))
class RTS_SURVIVAL_API UAnimNotifyState_TeamWeaponCrewProp : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration,
	                         const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	                       const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Team Weapon Crew Prop")
	TObjectPtr<UStaticMesh> PropMesh = nullptr;

	// Bone the clip animates for this prop; the mesh origin sits on the bone, mesh +X along the bone's +X.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Team Weapon Crew Prop")
	FName AttachBone = TEXT("ik_hand_gun");

	// Mesh offset and scale on the bone, e.g. to size one shell mesh to another calibre.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Team Weapon Crew Prop")
	FTransform RelativeTransform = FTransform::Identity;

private:
	UTeamWeaponCrewPropComponent* FindProp(const AActor& Owner) const;
	UTeamWeaponCrewPropComponent* CreateProp(AActor& Owner, USkeletalMeshComponent& MeshComp) const;
};
