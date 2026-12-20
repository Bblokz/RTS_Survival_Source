#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwayTakeOffCinematic.h"
#include "CoopFilmCatalogue.generated.h"

class USoundBase;
class UW_HoldToSkip;

/** @brief Put the shared vote count and current subtitle on the co-op letterbox layer.
 * TakeScreen and ReleaseScreen bracket the local HUD takeover. The viewer owns portrait queue
 * and audio policy. Present refreshes both the vote count and the current line.
 */
UCLASS(Abstract, Blueprintable)
class UCoopFilmOverlay : public UUserWidget
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintNativeEvent)
	void Present(int32 Votes, const FText& Subtitle);
	virtual void Present_Implementation(int32 Votes, const FText& Subtitle)
	{
	}
	UFUNCTION(BlueprintNativeEvent)
	void TakeScreen();
	virtual void TakeScreen_Implementation()
	{
	}
	UFUNCTION(BlueprintNativeEvent)
	void ReleaseScreen();
	virtual void ReleaseScreen_Implementation()
	{
	}
};

USTRUCT()
struct FCoopFilmShot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	int32 DurationMs = 0;
	UPROPERTY(EditAnywhere)
	FTransform From;
	UPROPERTY(EditAnywhere)
	FTransform To;
	UPROPERTY(EditAnywhere)
	float Fov = 60;
	UPROPERTY(EditAnywhere)
	FText Subtitle;
	UPROPERTY(EditAnywhere)
	int32 LineMs = 0;
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<USoundBase> Audio;
	UPROPERTY(EditAnywhere)
	FVector RevealCentre = FVector::ZeroVector;
	UPROPERTY(EditAnywhere)
	float RevealRadius = 0;
};

USTRUCT()
struct FCoopFilmCut
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	TArray<FCoopFilmShot> Shots;

	int64 Duration() const;
	int32 Segment(int64 Offset, int64& Local) const;
	bool Ready() const;
};

/** @brief Preload on both machines so a late viewer can seek straight into one shot. */
UCLASS()
class UCoopFilmCatalogue final : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere)
	FCoopFilmCut Opening;
	UPROPERTY(EditAnywhere)
	FCoopFilmCut Reichstag;
	UPROPERTY(EditAnywhere)
	FCoopFilmCut Sturmovik;
	UPROPERTY(EditAnywhere)
	TSoftClassPtr<UW_HoldToSkip> Hold;
	UPROPERTY(EditAnywhere)
	TSoftClassPtr<UCoopFilmOverlay> Overlay;
	UPROPERTY(EditAnywhere)
	FEnemyRunwayTakeOffCinematicSettings Camera;
	UPROPERTY(EditAnywhere)
	FAircraftRunwayTakeOffRoute Runway;
	// Positions on the P2 predicted path, equally spaced over the takeoff shot from 60 m remaining.
	UPROPERTY(EditAnywhere)
	TArray<FVector> Trajectory;

	bool Ready() const;
	const FCoopFilmCut& Cut(uint8 Cue) const;
	FTransform RunwayPose(float Alpha, TOptional<FVector> Subject) const;
};
