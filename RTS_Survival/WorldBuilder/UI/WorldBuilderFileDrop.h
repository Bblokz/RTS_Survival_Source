// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/ContentWidget.h"

#include "WorldBuilderFileDrop.generated.h"

class SWorldBuilderFileDrop;

/** @brief A widget around others that takes files which the player drags out of a folder of Windows. The mouse goes to what is in it. */
UCLASS()
class UWorldBuilderFileDrop : public UContentWidget
{
	GENERATED_BODY()

public:
	/** @return Whether these files may be dropped here now. Asked while the mouse moves. */
	TFunction<bool(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition)> CanDrop;
	/** The files are over this widget. */
	TFunction<void(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition)> OnHover;
	/** They left it, or were dropped. */
	TFunction<void()> OnLeave;
	TFunction<void(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition)> OnDrop;

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void OnSlotAdded(UPanelSlot* InSlot) override;
	virtual void OnSlotRemoved(UPanelSlot* InSlot) override;

private:
	TSharedPtr<SWorldBuilderFileDrop> M_Drop;
};
