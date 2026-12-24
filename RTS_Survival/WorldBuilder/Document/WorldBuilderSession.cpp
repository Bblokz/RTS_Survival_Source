// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSession.h"

#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "UObject/UObjectGlobals.h"
#include "WorldBuilderMapLibrary.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSession"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderSession, Log, All);

namespace WorldBuilderSessionPrivate
{
	const TCHAR* const BuilderOptions = TEXT("game=/Script/RTS_Survival.WorldBuilderGameMode");
	const TCHAR* const MainMenuMap = TEXT("/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame");

	// Every automatic test of the builder has a switch that begins like this.
	const TCHAR* const TestSwitches = TEXT("-RTSWorldBuilder");

	/** @return The map the player saved last, else a new one on the first landscape. */
	TSharedPtr<FWorldBuilderDocument> MakeFirstDocument(const UWorldBuilderCatalog& Catalog)
	{
		for (const FWorldBuilderMapFile& Map : WorldBuilderMapLibrary::ListMaps())
		{
			FText Error;
			const bool bHasLandscape = Catalog.FindLandscape(Map.Header.LandscapeId) != nullptr;
			TSharedPtr<FWorldBuilderDocument> Last = bHasLandscape ? WorldBuilderMapLibrary::Load(Map.FilePath, Error) : nullptr;
			if (Last.IsValid())
			{
				return Last;
			}
		}
		if (Catalog.Landscapes.IsEmpty())
		{
			return nullptr;
		}
		return FWorldBuilderDocument::MakeNew(LOCTEXT("NewMapName", "New map").ToString(), Catalog.Landscapes[0].Id,
		                                      WorldBuilderLimits::MediumMapComponents);
	}
}

UWorldBuilderSession* UWorldBuilderSession::Get(const UObject* WorldContextObject)
{
	const UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject);
	return IsValid(GameInstance) ? GameInstance->GetSubsystem<UWorldBuilderSession>() : nullptr;
}

void UWorldBuilderSession::OpenWorldBuilder(const UObject* WorldContextObject)
{
	UWorldBuilderSession* const Session = Get(WorldContextObject);
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not IsValid(Session) || not IsValid(Catalog))
	{
		return;
	}
	TSharedPtr<FWorldBuilderDocument> Document = Session->GetDocument();
	if (not Document.IsValid())
	{
		Document = WorldBuilderSessionPrivate::MakeFirstDocument(*Catalog);
		Session->bM_IsFirstMap = Document.IsValid() && Document->Header.SavedAt == FDateTime(0);
	}
	if (not Document.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: the catalog lists no landscapes."));
		return;
	}
	Session->bM_OffersRecovery = true;
	Session->OpenBuilder(Document.ToSharedRef());
}

bool UWorldBuilderSession::OpenBuilder(const TSharedRef<FWorldBuilderDocument>& Document)
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderLandscapeTheme* const Landscape =
		IsValid(Catalog) ? Catalog->FindLandscape(Document->Header.LandscapeId) : nullptr;
	if (not Landscape)
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: unknown landscape ") + Document->Header.LandscapeId.ToString());
		return false;
	}
	M_Document = Document;
	const FString MapPackage = Landscape->TemplateMap.ToSoftObjectPath().GetLongPackageName();
	UE_LOG(LogWorldBuilderSession, Display, TEXT("RTS_WORLDBUILDER open map=%s landscape=%s"), *Document->Header.Name,
	       *Document->Header.LandscapeId.ToString());
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(*MapPackage), true, WorldBuilderSessionPrivate::BuilderOptions);
	return true;
}

TSharedRef<FWorldBuilderDocument> UWorldBuilderSession::GetOrMakeDocument(const UWorld& World,
                                                                         const UWorldBuilderCatalog& Catalog)
{
	const FString Package = UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	const FWorldBuilderLandscapeTheme* const Landscape = Catalog.Landscapes.FindByPredicate(
		[&Package](const FWorldBuilderLandscapeTheme& Each)
		{
			return Each.TemplateMap.ToSoftObjectPath().GetLongPackageName() == Package;
		});
	const FName LandscapeId = Landscape ? Landscape->Id : NAME_None;
	const bool bIsForThisLevel = M_Document.IsValid() && M_Document->Header.LandscapeId == LandscapeId;
	if (not bIsForThisLevel)
	{
		M_Document = FWorldBuilderDocument::MakeNew(LOCTEXT("DirectMapName", "New map").ToString(), LandscapeId,
		                                            WorldBuilderLimits::MediumMapComponents);
	}
	return M_Document.ToSharedRef();
}

bool UWorldBuilderSession::TakeIsFirstMap()
{
	const bool bIsFirstMap = bM_IsFirstMap;
	bM_IsFirstMap = false;
	return bIsFirstMap;
}

bool UWorldBuilderSession::GetIsAutomaticTest()
{
	// Asked in every frame.
	static const bool bHasTestSwitch = FString(FCommandLine::Get()).Contains(WorldBuilderSessionPrivate::TestSwitches);
	return bHasTestSwitch || FApp::IsUnattended();
}

void UWorldBuilderSession::DropDocument()
{
	M_Document.Reset();
	bM_HasUnsavedChanges = false;
	if (M_Recovery.IsValid())
	{
		// Whoever drops a map that was not settled, because it could not be opened, may still want it back.
		M_Recovery->Abandon();
	}
}

void UWorldBuilderSession::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_LevelOpenedHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UWorldBuilderSession::OnLevelOpened);
}

void UWorldBuilderSession::OnLevelOpened(UWorld* const World)
{
	// In the editor other games can run beside this one.
	if (not IsValid(World) || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	const FString Level = FPackageName::GetShortName(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()));
	M_TestMatch.HandleLevelOpened(Level.Equals(USkirmishLauncher::GetFactionSelectionMapShortName(), ESearchCase::IgnoreCase));
}

void UWorldBuilderSession::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(M_LevelOpenedHandle);
	if (M_Recovery.IsValid())
	{
		// Saving and leaving take the copy away. One that is still there now holds changes that nobody was asked about, because
		// the window was closed.
		M_Recovery->Abandon();
		M_Recovery.Reset();
	}
	Super::Deinitialize();
}

void UWorldBuilderSession::SettleChanges()
{
	bM_HasUnsavedChanges = false;
	if (M_Recovery.IsValid())
	{
		M_Recovery->Remove();
	}
}

FWorldBuilderRecovery* UWorldBuilderSession::GetRecovery()
{
	if (not M_Recovery.IsValid() && not GetIsAutomaticTest())
	{
		M_Recovery = MakeUnique<FWorldBuilderRecovery>(FWorldBuilderRecovery::GetDefaultFolder());
	}
	return M_Recovery.Get();
}

void UWorldBuilderSession::UseRecoveryFolder(const FString& Folder)
{
	M_Recovery = Folder.IsEmpty() ? nullptr : MakeUnique<FWorldBuilderRecovery>(Folder);
}

bool UWorldBuilderSession::TakeOffersRecovery()
{
	const bool bOffers = bM_OffersRecovery;
	bM_OffersRecovery = false;
	return bOffers;
}

bool UWorldBuilderSession::OpenLeftCopy()
{
	const FWorldBuilderRecovery::FLeftCopy* const Left = M_Recovery.IsValid() ? M_Recovery->GetLeftCopy() : nullptr;
	if (not Left || not OpenBuilder(Left->Document.ToSharedRef()))
	{
		return false;
	}
	// Until the player saves, the copy stays the only place with these changes.
	M_Recovery->AdoptLeftCopy();
	bM_HasUnsavedChanges = true;
	return true;
}

void UWorldBuilderSession::ReturnToMainMenu() const
{
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(WorldBuilderSessionPrivate::MainMenuMap));
}

#undef LOCTEXT_NAMESPACE
