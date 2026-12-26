// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawHudModel.h"

#include "WarsawMapPlate.generated.h"

class UButton;
class UImage;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UWorldBuilderButton;

/** What the buttons of the plate do; the owner sets them. */
struct FWarsawPlateActions
{
	TFunction<void(EWarsawPocket)> Look;
	TFunction<void(int32, EWarsawPocket)> SendTruck;
};

USTRUCT()
struct FWarsawPocketWidgets
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTextBlock> Name = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> Progress = nullptr;
	UPROPERTY()
	TObjectPtr<UProgressBar> Food = nullptr;
	// What the pocket gives, or what is wrong there.
	UPROPERTY()
	TObjectPtr<UTextBlock> Note = nullptr;
};

/** One captured truck: where it drives, and a button for every pocket. */
USTRUCT()
struct FWarsawTruckWidgets
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWidget> Row = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> Name = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> State = nullptr;
	UPROPERTY()
	TObjectPtr<UWorldBuilderButton> Buttons[FWarsawState::PocketCount];
	UPROPERTY()
	TObjectPtr<UTextBlock> Labels[FWarsawState::PocketCount];
	int32 Number = 0;
};

USTRUCT()
struct FWarsawSiloWidgets
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UImage> Mark = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> State = nullptr;
};

/**
 * @brief The Warsaw mission in the tactical map, in one frame above the mission cards: pockets, captured trucks, convoys, late
 * division and vault. The battlefield view shows none of it. Built in code; Show only changes texts, colours and what is
 * visible.
 */
UCLASS()
class UWarsawMapPlate : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitActions(FWarsawPlateActions Actions) { M_Actions = MoveTemp(Actions); }
	void Show(const FWarsawHudModel& Model);

	// ----- For the tests -----

	/** @return All words the player can read on the plate now, in order. */
	FString ReadAloud() const;
	/** @return The button that sends this truck to this pocket; null when the player cannot press it now. */
	UButton* FindTruckButton(int32 TruckNumber, EWarsawPocket Pocket) const;

protected:
	virtual void NativeOnInitialized() override;

private:
	void BuildFrame(UPanelWidget& Layers) const;
	UTextBlock* MakeText(int32 Size, const FLinearColor& Colour, bool bIsBold = true) const;
	/** @brief A line with a text that takes the room and one at its right end. @return The line. */
	UWidget* MakeLine(TObjectPtr<UTextBlock>& OutLeft, TObjectPtr<UTextBlock>& OutRight, int32 Size) const;
	void AddSpaced(UPanelWidget& Column, UWidget& Widget, float GapAbove) const;
	void BuildPocket(int32 Index);
	void BuildTruck();
	UWidget* BuildTruckButton(FWarsawTruckWidgets& Widgets, int32 RowIndex, int32 PocketIndex) const;
	void BuildVault(UPanelWidget& Column);

	bool GetIsValidPlate() const;
	void ShowPocket(const FWarsawPocketRow& Row);
	void ShowTrucks(const FWarsawHudModel& Model);
	void ShowTruck(FWarsawTruckWidgets& Widgets, const FWarsawTruckRow& Truck, const FWarsawHudModel& Model) const;
	void ShowConvoys(const FWarsawHudModel& Model);
	void ShowVault(const FWarsawHudModel& Model);

	UPROPERTY()
	TObjectPtr<UVerticalBox> M_PocketBox = nullptr;
	UPROPERTY()
	FWarsawPocketWidgets M_Pockets[FWarsawState::PocketCount];
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_TruckBox = nullptr;
	// One per truck shown so far; the rest are collapsed.
	UPROPERTY()
	TArray<FWarsawTruckWidgets> M_Trucks;
	UPROPERTY()
	TObjectPtr<UWidget> M_ConvoyLine = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_ConvoyText = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_ConvoysLeft = nullptr;
	UPROPERTY()
	TObjectPtr<UWidget> M_DivisionLine = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_DivisionText = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_DivisionTime = nullptr;
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_VaultBox = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_VaultTitle = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_VaultTime = nullptr;
	UPROPERTY()
	TObjectPtr<UProgressBar> M_VaultBar = nullptr;
	UPROPERTY()
	FWarsawSiloWidgets M_Silos[FWarsawState::SiloCount];

	FWarsawPlateActions M_Actions;
	TOptional<FWarsawHudModel> M_Shown;
};
