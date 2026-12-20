#include "RTSSelectionPlayCheckSubsystem.h"

#if RTS_WITH_MAP_TESTS
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "RTS_Survival/Player/RTSPrimaryClickContext/RTSPrimaryClickContext.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/GameUI/ActionUI/ActionUIManager/ActionUIManager.h"
#include "RTS_Survival/GameUI/ActionUI/ItemActionUI/W_ItemActionUI.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/GameUI_Utils/AGameUIController.h"
#include "RTS_Survival/Player/HUD/CPPHUD.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSSelectionCheck
{
	const TCHAR* Result(const bool bPassed)
	{
		return bPassed ? TEXT("PASS") : TEXT("FAIL");
	}

	struct FScreen
	{
		int32 Local = 0;
		int32 Width = 0;
		int32 Height = 0;
		int32 OnScreen = 0;
		int32 Total = 0;
		TMap<int32, int32> Counts;
		TMap<int32, AActor*> Samples;

		template<class TUnit>
		void Count(const TArray<TUnit*>& Units)
		{
			for (TUnit* Unit : Units)
			{
				++Counts.FindOrAdd(FRTSPlayers::GetOwningPlayerOfActor(Unit));
				++Total;
			}
		}

		void Sample(ACPPController& Controller, AActor* Unit)
		{
			const auto* const Selection = Unit->FindComponentByClass<USelectionComponent>();
			if (not IsValid(Selection) || not Selection->GetCanBeSelected() || not IsValid(Selection->GetSelectionArea())
				|| not RTSFunctionLibrary::RTSIsValid(Unit) || FRTSNetRole::GetIsLingeringDeadPawn(Unit))
			{
				return;
			}
			const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(Unit);
			const auto* const Pawn = Cast<ASelectablePawnMaster>(Unit);
			const auto* const Structure = Cast<ASelectableActorObjectsMaster>(Unit);
			if (Owner != FRTSMatchSlots::Soviet && (not FRTSLocalFog::Allows(Unit)
				|| (Pawn && Pawn->GetIsHidden()) || (Structure && Structure->bIsHidden)))
			{
				return;
			}
			if (not Samples.Contains(Owner))
			{
				Samples.Add(Owner, Unit);
			}
			FVector2D Screen;
			if (Owner == Local && Controller.ProjectWorldLocationToScreen(Selection->GetSelectionArea()->Bounds.Origin, Screen)
				&& Screen.X >= 0 && Screen.X <= Width && Screen.Y >= 0 && Screen.Y <= Height)
			{
				++OnScreen;
			}
		}

		template<class TUnit>
		void Scan(ACPPController& Controller)
		{
			for (TActorIterator<TUnit> Unit(Controller.GetWorld()); Unit; ++Unit)
			{
				Sample(Controller, *Unit);
			}
		}

		void CheckBox(ACPPController& Controller)
		{
			Local = FRTSPlayerStates::GetLocalPlayer(&Controller);
			Controller.GetViewportSize(Width, Height);
			Scan<ASelectablePawnMaster>(Controller);
			Scan<ASelectableActorObjectsMaster>(Controller);
			Scan<ASquadUnit>(Controller);
			auto* const Hud = Cast<ACPPHUD>(Controller.GetHUD());
			if (IsValid(Hud))
			{
				TArray<ASquadUnit*> Soldiers;
				TArray<ASelectableActorObjectsMaster*> Structures;
				TArray<ASelectablePawnMaster*> Pawns;
				Hud->GetAllSelectableUnitsOnScreen(Soldiers, Structures, Pawns);
				Count(Soldiers);
				Count(Structures);
				Count(Pawns);
			}
			const bool bPass = IsValid(Hud) && FRTSPlayers::IsHumanPlayer(Local) && Width > 0 && Height > 0 && Total == Counts.FindRef(Local)
				&& (OnScreen == 0 || Total > 0);
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK SELECT check=box local=%d centers=%d total=%d host=%d guest=%d soviet=%d neutral=%d result=%s"),
				Local, OnScreen, Total, Counts.FindRef(FRTSMatchSlots::Host), Counts.FindRef(FRTSMatchSlots::Guest),
				Counts.FindRef(FRTSMatchSlots::Soviet), Counts.FindRef(RTSPlayers::NeutralOwner), Result(bPass));
		}

		void CheckRules(ACPPController& Controller, const int32 Owner) const
		{
			const bool bBox = FRTSPlayers::IsPlayerInMask(Owner, FRTSPlayerStates::SelectionMask(&Controller));
			const bool bControl = FRTSPlayerStates::CanControl(&Controller, Owner);
			const bool bInspect = FRTSPlayerStates::CanInspect(&Controller, Owner);
			const bool bPass = IsValid(Samples.FindRef(Owner)) && bBox == (Owner == Local)
				&& bControl == bBox && bInspect == (Owner != FRTSMatchSlots::Soviet);
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK SELECT check=rules local=%d owner=%d unit=%s box=%d inspect=%d control=%d result=%s"),
				Local, Owner, *GetNameSafe(Samples.FindRef(Owner)), bBox, bInspect, bControl, Result(bPass));
		}
	};

	struct FPreviousSelection
	{
		TArray<ASelectablePawnMaster*> Pawns;
		TArray<ASquadController*> Squads;
		TArray<ASelectableActorObjectsMaster*> Structures;
		TWeakObjectPtr<AActor> Primary;
		EAllUnitType Type;

		explicit FPreviousSelection(const ACPPController& Controller)
			: Pawns(Controller.TSelectedPawnMasters), Squads(Controller.TSelectedSquadControllers),
			  Structures(Controller.TSelectedActorsMasters), Primary(Controller.GetPrimarySelectedUnit()),
			  Type(Controller.GetGameUIController()->GetPrimarySelectedUnitType())
		{
		}

		void RestoreUnits(ACPPController& Controller) const
		{
			Controller.ResetSelectionArrays();
			Controller.TSelectedPawnMasters = Pawns;
			Controller.TSelectedSquadControllers = Squads;
			Controller.TSelectedActorsMasters = Structures;
			for (auto* const Pawn : Pawns)
			{
				if (IsValid(Pawn))
				{
					Pawn->SetUnitSelected(true);
				}
			}
			for (auto* const Squad : Squads)
			{
				if (IsValid(Squad))
				{
					Squad->SetSquadSelected(true);
				}
			}
			for (auto* const Structure : Structures)
			{
				if (IsValid(Structure))
				{
					Structure->SetUnitSelected(true);
				}
			}
		}
	};
}

bool URTSSelectionPlayCheckSubsystem::bM_ProbingPress = false;
int32 URTSSelectionPlayCheckSubsystem::M_Clicks = 0;

void URTSSelectionPlayCheckSubsystem::TracePress(const TCHAR* Step)
{
	if (bM_ProbingPress)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PRESS_STEP frame=%llu step=%s"), GFrameCounter, Step);
	}
}

bool URTSSelectionPlayCheckSubsystem::TryCountClick()
{
	if (not bM_ProbingPress)
	{
		return false;
	}
	TracePress(TEXT("click"));
	++M_Clicks;
	return true;
}

void URTSSelectionPlayCheckSubsystem::ProbePress(ACPPController& Controller)
{
	// The middle one is a normal click: longer than the hold that starts a box, shorter than the longest tap.
	constexpr double PressSeconds[] = {0.04, 0.15, 0.35};
	constexpr double SettleSeconds = 0.5;
	constexpr int32 Rounds = 2;
	constexpr int32 PressCount = UE_ARRAY_COUNT(PressSeconds) * Rounds;
	if (M_PressIndex >= PressCount)
	{
		ProbeOrbit(Controller, GetWorld()->GetDeltaSeconds());
		return;
	}
	const double Wanted = PressSeconds[M_PressIndex % UE_ARRAY_COUNT(PressSeconds)];
	const double Now = FPlatformTime::Seconds();
	if (M_PressStep == 0)
	{
		// The first frames of a battle still hitch and can swallow a short press.
		constexpr double StartSeconds = 5.;
		M_PressStep = Now + StartSeconds;
	}
	if (bM_Pressed)
	{
		if (Now - M_PressStep >= Wanted)
		{
			TracePress(TEXT("release"));
			Controller.InputKey(FInputKeyParams(EKeys::LeftMouseButton, IE_Released, 0.));
			bM_Pressed = false;
			M_PressStep = Now;
		}
		return;
	}
	if (Now - M_PressStep < SettleSeconds)
	{
		return;
	}
	if (bM_ProbingPress)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK SELECT check=press seconds=%.2f clicks=%d result=%s"),
			Wanted, M_Clicks, RTSSelectionCheck::Result(M_Clicks == 1));
		bM_ProbingPress = false;
		++M_PressIndex;
		return;
	}
	M_Clicks = 0;
	bM_ProbingPress = true;
	bM_Pressed = true;
	M_PressStep = Now;
	TracePress(TEXT("press"));
	Controller.InputKey(FInputKeyParams(EKeys::LeftMouseButton, IE_Pressed, 1.));
}

void URTSSelectionPlayCheckSubsystem::ProbeOrbit(ACPPController& Controller, const float DeltaTime)
{
	constexpr double DragSeconds = 0.4;
	constexpr double MouseStep = 4.;
	constexpr float MinTurnDegrees = 1.f;
	ACameraPawn* const Camera = Controller.GetCameraPawn();
	if (bM_OrbitDone || not IsValid(Camera))
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_OrbitStart == 0)
	{
		M_OrbitStart = Now;
		M_OrbitFrom = Camera->GetActorRotation();
		Controller.InputKey(FInputKeyParams(EKeys::MiddleMouseButton, IE_Pressed, 1.));
		return;
	}
	if (Now - M_OrbitStart < DragSeconds)
	{
		Controller.InputKey(FInputKeyParams(EKeys::MouseX, MouseStep, DeltaTime, 1));
		return;
	}
	Controller.InputKey(FInputKeyParams(EKeys::MiddleMouseButton, IE_Released, 0.));
	bM_OrbitDone = true;
	const float Turned = FMath::Abs(FRotator::NormalizeAxis(Camera->GetActorRotation().Yaw - M_OrbitFrom.Yaw));
	Camera->SetActorRotation(M_OrbitFrom);
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK SELECT check=orbit turned=%.1f result=%s"),
		Turned, RTSSelectionCheck::Result(Turned >= MinTurnDegrees));
}

int32 URTSSelectionPlayCheckSubsystem::CountFilledSlots(const ACPPController& Controller)
{
	const auto* const Menu = Controller.GetMainMenuUI();
	const UActionUIManager* const Panel = IsValid(Menu) ? Menu->M_ActionUIManager.Get() : nullptr;
	if (not IsValid(Panel))
	{
		return INDEX_NONE;
	}
	int32 Filled = 0;
	for (const UW_ItemActionUI* const Slot : Panel->M_TActionUI_Items)
	{
		// A slot the ally's empty list never reached also still looks enabled.
		Filled += int32(not IsValid(Slot) || Slot->GetAbility() != EAbilityID::IdNoAbility
			|| (Controller.IsInspectingAlly() && Slot->GetIsEnabled()));
	}
	return Filled;
}

void URTSSelectionPlayCheckSubsystem::Probe(ACPPController& Controller, AActor* Own, AActor* Ally, const FRTSOrderSession& Orders)
{
	if (not IsValid(Own) || not IsValid(Ally) || not IsValid(Controller.GetGameUIController()))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK SELECT check=input ready=0 result=FAIL"));
		return;
	}
	const RTSSelectionCheck::FPreviousSelection Previous(Controller);
	const bool bWasInspecting = Controller.IsInspectingAlly();
	const TGuardValue<bool> Shift(Controller.bIsHoldingShift, false);
	const TGuardValue<bool> Control(Controller.bIsHoldingControl, false);
	const TGuardValue<bool> CountCalls(FRTSOrderSession::bCheckingSelection, true);
	const uint64 Before = FRTSOrderSession::RouterCalls;
	const uint32 Next = Orders.NextId;
	const int32 Pending = Orders.Pending.Num();
	Controller.UpdateUIForSelectionAction(Controller.ClickUnit_GetSelectionAction(Own), Own);
	const int32 OwnSlots = CountFilledSlots(Controller);
	Controller.UpdateUIForSelectionAction(Controller.ClickUnit_GetSelectionAction(Ally), Ally);
	const auto* const Soldier = Cast<ASquadUnit>(Ally);
	AActor* const Expected = Soldier ? static_cast<AActor*>(Soldier->GetSquadControllerChecked().Get()) : Ally;
	const auto* const Selection = Ally->FindComponentByClass<USelectionComponent>();
	const bool bSelected = IsValid(Selection) && Selection->GetIsSelected()
		&& Controller.IsInspectingAlly() && Controller.GetPrimarySelectedUnit() == Expected
		&& not Controller.IsAnyUnitSelected();
	const int32 FilledSlots = CountFilledSlots(Controller);
	if (bSelected)
	{
		Controller.SecondaryClickStart();
		Controller.SecondaryClick();
		Controller.IssueMiniMapMoveOrder(Ally->GetActorLocation());
		constexpr int32 FirstActionButton = 0;
		Controller.ActivateActionButton(FirstActionButton);
	}
	const uint64 Calls = FRTSOrderSession::RouterCalls - Before;
	const bool bQuiet = Calls == 0 && Next == Orders.NextId && Pending == Orders.Pending.Num();
	if (bWasInspecting)
	{
		Controller.TryInspectAlly(Previous.Primary.Get());
	}
	else
	{
		Previous.RestoreUnits(Controller);
		Controller.RebuildGameUIHierarchy();
		if (Previous.Primary.Get() && Previous.Primary.Get() != Controller.GetPrimarySelectedUnit())
		{
			Controller.GetGameUIController()->TryAdvancePrimaryToUnitType(Previous.Type, &Controller.TSelectedPawnMasters,
				&Controller.TSelectedSquadControllers, &Controller.TSelectedActorsMasters, Previous.Primary.Get());
		}
	}
	const bool bRestored = Controller.GetPrimarySelectedUnit() == Previous.Primary.Get()
		&& Controller.TSelectedPawnMasters == Previous.Pawns && Controller.TSelectedSquadControllers == Previous.Squads
		&& Controller.TSelectedActorsMasters == Previous.Structures && bWasInspecting == Controller.IsInspectingAlly();
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK SELECT check=input selected=%d own_slots=%d filled_slots=%d calls=%llu sent=%u pendingDelta=%d restored=%d result=%s"),
		bSelected, OwnSlots, FilledSlots, Calls, Orders.NextId - Next, Orders.Pending.Num() - Pending, bRestored,
		RTSSelectionCheck::Result(bSelected && FilledSlots == 0 && bQuiet && bRestored));
}
#endif

bool URTSSelectionPlayCheckSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlayCheck"));
#else
	return false;
#endif
}

TStatId URTSSelectionPlayCheckSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSSelectionPlayCheckSubsystem, STATGROUP_Tickables);
}

void URTSSelectionPlayCheckSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	UWorld* const World = GetWorld();
	const auto* const Start = FRTSMatchStart::Find(World);
	if (not Start || not Start->bReleased || Start->CoopBlocked() || not Start->Orders
		|| not FRTSPlayers::HasMatchRoles())
	{
		return;
	}
	auto* const Controller = FRTS_Statics::GetRTSController(World);
	if (IsValid(Controller))
	{
		ProbePress(*Controller);
	}
	if (World->GetTimeSeconds() < M_NextCheck)
	{
		return;
	}
	if (not IsValid(Controller) || Controller->GetIsPreviewBuildingActive() || Controller->bM_IsActionButtonActive
		|| Controller->GetIsSellModeActive() || Controller->M_PrimaryClickContext != ERTSPrimaryClickContext::RegularPrimaryClick)
	{
		return;
	}
	constexpr double IntervalSeconds = 10.;
	M_NextCheck = World->GetTimeSeconds() + IntervalSeconds;
	RTSSelectionCheck::FScreen Screen;
	Screen.CheckBox(*Controller);
	const int32 Ally = Screen.Local == FRTSMatchSlots::Host ? FRTSMatchSlots::Guest : FRTSMatchSlots::Host;
	Screen.CheckRules(*Controller, Screen.Local);
	Screen.CheckRules(*Controller, Ally);
	Screen.CheckRules(*Controller, FRTSMatchSlots::Soviet);
	Probe(*Controller, Screen.Samples.FindRef(Screen.Local), Screen.Samples.FindRef(Ally), *Start->Orders);
#endif
}
