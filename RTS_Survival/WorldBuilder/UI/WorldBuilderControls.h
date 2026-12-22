// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/Slider.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"

#include "WorldBuilderControls.generated.h"

class UHorizontalBox;
class UPanelWidget;
class UTextBlock;
class UTexture2D;

/** A button that runs a function; it never takes the keyboard from the camera. */
UCLASS()
class UWorldBuilderButton : public UButton
{
	GENERATED_BODY()

public:
	UWorldBuilderButton(const FObjectInitializer& ObjectInitializer);

	void InitAction(TFunction<void()> Action);

private:
	UFUNCTION()
	void HandleClicked();

	TFunction<void()> M_Action;
};

/**
 * @brief A button around a picture. Only its frame and the tint of the picture show its state; the look can change while
 * the button stays, so an open tooltip stays too.
 */
UCLASS()
class UWorldBuilderPictureButton : public UWorldBuilderButton
{
	GENERATED_BODY()

public:
	/** @param bHasFrame Draws a rim at rest too; the toolbar has none. */
	void InitLook(bool bHasFrame);
	void ShowState(bool bIsActive, bool bCanClick);

private:
	UFUNCTION()
	void HandleHovered();

	UFUNCTION()
	void HandleUnhovered();

	UFUNCTION()
	void HandlePressed();

	UFUNCTION()
	void HandleReleased();

	bool bM_HasFrame = false;
	bool bM_IsActive = false;
};

/** A slider with its value written next to it. */
UCLASS()
class UWorldBuilderSlider : public USlider
{
	GENERATED_BODY()

public:
	/**
	 * @param ValueText Shows the value.
	 * @param Format Turns a value into its text.
	 * @param Action Runs on every change; the flag is true once the player lets go.
	 */
	void InitAction(UTextBlock* ValueText, TFunction<FText(float)> Format, TFunction<void(float, bool)> Action);

private:
	UFUNCTION()
	void HandleChanged(float NewValue);

	UFUNCTION()
	void HandleReleased();

	UPROPERTY()
	TObjectPtr<UTextBlock> M_ValueText = nullptr;

	TFunction<FText(float)> M_Format;
	TFunction<void(float, bool)> M_Action;
};

/** A text field that runs a function on every change. */
UCLASS()
class UWorldBuilderField : public UEditableTextBox
{
	GENERATED_BODY()

public:
	void InitAction(int32 MaxLength, TFunction<void(const FText&)> Changed, TFunction<void()> Committed);

private:
	UFUNCTION()
	void HandleChanged(const FText& NewText);

	UFUNCTION()
	void HandleCommitted(const FText& NewText, ETextCommit::Type CommitMethod);

	int32 M_MaxLength = 0;
	TFunction<void(const FText&)> M_Changed;
	TFunction<void()> M_Committed;
};

/** A field for text of several lines that runs a function on every change. */
UCLASS()
class UWorldBuilderTextArea : public UMultiLineEditableTextBox
{
	GENERATED_BODY()

public:
	void InitAction(int32 MaxLength, TFunction<void(const FText&)> Changed, TFunction<void()> Committed);

private:
	UFUNCTION()
	void HandleChanged(const FText& NewText);

	UFUNCTION()
	void HandleCommitted(const FText& NewText, ETextCommit::Type CommitMethod);

	int32 M_MaxLength = 0;
	TFunction<void(const FText&)> M_Changed;
	TFunction<void()> M_Committed;
};

/** What a slider row needs. */
struct FWorldBuilderSliderSetup
{
	FText Label;
	float Min = 0.f;
	float Max = 1.f;
	float Value = 0.f;
	TFunction<FText(float)> Format;
	TFunction<void(float, bool)> Action;
};

/** Builds the builder's controls in the steel look of the lobbies. */
struct FWorldBuilderParts
{
	UWidgetTree& Tree;
	const FRTSSteelSkin& Skin;

	FRTSSteelParts Steel() const { return FRTSSteelParts{Tree, Skin}; }

	/** @param bActive Draws the button as the chosen one of its group. */
	UWorldBuilderButton* MakeButton(const FText& Label, bool bActive, TFunction<void()> Action, bool bEnabled = true) const;
	/** A picture with a name under it. */
	UWorldBuilderButton* MakeTile(const FText& Label, UTexture2D* Picture, float PictureSize, bool bActive,
	                              TFunction<void()> Action, int32 NameLines = 3) const;
	/** A picture alone; the tooltip names it. */
	UWorldBuilderPictureButton* MakePictureButton(const FText& Tooltip, UTexture2D* Picture, bool bHasFrame,
	                                              TFunction<void()> Action, UTextBlock** OutTip = nullptr) const;
	/** One tool of a panel: a picture with its name on one line. */
	UWorldBuilderButton* MakeToolTile(const FText& Label, UTexture2D* Picture, bool bActive, TFunction<void()> Action) const;
	/** A steel button with a small picture left of its text. */
	UWorldBuilderButton* MakePictureTextButton(const FText& Label, UTexture2D* Picture, bool bActive,
	                                           TFunction<void()> Action) const;
	/** A small framed button for one sign, such as + or -. */
	UWorldBuilderButton* MakeSignButton(const FText& Sign, const FText& Tooltip, TFunction<void()> Action,
	                                    bool bActive = false) const;
	static constexpr float SignButtonHeight = 34.f;
	/** Looks like the dropdowns of the lobbies. */
	UWorldBuilderButton* MakeDropdown(const FText& Label, TFunction<void()> Action) const;
	/**
	 * @brief Slate's own tooltips are too small to read in the game, so this uses a plate with the font of the panels.
	 * @return The text of the tooltip, for a tooltip that changes.
	 */
	UTextBlock* AddTip(UWidget& Owner, const FText& Text) const;
	UWidget* MakeSized(UWidget& Content, float Width, float Height) const;
	UWorldBuilderField* MakeField(const FText& Text) const;
	/** @param Hint Shown while there is no text. */
	UWorldBuilderTextArea* MakeTextArea(const FText& Text, const FText& Hint) const;

	void AddHeading(UPanelWidget& Parent, const FText& Text) const;
	void AddNote(UPanelWidget& Parent, const FText& Text, bool bWarning = false) const;
	void AddSlider(UPanelWidget& Parent, const FWorldBuilderSliderSetup& Setup) const;
	void AddCheck(UPanelWidget& Parent, const FText& Label, bool bIsOn, TFunction<void()> Toggle) const;
	/** Buttons beside each other that share the width. */
	void AddButtonRow(UPanelWidget& Parent, const TArray<UWorldBuilderButton*>& Buttons) const;
	void AddSpaced(UPanelWidget& Parent, UWidget& Child, float Top) const;
};
