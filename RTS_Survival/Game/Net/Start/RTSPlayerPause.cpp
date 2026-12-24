#include "RTSPlayerPause.h"
#include "RTSMatchStart.h"
#include "../Lobby/RTSLobbyService.h"
#include "../Resume/RTSReturnLobby.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"

bool FRTSPauseRules::IsPlayerPause(const FRTSPauseFacts& Facts)
{
	return Facts.bWorldPaused && Facts.bRealPauser && Facts.bReleased
		&& not Facts.bReconnecting && not Facts.bCoopBlocked;
}

bool FRTSPauseRules::HoldsOrders(const FRTSPauseFacts& Facts)
{
	return Facts.bWorldPaused && not IsPlayerPause(Facts);
}

ERTSPauseWish FRTSPauseRules::Wanted(const ERTSPauseGameOptions Option, const bool bPaused)
{
	switch (Option)
	{
	case ERTSPauseGameOptions::FlipFlop:
		return bPaused ? ERTSPauseWish::Resume : ERTSPauseWish::Pause;
	case ERTSPauseGameOptions::ForcePause:
		return bPaused ? ERTSPauseWish::None : ERTSPauseWish::Pause;
	case ERTSPauseGameOptions::ForceUnpause:
		return bPaused ? ERTSPauseWish::ResumeOwn : ERTSPauseWish::None;
	default:
		return ERTSPauseWish::None;
	}
}

ERTSPauseWish FRTSPauseRules::Merge(const ERTSPauseWish Unsent, const ERTSPauseWish Next)
{
	// The wider resume already covers the pause of the menu that closes now.
	const bool bCovered = Unsent == ERTSPauseWish::Resume && Next == ERTSPauseWish::ResumeOwn;
	return bCovered || Next == ERTSPauseWish::None ? Unsent : Next;
}

ERTSPauseWish FRTSPauseRules::Decide(const ERTSPauseWish Wish, const bool bPaused, const bool bOwnPause,
	const bool bMayPause)
{
	switch (Wish)
	{
	case ERTSPauseWish::Pause:
		return not bPaused && bMayPause ? ERTSPauseWish::Pause : ERTSPauseWish::None;
	case ERTSPauseWish::Resume:
		return bPaused ? ERTSPauseWish::Resume : ERTSPauseWish::None;
	case ERTSPauseWish::ResumeOwn:
		return bPaused && bOwnPause ? ERTSPauseWish::Resume : ERTSPauseWish::None;
	default:
		return ERTSPauseWish::None;
	}
}

FRTSStartWire FRTSPauseRules::Write(const ERTSPauseWish Wish)
{
	FRTSStartWire Body;
	Body.Put(uint8(Wish), 1);
	return Body;
}

bool FRTSPauseRules::Read(FRTSStartWire& Body, ERTSPauseWish& Wish)
{
	const uint8 Value = uint8(Body.Read(1));
	if (not Body.Complete() || Value < uint8(ERTSPauseWish::Pause) || Value > uint8(ERTSPauseWish::ResumeOwn))
	{
		return false;
	}
	Wish = ERTSPauseWish(Value);
	return true;
}

const APlayerState* FRTSPlayerPause::Pauser(const UWorld& World)
{
	const auto* const Settings = World.GetWorldSettings();
	const APlayerState* const State = IsValid(Settings) ? Settings->GetPauserPlayerState() : nullptr;
	return IsValid(State) && not State->IsTemplate() ? State : nullptr;
}

FRTSPauseFacts FRTSPlayerPause::Facts(const FRTSMatchStart& Start)
{
	FRTSPauseFacts Result;
	const UWorld* const World = Start.World.Get();
	if (not World)
	{
		return Result;
	}
	Result.bWorldPaused = World->IsPaused();
	Result.bRealPauser = Pauser(*World) != nullptr;
	Result.bReleased = Start.bReleased && not Start.Failed();
	Result.bReconnecting = Start.Resume && Start.Resume->Blocked();
	Result.bCoopBlocked = Start.CoopBlocked();
	return Result;
}

bool FRTSPlayerPause::Route(ACPPController& Controller, const ERTSPauseGameOptions Option)
{
	UWorld* const World = Controller.GetWorld();
	auto* const Start = FRTSMatchStart::Find(World);
	if (not Start)
	{
		return false;
	}
	Start->PlayerPause.Request(*Start, *World, Controller, Option);
	return true;
}

bool FRTSPlayerPause::AllowedHere(const ACPPController& Controller, const ERTSPauseGameOptions Option,
	const ERTSPauseWish Wish)
{
	// Only a new pause is refused during a film. Ending one must always work, or nobody could go on.
	if (Wish == ERTSPauseWish::Pause && Controller.PauseGame_GetIsPauseBlockedByCinematic())
	{
		return false;
	}
	return not Controller.PauseGame_GetIsGameLocked() && not Controller.PauseGame_GetIsUnpauseBlockedByMenu(Option);
}

void FRTSPlayerPause::Request(FRTSMatchStart& Start, UWorld& World, ACPPController& Controller,
	const ERTSPauseGameOptions Option)
{
	if (not Start.bReleased || Start.Failed())
	{
		return;
	}
	if (Start.Resume && Start.Resume->Blocked())
	{
		if (Start.bHost && Option == ERTSPauseGameOptions::ForceUnpause)
		{
			// The menu closed while the other player was away: do not come back into its pause.
			Start.Resume->Host.Fence.PreviousPauser.Reset();
		}
		return;
	}
	const APlayerState* const Current = Pauser(World);
	const bool bAwaitsHost = FPlatformTime::Seconds() < M_ExpectedUntil;
	const auto Wish = FRTSPauseRules::Wanted(Option, bAwaitsHost ? bM_Expected : Current != nullptr);
	if (Wish == ERTSPauseWish::None || not AllowedHere(Controller, Option, Wish))
	{
		return;
	}
	if (Start.bHost)
	{
		constexpr bool bMayPause = true;
		Apply(Start, World, Controller, Wish, bMayPause);
		return;
	}
	QueueForHost(Wish, Current && Current != Controller.PlayerState);
}

void FRTSPlayerPause::QueueForHost(const ERTSPauseWish Wish, const bool bPausedByOther)
{
	M_Unsent = FRTSPauseRules::Merge(M_Unsent, Wish);
	if (Wish == ERTSPauseWish::ResumeOwn && bPausedByOther)
	{
		// Only withdraws an own pause that crossed with the other player's. Theirs stays on.
		return;
	}
	constexpr double AnswerSeconds = 1.;
	bM_Expected = Wish == ERTSPauseWish::Pause;
	M_ExpectedUntil = FPlatformTime::Seconds() + AnswerSeconds;
}

void FRTSPlayerPause::Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send)
{
	if (M_Unsent != ERTSPauseWish::None && Send(ERTSControl::PauseWish, FRTSPauseRules::Write(M_Unsent)))
	{
		M_Unsent = ERTSPauseWish::None;
	}
}

bool FRTSPlayerPause::Receive(FRTSMatchStart& Start, FRTSStartWire& Body)
{
	ERTSPauseWish Wish = ERTSPauseWish::None;
	if (not FRTSPauseRules::Read(Body, Wish))
	{
		return false;
	}
	UWorld* const World = Start.World.Get();
	const auto* const Endpoint = Start.Link.Get();
	auto* const Guest = Endpoint ? Cast<APlayerController>(Endpoint->GetOwner()) : nullptr;
	const auto* const Local = World ? Cast<ACPPController>(World->GetFirstPlayerController()) : nullptr;
	if (not Start.bHost || not Start.bReleased || Start.Failed() || (Start.Resume && Start.Resume->Blocked())
		|| not IsValid(Guest) || not IsValid(Local))
	{
		return true;
	}
	const bool bMayPause = not Start.CoopBlocked() && not Local->bM_IsCinematicTakeOverActive
		&& not Local->GetIsGameLocked();
	Apply(Start, *World, *Guest, Wish, bMayPause);
	return true;
}

void FRTSPlayerPause::Apply(const FRTSMatchStart& Start, UWorld& World, APlayerController& Asker,
	const ERTSPauseWish Wish, const bool bMayPause)
{
	const APlayerState* const Current = Pauser(World);
	const auto Step = FRTSPauseRules::Decide(Wish, Current != nullptr, Current == Asker.PlayerState, bMayPause);
	const bool bGuest = not Asker.IsLocalController();
	UE_LOG(LogTemp, Display, TEXT("RTS_PAUSE request by=%s wish=%d applied=%d"),
		bGuest ? TEXT("guest") : TEXT("host"), int32(Wish), int32(Step != ERTSPauseWish::None));
	if (Step == ERTSPauseWish::None)
	{
		return;
	}
	const bool bPause = Step == ERTSPauseWish::Pause;
	Asker.SetPause(bPause);
	bM_GuestStarted = bPause && bGuest;
	if (auto* const Settings = World.GetWorldSettings())
	{
		// The net driver schedules by world time, which stands still from now on.
		Settings->ForceNetUpdate();
	}
	Follow(Start, World);
}

void FRTSPlayerPause::SetLocal(ACPPController& Viewer, UWorld& World, const bool bPaused, const bool bAnnounce)
{
	if (Viewer.M_PauseGameState.bM_IsGamePaused == bPaused)
	{
		return;
	}
	World.bIsCameraMoveableWhenPaused = bPaused;
	Viewer.M_PauseGameState.bM_IsGamePaused = bPaused;
	if (not bAnnounce)
	{
		return;
	}
	constexpr bool bQueueIfNotPlayed = false;
	constexpr bool bInterruptRegularVoiceLines = true;
	Viewer.PlayAnnouncerVoiceLine(bPaused ? EAnnouncerVoiceLineType::GamePaused : EAnnouncerVoiceLineType::GameResumed,
		bQueueIfNotPlayed, bInterruptRegularVoiceLines);
}

void FRTSPlayerPause::Follow(const FRTSMatchStart& Start, UWorld& World)
{
	auto* const Viewer = Cast<ACPPController>(World.GetFirstPlayerController());
	if (not IsValid(Viewer) || not Viewer->IsLocalController())
	{
		return;
	}
	const APlayerState* const Current = Pauser(World);
	const bool bPaused = Current != nullptr;
	const bool bOwnPause = bPaused && Current == Viewer->PlayerState;
	if (bPaused == bM_Expected)
	{
		M_ExpectedUntil = 0;
	}
	constexpr bool bAnnounce = true;
	SetLocal(*Viewer, World, bPaused, bAnnounce);
	LogChange(Start, Current, bOwnPause);
	if (bPaused)
	{
		ShowNotice(Start, World, *Viewer, bOwnPause);
		return;
	}
	bM_GuestStarted = false;
	M_Notice.Hide();
}

void FRTSPlayerPause::LogChange(const FRTSMatchStart& Start, const APlayerState* const Current, const bool bOwnPause)
{
	if (Current == M_LastPauser.Get() && (Current || not M_LastPauser.IsStale()))
	{
		return;
	}
	// The end of a pause names the player who had started it.
	const bool bOwn = Current ? bOwnPause : bM_LastWasOwn;
	M_LastPauser = Current;
	bM_LastWasOwn = bOwnPause;
	UE_LOG(LogTemp, Display, TEXT("RTS_PAUSE paused=%d own=%d by=%s"), int32(Current != nullptr), int32(bOwn),
		bOwn == Start.bHost ? TEXT("host") : TEXT("guest"));
}

void FRTSPlayerPause::ShowNotice(const FRTSMatchStart& Start, UWorld& World, ACPPController& Viewer, const bool bOwnPause)
{
	const auto* const Lobby = URTSLobbyService::Active(&World);
	const FString OtherName = Lobby && Lobby->Return ? Lobby->Return->Name : FString();
	// An open menu locks the key, so do not promise that it works.
	const FText Key = Viewer.GetIsGameLocked() ? FText::GetEmpty() : Viewer.GetPauseKeyText();
	const FText Hint = Key.IsEmpty() ? FText::GetEmpty()
		: FText::Format(NSLOCTEXT("CoopPause", "Continue", "Press {0} to continue"), Key);
	M_Notice.Show(Viewer, FRTSPauseNotice::Describe(bOwnPause, Start.bHost, OtherName), Hint);
}

void FRTSPlayerPause::OnHeld(const FRTSMatchStart& Start, UWorld& World)
{
	M_Unsent = ERTSPauseWish::None;
	M_ExpectedUntil = 0;
	M_Notice.Hide();
	if (not bM_GuestStarted)
	{
		return;
	}
	bM_GuestStarted = false;
	auto* const Viewer = Cast<ACPPController>(World.GetFirstPlayerController());
	auto* const Settings = World.GetWorldSettings();
	if (not Start.bHost || not IsValid(Viewer) || not IsValid(Settings))
	{
		return;
	}
	auto* const Holder = GetMutableDefault<APlayerState>();
	const bool bMatchHolds = Settings->GetPauserPlayerState() == Holder;
	Viewer->SetPause(false);
	if (bMatchHolds)
	{
		// Only the guest's pause ends here, not the freeze that already took over.
		Settings->SetPauserPlayerState(Holder);
	}
	if (Start.Resume)
	{
		// The freeze may have remembered the lost player, and would bring this pause back after the return.
		Start.Resume->Host.Fence.PreviousPauser.Reset();
	}
	constexpr bool bAnnounce = false;
	SetLocal(*Viewer, World, false, bAnnounce);
}

void FRTSPlayerPause::Close()
{
	M_Notice.Hide();
}
