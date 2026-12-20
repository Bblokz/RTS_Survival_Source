#pragma once

#include "Blueprint/UserWidget.h"
#include "../../Missions/Journal/CoopMissionJournal.h"
#include "CoopHudOverlay.generated.h"

class UImage;
class UTexture2D;

/** @brief Project local icons as the camera moves and offer the LAN exit after the final sample. */
UCLASS()
class UCoopHudOverlay : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Keep the same world icon while an addressed unit moves.
	 * @param Id Journal marker or transient ping key.
	 * @param Location Latest authorized world point.
	 * @param Texture Minimap art shared by both views.
	 */
	void SetIcon(uint32 Id, const FVector& Location, UTexture2D* Texture);
	void MoveIcon(uint32 Id, const FVector& Location);
	void RemoveIcon(uint32 Id);
	void SetSubtitle(const FText& Subtitle);
	void ShowResult(ECoopResult Result);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
	UPROPERTY()
	TMap<uint32, TObjectPtr<UImage>> M_Images;

	TMap<uint32, FVector> M_Locations;

	UFUNCTION()
	void BackToMenu();
};
