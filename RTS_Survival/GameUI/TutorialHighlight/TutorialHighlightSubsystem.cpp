// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TutorialHighlightSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace TutorialGoldPulse
{
	constexpr double PulseSeconds = 1.1;
	const FLinearColor Gold(1.0f, 0.68f, 0.08f, 1.0f);

	// Frames from the edge of the button inwards: a solid rim and two softer bands that read as a glow.
	struct FBand
	{
		float Thickness;
		float Alpha;
	};

	constexpr FBand Bands[] = {{4.f, 1.f}, {4.f, 0.5f}, {6.f, 0.2f}};
	constexpr float HaloThickness = 4.f;
	constexpr float HaloAlpha = 0.35f;

	void DrawFrame(const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements, const int32 LayerId,
	               const float Inset, const float Thickness, const FLinearColor& Color)
	{
		const FSlateBrush* const White = FCoreStyle::Get().GetBrush("WhiteBrush");
		const FVector2D Size = FVector2D(Geometry.GetLocalSize()) - FVector2D(2.f * Inset);
		if (Size.X <= 2.f * Thickness || Size.Y <= 2.f * Thickness)
		{
			return;
		}
		const auto DrawBar = [&](const FVector2D& Offset, const FVector2D& BarSize)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
			                           Geometry.ToPaintGeometry(FVector2f(BarSize),
			                                                    FSlateLayoutTransform(FVector2f(Offset))),
			                           White, ESlateDrawEffect::None, Color);
		};
		DrawBar(FVector2D(Inset, Inset), FVector2D(Size.X, Thickness));
		DrawBar(FVector2D(Inset, Inset + Size.Y - Thickness), FVector2D(Size.X, Thickness));
		DrawBar(FVector2D(Inset, Inset + Thickness), FVector2D(Thickness, Size.Y - 2.f * Thickness));
		DrawBar(FVector2D(Inset + Size.X - Thickness, Inset + Thickness),
		        FVector2D(Thickness, Size.Y - 2.f * Thickness));
	}
}

void UTutorialHighlightSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (not GetHasAnyHighlight() && M_PulsingCount == 0)
	{
		return;
	}
	M_PulsingCount = 0;
	for (auto It = M_PulseWidgets.CreateIterator(); It; ++It)
	{
		FTutorialPulseWidget& Pulse = It.Value();
		UUserWidget* const Widget = Pulse.Widget.Get();
		if (not Widget)
		{
			It.RemoveCurrent();
			continue;
		}
		const bool bIsHighlighted = Pulse.GetIsHighlighted();
		M_PulsingCount += bIsHighlighted ? 1 : 0;
		if (bIsHighlighted == Pulse.bIsPulsing)
		{
			continue;
		}
		Pulse.bIsPulsing = bIsHighlighted;
		Widget->ForceVolatile(bIsHighlighted);
		if (const TSharedPtr<SWidget> SlateWidget = Widget->GetCachedWidget())
		{
			// Once more when it stops, so the last frame's glow does not stay in the cache.
			SlateWidget->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
}

TStatId UTutorialHighlightSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTutorialHighlightSubsystem, STATGROUP_Tickables);
}

void UTutorialHighlightSubsystem::TrackPulse(const UUserWidget* Widget, TFunction<bool()> GetIsHighlighted)
{
	const UWorld* const World = Widget ? Widget->GetWorld() : nullptr;
	UTutorialHighlightSubsystem* const Highlights = World ? World->GetSubsystem<UTutorialHighlightSubsystem>() : nullptr;
	if (not Highlights || Highlights->M_PulseWidgets.Contains(Widget))
	{
		return;
	}
	FTutorialPulseWidget& Pulse = Highlights->M_PulseWidgets.Add(Widget);
	Pulse.Widget = const_cast<UUserWidget*>(Widget);
	Pulse.GetIsHighlighted = MoveTemp(GetIsHighlighted);
}

bool UTutorialHighlightSubsystem::GetHasAnyHighlight() const
{
	return not M_TrainingHighlights.IsEmpty() || not M_ExpansionHighlights.IsEmpty()
		|| not M_AbilityHighlights.IsEmpty();
}

void UTutorialHighlightSubsystem::SetTrainingHighlights(const TArray<FTrainingOption>& Options)
{
	M_TrainingHighlights = TSet<FTrainingOption>(Options);
}

void UTutorialHighlightSubsystem::SetBuildingExpansionHighlights(const ENomadicSubtype Owner,
                                                                 const TArray<EBuildingExpansionType>& Types)
{
	M_ExpansionOwner = Owner;
	M_ExpansionHighlights = TSet<EBuildingExpansionType>(Types);
}

void UTutorialHighlightSubsystem::ClearHighlights()
{
	M_TrainingHighlights.Reset();
	M_ExpansionHighlights.Reset();
}

void UTutorialHighlightSubsystem::NotifyTrainingOptionClicked(const FTrainingOption& Option)
{
	M_TrainingHighlights.Remove(Option);
}

void UTutorialHighlightSubsystem::NotifyBuildingExpansionOptionClicked(const EBuildingExpansionType Type)
{
	M_ExpansionHighlights.Remove(Type);
}

void UTutorialHighlightSubsystem::AddAbilityHighlight(const EAbilityID Ability)
{
	M_AbilityHighlights.Add(Ability);
}

void UTutorialHighlightSubsystem::RemoveAbilityHighlight(const EAbilityID Ability)
{
	M_AbilityHighlights.RemoveSingle(Ability);
}

const UTutorialHighlightSubsystem* UTutorialHighlightSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* const World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UTutorialHighlightSubsystem>() : nullptr;
}

bool UTutorialHighlightSubsystem::GetIsTrainingOptionHighlighted(const UObject* WorldContext,
                                                                 const FTrainingOption& Option)
{
	const UTutorialHighlightSubsystem* const Highlights = Get(WorldContext);
	return Highlights && Highlights->M_TrainingHighlights.Contains(Option);
}

bool UTutorialHighlightSubsystem::GetIsBuildingExpansionHighlighted(const UObject* WorldContext,
                                                                    const EBuildingExpansionType Type)
{
	const UTutorialHighlightSubsystem* const Highlights = Get(WorldContext);
	return Highlights && Highlights->M_ExpansionHighlights.Contains(Type);
}

bool UTutorialHighlightSubsystem::GetIsExpansionSlotHighlighted(const UObject* WorldContext,
                                                                const ENomadicSubtype Owner)
{
	const UTutorialHighlightSubsystem* const Highlights = Get(WorldContext);
	return Highlights && not Highlights->M_ExpansionHighlights.IsEmpty() && Highlights->M_ExpansionOwner == Owner;
}

bool UTutorialHighlightSubsystem::GetIsAbilityHighlighted(const UObject* WorldContext, const EAbilityID Ability)
{
	const UTutorialHighlightSubsystem* const Highlights = Get(WorldContext);
	return Highlights && Highlights->M_AbilityHighlights.Contains(Ability);
}

int32 UTutorialHighlightSubsystem::PaintGoldPulse(const FGeometry& Geometry,
                                                  FSlateWindowElementList& OutDrawElements, const int32 LayerId)
{
	using namespace TutorialGoldPulse;
	// Real time, so the pulse keeps running while the game is paused behind a takeover.
	const float Wave = 0.5f + 0.5f * static_cast<float>(
		FMath::Sin(FPlatformTime::Seconds() * UE_DOUBLE_TWO_PI / PulseSeconds));
	const float Strength = 0.35f + 0.65f * Wave;
	const int32 PulseLayer = LayerId + 1;

	const FSlateBrush* const White = FCoreStyle::Get().GetBrush("WhiteBrush");
	FSlateDrawElement::MakeBox(OutDrawElements, PulseLayer, Geometry.ToPaintGeometry(), White,
	                           ESlateDrawEffect::None, Gold.CopyWithNewOpacity(0.04f + 0.14f * Wave));

	// The halo swells outwards with the pulse; a clipping parent simply cuts it.
	DrawFrame(Geometry, OutDrawElements, PulseLayer, -HaloThickness * Wave, HaloThickness,
	          Gold.CopyWithNewOpacity(HaloAlpha * Wave));
	float Inset = 0.f;
	for (const FBand& Band : Bands)
	{
		DrawFrame(Geometry, OutDrawElements, PulseLayer, Inset, Band.Thickness,
		          Gold.CopyWithNewOpacity(Band.Alpha * Strength));
		Inset += Band.Thickness;
	}
	return PulseLayer;
}
