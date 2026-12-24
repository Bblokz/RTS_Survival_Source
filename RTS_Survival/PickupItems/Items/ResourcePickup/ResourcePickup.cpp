// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "RTS_Survival/PickupItems/Items/ResourcePickup/ResourcePickup.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetLoadedAsset.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/PrimitiveComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

AResourcePickup::AResourcePickup(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
}

void AResourcePickup::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	PostInitialize_SetupTriggerCircle();
}

void AResourcePickup::BeginPlay()
{
	Super::BeginPlay();

	BeginPlay_CachePlayerResourceManager();
	BeginPlay_CacheAnimatedTextManager();
}

void AResourcePickup::PostInitialize_SetupTriggerCircle()
{
	TArray<UPrimitiveComponent*> PrimitiveComponents;
	GetComponents<UPrimitiveComponent>(PrimitiveComponents);

	for (UPrimitiveComponent* PrimitiveComponent : PrimitiveComponents)
	{
		if (not IsValid(PrimitiveComponent))
		{
			continue;
		}

		const FString ComponentName = PrimitiveComponent->GetName();
		if (not ComponentName.Contains(TEXT("Circle")))
		{
			continue;
		}

		M_TriggerCircle = PrimitiveComponent;
		break;
	}

	if (not GetIsValidTriggerCircle())
	{
		return;
	}

	const auto Overlap = (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
		? ETriggerOverlapLogic::OverlapBoth : ETriggerOverlapLogic::OverlapPlayer;
	FRTS_CollisionSetup::SetupTriggerOverlapCollision(M_TriggerCircle, Overlap);
	M_TriggerCircle->OnComponentBeginOverlap.AddDynamic(this, &AResourcePickup::OnTriggerBeginOverlap);
}

void AResourcePickup::BeginPlay_CachePlayerResourceManager()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_PlayerResourceManager = FRTS_Statics::GetPlayerResourceManager(this);
	(void)GetIsValidPlayerResourceManager();
}

void AResourcePickup::BeginPlay_CacheAnimatedTextManager()
{
	M_AnimatedTextManager = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(this);
}

void AResourcePickup::OnTriggerBeginOverlap(UPrimitiveComponent* /*OverlappedComponent*/,
	AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/,
	int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/,
	const FHitResult& /*SweepResult*/)
{
	// A client collects no pickup: it grants no resources and the pickup stays until the host removes it.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (bM_HasBeenCollected)
	{
		return;
	}

	if (not GetIsItemEnabled())
	{
		return;
	}

	if (not IsValid(OtherActor) || OtherActor == this)
	{
		return;
	}

	URTSComponent* RTSComponent = OtherActor->FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent))
	{
		return;
	}

	const int32 PickingPlayer = RTSComponent->GetOwningPlayer();
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
		? not FRTSPlayerStates::HasPlayerState(this, PickingPlayer) : PickingPlayer != RTSPlayers::HumanPlayer)
	{
		return;
	}

	HandlePickupByPlayerUnit(PickingPlayer);
}

void AResourcePickup::HandlePickupByPlayerUnit(const int32 Player)
{
	const bool bNetworked = (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()));
	if (bNetworked)
	{
		M_PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, Player);
	}
	if (not GrantResourcesToPlayer())
	{
		return;
	}

	bM_HasBeenCollected = true;
	SetItemDisabled();

	if (bNetworked && not FRTSPlayerStates::IsLocalPlayer(this, Player))
	{
		RTSWorldEvent::OwnerOneShot(*this, uint8(Player), ERTSNetOneShot::PickupTaken, uint8(Player));
		if (IsA<ASupplyCratePickup>() && Player == FRTSMatchSlots::Guest)
		{
			NetTellGain();
		}
	}
	NetCopy_Pickup(uint8(Player));
	Destroy();
}

namespace ResourcePickupNet
{
	constexpr int32 LineShift = 4;
	constexpr uint8 TypeMask = 15;
}

void AResourcePickup::NetTellGain() const
{
	FRTSNetCue Cue;
	Cue.Point = GetActorLocation();
	Cue.Kind = ERTSNetCue::ResourceGain;
	int32 Line = 0;
	for (const ERTSResourceType Type : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
	                                    ERTSResourceType::Resource_VehicleParts})
	{
		Cue.Amount = GetConfiguredResourceAmount(Type);
		if (Cue.Amount > 0)
		{
			Cue.Param = uint8(Type) | uint8(Line++ << ResourcePickupNet::LineShift);
			FRTSNetCues::NoteAt(GetWorld(), Cue);
		}
	}
	Cue.Param = 0;
	Cue.Kind = ERTSNetCue::SoundAt;
	Cue.Amount = RTSNetLoadedAsset::Key(PickupSettings.PickupSound);
	if (Cue.Amount != 0)
	{
		FRTSNetCues::NoteAt(GetWorld(), Cue);
	}
	Cue.Kind = ERTSNetCue::EffectAt;
	Cue.Amount = RTSNetLoadedAsset::Key(PickupSettings.PickupNiagaraSystem);
	if (Cue.Amount != 0)
	{
		FRTSNetCues::NoteAt(GetWorld(), Cue);
	}
}

void AResourcePickup::NetCopy_ShowGain(const FRTSNetCuePlayArgs& Args)
{
	auto* const Texts = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(&Args.World);
	if (Args.bEndStateOnly || not IsValid(Texts) || not Args.Cue.Point.IsSet())
	{
		return;
	}
	// A crate keeps the text settings of its class.
	const FResourcePickupSettings& Settings = GetDefault<ASupplyCratePickup>()->PickupSettings;
	FRTSVerticalSingleResourceTextSettings Text;
	Text.ResourceType = ERTSResourceType(Args.Cue.Param & ResourcePickupNet::TypeMask);
	Text.AddOrSubtractAmount = Args.Cue.Amount;
	const int32 Line = Args.Cue.Param >> ResourcePickupNet::LineShift;
	const FVector Place = Args.Cue.Point.GetValue() + Settings.VerticalTextOffset
		+ FVector(0.f, 0.f, Settings.VerticalTextLineSpacing * Line);
	constexpr float WrapWidth = 300.f;
	(void)Texts->ShowSingleAnimatedResourceText(Text, Place, true, WrapWidth, ETextJustify::Center,
	                                            Settings.VerticalTextSettings);
}

bool AResourcePickup::GrantResourcesToPlayer() const
{
	if (not GetIsValidPlayerResourceManager())
	{
		return false;
	}

	UPlayerResourceManager* const PlayerResourceManager = M_PlayerResourceManager.Get();

	for (const TPair<ERTSResourceType, int32>& ResourceCostPair : PickupSettings.ResourceGain.ResourceCosts)
	{
		if (ResourceCostPair.Value <= 0)
		{
			continue;
		}

		if (not PlayerResourceManager->AddResource(ResourceCostPair.Key, ResourceCostPair.Value))
		{
			RTSFunctionLibrary::ReportError(
				TEXT("AResourcePickup failed to add resource amount to player.")
				TEXT("\n Function: GrantResourcesToPlayer")
				TEXT("\n Actor: ") + GetName());
			return false;
		}
	}

	return true;
}

void AResourcePickup::PlayPickupSoundAtActorLocation() const
{
	if (not IsValid(PickupSettings.PickupSound))
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(
		this,
		PickupSettings.PickupSound,
		GetActorLocation(),
		FRotator::ZeroRotator,
		1.f,
		1.f,
		0.f,
		PickupSettings.PickupSoundAttenuation,
		PickupSettings.PickupSoundConcurrency);
}

void AResourcePickup::SpawnPickupNiagaraAtActorLocation() const
{
	if (not IsValid(PickupSettings.PickupNiagaraSystem))
	{
		return;
	}

	UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(),
		PickupSettings.PickupNiagaraSystem,
		GetActorLocation());
}

void AResourcePickup::ShowVerticalResourceGainText() const
{
	if (not GetIsValidAnimatedTextManager())
	{
		return;
	}

	constexpr ERTSResourceType DisplayOrder[] = {
		ERTSResourceType::Resource_Radixite,
		ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts
	};

	int32 DisplayLineIndex = 0;
	for (const ERTSResourceType ResourceType : DisplayOrder)
	{
		const int32 ResourceAmount = GetConfiguredResourceAmount(ResourceType);
		if (ResourceAmount <= 0)
		{
			continue;
		}

		FRTSVerticalSingleResourceTextSettings ResourceTextSettings;
		ResourceTextSettings.ResourceType = ResourceType;
		ResourceTextSettings.AddOrSubtractAmount = ResourceAmount;

		const FVector TextLocation = GetActorLocation()
			+ PickupSettings.VerticalTextOffset
			+ FVector(0.f, 0.f, PickupSettings.VerticalTextLineSpacing * DisplayLineIndex);

		(void)M_AnimatedTextManager->ShowSingleAnimatedResourceText(
			ResourceTextSettings,
			TextLocation,
			true,
			300.f,
			ETextJustify::Center,
			PickupSettings.VerticalTextSettings);

		++DisplayLineIndex;
	}
}

int32 AResourcePickup::GetConfiguredResourceAmount(const ERTSResourceType ResourceType) const
{
	if (const int32* ResourceAmount = PickupSettings.ResourceGain.ResourceCosts.Find(ResourceType))
	{
		return *ResourceAmount;
	}

	return 0;
}

bool AResourcePickup::GetIsValidTriggerCircle() const
{
	if (IsValid(M_TriggerCircle))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		TEXT("M_TriggerCircle"),
		TEXT("GetIsValidTriggerCircle"),
		this);

	return false;
}

bool AResourcePickup::GetIsValidPlayerResourceManager() const
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	if (M_PlayerResourceManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		TEXT("M_PlayerResourceManager"),
		TEXT("GetIsValidPlayerResourceManager"),
		this);

	return false;
}

bool AResourcePickup::GetIsValidAnimatedTextManager() const
{
	if (M_AnimatedTextManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportWarning(
		TEXT("AResourcePickup has no AnimatedTextWidgetPoolManager cached; skipping resource pickup text."));

	return false;
}
