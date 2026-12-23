// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.
#pragma once
#include "CoreMinimal.h"
#include "Animation/AimOffsetBlendSpace.h"
#include "Animation/AnimInstance.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadAnimationEnums/SquadAnimationEnums.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/TeamWeaponCrewMontages/TeamWeaponCrewMontages.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SquadUnitAnimInstance.generated.h"
class UNiagaraSystem;
class USelectionComponent;
class UAnimSequence;
enum class ESquadWeaponAimOffset : uint8;
enum class ESquadAimPosition : uint8;
enum class ESquadAimPositionMontage : uint8;
enum class ESquadMovementAnimState : uint8;
enum class ESquadWeaponMontage : uint8;
DECLARE_DELEGATE(FOnSquadUnitDeathMontageFinished);
// Struct to hold different Aim Offset references
USTRUCT(BlueprintType)
struct FAimOffsetTypes
{
	GENERATED_BODY()

	FAimOffsetTypes();

	// When the weapon is changed or initialized, this function is called to set the aim offset type.
	void UpdateAOForNewWeapon(const ESquadWeaponAimOffset NewAimOffsetType);

	/**
	 * @brief Updates the aim offset depending on the new aim position and the current aim offset type.
	 * @param NewAimPosition The new aiming position.
	 * @pre Make sure that the ActiveAimOffset is set to the correct aim offset type for the weapon held.
	 */
	void UpdateAOForNewAimPosition(const ESquadAimPosition NewAimPosition);

	// Holds the aim offset for the current AimOffsetType
	UPROPERTY()
	UAimOffsetBlendSpace* M_ActiveAimOffset;

	// Holds the aim offset sequence for the current AimOffsetType.
	UPROPERTY()
	UAnimSequence* M_ActiveAimOffsetSequence;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAimOffsetBlendSpace* RifleAimOffset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAimOffsetBlendSpace* RifleCrouchAimOffset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAimOffsetBlendSpace* PistolAimOffset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAimOffsetBlendSpace* PistolCrouchAimOffset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAimOffsetBlendSpace* HipAimOffset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAimOffsetBlendSpace* HipCrouchAimOffset;

	// The aim offset type that is used as determined by the weapon carried.
	UPROPERTY(BlueprintReadOnly, Category = "Aim Offsets")
	ESquadWeaponAimOffset M_AimOffsetType;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAnimSequence* RifleAimOffsetSequence;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAnimSequence* RifleCrouchAimOffsetSequence;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAnimSequence* PistolAimOffsetSequence;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAnimSequence* PistolCrouchAimOffsetSequence;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAnimSequence* HipAimOffsetSequence;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim Offsets")
	UAnimSequence* HipCrouchAimOffsetSequence;

private:
	void SetRifle_AOandSequenceForNewAim(const ESquadAimPosition NewAimPosition);
	void SetHip_AOandSequenceForNewAim(const ESquadAimPosition NewAimPosition);
	void SetPistol_AOandSequenceForNewAim(const ESquadAimPosition NewAimPosition);
};

USTRUCT(BlueprintType)
struct FWeaponMontages
{
	GENERATED_BODY()

	FWeaponMontages();

	/**
	 * @param FirePosition What fire position the unit is in, standing, crouch or prone.
	 * @param AimOffsetType The type of aim offset used which determiens what fire montage to play.
	 * @param bIsSingleFire Whether to play the single or burst fire montage type.
	 * @return The montage.
	 */
	UAnimMontage* GetFireMontage(
		const ESquadAimPosition FirePosition,
		const ESquadWeaponAimOffset AimOffsetType, const bool bIsSingleFire);

	UAnimMontage* GetRifleFireMontage(
		const ESquadAimPosition FirePosition,
		const bool bIsSingleFire) const;

	UAnimMontage* GetPistolFireMontage(
		const ESquadAimPosition FirePosition) const;

	UAnimMontage* GetHipFireMontage(
		const ESquadAimPosition FirePosition,
		const bool bIsSingleFire) const;


	/**
	 * @param AimOffsetType The type of aim offset used which determines what reload montage to play.
	 * @return The montage to play.
	 */
	UAnimMontage* GetReloadMontage(
		const ESquadWeaponAimOffset AimOffsetType);

	UAnimMontage* GetSwitchWeaponMontage(
		const ESquadWeaponAimOffset AimOffsetOfNewWeapon);

	// Map of montages associated with each ESquadWeaponMontage enum
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* MontageReloadRifleStanding;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* MontageReloadRifleHip;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* MontageReloadPistolStanding;


	// ----- Rifle Fire Montages -----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* RifleSingleFireMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* RifleBurstFireMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* RifleCrouchSingleFireMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* RifleCrouchBurstFireMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* RifleProneSingleFireMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* RifleProneBurstFireMontage;

	// ----- Hip Fire Montages -----

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* HipFireSingleMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* HipFireBurstMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* HipFireCrouchSingleMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* HipFireCrouchBurstMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* HipFireProneSingleMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* HipFireProneBurstMontage;

	// ----- Pistol Fire Montages -----

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<UAnimMontage*> PistolSingleFireMontages;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<UAnimMontage*> PistolCrouchSingleFireMontages;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<UAnimMontage*> PistolProneSingleFireMontages;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* SwitchToPistolMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* SwitchToRifleMontage;

	/** Stores the current montage type being played */
	ESquadWeaponMontage ActiveWeaponMontage;

	UAnimMontage* GetRandomStandingPistolFireMontage() const;
	UAnimMontage* GetRandomCrouchPistolFireMontage() const;
	UAnimMontage* GetRandomPronePistolFireMontage() const;
};

USTRUCT(BlueprintType)
struct FAimPositionMontages
{
	GENERATED_BODY()

	FAimPositionMontages();

	// Is set to NoActiveMontage when there is no full body aim position montage active.
	ESquadAimPositionMontage ActiveAimPositionMontage;

	UPROPERTY(BlueprintReadOnly)
	ESquadAimPosition AimPosition = ESquadAimPosition::Standing;

	UAnimMontage* GetToCrouchAimPositionMontage(const ESquadWeaponAimOffset AimOffsetType);

	UAnimMontage* GetToStandingAimPositionMontage(const ESquadWeaponAimOffset AimOffsetType);

	UAnimMontage* GetMiscFullBodyMontage(const ESquadAimPositionMontage MontageType);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* StandingToCrouch;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* HipToCrouch;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* CrouchToHip;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* CrouchToStanding;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* CrouchToPistol;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	UAnimMontage* PistolToCrouch;

	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly, Category = "Misc Full Body Montages")
	UAnimMontage* Welding;
	
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly, Category = "Misc Full Body Montages")
	UAnimMontage* GrenadePullAndThrow = nullptr;

	// Digging clip for field constructions that are dug in, such as mines. Played looping on the FullBody slot
	// until the construction completes; the shovel itself is the construction's equipment mesh.
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly, Category = "Misc Full Body Montages")
	UAnimMontage* Shovelling = nullptr;
};

/**
 * @brief Supplies full-body death animations and the team-weapon stance overrides used at death.
 * Designers configure this on the squad unit animation Blueprint defaults.
 */
USTRUCT(BlueprintType)
struct FSquadUnitDeathMontages
{
	GENERATED_BODY()

	/** @return A random valid montage for the requested death stance, or nullptr when none is usable. */
	UAnimMontage* GetRandomDeathMontage(bool bUseCrouchedDeathMontage) const;

	/** Full-body montages used when the unit dies standing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death Montages")
	TArray<TObjectPtr<UAnimMontage>> StandingDeathMontages;

	/** Full-body montages used when the unit dies crouched or prone. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death Montages")
	TArray<TObjectPtr<UAnimMontage>> CrouchedDeathMontages;

	/** Team-weapon subtypes whose assigned operators always use a crouched death montage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death Montages|Team Weapon")
	TArray<ESquadSubtype> TeamWeaponSubtypesUsingCrouchedDeathMontages;
};

/**
 * @brief Keeps the cover aim offset and its required base pose together for AnimGraph evaluation.
 * The first implementation is configured with the available rifle cover assets.
 */
USTRUCT(BlueprintType)
struct FSquadUnitCoverAimAssets
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UAimOffsetBlendSpace> AimOffset = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UAnimSequence> BaseSequence = nullptr;

	// Fire feedback while aiming from this cover pose. Author these from BaseSequence on the same slot as the
	// regular fire montages, so the cover aim offset still applies on top of the recoil.
	// Left empty, the regular standing or crouch fire montage of the weapon is used instead.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Fire")
	TObjectPtr<UAnimMontage> SingleFireMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Fire")
	TObjectPtr<UAnimMontage> BurstFireMontage = nullptr;
};

/**
 * Root travel measured on the shipped high-cover clips, used as the default offsets below.
 * RTS.CoverFinder logs RTS_COVER_ROOT_MOTION for every configured montage when its pose is first used,
 * which gives the numbers to enter after a clip is replaced.
 */
namespace SquadUnitCoverAnimDefaults
{
	// AnimRTS_ExitHighCover* played in reverse walks the root 125 cm toward the cover.
	inline constexpr float StandingEnterStartDepth = -125.0f;
	// Canim_HiCover2AimL ends 46 cm back and 110 cm to the left of the protected pose.
	inline constexpr float StandingLeftExposedDepth = -46.0f;
	inline constexpr float StandingLeftExposedRight = -110.0f;
	// Canim_HiCover2AimR ends 44 cm back and 62 cm to the right of the protected pose.
	inline constexpr float StandingRightExposedDepth = -44.0f;
	inline constexpr float StandingRightExposedRight = 62.0f;
}

/**
 * @brief A capsule position relative to the in-cover location, in the frame of a soldier facing the cover.
 * Designers tune these so the code-side positions match where each cover animation starts or ends.
 */
USTRUCT(BlueprintType)
struct FSquadUnitCoverLocalOffset
{
	GENERATED_BODY()

	// Positive is closer to the cover surface; negative is further out in front of it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover", meta = (Units = "cm"))
	float TowardCover = 0.0f;

	// Positive is the soldier's right-hand side while facing the cover.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover", meta = (Units = "cm"))
	float Right = 0.0f;
};

/**
 * @brief Supplies one side of standing cover, where firing requires leaving the protected pose first.
 * Left and right instances keep their authored root-motion transitions independent.
 */
USTRUCT(BlueprintType)
struct FSquadUnitStandingCoverAnimationSet
{
	GENERATED_BODY()

	FSquadUnitStandingCoverAnimationSet();

	// Where the unit stops before EnterCoverMontage plays, so the clip's root travel ends on the cover point.
	// Set this to minus the travel of the enter clip; zero when the clip is authored in place.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Root Motion")
	FSquadUnitCoverLocalOffset EnterStartOffset;

	// Where ExposeFromCoverMontage leaves the unit. Also the origin of the firing-lane check for this side.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Root Motion")
	FSquadUnitCoverLocalOffset ExposedOffset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UAnimSequence> ProtectedIdlePose = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FSquadUnitCoverAimAssets PeekAimAssets;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Transitions")
	TObjectPtr<UAnimMontage> EnterCoverMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Transitions")
	TObjectPtr<UAnimMontage> ExitCoverMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Transitions")
	TObjectPtr<UAnimMontage> ExposeFromCoverMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Transitions")
	TObjectPtr<UAnimMontage> ReturnToCoverMontage = nullptr;
};

/**
 * @brief Supplies cover a soldier fires from where it is, without a separate expose transition: crouch cover
 * and prone cover each have one of these. Neither is sided.
 */
USTRUCT(BlueprintType)
struct FSquadUnitCrouchCoverAnimationSet
{
	GENERATED_BODY()

	// Where the unit stops before EnterCoverMontage plays. Left at zero: the crouch clip is treated as in place.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Root Motion")
	FSquadUnitCoverLocalOffset EnterStartOffset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UAnimSequence> ProtectedIdlePose = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FSquadUnitCoverAimAssets AimAssets;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Transitions")
	TObjectPtr<UAnimMontage> EnterCoverMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Transitions")
	TObjectPtr<UAnimMontage> ExitCoverMontage = nullptr;
};

/**
 * @brief One full-body root-motion move that carries a running soldier onto crouch or prone cover, such as a
 * slide or a roll. The unit starts it at the distance the clip travels, so it ends on the cover position.
 */
USTRUCT(BlueprintType)
struct FSquadUnitCoverApproachMove
{
	GENERATED_BODY()

	// A root-motion animation sequence or a montage. A sequence is played on ApproachMoveSlotName.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UAnimSequenceBase> Animation = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover", meta = (ClampMin = "0.25", ClampMax = "3.0"))
	float PlayRate = 1.0f;
};

/** Which of the spray animation lists a stressed soldier in cover plays from. */
enum class ESquadCoverSprayStance : uint8
{
	None,
	Crouch,
	Standing
};

/** Which of the heal animation lists a medic plays from while it tends to a patient. */
enum class ESquadMedicHealStance : uint8
{
	None,
	Standing,
	Crouch
};

/**
 * @brief The full-body animations a medic loops while it heals, one list per stance.
 * Every squad unit shares the animation Blueprint, so the lists live here; only a unit with a medic component
 * ever plays them. The defaults are the clips in Squads/SquadUnits/Anims/Medic.
 */
USTRUCT(BlueprintType)
struct FSquadUnitMedicHealAnimations
{
	GENERATED_BODY()

	// Played while the patient stands. One is picked at random after the other for as long as the medic heals.
	// Sequences are played on HealAnimationSlotName; a montage uses its own slot.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Medic")
	TArray<TObjectPtr<UAnimSequenceBase>> StandingHealAnimations;

	// Played while the patient lies prone or crouches behind cover.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Medic")
	TArray<TObjectPtr<UAnimSequenceBase>> CrouchHealAnimations;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Medic")
	FName HealAnimationSlotName = TEXT("FullBody");
};

/** How far one approach move carries the unit, in the unit's own frame, and how long it takes. */
struct FSquadUnitCoverApproachTravel
{
	float Forward = 0.0f;
	float Right = 0.0f;
	float Seconds = 0.0f;
};

/** @brief Groups the cover pose families configured on the master infantry animation Blueprint. */
USTRUCT(BlueprintType)
struct FSquadUnitCoverAnimationSets
{
	GENERATED_BODY()

	FSquadUnitCoverAnimationSets();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FSquadUnitStandingCoverAnimationSet StandingLeft;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FSquadUnitStandingCoverAnimationSet StandingRight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FSquadUnitCrouchCoverAnimationSet Crouch;

	// Trench firing step: ProtectedIdlePose is the crouch below the edge, PeekAimAssets the standing aim. Both
	// offsets default to zero because the soldier stands up in place; the montages are optional. Left empty,
	// the protected pose falls back to Crouch.ProtectedIdlePose and the exposed pose to the regular standing aim.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FSquadUnitStandingCoverAnimationSet Trench;

	// Prone cover, behind a bump in the ground or a low object. ProtectedIdlePose is the soldier lying with its
	// head down, AimAssets the prone aim: a non-additive prone aim pose as BaseSequence and its aim offset. The
	// enter and exit montages are optional. EnterStartOffset is where the soldier stops before going down, for a
	// clip that dives forward. While ProtectedIdlePose is empty a soldier at a prone point uses the Crouch set.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FSquadUnitCrouchCoverAnimationSet Prone;

	// Full-body reload of a crouched soldier. Played instead of the weapon's regular reload montage while the
	// unit holds a cover position, so it ducks behind its cover to reload. Scaled to the weapon's reload time.
	// Left empty, a unit in cover reloads with the regular montage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UAnimMontage> CoverReload = nullptr;

	// Full-body reload of a lying soldier, used in prone cover. Left empty, CoverReload is used there as well.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TObjectPtr<UAnimMontage> ProneCoverReload = nullptr;

	// Slides, rolls and the like that a soldier may finish its run to crouch or prone cover with. One is picked
	// at random; how often they are used at all is M_CoverApproachMoveChancePercent in the cover settings.
	// After such a move the soldier goes straight into its cover pose, without the enter montage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	TArray<FSquadUnitCoverApproachMove> ApproachMoves;

	// Slot of the AnimGraph an approach move that is a plain sequence is played on.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover")
	FName ApproachMoveSlotName = TEXT("FullBody");

	// Full-body blind fire of a stressed soldier in crouch, trench or prone cover. For as long as he sprays and
	// does not reload, one of these is played after the other, each picked at random. Sequences are played on
	// SprayAnimationSlotName; a montage uses its own slot.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Stress")
	TArray<TObjectPtr<UAnimSequenceBase>> CrouchSprayAnimations;

	// The same for a stressed soldier behind standing cover, on either side. Left empty, a soldier behind
	// standing cover sprays without a spray animation.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Stress")
	TArray<TObjectPtr<UAnimSequenceBase>> StandingSprayAnimations;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cover|Stress")
	FName SprayAnimationSlotName = TEXT("FullBody");
};

/**
 * @brief Keeps cover montage ownership and notify-driven pose state coherent during transitions.
 * Gameplay cover geometry and reservations remain owned outside the animation instance.
 */
USTRUCT()
struct FSquadUnitCoverAnimRuntime
{
	GENERATED_BODY()

	void Reset();

	ESquadIdleAnimationPose M_IdlePose = ESquadIdleAnimationPose::Regular;
	ESquadCoverAnimAction M_Action = ESquadCoverAnimAction::None;
	ESquadCoverAnimAction M_ActiveMontageAction = ESquadCoverAnimAction::None;
	ESquadCoverAnimAction M_NextAction = ESquadCoverAnimAction::None;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_ActiveMontage = nullptr;

	// Play time of the active cover montage, so its owner can time out a transition that never ticks off screen.
	float M_ActiveMontageSeconds = 0.0f;

	// World time at which a reload ends that could not show its montage yet because a cover transition, such as
	// stepping back behind the cover, was still playing; negative when no reload is waiting.
	float M_PendingCoverReloadEndWorldSeconds = -1.0f;
};

/**
 * @brief The cover assets currently offered to the AnimGraph pins.
 * They keep their last valid value after the unit leaves a cover pose, because the graph still evaluates the
 * branch it is blending out of, and an Aim Offset node without a blend space applies the reference pose as an
 * additive, which scales every bone up for the length of that blend.
 */
USTRUCT()
struct FSquadUnitCoverGraphAssets
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdlePose = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAimOffsetBlendSpace> AimOffset = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AimBaseSequence = nullptr;
};

DECLARE_DELEGATE_OneParam(FOnSquadCoverAnimActionChanged, ESquadCoverAnimAction);

/**
 * @brief Runtime state of the team weapon crew animation armed on this squad unit by its team weapon controller.
 * Armed means the operator is settled on a deployed team weapon; the entry decides whether it loops or reacts.
 */
USTRUCT()
struct FSquadUnitTeamWeaponCrewAnimRuntime
{
	GENERATED_BODY()

	void Reset();

	// A deploy or pack montage never counts as the assignment, so arming after a deploy always starts the role loop.
	bool GetIsSameAssignment(const ECrewPositionType CrewRole, const ESquadSubtype TeamWeaponSquadSubtype,
	                         const bool bIsOnWeaponRightSide) const
	{
		return bM_IsActive && not bM_IsTransitionPlaying && M_CrewRole == CrewRole &&
			M_TeamWeaponSquadSubtype == TeamWeaponSquadSubtype && bM_IsOnWeaponRightSide == bIsOnWeaponRightSide;
	}

	// Copy of the resolved entry for the operator's side; montages are also referenced by the EditDefaultsOnly
	// struct so GC is safe.
	UPROPERTY()
	FTeamWeaponCrewMontageEntry M_ActiveEntry;

	ECrewPositionType M_CrewRole = ECrewPositionType::None;

	ESquadSubtype M_TeamWeaponSquadSubtype = ESquadSubtype::Squad_None;

	bool bM_IsOnWeaponRightSide = true;

	// Armed by the controller; cleared by Stop, StopAllMontages and UnitDies.
	bool bM_IsActive = false;

	// True while a loop montage (Montage or IdleLoopMontage) is expected to be playing.
	bool bM_IsLoopPlaying = false;

	// True while a reaction montage is in flight; suppresses the loop's interrupted-end handling.
	bool bM_IsReactPlaying = false;

	// True while a one-shot deploy or pack montage plays; the runtime clears itself when it ends.
	bool bM_IsTransitionPlaying = false;

	// The loop montage that was started last; needed to stop and to re-play it on its natural end.
	UPROPERTY()
	TObjectPtr<UAnimMontage> M_ActiveLoopMontage = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimMontage> M_ActiveTransitionMontage = nullptr;
};

/**
 * @brief Drives squad-unit locomotion and selects the full-body montages used by unit gameplay.
 * Animation Blueprint defaults provide the stance-specific and team-weapon-specific animation assets.
 */
UCLASS(Blueprintable, BlueprintType)
class USquadUnitAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
	friend class ASquadUnit;
	friend class FRTSNetSoldierPresentationTest;
	virtual void NativeBeginPlay() override;
	bool bM_NetAnimClient = false;
	bool bM_NetPoseDirty = true;
	void NetCopy_EnablePoseTracking();
	// Dynamic montage delegates require reflected handlers. Bind only on event-driven clients.
	UFUNCTION()
	void NetCopy_MontageStarted(UAnimMontage* StartedClip);
	UFUNCTION()
	void NetCopy_MontageEnded(UAnimMontage* EndedClip, bool bInterrupted);
	friend struct FRTSNetSoldierPresentation;
	void NetCopy_SetPose(ESquadIdleAnimationPose Pose, bool bLate);
	void NetCopy_SetStance(ESquadAimPosition Stance);
	friend class RTS_SURVIVAL_API ULeftFootDownNotify;
	friend class RTS_SURVIVAL_API URightFootDownNotify;
public:
	USquadUnitAnimInstance();
	/**
	 * @brief Called by the SquadUnit that uses this anim instance, updates every so few seconds by providing the velocity
	 * of the actor.
	 * @param VectorSpeed The actor's velocity.
	 */
	void UpdateAnimState(const FVector& VectorSpeed);

	void SetSquadUnitMesh(UMeshComponent* Mesh) { MeshComponent = Mesh; }
	/**
	 * @brief Binds the selection functions for setting the alert state of the unit.
	 * @param SelectionComponent The selection component of which the delegates will be bound.
	 */
	void BindSelectionFunctions(USelectionComponent* SelectionComponent);

	inline ESquadMovementAnimState GetMovementState() const { return MovementState; }
	/**
	 * @brief Starts the full-body transition into one of the supported protected cover poses.
	 * @param CoverPose CrouchCover, ProneCover, StandingCoverLeft, StandingCoverRight or TrenchCover.
	 * @param bSkipEnterMontage True after an approach move: the unit already is down at its cover, so it takes
	 * the protected pose at once.
	 * @return True only when the configured enter montage started.
	 */
	bool EnterCover(ESquadIdleAnimationPose CoverPose, bool bSkipEnterMontage = false);

	int32 GetCoverApproachMoveCount() const { return CoverAnimations.ApproachMoves.Num(); }
	/**
	 * @brief Measures an approach move from its root motion, so the unit can start it at the right distance.
	 * @param MoveIndex Index into CoverAnimations.ApproachMoves.
	 * @param OutTravel Travel in the unit's frame and play time at the configured rate.
	 * @return False when the entry has no animation or its animation does not move the root forward.
	 */
	bool TryGetCoverApproachMoveTravel(int32 MoveIndex, FSquadUnitCoverApproachTravel& OutTravel) const;
	/** @return Distance the playing approach move will still carry the unit at a travel scale of one. */
	float GetCoverApproachMoveRemainingTravel() const;
	/** @return True when the move started playing; OnCoverApproachMoveEnded fires when it is over. */
	bool PlayCoverApproachMove(int32 MoveIndex);
	void StopCoverApproachMove();
	bool GetIsCoverApproachMovePlaying() const { return M_ActiveApproachMontage != nullptr; }

	// Fired when the approach move ended, whether it played out or was cut short.
	FSimpleDelegate OnCoverApproachMoveEnded;

#if RTS_WITH_MAP_TESTS
	// Cover test support: lets an unattended run use approach moves the Blueprint has not been given yet.
	void Debug_SetCoverApproachMoves(const TArray<UAnimSequenceBase*>& Animations);
#endif
	/**
	 * @brief Keeps a stressed soldier spraying: plays the stance's spray animations one after the other until
	 * told otherwise. Call it again whenever the soldier should be spraying; another full-body montage, such
	 * as a reload, ends the animation that is playing, and the next call picks it up again.
	 * @param Stance List to play from; None stops spraying.
	 */
	void SetCoverSpray(ESquadCoverSprayStance Stance);
	bool GetIsCoverSprayPlaying() const { return M_ActiveSprayMontage != nullptr; }
	int32 GetCoverSprayAnimationCount(ESquadCoverSprayStance Stance) const;

#if RTS_WITH_MAP_TESTS
	// Test-only: gives a unit spray animations when its animation Blueprint has none assigned for the stance.
	void Debug_SetCoverSprayAnimations(ESquadCoverSprayStance Stance, const TArray<UAnimSequenceBase*>& Animations);
#endif
	/**
	 * @brief Keeps a medic's heal animation going: plays the stance's heal animations one after the other until
	 * told otherwise. Call it again whenever the medic should be healing; another full-body montage ends the
	 * animation that is playing, and the next call picks it up again.
	 * @param Stance List to play from; None stops the heal animation.
	 */
	void SetMedicHeal(ESquadMedicHealStance Stance);
	bool GetIsMedicHealPlaying() const { return M_ActiveHealMontage != nullptr; }
	ESquadMedicHealStance GetMedicHealStance() const { return M_WantedHealStance; }
	int32 GetMedicHealAnimationCount(ESquadMedicHealStance Stance) const;
	/** @return True while the unit crouches or lies down, in cover or by its aim position; a medic kneels for it. */
	bool GetIsCrouchedOrProne() const;
	/** @return True only when a standing protected pose started its expose montage. */
	bool StartStandingCoverPeek();
	/** @return True only when an exposed standing pose started returning to protection. */
	bool ReturnToStandingCover();

	/** @return True when an exit montage started immediately or was queued after returning to protection. */
	bool ExitCover();

	/** Stops only the active cover montage and restores the regular idle animation family. */
	void CancelCoverAnimation();

	/** @return True from the start of entering cover until exit or cancellation finishes. */
	bool GetIsCoverAnimationActive() const;

	/** @return True when crouch cover or an exposed standing peek currently permits weapon fire. */
	bool GetIsCoverFireAllowed() const;
	ESquadCoverAnimAction GetCoverAnimAction() const { return M_CoverAnimRuntime.M_Action; }
	ESquadCoverGraphPose GetCoverGraphPose() const { return CoverGraphPose; }
	ESquadIdleAnimationPose GetIdleAnimationPose() const { return IdleAnimationPose; }
	// Prone only once the prone clips are assigned: prone cover without them falls back to the crouch set.
	ESquadAimPosition GetAimPosition() const { return AimPositionMontages.AimPosition; }

	/** One-line snapshot of what drives the pose right now, for cover test diagnostics. */
	FString GetPoseDebugString() const;

	// Fired on every cover action change so the owning unit can line its capsule up without waiting for a poll.
	FOnSquadCoverAnimActionChanged OnCoverAnimActionChanged;

	/** @return Designer offset of the stop position before the enter montage; zero without an enter montage. */
	FSquadUnitCoverLocalOffset GetCoverEnterStartOffset(ESquadIdleAnimationPose CoverPose) const;

	/**
	 * @return True when the enter montage moves the capsule through extracted root motion. False means the clip
	 * only moves the mesh, so the owner places the capsule on the cover point when the montage starts.
	 */
	bool GetDoesCoverEnterMontageMoveCapsule(ESquadIdleAnimationPose CoverPose) const;

	/**
	 * @brief Lets cover selection test the firing lane from where the expose montage really puts the unit.
	 * @param CoverPose Standing cover or standing peek pose of the wanted side.
	 * @param OutExposedOffset Designer offset of the exposed position.
	 * @return False when that side has no expose montage, so the caller must use its own default step.
	 */
	bool TryGetStandingCoverExposedOffset(
		ESquadIdleAnimationPose CoverPose,
		FSquadUnitCoverLocalOffset& OutExposedOffset) const;

	bool GetIsCoverTransitionMontageActive() const;
	float GetActiveCoverMontageSeconds() const { return M_CoverAnimRuntime.M_ActiveMontageSeconds; }

	/** Ends a cover transition whose montage is not advancing, for example on a mesh that is not rendered. */
	void ForceCompleteCoverTransition();

	/**
	 * @brief Updated with the weapon, uses the signed direction angle towards the weapon's target.
	 * @param Angle 
	 */
	inline void SetAimOffsetAngle(const float& Angle)
	{
		AimOffsetAngle = Angle;
		bAimToTarget = true;
		RTS_SOLDIER_ANIM_WRITE(Aim);
		RefreshCoverGraphPose();
	}

	/**
	 * @brief Selects the correct fire animation to play based on the current aim offset type.
	 * @post The montage is played and the type of montage is saved in M_CurrentMontageType.
	 */
	void PlaySingleFireAnim();

	/**
	 * @brief Selects the correct fire animation to play based on the current aim offset type.
	 * @post The montage is played and the type of montage is saved in M_CurrentMontageType.
	 */

	void PlayBurstAnim();
	/**
	 * @brief Determines the reload animation to play based on the current aim offset type.
	 * @post The montage is played and the type of montage is saved in M_CurrentMontageType.
	 */
	void PlayReloadAnim(const float ReloadTime);

	/**
	 * @brief Selects the montage to play to switch to the aim offset provided by the new weapon.
	 * @param NewWeaponAimOffset The aim offset the new weapon uses.
	 */
	void PlaySwitchWeaponMontage(const ESquadWeaponAimOffset NewWeaponAimOffset);

	/** @param MontageTime: The time the grenade throw montage should play for. */
	void PlayGrenadeThrowMontage(const float MontageTime);

	/**
	 * @brief Plays an ability's own full-body clip (e.g. firing a rifle grenade at high angle) on the FullBody slot,
	 * ending like the other aim-position montages, so abilities need no entry in FAimPositionMontages.
	 * @param Animation Clip to play once.
	 * @param BlendSeconds Blend in and out time.
	 * @return The dynamic montage playing the clip; null when it could not start.
	 */
	UAnimMontage* PlayFullBodyAbilityAnimation(UAnimSequenceBase* Animation, const float BlendSeconds);

	void PlayWeldingMontage();

	/**
	 * @brief Loops the shovelling montage until something stops all montages, so the digging lasts exactly as long
	 * as the field construction. Falls back to welding when no shovelling montage is set.
	 */
	void PlayShovellingMontage();

	bool GetIsShovellingMontagePlaying() const
	{
		return IsValid(AimPositionMontages.Shovelling) && Montage_IsPlaying(AimPositionMontages.Shovelling);
	}

	/**
	 * @brief Loops the hanging-in-the-harness montage while a paratrooper descends; the montage's first section
	 * is linked onto itself here, so any single-section FullBody montage loops.
	 * @param ParachuteMontage Montage on the infantry skeleton, provided by the paratrooper ability.
	 */
	void StartParachuteDescentAnimation(UAnimMontage* ParachuteMontage);
	// Blends out of the parachute montage back to the regular idle.
	void StopParachuteDescentAnimation();

	/**
	 * @brief Loops the march montage (weapon carried over the shoulder); its play rate follows the walking speed.
	 * @param OverrideMontage Another in-place walk loop to use instead, such as a carried team weapon's carry walk.
	 * @param OverrideNaturalSpeed Ground speed at which OverrideMontage plays at rate 1.
	 * @return False when the anim blueprint has no march montage set or it failed to play.
	 */
	bool StartMarchAnimation(UAnimMontage* OverrideMontage = nullptr, const float OverrideNaturalSpeed = 0.f);
	// Blends out of the march montage back to the regular locomotion.
	void StopMarchAnimation();

	bool GetIsMarchAnimationPlaying() const
	{
		return IsValid(M_ActiveMarchMontage) && Montage_IsPlaying(M_ActiveMarchMontage);
	}

	float GetMarchAnimationPlayRate() const
	{
		return IsValid(M_ActiveMarchMontage) ? Montage_GetPlayRate(M_ActiveMarchMontage) : 0.0f;
	}

	float GetMarchMontageNaturalSpeed() const { return MarchMontageNaturalSpeed; }

	// Stop playing all montages on the unit.
	void StopAllMontages();

	void StopAiming()
	{
		bAimToTarget = false;
		RTS_SOLDIER_ANIM_WRITE(StopAim);
		RefreshCoverGraphPose();
	}

	/**
	 * @brief Sets the aim offset variable according to the provided type to use the right blend space in the
	 * derived animation blueprint.
	 * @param AimOffsetType The type of aim offset to use.
	 */
	void SetWeaponAimOffset(ESquadWeaponAimOffset AimOffsetType);

	// attempts to unbind the selection functions from the selection component delegatges.
	void UnitDies();

	/**
	 * @brief Selects and starts the death montage while retaining a safe completion callback.
	 * @param bUseCrouchedDeathMontage Whether to select from the crouched rather than standing array.
	 * @param CompletionDelegate Callback used to continue death teardown after the montage ends.
	 * @param OutExpectedDuration Actual one-pass duration used to continue shortly before the montage ends.
	 * @return True only when a valid montage started playing.
	 */
	bool PlayDeathMontage(
		bool bUseCrouchedDeathMontage,
		const FOnSquadUnitDeathMontageFinished& CompletionDelegate,
		float& OutExpectedDuration);

	/**
	 * @brief Keeps ordinary deaths stance-driven while team-weapon operators use designer subtype overrides.
	 * @param bIsTeamWeaponOperator Whether the dying unit belongs to the controller's operator assignment.
	 * @param TeamWeaponSquadSubtype Subtype of that operator's team weapon; ignored for ordinary units.
	 * @return True when the crouched death montage array should be used.
	 */
	bool GetShouldUseCrouchedDeathMontage(
		bool bIsTeamWeaponOperator,
		ESquadSubtype TeamWeaponSquadSubtype) const;

	// ----- Team Weapon Crew Animations -----

	/**
	 * @brief Arms the crew animation so the operator animates only while settled on a deployed team weapon.
	 * Idempotent for the same role and subtype; a re-arm with a different role restarts the resolution.
	 * @param CrewRole Crew position type assigned to this operator.
	 * @param TeamWeaponSquadSubtype Subtype of the team weapon squad used as override key.
	 * @param bIsOnWeaponRightSide True when the operator's crew position is on the weapon's right (local +Y).
	 */
	void StartTeamWeaponCrewAnimation(const ECrewPositionType CrewRole, const ESquadSubtype TeamWeaponSquadSubtype,
	                                  const bool bIsOnWeaponRightSide);

	/** @brief Stops loop and reaction montages and returns the unit to its regular animations. */
	void StopTeamWeaponCrewAnimation();

	/**
	 * @brief Plays the reaction montage stretched over the reload so it ends when the weapon is ready again.
	 * @param ReloadTime Flux adjusted reload duration of the team weapon's first weapon in seconds.
	 */
	void OnTeamWeaponReloadStarted(const float ReloadTime);

	/** @return True while armed, even when the resolved entry has no montage (the controller must not re-arm). */
	bool GetIsTeamWeaponCrewAnimationActive() const { return M_TeamWeaponCrewAnimRuntime.bM_IsActive; }

	/**
	 * @brief Plays the deploy or pack montage once, stretched so it ends when the team weapon finishes the transition.
	 * Shares the crew runtime, so every guard that keeps other montages off a crewing operator also applies here.
	 * @param Transition Whether the team weapon deploys or packs.
	 * @param TeamWeaponSquadSubtype Subtype of the team weapon squad used as override key.
	 * @param CrewRole Role of the operator's crew position; some roles have their own montage instead of the side's.
	 * @param bIsOnWeaponRightSide True when the operator's crew position is on the weapon's right (local +Y).
	 * @param TransitionSeconds Time left until the team weapon finishes deploying or packing.
	 * @return True when a montage started; false when none is assigned (not an error).
	 */
	bool PlayTeamWeaponCrewTransition(
		const ETeamWeaponCrewTransition Transition,
		const ESquadSubtype TeamWeaponSquadSubtype,
		const ECrewPositionType CrewRole,
		const bool bIsOnWeaponRightSide,
		const float TransitionSeconds);

	/** @brief Blends out a deploy or pack montage that is still playing; leaves a crew loop alone. */
	void StopTeamWeaponCrewTransition();

	bool GetIsTeamWeaponCrewTransitionPlaying() const { return M_TeamWeaponCrewAnimRuntime.bM_IsTransitionPlaying; }

protected:
	// Set by unit selection.
	UPROPERTY(BlueprintReadOnly)
	bool bBeAlert;

	UPROPERTY(BlueprintReadOnly)
	ESquadMovementAnimState MovementState;

	// Selects the regular or cover-specific pose family inside the AnimGraph's idle branch.
	UPROPERTY(BlueprintReadOnly, Category = "Cover")
	ESquadIdleAnimationPose IdleAnimationPose = ESquadIdleAnimationPose::Regular;

	// Drives the single Blend Poses by Enum in the idle branch; derived from IdleAnimationPose in C++.
	UPROPERTY(BlueprintReadOnly, Category = "Cover")
	ESquadCoverGraphPose CoverGraphPose = ESquadCoverGraphPose::NotInCover;

	// ----- Aim Offset -----

	// Container for all aim offset assets and the current aim offset type.
	UPROPERTY(EditDefaultsOnly)
	FAimOffsetTypes AimOffsets;

	/**
	 * Threadsafe to allow multiple threads to access the function.
	 * @brief Returns the current aim offset based on the current aim offset type. 
	 * @return The current aim offset.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, meta = (BlueprintThreadSafe))
	inline UAimOffsetBlendSpace* GetCurrentAimOffset() const { return AimOffsets.M_ActiveAimOffset; }

	/**
	 * Threadsafe to allow multiple threads to access the function.
	 * @return The current aim offset sequence that is the base pose, based on the current aim offset type.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, meta = (BlueprintThreadSafe))
	inline UAnimSequence* GetCurrentAOBaseSequence() const { return AimOffsets.M_ActiveAimOffsetSequence; }

	/** @return Protected cover idle pose of the current or most recent cover family; nullptr before any cover. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, meta = (BlueprintThreadSafe))
	UAnimSequence* GetCurrentCoverIdlePose() const { return M_CoverGraphAssets.IdlePose; }

	/** @return Aim offset of the current or most recent aiming cover pose; nullptr before any cover. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, meta = (BlueprintThreadSafe))
	UAimOffsetBlendSpace* GetCurrentCoverAimOffset() const { return M_CoverGraphAssets.AimOffset; }

	/** @return Base sequence paired with GetCurrentCoverAimOffset. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, meta = (BlueprintThreadSafe))
	UAnimSequence* GetCurrentCoverAimBaseSequence() const { return M_CoverGraphAssets.AimBaseSequence; }

	// ----- Weapon Montages -----

	UPROPERTY(EditDefaultsOnly)
	FWeaponMontages WeaponMontages;

	// Set to true when the weapon has a target to aim at.
	UPROPERTY(BlueprintReadOnly)
	bool bAimToTarget;

	// ----- Aim Position Montages -----

	// Contains aim state and active aim montage to switch between aim positions.
	UPROPERTY(EditDefaultsOnly)
	FAimPositionMontages AimPositionMontages;

	// Designer-authored cover poses, aim offsets, and full-body transition montages.
	UPROPERTY(EditDefaultsOnly, Category = "Cover")
	FSquadUnitCoverAnimationSets CoverAnimations;

	// ----- Team Weapon Crew Montages -----

	// Full body montages played per crew position type while operating a deployed team weapon.
	UPROPERTY(EditDefaultsOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontages TeamWeaponCrewMontages;

	// Full body montages operators play once while their team weapon deploys or packs, per weapon family.
	UPROPERTY(EditDefaultsOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewTransitionMontages TeamWeaponCrewTransitionMontages;

	// Full body heal animations of a medic, per stance of its patient.
	UPROPERTY(EditDefaultsOnly, Category = "Medic")
	FSquadUnitMedicHealAnimations MedicHealAnimations;

	// Full body death montages and the team-weapon subtypes that override the current unit stance.
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	FSquadUnitDeathMontages DeathMontages;

	// Full-body walk cycle looped while the squad marches; its first section is linked onto itself.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "March")
	TObjectPtr<UAnimMontage> MarchMontage = nullptr;

	// Ground speed in cm/s at which the march montage plays at rate 1 without the feet sliding.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "March", meta = (ClampMin = "1.0"))
	float MarchMontageNaturalSpeed = 190.0f;

	UPROPERTY(BlueprintReadOnly)
	float Speed;

	UPROPERTY(BlueprintReadOnly)
	float AimOffsetAngle;

	UPROPERTY(BlueprintReadOnly)
	float WalkingPlayRate;

	UPROPERTY(BlueprintReadOnly)
	float RunningPlayRate;

	UPROPERTY(BlueprintReadOnly)
	UMeshComponent* MeshComponent;

	// Socket names for the left and right foot
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Footstep")
	FName LeftFootSocketName = TEXT("LeftFootSocket");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Footstep")
	FName RightFootSocketName = TEXT("RightFootSocket");

	// Niagara effect for footstep
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Footstep")
	UNiagaraSystem* FootstepEffect;

private:
	/**
	 * Plays the montage and binds a function to when the montage ends.
	 * @param SelectedMontage The montage selected to play.
	 * @param bIsWeaponMontage Determines whether we bind the on weapon montage finished function or the
	 * on aim position montage finished function.
	 * @param PlayTime
	 */
	void StartMontage(
		UAnimMontage* SelectedMontage,
		const bool bIsWeaponMontage,
		const float PlayTime = 0);

	/** Called when a weapon montage has finished playing. */
	void OnWeaponMontageFinished(UAnimMontage* Montage, bool bInterrupted);

	/** Called when an aim position montage has finished playing. */
	void OnAimPositionMontageFinished(UAnimMontage* Montage, bool bInterrupted);


	FOnMontageEnded M_MontageEndedDelegate;

	void SetMovementStateWithSpeed(const float& MovementSpeed);

	void OnStartAimingWhileIdle();
	void OnStartWalking();

	void OnUnitSelected();
	void OnUnitDeselected();

	// ----- Cover Animations -----

	/** Named notify on cover-to-aim animations; standing-cover weapons may fire after this point. */
	UFUNCTION()
	void AnimNotify_Cover_AimReady();

	/** Named notify on aim-to-cover animations; switches back to the protected idle pose. */
	UFUNCTION()
	void AnimNotify_Cover_BackInCover();

	/**
	 * @brief Starts a cover montage without sharing the generic or team-weapon completion delegates.
	 * @param Montage Transition to play; a missing montage is logged once and reported as not started.
	 * @param MontageAction Cover action the montage represents while it plays.
	 * @param bStartOnFirstFrame Skips the blend-in for clips that carry an in-place root offset on frame one.
	 * @return True when the montage is playing.
	 */
	bool PlayCoverMontage(
		UAnimMontage* Montage,
		ESquadCoverAnimAction MontageAction,
		bool bStartOnFirstFrame = false);
	bool PlayExitCoverMontage();
	void OnCoverMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void CompleteCoverTransition(ESquadCoverAnimAction CompletedAction, ESquadCoverAnimAction NextAction);
	void SetCoverAnimAction(ESquadCoverAnimAction NewAction);

	// Single place where the idle pose changes, so the graph-facing cover branch can never disagree with it.
	void SetIdleAnimationPose(ESquadIdleAnimationPose NewIdlePose);

	// Called whenever the idle pose or the aiming flag changes; both decide which cover branch the graph plays.
	void RefreshCoverGraphPose();

	/** @return Aim assets of the cover pose the unit is aiming from right now; nullptr in any other pose. */
	const FSquadUnitCoverAimAssets* GetActiveCoverAimAssets() const;

	/**
	 * @brief Picks the fire montage for the current pose, preferring one authored for the active cover pose.
	 * @param bIsSingleFire Single shot or burst variant.
	 * @return Cover fire montage when aiming from cover and one is assigned, otherwise the weapon's regular one.
	 */
	UAnimMontage* SelectFireMontage(bool bIsSingleFire);

	// Assets of the cover pose that is active right now; nullptr when that pose does not use the asset.
	UAnimSequence* ResolveCoverIdlePose() const;
	UAimOffsetBlendSpace* ResolveCoverAimOffset() const;
	UAnimSequence* ResolveCoverAimBaseSequence() const;

	/**
	 * @brief Guards against an aim offset sample being assigned as the pose the aim offset is applied to.
	 * Such an additive clip played as a pose scales every bone to zero, which makes the soldier vanish.
	 * @param ConfiguredBaseSequence Base sequence as set up on the animation Blueprint.
	 * @return The clip itself, the full pose it was made additive against, or nullptr when neither is usable.
	 */
	UAnimSequence* GetUsableCoverAimBaseSequence(UAnimSequence* ConfiguredBaseSequence) const;

	UPROPERTY(Transient)
	FSquadUnitCoverGraphAssets M_CoverGraphAssets;
	void EnterExposedCoverPose();
	void EnterProtectedCoverPose();
	UAnimMontage* GetCoverEnterMontage(ESquadIdleAnimationPose CoverPose) const;
	const FSquadUnitStandingCoverAnimationSet* FindStandingCoverAnimationSet(ESquadIdleAnimationPose CoverPose) const;
	void ClearCoverAnimationRuntime();
	void LogMissingCoverAnimationAssets(ESquadIdleAnimationPose CoverPose) const;

	// Lists what every cover and regular aim offset is built from, to tell a working pair from a broken one.
	void LogCoverAimAssetSetup() const;

	/** Reports what each cover montage of this pose moves the capsule by, as the starting point for tuning offsets. */
	void LogCoverMontageRootMotion(ESquadIdleAnimationPose CoverPose) const;
	void LogCoverMontageRootMotion(const UAnimMontage* Montage, const TCHAR* MontageRole) const;

	const FSquadUnitStandingCoverAnimationSet* GetStandingCoverAnimationSet() const;
	ESquadIdleAnimationPose GetProtectedStandingCoverPose() const;
	ESquadIdleAnimationPose GetStandingPeekPose() const;

	// True while the unit holds a cover pose in which the crouched reload makes sense.
	bool GetIsInCoverReloadPosition() const;

	/**
	 * @brief Plays the crouched cover reload for the time the weapon's reload still has to run.
	 * @param RemainingReloadSeconds Time left of the reload; the montage is scaled to it.
	 */
	void PlayCoverReloadMontage(float RemainingReloadSeconds);

	// Starts the reload that waited for a cover transition, if enough of it is left to be worth showing.
	void TryPlayPendingCoverReload();
	void StopCoverReloadMontage();

	// True for the poses a unit fires from after leaving its protected pose: both standing peeks and the trench.
	static bool GetIsPeekPose(ESquadIdleAnimationPose CoverPose);

	// True for crouch and prone cover, which aim and fire from their protected pose.
	static bool GetIsFireInPlacePose(ESquadIdleAnimationPose CoverPose);

	/**
	 * @brief Finds the animation set of a cover pose that fires from where it is.
	 * @param CoverPose Crouch or prone cover; any other pose has no such set.
	 * @return The prone set once its clips are assigned, the crouch set until then; nullptr for other poses.
	 */
	const FSquadUnitCrouchCoverAnimationSet* FindFireInPlaceCoverAnimationSet(ESquadIdleAnimationPose CoverPose) const;

	// The reload clip for the cover pose the unit is in; nullptr when none is assigned.
	UAnimMontage* GetCoverReloadMontage() const;
	static bool GetIsTrenchPose(ESquadIdleAnimationPose CoverPose);

	// ----- Team Weapon Crew Animations -----

	/** Plays the loop montage and binds the loop-ended delegate so the code can re-play it on its natural end. */
	void PlayTeamWeaponCrewLoopMontage(UAnimMontage* LoopMontage, const float PlayRate);
	void OnTeamWeaponCrewLoopMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnTeamWeaponCrewReactBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void OnTeamWeaponCrewTransitionMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnDeathMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	/** Stops whichever crew montage is playing and clears the crew runtime, without touching other montages. */
	void ClearTeamWeaponCrewAnimationRuntime(const bool bStopPlayingMontages);

	/**
	 * @brief Computes the play rate that makes the reaction montage end exactly when the reload finishes.
	 * @param ReactMontage Montage that will be played; its asset RateScale is compensated for.
	 * @param ReloadTime Flux adjusted reload duration in seconds.
	 * @return Reload synced rate multiplied with the designer play rate of the active entry.
	 */
	float GetTeamWeaponCrewReactPlayRate(const UAnimMontage* ReactMontage, const float ReloadTime) const;

	UPROPERTY()
	FSquadUnitTeamWeaponCrewAnimRuntime M_TeamWeaponCrewAnimRuntime;

	// Dedicated delegates; M_MontageEndedDelegate is rebound by StartMontage and must not be shared.
	FOnMontageEnded M_TeamWeaponCrewLoopMontageEndedDelegate;
	FOnMontageBlendingOutStarted M_TeamWeaponCrewReactBlendingOutDelegate;
	FOnMontageEnded M_TeamWeaponCrewTransitionMontageEndedDelegate;
	FOnMontageEnded M_DeathMontageEndedDelegate;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_ActiveParachuteMontage = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_ActiveMarchMontage = nullptr;

	// True while the unit is in the march state, also while it jogs because it is driven faster than the march cycle.
	bool bM_MarchAnimationRequested = false;

	// The walk loop of the current march state: MarchMontage, or the override it was started with (carry walk).
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_RequestedMarchMontage = nullptr;

	float M_RequestedMarchNaturalSpeed = 190.0f;

	// Keeps the marching feet planted: the montage rate follows the current ground speed up to MaxMarchPlayRate; above
	// that the montage blends out into the regular jog locomotion and comes back when the unit slows down.
	void UpdateMarchPlayRate();
	// Plays the walk montage looping its first section and makes it the active march montage.
	bool TryStartWalkLoop(UAnimMontage* WalkMontage);
	FOnSquadUnitDeathMontageFinished M_DeathMontageCompletionDelegate;

	UPROPERTY(Transient)
	FSquadUnitCoverAnimRuntime M_CoverAnimRuntime;

	FOnMontageEnded M_CoverMontageEndedDelegate;

	// The approach move that is playing; for a plain sequence this is the montage the engine wrapped it in.
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_ActiveApproachMontage = nullptr;

	int32 M_ActiveApproachMoveIndex = INDEX_NONE;

	/**
	 * @brief Sums what an approach move still moves the capsule by from one point of the clip to its end.
	 * @param MoveIndex Index into CoverAnimations.ApproachMoves.
	 * @param StartClipTime Position in the clip to start from; zero for the whole move.
	 * @return Travel in the unit's own frame, without the stretch that is lost to the blend out.
	 */
	FVector GetCoverApproachMoveTravelFrom(int32 MoveIndex, float StartClipTime) const;

	FOnMontageEnded M_ApproachMontageEndedDelegate;
	void OnApproachMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	// The spray animation that is playing, and the stance the soldier wants to keep spraying in.
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_ActiveSprayMontage = nullptr;

	ESquadCoverSprayStance M_WantedSprayStance = ESquadCoverSprayStance::None;

	FOnMontageEnded M_SprayMontageEndedDelegate;
	const TArray<TObjectPtr<UAnimSequenceBase>>& GetCoverSprayAnimations(ESquadCoverSprayStance Stance) const;
	bool GetCanStartCoverSpray() const;
	void PlayRandomCoverSpray();

	// Without the loop the montage blends out to the cover pose after every play, which reads as ducking between
	// bursts; looped, the soldier sprays until SetCoverSpray stops him or another montage cuts in.
	void LoopActiveSprayMontage();

	/**
	 * @brief Plays a spray sequence through the montage every soldier of the world shares for it.
	 * @param SprayAnimation One of the spray animations that is a plain sequence.
	 * @return The montage that is playing, or null when it could not be played.
	 */
	UAnimMontage* PlaySharedSprayMontage(UAnimSequenceBase& SprayAnimation);
	void StopCoverSprayMontage();
	void OnSprayMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	/**
	 * @brief Plays a plain sequence on a slot through the montage every soldier of the world shares for it,
	 * so looping animations do not create a montage object every time they start.
	 * @param Animation Sequence to play.
	 * @param SlotName Slot of the AnimGraph to play it on.
	 * @param BlendSeconds Blend in and out time of the montage.
	 * @return The montage that is playing, or null when it could not be played.
	 */
	UAnimMontage* PlaySharedSlotMontage(UAnimSequenceBase& Animation, FName SlotName, float BlendSeconds);

	// ----- Medic Heal Animations -----

	// The heal animation that is playing, and the stance the medic wants to keep healing in.
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> M_ActiveHealMontage = nullptr;

	ESquadMedicHealStance M_WantedHealStance = ESquadMedicHealStance::None;

	FOnMontageEnded M_HealMontageEndedDelegate;
	const TArray<TObjectPtr<UAnimSequenceBase>>& GetMedicHealAnimations(ESquadMedicHealStance Stance) const;
	void PlayRandomMedicHeal();
	void StopMedicHealMontage();
	void OnMedicHealMontageEnded(UAnimMontage* Montage, bool bInterrupted);
};
