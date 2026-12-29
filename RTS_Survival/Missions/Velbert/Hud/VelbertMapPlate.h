// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudModel.h"

#include "VelbertMapPlate.generated.h"

class UButton;
class UImage;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UWorldBuilderButton;

/** A text that takes the room and one at the right end of the same line. */
USTRUCT()
struct FVelbertPlateLine
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWidget> Line = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> Left = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> Right = nullptr;
};

USTRUCT()
struct FVelbertPlateButtonWidgets
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWorldBuilderButton> Button = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> Label = nullptr;
};

/** One dummy hall of the lie. */
USTRUCT()
struct FVelbertDummyWidgets
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UImage> Mark = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> State = nullptr;
};

/**
 * @brief The control panel of the Velbert mission in the tactical map, in one frame above the mission cards: workshop, next
 * tank, lie, next plane, next salvo, bridge and column. The battlefield view shows none of it. Built in code; Show only changes
 * texts, colours and what is visible.
 */
UCLASS()
class UVelbertMapPlate : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @param Press What a button does; the owner knows the state. */
	void InitPress(TFunction<void(EVelbertPlateButton)> Press) { M_Press = MoveTemp(Press); }
	void Show(const FVelbertHudModel& Model);

	// ----- For the tests -----

	/** @return All words the player can read on the plate now, in order. */
	FString ReadAloud() const;
	/** @return The button, or null when the player cannot press it now. */
	UButton* FindButton(EVelbertPlateButton Button) const;

protected:
	virtual void NativeOnInitialized() override;

private:
	// ----- Building -----
	void BuildFrame(UPanelWidget& Layers) const;
	void BuildEnd(UPanelWidget& Column);
	void BuildWorkshop(UPanelWidget& Column);
	void BuildRepair(UPanelWidget& Block);
	void BuildLie(UPanelWidget& Column);
	void BuildDummies(UPanelWidget& Block);
	void BuildFlight(UPanelWidget& Column);
	void BuildBridge(UPanelWidget& Column);
	UTextBlock* MakeText(int32 Size, const FLinearColor& Colour, bool bIsBold = true) const;
	/** @brief A small text over the whole width that wraps when it is long. */
	UTextBlock* AddNote(UPanelWidget& Block) const;
	FVelbertPlateLine AddLine(UPanelWidget& Block, int32 Size, float GapAbove) const;
	UVerticalBox* AddBlock(UPanelWidget& Column) const;
	void AddSpaced(UPanelWidget& Column, UWidget& Widget, float GapAbove) const;
	void AddButton(UPanelWidget& Block, EVelbertPlateButton Button);

	// ----- Showing -----
	bool GetIsValidPlate() const;
	void ShowEnd(const FVelbertHudModel& Model);
	void ShowWorkshop(const FVelbertWorkshopRow& Row);
	void ShowRepair(const FVelbertRepairRow& Row);
	void ShowLie(const FVelbertLieRow& Row);
	void ShowDummies(const FVelbertLieRow& Row);
	void ShowFlight(const FVelbertFlightRow& Row);
	void ShowSalvo(const FVelbertSalvoRow& Row);
	void ShowBridge(const FVelbertBridgeRow& Row);
	/** @param bIsOn The switch behind it is on; it then looks chosen. */
	void ShowButton(EVelbertPlateButton Button, const FText& Label, bool bCanPress, bool bIsOn = false);
	void HideButton(EVelbertPlateButton Button);

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_EndBox = nullptr;
	UPROPERTY()
	FVelbertPlateLine M_EndLine;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_EndNote = nullptr;

	UPROPERTY()
	FVelbertPlateLine M_WorkshopLine;
	UPROPERTY()
	FVelbertPlateLine M_MillsLine;
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_RepairBox = nullptr;
	UPROPERTY()
	FVelbertPlateLine M_RepairLine;
	UPROPERTY()
	TObjectPtr<UProgressBar> M_RepairBar = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_RepairNote = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_BlackoutNote = nullptr;
	// In place of the switches until the control bunker is ours.
	UPROPERTY()
	TObjectPtr<UTextBlock> M_NoPanelNote = nullptr;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_LieBox = nullptr;
	UPROPERTY()
	FVelbertPlateLine M_LieLine;
	UPROPERTY()
	TArray<FVelbertDummyWidgets> M_Dummies;
	UPROPERTY()
	FVelbertPlateLine M_ConvictionLine;
	UPROPERTY()
	TObjectPtr<UProgressBar> M_ConvictionBar = nullptr;
	UPROPERTY()
	FVelbertPlateLine M_RingLine;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_DummyPrice = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_RaiseNote = nullptr;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_FlightBox = nullptr;
	UPROPERTY()
	FVelbertPlateLine M_FlightLine;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_CourseNote = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_ForecastNote = nullptr;
	UPROPERTY()
	FVelbertPlateLine M_SalvoLine;

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_BridgeBox = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_BridgePrice = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_BridgeNote = nullptr;

	// By EVelbertPlateButton.
	UPROPERTY()
	TArray<FVelbertPlateButtonWidgets> M_Buttons;

	TFunction<void(EVelbertPlateButton)> M_Press;
	TOptional<FVelbertHudModel> M_Shown;
};
