// UTechItem.cpp

#include "TechItem.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeBindings.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Smoke/M3/RTSOwnerSmoke.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"

#include "Components/ProgressBar.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/GameUI/CostWidget/W_CostDisplay.h"
#include "Engine/World.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "WTechItemDescription/W_TechItemDescription.h"

namespace TechItemPlayerCommands
{
	/**
	 * @brief Pays for and starts a research of the player through the player command router.
	 * @param TechManager The tech manager that researches; the player controller that owns it issues the command.
	 * @param Technology The technology to research.
	 * @param ResourceCosts What the research costs.
	 * @param ResearchTime How long the research takes, in seconds.
	 * @return Whether the costs were paid and the research started; false when the tech manager does not belong to
	 * a player controller.
	 */
	bool SubmitStartResearch(
		UPlayerTechManager& TechManager,
		const ETechnology Technology,
		const TMap<ERTSResourceType, int32>& ResourceCosts,
		const float ResearchTime)
	{
		ACPPController* IssuingController = Cast<ACPPController>(TechManager.GetOwner());
		if (FRTSPlayers::HasMatchRoles() && not IssuingController)
		{
			IssuingController = Cast<ACPPController>(TechManager.GetWorld()->GetFirstPlayerController());
		}
		if (not IsValid(IssuingController))
		{
			RTSFunctionLibrary::ReportError(
				"The tech manager has no player controller to issue a research command with."
				"\n See TechItemPlayerCommands::SubmitStartResearch.");
			return false;
		}
		FRTSPlayerCommand ResearchCommand;
		ResearchCommand.Type = ERTSPlayerCommandType::StartResearch;
		ResearchCommand.CustomType = static_cast<int32>(Technology);
		ResearchCommand.ResourceCosts = ResourceCosts;
		ResearchCommand.Duration = ResearchTime;
		ResearchCommand.SubObject.Owner.Actor = IssuingController;
		ResearchCommand.SubObject.LocalObjectPointer = &TechManager;
		FRTSPlayerCommandResult ResearchResult;
		FRTSPlayerCommandRouter::Submit(*IssuingController, ResearchCommand, ResearchResult);
		return ResearchResult.bActionResult;
	}
}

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
	if (FRTSPlayers::HasMatchRoles() && GetWorld()->GetNetMode() == NM_ListenServer)
	{
		if (auto* Session = FRTSOwnerSession::Find(GetWorld()))
		{
			Session->View.DisplayUpdated.RemoveAll(this);
			Session->View.DisplayUpdated.AddUObject(this, &UTechItem::RefreshOwnerResearch);
			RefreshOwnerResearch();
			return;
		}
	}
	if (auto* View = FRTSOwnerView::Guest(this))
	{
		View->DisplayUpdated.RemoveAll(this);
		View->DisplayUpdated.AddUObject(this, &UTechItem::RefreshOwnerResearch);
		if (auto* Smoke = FRTSOwnerSmoke::Get(this))
		{
			Smoke->DisplayListeners.Remove(this);
		}
		RefreshOwnerResearch();
		return;
	}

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
		if (FRTSOwnerView::Guest(this))
		{
			return true;
		}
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

	if (FRTSPlayers::HasMatchRoles())
	{
		TechItemPlayerCommands::SubmitStartResearch(*M_PlayerTechManager, Technology, {}, 0);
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
		if (TechItemPlayerCommands::SubmitStartResearch(
			*M_PlayerTechManager, Technology, TechCost.M_ResourceCostsMap, TechCost.M_TechTime))
		{
			if (not FRTSOwnerView::Guest(this))
			{
				StartResearch();
			}
		}
		else if constexpr (DeveloperSettings::Debugging::GTechTree_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Not enough resources to research " + UEnum::GetValueAsString(Technology),
			                                FColor::Red);
		}
	}
}

void UTechItem::NativeDestruct()
{
	if (auto* View = FRTSOwnerView::Guest(this))
	{
		View->DisplayUpdated.RemoveAll(this);
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		if (auto* Session = FRTSOwnerSession::Find(GetWorld()))
		{
			Session->View.DisplayUpdated.RemoveAll(this);
		}
	}
	Super::NativeDestruct();
}

void UTechItem::RefreshOwnerResearch()
{
	if (GetWorld()->GetNetMode() == NM_ListenServer)
	{
		const uint8 Seat = FRTSResumeBindings::EconomicOwner(*GetWorld(), FRTSMatchSlots::Host);
		auto* NextManager = FRTSPlayerStates::GetTechManagerOfPlayer(this, Seat);
		if (not IsValid(NextManager))
		{
			return;
		}
		if (NextManager != M_PlayerTechManager)
		{
			if (M_PlayerTechManager)
			{
				M_PlayerTechManager->OnResearchProgress().RemoveAll(this);
				M_PlayerTechManager->OnResearchCompleted().RemoveAll(this);
			}
			M_PlayerTechManager = NextManager;
			M_PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, Seat);
			NextManager->OnResearchProgress().AddUObject(this, &UTechItem::UpdateResearchProgress);
			NextManager->OnResearchCompleted().AddUObject(this, &UTechItem::OnResearchCompleted);
		}
	}
	if (auto* Smoke = FRTSOwnerSmoke::Get(this))
	{
		bool bDuplicate = false;
		Smoke->DisplayListeners.Add(this, &bDuplicate);
		Smoke->bExtraListener |= bDuplicate;
	}
	if (not GetIsValidPlayerTechManager())
	{
		return;
	}
	const bool bComplete = M_PlayerTechManager->HasTechResearched(Technology);
	const bool bPending = M_PlayerTechManager->GetIsResearchInProgress(Technology);
	const bool bUpdate = bM_HasBeenResearched != bComplete;
	bM_HasBeenResearched = bComplete;
	bM_IsResearchInProgress = bPending;
	M_TechnologyInResearch = bPending ? Technology : ETechnology::Tech_NONE;
	if (IsValid(TechProgressBar))
	{
		TechProgressBar->SetVisibility(bPending ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
		TechProgressBar->SetPercent(bComplete ? 1.f : M_PlayerTechManager->GetResearchProgress(Technology));
	}
	if (bUpdate)
	{
		OnChangeAllVisuals(bComplete);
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
