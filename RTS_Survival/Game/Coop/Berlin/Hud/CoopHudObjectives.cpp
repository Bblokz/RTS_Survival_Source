#include "CoopBerlinHud.h"
#include "CoopHudText.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

#include "../../Missions/Host/CoopMissionManager.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Missions/MissionWidgets/MissionWidgetManager/W_MissionWidgetManager.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Player/CPPController.h"

namespace CoopHudObjectives
{
	void Release(UW_Mission* Widget)
	{
		if (not IsValid(Widget))
		{
			return;
		}
		Widget->SetRenderOpacity(1.f);
		Widget->MarkWidgetAsFree();
	}

	void DrawPlate(UW_Mission& Widget, UCoopMissionStage& Placeholder, const UCoopMissionStage& Stage,
		const FCoopHudPlate& Plate, const uint32 Stamp)
	{
		const auto* Watch = Cast<UCoopStayUndetected>(&Stage);
		const FCoopHudText Text = CoopHudText::MakePlate({Stage.CoopTitle, Stage.CoopDescription},
			Watch ? Watch->PatrolFormat : FText::GetEmpty(), Plate);
		FMissionWidgetState State;
		State.MissionTitle = Text.Title;
		State.MissionDescription = Text.Description;
		State.ObjectiveType = Stage.MissionWidgetState.ObjectiveType;
		State.NextButtonType = EMissionWidgetNextButton::Btn_OK;
		const auto& Shown = Widget.GetShownWidgetState();
		if (Widget.GetIsFreeWidget())
		{
			// Live numbers stand in the description, so every plate but the fixed HQ rule starts open.
			const bool bFolded = EBerlinStage(Plate.Stage) == EBerlinStage::KeepHQ;
			Widget.InitMissionWidget(State, &Placeholder, false, bFolded);
		}
		else if (not Shown.MissionTitle.EqualTo(State.MissionTitle)
			|| not Shown.MissionDescription.EqualTo(State.MissionDescription))
		{
			Widget.RefreshMissionWidget(State);
		}
		const uint32 Age = Stamp - Plate.FadeStart.Get(Stamp);
		Widget.SetRenderOpacity(1.f - float(Age) / FCoopHudModel::FadeMs);
	}

	UW_MissionTimer* CreateClock(ACPPController& Viewer)
	{
		constexpr auto TimerPath = TEXT("/Game/RTS_Survival/Blueprints/Missions/MissionUI/W_BP_MissionTimer.W_BP_MissionTimer_C");
		auto* TimerClass = LoadClass<UW_MissionTimer>(nullptr, TimerPath);
		if (not TimerClass)
		{
			return nullptr;
		}
		auto* Clock = CreateWidget<UW_MissionTimer>(&Viewer, TimerClass);
		if (not IsValid(Clock))
		{
			return nullptr;
		}
		constexpr int32 BelowFilms = 5;
		Clock->SetVisibility(ESlateVisibility::HitTestInvisible);
		Clock->AddToViewport(BelowFilms);
		return Clock;
	}

	void DrawClock(UW_MissionTimer& Clock, const FCoopHudTimer& Timer, const FText& Title)
	{
		// InitMissionTimer starts an independent countdown and removes itself on expiry.
		constexpr uint32 Minute = 60;
		const FText Label = Timer.bHeld ? FText::Format(NSLOCTEXT("CoopHud", "Held", "{0}  (paused)"), Title) : Title;
		const FString Time = Timer.Seconds >= Minute
			? FString::Printf(TEXT("%u:%02u"), Timer.Seconds / Minute, Timer.Seconds % Minute)
			: FString::Printf(TEXT("%02u"), Timer.Seconds);
		Clock.SetTimerDisplay(Label, FText::FromString(Time));
	}
}

void UCoopBerlinHud::ReleasePlates()
{
	TArray<uint64> Keys;
	M_Plates.GetKeys(Keys);
	for (const uint64 Key : Keys)
	{
		if (M_Model.Result != ECoopResult::Running || not M_Model.Plates.Contains(Key))
		{
			CoopHudObjectives::Release(M_Plates.FindRef(Key).Get());
			M_Plates.Remove(Key);
		}
	}
}

void UCoopBerlinHud::PresentPlates(ACPPController& Viewer, const ACoopMissionManager& Manager, const uint32 Stamp)
{
	ReleasePlates();
	const auto* Main = Viewer.GetMainMenuUI();
	auto* Pool = IsValid(Main) ? Main->GetMissionManagerWidget() : nullptr;
	if (not IsValid(Pool))
	{
		return;
	}
	M_Model.Plates.ValueStableSort([](const FCoopHudPlate& Left, const FCoopHudPlate& Right)
	{
		return Left.Order < Right.Order;
	});
	bool bExhausted = false;
	for (const auto& Pair : M_Model.Plates)
	{
		const auto* Stage = Manager.FindStage(Pair.Value.Stage);
		if (not IsValid(Stage))
		{
			continue;
		}
		auto* Widget = M_Plates.FindRef(Pair.Key).Get();
		if (not Widget)
		{
			Widget = Pool->GetFreeMissionWidget();
		}
		if (not IsValid(Widget))
		{
			bExhausted = true;
			ReportPlateShortage();
			continue;
		}
		M_Plates.Add(Pair.Key, Widget);
		CoopHudObjectives::DrawPlate(*Widget, *M_Placeholder, *Stage, Pair.Value, Stamp);
	}
	bM_PoolReported = bExhausted;
}

void UCoopBerlinHud::ReportPlateShortage()
{
	if (bM_PoolReported)
	{
		return;
	}
	bM_PoolReported = true;
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Coop Berlin needs %d objective plates. The mission widget pool is exhausted. Provide at least 11 slots."),
		M_Model.Plates.Num()));
}

void UCoopBerlinHud::ReleaseTimers()
{
	TArray<uint32> Keys;
	M_Timers.GetKeys(Keys);
	for (const uint32 Key : Keys)
	{
		if (M_Model.Result == ECoopResult::Running && M_Model.Timers.Contains(Key))
		{
			continue;
		}
		if (auto* Clock = M_Timers.FindRef(Key).Get(); IsValid(Clock))
		{
			Clock->RemoveFromParent();
		}
		M_Timers.Remove(Key);
	}
}

void UCoopBerlinHud::PresentTimers(ACPPController& Viewer, const ACoopMissionManager& Manager)
{
	ReleaseTimers();
	for (const auto& Pair : M_Model.Timers)
	{
		auto* Clock = M_Timers.FindRef(Pair.Key).Get();
		if (not IsValid(Clock))
		{
			Clock = CoopHudObjectives::CreateClock(Viewer);
			M_Timers.Add(Pair.Key, Clock);
		}
		if (not IsValid(Clock))
		{
			continue;
		}
		const auto* Stage = Manager.FindStage(Pair.Value.Stage);
		const FText Title = IsValid(Stage) ? Stage->CoopTitle : FText::GetEmpty();
		const FCoopRow Parent{ECoopRow::Stage, Pair.Value.Stage, {}};
		CoopHudObjectives::DrawClock(*Clock, Pair.Value, CoopHudText::MakeTimerLabel(Title, M_Model.Plates.Find(Parent.Key())));
	}
}
