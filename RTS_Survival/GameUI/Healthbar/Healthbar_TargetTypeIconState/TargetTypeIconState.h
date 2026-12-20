#pragma once

#include "CoreMinimal.h"

#include "TargetTypeIconState.generated.h"

class UTexture2D;
enum class ETargetTypeIcon : uint8;
class UImage;

USTRUCT(BlueprintType)
struct FTargetTypeIconBrushes
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UTexture2D> PlayerBrush = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UTexture2D> EnemyBrush = nullptr;
};

USTRUCT(Blueprintable)
struct FTargetTypeIconState
{
	GENERATED_BODY()

	bool GetImplementsTargetTypeIcon() const;

	/** @brief Health bars use pre-coloured artwork while other displays retain the seat tint.
	 * @param OwningPlayer Current owner of the displayed unit.
	 * @param NewTargetTypeIcon Armour category or None to collapse the icon.
	 * @param ActorContext Supplies the current match world.
	 * @param AuthoredTint Original health image tint, absent for other displays.
	 */
	void SetNewTargetTypeIcon(int8 OwningPlayer, ETargetTypeIcon NewTargetTypeIcon, const AActor* ActorContext,
		const TOptional<FLinearColor>& AuthoredTint = TOptional<FLinearColor>());

	UPROPERTY(Transient)
	TWeakObjectPtr<UImage> TargetTypeIconImage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TMap<ETargetTypeIcon, FTargetTypeIconBrushes> TypeToBrush;

private:
	bool GetIsValidTargetTypeIconImage() const;
	bool IsTypeContainedAndValid(const ETargetTypeIcon Type, const AActor* ActorContext);
};
