// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/GA_RadixiteNuke.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"

void UGA_RadixiteNuke::ExecuteAbilityAtLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	ResetAbilityEndedBroadcast();
	FVector GroundZero;
	GlobalAbilityHelpers::TryFindGroundLocation(this, TargetLocation, GroundZero);

	TWeakObjectPtr<UGA_RadixiteNuke> WeakThis(this);
	M_LoadHandles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(
		GetAssetsToLoad(),
		FStreamableDelegate::CreateLambda([WeakThis, GroundZero]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnAssetsLoaded(GroundZero);
			}
		})));
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		NetNoteCast(GroundZero, {}, 0, true);
	}
	PlayExecutionLook(GroundZero);
}

void UGA_RadixiteNuke::BeginDestroy()
{
	M_LoadHandles.Reset();
	Super::BeginDestroy();
}

void UGA_RadixiteNuke::OnAssetsLoaded(const FVector& GroundZero)
{
	UWorld* World = GetWorld();
	ARadixiteNuke* Nuke = IsValid(World)
		                      ? World->SpawnActor<ARadixiteNuke>(ARadixiteNuke::StaticClass(), GroundZero,
		                                                         FRotator::ZeroRotator)
		                      : nullptr;
	if (not IsValid(Nuke))
	{
		BroadcastAbilityEnded();
		return;
	}
	const FGlobalAbilityAreaAimSettings& AreaAim = M_AimSettings.AreaAim;
	Nuke->StartNuke(GroundZero, AreaAim.AreaRadius, AreaAim.InnerRadius, M_NukeSettings, M_NukeVisuals,
	                static_cast<uint8>(GetOwningPlayer()));
	GiveOwnerVisionOfBlast(GroundZero);
	BroadcastAbilityEnded();
}

void UGA_RadixiteNuke::GiveOwnerVisionOfBlast(const FVector& GroundZero) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	AGlobalAbilityVisionBubble* Bubble = World->SpawnActor<AGlobalAbilityVisionBubble>(
		AGlobalAbilityVisionBubble::StaticClass(), GroundZero, FRotator::ZeroRotator);
	if (not IsValid(Bubble))
	{
		return;
	}
	// The player who fired it should see the result, also when it lands deep in the fog; a warhead without
	// radiation still leaves the blast in view for a while.
	constexpr float MinVisionAfterBlastSeconds = 8.f;
	Bubble->StartVision(M_AimSettings.AreaAim.AreaRadius,
	                    M_NukeSettings.WarningSeconds
	                    + FMath::Max(M_NukeSettings.RadiationSeconds, MinVisionAfterBlastSeconds),
	                    static_cast<uint8>(GetOwningPlayer()));
}

TArray<FSoftObjectPath> UGA_RadixiteNuke::GetAssetsToLoad() const
{
	TArray<FSoftObjectPath> Assets = {
		M_NukeVisuals.WarheadMesh.ToSoftObjectPath(),
		M_NukeVisuals.WarheadTrailEffect.ToSoftObjectPath(),
		M_NukeVisuals.WarheadSmokeTrailEffect.ToSoftObjectPath(),
		M_NukeVisuals.DetonationEffect.ToSoftObjectPath(),
		M_NukeVisuals.RadiationEffect.ToSoftObjectPath(),
		M_NukeVisuals.WarningAreaMaterial.ToSoftObjectPath(),
		M_NukeVisuals.ShockwaveMaterial.ToSoftObjectPath(),
		M_NukeVisuals.ScarMaterial.ToSoftObjectPath(),
		M_NukeVisuals.WarningSound.ToSoftObjectPath(),
		M_NukeVisuals.DetonationSound.ToSoftObjectPath(),
		M_NukeVisuals.Crater.PitDecalMaterial.ToSoftObjectPath(),
		M_NukeVisuals.Crater.RimMaterial.ToSoftObjectPath()
	};
	// The layers spawn later from timers with .Get(): they have to be in memory by then.
	for (const FRadixiteNukeDetonationLayer& Layer : M_NukeVisuals.DetonationLayers)
	{
		Assets.Add(Layer.Effect.ToSoftObjectPath());
	}
	for (const FRadixiteNukeDelayedSound& DelayedSound : M_NukeVisuals.AfterBlastSounds)
	{
		Assets.Add(DelayedSound.Sound.ToSoftObjectPath());
	}
	const FRadixiteNukeDebrisRainSettings& DebrisRain = M_NukeVisuals.DebrisRain;
	for (const TSoftObjectPtr<UStaticMesh>& StoneMesh : DebrisRain.Meshes)
	{
		Assets.Add(StoneMesh.ToSoftObjectPath());
	}
	Assets.Add(DebrisRain.LandingEffect.ToSoftObjectPath());
	Assets.Add(DebrisRain.LandingSound.ToSoftObjectPath());
	return Assets;
}

void UGA_RadixiteNuke::NetCopy_Strike(const FVector& Point, const FVector& End, const uint8 Player)
{
	const TWeakObjectPtr<UGA_RadixiteNuke> WeakAbility(this);
	M_LoadHandles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(
		GetAssetsToLoad(), FStreamableDelegate::CreateLambda([WeakAbility, Point, Player]()
		{
			const auto* Ability = WeakAbility.Get();
			UWorld* World = Ability ? Ability->GetWorld() : nullptr;
			if (not FRTSNetRole::GetIsConnectedClient(World))
			{
				return;
			}
			auto* Nuke = World->SpawnActor<ARadixiteNuke>(Point, FRotator::ZeroRotator);
			if (IsValid(Nuke))
			{
				Nuke->StartNuke(Point, Ability->M_AimSettings.AreaAim.AreaRadius, Ability->M_AimSettings.AreaAim.InnerRadius,
				                Ability->M_NukeSettings, Ability->M_NukeVisuals, Player);
			}
		})));
}
