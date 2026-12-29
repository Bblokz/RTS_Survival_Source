// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisHud.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoopParisOverlay.h"
#include "CoopParisStatePanel.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Coop/Berlin/Hud/CoopHudOverlay.h"
#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisCues.h"
#include "RTS_Survival/Game/Coop/Paris/Stages/CoopParisMissionManager.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/TacticalMapMissionWidgetSubsystem.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Missions/MissionWidgets/MissionWidgetManager/W_MissionWidgetManager.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisHudPrivate
{
	// The layers of Berlin's HUD; films lie above all of them.
	constexpr int32 ResultLayer = 4;
	constexpr int32 IconLayer = 6;

	FMissionWidgetState MakePlateState(const UCoopParisStage& Stage, const FCoopParisStageText& Text)
	{
		FMissionWidgetState State;
		State.MissionTitle = Text.Title;
		State.MissionDescription = Text.Description;
		State.ObjectiveType = Stage.MissionWidgetState.ObjectiveType;
		State.NextButtonType = EMissionWidgetNextButton::Btn_OK;
		return State;
	}
}

bool UCoopParisHud::Start(ACPPController& Viewer, const ACoopParisMissionManager& Manager, const FCoopParisMap& Map,
                          const uint8 LocalPlayer)
{
	using namespace CoopParisHudPrivate;
	const UMainGameUI* const Main = Viewer.GetMainMenuUI();
	const UPlayerPortraitManager* const Portraits = Viewer.GetPlayerPortraitManager();
	if (not IsValid(Main) || not IsValid(Main->GetMissionManagerWidget()) || not IsValid(Viewer.GetFowManager())
		|| not IsValid(Portraits) || not IsValid(Portraits->GetHudPortraitWidget()))
	{
		return false;
	}
	M_Overlay = CreateWidget<UCoopParisOverlay>(&Viewer);
	M_Icons = CreateWidget<UCoopHudOverlay>(&Viewer);
	M_State = CreateWidget<UCoopParisStatePanel>(&Viewer);
	if (not GetIsValidOverlay() || not GetIsValidIcons() || not GetIsValidState())
	{
		return false;
	}
	M_Overlay->AddToViewport(ResultLayer);
	M_Icons->AddToViewport(IconLayer);
	if (UTacticalMapMissionWidgetSubsystem* const MapPanel = UTacticalMapMissionWidgetSubsystem::Get(&Viewer))
	{
		MapPanel->ShowMissionWidget(M_State);
	}
	M_Placeholder = NewObject<UCoopMissionStage>(this);
	M_Cues = CoopParisCues::LoadCatalogue();
	M_Voice.Start(Viewer, M_Cues);
	M_Viewer = &Viewer;
	M_Manager = &Manager;
	M_Map = Map;
	M_LocalPlayer = LocalPlayer;
	M_MetroSeconds = FMath::CeilToInt32(UCoopParisData::Load()->Metro.HoldSeconds);
	return true;
}

void UCoopParisHud::Show(const FCoopParisHudFrame& Frame)
{
	if (Frame.Snapshot == nullptr || Frame.Cues == nullptr || bM_ShowsResult || not M_Viewer.IsValid()
		|| not GetIsValidOverlay() || not GetIsValidIcons() || not GetIsValidState())
	{
		return;
	}
	const FCoopParisSnapshot& Snapshot = *Frame.Snapshot;
	if (CoopParisHudModel::GetShowsResult(Snapshot, Frame.bIsFilmOnScreen))
	{
		ShowResult(Snapshot);
		return;
	}
	M_Soundscape.Start(*M_Viewer->GetWorld());
	ShowVoice(Frame);
	const FCoopParisBar Bar = CoopParisHudModel::MakeBar(Snapshot, Frame.bIsFilmOnScreen);
	M_State->ShowBar(Bar);
	ShowCrownNames(Bar);
	ShowPlates(Frame);
	M_State->ShowLines(CoopParisHudModel::MakeStateLines(Snapshot, Frame.Now, M_MetroSeconds));
	ShowMarks(CoopParisHudModel::MakeMarks(Snapshot, M_Map));
	if (bM_WasFilmOnScreen != Frame.bIsFilmOnScreen)
	{
		bM_WasFilmOnScreen = Frame.bIsFilmOnScreen;
		M_Icons->SetVisibility(bM_WasFilmOnScreen ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void UCoopParisHud::ShowVoice(const FCoopParisHudFrame& Frame)
{
	if (Frame.bIsFilmOnScreen && not bM_WasFilmOnScreen)
	{
		M_Voice.StopOwn();
	}
	const bool bIsSpeaking = M_Voice.GetIsSpeaking();
	M_Queue.Receive(*Frame.Cues, Frame.Now, M_LocalPlayer, bIsSpeaking);
	const auto GetHasRoots = [](const FCoopParisNestRow& Nest) { return Nest.Roots > 0; };
	if (not MakeArrayView(Frame.Snapshot->Nests).ContainsByPredicate(GetHasRoots))
	{
		M_Queue.Forget(static_cast<uint16>(ECoopParisLine::NestHowTo));
	}
	const TOptional<uint16> Cue = M_Queue.Take(Frame.Now, bIsSpeaking, Frame.bIsFilmOnScreen);
	if (Cue.IsSet())
	{
		M_Voice.Play(Cue.GetValue());
		UE_LOG(LogTemp, Display, TEXT("RTS_PARIS line=%d player=%d"), Cue.GetValue(), M_LocalPlayer);
	}
}

void UCoopParisHud::ShowPlates(const FCoopParisHudFrame& Frame)
{
	M_Fades.Step(*Frame.Snapshot, Frame.Now);
	M_CrownNews.Step(*Frame.Snapshot, Frame.Now, Frame.bIsFilmOnScreen);
	bool bIsPoolEmpty = false;
	for (int32 Index = 0; Index < CoopParis::StageCount; ++Index)
	{
		const ECoopParisStage Stage = static_cast<ECoopParisStage>(Index + 1);
		const float Opacity = M_Fades.GetOpacity(Stage, Frame.Now);
		if (Opacity <= 0.f)
		{
			ReleasePlate(Stage);
			continue;
		}
		bIsPoolEmpty |= not ShowPlate(Frame, Stage, Opacity);
	}
	if (bIsPoolEmpty && not bM_HasReportedPool)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the pool of mission plates is too small, a stage has none."));
	}
	bM_HasReportedPool = bIsPoolEmpty;
}

bool UCoopParisHud::ShowPlate(const FCoopParisHudFrame& Frame, const ECoopParisStage Stage, const float Opacity)
{
	const UCoopParisStage* const Authored = M_Manager.IsValid() ? M_Manager->FindStage(Stage) : nullptr;
	const UMainGameUI* const Main = M_Viewer->GetMainMenuUI();
	if (not IsValid(Authored) || Authored->bCoopHidden || not IsValid(Main) || not GetIsValidPlaceholder())
	{
		return true;
	}
	UW_MissionWidgetManager* const Pool = Main->GetMissionManagerWidget();
	UW_Mission* Plate = M_Plates.FindRef(Stage).Get();
	if (not IsValid(Plate))
	{
		Plate = IsValid(Pool) ? Pool->GetFreeMissionWidget() : nullptr;
	}
	if (not IsValid(Plate))
	{
		return false;
	}
	M_Plates.Add(Stage, Plate);
	const FMissionWidgetState State = CoopParisHudPrivate::MakePlateState(*Authored, CoopParisHudModel::MakeStageText(
		Stage, {Authored->CoopTitle, Authored->CoopDescription}, *Frame.Snapshot, Frame.Now, M_MetroSeconds,
		M_CrownNews.GetLost(*Frame.Snapshot, Frame.Now)));
	const FMissionWidgetState& Shown = Plate->GetShownWidgetState();
	if (Plate->GetIsFreeWidget())
	{
		// Live numbers stand in the description, so only the fixed rule about both HQs starts folded.
		constexpr bool bUsesNextAsExpanded = false;
		Plate->InitMissionWidget(State, M_Placeholder, bUsesNextAsExpanded, Stage == ECoopParisStage::KeepHQs);
	}
	else if (not Shown.MissionTitle.EqualTo(State.MissionTitle)
		|| not Shown.MissionDescription.EqualTo(State.MissionDescription))
	{
		Plate->RefreshMissionWidget(State);
	}
	Plate->SetRenderOpacity(Opacity);
	return true;
}

void UCoopParisHud::ReleasePlate(const ECoopParisStage Stage)
{
	TWeakObjectPtr<UW_Mission> Plate;
	if (M_Plates.RemoveAndCopyValue(Stage, Plate) && Plate.IsValid())
	{
		Plate->SetRenderOpacity(1.f);
		Plate->MarkWidgetAsFree();
	}
}

void UCoopParisHud::ShowMarks(const TArray<FCoopParisMark>& Marks)
{
	AFowManager* const Fog = M_Viewer.IsValid() ? M_Viewer->GetFowManager() : nullptr;
	TArray<uint32> ShownIds;
	M_Marks.GetKeys(ShownIds);
	for (const uint32 Id : ShownIds)
	{
		const EMinimapIconType Icon = M_Marks[Id].Icon;
		const bool bStays = Marks.ContainsByPredicate([Id, Icon](const FCoopParisMark& Mark)
		{
			return Mark.Id == Id && Mark.Icon == Icon;
		});
		if (not bStays)
		{
			RemoveMark(Id);
		}
	}
	if (not IsValid(Fog))
	{
		return;
	}
	for (const FCoopParisMark& Mark : Marks)
	{
		if (not M_Marks.Contains(Mark.Id))
		{
			AddMark(*Fog, Mark);
		}
	}
}

void UCoopParisHud::ShowCrownNames(const FCoopParisBar& Bar) const
{
	UTacticalMapMissionWidgetSubsystem* const MapPanel = UTacticalMapMissionWidgetSubsystem::Get(M_State);
	if (not IsValid(MapPanel))
	{
		return;
	}
	TArray<FTacticalMapPlaceMark> Places;
	for (int32 Index = 0; Bar.bIsShown && Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		Places.Add({M_Map.GetCrownLocation(Crown), CoopParisHudModel::GetShortPlace(Crown),
			UCoopParisStatePanel::GetCrownColour(Bar.Crowns[Index])});
	}
	MapPanel->ShowPlaceMarks(MoveTemp(Places));
}

void UCoopParisHud::AddMark(AFowManager& Fog, const FCoopParisMark& Mark)
{
	const FName Wanted(*FString::Printf(TEXT("CoopParis_%u"), Mark.Id));
	const FName Added = Fog.AddCustomMiniMapIcon(Wanted, Mark.Icon, Mark.Location, FRotator::ZeroRotator, {});
	// A failed icon is not tried again every frame.
	M_Marks.Add(Mark.Id, FShownMark{Added, Mark.Icon});
	TArray<FRTSMinimapIconBrushData> Brushes;
	Fog.AppendCustomMiniMapIconBrushData(Brushes);
	const FRTSMinimapIconBrushData* const Brush = Brushes.FindByPredicate([&Mark](const FRTSMinimapIconBrushData& Entry)
	{
		return Entry.M_IconType == Mark.Icon;
	});
	if (Brush)
	{
		M_Icons->SetIcon(Mark.Id, Mark.Location, Brush->M_Texture.Get());
	}
}

void UCoopParisHud::RemoveMark(const uint32 Id)
{
	FShownMark Mark;
	if (not M_Marks.RemoveAndCopyValue(Id, Mark))
	{
		return;
	}
	if (IsValid(M_Icons))
	{
		M_Icons->RemoveIcon(Id);
	}
	AFowManager* const Fog = M_Viewer.IsValid() ? M_Viewer->GetFowManager() : nullptr;
	if (IsValid(Fog) && not Mark.Name.IsNone())
	{
		Fog->RemoveCustomMiniMapIcon(Mark.Name);
	}
}

void UCoopParisHud::ShowResult(const FCoopParisSnapshot& Snapshot)
{
	bM_ShowsResult = true;
	Clear();
	if (UMainGameUI* const Main = M_Viewer->GetMainMenuUI(); IsValid(Main))
	{
		Main->CloseFullMapView();
		M_HudVisibility = Main->GetVisibility();
		Main->SetVisibility(ESlateVisibility::Collapsed);
	}
	const FCoopParisStageText Text = CoopParisHudModel::MakeResultText(Snapshot);
	M_Overlay->ShowResult(Text, Snapshot.Result == ECoopParisResult::Victory);
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS end_screen player=%d host=%d result=%d title=\"%s\" reason=\"%s\" on_screen=%d"),
	       M_LocalPlayer, GetWorld()->GetNetMode() != NM_Client, static_cast<int32>(Snapshot.Result), *Text.Title.ToString(),
	       *Text.Description.ToString(), M_Overlay->IsInViewport() && M_Overlay->IsVisible());
}

void UCoopParisHud::Clear()
{
	if (const UWorld* const World = GetWorld())
	{
		M_Soundscape.Stop(*World);
	}
	M_Voice.StopOwn();
	for (int32 Index = 0; Index < CoopParis::StageCount; ++Index)
	{
		ReleasePlate(static_cast<ECoopParisStage>(Index + 1));
	}
	ShowMarks({});
	if (IsValid(M_State))
	{
		M_State->ShowLines({});
		M_State->ShowBar(FCoopParisBar());
		ShowCrownNames(FCoopParisBar());
	}
}

void UCoopParisHud::Close()
{
	Clear();
	UMainGameUI* const Main = M_Viewer.IsValid() ? M_Viewer->GetMainMenuUI() : nullptr;
	if (IsValid(Main) && M_HudVisibility.IsSet())
	{
		Main->SetVisibility(M_HudVisibility.GetValue());
	}
	M_HudVisibility.Reset();
	if (IsValid(M_Overlay))
	{
		M_Overlay->RemoveFromParent();
	}
	if (IsValid(M_Icons))
	{
		M_Icons->RemoveFromParent();
	}
	if (IsValid(M_State))
	{
		if (UTacticalMapMissionWidgetSubsystem* const MapPanel = UTacticalMapMissionWidgetSubsystem::Get(M_State))
		{
			MapPanel->RemoveMissionWidget(M_State);
		}
	}
	M_Overlay = nullptr;
	M_Icons = nullptr;
	M_State = nullptr;
	M_Placeholder = nullptr;
	M_Viewer.Reset();
}

bool UCoopParisHud::GetIsValidOverlay() const
{
	if (IsValid(M_Overlay))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Overlay"), TEXT("GetIsValidOverlay"), this);
	return false;
}

bool UCoopParisHud::GetIsValidIcons() const
{
	if (IsValid(M_Icons))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Icons"), TEXT("GetIsValidIcons"), this);
	return false;
}

bool UCoopParisHud::GetIsValidPlaceholder() const
{
	if (IsValid(M_Placeholder))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Placeholder"), TEXT("GetIsValidPlaceholder"), this);
	return false;
}

bool UCoopParisHud::GetIsValidState() const
{
	if (IsValid(M_State))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_State"), TEXT("GetIsValidState"), this);
	return false;
}
