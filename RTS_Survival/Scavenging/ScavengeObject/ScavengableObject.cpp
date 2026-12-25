#include "ScavengableObject.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/GameUI/MiniMap/MapObjectFilters/RTSMapObjectFilterSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/RTSGamePlayTags/FRTSGamePlayTags.h"
#include "RTS_Survival/RTSGamePlayTags/FRTSGamePlayTagsBPLibrary.h"
#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Scavenging/ProjectSettings/ScavengingSettings.h"
#include "RTS_Survival/Scavenging/ScavengeRewardWidget/ScavRewardWidgetComp/ScavRewardComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
AScavengeableObject::AScavengeableObject(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
}
void AScavengeableObject::StartScavengeTimer(const TObjectPtr<ASquadController> ScavengingSquadController,
                                             const float ScavengeDuration)
{
	// A client starts no scavenging: the object is claimed, emptied and rewarded by the host.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not StartScavTimer_EnsureAliveScavObj(ScavengingSquadController))
	{
		return;
	}
	if (GetWorld()->GetTimerManager().IsTimerActive(M_ScavengeTimerHandle))
	{
		// Timer is already active, do nothing
		return;
	}
	// Save the scavenging squad
	M_ScavengingSquad = ScavengingSquadController;
	M_ScavengingPlayer = FRTSPlayers::GetOwningPlayerOfActor(ScavengingSquadController.Get());
	M_ActiveScavengeRewardMultiplier = IsValid(ScavengingSquadController)
		                                    ? ScavengingSquadController->GetScavengeRewardMultiplier()
		                                    : 1.f;
	StartScavengeTimerAndProgressBar(ScavengeDuration);
}
bool AScavengeableObject::StartHarvesterScavengeTimer(UHarvesterScavengeComponent* ScavengingHarvester,
                                                      const float ScavengeDuration)
{
	// A client starts no scavenging and claims nothing: answered as an object that cannot be scavenged now.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	if (not IsValid(ScavengingHarvester) || not IsUnitAlive() || not GetCanHarvesterScavenge())
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (not World || World->GetTimerManager().IsTimerActive(M_ScavengeTimerHandle))
	{
		return false;
	}
	// Squads use SetIsScavengeEnabled(false) as they arrive; the harvester claims the object here.
	SetIsScavengeEnabled(false);
	M_ScavengingSquad = nullptr;
	M_ScavengingHarvester = ScavengingHarvester;
	M_ScavengingPlayer = FRTSPlayers::GetOwningPlayerOfActor(ScavengingHarvester->GetOwner());
	bM_IsHarvesterScavenging = true;
	M_ActiveScavengeRewardMultiplier = ScavengingHarvester->GetScavengeRewardMultiplier();
	StartScavengeTimerAndProgressBar(ScavengeDuration);
	return true;
}
void AScavengeableObject::PauseHarvesterScavenging(const UHarvesterScavengeComponent* RequestingHarvester)
{
	if (not bM_IsHarvesterScavenging || M_ScavengingHarvester.Get() != RequestingHarvester)
	{
		return;
	}
	bM_IsHarvesterScavenging = false;
	M_ScavengingHarvester.Reset();
	UWorld* World = GetWorld();
	if (not World || not IsUnitAlive() || not World->GetTimerManager().IsTimerActive(M_ScavengeTimerHandle))
	{
		return;
	}
	M_ScavengeTimeLeft -= (World->GetTimeSeconds() - M_ScavengeStartTime);
	World->GetTimerManager().ClearTimer(M_ScavengeTimerHandle);
	SetIsScavengeEnabled(true);
	if (IsValid(M_ProgressBarWidget))
	{
		constexpr bool bHideBarWhilePaused = true;
		M_ProgressBarWidget->PauseProgressBar(bHideBarWhilePaused);
	}
}
bool AScavengeableObject::GetCanHarvesterScavenge() const
{
	return GetCanScavenge() && not bConsumeSquadWhenFinished && not GetIsScavengedOrDestroyed();
}

AActor* AScavengeableObject::FindScavenger() const
{
	if (bM_IsHarvesterScavenging)
	{
		return M_ScavengingHarvester.IsValid() ? M_ScavengingHarvester->GetOwner() : nullptr;
	}
	return M_ScavengingSquad;
}

void AScavengeableObject::StartScavengeTimerAndProgressBar(const float ScavengeDuration)
{
	// Calculate remaining scavenge time
	if (M_ScavengeTimeLeft <= 0.0f)
	{
		M_ScavengeTimeLeft = ScavengeDuration;
		if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
		{
			M_NetDuration = ScavengeDuration;
		}
		URTSMatchEventSubsystem::ReportScavenging(*this, FindScavenger(), ERTSMatchEventStage::Started, FRTSPlayers::CommandOwner(M_ScavengingPlayer));
	}
	// Start the scavenging timer
	GetWorld()->GetTimerManager().SetTimer(M_ScavengeTimerHandle, this, &AScavengeableObject::OnScavengingComplete,
	                                       M_ScavengeTimeLeft, false);
	// Record the start time
	M_ScavengeStartTime = GetWorld()->GetTimeSeconds();
	// Start the progress bar
	if (EnsureIsValidProgressBarWidget())
	{
		if (not RTSPlayerOneUI::ShowsProgressOf(this, M_ScavengingPlayer))
		{
			M_ProgressBarWidget->StopProgressBar();
			return;
		}
		// Initialize the progress bar widget
		// Assuming the MeshComp is the progress bar's mesh component
		M_ProgressBarWidget->StartProgressBar(M_ScavengeTimeLeft);
	}
}
void AScavengeableObject::PauseScavenging(const TObjectPtr<ASquadController>& RequestingSquadController)
{
	if (not GetWorld())
	{
		return;
	}
	// A harvester holds the object; only it may pause (PauseHarvesterScavenging).
	if (bM_IsHarvesterScavenging)
	{
		return;
	}
	// Only the active scavenging squad may pause.
	if (not EnsureRequestingSquadIsActiveScavenger(RequestingSquadController))
	{
		if (bM_IsScavengeEnabled) { return; } // already available; nothing to do
		const FString Scavenger = GetIsValidScavengingSquad() ? M_ScavengingSquad->GetName() : "Invalid";
		const FString Requester = IsValid(RequestingSquadController) ? RequestingSquadController->GetName() : "Invalid";
		RTSFunctionLibrary::ReportError("PauseScavenging requested by non-active squad.\n Scavenging: " + Scavenger +
			"\n Requesting: " + Requester + "\n Object: " + GetName());
		return;
	}
	// If object is dead or no timer is running, nothing to pause.
	if (not IsUnitAlive() || not GetWorld()->GetTimerManager().IsTimerActive(M_ScavengeTimerHandle))
	{
		return;
	}
	// Pause the scavenging timer
	if (GetWorld()->GetTimerManager().IsTimerActive(M_ScavengeTimerHandle))
	{
		// Calculate the remaining time
		M_ScavengeTimeLeft -= (GetWorld()->GetTimeSeconds() - M_ScavengeStartTime);
		GetWorld()->GetTimerManager().ClearTimer(M_ScavengeTimerHandle);
	}
	// Re-enable the scavengeable object
	SetIsScavengeEnabled(true);
	// Pause the progress bar
	if (IsValid(M_ProgressBarWidget))
	{
		constexpr bool bHideBarWhilePaused = true;
		M_ProgressBarWidget->PauseProgressBar(bHideBarWhilePaused);
	}

	// Reset the scavenging squad
	M_ScavengingSquad = nullptr;
}


float AScavengeableObject::GetScavengeTimeLeft() const
{
	// Get the time left for scavenging to complete
	if (GetWorld()->GetTimerManager().IsTimerActive(M_ScavengeTimerHandle))
	{
		return GetWorld()->GetTimerManager().GetTimerRemaining(M_ScavengeTimerHandle);
	}
	// Timer is not active, this is the time left after pausing.
	return M_ScavengeTimeLeft;
}

bool AScavengeableObject::EnsureIsValidProgressBarWidget() const
{
	if (not IsValid(M_ProgressBarWidget))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "ProgressBarWidget", "EnsureIsValidProgressBarWidget");
		return false;
	}
	return true;
}

bool AScavengeableObject::StartScavTimer_EnsureAliveScavObj(const TObjectPtr<ASquadController>& ScavengingSquad)
{
	if (IsUnitAlive())
	{
		return true;
	}
	const FString SquadName = IsValid(ScavengingSquad) ? ScavengingSquad->GetName() : "Invalid";
	RTSFunctionLibrary::ReportError("Squad attempted to start scavenging on a dead scavengable object!"
		"\n terminating action."
		"\n Scavenging squad: " + SquadName);
	if (IsValid(ScavengingSquad))
	{
		// Sets scav object to active again.
		ScavengingSquad->OnScavengingComplete();
		bM_IsScavengeEnabled = false;
	}
	return false;
}

bool AScavengeableObject::EnsureRequestingSquadIsActiveScavenger(
	const TObjectPtr<ASquadController>& RequestingSquadController) const
{
	if (GetIsValidScavengingSquad() && M_ScavengingSquad == RequestingSquadController)
	{
		return true;
	}
	return false;
}

void AScavengeableObject::OnScavengingComplete()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// Below nobody scavenges it any more, and the squad can be used up.
	const TWeakObjectPtr<AActor> Scavenger = FindScavenger();
	if (bM_IsHarvesterScavenging)
	{
		HandleScavengeCompletionForHarvester();
	}
	else
	{
		if (IsValid(M_ScavengingSquad))
		{
			OnScavengeCompletedBySquad(*M_ScavengingSquad);
		}
		HandleScavengeCompletionForSquad();
	}
	DisableProgressBarAndTimers();

	if (not IsUnitAlive())
	{
		RTSFunctionLibrary::ReportError("Scavenging completed on dead scav object! "
			"\n Stopping scavenging squad without giving rewards.");
		return;
	}

	if (bGivePlayerResourceRewards)
	{
		// Player obtains scavenging resources.
		RandomRewardPlayer();
	}

	// The widget lists what a player received; an AI or neutral scavenger received nothing.
	const int32 RewardPlayer = FRTSPlayers::CommandOwner(M_ScavengingPlayer);
	if (FRTSPlayers::IsHumanPlayer(RewardPlayer) && (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
		&& not FRTSPlayerStates::IsLocalPlayer(this, RewardPlayer))
	{
		NetNoteReward(RewardPlayer);
	}
	else if (FRTSPlayerStates::HasPlayerState(this, RewardPlayer))
	{
		AsyncLoadAndCreateRewardWidget();
	}

	BroadcastScavengedOrDestroyedOnce();
	OnScavenged.Broadcast();
	URTSMatchEventSubsystem::ReportScavenging(*this, Scavenger.Get(), ERTSMatchEventStage::Finished, RewardPlayer);

	// Trigger destruction in ADestructibleActor with BP_OnUnitDies event for collapse mesh or swap mesh logic.
	// Sets unit's bIsAlive=false;
	TriggerDestroyActor(ERTSDeathType::Scavenging);
}

void AScavengeableObject::DisableProgressBarAndTimers()
{
	// Stop the progress bar
	if (IsValid(M_ProgressBarWidget))
	{
		M_ProgressBarWidget->StopProgressBar();
	}

	// Clear the timer
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ScavengeTimerHandle);
	}
}

void AScavengeableObject::OnRewardWidgetClassLoaded()
{
	CreateRewardWidgetComponent();
}

const FName AScavengeableObject::ScavengeMeshOverrideTag = TEXT("ScavengeMeshOverride");

void AScavengeableObject::PostInit_ApplyScavengeMeshOverride()
{
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(this);
	for (UStaticMeshComponent* Candidate : MeshComponents)
	{
		if (not IsValid(Candidate) || not Candidate->ComponentHasTag(ScavengeMeshOverrideTag)
			|| Candidate == M_ScavengeMeshComp)
		{
			continue;
		}
		// The part the Blueprint picked keeps the collision of a scavenge mesh: wrecks rely on it for hits.
		if (IsValid(M_ScavengeMeshComp))
		{
			FRTS_CollisionSetup::SetupScavengeableObjectCollision(M_ScavengeMeshComp);
			M_ScavengeFootprintMeshComp = M_ScavengeMeshComp;
		}
		M_ScavengeMeshComp = Candidate;
		return;
	}
}

UStaticMeshComponent* AScavengeableObject::FindScavengeMeshComponent() const
{
	// Prefer explicit tagging over “first mesh” heuristics.
	TArray<UStaticMeshComponent*> StaticMeshComponents;
	GetComponents<UStaticMeshComponent>(StaticMeshComponents);

	for (UStaticMeshComponent* const Candidate : StaticMeshComponents)
	{
		if (IsValid(Candidate) && FRTSGamePlayTagsHelpers::DoesComponentHaveScavengeTag(Candidate))
		{
			return Candidate;
		}
	}

	return nullptr;
}

void AScavengeableObject::ExtractScavengeSocketNames(
	const UStaticMeshComponent& InMeshComponent,
	TArray<FName>& OutSocketNames) const
{
	OutSocketNames.Reset();

	const UStaticMesh* const StaticMesh = InMeshComponent.GetStaticMesh();
	if (not IsValid(StaticMesh))
	{
		return;
	}

	// Access mesh's sockets directly
	const TArray<TObjectPtr<UStaticMeshSocket>>& MeshSockets = StaticMesh->Sockets;

	constexpr TCHAR SearchSubstring[] = TEXT("scav");

	for (const TObjectPtr<UStaticMeshSocket>& Socket : MeshSockets)
	{
		if (not IsValid(Socket))
		{
			continue;
		}

		const FString SocketString = Socket->SocketName.ToString();

		// Case-insensitive substring search
		if (SocketString.Contains(SearchSubstring, ESearchCase::IgnoreCase, ESearchDir::FromStart))
		{
			OutSocketNames.Add(Socket->SocketName);
		}
	}
}


bool AScavengeableObject::GetIsValidMeshComp(const FString& InContext) const
{
	if (IsValid(M_ScavengeMeshComp))
	{
		return true;
	}

	const FGameplayTag ScavengeTag = FRTSGamePlayTags::GetScavengeMeshComponentTag();

	RTSFunctionLibrary::ReportError(
		FString::Printf(
			TEXT("Missing Scavenge Mesh Component (tagged '%s') in %s"),
			*ScavengeTag.ToString(),
			*InContext
		)
	);

	return false;
}


void AScavengeableObject::BeginPlay_LoadSoundSettings()
{
	if (const UScavengingSettings* Settings = UScavengingSettings::Get())
	{
		M_ScavRewardSoundSettings.Attenuation = Settings->ScavRewardAttenuation;
		M_ScavRewardSoundSettings.Concurrency = Settings->ScavRewardConcurrency;
		M_ScavRewardSoundSettings.BasicRewardSound = Settings->ScavRewardSound;
	}
}

void AScavengeableObject::PlayRewardSound() const
{
	USoundBase* SoundToPlay = IsValid(RewardSoundOverride)
		                          ? RewardSoundOverride
		                          : M_ScavRewardSoundSettings.BasicRewardSound;
	// Play one-shot
	if (IsValid(SoundToPlay))
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			SoundToPlay,
			GetActorLocation() + FVector(0.0, 0.0, RewardWidgetHeightOffset),
			1.f, // VolumeMultiplier
			1.f, // PitchMultiplier
			0.f, // StartTime
			M_ScavRewardSoundSettings.Attenuation,
			M_ScavRewardSoundSettings.Concurrency,
			nullptr // OwningActor
		);
	}
}

void AScavengeableObject::CreateRewardWidgetComponent()
{
	if (RewardComponentWidgetClass.IsValid())
	{
		// Create the widget component
		UScavRewardComponent* RewardComponent = NewObject<UScavRewardComponent>(this, RewardComponentWidgetClass.Get());
		if (RewardComponent)
		{
			RewardComponent->RegisterComponent();
			RewardComponent->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
			RewardComponent->SetRelativeLocation(FVector(0.f, 0.f, RewardWidgetHeightOffset));

			// Set the reward text
			const FString RewardText = GetRewardText();
			RewardComponent->SetRewardText(FText::FromString(RewardText));

			if constexpr (DeveloperSettings::Debugging::GScavenging_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString(RewardText, FColor::White);
			}

			// Set durations on the component
			RewardComponent->SetVisibleDuration(VisibleTimeRewardWidget);
			RewardComponent->SetFadeDuration(FadeTimeRewardWidget);

			RewardComponent->StartDisplay();
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("RewardWidgetClass failed to load in CreateRewardWidgetComponent");
	}
}

FString AScavengeableObject::GetRewardText()
{
	FString RewardText;
	for (const auto Reward : M_PlayerResourceAmountRewards)
	{
		FString ResourceDisplayName = Global_GetResourceTypeDisplayString(Reward.Key);
		// Obtain the resource display text and styling.
		ResourceDisplayName = FRTSRichTextConverter::MakeStringRTSResource(
			ResourceDisplayName, FRTSRichTextConverter::ConvertResourceToRichTextType(Reward.Key));

		// Obtain the amount text and styling.
		FString Amount = FRTSRichTextConverter::MakeStringRTSResource("+" + FString::FromInt(Reward.Value),
		                                                              ERTSResourceRichText::Red);

		// Obtain the resource image.
		FString ResourceImage = FRTSRichTextConverter::GetResourceRichImage(Reward.Key);

		RewardText += "Obtained " + ResourceDisplayName + " " + Amount + " " + ResourceImage + "\n";
	}
	return RewardText;
}


void AScavengeableObject::RandomRewardPlayer()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// The reward belongs to the player whose unit scavenged.
	const int32 RewardPlayer = FRTSPlayers::CommandOwner(M_ScavengingPlayer);
	if (not FRTSPlayerStates::HasPlayerState(this, RewardPlayer))
	{
		// An AI or neutral scavenger has no resources to add to, and its find is nobody else's gain.
		return;
	}
	if (not FRTSPlayers::HasMatchRoles() && not GetIsValidPlayerController())
	{
		return;
	}
	UPlayerResourceManager* const PlayerResourceManager =
		FRTSPlayerStates::GetResourceManagerOfPlayer(this, RewardPlayer);
	if (not IsValid(PlayerResourceManager))
	{
		RTSFunctionLibrary::ReportError("Scavengable Object has no valid PlayerResourceManager."
			"\n for object: " + GetName());
		return;
	}
	bool bDidGetAnyReward = false;
	for (const auto& EachReward : ScavengeResources)
	{
		const ERTSResourceType ResourceType = EachReward.Key;
		const FScavengeAmount& RewardInfo = EachReward.Value;

		const int32 BaseReward = RewardInfo.bIsSetAmount
			                         ? RewardInfo.SetAmount
			                         : FMath::RandRange(RewardInfo.Min, RewardInfo.Max);

		// Check if the player will get the reward.
		const bool bGetReward = RewardInfo.Chance == 100 || FMath::RandRange(0, 100) <= RewardInfo.Chance;
		if (not bGetReward)
		{
			continue;
		}

		const int32 Reward = CalculateMultipliedRoundedScavengeReward(ResourceType, BaseReward);
		if (Reward <= 0)
		{
			continue;
		}

		bDidGetAnyReward = true;
		PlayerResourceManager->AddResource(ResourceType, Reward);
		// fill in map.
		M_PlayerResourceAmountRewards.Add(ResourceType, Reward);

		if constexpr (DeveloperSettings::Debugging::GScavenging_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("\n Player random reward: ", FColor::White);
			RTSFunctionLibrary::PrintString("Reward: " + FString::FromInt(Reward), FColor::Red);
			RTSFunctionLibrary::PrintString("ResourceType: " + Global_GetResourceTypeAsString(ResourceType),
			                                FColor::Blue);
			RTSFunctionLibrary::PrintString("-----------------------------\n", FColor::White);
		}
	}
	if (bDidGetAnyReward && FRTSPlayerStates::IsLocalPlayer(this, RewardPlayer))
	{
		PlayRewardSound();
	}
}

int32 AScavengeableObject::CalculateMultipliedRoundedScavengeReward(
	const ERTSResourceType ResourceType,
	const int32 BaseReward) const
{
	const float MultipliedReward = BaseReward * M_ActiveScavengeRewardMultiplier;
	if (GetIsResourceOfBlueprintType(ResourceType))
	{
		return FMath::RoundToInt(MultipliedReward);
	}

	constexpr int32 ResourceRewardRoundMultiple = 5;
	return FMath::RoundToInt(MultipliedReward / ResourceRewardRoundMultiple) * ResourceRewardRoundMultiple;
}

void AScavengeableObject::AsyncLoadAndCreateRewardWidget()
{
	// Create the reward widget component
	if (RewardComponentWidgetClass.IsNull())
	{
		RTSFunctionLibrary::ReportError("RewardWidgetClass is null in AScavengeableObject::OnScavengingComplete");
		return;
	}
	// Ensure the class is loaded
	if (RewardComponentWidgetClass.IsValid())
	{
		CreateRewardWidgetComponent();
	}
	else
	{
		// Asynchronously load the class
		FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
		StreamableManager.RequestAsyncLoad(RewardComponentWidgetClass.ToSoftObjectPath(),
		                                   FStreamableDelegate::CreateUObject(
			                                   this, &AScavengeableObject::OnRewardWidgetClassLoaded));
	}
}


bool AScavengeableObject::GetCanScavenge() const
{
	return bM_IsScavengeEnabled;
}

bool AScavengeableObject::GetIsScavengedOrDestroyed() const
{
	return bM_HasBroadcastScavengedOrDestroyed;
}

float AScavengeableObject::GetScavengeFootprintRadius() const
{
	const USceneComponent* const FootprintComponent = IsValid(M_ScavengeMeshComp)
		                                                  ? M_ScavengeMeshComp.Get()
		                                                  : GetRootComponent();
	if (not IsValid(FootprintComponent))
	{
		return 0.f;
	}
	FVector Extent = FootprintComponent->Bounds.BoxExtent;
	if (IsValid(M_ScavengeFootprintMeshComp))
	{
		Extent = Extent.ComponentMax(M_ScavengeFootprintMeshComp->Bounds.BoxExtent);
	}
	return FMath::Max(Extent.X, Extent.Y);
}

FVector AScavengeableObject::GetScavLocationClosestToPosition(const FVector& Position) const
{
	if (not GetIsValidMeshComp(TEXT("GetScavLocationClosestToPosition")))
	{
		return GetActorLocation();
	}

	float MinDistance = TNumericLimits<float>::Max();
	FVector ClosestLocation = GetActorLocation();
	for (const auto EachSocket : M_ScavengeSocketNames)
	{
		if (M_ScavengeMeshComp->DoesSocketExist(EachSocket))
		{
			const FVector SocketLocation = M_ScavengeMeshComp->GetSocketLocation(EachSocket);
			const float Distance = FVector::Dist(Position, SocketLocation);
			if (Distance < MinDistance)
			{
				MinDistance = Distance;
				ClosestLocation = SocketLocation;
			}
		}
	}
	return ClosestLocation;
}

void AScavengeableObject::SetIsScavengeEnabled(const bool bEnabled)
{
	bM_IsScavengeEnabled = bEnabled;
}

TArray<FVector> AScavengeableObject::GetScavengePositions(const int32 NumUnits)
{
	TArray<FVector> ScavengeLocations;

	if (not GetIsValidMeshComp(TEXT("GetScavengePositions")))
	{
		return {GetActorLocation()};
	}

	bool bSocketsFound = true;

	// Attempt to get socket locations
	for (const FName& SocketName : M_ScavengeSocketNames)
	{
		if (M_ScavengeMeshComp->DoesSocketExist(SocketName))
		{
			FVector SocketLocation = M_ScavengeMeshComp->GetSocketLocation(SocketName);
			ScavengeLocations.Add(SocketLocation);
		}
		else
		{
			RTSFunctionLibrary::ReportError("Socket " + SocketName.ToString() + " not found on mesh.");
			bSocketsFound = false;
			break;
		}
	}

	// If no valid sockets are found or sockets are empty, create default positions
	if (not bSocketsFound || ScavengeLocations.Num() == 0)
	{
		if constexpr (DeveloperSettings::Debugging::GScavenging_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString(
				"Could not find sockets on scavengable object. Generating default positions."
				"\n for object: " + GetName());
		}
		const FVector ActorLocation = GetActorLocation();
		constexpr float Offset = 200.0f;

		ScavengeLocations.Add(ActorLocation + FVector(Offset, Offset, 0.0f));
		ScavengeLocations.Add(ActorLocation + FVector(-Offset, Offset, 0.0f));
		ScavengeLocations.Add(ActorLocation + FVector(-Offset, -Offset, 0.0f));
		ScavengeLocations.Add(ActorLocation + FVector(Offset, -Offset, 0.0f));
	}

	// Generate additional positions if needed
	if (ScavengeLocations.Num() < NumUnits)
	{
		GenerateAdditionalPositions(ScavengeLocations, NumUnits);
	}

	return ScavengeLocations;
}

bool AScavengeableObject::GetIsValidPlayerController()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	if (M_PlayerController.IsValid())
	{
		return true;
	}
	if (UWorld* World = GetWorld())
	{
		M_PlayerController = Cast<ACPPController>(World->GetFirstPlayerController());
		if (M_PlayerController.IsValid())
		{
			return true;
		}
	}
	// Supply drops land in the pre-game hangar's ability preview, which has no ACPPController.
	if (FRTS_Statics::GetIsInPreGameHangar(this))
	{
		return false;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerController",
	                                                      "GetIsValidPlayerController",
	                                                      this);
	return false;
}

void AScavengeableObject::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Don't execute on CDO (class default object) or if pending kill / invalid
	if (HasAnyFlags(RF_ClassDefaultObject) || IsPendingKillPending())
	{
		RTSFunctionLibrary::ReportError("PostInitializeComponents called on CDO or pending kill in AScavengeableObject,"
			"will not call bp event to implement the scavenger component (Static Mesh Comp)");
		return;
	}
	BP_PostInitSetScavengerComponent();
	PostInit_ApplyScavengeMeshOverride();
	if (not M_ScavengeMeshComp)
	{
		RTSFunctionLibrary::DisplayNotification(
			"scav object has no scav mesh set in Ctor, therefore looks for tagged mesh instead."
			"\n object: " + GetName());
		M_ScavengeMeshComp = FindScavengeMeshComponent();
	}
	if (not GetIsValidMeshComp(TEXT("PostInitializeComponents")))
	{
		return;
	}

	// Find all sockets on the mesh and save them in ScavengeSocketNames
	ExtractScavengeSocketNames(*M_ScavengeMeshComp, M_ScavengeSocketNames);
	FRTS_CollisionSetup::SetupScavengeableObjectCollision(M_ScavengeMeshComp);
}

void AScavengeableObject::BeginPlay()
{
	Super::BeginPlay();
	if (not FRTSPlayers::HasMatchRoles())
	{
		GetIsValidPlayerController();
	}
	BeginPlay_LoadSoundSettings();
	BeginPlay_RegisterWithMapObjectFilters();
}

void AScavengeableObject::BeginPlay_RegisterWithMapObjectFilters()
{
	// Only stored for the tactical map's discovered scavenge object filter; nothing runs while it is off.
	const UWorld* const World = GetWorld();
	URTSMapObjectFilterSubsystem* const MapObjectFilters = IsValid(World)
		                                                       ? World->GetSubsystem<URTSMapObjectFilterSubsystem>()
		                                                       : nullptr;
	if (IsValid(MapObjectFilters))
	{
		MapObjectFilters->RegisterScavengeable(*this);
	}
}

void AScavengeableObject::Destroyed()
{
	bM_IsScavengeEnabled = false;
	BroadcastScavengedOrDestroyedOnce();
	Super::Destroyed();
}

void AScavengeableObject::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ScavengeTimerHandle);
	}
}

void AScavengeableObject::BeginDestroy()
{
	Super::BeginDestroy();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ScavengeTimerHandle);
	}
}

void AScavengeableObject::SetStaticMeshCompOfNameAsScavenegeMesh(const FName MeshCompName)
{
	if (MeshCompName.IsNone())
	{
		RTSFunctionLibrary::ReportError("MeshCompName is None in SetStaticMeshCompOfNameAsScavenegeMesh");
		return;
	}
	UStaticMeshComponent* FoundMeshComp = Cast<UStaticMeshComponent>(GetDefaultSubobjectByName(MeshCompName));
	if (IsValid(FoundMeshComp))
	{
		SetScavengeMesh(FoundMeshComp);
		return;
	}
	RTSFunctionLibrary::ReportError("Could not find static mesh component with name: " + MeshCompName.ToString() +
		" in SetStaticMeshCompOfNameAsScavenegeMesh");
}

void AScavengeableObject::SetupAsDestroyedVehicle(const ETankSubtype TankSubtype)
{
	Health = URTSBlueprintFunctionLibrary::GetDestroyedTankHealth(this, TankSubtype);
	const float VehiclePartsReward =
		URTSBlueprintFunctionLibrary::GetDestroyedTankVehiclePartsRewardAndScavTime(this, TankSubtype, ScavengeTime);
	ScavengeResources.Empty();
	ScavengeResources.Add(ERTSResourceType::Resource_VehicleParts,
	                      FScavengeAmount(true, VehiclePartsReward, 0, 0, 100));
}

void AScavengeableObject::SetupAsDestroyedTeamWeapon(const ESquadSubtype SquadSubtype)
{
	float MetalReward = 0.f;
	float VehiclePartsReward = 0.f;
	float RadixiteReward = 0.f;
	URTSBlueprintFunctionLibrary::GetDestroyedTeamWeaponRewardAndScavTime(
		this,
		SquadSubtype,
		MetalReward,
		VehiclePartsReward,
		RadixiteReward,
		ScavengeTime
	);

	ScavengeResources.Empty();
	if (MetalReward > 0.f)
	{
		ScavengeResources.Add(
			ERTSResourceType::Resource_Metal,
			FScavengeAmount(true, FMath::RoundToInt(MetalReward), 0, 0, 100)
		);
	}

	if (VehiclePartsReward > 0.f)
	{
		ScavengeResources.Add(
			ERTSResourceType::Resource_VehicleParts,
			FScavengeAmount(true, FMath::RoundToInt(VehiclePartsReward), 0, 0, 100)
		);
	}
	if (RadixiteReward > 0.f)
	{
		ScavengeResources.Add(
			ERTSResourceType::Resource_Radixite,
			FScavengeAmount(true, FMath::RoundToInt(RadixiteReward), 0, 0, 100)
		);
	}
}

void AScavengeableObject::SetupAsDestroyedNomadic(const ENomadicSubtype NomadicSubtype)
{
	float MetalReward = 0.f;
	float RadixiteReward = 0.f;
	URTSBlueprintFunctionLibrary::GetDestroyedNomadicRewardAndScavTime(
		this,
		NomadicSubtype,
		MetalReward,
		RadixiteReward,
		ScavengeTime
	);

	ScavengeResources.Empty();
	if (MetalReward > 0.f)
	{
		ScavengeResources.Add(
			ERTSResourceType::Resource_Metal,
			FScavengeAmount(true, FMath::RoundToInt(MetalReward), 0, 0, 100)
		);
	}

	if (RadixiteReward > 0.f)
	{
		ScavengeResources.Add(
			ERTSResourceType::Resource_Radixite,
			FScavengeAmount(true, FMath::RoundToInt(RadixiteReward), 0, 0, 100)
		);
	}
}

void AScavengeableObject::SetScavengeMesh(UStaticMeshComponent* NewMeshComp)
{
	M_ScavengeMeshComp = NewMeshComp;
}

void AScavengeableObject::InitScavObject(UTimeProgressBarWidget* NewProgressBarWidget)
{
	if (IsValid(NewProgressBarWidget))
	{
		M_ProgressBarWidget = NewProgressBarWidget;
		return;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this, "ProgressBarWidget", "InitScavObject");
}

void AScavengeableObject::OnUnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive())
	{
		return;
	}

	OnUnitDies_StopScavSquadIfValid();
	OnUnitDies_StopTimersAndDisableScavObj();
	// Sets the death flag and calls BP_OnUnitDies which implements collapse mesh logic, swap logic etc.
	Super::OnUnitDies(DeathType);
	BroadcastScavengedOrDestroyedOnce();
}

void AScavengeableObject::OnUnitDies_StopScavSquadIfValid()
{
	if (bM_IsHarvesterScavenging)
	{
		OnUnitDies_StopScavHarvester();
		return;
	}
	// Note no error report! we expect a null here.
	if (not IsValid(M_ScavengingSquad))
	{
		return;
	}
	MakeScavengingSquadStopScavenging_AndDisableScavObj();
}

void AScavengeableObject::OnUnitDies_StopTimersAndDisableScavObj()
{
	DisableProgressBarAndTimers();
	// Ensure no other squad can target this scav object for scavenging again.
	bM_IsScavengeEnabled = false;
}

void AScavengeableObject::BroadcastScavengedOrDestroyedOnce()
{
	if (bM_HasBroadcastScavengedOrDestroyed)
	{
		return;
	}

	bM_HasBroadcastScavengedOrDestroyed = true;
	OnScavengedOrDestroyed.Broadcast();
}

void AScavengeableObject::MakeScavengingSquadStopScavenging_AndDisableScavObj()
{
	if (GetIsValidScavengingSquad())
	{
		// Sets scav object to active again.
		M_ScavengingSquad->OnScavengingComplete();
		bM_IsScavengeEnabled = false;
		return;
	}
	RTSFunctionLibrary::ReportError(
		"Scavengable object has attempted to make squad stop scavenging but it is not valid!"
		"Squad died while scavenging?"
		"\n for object: " + GetName());
}

void AScavengeableObject::HandleScavengeCompletionForSquad()
{
	if (not bConsumeSquadWhenFinished)
	{
		MakeScavengingSquadStopScavenging_AndDisableScavObj();
		return;
	}

	if (not GetIsValidScavengingSquad())
	{
		bM_IsScavengeEnabled = false;
		return;
	}

	M_ScavengingSquad->ConsumeSquadOnScavengingComplete();
	bM_IsScavengeEnabled = false;
}

void AScavengeableObject::HandleScavengeCompletionForHarvester()
{
	// Cleared before the call: the harvester ends its command, and the command layer's terminate must not pause us.
	UHarvesterScavengeComponent* const Harvester = M_ScavengingHarvester.Get();
	bM_IsHarvesterScavenging = false;
	M_ScavengingHarvester.Reset();
	bM_IsScavengeEnabled = false;
	if (IsValid(Harvester))
	{
		Harvester->OnScavengingComplete();
	}
}

void AScavengeableObject::OnUnitDies_StopScavHarvester()
{
	UHarvesterScavengeComponent* const Harvester = M_ScavengingHarvester.Get();
	bM_IsHarvesterScavenging = false;
	M_ScavengingHarvester.Reset();
	bM_IsScavengeEnabled = false;
	if (IsValid(Harvester))
	{
		Harvester->OnScavengeObjectLost();
	}
}

bool AScavengeableObject::GetIsValidScavengingSquad() const
{
	if (not IsValid(M_ScavengingSquad))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_ScavengingSquad",
		                                                      "GetIsValidScavengingSquad", this);
		return false;
	}

	return true;
}

void AScavengeableObject::GenerateAdditionalPositions(TArray<FVector>& Positions, int32 NumRequired) const
{
	// Generate additional positions by interpolating between existing positions
	while (Positions.Num() < NumRequired)
	{
		int32 NumExisting = Positions.Num();
		for (int32 i = 0; i < NumExisting - 1; ++i)
		{
			FVector MidPoint = (Positions[i] + Positions[i + 1]) / 2.0f;
			Positions.Insert(MidPoint, i + 1);
			if (Positions.Num() >= NumRequired)
			{
				break;
			}
			++i; // Skip the next point since we've just inserted
		}
		if (Positions.Num() >= NumRequired)
		{
			break;
		}
		if (NumExisting == Positions.Num())
		{
			// Unable to generate more positions
			break;
		}
	}
}

void AScavengeableObject::SetFixedScavengeRewards(const TMap<ERTSResourceType, int32>& Rewards,
                                                  const float NewScavengeTime)
{
	constexpr int32 AlwaysChance = 100;
	ScavengeResources.Empty();
	for (const TPair<ERTSResourceType, int32>& Reward : Rewards)
	{
		if (Reward.Value <= 0)
		{
			continue;
		}
		ScavengeResources.Add(Reward.Key, FScavengeAmount(true, Reward.Value, 0, 0, AlwaysChance));
	}
	if (NewScavengeTime > 0.f)
	{
		ScavengeTime = NewScavengeTime;
	}
}

TMap<ERTSResourceType, float> AScavengeableObject::GetExpectedScavengeRewards() const
{
	constexpr float PercentToFraction = 0.01f;
	TMap<ERTSResourceType, float> Expected;
	for (const TPair<ERTSResourceType, FScavengeAmount>& Reward : ScavengeResources)
	{
		const FScavengeAmount& Amount = Reward.Value;
		const float Base = Amount.bIsSetAmount ? Amount.SetAmount : 0.5f * (Amount.Min + Amount.Max);
		const float Chance = FMath::Clamp(Amount.Chance, 0, 100) * PercentToFraction;
		Expected.FindOrAdd(Reward.Key) += Base * Chance;
	}
	return Expected;
}
