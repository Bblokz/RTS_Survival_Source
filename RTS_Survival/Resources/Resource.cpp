#include "Resource.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetPoolSlots.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"

#include "DrawDebugHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "Kismet/KismetMathLibrary.h"
#include "Math/UnrealMathUtility.h"
#include "Rendering/PositionVertexBuffer.h"
#include "Rendering/StaticMeshVertexBuffer.h"
#include "ResourceComponent/ResourceComponent.h"
#include "ResourceDepletion/ResourceDepletionComponent.h"
#include "ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"

ACPPResourceMaster::ACPPResourceMaster(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), M_AmountOfAttachedMeshes(0)
{
	PrimaryActorTick.bCanEverTick = false;
	ResourceComponent = CreateDefaultSubobject<UResourceComponent>(TEXT("ResourceComponent"));
}


void ACPPResourceMaster::OnResourceStorageChanged(const int32 PercentageResourcesFilled, const ERTSResourceType ResourceType)
{
	if (M_AmountOfAttachedMeshes <= 0)
	{
		OnResourceStorageChangedNoMeshes(PercentageResourcesFilled);
		return;
	}
	// Calculate the number of meshes that should remain based on the percentage of resources left.
	const int32 AmountOfMeshesToKeep = FMath::CeilToInt(M_AmountOfAttachedMeshes * (PercentageResourcesFilled / 100.f));

	// Calculate how many meshes should be removed.
	int32 AmountToRemove = AttachedMeshes.Num() + ManuallyAttachedMeshes.Num() - AmountOfMeshesToKeep;
	const int32 DebugAmountToRemove = AmountToRemove;

	// Remove generated meshes first. Chunked meshes are never removed whole: UResourceDepletionComponent breaks them.
	for (int32 i = AttachedMeshes.Num() - 1; i >= 0 && AmountToRemove > 0; --i)
	{
		if (IsValid(AttachedMeshes[i]) && not GetIsBrokenByDepletion(AttachedMeshes[i]))
		{
			AttachedMeshes[i]->DestroyComponent();
			AttachedMeshes.RemoveAt(i);
			--AmountToRemove;
		}
	}

	// Remove manually added meshes if necessary.
	for (int32 i = ManuallyAttachedMeshes.Num() - 1; i >= 0 && AmountToRemove > 0; --i)
	{
		if (IsValid(ManuallyAttachedMeshes[i]) && not GetIsBrokenByDepletion(ManuallyAttachedMeshes[i]))
		{
			ManuallyAttachedMeshes[i]->DestroyComponent();
			ManuallyAttachedMeshes.RemoveAt(i);
			--AmountToRemove;
		}
	}

	// Adjust the member variable to reflect the new number of attached meshes.
	M_AmountOfAttachedMeshes = AttachedMeshes.Num() + ManuallyAttachedMeshes.Num();
	// For derived blueprints that handle this differently.
	Bp_OnResourceStorageChanged(PercentageResourcesFilled);
	if constexpr (DeveloperSettings::Debugging::GHarvestResources_Compile_DebugSymbols)
	{
		const FString DebugString = "Amount meshes removed: " + FString::FromInt(DebugAmountToRemove) +
			"\n Perentage : " + FString::FromInt(PercentageResourcesFilled);
		const FVector DebugLocation = GetActorLocation() + FVector(0.f, 0.f, 400.f);
		DrawDebugString(GetWorld(), DebugLocation, DebugString, nullptr, FColor::Red, 2.f, false);
	}
}

void ACPPResourceMaster::OnResourceStorageEmpty()
{
	UResourceDepletionComponent* const Depletion = FindComponentByClass<UResourceDepletionComponent>();
	if (IsValid(Depletion) && Depletion->TryHandleEmptyInsteadOfBlueprint())
	{
		return;
	}
	BP_OnResourceStorageEmpty();
	// Chunk meshes the Blueprint did not collapse (resource attachments, a crater core) throw their stump now.
	if (IsValid(Depletion))
	{
		Depletion->CollapseStandingChunkMeshes();
	}
}

bool ACPPResourceMaster::GetIsBrokenByDepletion(const UStaticMeshComponent* MeshComponent) const
{
	UResourceDepletionComponent* const Depletion = FindComponentByClass<UResourceDepletionComponent>();
	return IsValid(Depletion) && Depletion->GetIsChunkMesh(MeshComponent);
}

void ACPPResourceMaster::SetupResourceCollisions(TArray<UMeshComponent*> ResourceMeshComponents,
                                                 TArray<UGeometryCollectionComponent*> ResourceGeometryComponents) const
{
	for(const auto EachResourceMesh : ResourceMeshComponents)
	{
		FRTS_CollisionSetup::SetupResourceMeshCollision(EachResourceMesh);
	}
	for(auto EachResourceGeometryComponent : ResourceGeometryComponents)
	{
		if (not IsValid(EachResourceGeometryComponent))
		{
			// An empty entry is a component the Blueprint no longer has: nothing to set up.
			continue;
		}
		FRTS_CollisionSetup::SetupDestructibleEnvActorGeometryComponentCollision(EachResourceGeometryComponent);
	}
}


void ACPPResourceMaster::PostInitializeComponents()
{
	Super::PostInitializeComponents();
}

void ACPPResourceMaster::BeginPlay()
{
	Super::BeginPlay();
	// After the Blueprint BeginPlay: some resource Blueprints set their amount there, and the bonus must include it.
	if (GetIsValidResourceComponent())
	{
		ResourceComponent->ApplyFieldAmountBonus();
	}

	BeginPlay_InitDebugShowOccupyingHarvesters();
}

bool ACPPResourceMaster::TryCollapseMeshWithoutGeometry(UMeshComponent* MeshToCollapse,
                                                        const FCollapseDuration& CollapseDuration,
                                                        const FCollapseFX& CollapseFX)
{
	UResourceDepletionComponent* const Depletion = FindComponentByClass<UResourceDepletionComponent>();
	return IsValid(Depletion) && Depletion->TryCollapseMesh(MeshToCollapse, CollapseDuration, CollapseFX);
}

void ACPPResourceMaster::BeginPlay_InitDebugShowOccupyingHarvesters()
{
	if constexpr (DeveloperSettings::Debugging::ResourcesShowOccupyingHarvesters)
	{
		if (not GetIsValidResourceComponent())
		{
			return;
		}

		UWorld* World = GetWorld();
		if (not IsValid(World))
		{
			return;
		}

		constexpr float DebugOccupyingHarvestersTimerInterval = 1.f;
		const TWeakObjectPtr<ACPPResourceMaster> WeakResourceMaster(this);
		FTimerDelegate TimerDelegateDebugOccupyingHarvesters;
		TimerDelegateDebugOccupyingHarvesters.BindLambda([WeakResourceMaster]()
		{
			if (not WeakResourceMaster.IsValid())
			{
				return;
			}

			WeakResourceMaster->DebugShowOccupyingHarvesters();
		});

		World->GetTimerManager().SetTimer(
			M_TimerHandleDebugOccupyingHarvesters,
			TimerDelegateDebugOccupyingHarvesters,
			DebugOccupyingHarvestersTimerInterval,
			true
		);
	}
}

void ACPPResourceMaster::DebugShowOccupyingHarvesters() const
{
	if (not GetIsValidResourceComponent())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	constexpr float DebugTextZOffset = 600.f;
	constexpr float DebugTextDuration = 1.f;
	const FVector DebugLocation = GetActorLocation() + FVector(0.f, 0.f, DebugTextZOffset);
	const FString DebugString = FString::Printf(
		TEXT("Harvesters: %d/%d"),
		ResourceComponent->GetCurrentHarvesters(),
		ResourceComponent->GetMaxHarvesters()
	);

	DrawDebugString(World, DebugLocation, DebugString, nullptr, FColor::Green, DebugTextDuration, false);
}

bool ACPPResourceMaster::GetIsValidResourceComponent() const
{
	if (IsValid(ResourceComponent))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"ResourceComponent",
		"GetIsValidResourceComponent",
		this
	);

	return false;
}

void ACPPResourceMaster::InitPoolCrystal(const int32 Seed)
{
	Tags.AddUnique(FRTSNetPoolSlots::CrystalTag());
	M_PoolStream.Emplace(Seed);
}

void ACPPResourceMaster::ApplyPoolAmount(const int32 Amount)
{
	if (not M_PoolStream.IsSet() || not FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidResourceComponent()
		|| Amount < 0 || Amount >= ResourceComponent->GetTotalAmount())
	{
		return;
	}
	// SetExactAmount resets the denominator. Preserve the original amount so depletion breaks the same chunks.
	const FIntProperty* const Remaining = FindFProperty<FIntProperty>(UResourceComponent::StaticClass(), TEXT("TotalAmount"));
	if (not Remaining)
	{
		RTSFunctionLibrary::ReportError(TEXT("Pool crystal could not find TotalAmount"));
		return;
	}
	Remaining->SetPropertyValue_InContainer(ResourceComponent.Get(), Amount);
	const int32 Original = ResourceComponent->GetOriginalTotalAmount();
	constexpr int32 FullPercent = 100;
	const int32 Percent = Original > 0 ? static_cast<int32>(int64(Amount) * FullPercent / Original) : 0;
	const ERTSResourceType Type = ResourceComponent->GetResourceType();
	ResourceComponent->OnAmountChanged.Broadcast();
	OnResourceStorageChanged(Percent, Type);
	if (Percent == 0 && not IsActorBeingDestroyed())
	{
		OnResourceStorageEmpty();
	}
}

int32 ACPPResourceMaster::GenerateResourceAttachments(FResourceAttachmentsSetup AttachmentsSetup)
{
	if (FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		return 0;
	}
	const FRandomStream* const Stream = GetPoolStream();
	const auto RollIndex = [Stream](const int32 Minimum, const int32 Maximum)
	{
		return Stream ? Stream->RandRange(Minimum, Maximum) : FMath::RandRange(Minimum, Maximum);
	};
	const auto RollFloat = [Stream](const float Minimum, const float Maximum)
	{
		return Stream ? Stream->FRandRange(Minimum, Maximum) : FMath::FRandRange(Minimum, Maximum);
	};
	ERTSResourceType ResourceTypeDebug = ERTSResourceType::Resource_None;
	int32 AmountSocketsFound = 0;
	int32 AmountMeshesCreated = 0;
	if (GetIsValidResourceComponent())
	{
		ResourceTypeDebug = ResourceComponent->ResourceType;
	}
	if (bKeepCurrentAttachments)
	{
		return 0;
	}
	if (IsValid(AttachmentsSetup.MainResourceMesh) && IsValid(AttachmentsSetup.MainResourceMesh->GetStaticMesh()))
	{
		if (AttachmentsSetup.AttachableResourceMeshes.Num() > 0)
		{
			ClearAttachments();
			const UStaticMesh* StaticMesh = AttachmentsSetup.MainResourceMesh->GetStaticMesh();

			// Retrieve all socket names from the static mesh
			TArray<FString> Sockets;
			for (const UStaticMeshSocket* Socket : StaticMesh->Sockets)
			{
				const bool IsHarvesterLocationSocket = Socket->SocketName.ToString().Contains("Harvest");
				if (IsValid(Socket) && Socket->SocketName.ToString() != "Core" && not IsHarvesterLocationSocket)
				{
					Sockets.Add(Socket->SocketName.ToString());
				}
			}
			AmountSocketsFound = Sockets.Num();

			// Calculate the number of attachments
			M_AmountOfAttachedMeshes = RollIndex(AttachmentsSetup.MinAmountAttachments,
			                                            AttachmentsSetup.MaxAmountAttachments);

			for (int32 i = 0; i < M_AmountOfAttachedMeshes && not Sockets.IsEmpty(); ++i)
			{
				// Pick a random attachable resource mesh
				UStaticMesh* RandomMesh = AttachmentsSetup.AttachableResourceMeshes[RollIndex(
					0, AttachmentsSetup.AttachableResourceMeshes.Num() - 1)];

				// Pick a random socket name
				FString RandomSocketName = Sockets[RollIndex(0, Sockets.Num() - 1)];

				// Find the socket on the main resource mesh
				const UStaticMeshSocket* Socket = StaticMesh->FindSocket(FName(*RandomSocketName));
				if (IsValid(Socket))
				{
					// Create and attach the mesh component
					UStaticMeshComponent* NewAttachment = NewObject<UStaticMeshComponent>(this);
					if (IsValid(NewAttachment))
					{
						NewAttachment->SetStaticMesh(RandomMesh);
						NewAttachment->SetWorldScale3D(
							FVector(AttachmentsSetup.ScaleMultiplier * RollFloat(0.7f, 1.3f)));

						// Get the transform of the socket
						FTransform SocketTransform;
						Socket->GetSocketTransform(SocketTransform, AttachmentsSetup.MainResourceMesh);
						FRotator SocketRotation = SocketTransform.GetRotation().Rotator();

						// Apply a random yaw rotation
						SocketRotation.Yaw += RollFloat(-180.f, 180.f);

						NewAttachment->SetWorldLocationAndRotation(SocketTransform.GetLocation(), SocketRotation);
						NewAttachment->AttachToComponent(AttachmentsSetup.MainResourceMesh,
						                                 FAttachmentTransformRules::KeepWorldTransform);
						NewAttachment->RegisterComponent();
						AttachedMeshes.Add(NewAttachment);
						++AmountMeshesCreated;
					}
					else
					{
						RTSFunctionLibrary::ReportError("Could not generate new attachment for socket "
							+ RandomSocketName + " \n on resource " + GetName() + " of type " +
							Global_GetResourceTypeAsString(
								ResourceTypeDebug) + "!");
					}
				}
				else
				{
					RTSFunctionLibrary::ReportError("Could not find socket " + RandomSocketName + " on resource "
						+ GetName() + " of type " + Global_GetResourceTypeAsString(ResourceTypeDebug) + "!");
				}

				// Remove the used socket name to avoid overlapping attachments
				Sockets.RemoveSingleSwap(RandomSocketName);
			}
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("MainResourceMesh is not valid or has no static mesh assigned!"
			"\n On resource: " + GetName() + " of type: " + Global_GetResourceTypeAsString(ResourceTypeDebug));
	}
	if constexpr (DeveloperSettings::Debugging::GHarvestResources_Compile_DebugSymbols)
	{
		const FString Message = "Generated " + FString::FromInt(AmountMeshesCreated) + " meshes"
			"\n  on resource " + GetName() +
			"\n of type " + Global_GetResourceTypeAsString(ResourceTypeDebug) + " with " +
			FString::FromInt(AmountSocketsFound) + " sockets found.";
		const FVector DebugLocation = GetActorLocation() + FVector(0.f, 0.f, 400.f);
		DrawDebugString(GetWorld(), DebugLocation, Message, nullptr, FColor::Green, 5.f, false);
	}
	return AmountMeshesCreated;
}


void ACPPResourceMaster::AddToManuallyAddedMeshes(UStaticMeshComponent* MeshComponent)
{
	if (IsValid(MeshComponent))
	{
		ManuallyAttachedMeshes.Add(MeshComponent);
		M_AmountOfAttachedMeshes++;
	}
	else
	{
		RTSFunctionLibrary::ReportError("MeshComponent is not valid! "
			"\n On resource: " + GetName());
	}
}

int32 ACPPResourceMaster::CalculateResourceWorthFromScale(
	const float BaseScale,
	const int32 BaseWorth,
	const float CurrentScale,
	const int32 NearestMultiple
)
{
	if (FMath::IsNearlyZero(BaseScale))
	{
		// Avoid divide-by-zero if BaseScale is 0 or extremely small
		UE_LOG(LogTemp, Warning, TEXT("BaseScale is near 0; defaulting to BaseWorth."));
		return BaseWorth;
	}
	const float ScaleRatio = CurrentScale / BaseScale;
	const float NewWorthFloat = static_cast<float>(BaseWorth) * ScaleRatio;

	int32 FinalWorth = FMath::RoundToInt(NewWorthFloat);

	// If NearestMultiple <= 1, no extra rounding is needed
	if (NearestMultiple <= 1)
	{
		return FinalWorth;
	}
	const int32 Remainder = FinalWorth % NearestMultiple;
	const int32 HalfMultiple = NearestMultiple / 2;

	if (FMath::Abs(Remainder) >= HalfMultiple)
	{
		FinalWorth = FinalWorth - Remainder + (Remainder > 0 ? NearestMultiple : -NearestMultiple);
	}
	else
	{
		FinalWorth = FinalWorth - Remainder;
	}
	return FinalWorth;
}



void ACPPResourceMaster::ClearAttachments()
{
	for (auto Attachment : AttachedMeshes)
	{
		if (IsValid(Attachment))
		{
			Attachment->DestroyComponent();
		}
	}
	AttachedMeshes.Empty();
}

void ACPPResourceMaster::OnResourceStorageChangedNoMeshes(const int32 PercentageResourcesFilled)
{
	RTSFunctionLibrary::PrintString("BP STORAGE CHANGE!");
	Bp_OnResourceStorageChanged(PercentageResourcesFilled);
}


