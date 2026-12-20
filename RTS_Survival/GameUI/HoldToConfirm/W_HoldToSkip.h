#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "W_HoldToSkip.generated.h"

class UProgressBar;
class UTextBlock;
class IInputProcessor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnHoldCompleted);

USTRUCT()
struct FHoldToSkipRuntimeState
{
	GENERATED_BODY()

	float M_CurrentHoldTime = 0.0f;
	float M_CurrentHoldDelayTime = 0.0f;
	float M_DisplayProgress = 0.0f;
	float M_IdleBlinkElapsedTime = 0.0f;
	bool bM_IsHolding = false;
	bool bM_HasCompletedInCurrentHold = false;
};

/**
 * @brief Presents a hold-to-skip prompt that owns the Space key while it is on screen.
 * Missions show this during cinematic takeover so players can skip without reopening gameplay UI.
 * @note Space reaches it through a Slate input preprocessor, so it does not depend on keyboard focus (a mouse click or
 * another widget taking focus would otherwise silence Space).
 */
UCLASS()
class UW_HoldToSkip : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void NativeOnFocusLost(const FFocusEvent& InFocusEvent) override;

	UFUNCTION(BlueprintCallable, Category="Hold To Confirm")
	void StartHold();

	// Consecutive prompts can require a separate press for each skip.
	void RequireFreshPress()
	{
		bM_RequireFreshPress = true;
	}

	void HandleSpaceDown(const FKeyEvent& KeyEvent);

	UFUNCTION(BlueprintCallable, Category="Hold To Confirm")
	void StopHold();

	UFUNCTION(BlueprintCallable, Category="Hold To Confirm")
	void ResetProgress();

	/**
	 * @brief Keeps progress behavior stable when callers override the default hold duration.
	 * @param InDuration Target duration in seconds. Values <= 0 are clamped to a safe minimum.
	 */
	UFUNCTION(BlueprintCallable, Category="Hold To Confirm")
	void SetHoldDuration(float InDuration);

	UPROPERTY(BlueprintAssignable, Category="Hold To Confirm")
	FOnHoldCompleted OnHoldCompleted;

private:
	bool bM_RequireFreshPress = false;
	// Sees Space before any widget does, whatever has keyboard focus; registered while the prompt is constructed.
	TSharedPtr<IInputProcessor> M_InputProcessor;
	void RegisterInputProcessor();
	void UnregisterInputProcessor();

	bool GetIsValidProgressBar() const;
	void UpdateHoldProgress(const float InDeltaTime);
	void UpdateProgressBarVisual(const float InDeltaTime, const float InTargetProgress);
	void HandleHoldCompleted();
	float GetNormalizedProgress() const;
	void UpdateIdlePromptBlink(const float InDeltaTime);
	void SetPromptOpacity(const float InOpacity) const;

private:
	UPROPERTY(meta=(BindWidget), meta=(AllowPrivateAccess="true"), BlueprintReadOnly, Category="Hold To Confirm")
	TObjectPtr<UProgressBar> M_ProgressBar = nullptr;

	UPROPERTY(meta=(BindWidgetOptional), meta=(AllowPrivateAccess="true"), BlueprintReadOnly, Category="Hold To Confirm")
	TObjectPtr<UTextBlock> M_HoldPromptText = nullptr;

	UPROPERTY(EditDefaultsOnly, Category="Hold To Confirm", meta=(AllowPrivateAccess="true", ClampMin="0.01"))
	float M_HoldDuration = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Hold To Confirm", meta=(AllowPrivateAccess="true", ClampMin="0.0"))
	float M_HoldStartDelay = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="Hold To Confirm", meta=(AllowPrivateAccess="true", ClampMin="0.1"))
	float M_ProgressInterpSpeed = 12.0f;

	UPROPERTY(EditDefaultsOnly, Category="Hold To Confirm", meta=(AllowPrivateAccess="true"))
	FText M_DefaultPromptText = FText::FromString(TEXT("Hold Space to skip"));

	UPROPERTY(EditDefaultsOnly, Category="Hold To Confirm", meta=(AllowPrivateAccess="true", ClampMin="0.1"))
	float M_IdleBlinkFrequency = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category="Hold To Confirm", meta=(AllowPrivateAccess="true", ClampMin="0.0", ClampMax="1.0"))
	float M_IdleBlinkMinOpacity = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category="Hold To Confirm", meta=(AllowPrivateAccess="true", ClampMin="0.0", ClampMax="1.0"))
	float M_IdleBlinkMaxOpacity = 1.0f;

	// Runtime state grouped to keep hold progression and idle feedback values synchronized.
	UPROPERTY()
	FHoldToSkipRuntimeState M_HoldRuntimeState;
};
