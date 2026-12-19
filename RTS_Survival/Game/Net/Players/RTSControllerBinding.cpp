#include "RTSControllerBinding.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

#include "RTSOwnerSession.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool FRTSControllerBinding::Bind(const uint8 Owner, const uint8 Viewer, const bool bLocalPlayer)
{
	if (Phase != EOwnerPhase::Constructed || not FRTSPlayers::IsHumanPlayer(Owner, FRTSMatchSlots::Roles)
		|| not FRTSPlayers::IsHumanPlayer(Viewer, FRTSMatchSlots::Roles) || bLocalPlayer != (Owner == Viewer)
		|| (not bLocalPlayer && Owner != FRTSMatchSlots::Guest))
	{
		return false;
	}
	Seat = Owner;
	bLocal = bLocalPlayer;
	Phase = EOwnerPhase::SeatBound;
	return true;
}

bool FRTSControllerBinding::ResolveStart(UWorld& World, const uint8 Owner, FVector& Location,
	EMiniMapStartDirection& Direction)
{
	const auto* Slots = URTSPlayerStatesSubsystem::Match(&World);
	const auto* Choice = Slots ? Slots->Find(Owner) : nullptr;
	if (not Choice || not Choice->Start)
	{
		return false;
	}
	const FName Tag(*LexToString(Choice->Start));
	bool bFound = false;
	for (TActorIterator<APlayerStart> It(&World); It; ++It)
	{
		if (It->PlayerStartTag != Tag)
		{
			continue;
		}
		if (bFound)
		{
			return false;
		}
		bFound = true;
		Location = It->GetActorLocation();
		const FVector Forward = It->GetActorForwardVector();
		Direction = FMath::Abs(Forward.X) >= FMath::Abs(Forward.Y)
			? (Forward.X > 0 ? EMiniMapStartDirection::South : EMiniMapStartDirection::North)
			: (Forward.Y > 0 ? EMiniMapStartDirection::West : EMiniMapStartDirection::East);
	}
#if RTS_WITH_MAP_TESTS
	// The small map has no paired co-op start tags. Only the test camera needs a fallback.
	if (not bFound && FParse::Param(FCommandLine::Get(), TEXT("NetSmokeLive")))
	{
		Location = FVector::ZeroVector;
		Direction = EMiniMapStartDirection::North;
		return true;
	}
#endif
	return bFound;
}

bool FRTSControllerBinding::Attach(ACPPController& Controller)
{
	UWorld* World = Controller.GetWorld();
	const auto* Slots = URTSPlayerStatesSubsystem::Match(World);
	const auto* Table = World ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr;
	if (not Slots || not Table || not Bind(Table->GetRegisteredSlot(&Controller), Slots->Viewer(),
		Controller.IsLocalController() && Controller.GetLocalPlayer() != nullptr))
	{
		return false;
	}
	Endpoint = &Controller;
	const auto* Setup = URTSLobbyService::Frozen(World);
	if (Setup)
	{
		Choices = Setup->Row(Seat).Choices;
	}
	else
	{
		Choices.Faction = Slots->Find(Seat)->Faction;
		Choices.Palette = Slots->Find(Seat)->Palette;
	}
	if (not Choices.Legal() || Choices.Faction != Slots->Find(Seat)->Faction
		|| not ResolveStart(*World, Seat, Start, Direction))
	{
		return false;
	}
	Controller.DisableInput(&Controller);
	if (not bLocal)
	{
		Controller.bShowMouseCursor = false;
		if (auto* Audio = Controller.GetPlayerAudioController(); IsValid(Audio))
		{
			Audio->bM_RemoteAudio = true;
		}
		TInlineComponentArray<UActorComponent*> Components(&Controller);
		for (auto* Component : Components)
		{
			if (IsValid(Component) && Component->GetClass()->GetPathName().StartsWith(TEXT("/Script/RTS_Survival.")))
			{
				Component->Deactivate();
				Component->SetComponentTickEnabled(false);
				Component->UnregisterComponent();
			}
		}
	}
	Phase = bLocal ? EOwnerPhase::LocalReady : EOwnerPhase::RemoteReady;
	return true;
}

bool FRTSControllerBinding::StartAudio()
{
	if (not bLocal || bAudio || Phase != EOwnerPhase::LocalReady)
	{
		return false;
	}
	bAudio = true;
	++PoolRequests;
	return true;
}

bool FRTSControllerBinding::ApplyBaseline(const bool bReleased)
{
	if (not bReleased || (Phase != EOwnerPhase::LocalReady && Phase != EOwnerPhase::RemoteReady))
	{
		return false;
	}
	Phase = EOwnerPhase::BaselineApplied;
	auto* const Controller = bLocal ? Endpoint.Get() : nullptr;
	auto* const Audio = Controller ? Controller->GetPlayerAudioController() : nullptr;
	if (IsValid(Audio))
	{
		Audio->PrepareGuestVoiceBank();
	}
	if (Controller)
	{
		Controller->EnableInput(Controller);
	}
	Phase = EOwnerPhase::Interactive;
	if (not IsValid(Audio))
	{
		return true;
	}
	const auto Cues = MoveTemp(Audio->M_DeferredCues);
	for (const auto& Cue : Cues)
	{
		if (Cue.Speaker.Get())
		{
			Audio->PlayVoiceLine(Cue.Speaker.Get(), Cue.Voice, Cue.bForce, Cue.bQueue);
		}
	}
	return true;
}

void FRTSControllerBinding::Detach()
{
	Phase = EOwnerPhase::Detached;
	if (auto* Controller = Endpoint.Get(); bLocal && Controller)
	{
		Controller->DisableInput(Controller);
	}
	Endpoint.Reset();
}

FRTSControllerBinding* FRTSControllerBinding::Find(const AActor* Controller)
{
	auto* Session = IsValid(Controller) ? FRTSOwnerSession::Find(Controller->GetWorld()) : nullptr;
	return Session ? Session->Binding(Controller) : nullptr;
}

bool FRTSControllerBinding::Local(const AActor* Controller)
{
	const auto* Binding = Find(Controller);
	if (Binding)
	{
		return Binding->bLocal;
	}
	// Legacy spectator fixtures have no owner stream. A replacement remote PC is never local.
	const auto* Local = Cast<ACPPController>(Controller);
	return IsValid(Local) && Local->IsLocalController() && not FRTSOwnerSession::Find(Local->GetWorld());
}

bool FRTSControllerBinding::ReadOnly(const UObject* Context)
{
	return FRTSPlayers::HasMatchRoles() && Context && Context->GetWorld()
		&& Context->GetWorld()->GetNetMode() == NM_Client;
}

ANomadicVehicle* FRTSControllerBinding::Headquarters(const UObject* Context, const uint8 Owner)
{
	const auto* Units = FRTS_Statics::GetGameUnitManager(Context);
	if (not IsValid(Units))
	{
		return nullptr;
	}
	const auto Tanks = Units->GetTanksOfPlayerView(Owner);
	for (auto* Tank : Tanks)
	{
		auto* Nomadic = Cast<ANomadicVehicle>(Tank);
		if (not IsValid(Nomadic) || not IsValid(Nomadic->GetRTSComponent()))
		{
			continue;
		}
		const auto Type = Nomadic->GetRTSComponent()->GetSubtypeAsNomadicSubtype();
		if (Type == ENomadicSubtype::Nomadic_GerHq || Type == ENomadicSubtype::Nomadic_RusHq)
		{
			return Nomadic;
		}
	}
	return nullptr;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSGuestBaselineTest, "RTS.Net.Owner.AudioBaseline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSGuestBaselineTest::RunTest(const FString&)
{
	FRTSControllerBinding Binding;
	Binding.Phase = EOwnerPhase::LocalReady;
	TestTrue(TEXT("Hold before release"), not Binding.ApplyBaseline(false) && Binding.WaitingForVoiceBaseline());
	TestTrue(TEXT("Play after baseline"), Binding.ApplyBaseline(true) && not Binding.WaitingForVoiceBaseline());
	Binding.Detach();
	TestFalse(TEXT("Detached discards cues"), Binding.WaitingForVoiceBaseline());
	return true;
}
#endif
