// UTechItem.cpp

#include "TechItem.h"

#include "Components/ProgressBar.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/GameUI/CostWidget/W_CostDisplay.h"
#include "Engine/World.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "WTechItemDescription/W_TechItemDescription.h"

UTechItem::UTechItem(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
	  , Technology(ETechnology::Tech_NONE)
	  , TechProgressBar(nullptr), TechItemDescription(nullptr), bM_HasBeenResearched(false),
	  bM_IsResearchInProgress(false), M_TechnologyInResearch(ETechnology::Tech_NONE)
{
}

void UTechItem::NativeConstruct()
{
	Super::NativeConstruct();


	if (IsValid(TechProgressBar))
	{
		TechProgressBar->SetVisibility(ESlateVisibility::Hidden);
	}
}


#if WITH_EDITOR
void UTechItem::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	// order tech costs; radixtie, metal, vehicle parts, fuel, ammo, weapon blueprint, vehicle blueprint,
	// construction blueprint, energy blueprint.
	TechCost.M_ResourceCostsMap.KeySort([](const ERTSResourceType& A, const ERTSResourceType& B)
	{
		return A < B;
	});

	OnChangeAllVisuals(false);
}


#endif
void UTechItem::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// Initialize the player tech manager
	GetIsValidPlayerTechManager();
	// Initialize the player resource manager
	GetIsValidPlayerResourceManager();
}

void UTechItem::OnChangeAllVisuals(const bool bHasBeenResearched)
{
	OnChangeTechItemVisuals(Technology, bHasBeenResearched);
	if (IsValid(TechItemDescription))
	{
		TechItemDescription->InitTechItemDescription(Technology, TechCost.M_ResourceCostsMap, TechCost.M_TechTime,
		                                             bHasBeenResearched);
	}
}


bool UTechItem::GetIsValidPlayerResourceManager()
{
	if (IsValid(M_PlayerResourceManager))
	{
		return true;
	}

	if (UPlayerResourceManager* NewResourceManager = FRTS_Statics::GetPlayerResourceManager(this))
	{
		M_PlayerResourceManager = NewResourceManager;
		return true;
	}
	RTSFunctionLibrary::ReportError("Failed to get PlayerResourceManager in UTechItem");
	return false;
}

bool UTechItem::GetIsValidPlayerTechManager()
{
	if (IsValid(M_PlayerTechManager))
	{
		return true;
	}

	if (UPlayerTechManager* NewTechManager = FRTS_Statics::GetPlayerTechManager(this))
	{
		M_PlayerTechManager = NewTechManager;
		// The tech manager owns the research timer; this item only shows its progress and its result.
		NewTechManager->OnResearchProgress().AddUObject(this, &UTechItem::UpdateResearchProgress);
		NewTechManager->OnResearchCompleted().AddUObject(this, &UTechItem::OnResearchCompleted);
		return true;
	}
	RTSFunctionLibrary::ReportError("Failed to get PlayerTechManager in UTechItem");
	return false;
}

void UTechItem::OnClickedTech()
{
	if (!GetIsValidPlayerTechManager() || bM_HasBeenResearched || bM_IsResearchInProgress)
	{
		if constexpr (DeveloperSettings::Debugging::GTechTree_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString(
				"Already researched or research in progress or invalid player tech manager");
		}
		return;
	}

	// Check if this tech has already been researched
	if (M_PlayerTechManager->HasTechResearched(Technology))
	{
		// Tech already researched
		RTSFunctionLibrary::ReportError("Technology already researched: " + UEnum::GetValueAsString(Technology));
		return;
	}

	// Check if all requirements have been researched
	for (UTechItem* RequiredTechItem : Requirements)
	{
		if (!IsValid(RequiredTechItem))
		{
			RTSFunctionLibrary::ReportError("Invalid tech item in requirements for " + GetName());
			return;
		}

		ETechnology RequiredTech = RequiredTechItem->Technology;
		if (!M_PlayerTechManager->HasTechResearched(RequiredTech))
		{
			// Required tech not researched
			if constexpr (DeveloperSettings::Debugging::GTechTree_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString(
					"Required tech not researched: " + UEnum::GetValueAsString(RequiredTech), FColor::Red);
			}
			return;
		}
	}

	if (GetIsValidPlayerResourceManager())
	{
		if (M_PlayerTechManager->TryPayAndStartResearch(Technology, TechCost.M_ResourceCostsMap, TechCost.M_TechTime))
		{
			StartResearch();
		}
		else if constexpr (DeveloperSettings::Debugging::GTechTree_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Not enough resources to research " + UEnum::GetValueAsString(Technology),
			                                FColor::Red);
		}
	}
}

void UTechItem::StartResearch()
{
	bM_IsResearchInProgress = true;
	M_TechnologyInResearch = Technology;

	// Make the progress bar visible
	if (IsValid(TechProgressBar))
	{
		TechProgressBar->SetVisibility(ESlateVisibility::Visible);
		TechProgressBar->SetPercent(0.0f);
	}
}


void UTechItem::UpdateResearchProgress(const ETechnology ResearchedTechnology, const float ElapsedResearchTime,
                                       const float ResearchTime)
{
	if (not bM_IsResearchInProgress || ResearchedTechnology != M_TechnologyInResearch)
	{
		return;
	}

	// Update progress bar
	if (IsValid(TechProgressBar))
	{
		float ProgressPercent = ElapsedResearchTime / ResearchTime;
		TechProgressBar->SetPercent(ProgressPercent);
	}
}

void UTechItem::OnResearchCompleted(const ETechnology ResearchedTechnology)
{
	if (not bM_IsResearchInProgress || ResearchedTechnology != M_TechnologyInResearch)
	{
		return;
	}

	// The tech manager has marked the technology as researched before this event.
	bM_IsResearchInProgress = false;

	// Update the researched state
	bM_HasBeenResearched = true;

	// Update visuals
	OnChangeAllVisuals(true);


	// Hide or update the progress bar
	if (IsValid(TechProgressBar))
	{
		TechProgressBar->SetPercent(1.0f);
		TechProgressBar->SetVisibility(ESlateVisibility::Hidden);
	}
}
