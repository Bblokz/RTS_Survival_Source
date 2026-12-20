#pragma once

#include "HealthBarSettings/HealthBarVisibilitySettings.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"

enum class EMatchBarRelation : uint8
{
	Own,
	Ally,
	Enemy,
	Other
};

/** @brief Resolve each match appearance from the authored settings so a capture can restore the gradient. */
struct FMatchBarColors
{
	bool bUseAuthoredLabels;
	bool bGradient;
	FLinearColor Progress;
	FLinearColor Damage;
	// Unset restores the Blueprint's foreground, including any Slate style reference.
	TOptional<FLinearColor> Label;

	/** @brief Keep ownership separate from delegated control in the frozen co-op teams.
	 * @param Slots Match table on this peer.
	 * @param Owner Current owner, which may be neutral or unknown.
	 * @return Relation to the viewer, independent of which units the viewer can command.
	 */
	static EMatchBarRelation Relation(const FRTSMatchSlots& Slots, const int32 Owner)
	{
		if (not Slots.Find(Owner))
		{
			return EMatchBarRelation::Other;
		}
		if (Slots.Viewer() == Owner)
		{
			return EMatchBarRelation::Own;
		}
		return FRTSPlayers::IsHumanPlayer(Owner, FRTSMatchSlots::Roles)
			? EMatchBarRelation::Ally : EMatchBarRelation::Enemy;
	}

	// Linear sRGB relative luminance. Every paint already clears 3:1 against black, so leave the fill exact.
	static float Luminance(const FLinearColor& Color)
	{
		constexpr float RedWeight = 0.2126f;
		constexpr float GreenWeight = 0.7152f;
		constexpr float BlueWeight = 0.0722f;
		return RedWeight * Color.R + GreenWeight * Color.G + BlueWeight * Color.B;
	}

	/** @brief Lift only dark text toward white, preserving hue and leaving bright labels such as yellow alone. */
	static FLinearColor ReadableLabel(const FLinearColor& Paint)
	{
		constexpr float MinimumLabelLuminance = 0.4f;
		const float Light = Luminance(Paint);
		if (Light >= MinimumLabelLuminance || Paint.A <= 0.f)
		{
			return Paint;
		}
		return FMath::Lerp(Paint, FLinearColor::White, (MinimumLabelLuminance - Light) / (1.f - Light));
	}

	/** @brief Team paint must survive damage, healing and fixed-colour capture overrides.
	 * @param Settings Current unmodified customization on the health component.
	 * @param View Relation to the local viewer.
	 * @param Paint Owner's linear team paint, transparent for camo.
	 */
	FMatchBarColors(const FHealthBarCustomization& Settings, const EMatchBarRelation View, const FLinearColor& Paint)
		: bUseAuthoredLabels(View == EMatchBarRelation::Own),
		  bGradient(Settings.bUseGreenRedGradient),
		  Progress(bGradient ? FLinearColor::White : Settings.OverWriteGradientColor),
		  Damage(Settings.DamageBarColor)
	{
		if (View == EMatchBarRelation::Own || View == EMatchBarRelation::Other)
		{
			return;
		}
		bGradient = false;
		if (View == EMatchBarRelation::Enemy && Paint.A <= 0.f)
		{
			Progress = Settings.EnemyColor;
			Damage = Settings.EnemyDamageColor;
			Label = Settings.EnemyColor;
			return;
		}
		Progress = Paint;
		Label = ReadableLabel(Paint);
		// The trailing damage segment must contrast with both the fill and the dark background.
		constexpr float BrightFill = 0.3f;
		constexpr float Charcoal = 0.08f;
		Damage = Luminance(Paint) >= BrightFill
			? FLinearColor(Charcoal, Charcoal, Charcoal) : FLinearColor::White;
	}
};
