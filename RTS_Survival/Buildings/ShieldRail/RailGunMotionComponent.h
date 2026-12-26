// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "RailGunMotionComponent.generated.h"

/** What a track moves, always counted from where the part stands in the Blueprint. */
UENUM(BlueprintType)
enum class ERailGunMotionAxis : uint8
{
	X,
	Y,
	Z,
	Yaw,
	Pitch,
	Roll,
	// 1 shows the part and what hangs on it, 0 hides it.
	Visible,
	// Times its length along Z, for ropes.
	Stretch
};

/** One moving part of a gun. */
USTRUCT(BlueprintType)
struct FRailGunMotionTrack
{
	GENERATED_BODY()

	// Tag of the component, on the turret or on the building that carries it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion")
	FName Part = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion")
	ERailGunMotionAxis Axis = ERailGunMotionAxis::Z;

	// X = share of the motion from 0 to 1, going up. Y = the value there. Moves start and stop softly at every key.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion")
	TArray<FVector2D> Keys;
};

/** Parts that move together. */
USTRUCT(BlueprintType)
struct FRailGunMotion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion")
	FName Name = NAME_None;

	// Its length when Play gets none.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion", meta = (ClampMin = "0.05"))
	float Seconds = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion")
	TArray<FRailGunMotionTrack> Tracks;
};

/**
 * @brief Moves the separate meshes of a heavy rail gun: its arm, cranes and rounds. Goes on the turret Blueprint; the
 * parts are found by their tags. A part stays where its last motion left it, so an empty gun looks empty until it is loaded.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URailGunMotionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URailGunMotionComponent();

	/**
	 * @brief Starts a motion; one that runs is stopped where it is, and its parts go over softly.
	 * @param Motion Name of the motion.
	 * @param Seconds How long it takes, such as the reload time of the weapon; 0 for its own length.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rail Gun Motion")
	void Play(FName Motion, float Seconds = 0.f);

	/** @return The value of a track at a share of its motion. */
	static float Sample(const TArray<FVector2D>& Keys, float Share, bool bIsStep);

	const TArray<FRailGunMotion>& GetMotions() const { return Motions; }

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rail Gun Motion")
	TArray<FRailGunMotion> Motions;

private:
	/** A part with its place in the Blueprint and what the motions made of it. */
	struct FPart
	{
		TWeakObjectPtr<USceneComponent> Component;
		FTransform Rest;
		TMap<ERailGunMotionAxis, float> Values;
	};

	TMap<FName, FPart> M_Parts;
	// The values of the parts when the running motion started, one per track.
	TArray<float> M_StartValues;
	const FRailGunMotion* M_Running = nullptr;
	float M_Age = 0.f;
	float M_Seconds = 1.f;

	FPart* FindPart(FName Tag);
	void Apply(const FPart& Part) const;
};
