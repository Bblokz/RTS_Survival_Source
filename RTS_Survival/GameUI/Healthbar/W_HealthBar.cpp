// Copyright (C) Bas Blokzijl - All rights reserved.


#include "W_HealthBar.h"
#include "MatchBarColors.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "Animation/WidgetAnimation.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Healthbar_TargetTypeIconState/ProjectSettings/TargetTypeIconSettings.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Styling/CoreStyle.h"

namespace HealthBarDropOffFullText
{
	const FName TextWidgetName(TEXT("DropOffFullText"));
	const TCHAR* const Message = TEXT("Drop-Off Capacity Full!");
	// Size on screen: the bar's own small render scale is undone on the text block.
	constexpr int32 FontSize = 11;
	constexpr int32 OutlineSize = 1;
	const FLinearColor TextColor(1.f, 0.04f, 0.02f, 1.f);
	// From the lower left corner of the bar, in the bar's (large) canvas units; X keeps clear of the portrait frame.
	const FVector2D OffsetFromBar(50.f, 12.f);
	const FVector2D TopLeft(0.f, 0.f);
}


void UW_HealthBar::OnDamaged(const float NewPercentage)
{
	if (not GetIsValidHealthBarDynamicMaterial() || not GetIsValidOwningHealthComp())
	{
		return;
	}
	if (NewPercentage >= M_HealthBar_State.M_CurrentPercentage)
	{
		OnHeal_PointDamageAnimation(NewPercentage);
		OnHeal_HealthBarAnimation(NewPercentage);
	}
	else
	{
		M_HealthBar_State.M_WorldTimeAtDamageTaken = M_OwningHealthComponent->GetWorld()->GetTimeSeconds();
		OnDamage_PointDamageAnimation(M_HealthBar_State.M_CurrentPercentage, NewPercentage);
		OnDamage_HealthBarAnimation(M_HealthBar_State.M_CurrentPercentage, NewPercentage);
	}
	UpdateColorForNewPercentage(NewPercentage);
	M_HealthBar_State.M_CurrentPercentage = NewPercentage;
}

void UW_HealthBar::OnFireDamage(const float NewPercentage)
{
	// NewPercentage is 0..1
	if (M_FireThresholdBarImage && NewPercentage > 0.f)
	{
		M_FireThresholdBarImage->SetVisibility(ESlateVisibility::Visible);
	}

	OnFireDamage_AnimationIncreaseThresholdBar(NewPercentage);
	M_FireThresholdBar_State.M_CurrentPercentage = NewPercentage;
}

void UW_HealthBar::OnFireRecovery(const float NewPercentage)
{
	if (not GetIsValidOwningHealthComp())
	{
		return;
	}

	M_FireThresholdBar_State.M_WorldTimeAtDamageTaken = M_OwningHealthComponent->GetWorld()->GetTimeSeconds();
	OnFireRecovery_AnimationRecoverThresholdBar(M_FireThresholdBar_State.M_CurrentPercentage, NewPercentage);
	M_FireThresholdBar_State.M_CurrentPercentage = NewPercentage;

	if (M_FireThresholdBarImage && NewPercentage <= KINDA_SMALL_NUMBER)
	{
		M_FireThresholdBarImage->SetVisibility(ESlateVisibility::Hidden);
	}
}


void UW_HealthBar::UpdateMaxHealth(const float MaxHealth) const
{
	if (not GetIsValidHealthBarDynamicMaterial())
	{
		return;
	}
	const int32 AmountSlices = FMath::Floor(
		MaxHealth / DeveloperSettings::GamePlay::HealthCompAndHealthBar::HPBarSliceRatio);
	M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarColorParameters.AmountSliceName, AmountSlices);
}

void UW_HealthBar::UpdateMaxFireThreshold(const float MaxFireThreshold) const
{
	if (not GetIsValidFireThresholdBarDynamicMaterial())
	{
		return;
	}
	const int32 AmountSlices = FMath::Floor(
		MaxFireThreshold / DeveloperSettings::GamePlay::HealthCompAndHealthBar::FireThresholdBarSliceRatio);
	M_DMI_FireThresholdBar->SetScalarParameterValue(M_HealthBarColorParameters.AmountSliceName, AmountSlices);
}

void UW_HealthBar::UpdateRankIcon(const int32 NewRankLevel, const EVeterancyIconSet VeterancyIconSet)
{
	if(not IsValid(M_RankIconImage))
	{
		// IMPORTANT: no error report as not all health bars will support rank icons.
		return;
	}
	BP_UpdateRankIcon(NewRankLevel, VeterancyIconSet);
}

void UW_HealthBar::UpdateSquadWeaponIcon(const FSquadWeaponIconDisplaySettings& NewWeaponIconSettings)
{
	BP_UpdateSquadWeaponIcon(NewWeaponIconSettings);
}

void UW_HealthBar::SetupUnitName(const FString& UnitName)
{
	M_UnitName = UnitName;
	if (M_UnitNameText)
	{
		const FText Text = FText::FromString(UnitName);
		M_UnitNameText->SetText(Text);
	}
}


void UW_HealthBar::SetSettingsFromHealthComponent(UHealthComponent* OwningHealthComp,
                                                  const FHealthBarCustomization& CustomizationSettings,
                                                  const int8 OwningPlayer)
{
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	const bool bFirstBinding = (bMatch || FRTSPlayerStates::NetworkWorlds)
		&& IsValid(OwningHealthComp) && GetOwningHealthComponent() != OwningHealthComp;
	M_OwningHealthComponent = OwningHealthComp;
	M_CustomizationSettings = CustomizationSettings;
	if (bFirstBinding && M_DMI_HealthBar)
	{
		InitializeMatchFraction(*OwningHealthComp);
	}
	if ((bMatch || FRTSPlayerStates::NetworkWorlds) && M_UnitNameText && not M_FriendlyNameColor.IsSet())
	{
		M_FriendlyNameColor = M_UnitNameText->GetColorAndOpacity();
	}
	if (bMatch)
	{
		ApplyMatchCustomization(OwningPlayer);
		return;
	}
	AdjustCustomizationForPlayer(OwningPlayer);
	ApplyCustomization();
}

void UW_HealthBar::ChangeTargetTypeIcon(const ETargetTypeIcon Icon, const int32 OwningPlayer)
{
	if (not M_TargetTypeIconState.GetImplementsTargetTypeIcon())
	{
		return;
	}
	const UHealthComponent* const Health = GetOwningHealthComponent();
	const AActor* const ActorContext = Health ? Health->GetOwner() : nullptr;
	M_TargetTypeIconState.SetNewTargetTypeIcon(OwningPlayer, Icon, ActorContext, M_AuthoredTargetTint);
}

void UW_HealthBar::InitRTSHealthBar(UWidgetAnimation* DamageAnimation, UMaterialInstanceDynamic* DMIHealthBar,
                                    UMaterialInstanceDynamic* DMIDamagePoint, FDamagePointDynamicMaterialParameter
                                    PointDamageParameters, FHealthBarDynamicMaterialParameter HealthBarParameters,
                                    FHealthBarDMIColorParameter
                                    HealthBarColorParameters, UMaterialInstanceDynamic* DMIFireThresholdBar,
                                    UImage* TargetTypeIconImage, UImage* RankIconImage)
{
	const bool bReplacedMaterial = FRTSPlayers::HasMatchRoles() && M_DMI_HealthBar != DMIHealthBar;
	M_DamageAnimation = DamageAnimation;
	M_DMI_HealthBar = DMIHealthBar;
	M_DMI_FireThresholdBar = DMIFireThresholdBar;
	M_DMI_DamagePoint = DMIDamagePoint;
	M_PointDamageParameters = PointDamageParameters;
	M_HealthBarParameters = HealthBarParameters;
	if (FRTSPlayers::HasMatchRoles() || FRTSPlayerStates::NetworkWorlds)
	{
		M_HealthBarColorParameters = HealthBarColorParameters;
		if (IsValid(TargetTypeIconImage) && M_TargetTypeIconState.TargetTypeIconImage.Get() != TargetTypeIconImage)
		{
			M_AuthoredTargetTint = TargetTypeIconImage->GetColorAndOpacity();
		}
	}
	M_TargetTypeIconState.TargetTypeIconImage = TargetTypeIconImage;
	M_RankIconImage = RankIconImage;
	if (IsValid(RankIconImage))
	{
		// No error report as not all healthbars will support this icon!
		RankIconImage->SetVisibility(ESlateVisibility::Hidden);
	}
	if (FRTSPlayers::HasMatchRoles() && GetOwningHealthComponent())
	{
		const auto* const Health = GetOwningHealthComponent();
		if (bReplacedMaterial)
		{
			InitializeMatchFraction(*Health);
		}
		const AActor* const Actor = Health->GetOwner();
		const auto* const Source = IsValid(Actor) ? Actor->FindComponentByClass<URTSComponent>() : nullptr;
		SetSettingsFromHealthComponent(GetOwningHealthComponent(), Health->GetCustomizationSettings(),
			Source ? Source->GetOwningPlayer() : RTSPlayers::NeutralOwner);
		return;
	}
	if (GetIsValidHealthBarDynamicMaterial())
	{
		// Initialise with 1.0f as the health bar is full at the start.
		M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarParameters.StartHealthName, 1.0f);
		M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarParameters.TargetHealthName, 1.0f);
	}
	if (M_DMI_DamagePoint)
	{
		M_DMI_DamagePoint->SetScalarParameterValue(M_PointDamageParameters.StartHealthName, 1.0f);
		M_DMI_DamagePoint->SetScalarParameterValue(M_PointDamageParameters.TargetHealthName, 1.0f);
	}
}

bool UW_HealthBar::GetHasConversionProgressBar() const
{
	return IsValid(ConversionProgressBar);
}

void UW_HealthBar::SetConversionProgressVisible(const bool bVisible) const
{
	if (not GetHasConversionProgressBar())
	{
		return;
	}
	if (not bVisible)
	{
		ConversionProgressBar->SetPercent(0.f);
	}
	ConversionProgressBar->SetVisibility(bVisible
		                                     ? ESlateVisibility::HitTestInvisible
		                                     : ESlateVisibility::Collapsed);
}

void UW_HealthBar::SetConversionProgress(const float NewPercentage) const
{
	if (not GetHasConversionProgressBar())
	{
		return;
	}
	ConversionProgressBar->SetPercent(FMath::Clamp(NewPercentage, 0.f, 1.f));
}

bool UW_HealthBar::GetHasActionProgressBar() const
{
	return IsValid(ActionProgressBar);
}

void UW_HealthBar::SetActionProgressVisible(const bool bVisible) const
{
	if (not GetHasActionProgressBar())
	{
		return;
	}
	if (not bVisible)
	{
		ActionProgressBar->SetPercent(0.f);
	}
	ActionProgressBar->SetVisibility(bVisible
		                                 ? ESlateVisibility::HitTestInvisible
		                                 : ESlateVisibility::Collapsed);
}

void UW_HealthBar::SetActionProgress(const float NewPercentage) const
{
	if (not GetHasActionProgressBar())
	{
		return;
	}
	ActionProgressBar->SetPercent(FMath::Clamp(NewPercentage, 0.f, 1.f));
}

void UW_HealthBar::SetDropOffFullTextVisible(const bool bVisible)
{
	if (bVisible)
	{
		AddDropOffFullTextIfMissing();
	}
	if (not IsValid(M_DropOffFullText))
	{
		return;
	}
	M_DropOffFullText->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

bool UW_HealthBar::GetIsDropOffFullTextVisible() const
{
	return IsValid(M_DropOffFullText) && M_DropOffFullText->GetVisibility() == ESlateVisibility::HitTestInvisible;
}

void UW_HealthBar::AddDropOffFullTextIfMissing()
{
	using namespace HealthBarDropOffFullText;
	if (IsValid(M_DropOffFullText))
	{
		return;
	}
	UCanvasPanel* RootCanvas = IsValid(WidgetTree) ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	// The threshold bar is the lowest part of every health bar; it keeps its place while hidden.
	const UCanvasPanelSlot* BarSlot = IsValid(M_FireThresholdBarImage)
		                                  ? Cast<UCanvasPanelSlot>(M_FireThresholdBarImage->Slot)
		                                  : nullptr;
	if (not IsValid(RootCanvas) || not IsValid(BarSlot))
	{
		ReportErrorWithOwner("Cannot add the full drop-off text: " + GetClass()->GetName() +
			" has no canvas root or its fire threshold bar is not on a canvas.");
		return;
	}
	UTextBlock* NewText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TextWidgetName);
	UCanvasPanelSlot* TextSlot = RootCanvas->AddChildToCanvas(NewText);
	if (not IsValid(TextSlot))
	{
		return;
	}
	NewText->SetText(FText::FromString(Message));
	NewText->SetFont(FCoreStyle::GetDefaultFontStyle(
		"Bold", FontSize, FFontOutlineSettings(OutlineSize, FLinearColor::Black)));
	NewText->SetColorAndOpacity(FSlateColor(TextColor));
	// The whole bar is drawn at a small render scale (0.1); undoing it here keeps the letters sharp and the block's
	// layout size small, so the bar's desired size stays what its images make it.
	const FVector2D BarScale = FVector2D::Max(GetRenderTransform().Scale, FVector2D(UE_KINDA_SMALL_NUMBER));
	NewText->SetRenderTransformPivot(TopLeft);
	NewText->SetRenderScale(FVector2D::UnitVector / BarScale);
	const FVector2D BarSize = BarSlot->GetSize();
	const FVector2D BarLowerLeft = BarSlot->GetPosition() - BarSlot->GetAlignment() * BarSize + FVector2D(0.f, BarSize.Y);
	TextSlot->SetAnchors(BarSlot->GetAnchors());
	TextSlot->SetAlignment(TopLeft);
	TextSlot->SetPosition(BarLowerLeft + OffsetFromBar);
	TextSlot->SetAutoSize(true);
	M_DropOffFullText = NewText;
}

void UW_HealthBar::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (M_FireThresholdBarImage)
	{
		M_FireThresholdBarImage->SetVisibility(ESlateVisibility::Hidden);
	}

	// Hidden until a converter reports that conversion runs.
	SetConversionProgressVisible(false);
	// Hidden until the owner starts a timed action (a harvester's unload).
	SetActionProgressVisible(false);

	// Load target type icon from game settings.
	if (const UTargetTypeIconSettings* Settings = UTargetTypeIconSettings::Get())
	{
		TMap<ETargetTypeIcon, FTargetTypeIconBrushes> ResolvedMap;
		Settings->ResolveTypeToBrushMap(ResolvedMap);

		if (ResolvedMap.Num() > 0)
		{
			M_TargetTypeIconState.TypeToBrush = MoveTemp(ResolvedMap);
		}
	}
}

void UW_HealthBar::InitializeMatchFraction(const UHealthComponent& Health)
{
	// Seed a new material without generating a damage event. Owner changes keep the in-flight interpolation.
	const float Fraction = Health.GetMaxHealth() > 0.f ? Health.GetHealthPercentage() : 0.f;
	M_HealthBar_State.M_CurrentPercentage = Fraction;
	OnHeal_HealthBarAnimation(Fraction);
	OnHeal_PointDamageAnimation(Fraction);
}

void UW_HealthBar::ApplyMatchCustomization(const int32 Owner)
{
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(GetWorld());
	if (not Slots || not GetIsValidOwningHealthComp() || not GetIsValidHealthBarDynamicMaterial() || not EnsureHealthBarImageIsValid())
	{
		return;
	}
	const FMatchBarColors Colors(M_CustomizationSettings, FMatchBarColors::Relation(*Slots, Owner), Slots->Paint(Owner));
	M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.ProgressBarColorName, Colors.Progress);
	M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.DamageBarColorName, Colors.Damage);
	M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.BgBarColorName, M_CustomizationSettings.BackgroundColor);
	ApplyMatchTint(Colors);
	const auto Icon = M_OwningHealthComponent->GetMatchTargetIcon();
	if (Icon.IsSet())
	{
		ChangeTargetTypeIcon(Icon.GetValue(), Owner);
	}
}

void UW_HealthBar::ApplyMatchTint(const FMatchBarColors& Colors)
{
	// Damage and healing only change the image tint for gradient bars. White passes the material fill through.
	M_CustomizationSettings.bUseGreenRedGradient = Colors.bGradient;
	M_HealthBarImage->SetColorAndOpacity(Colors.bGradient
		? GetColorGradientForHeath(GetCurrentPercentage()) : FLinearColor::White);
	ApplyMatchLabelColor(Colors.Label.IsSet() ? FSlateColor(Colors.Label.GetValue())
		: M_FriendlyNameColor.Get(FSlateColor(FLinearColor::White)), Colors.bUseAuthoredLabels);
}

void UW_HealthBar::ApplyMatchLabelColor(const FSlateColor& NameColor, const bool /*bUseAuthoredLabels*/)
{
	if (M_UnitNameText)
	{
		M_UnitNameText->SetColorAndOpacity(NameColor);
	}
}

void UW_HealthBar::AdjustCustomizationForPlayer(const int8 OwningPlayer)
{
	const bool bHostile = OwningPlayer != RTSPlayers::HumanPlayer;
	if (bHostile && M_CustomizationSettings.bUseEnemyColorIfEnemy)
	{
		M_CustomizationSettings.bUseGreenRedGradient = false;
		M_CustomHealthBarColor = M_CustomizationSettings.EnemyColor;
		return;
	}
	if (not M_CustomizationSettings.bUseGreenRedGradient)
	{
		// Ready overwrite color.
		M_CustomHealthBarColor = M_CustomizationSettings.OverWriteGradientColor;
	}
}

void UW_HealthBar::ApplyCustomization() const
{
	if (not GetIsValidHealthBarDynamicMaterial())
	{
		return;
	}
	if (M_CustomizationSettings.bUseGreenRedGradient)
	{
		// Set to white to ensure that the coloring of the health image's gradient is not affected by the color on the shader. 
		const FLinearColor White = FLinearColor::White;
		M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.ProgressBarColorName, White);
		// If using the gradient is true then we are not an enemy and can use the default damage color.
		M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.DamageBarColorName,
		                                         M_CustomizationSettings.DamageBarColor);
		if (M_HealthBarImage)
		{
			const FLinearColor& Color = GetColorGradientForHeath(1.0);
			M_HealthBarImage->SetColorAndOpacity(Color);
		}
	}
	else
	{
		// Set by adjustment for player.
		M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.ProgressBarColorName,
		                                         M_CustomHealthBarColor);
		M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.DamageBarColorName,
		                                         M_CustomizationSettings.EnemyDamageColor);
		if (M_UnitNameText)
		{
			M_UnitNameText->SetColorAndOpacity(M_CustomizationSettings.EnemyColor);
		}
	}
	M_DMI_HealthBar->SetVectorParameterValue(M_HealthBarColorParameters.BgBarColorName,
	                                         M_CustomizationSettings.BackgroundColor);
}

const FLinearColor& UW_HealthBar::GetColorGradientForHeath(const float Percentage) const
{
	// 1) map [0.2,1.0] → [0.0,1.0], clamped
	const float Normalized = FMath::GetMappedRangeValueClamped(
		FVector2f(0.2f, 1.0f),
		FVector2f(0.0f, 1.0f),
		Percentage
	);

	// 2) lerp HSV from pure red → pure green
	static FLinearColor GradientColor;
	GradientColor = FLinearColor::LerpUsingHSV(
		FLinearColor::Red,
		FLinearColor::Green,
		Normalized
	);

	return GradientColor;
}


bool UW_HealthBar::GetIsValidDamageAnimation() const
{
	if (IsValid(M_DamageAnimation))
	{
		return true;
	}
	ReportErrorWithOwner("No valid damage animation set.");
	return false;
}

void UW_HealthBar::OnDamage_PointDamageAnimation(const float StartHealth, const float TargetHealth)
{
	if (not M_DMI_DamagePoint)
	{
		// Return silently as some healthbars will be setup with no point damage animation UI elements.
		return;
	}
	// IF the elements do exist we also expect the animation.
	if (not GetIsValidDamageAnimation())
	{
		return;
	}
	M_DMI_DamagePoint->SetScalarParameterValue(M_PointDamageParameters.StartHealthName, StartHealth);
	M_DMI_DamagePoint->SetScalarParameterValue(M_PointDamageParameters.TargetHealthName, TargetHealth);
	M_DMI_DamagePoint->SetScalarParameterValue(M_PointDamageParameters.StartTimeDamageName,
	                                           M_HealthBar_State.M_WorldTimeAtDamageTaken);
	// Check if we are rendered.
	if (IsRendered())
	{
		PlayAnimation(M_DamageAnimation);
	}
}

void UW_HealthBar::OnDamage_HealthBarAnimation(const float StartHealth, const float TargetHealth) const
{
	if (not GetIsValidHealthBarDynamicMaterial())
	{
		return;
	}
	M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarParameters.StartHealthName, StartHealth);
	M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarParameters.TargetHealthName, TargetHealth);
	M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarParameters.StartTimeDamageName,
	                                         M_HealthBar_State.M_WorldTimeAtDamageTaken);
}

void UW_HealthBar::OnFireDamage_AnimationIncreaseThresholdBar(const float NewThresholdFill) const
{
	if (not GetIsValidFireThresholdBarDynamicMaterial())
	{
		return;
	}
	M_DMI_FireThresholdBar->SetScalarParameterValue(M_HealthBarParameters.StartHealthName, NewThresholdFill);
	M_DMI_FireThresholdBar->SetScalarParameterValue(M_HealthBarParameters.TargetHealthName, NewThresholdFill);
}

void UW_HealthBar::OnHeal_HealthBarAnimation(const float TargetHealth) const
{
	if (not GetIsValidHealthBarDynamicMaterial())
	{
		return;
	}
	M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarParameters.TargetHealthName, TargetHealth);
	M_DMI_HealthBar->SetScalarParameterValue(M_HealthBarParameters.StartHealthName, TargetHealth);
}

void UW_HealthBar::OnHeal_PointDamageAnimation(const float TargetHealth) const
{
	if (not M_DMI_DamagePoint)
	{
		// Return silently as some healthbars will be setup with no point damage animation UI elements.
		return;
	}
	M_DMI_DamagePoint->SetScalarParameterValue(M_PointDamageParameters.TargetHealthName, TargetHealth);
	M_DMI_DamagePoint->SetScalarParameterValue(M_PointDamageParameters.StartHealthName, TargetHealth);
}

void UW_HealthBar::OnFireRecovery_AnimationRecoverThresholdBar(const float CurrentThresholdValue,
                                                               const float NewThresholdValue) const
{
	if (not GetIsValidFireThresholdBarDynamicMaterial())
	{
		return;
	}
	M_DMI_FireThresholdBar->SetScalarParameterValue(M_HealthBarParameters.StartHealthName, CurrentThresholdValue);
	M_DMI_FireThresholdBar->SetScalarParameterValue(M_HealthBarParameters.TargetHealthName, NewThresholdValue);
	M_DMI_FireThresholdBar->SetScalarParameterValue(M_HealthBarParameters.StartTimeDamageName,
	                                                M_FireThresholdBar_State.M_WorldTimeAtDamageTaken);
}

void UW_HealthBar::UpdateColorForNewPercentage(const float NewPercentage) const
{
	if (not M_CustomizationSettings.bUseGreenRedGradient)
	{
		// If we overwrite the gradient-color then the color was already set.
		return;
	}
	if (not EnsureHealthBarImageIsValid())
	{
		return;
	}
	const FLinearColor& Color = GetColorGradientForHeath(NewPercentage);
	M_HealthBarImage->SetColorAndOpacity(Color);
}

bool UW_HealthBar::GetIsValidHealthBarDynamicMaterial() const
{
	if (IsValid(M_DMI_HealthBar))
	{
		return true;
	}
	ReportErrorWithOwner("No valid health bar dynamic material set.");
	return false;
}

bool UW_HealthBar::GetIsValidFireThresholdBarDynamicMaterial() const
{
	if (IsValid(M_DMI_FireThresholdBar))
	{
		return true;
	}
	ReportErrorWithOwner("No valid armor bar dynamic material set.");
	return false;
}

bool UW_HealthBar::GetIsValidOwningHealthComp() const
{
	if (M_OwningHealthComponent.IsValid())
	{
		return true;
	}
	ReportErrorWithOwner("No valid Owning Health Component");
	return false;
}

bool UW_HealthBar::EnsureHealthBarImageIsValid() const
{
	if (IsValid(M_HealthBarImage))
	{
		return true;
	}
	ReportErrorWithOwner("No valid health bar image set."
		"\n Need M_HealthBarImage");
	return false;
}

void UW_HealthBar::ReportErrorWithOwner(const FString& Message) const
{
	FString OwnerName = "null";
	if (const auto* const Health = GetOwningHealthComponent())
	{
		OwnerName = IsValid(Health->GetOwner())
			            ? Health->GetOwner()->GetName()
			            : "Null";
	}
	RTSFunctionLibrary::ReportError(Message + "\n With owner: " + OwnerName);
}

UImage* UW_HealthBar::GetCachedModuleIconImage(const int32 ModuleTypeIndex) const
{
	if (ModuleTypeIndex <= 0 || ModuleTypeIndex >= VehicleModuleBalance::ModuleTypeCount)
	{
		return nullptr;
	}
	return M_ModuleIconImages[ModuleTypeIndex];
}

void UW_HealthBar::CacheModuleIconImage(const int32 ModuleTypeIndex, UImage* ModuleIconImage)
{
	if (ModuleTypeIndex <= 0 || ModuleTypeIndex >= VehicleModuleBalance::ModuleTypeCount)
	{
		ReportErrorWithOwner("CacheModuleIconImage: invalid module type index.");
		return;
	}
	M_ModuleIconImages[ModuleTypeIndex] = ModuleIconImage;
}

void UW_HealthBar::ReleaseModuleIconImages()
{
	for (TObjectPtr<UImage>& ModuleIconImage : M_ModuleIconImages)
	{
		if (IsValid(ModuleIconImage))
		{
			ModuleIconImage->RemoveFromParent();
		}
		ModuleIconImage = nullptr;
	}
}

#if RTS_WITH_MAP_TESTS
bool UW_HealthBar::MatchesLabelColor(const FSlateColor& NameColor, const bool /*bUseAuthoredLabels*/) const
{
	return not M_UnitNameText || M_UnitNameText->GetColorAndOpacity() == NameColor;
}

bool UW_HealthBar::MatchesTargetIcon(const FRTSMatchSlots& Slots, const int32 Owner) const
{
	const auto Requested = M_OwningHealthComponent->GetMatchTargetIcon();
	const UImage* const Image = M_TargetTypeIconState.TargetTypeIconImage.Get();
	if (not Requested.IsSet())
	{
		// Nobody chose an icon: a visible one is the Blueprint's placeholder.
		return not Image || Image->GetVisibility() == ESlateVisibility::Collapsed
			|| Image->GetVisibility() == ESlateVisibility::Hidden;
	}
	if (not Image)
	{
		return false;
	}
	const ETargetTypeIcon Icon = Requested.GetValue();
	if (Icon == ETargetTypeIcon::None)
	{
		return Image->GetVisibility() == ESlateVisibility::Collapsed;
	}
	const auto* const Brushes = M_TargetTypeIconState.TypeToBrush.Find(Icon);
	if (not Brushes)
	{
		return false;
	}
	const UTexture2D* const Expected = FRTSPlayers::AreHostile(Slots.Viewer(), Owner)
		? Brushes->EnemyBrush.Get() : Brushes->PlayerBrush.Get();
	const FLinearColor Tint = Slots.Find(Owner) ? M_AuthoredTargetTint.Get(FLinearColor::White) : Slots.Icon(Owner);
	return IsValid(Expected) && Image->GetBrush().GetResourceObject() == Expected
		&& Image->GetVisibility() == ESlateVisibility::Visible && Image->GetColorAndOpacity().Equals(Tint);
}

bool UW_HealthBar::MatchesBarPresentation(const FRTSMatchSlots& Slots, const int32 Owner) const
{
	const auto* const Health = GetOwningHealthComponent();
	if (not Health || not GetIsValidHealthBarDynamicMaterial() || not EnsureHealthBarImageIsValid())
	{
		return false;
	}
	const FHealthBarCustomization Settings = Health->GetCustomizationSettings();
	// Resolve afresh from the component and the live table, never from the widget's adjusted settings.
	const FMatchBarColors Expected(Settings, FMatchBarColors::Relation(Slots, Owner), Slots.Paint(Owner));
	const float Fraction = Health->GetHealthPercentage();
	const FLinearColor Tint = Expected.bGradient ? GetColorGradientForHeath(Fraction) : FLinearColor::White;
	const FSlateColor Name = Expected.Label.IsSet() ? FSlateColor(Expected.Label.GetValue())
		: M_FriendlyNameColor.Get(FSlateColor(FLinearColor::White));
	const auto& Parameters = M_HealthBarColorParameters;
	return M_CustomizationSettings.bUseGreenRedGradient == Expected.bGradient
		&& FMath::IsNearlyEqual(GetCurrentPercentage(), Fraction)
		&& FMath::IsNearlyEqual(M_DMI_HealthBar->K2_GetScalarParameterValue(M_HealthBarParameters.TargetHealthName), Fraction)
		&& M_DMI_HealthBar->K2_GetVectorParameterValue(Parameters.ProgressBarColorName).Equals(Expected.Progress)
		&& M_DMI_HealthBar->K2_GetVectorParameterValue(Parameters.DamageBarColorName).Equals(Expected.Damage)
		&& M_DMI_HealthBar->K2_GetVectorParameterValue(Parameters.BgBarColorName).Equals(Settings.BackgroundColor)
		&& M_HealthBarImage->GetColorAndOpacity().Equals(Tint)
		&& MatchesLabelColor(Name, Expected.bUseAuthoredLabels)
		&& MatchesTargetIcon(Slots, Owner);
}
#endif
