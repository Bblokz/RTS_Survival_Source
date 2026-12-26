// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UnitVariantAbilityCards.h"
#include "UnitVariantSelectionStyle.h"

#include "W_UnitVariantDetailPanel.generated.h"

class UBackgroundBlur;
class UBorder;
class UDataTable;
class UImage;
class UTacticalIconCatalog;
class UTexture2D;
class UTextBlock;
class UVerticalBox;
class UWidget;
struct FUnitVariantProbeResult;
struct FUnitVariantStatRow;
struct FUnitVariantWeaponStats;
enum class ERTSResourceType : uint8;
enum class EUnitVariantStatTrend : uint8;

/** How an ability or weapon of the shown variant compares with the Base variant of the same unit. */
UENUM()
enum class EUnitVariantChange : uint8
{
	// Base itself is shown, or the variant keeps it.
	Unchanged,
	Gained,
	Removed
};

/** Everything the panel shows for one variant; the pointers stay owned by the menu. */
struct FUnitVariantDetailContent
{
	FText VariantName;
	// The resource of the variant card's picture; the tactical icons engraved on it get explained. Null shows none.
	const UObject* PortraitResource = nullptr;
	const TArray<FUnitVariantAbilityCard>* AbilityCards = nullptr;
	// Null when Base itself is shown, which tags nothing.
	const TArray<FUnitVariantAbilityCard>* BaseAbilityCards = nullptr;
	// Null while the variant's probe has not been read yet.
	const FUnitVariantProbeResult* Probe = nullptr;
	// Null when Base itself is shown or its probe has not been read yet.
	const FUnitVariantProbeResult* BaseProbe = nullptr;
	// The price per resource in percent of Base; null when Base itself is shown.
	const TMap<ERTSResourceType, int32>* CostPercent = nullptr;
};

/**
 * @brief Left of the variant cards on the unit variant selection screen: the special abilities, the weapons, the
 * add-on armour panels and the stat changes of the hovered variant against Base, grouped on one glass pane under the
 * variant's name. Created and placed by UW_UnitVariantSelectionMenu, which resolves the data; builds its own widget
 * tree.
 */
UCLASS()
class UW_UnitVariantDetailPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	static constexpr float PanelWidth = 396.f;
	/**
	 * @param Style Brushes, fonts and colours shared by the whole screen.
	 * @param RichTextStyle DT_RichText, for the <Style> tags of the action bar's ability descriptions.
	 * @param WeaponCardTable WeaponUI_Data, the weapon bar's icon per weapon.
	 * @param TacticalIconCatalog DA_TacticalIconCatalog, the meaning of the tactical icons on the variant pictures.
	 */
	void SetupPanel(const FUnitVariantSelectionStyle& Style, UDataTable* RichTextStyle,
	                const UDataTable* WeaponCardTable, const UTacticalIconCatalog* TacticalIconCatalog);

	void ShowVariant(const FUnitVariantDetailContent& Content);
	void HidePanel();

protected:
	virtual void NativeOnInitialized() override;

private:
	UPROPERTY()
	TObjectPtr<UBorder> M_Plate;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_VariantNameText;

	// Blurs the plate behind the glass pane.
	UPROPERTY()
	TObjectPtr<UBackgroundBlur> M_GlassBlur;

	// Translucent tinted pane that groups every section of the shown variant.
	UPROPERTY()
	TObjectPtr<UBorder> M_GlassPane;

	// Thin highlight along the pane's top edge.
	UPROPERTY()
	TObjectPtr<UImage> M_GlassSheen;

	// Labels and lists of the sections, on the glass pane; rebuilt for every variant shown.
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_SectionColumn;

	UPROPERTY()
	TObjectPtr<UDataTable> M_RichTextStyle;

	UPROPERTY()
	TObjectPtr<const UDataTable> M_WeaponCardTable;

	UPROPERTY()
	TObjectPtr<const UTacticalIconCatalog> M_TacticalIconCatalog;

	UPROPERTY()
	FUnitVariantSelectionStyle M_Style;

	// The pictograms in front of the weapon stat bars, loaded from M_Style.
	UPROPERTY()
	TObjectPtr<UTexture2D> M_DamageStatIcon;

	UPROPERTY()
	TObjectPtr<UTexture2D> M_PenetrationStatIcon;

	UPROPERTY()
	TObjectPtr<UTexture2D> M_ReloadStatIcon;

	UPROPERTY()
	TObjectPtr<UTexture2D> M_MagazineStatIcon;

	bool bM_NextRowFollowsLabel = false;

	void BuildWidgetTree();
	// The glass pane under the variant name; it holds M_SectionColumn.
	UWidget* BuildGlassSection();
	void AddSectionLabel(const FText& Label);
	void AddMutedLine(const FText& Text);
	// Only when the variant's picture carries tactical icons: each badge with the same line the in-game description shows.
	void AddTacticalIconSection(const FUnitVariantDetailContent& Content);
	void AddAbilitySection(const FUnitVariantDetailContent& Content);
	void AddWeaponSection(const FUnitVariantDetailContent& Content);
	void AddComparisonSection(const FUnitVariantDetailContent& Content);
	// Only when the variant or Base carries add-on armour panels: how many mm they add and that they can be shot off.
	void AddAddOnArmorSection(const FUnitVariantDetailContent& Content);
	/**
	 * @param Armor The probe whose add-on armour is listed.
	 * @param Change NEW when Base has no panels, REMOVED (Base's panels, dimmed) when the variant lost them.
	 */
	void AddAddOnArmorRow(const FUnitVariantProbeResult& Armor, const EUnitVariantChange Change);
	void AddAbilityRow(const FUnitVariantAbilityCard& AbilityCard, const EUnitVariantChange Change);
	/**
	 * @param Weapon The weapon to list.
	 * @param Change NEW / REMOVED tag against Base.
	 * @param BaseWeapon The Base weapon it is compared with; null keeps its pips neutral.
	 */
	void AddWeaponRow(const FUnitVariantWeaponStats& Weapon, const EUnitVariantChange Change,
	                  const FUnitVariantWeaponStats* BaseWeapon);
	void AddStatRow(const FUnitVariantStatRow& StatRow);

	/**
	 * @brief A row of the panel: an icon in a well, then a title (with its change tag) over a detail widget.
	 * @param Icon Goes into the well.
	 * @param IconSize Width and height of the well.
	 * @param Title Upper-cased title.
	 * @param Change Adds the NEW or REMOVED tag and dims removed rows.
	 * @param Detail Under the title (description or stat line).
	 */
	void AddIconRow(UWidget* Icon, const FVector2D& IconSize, const FText& Title, const EUnitVariantChange Change,
	                UWidget* Detail);
	UWidget* BuildTitleRow(const FText& Title, const EUnitVariantChange Change);
	void AddToSection(UWidget* Row);

	bool GetIsValidPlate() const;
};
