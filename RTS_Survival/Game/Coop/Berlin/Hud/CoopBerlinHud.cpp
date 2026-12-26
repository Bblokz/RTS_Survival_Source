#include "CoopBerlinHud.h"

// Gameplay headers below use these without including them.
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Net/Smoke/Coop/Berlin/BerlinPatrol.h"
#endif

#include "CoopHudOverlay.h"
#include "../Films/CoopBerlinSpeech.h"
#include "../../Map/CoopBerlinBindings.h"
#include "../../Missions/Host/CoopMissionManager.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "Engine/World.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UCoopBerlinHud* UCoopBerlinHud::Get(UWorld& World)
{
	return World.GetSubsystem<UCoopBerlinHud>();
}

bool UCoopBerlinHud::Bind(ACPPController& Viewer)
{
	if (not M_Bindings.Get())
	{
		M_Bindings = FCoopMapValidator::Bindings(*GetWorld());
	}
	if (not GetIsValidBindings())
	{
		return false;
	}
	const auto* Map = M_Bindings->Definition.Get();
	if (Map && not M_Catalogue.Get())
	{
		const auto* Asset = Map->Dependencies.FindByPredicate([](const TSoftObjectPtr<UObject>& Dependency)
		{
			return Cast<UCoopCueCatalogue>(Dependency.Get()) != nullptr;
		});
		M_Catalogue = Asset ? Cast<UCoopCueCatalogue>(Asset->Get()) : nullptr;
	}
	if (not M_Placeholder)
	{
		M_Placeholder = NewObject<UCoopMissionStage>(this);
	}
	if (not M_Overlay)
	{
		M_Overlay = CreateWidget<UCoopHudOverlay>(&Viewer);
		if (not GetIsValidOverlay())
		{
			return false;
		}
		constexpr int32 BelowFilms = 6;
		M_Overlay->AddToViewport(BelowFilms);
	}
	return GetIsValidOverlay() && GetIsValidPlaceholder() && GetIsValidCatalogue();
}

void UCoopBerlinHud::Present(const FCoopMissionPicture& Picture)
{
	auto* Viewer = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(Viewer) || not Viewer->IsLocalController() || not Bind(*Viewer))
	{
		return;
	}
	const auto* Manager = Cast<ACoopMissionManager>(M_Bindings->Source(TEXT("Coop.Manager")).Get());
	if (not IsValid(Manager))
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	if (not bM_PatrolLogged && GetWorld()->GetNetMode() == NM_Client)
	{
		bM_PatrolLogged = BerlinPatrolTrace::Guest(GetWorld(), Picture, M_PatrolOrigins);
	}
#endif
	M_Model.Apply(Picture);
	if (M_Model.bShowResult)
	{
		ClearPresentation(Viewer);
		// The shared ping subsystem exposes timed rings only. Hide their map with the gameplay HUD.
		if (auto* Main = Viewer->GetMainMenuUI(); IsValid(Main))
		{
			Main->CloseFullMapView();
			M_PreDebriefVisibility = Main->GetVisibility();
			Main->SetVisibility(ESlateVisibility::Collapsed);
		}
		M_Overlay->ShowResult(M_Model.Result);
	}
	if (M_Model.Result != ECoopResult::Running)
	{
		return;
	}
	M_Soundscape.Start(*GetWorld());
	PresentPlates(*Viewer, *Manager, Picture.Stamp);
	PresentTimers(*Viewer, *Manager);
	PresentLoops(*Viewer, Picture.Stamp);
	for (const FCoopRow& Cue : M_Model.Cues)
	{
		PlayCue(*Viewer, Cue);
	}
	PresentVoices(*Viewer, Picture.Stamp);
	PresentMarkers(*Viewer, Picture.Stamp);
	PresentStationArea();
	PresentRelayProgress();
}

void UCoopBerlinHud::ClearPresentation(ACPPController* Viewer)
{
	M_Soundscape.Stop(*GetWorld());
	ReleasePlates();
	ReleaseTimers();
	M_SuspendedAt.Reset();
	bM_PoolReported = false;
	if (M_Overlay && GetIsValidOverlay())
	{
		M_Overlay->SetSubtitle(FText::GetEmpty());
		for (const auto& Pair : M_Icons)
		{
			M_Overlay->RemoveIcon(Pair.Key);
		}
	}
	if (IsValid(Viewer))
	{
		StopSpeech(*Viewer);
	}
	auto* Fog = IsValid(Viewer) ? Viewer->GetFowManager() : nullptr;
	if (IsValid(Fog))
	{
		for (const auto& Pair : M_Icons)
		{
			RemoveMarker(*Fog, Pair.Key, Pair.Value.Name);
		}
	}
	RemoveObjectiveSites();
	M_Icons.Reset();
	M_PingExpiry.Reset();
	M_Subtitles.Reset();
	for (const auto& Pair : M_Loops)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Stop();
		}
	}
	M_Loops.Reset();
}

void UCoopBerlinHud::StopSpeech(ACPPController& Viewer)
{
	if (auto* Portraits = Viewer.GetPlayerPortraitManager(); IsValid(Portraits))
	{
		Portraits->StopCurrentPortraitPlayback();
	}
	auto* Audio = Viewer.GetPlayerAudioController();
	auto* Voice = CoopBerlinSpeech::FindVoice(Viewer);
	if (IsValid(Audio) && Voice && Voice->IsPlaying())
	{
		Audio->StopCustomAnnouncerVoiceLine(Voice->GetSound());
	}
}

void UCoopBerlinHud::Close()
{
	M_Model = FCoopHudModel();
	auto* Viewer = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	ClearPresentation(Viewer);
	auto* Main = IsValid(Viewer) ? Viewer->GetMainMenuUI() : nullptr;
	if (IsValid(Main) && M_PreDebriefVisibility.IsSet())
	{
		Main->SetVisibility(M_PreDebriefVisibility.GetValue());
	}
	M_PreDebriefVisibility.Reset();
	if (M_Overlay && GetIsValidOverlay())
	{
		M_Overlay->RemoveFromParent();
	}
	M_Overlay = nullptr;
	M_Placeholder = nullptr;
	M_Catalogue.Reset();
	M_Bindings.Reset();
}

void UCoopBerlinHud::Deinitialize()
{
	if (M_Overlay)
	{
		Close();
	}
	Super::Deinitialize();
}

bool UCoopBerlinHud::GetIsValidBindings() const
{
	if (M_Bindings.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Bindings"),
		TEXT("GetIsValidBindings"), this);
	return false;
}

bool UCoopBerlinHud::GetIsValidCatalogue() const
{
	if (M_Catalogue.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Catalogue"),
		TEXT("GetIsValidCatalogue"), this);
	return false;
}

bool UCoopBerlinHud::GetIsValidPlaceholder() const
{
	if (IsValid(M_Placeholder))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Placeholder"),
		TEXT("GetIsValidPlaceholder"), this);
	return false;
}

bool UCoopBerlinHud::GetIsValidOverlay() const
{
	if (IsValid(M_Overlay))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Overlay"),
		TEXT("GetIsValidOverlay"), this);
	return false;
}
