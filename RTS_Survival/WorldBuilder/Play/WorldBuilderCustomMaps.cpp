// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCustomMaps.h"

#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Skirmish/UI/W_SkirmishSetupMenu.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopMaps.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPreview.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCustomMaps"

namespace WorldBuilderCustomMapsPrivate
{
	// Above the builder's own widget and the start menu, as the lobby's button opens it.
	constexpr int32 LobbyZOrder = 50;

	UWorldBuilderCustomMaps* FindSubsystem()
	{
		// The launcher's map list has no world context; a game process runs one game instance.
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (IsValid(Context.OwningGameInstance))
			{
				return Context.OwningGameInstance->GetSubsystem<UWorldBuilderCustomMaps>();
			}
		}
		return nullptr;
	}
}

void UWorldBuilderCustomMaps::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	WorldBuilderCoopMaps::Register();
}

void UWorldBuilderCustomMaps::AppendSkirmishMaps(TArray<USkirmishMapDefinition*>& Maps)
{
	UWorldBuilderCustomMaps* const Subsystem = WorldBuilderCustomMapsPrivate::FindSubsystem();
	if (not IsValid(Subsystem))
	{
		return;
	}
	for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListMaps())
	{
		// Co-op maps are played from the co-op lobby.
		const bool bIsForThisLobby = File.Header.Type != EWorldBuilderMapType::Coop;
		if (not bIsForThisLobby || not File.bIsWhole || not File.Header.bIsPlayable || File.Header.Starts.Num() < File.Header.GetMinStarts())
		{
			continue;
		}
		if (UWorldBuilderMapDefinition* Definition = Subsystem->UpdateDefinition(File.Header))
		{
			Maps.Add(Definition);
		}
	}
}

UWorldBuilderMapDefinition* UWorldBuilderCustomMaps::UpdateDefinition(const FWorldBuilderMapHeader& Header)
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderLandscapeTheme* const Landscape =
		IsValid(Catalog) ? Catalog->FindLandscape(Header.LandscapeId) : nullptr;
	if (not Landscape)
	{
		return nullptr;
	}
	TObjectPtr<UWorldBuilderMapDefinition>& Definition = M_Definitions.FindOrAdd(Header.Id);
	if (not IsValid(Definition))
	{
		Definition = NewObject<UWorldBuilderMapDefinition>(this);
	}
	Definition->MapId = Header.Id;
	Definition->Type = Header.Type;
	Definition->Map = Landscape->TemplateMap;
	Definition->DisplayName = FText::FromString(Header.Name);
	const FText Kind = Header.Type == EWorldBuilderMapType::Mission
		                   ? LOCTEXT("CustomMission", "Custom mission on the {0} landscape.")
		                   : LOCTEXT("CustomMap", "Custom map on the {0} landscape.");
	Definition->Description = Header.Description.TrimStartAndEnd().IsEmpty()
		                          ? FText::Format(Kind, Landscape->DisplayName)
		                          : FText::FromString(Header.Description);
	if (Definition->SavedAt != Header.SavedAt)
	{
		Definition->SavedAt = Header.SavedAt;
		Definition->PreviewTexture = WorldBuilderPreview::MakeTexture(Header.PreviewPng);
	}
	Definition->PreviewImage = Definition->PreviewTexture;
	Definition->PreviewWorldMin = FVector2D(-Header.GetHalfExtentCm());
	Definition->PreviewWorldMax = FVector2D(Header.GetHalfExtentCm());
	FillStartPositions(Header, *Definition);
	return Definition;
}

void UWorldBuilderCustomMaps::FillStartPositions(const FWorldBuilderMapHeader& Header, UWorldBuilderMapDefinition& Definition)
{
	Definition.StartPositions.Reset();
	const bool bIsMission = Header.Type == EWorldBuilderMapType::Mission;
	const int32 Count = bIsMission ? FMath::Min(Header.Starts.Num(), 1) : Header.Starts.Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FSkirmishStartPosition& Start = Definition.StartPositions.AddDefaulted_GetRef();
		Start.DisplayName = FText::Format(LOCTEXT("StartName", "Start {0}"), Index + 1);
		Start.Location = FVector(Header.Starts[Index].Position, 0.0);
		Start.Yaw = Header.Starts[Index].Yaw;
	}
	if (bIsMission && Count > 0)
	{
		// The lobby wants an opponent with a start of its own. The enemy of a mission has no base, so it shares the
		// player's place: whichever of the two is picked, the player starts where the map says.
		const FSkirmishStartPosition PlayerStart = Definition.StartPositions[0];
		Definition.StartPositions.Add_GetRef(PlayerStart).DisplayName = LOCTEXT("MissionEnemy", "Enemy forces");
	}
}

UUserWidget* UWorldBuilderCustomMaps::OpenLobby(const UObject* WorldContextObject, const FGuid& MapId)
{
	TArray<USkirmishMapDefinition*> Maps;
	AppendSkirmishMaps(Maps);
	USkirmishMapDefinition* const* const Chosen = Maps.FindByPredicate([&MapId](const USkirmishMapDefinition* Map)
	{
		const UWorldBuilderMapDefinition* const Custom = Cast<UWorldBuilderMapDefinition>(Map);
		return Custom && Custom->MapId == MapId;
	});
	APlayerController* const PlayerController = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
	UW_SkirmishSetupMenu* const Lobby = Chosen && IsValid(PlayerController)
		                                    ? CreateWidget<UW_SkirmishSetupMenu>(PlayerController, UW_SkirmishSetupMenu::StaticClass())
		                                    : nullptr;
	if (not IsValid(Lobby))
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: could not open the lobby for the custom map."));
		return nullptr;
	}
	Lobby->AddToViewport(WorldBuilderCustomMapsPrivate::LobbyZOrder);
	Lobby->InitSetupMenu(Maps, (*Chosen)->MakeDefaultSetup());
	return Lobby;
}

#undef LOCTEXT_NAMESPACE
