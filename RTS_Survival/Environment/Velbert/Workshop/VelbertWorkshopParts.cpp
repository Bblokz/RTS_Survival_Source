// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertWorkshopParts.h"

#include "NiagaraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/LightComponent.h"
#include "Components/MeshComponent.h"

namespace VelbertWorkshopPartsConstants
{
	constexpr float SoundFadeSeconds = 1.5f;
	constexpr float FullVolume = 1.f;
	constexpr float SilentVolume = 0.f;
}

void FVelbertWorkshopParts::ShowLook(const AActor& Owner, const TConstArrayView<FName> LookTags, const int32 Look, const bool bInstant)
{
	if (not LookTags.IsValidIndex(Look))
	{
		return;
	}
	const TInlineComponentArray<USceneComponent*> Parts(&Owner);
	for (USceneComponent* const Part : Parts)
	{
		// Parts without a look tag belong to the actor itself: it shows and hides its own meshes.
		if (not IsValid(Part) || not GetNamesAnyLook(*Part, LookTags))
		{
			continue;
		}
		ShowPart(*Part, Part->ComponentHasTag(LookTags[Look]), bInstant);
	}
}

void FVelbertWorkshopParts::ShowTagged(const AActor& Owner, const FName& PartTag, const bool bShow, const bool bInstant)
{
	const TInlineComponentArray<USceneComponent*> Parts(&Owner);
	for (USceneComponent* const Part : Parts)
	{
		if (IsValid(Part) && Part->ComponentHasTag(PartTag))
		{
			ShowPart(*Part, bShow, bInstant);
		}
	}
}

void FVelbertWorkshopParts::SetLightShare(const AActor& Owner, const FName& PartTag, const float Share)
{
	const TInlineComponentArray<ULightComponent*> Lights(&Owner);
	for (ULightComponent* const Light : Lights)
	{
		if (not IsValid(Light) || not Light->ComponentHasTag(PartTag))
		{
			continue;
		}
		const ULightComponent* const Template = Cast<ULightComponent>(Light->GetArchetype());
		if (IsValid(Template))
		{
			Light->SetIntensity(Template->Intensity * Share);
		}
	}
}

TArray<FTransform> FVelbertWorkshopParts::GetPoints(const AActor& Owner, const FName& PointTag)
{
	TArray<const USceneComponent*> Points;
	const TInlineComponentArray<USceneComponent*> Parts(&Owner);
	for (const USceneComponent* const Part : Parts)
	{
		if (IsValid(Part) && Part->ComponentHasTag(PointTag))
		{
			Points.Add(Part);
		}
	}
	Points.Sort([](const USceneComponent& Left, const USceneComponent& Right)
	{
		return Left.GetName() < Right.GetName();
	});
	TArray<FTransform> Transforms;
	for (const USceneComponent* const Point : Points)
	{
		Transforms.Add(Point->GetComponentTransform());
	}
	return Transforms;
}

bool FVelbertWorkshopParts::GetNamesAnyLook(const USceneComponent& Part, const TConstArrayView<FName> LookTags)
{
	for (const FName& LookTag : LookTags)
	{
		if (Part.ComponentHasTag(LookTag))
		{
			return true;
		}
	}
	return false;
}

void FVelbertWorkshopParts::ShowPart(USceneComponent& Part, const bool bShow, const bool bInstant)
{
	if (UAudioComponent* const Sound = Cast<UAudioComponent>(&Part))
	{
		ShowSound(*Sound, bShow, bInstant);
		return;
	}
	if (UNiagaraComponent* const Effect = Cast<UNiagaraComponent>(&Part))
	{
		ShowEffect(*Effect, bShow, bInstant);
		return;
	}
	const bool bIsSwitchable = Part.IsA<UMeshComponent>() || Part.IsA<UDecalComponent>() || Part.IsA<ULightComponent>();
	if (bIsSwitchable)
	{
		Part.SetVisibility(bShow);
	}
}

void FVelbertWorkshopParts::ShowSound(UAudioComponent& Sound, const bool bShow, const bool bInstant)
{
	using namespace VelbertWorkshopPartsConstants;
	const AActor* const Owner = Sound.GetOwner();
	// In the editor and before BeginPlay nothing sounds; BeginPlay calls again.
	if (not IsValid(Owner) || not (Owner->HasActorBegunPlay() || Owner->IsActorBeginningPlay()))
	{
		return;
	}
	if (bShow && not Sound.IsPlaying())
	{
		Sound.FadeIn(SoundFadeSeconds, FullVolume);
		return;
	}
	if (bShow || not Sound.IsPlaying())
	{
		return;
	}
	if (bInstant)
	{
		Sound.Stop();
		return;
	}
	Sound.FadeOut(SoundFadeSeconds, SilentVolume);
}

void FVelbertWorkshopParts::ShowEffect(UNiagaraComponent& Effect, const bool bShow, const bool bInstant)
{
	if (bShow)
	{
		Effect.SetVisibility(true);
		Effect.Activate();
		return;
	}
	if (bInstant)
	{
		Effect.SetVisibility(false);
		Effect.DeactivateImmediate();
		return;
	}
	Effect.Deactivate();
}
