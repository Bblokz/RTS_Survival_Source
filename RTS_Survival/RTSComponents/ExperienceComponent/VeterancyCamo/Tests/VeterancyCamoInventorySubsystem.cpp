// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VeterancyCamoInventorySubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/FactionSystem/TeamColor/TeamChevron/FTeamChevronPlacements.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSVeterancyCamoInventory, Log, All);

namespace VeterancyCamoInventoryPrivate
{
	const TCHAR* const InventorySwitch = TEXT("VeterancyCamoInventory");
	const TCHAR* const ListSwitch = TEXT("VCIList=");
	const TCHAR* const OutSwitch = TEXT("VCIOut=");
	const TCHAR* const LocationSwitch = TEXT("VCIAt=");
	const TCHAR* const TeamColorSwitch = TEXT("VCITeamColor=");
	const TCHAR* const PlayerSwitch = TEXT("VCIPlayer=");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	constexpr int32 DefaultPlayerIndex = 1;
	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr int32 BatchSize = 8;
	constexpr float BatchSpacing = 1500.f;
	// Turret meshes and material swaps made in BeginPlay or on the first ticks are in place by then.
	constexpr float SettleGameSeconds = 2.f;
	constexpr int32 MaxChildActorDepth = 4;

	FString GetPrimitiveDataText(const UMeshComponent& Mesh, const int32 FirstIndex, const int32 Count)
	{
		const TArray<float>& Data = Mesh.GetCustomPrimitiveData().Data;
		TArray<FString> Values;
		for (int32 Index = FirstIndex; Index < FirstIndex + Count; ++Index)
		{
			Values.Add(FString::Printf(TEXT("%.3f"), Data.IsValidIndex(Index) ? Data[Index] : 0.f));
		}
		return FString::Join(Values, TEXT(","));
	}
}

bool UVeterancyCamoInventorySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), VeterancyCamoInventoryPrivate::InventorySwitch);
}

void UVeterancyCamoInventorySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString ListFile;
	FParse::Value(FCommandLine::Get(), VeterancyCamoInventoryPrivate::ListSwitch, ListFile, false);
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *ListFile);
	for (const FString& Line : Lines)
	{
		const FString Trimmed = Line.TrimStartAndEnd();
		if (not Trimmed.IsEmpty() && not Trimmed.StartsWith(TEXT("#")))
		{
			M_ClassPaths.Add(Trimmed);
		}
	}
	OnWorldBeginPlay_PickTeamColor(InWorld);
	bM_IsActive = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	UE_LOG(LogRTSVeterancyCamoInventory, Display, TEXT("RTS_VCI started classes=%d list=%s"), M_ClassPaths.Num(),
	       *ListFile);
}

void UVeterancyCamoInventorySubsystem::OnWorldBeginPlay_PickTeamColor(const UWorld& InWorld)
{
	using namespace VeterancyCamoInventoryPrivate;
	M_PlayerIndex = DefaultPlayerIndex;
	FParse::Value(FCommandLine::Get(), PlayerSwitch, M_PlayerIndex);
	FString ColorText;
	if (not FParse::Value(FCommandLine::Get(), TeamColorSwitch, ColorText, false))
	{
		return;
	}
	bM_WritePrimitiveData = true;
	TArray<FString> Channels;
	ColorText.ParseIntoArray(Channels, TEXT(","));
	URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(InWorld.GetGameInstance());
	constexpr int32 ColorChannels = 3;
	if (IsValid(GameInstance) && Channels.Num() == ColorChannels)
	{
		GameInstance->SetPlayerTeamColor(FLinearColor(FCString::Atof(*Channels[0]), FCString::Atof(*Channels[1]),
		                                              FCString::Atof(*Channels[2]), 1.f));
	}
}

TStatId UVeterancyCamoInventorySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVeterancyCamoInventorySubsystem, STATGROUP_Tickables);
}

void UVeterancyCamoInventorySubsystem::Tick(float DeltaTime)
{
	using namespace VeterancyCamoInventoryPrivate;
	if (not bM_IsActive || bM_IsFinished || not IsValid(GetWorld()))
	{
		return;
	}
	if (not bM_HasStartedGame)
	{
		const double RealSeconds = FPlatformTime::Seconds() - M_StartRealSeconds;
		if (RealSeconds > MaxStartRealSeconds)
		{
			Finish();
			return;
		}
		if (RealSeconds < HudBuildSeconds || not TryStartGame() || not TryGetCentre(M_Centre))
		{
			return;
		}
		bM_HasStartedGame = true;
		SpawnNextBatch();
		return;
	}
	KeepGameRunning();
	if (GetWorld()->GetTimeSeconds() - M_BatchSpawnGameSeconds < SettleGameSeconds)
	{
		return;
	}
	DumpAndDestroyBatch();
	if (M_NextClassIndex >= M_ClassPaths.Num())
	{
		Finish();
		return;
	}
	SpawnNextBatch();
}

bool UVeterancyCamoInventorySubsystem::TryStartGame()
{
	M_PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not M_PlayerController.IsValid())
	{
		return false;
	}
	UPlayerStartGameControl* const StartGameControl = M_PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	KeepGameRunning();
	return true;
}

void UVeterancyCamoInventorySubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(VeterancyCamoInventoryPrivate::DifficultyButtonName));
		if (IsValid(NormalButton))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	ACPPController* const PlayerController = M_PlayerController.Get();
	if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
	{
		PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

bool UVeterancyCamoInventorySubsystem::TryGetCentre(FVector& OutCentre) const
{
	FString LocationText;
	if (not FParse::Value(FCommandLine::Get(), VeterancyCamoInventoryPrivate::LocationSwitch, LocationText, false))
	{
		return false;
	}
	FString XText;
	FString YText;
	LocationText.Split(TEXT(","), &XText, &YText);
	OutCentre = FVector(FCString::Atof(*XText), FCString::Atof(*YText), 0.f);
	constexpr float TraceHalfHeight = 50000.f;
	constexpr float SpawnLift = 150.f;
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, OutCentre + FVector(0, 0, TraceHalfHeight),
	                                         OutCentre - FVector(0, 0, TraceHalfHeight), ECC_Visibility))
	{
		OutCentre.Z = Hit.ImpactPoint.Z + SpawnLift;
	}
	return true;
}

void UVeterancyCamoInventorySubsystem::SpawnNextBatch()
{
	using namespace VeterancyCamoInventoryPrivate;
	M_Batch.Reset();
	for (int32 SlotIndex = 0; SlotIndex < BatchSize && M_NextClassIndex < M_ClassPaths.Num(); ++SlotIndex)
	{
		const FString& ClassPath = M_ClassPaths[M_NextClassIndex++];
		UClass* const VehicleClass = LoadClass<AActor>(nullptr, *ClassPath);
		const FTransform SpawnTransform(M_Centre + FVector(0.f, SlotIndex * BatchSpacing, 0.f));
		AActor* const Vehicle = IsValid(VehicleClass)
			                        ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), VehicleClass,
				                        SpawnTransform, static_cast<uint8>(M_PlayerIndex))
			                        : nullptr;
		if (not IsValid(Vehicle))
		{
			M_Lines.Add(FString::Printf(TEXT("%s\tSPAWN_FAILED"), *ClassPath));
			continue;
		}
		M_Batch.Add({ClassPath, Vehicle});
	}
	M_BatchSpawnGameSeconds = GetWorld()->GetTimeSeconds();
}

void UVeterancyCamoInventorySubsystem::DumpAndDestroyBatch()
{
	for (const TPair<FString, TWeakObjectPtr<AActor>>& Entry : M_Batch)
	{
		AActor* const Vehicle = Entry.Value.Get();
		if (not IsValid(Vehicle))
		{
			M_Lines.Add(FString::Printf(TEXT("%s\tGONE"), *Entry.Key));
			continue;
		}
		DumpActor(Entry.Key, *Vehicle, 0);
		Vehicle->Destroy();
	}
	M_Batch.Reset();
}

void UVeterancyCamoInventorySubsystem::DumpActor(const FString& VehicleClass, const AActor& Actor, const int32 Depth)
{
	if (Depth > VeterancyCamoInventoryPrivate::MaxChildActorDepth)
	{
		return;
	}
	TInlineComponentArray<UActorComponent*> Components(&Actor);
	for (const UActorComponent* const Component : Components)
	{
		if (const UMeshComponent* const Mesh = Cast<UMeshComponent>(Component))
		{
			DumpMesh(VehicleClass, Actor, *Mesh);
			continue;
		}
		const UChildActorComponent* const ChildActor = Cast<UChildActorComponent>(Component);
		if (IsValid(ChildActor) && IsValid(ChildActor->GetChildActor()))
		{
			DumpActor(VehicleClass, *ChildActor->GetChildActor(), Depth + 1);
		}
	}
}

void UVeterancyCamoInventorySubsystem::DumpMesh(const FString& VehicleClass, const AActor& Actor,
                                                const UMeshComponent& Mesh)
{
	const UObject* MeshAsset = nullptr;
	if (const UStaticMeshComponent* const StaticMesh = Cast<UStaticMeshComponent>(&Mesh))
	{
		MeshAsset = StaticMesh->GetStaticMesh();
	}
	else if (const USkinnedMeshComponent* const SkinnedMesh = Cast<USkinnedMeshComponent>(&Mesh))
	{
		MeshAsset = SkinnedMesh->GetSkinnedAsset();
	}
	const FString ActorClass = Actor.GetClass()->GetPathName();
	const FString PrimitiveData = bM_WritePrimitiveData
		? TEXT("\t") + VeterancyCamoInventoryPrivate::GetPrimitiveDataText(
			Mesh, FRTS_TeamColor::TeamColorPrimitiveDataIndex, 4)
		+ TEXT("\t") + VeterancyCamoInventoryPrivate::GetPrimitiveDataText(
			Mesh, FTeamChevronPlacements::FirstPrimitiveDataIndex, FTeamChevronPlacements::PrimitiveDataCount)
		: FString();
	for (int32 SlotIndex = 0; SlotIndex < Mesh.GetNumMaterials(); ++SlotIndex)
	{
		const UMaterialInterface* Material = Mesh.GetMaterial(SlotIndex);
		const UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(Material);
		const bool bIsDynamic = IsValid(Dynamic);
		if (bIsDynamic)
		{
			Material = Dynamic->Parent;
		}
		M_Lines.Add(FString::Printf(TEXT("%s\t%s\t%s\t%s\t%d\t%s\t%s%s"), *VehicleClass, *ActorClass, *Mesh.GetName(),
		                            *GetPathNameSafe(MeshAsset), SlotIndex, *GetPathNameSafe(Material),
		                            bIsDynamic ? TEXT("dynamic") : TEXT("asset"), *PrimitiveData));
	}
}

void UVeterancyCamoInventorySubsystem::Finish()
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	FString OutFile;
	FParse::Value(FCommandLine::Get(), VeterancyCamoInventoryPrivate::OutSwitch, OutFile, false);
	const bool bSaved = FFileHelper::SaveStringArrayToFile(M_Lines, *OutFile);
	UE_LOG(LogRTSVeterancyCamoInventory, Display, TEXT("RTS_VCI RESULT %s lines=%d classes=%d out=%s"),
	       bSaved ? TEXT("SAVED") : TEXT("SAVE_FAILED"), M_Lines.Num(), M_ClassPaths.Num(), *OutFile);
	FPlatformMisc::RequestExit(false, TEXT("VeterancyCamoInventory"));
}
