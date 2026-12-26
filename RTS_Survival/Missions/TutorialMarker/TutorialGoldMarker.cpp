// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TutorialGoldMarker.h"

#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/GameUI/TutorialHighlight/TutorialHighlightSubsystem.h"
#include "RTS_Survival/RTSComponents/ResourceConverter/ResourceConverterComponent.h"

namespace TutorialGoldMarkerConstants
{
	// Ring radius relative to the building's footprint, so the ring lies on the ground around it.
	constexpr float RingFootprintScale = 1.45f;
	constexpr float MinRingRadius = 350.f;
	constexpr float DecalDepth = 500.f;
	constexpr float LightHeightAboveBuilding = 150.f;
	constexpr float LightIntensity = 40000.f;
	constexpr double PulseSeconds = 1.1;
	const FLinearColor LightColor(1.0f, 0.62f, 0.08f);
}

ATutorialGoldMarker::ATutorialGoldMarker()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	M_Ring = CreateDefaultSubobject<UDecalComponent>(TEXT("Ring"));
	M_Ring->SetupAttachment(GetRootComponent());
	// Decals project along their X axis.
	M_Ring->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));

	M_Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	M_Light->SetupAttachment(GetRootComponent());
	M_Light->SetMobility(EComponentMobility::Movable);
	M_Light->SetCastShadows(false);
	M_Light->SetIntensityUnits(ELightUnits::Unitless);
	M_Light->SetLightColor(TutorialGoldMarkerConstants::LightColor);
}

void ATutorialGoldMarker::InitMarker(AActor* Converter, UMaterialInterface* RingMaterial)
{
	using namespace TutorialGoldMarkerConstants;
	if (not IsValid(Converter))
	{
		Destroy();
		return;
	}
	M_Converter = Converter;
	M_ConverterComponent = Converter->FindComponentByClass<UResourceConverterComponent>();

	// Collision bounds: effects and markers attached to the building would widen the ring.
	FBox Bounds(ForceInit);
	Converter->ForEachComponent<UPrimitiveComponent>(false, [&Bounds](const UPrimitiveComponent* Component)
	{
		if (Component->IsRegistered() && Component->IsCollisionEnabled())
		{
			Bounds += Component->Bounds.GetBox();
		}
	});
	if (not Bounds.IsValid)
	{
		Bounds = FBox::BuildAABB(Converter->GetActorLocation(), FVector(200.f));
	}
	const float Radius = FMath::Max(MinRingRadius,
	                                static_cast<float>(Bounds.GetExtent().Size2D()) * RingFootprintScale);
	SetActorLocation(FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z));

	M_Ring->DecalSize = FVector(DecalDepth, Radius, Radius);
	M_Ring->SetDecalMaterial(RingMaterial);
	M_Ring->MarkRenderStateDirty();

	M_Light->SetRelativeLocation(FVector(0.f, 0.f, Bounds.GetSize().Z + LightHeightAboveBuilding));
	M_Light->SetAttenuationRadius(Radius * 3.f);

	if (auto* const Highlights = GetWorld()->GetSubsystem<UTutorialHighlightSubsystem>())
	{
		Highlights->AddAbilityHighlight(EAbilityID::IdEnableResourceConversion);
		bM_IsHighlightingButton = true;
	}
}

void ATutorialGoldMarker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not GetIsStillAsking())
	{
		Destroy();
		return;
	}
	const float Wave = 0.5f + 0.5f * static_cast<float>(FMath::Sin(
		GetWorld()->GetTimeSeconds() * UE_DOUBLE_TWO_PI / TutorialGoldMarkerConstants::PulseSeconds));
	M_Light->SetIntensity(TutorialGoldMarkerConstants::LightIntensity * (0.25f + 0.75f * Wave));
}

void ATutorialGoldMarker::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	auto* const Highlights = GetWorld() ? GetWorld()->GetSubsystem<UTutorialHighlightSubsystem>() : nullptr;
	if (bM_IsHighlightingButton && Highlights)
	{
		Highlights->RemoveAbilityHighlight(EAbilityID::IdEnableResourceConversion);
		bM_IsHighlightingButton = false;
	}
	Super::EndPlay(EndPlayReason);
}

bool ATutorialGoldMarker::GetIsStillAsking() const
{
	return M_Converter.IsValid() && M_ConverterComponent.IsValid()
		&& not M_ConverterComponent->GetIsConversionRequested();
}
