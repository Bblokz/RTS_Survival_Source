// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Behaviours/UI/BehaviourUIData.h"
#include "W_Behaviour.generated.h"

struct FBehaviourUIData;
class UButton;
class UImage;
class UTexture2D;
class UW_BehaviourContainer;
class UBehaviourButtonSettings;
class UBehaviourIconStyleDataAsset;
struct FBehaviourIconWidgetStyle;
struct FSlateBrush;

/**
 * @brief Widget representing a single behaviour entry in the behaviour container.
 */
UCLASS(meta=(DisableNativeTick))
class UW_Behaviour : public UUserWidget
{
        GENERATED_BODY()

public:
        void InitBehaviourWidget(UW_BehaviourContainer* InBehaviourContainer);
        void SetupBehaviourWidget(const FBehaviourUIData& InBehaviourUIData);

protected:
        UPROPERTY(meta = (BindWidget))
        TObjectPtr<UImage> BehaviourImage;

        UPROPERTY(meta = (BindWidget))
        TObjectPtr<UButton> BehaviourButton;

private:
        UPROPERTY()
        TWeakObjectPtr<UW_BehaviourContainer> M_BehaviourContainer;

        UPROPERTY()
        FBehaviourUIData M_BehaviourUIData;

        UPROPERTY()
        TObjectPtr<UTexture2D> M_AppliedIconTexture = nullptr;

        bool GetIsValidBehaviourContainer() const;
        bool GetIsValidBehaviourButton() const;
        bool GetIsValidBehaviourImage() const;
        static bool GetIsValidBehaviourButtonSettings(const UBehaviourButtonSettings* BehaviourButtonSettings);
        static bool GetIsValidBehaviourIconStyleDataAsset(
                const UBehaviourIconStyleDataAsset* BehaviourIconStyleDataAsset);

        static const UBehaviourButtonSettings* GetBehaviourButtonSettings();

        void ApplyBehaviourIcon();
        const FBehaviourIconWidgetStyle* GetBehaviourIconWidgetStyle(
                const UBehaviourIconStyleDataAsset* BehaviourIconStyleDataAsset) const;
        bool ApplyBehaviourIconTexture(const FBehaviourIconWidgetStyle& BehaviourIconWidgetStyle);
        void ClearBehaviourIconBrush();

        UFUNCTION()
        void OnHoveredButton();

        UFUNCTION()
        void OnUnHoverButton();
};
