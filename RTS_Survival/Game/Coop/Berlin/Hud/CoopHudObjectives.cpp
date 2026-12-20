#include "CoopBerlinHud.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

#include "../../Missions/Host/CoopMissionManager.h"
#include "Components/RichTextBlock.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Missions/MissionWidgets/MissionWidgetManager/W_MissionWidgetManager.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Player/CPPController.h"

namespace CoopHudObjectives
{
	FText HomeState(const ECoopHome State)
	{
		switch (State)
		{
		case ECoopHome::Deployed:
			return NSLOCTEXT("CoopHud", "Deployed", "Deployed");
		case ECoopHome::Mobile:
			return NSLOCTEXT("CoopHud", "Mobile", "Mobile");
		case ECoopHome::Destroyed:
			return NSLOCTEXT("CoopHud", "Destroyed", "Destroyed");
		default:
			return NSLOCTEXT("CoopHud", "Pending", "Pending");
		}
	}

	FText Homes(const UCoopKeepHQ& Stage, const FCoopHudPlate& Plate)
	{
		FText Title = Stage.CoopTitle;
		for (const auto& Home : Plate.Homes)
		{
			const int32 Index = Home.Owner - 1;
			const FText Label = Stage.HomeLabels.IsValidIndex(Index) ? Stage.HomeLabels[Index]
				: FText::Format(NSLOCTEXT("CoopHud", "Player", "Player {0}"), int32(Home.Owner));
			const FText Format = Home.bLocal ? NSLOCTEXT("CoopHud", "Mine", "{0}\n{1} (you)  {2}")
				: NSLOCTEXT("CoopHud", "Partner", "{0}\n{1}  {2}");
			Title = FText::Format(Format, Title, Label, HomeState(Home.State));
		}
		return Title;
	}

	FText Title(const UCoopMissionStage& Stage, const FCoopHudPlate& Plate)
	{
		if (const auto* Home = Cast<UCoopKeepHQ>(&Stage))
		{
			return Homes(*Home, Plate);
		}
		const auto Id = EBerlinStage(Plate.Stage);
		if (const auto* Watch = Cast<UCoopStayUndetected>(&Stage); Watch && not Watch->PatrolFormat.IsEmpty())
		{
			FFormatNamedArguments Arguments;
			Arguments.Add(TEXT("0"), Plate.Progress);
			Arguments.Add(TEXT("Count"), Plate.Progress);
			Arguments.Add(TEXT("Patrols"), Plate.Progress);
			return FText::Format(NSLOCTEXT("CoopHud", "Watch", "{0}  {1}"), Stage.CoopTitle,
				FText::Format(Watch->PatrolFormat, Arguments));
		}
		if (Id == EBerlinStage::HoldRelay && Plate.Target)
		{
			constexpr uint64 FullPercent = 100;
			const uint32 Percent = uint32(FullPercent * Plate.Progress / Plate.Target);
			return FText::Format(NSLOCTEXT("CoopHud", "Transfer", "{0}  {1}%"), Stage.CoopTitle, Percent);
		}
		if (Plate.Target)
		{
			const FText Format = Id == EBerlinStage::Counterattack
				? NSLOCTEXT("CoopHud", "Waves", "{0}  Waves {1}/{2}")
				: NSLOCTEXT("CoopHud", "Count", "{0}  {1}/{2}");
			return FText::Format(Format, Stage.CoopTitle, Plate.Progress, Plate.Target);
		}
		if (Id == EBerlinStage::Patrols || Id == EBerlinStage::StopRunners || Id == EBerlinStage::StayUndetected)
		{
			return FText::Format(NSLOCTEXT("CoopHud", "Remaining", "{0}  ({1})"), Stage.CoopTitle, Plate.Progress);
		}
		return Stage.CoopTitle;
	}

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
		FMissionWidgetState State;
		State.MissionTitle = Title(Stage, Plate);
		State.MissionDescription = Stage.CoopDescription;
		State.ObjectiveType = Stage.MissionWidgetState.ObjectiveType;
		State.NextButtonType = EMissionWidgetNextButton::Btn_OK;
		const auto& Shown = Widget.GetShownWidgetState();
		if (Widget.GetIsFreeWidget())
		{
			Widget.InitMissionWidget(State, &Placeholder, false, true);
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

	void DrawClock(UW_MissionTimer& Clock, const FCoopHudTimer& Timer, const FText& Title, const int32 Slot)
	{
		// InitMissionTimer starts an independent countdown and removes itself on expiry.
		auto* Label = Cast<URichTextBlock>(Clock.GetWidgetFromName(TEXT("M_TimerText")));
		auto* Digits = Cast<URichTextBlock>(Clock.GetWidgetFromName(TEXT("M_ClockText")));
		if (not IsValid(Label) || not IsValid(Digits))
		{
			return;
		}
		constexpr float RowHeight = 72.f;
		constexpr uint32 Minute = 60;
		Clock.SetRenderTranslation(FVector2D(0.f, RowHeight * Slot));
		Label->SetText(Timer.bHeld ? FText::Format(NSLOCTEXT("CoopHud", "Held", "{0}  (paused)"), Title) : Title);
		const FString Time = Timer.Seconds >= Minute
			? FString::Printf(TEXT("<Text_Armor>%u:%02u</>"), Timer.Seconds / Minute, Timer.Seconds % Minute)
			: FString::Printf(TEXT("<Text_Armor>%02u</>"), Timer.Seconds);
		Digits->SetText(FText::FromString(Time));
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
	int32 Slot = 0;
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
		CoopHudObjectives::DrawClock(*Clock, Pair.Value, Title, Slot++);
	}
}
