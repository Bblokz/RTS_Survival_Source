// Copyright (C) Bas Blokzijl - All rights reserved.

// Actors and components that hang on a house: each comes down with its own section.

#include "RuinSectionComponent.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RuinSectionSet.h"
#include "TimerManager.h"

namespace RuinHangerConstants
{
	constexpr float FadeSeconds = 1.5f;
	constexpr float LifeSeconds = 3.f;
	// Inside two boxes at once: the box whose middle is nearer.
	constexpr double MiddleWeight = 0.01;
	const TCHAR* const HostTagPrefix = TEXT("SpotHost_");
	const TCHAR* const SpotTagPrefix = TEXT("SpotOf_");
	// House fires end by themselves (URTSHostBoundSpotSubsystem).
	const TCHAR* const FireTagPrefix = TEXT("SpotOf_PARATMO_");
	const FName AmbientTag = TEXT("BerlinAmbient");
	const FName PerchTag = TEXT("BerlinCrowPerch");

	bool GetIsHouseFire(const AActor& Actor)
	{
		return Actor.Tags.ContainsByPredicate([](const FName& Tag) { return Tag.ToString().StartsWith(FireTagPrefix); });
	}

	void EndActor(AActor& Actor)
	{
		Actor.DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		TInlineComponentArray<UAudioComponent*> Sounds(&Actor);
		for (UAudioComponent* const Sound : Sounds)
		{
			Sound->FadeOut(FadeSeconds, 0.f);
		}
		TInlineComponentArray<UNiagaraComponent*> Effects(&Actor);
		for (UNiagaraComponent* const Effect : Effects)
		{
			Effect->Deactivate();
		}
		TInlineComponentArray<UMeshComponent*> Meshes(&Actor);
		for (UMeshComponent* const Mesh : Meshes)
		{
			// Under the rubble by now.
			Mesh->SetVisibility(false);
		}
		Actor.SetLifeSpan(LifeSeconds);
		if (Actor.GetLocalRole() != ROLE_Authority)
		{
			// On a guest the engine starts no life span for a thing of the map.
			FTimerHandle Unused;
			Actor.GetWorldTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(&Actor, [&Actor]()
			{
				// The engine refuses to destroy a replicated thing here; hidden it is gone for the player all the same.
				Actor.SetActorHiddenInGame(true);
				Actor.Destroy();
			}), LifeSeconds, false);
		}
	}
}

int32 URuinSectionComponent::FindNearestStanding(const FVector& WorldPoint) const
{
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	const FVector Local = GetHouseTransform().InverseTransformPosition(WorldPoint);
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		const FBox Bounds = GetRow(Section).GetBounds();
		const double Distance = Bounds.ComputeSquaredDistanceToPoint(Local)
			+ RuinHangerConstants::MiddleWeight * FVector::DistSquared(Bounds.GetCenter(), Local);
		if (M_Model.GetIsWallStanding(Section) && Distance < BestDistance)
		{
			Best = Section;
			BestDistance = Distance;
		}
	}
	return Best;
}

int32 URuinSectionComponent::FindHolder(const FVector& WorldPoint) const
{
	return SectionSet->FindHolder(GetHouseTransform().InverseTransformPosition(WorldPoint), [this](const int32 Section)
	{
		return M_Model.GetIsWallStanding(Section);
	});
}

void URuinSectionComponent::AddHanger(AActor* const Actor, USceneComponent* const Component)
{
	FRuinHanger Hanger;
	Hanger.Actor = Actor;
	Hanger.Component = Component;
	Hanger.Section = FindHolder(Component != nullptr ? Component->GetComponentLocation() : Actor->GetActorLocation());
	M_Hangers.Add(Hanger);
}

void URuinSectionComponent::FindHangers()
{
	using namespace RuinHangerConstants;
	TArray<AActor*> Actors;
	GetOwner()->GetAttachedActors(Actors);
	// Sounds and smoke of the house are not always attached; they carry one of its keys.
	TArray<FName> SpotTags;
	for (const FName& Tag : GetOwner()->Tags)
	{
		const FString Text = Tag.ToString();
		if (Text.StartsWith(HostTagPrefix))
		{
			SpotTags.Add(FName(*(FString(SpotTagPrefix) + Text.RightChop(FCString::Strlen(HostTagPrefix)))));
		}
	}
	for (TActorIterator<AActor> It(GetWorld()); It && not SpotTags.IsEmpty(); ++It)
	{
		if (SpotTags.ContainsByPredicate([&It](const FName& Tag) { return It->ActorHasTag(Tag); }))
		{
			Actors.AddUnique(*It);
		}
	}
	for (AActor* const Actor : Actors)
	{
		if (IsValid(Actor) && not GetIsHouseFire(*Actor))
		{
			AddHanger(Actor, nullptr);
		}
	}
	TInlineComponentArray<USceneComponent*> Components(GetOwner());
	for (USceneComponent* const Component : Components)
	{
		if (Component->ComponentHasTag(AmbientTag) || Component->ComponentHasTag(PerchTag))
		{
			AddHanger(nullptr, Component);
		}
	}
}

void URuinSectionComponent::TakeHangersAlong(const int32 Section) const
{
	UStaticMeshComponent* const Mesh = GetSectionMesh(Section);
	if (Mesh == nullptr)
	{
		return;
	}
	for (const FRuinHanger& Hanger : M_Hangers)
	{
		USceneComponent* const Root = Hanger.Actor.IsValid() ? Hanger.Actor->GetRootComponent() : Hanger.Component.Get();
		if (Hanger.Section != Section || Root == nullptr)
		{
			continue;
		}
		Root->SetMobility(EComponentMobility::Movable);
		Root->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void URuinSectionComponent::EndHangers(const int32 Section, const bool bSilent) const
{
	for (const FRuinHanger& Hanger : M_Hangers)
	{
		if (Hanger.Section != Section)
		{
			continue;
		}
		if (USceneComponent* const Component = Hanger.Component.Get())
		{
			Component->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Component->Deactivate();
			Component->SetVisibility(false, true);
		}
		AActor* const Actor = Hanger.Actor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		if (bSilent)
		{
			// A guest that joins later never saw it hang there.
			Actor->Destroy();
			continue;
		}
		RuinHangerConstants::EndActor(*Actor);
	}
}
