// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWorksComponent.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVatLoop/BxpVatLoopMeshes.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailWorksClock.h"
#include "ShieldRailWorksSettings.h"
#include "ShieldRailWorksWreck.h"
#include "TimerManager.h"

namespace ShieldRailWorksPrivate
{
	constexpr float LookSeconds = 0.2f;
	constexpr float FadeSeconds = 0.5f;

	float GetClock(const UStaticMeshComponent& Machine)
	{
		const TArray<float>& Data = Machine.GetCustomPrimitiveData().Data;
		constexpr int32 Index = BxpVatLoopPrimitiveData::ClockIndex;
		return Data.IsValidIndex(Index) ? Data[Index] : 0.f;
	}
}

UShieldRailWorksComponent::UShieldRailWorksComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UShieldRailWorksComponent::BeginPlay()
{
	Super::BeginPlay();
	ABuildingExpansion* Building = GetBuilding();
	if (not IsValid(Building))
	{
		return;
	}
	Building->OnUnitDies.AddUObject(this, &UShieldRailWorksComponent::OnBuildingDies);
	GetWorld()->GetTimerManager().SetTimer(M_LookTimer, this, &UShieldRailWorksComponent::Look,
	                                       ShieldRailWorksPrivate::LookSeconds, true);
}

void UShieldRailWorksComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorld()->GetTimerManager().ClearTimer(M_LookTimer);
	if (ABuildingExpansion* Building = GetBuilding())
	{
		Building->OnUnitDies.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

ABuildingExpansion* UShieldRailWorksComponent::GetBuilding() const
{
	return Cast<ABuildingExpansion>(GetOwner());
}

const FShieldRailWorksDesign* UShieldRailWorksComponent::GetDesign() const
{
	const ABuildingExpansion* Building = GetBuilding();
	return IsValid(Building)
		       ? GetDefault<UShieldRailWorksSettings>()->FindDesign(Building->GetBuildingExpansionType())
		       : nullptr;
}

float UShieldRailWorksComponent::GetWorkPhase() const
{
	const FShieldRailWorksDesign* Design = GetDesign();
	if (Design == nullptr || M_Machines.IsEmpty() || not IsValid(M_Machines[0]))
	{
		return 0.f;
	}
	return ShieldRailWorksClock::GetPhase(ShieldRailWorksPrivate::GetClock(*M_Machines[0]), GetWorld()->GetTimeSeconds(),
	                                      Design->WorkSeconds);
}

bool UShieldRailWorksComponent::GetIsHeard() const
{
	return IsValid(M_WorkSound) && M_WorkSound->IsPlaying();
}

bool UShieldRailWorksComponent::GetHasWork() const
{
	if (const FShieldRailWorksDesign* Design = GetDesign(); Design != nullptr && Design->bWorksForTrain)
	{
		return bM_IsUnloading;
	}
	const UTrainerComponent* Trainer = GetOwner()->FindComponentByClass<UTrainerComponent>();
	if (not IsValid(Trainer) || UShieldRailSupplyComponent::GetIsCutOff(GetOwner()))
	{
		return false;
	}
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return Trainer->GetIsActiveItemCountingDown();
	}
	// A guest only knows what its menu shows.
	FTrainingOption Option;
	float Progress = 0.f;
	int32 Seconds = 0;
	return Trainer->GetShownTrainingProgress(Option, Progress, Seconds);
}

void UShieldRailWorksComponent::Look()
{
	ABuildingExpansion* Building = GetBuilding();
	const FShieldRailWorksDesign* Design = GetDesign();
	if (Design == nullptr || not RTSFunctionLibrary::RTSIsValid(Building))
	{
		return;
	}
	const bool bIsStanding = Building->GetIsStanding();
	if (bIsStanding && not bM_IsMade)
	{
		Make(*Design);
	}
	if (not bM_IsMade)
	{
		return;
	}
	if (bIsStanding != bM_IsStanding)
	{
		bM_IsStanding = bIsStanding;
		ShowStanding(*Design);
	}
	const bool bIsWorking = bIsStanding && GetHasWork();
	if (bIsWorking != bM_IsWorking)
	{
		bM_IsWorking = bIsWorking;
		ShowWork(*Design);
	}
	// The building starts its loops itself whenever it is finished; only a clock that is wrong is written.
	MoveMachines(*Design);
}

void UShieldRailWorksComponent::Make(const FShieldRailWorksDesign& Design)
{
	USceneComponent* Holder = GetBuilding()->GetBuildingMeshComponent();
	if (not IsValid(Holder))
	{
		return;
	}
	bM_IsMade = true;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(ShieldRailWorks::WorkTag))
		{
			M_Machines.Add(Mesh);
		}
	}
	const UShieldRailWorksSettings& Settings = *GetDefault<UShieldRailWorksSettings>();
	M_IdleSound = MakeSound(*Holder, Design.IdleSound.LoadSynchronous(), Design.SoundPlace, Settings.IdleVolume);
	M_WorkSound = MakeSound(*Holder, Design.WorkSound.LoadSynchronous(), Design.SoundPlace, Settings.WorkVolume);
	MakeSmokes(*Holder, Design);
	MakeLights(*Holder, Design);
}

UAudioComponent* UShieldRailWorksComponent::MakeSound(
	USceneComponent& Holder, USoundBase* Sound, const FVector& Place, const float Volume) const
{
	if (not IsValid(Sound))
	{
		return nullptr;
	}
	UAudioComponent* Audio = NewObject<UAudioComponent>(GetOwner());
	Audio->SetAutoActivate(false);
	Audio->SetSound(Sound);
	Audio->AttenuationSettings = GetDefault<UShieldRailWorksSettings>()->Attenuation.LoadSynchronous();
	Audio->SetVolumeMultiplier(Volume);
	Audio->SetupAttachment(&Holder);
	Audio->SetRelativeLocation(Place);
	Audio->RegisterComponent();
	GetOwner()->AddInstanceComponent(Audio);
	return Audio;
}

void UShieldRailWorksComponent::MakeSmokes(USceneComponent& Holder, const FShieldRailWorksDesign& Design)
{
	for (const FShieldRailWorksSmoke& Smoke : Design.Smokes)
	{
		UNiagaraComponent* Effect = NewObject<UNiagaraComponent>(GetOwner());
		Effect->SetAutoActivate(false);
		Effect->SetAsset(Smoke.Effect.LoadSynchronous());
		Effect->SetupAttachment(&Holder);
		Effect->SetRelativeLocation(Smoke.Place);
		Effect->SetRelativeScale3D(FVector(Smoke.Scale));
		Effect->RegisterComponent();
		GetOwner()->AddInstanceComponent(Effect);
		M_Smokes.Add(Effect);
	}
}

void UShieldRailWorksComponent::MakeLights(USceneComponent& Holder, const FShieldRailWorksDesign& Design)
{
	for (const FShieldRailWorksLight& Lamp : Design.Lights)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(GetOwner());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensity(0.f);
		Light->SetAttenuationRadius(Lamp.Reach);
		Light->SetLightColor(Lamp.Colour);
		Light->SetupAttachment(&Holder);
		Light->SetRelativeLocation(Lamp.Place);
		Light->RegisterComponent();
		GetOwner()->AddInstanceComponent(Light);
		M_Lights.Add(Light);
	}
}

void UShieldRailWorksComponent::ShowStanding(const FShieldRailWorksDesign& Design)
{
	ShowEffects(Design);
	if (not IsValid(M_IdleSound))
	{
		return;
	}
	if (bM_IsStanding)
	{
		M_IdleSound->FadeIn(ShieldRailWorksPrivate::FadeSeconds);
		return;
	}
	M_IdleSound->FadeOut(ShieldRailWorksPrivate::FadeSeconds, 0.f);
}

void UShieldRailWorksComponent::ShowWork(const FShieldRailWorksDesign& Design)
{
	ShowEffects(Design);
	if (not IsValid(M_WorkSound))
	{
		return;
	}
	if (not bM_IsWorking)
	{
		M_WorkSound->FadeOut(ShieldRailWorksPrivate::FadeSeconds, 0.f);
		return;
	}
	// From where the machines stopped, so that every blow is heard when it falls.
	M_WorkSound->FadeIn(ShieldRailWorksPrivate::FadeSeconds, 1.f, GetWorkPhase() * Design.WorkSeconds);
	const UShieldRailWorksSettings& Settings = *GetDefault<UShieldRailWorksSettings>();
	if (USoundBase* Start = Design.StartSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Start, M_WorkSound->GetComponentLocation(), Settings.StartVolume, 1.f, 0.f,
		                                      Settings.Attenuation.LoadSynchronous());
	}
}

void UShieldRailWorksComponent::MoveMachines(const FShieldRailWorksDesign& Design) const
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (UStaticMeshComponent* Machine : M_Machines)
	{
		if (not IsValid(Machine))
		{
			continue;
		}
		const float Clock = ShieldRailWorksPrivate::GetClock(*Machine);
		const float Wanted = bM_IsWorking
			                     ? ShieldRailWorksClock::Run(Clock, Now, Design.WorkSeconds)
			                     : ShieldRailWorksClock::Stop(Clock, Now, Design.WorkSeconds);
		if (Wanted != Clock)
		{
			Machine->SetCustomPrimitiveDataFloat(BxpVatLoopPrimitiveData::ClockIndex, Wanted);
		}
	}
}

void UShieldRailWorksComponent::ShowEffects(const FShieldRailWorksDesign& Design) const
{
	for (int32 Index = 0; Index < M_Smokes.Num() && Index < Design.Smokes.Num(); ++Index)
	{
		const bool bIsOn = bM_IsStanding && (bM_IsWorking || not Design.Smokes[Index].bOnlyAtWork);
		if (IsValid(M_Smokes[Index]) && M_Smokes[Index]->IsActive() != bIsOn)
		{
			M_Smokes[Index]->SetActive(bIsOn);
		}
	}
	for (int32 Index = 0; Index < M_Lights.Num() && Index < Design.Lights.Num(); ++Index)
	{
		const float Share = not bM_IsStanding ? 0.f : bM_IsWorking ? 1.f : Design.Lights[Index].IdleShare;
		if (IsValid(M_Lights[Index]))
		{
			M_Lights[Index]->SetIntensity(Design.Lights[Index].Intensity * Share);
		}
	}
}

void UShieldRailWorksComponent::OnBuildingDies()
{
	GetWorld()->GetTimerManager().ClearTimer(M_LookTimer);
	const ABuildingExpansion* Building = GetBuilding();
	const FShieldRailWorksDesign* Design = GetDesign();
	UStaticMeshComponent* Mesh = IsValid(Building) ? Building->GetBuildingMeshComponent() : nullptr;
	// One that is still being built has nothing to burn.
	if (not bM_IsMade || Design == nullptr || not IsValid(Mesh))
	{
		return;
	}
	bM_IsStanding = false;
	bM_IsWorking = false;
	ShowStanding(*Design);
	ShowWork(*Design);
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (UStaticMeshComponent* Part : Meshes)
	{
		Part->SetVisibility(false);
	}
	AShieldRailWorksWreck::Leave(*GetWorld(), FTransform(Mesh->GetComponentRotation(), Mesh->GetComponentLocation()),
	                             Design->Wreck.LoadSynchronous());
}
