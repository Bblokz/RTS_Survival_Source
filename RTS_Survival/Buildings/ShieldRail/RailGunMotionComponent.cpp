// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RailGunMotionComponent.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RailGunMotionPrivate
{
	// A part that is not where its next motion begins goes there in this time.
	constexpr float BlendSeconds = 0.25f;

	float GetRestValue(const ERailGunMotionAxis Axis)
	{
		return Axis == ERailGunMotionAxis::Visible || Axis == ERailGunMotionAxis::Stretch ? 1.f : 0.f;
	}

	USceneComponent* FindTagged(const AActor* Actor, const FName Tag)
	{
		return IsValid(Actor) ? Actor->FindComponentByTag<USceneComponent>(Tag) : nullptr;
	}
}

URailGunMotionComponent::URailGunMotionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

float URailGunMotionComponent::Sample(const TArray<FVector2D>& Keys, const float Share, const bool bIsStep)
{
	if (Keys.IsEmpty())
	{
		return 0.f;
	}
	const int32 Next = Keys.IndexOfByPredicate([Share](const FVector2D& Key) { return Key.X > Share; });
	if (Next == 0)
	{
		return Keys[0].Y;
	}
	if (Next == INDEX_NONE)
	{
		return Keys.Last().Y;
	}
	const FVector2D& From = Keys[Next - 1];
	const FVector2D& To = Keys[Next];
	return bIsStep ? From.Y : FMath::Lerp(From.Y, To.Y, FMath::SmoothStep(From.X, To.X, static_cast<double>(Share)));
}

URailGunMotionComponent::FPart* URailGunMotionComponent::FindPart(const FName Tag)
{
	if (FPart* Known = M_Parts.Find(Tag))
	{
		return Known->Component.IsValid() ? Known : nullptr;
	}
	const AActor* Turret = GetOwner();
	USceneComponent* Component = RailGunMotionPrivate::FindTagged(Turret, Tag);
	if (not IsValid(Component))
	{
		Component = RailGunMotionPrivate::FindTagged(Turret->GetParentActor(), Tag);
	}
	if (not IsValid(Component))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Rail gun %s has no part with the tag %s"),
		                                                *GetNameSafe(Turret), *Tag.ToString()));
		return nullptr;
	}
	Component->SetMobility(EComponentMobility::Movable);
	FPart& Part = M_Parts.Add(Tag);
	Part.Component = Component;
	Part.Rest = Component->GetRelativeTransform();
	return &Part;
}

void URailGunMotionComponent::Play(const FName Motion, const float Seconds)
{
	const FRailGunMotion* Found = Motions.FindByPredicate([Motion](const FRailGunMotion& Each)
	{
		return Each.Name == Motion;
	});
	if (Found == nullptr)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Rail gun %s has no motion %s"),
		                                                *GetNameSafe(GetOwner()), *Motion.ToString()));
		return;
	}
	M_Running = Found;
	M_Age = 0.f;
	M_Seconds = FMath::Max(Seconds > 0.f ? Seconds : Found->Seconds, 0.05f);
	M_StartValues.Reset();
	for (const FRailGunMotionTrack& Track : Found->Tracks)
	{
		const FPart* Part = FindPart(Track.Part);
		const float* Value = Part == nullptr ? nullptr : Part->Values.Find(Track.Axis);
		M_StartValues.Add(Value == nullptr ? RailGunMotionPrivate::GetRestValue(Track.Axis) : *Value);
	}
	SetComponentTickEnabled(true);
}

void URailGunMotionComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (M_Running == nullptr)
	{
		SetComponentTickEnabled(false);
		return;
	}
	M_Age += DeltaTime;
	const float Share = FMath::Clamp(M_Age / M_Seconds, 0.f, 1.f);
	const float Blend = FMath::Clamp(M_Age / FMath::Min(RailGunMotionPrivate::BlendSeconds, M_Seconds), 0.f, 1.f);
	TSet<FName> Moved;
	for (int32 Index = 0; Index < M_Running->Tracks.Num(); ++Index)
	{
		const FRailGunMotionTrack& Track = M_Running->Tracks[Index];
		FPart* Part = FindPart(Track.Part);
		if (Part == nullptr)
		{
			continue;
		}
		const bool bIsStep = Track.Axis == ERailGunMotionAxis::Visible;
		const float Value = Sample(Track.Keys, Share, bIsStep);
		Part->Values.Add(Track.Axis, bIsStep ? Value : FMath::Lerp(M_StartValues[Index], Value, Blend));
		Moved.Add(Track.Part);
	}
	for (const FName Tag : Moved)
	{
		Apply(M_Parts[Tag]);
	}
	if (M_Age >= M_Seconds)
	{
		M_Running = nullptr;
		SetComponentTickEnabled(false);
	}
}

void URailGunMotionComponent::Apply(const FPart& Part) const
{
	USceneComponent* Component = Part.Component.Get();
	if (not IsValid(Component))
	{
		return;
	}
	const auto Get = [&Part](const ERailGunMotionAxis Axis)
	{
		const float* Value = Part.Values.Find(Axis);
		return Value == nullptr ? RailGunMotionPrivate::GetRestValue(Axis) : *Value;
	};
	const FVector Shift(Get(ERailGunMotionAxis::X), Get(ERailGunMotionAxis::Y), Get(ERailGunMotionAxis::Z));
	const FRotator Turn(Get(ERailGunMotionAxis::Pitch),
	                    Get(ERailGunMotionAxis::Yaw), Get(ERailGunMotionAxis::Roll));
	FVector Scale = Part.Rest.GetScale3D();
	Scale.Z *= Get(ERailGunMotionAxis::Stretch);
	Component->SetRelativeTransform(FTransform(Part.Rest.GetRotation() * Turn.Quaternion(),
	                                           Part.Rest.GetLocation() + Shift, Scale));
	const bool bShow = Get(ERailGunMotionAxis::Visible) > 0.5f;
	// Not the visible flag: the building switches that for all its parts when it is built and packed up.
	if (Part.Values.Contains(ERailGunMotionAxis::Visible) && Component->bHiddenInGame == bShow)
	{
		Component->SetHiddenInGame(not bShow, true);
	}
}
