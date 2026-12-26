// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UnitDescriptionContent.h"
#include "UnitDescriptionWeaponCycle.h"

#include "W_UnitDescriptionPanel.generated.h"

class UBorder;
class UGridPanel;
class UHorizontalBox;
class UImage;
class UPanelWidget;
class URichTextBlock;
class UTextBlock;
class UUniformGridPanel;
class UVerticalBox;

/** A stat row: pictogram, name and ten dots. */
USTRUCT()
struct FUnitDescriptionStatRow
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWidget> Row;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> Pips;
};

/** An icon with a frame around it: one weapon of the unit. */
USTRUCT()
struct FUnitDescriptionWeaponSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWidget> Slot;

	UPROPERTY()
	TObjectPtr<UBorder> Frame;

	UPROPERTY()
	TObjectPtr<UImage> Icon;
};

/** An icon with a line of text: an effect or an ability. */
USTRUCT()
struct FUnitDescriptionIconLine
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWidget> Line;

	UPROPERTY()
	TObjectPtr<UImage> Icon;

	UPROPERTY()
	TObjectPtr<UTextBlock> Text;
};

/**
 * @brief The body of the training, building expansion and info button descriptions: a framed block with the weapon
 * name, its stats and the icons of all weapons, below it health, armor, speed and the abilities, then lines with an icon
 * for everything else. Shows each weapon in turn while the player keeps hovering. Builds its own widgets; place it in
 * the description Blueprint and set the catalog. Design and numbers: Docs/UI/UnitDescriptions.md.
 */
UCLASS()
class UW_UnitDescriptionPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Shows what the player gets when he trains or builds this, starting at its main weapon.
	 * @return False when nothing is known about it; the panel is collapsed then, so the caller can show its old text.
	 */
	bool ShowTrainingOption(const FTrainingOption& TrainingOption);

	/** @brief The same for a unit on the map, with the weapons and health it has now. */
	bool ShowUnit(AActor& Unit, const FTrainingOption& TrainingOption);

	/** @brief Fills the panel; the two functions above and the tests use it. */
	bool ShowContent(const FUnitDescriptionContent& Content);

	const UUnitDescriptionCatalog* GetCatalog() const { return Catalog; }

	/** @return The weapon whose stats are shown; for tests. */
	const FUnitDescriptionWeaponCycle& GetWeaponCycle() const { return M_WeaponCycle; }

	/** @return The name drawn above the stats now; for tests. */
	FText GetShownWeaponName() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// DA_UnitDescriptions. A hard reference, so its icons are cooked and loaded with the HUD.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Description")
	TObjectPtr<UUnitDescriptionCatalog> Catalog;

private:
	void BuildWidgets();
	UWidget* BuildWeaponBlock();
	UWidget* BuildHullAndAbilities();
	UWidget* BuildPicturesBox();
	FUnitDescriptionStatRow BuildStatRow(UTexture2D* StatIcon, const FText& Name);
	FUnitDescriptionWeaponSlot BuildWeaponSlot();
	FUnitDescriptionIconLine BuildEffectLine();
	FUnitDescriptionIconLine BuildAbilityCard();
	UTextBlock* BuildText(int32 FontSize, const FLinearColor& Color);
	UBorder* BuildBorder(const FLinearColor& Color, const FMargin& Inset, UWidget* Content = nullptr);

	void FillWeapons(const TArray<FUnitDescriptionWeaponView>& Weapons);
	void FillAbilities(const TArray<FUnitAbilityEntry>& Abilities);
	void FillEffects(const TArray<FUnitDescriptionEffect>& Effects);
	void FillPictures(const FText& Caption, const TArray<TObjectPtr<UTexture2D>>& Pictures);

	/** Draws the weapon stats for the cycle's moment: at rest, or somewhere between two weapons. */
	void DrawShownWeapon() const;
	void DrawPips(const FUnitDescriptionStatRow& Row, int32 PreviousLevel, int32 Level, float FadeAlpha) const;
	void SetRowLevel(const FUnitDescriptionStatRow& Row, int32 Level) const;

	FUnitDescriptionWeaponCycle M_WeaponCycle;
	// The frame time a widget gets is cut short on slow frames, which would stretch the four seconds.
	double M_LastTickSeconds = 0.0;
	TArray<FUnitDescriptionWeaponView> M_Weapons;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> M_WeaponBlock;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> M_WeaponName;

	UPROPERTY(Transient)
	FUnitDescriptionStatRow M_DamageRow;

	UPROPERTY(Transient)
	FUnitDescriptionStatRow M_PenetrationRow;

	UPROPERTY(Transient)
	FUnitDescriptionStatRow M_FireRateRow;

	UPROPERTY(Transient)
	FUnitDescriptionStatRow M_HealthRow;

	UPROPERTY(Transient)
	FUnitDescriptionStatRow M_ArmorRow;

	UPROPERTY(Transient)
	FUnitDescriptionStatRow M_SpeedRow;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> M_HullAndAbilities;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> M_HullRows;

	UPROPERTY(Transient)
	TObjectPtr<UUniformGridPanel> M_WeaponGrid;

	UPROPERTY(Transient)
	TObjectPtr<UGridPanel> M_AbilityGrid;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> M_EffectBox;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> M_PicturesBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> M_PicturesCaption;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> M_PicturesRow;

	// Widgets are kept and reused from one hover to the next.
	UPROPERTY(Transient)
	TArray<FUnitDescriptionWeaponSlot> M_WeaponSlots;

	UPROPERTY(Transient)
	TArray<FUnitDescriptionIconLine> M_AbilityCards;

	UPROPERTY(Transient)
	TArray<FUnitDescriptionIconLine> M_EffectLines;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> M_Pictures;
};
