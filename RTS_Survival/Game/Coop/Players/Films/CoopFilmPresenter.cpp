#include "CoopFilmPresenter.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

#include "Components/TextBlock.h"
#include "CoopFilmCatalogue.h"
#include "CoopFilmScene.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopViewer
{
	constexpr int32 AboveBars = 8;
	constexpr double Second = 1000;
}

/** @brief Consume repeats before the inherited prompt can treat a held key as a new press. */
class FCoopSpaceInput final : public IInputProcessor
{
public:
	TWeakObjectPtr<UCoopFilmPresenter> Presenter;

	virtual void Tick(const float Delta, FSlateApplication& App, TSharedRef<ICursor> Cursor) override
	{
		if (auto* Local = Presenter.Get(); Local && not App.IsActive())
		{
			Local->LostFocus();
		}
	}
	virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override
	{
		return Handle(Event, true);
	}
	virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event) override
	{
		return Handle(Event, false);
	}
	virtual const TCHAR* GetDebugName() const override
	{
		return TEXT("CoopSpace");
	}
private:
	bool Handle(const FKeyEvent& Event, const bool bDown) const
	{
		auto* Local = Presenter.Get();
		if (not Local || Event.GetKey() != EKeys::SpaceBar)
		{
			return false;
		}
		Local->Space(bDown, Event.IsRepeat());
		return true;
	}
};

bool UCoopFilmPresenter::Bind(APlayerController& Controller, UCoopFilmCatalogue& Data, const uint8 Viewer)
{
	if (not Controller.IsLocalController() || not Data.Ready() || Viewer < 1 || Viewer > 2 || bM_Open)
	{
		return false;
	}
	M_Controller = &Controller;
	M_Data = &Data;
	M_Viewer = Viewer;
	return true;
}

bool UCoopFilmPresenter::Open()
{
	auto* Viewer = Cast<ACPPController>(M_Controller.Get());
	auto* Data = M_Data.Get();
	if (not Viewer || not Data || not Send || not SubjectAt)
	{
		return false;
	}
	bM_Open = true;
	M_LeaveFrom = 0;
	// Circles the film before this one left open close on their own time.
	M_RevealEnd = 0;
	M_Scene = NewObject<UCoopFilmScene>(this);
	M_Scene->Bind(*Viewer, *Data);
	M_Scene->Reveal = [Weak = TWeakObjectPtr<UCoopFilmPresenter>(this)](TArray<FVector> Circles, const int64 End)
	{
		if (auto* Local = Weak.Get())
		{
			Local->Reveal(MoveTemp(Circles), End);
		}
	};
	if (Edge)
	{
		Edge(M_Row.Instance, M_Clock.Now, true);
	}
	return true;
}

void UCoopFilmPresenter::SetTakeover(const bool bTaken) const
{
	const auto* Controller = M_Controller.Get();
	auto* World = Controller ? Controller->GetWorld() : nullptr;
	if (not World)
	{
		return;
	}
	// A scripted camera looks at units far from the player's own view, which would otherwise stand still there.
	if (auto* Units = FRTS_Statics::GetGameUnitManager(World); IsValid(Units))
	{
		Units->SetAllUnitOptimizationEnabled(not bTaken);
	}
	if (auto* Shake = World->GetSubsystem<URTSCameraShakeSubsystem>())
	{
		Shake->SetCinematicTakeOverActive(bTaken);
	}
}

bool UCoopFilmPresenter::TakeScreen()
{
	if (bM_Screen)
	{
		return true;
	}
	auto* Viewer = Cast<ACPPController>(M_Controller.Get());
	auto* CameraControl = Viewer ? Viewer->GetValidPlayerCameraController() : nullptr;
	if (not IsValid(CameraControl) || not IsValid(M_Scene))
	{
		return false;
	}
	M_Overlay = CreateWidget<UCoopFilmOverlay>(Viewer, M_Data->Overlay.Get());
	if (not IsValid(M_Overlay))
	{
		return false;
	}
	bM_Screen = true;
	// Its place is only known while the HUD is still laid out.
	M_Scene->RememberPortrait();
	bM_WasCameraLocked = CameraControl->GetIsCameraMovementDisabled();
	Viewer->SetCameraMovementDisabled(true);
	Viewer->SetIgnoreMoveInput(true);
	Viewer->SetIgnoreLookInput(true);
	M_Overlay->AddToViewport(CoopViewer::AboveBars);
	M_Overlay->TakeScreen();
	M_Ballot.Reset();
	// A vote sent just before a live window was refused; the prompt in the next part has to work again.
	bM_Sent = false;
	SetTakeover(true);
	return true;
}

void UCoopFilmPresenter::GiveScreen()
{
	if (not bM_Screen)
	{
		return;
	}
	RemovePrompt();
	if (IsValid(M_Scene))
	{
		M_Scene->Rest();
	}
	bM_Screen = false;
	if (IsValid(M_Overlay))
	{
		M_Overlay->ReleaseScreen();
		M_Overlay->RemoveFromParent();
	}
	M_Overlay = nullptr;
	if (auto* Viewer = Cast<ACPPController>(M_Controller.Get()))
	{
		Viewer->SetIgnoreMoveInput(false);
		Viewer->SetIgnoreLookInput(false);
		Viewer->SetCameraMovementDisabled(bM_WasCameraLocked);
	}
	SetTakeover(false);
}

bool UCoopFilmPresenter::Prompt()
{
	if (M_Hold)
	{
		return true;
	}
	M_Hold = CreateWidget<UW_HoldToSkip>(M_Controller.Get(), M_Data->Hold.Get());
	if (not M_Hold)
	{
		return false;
	}
	// The solo class has no delay setter. Only change this local instance.
	const FFloatProperty* const Delay = FindFProperty<FFloatProperty>(UW_HoldToSkip::StaticClass(),
		TEXT("M_HoldStartDelay"));
	if (not Delay)
	{
		RemovePrompt();
		return false;
	}
	constexpr float HoldSeconds = 1.f;
	Delay->SetPropertyValue_InContainer(M_Hold.Get(), 0.f);
	M_Hold->SetHoldDuration(HoldSeconds);
	M_Hold->OnHoldCompleted.AddDynamic(this, &UCoopFilmPresenter::Completed);
	M_Hold->AddToViewport(CoopViewer::AboveBars);
	if (auto* Label = Cast<UTextBlock>(M_Hold->GetWidgetFromName(TEXT("M_HoldPromptText"))))
	{
		Label->SetText(NSLOCTEXT("BerlinFilm", "HoldSpace", "Hold Space to skip"));
		if (IsValid(M_Overlay))
		{
			M_Overlay->MatchPrompt(Label->GetFont());
		}
	}
	if (FSlateApplication::IsInitialized())
	{
		M_Input = MakeShared<FCoopSpaceInput>();
		M_Input->Presenter = this;
		FSlateApplication::Get().RegisterInputPreProcessor(M_Input, 0);
	}
	return true;
}

void UCoopFilmPresenter::RemovePrompt()
{
	if (M_Input && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(M_Input);
	}
	M_Input.Reset();
	if (M_Hold)
	{
		M_Hold->OnHoldCompleted.RemoveDynamic(this, &UCoopFilmPresenter::Completed);
		M_Hold->StopHold();
		M_Hold->RemoveFromParent();
		M_Hold = nullptr;
	}
	M_Pressed = -1;
#if RTS_WITH_MAP_TESTS
	M_DriveDuration = 0;
#endif
	bM_Completed = false;
}

bool UCoopFilmPresenter::HasInputFocus() const
{
#if RTS_WITH_MAP_TESTS
	if (M_DriveDuration > 0)
	{
		return true;
	}
#endif
	return not FSlateApplication::IsInitialized() || FSlateApplication::Get().IsActive();
}

void UCoopFilmPresenter::LostFocus()
{
	if (not HasInputFocus())
	{
		Space(false, false);
	}
}

void UCoopFilmPresenter::Space(const bool bPressed, const bool bRepeat)
{
	if (not M_Hold || bRepeat || M_Clock.bFrozen)
	{
		return;
	}
	if (not bPressed)
	{
		// A key-up can arrive after the threshold and before the next Slate tick.
		if (not bM_Completed && FullHold() && HasInputFocus())
		{
			M_Hold->OnHoldCompleted.Broadcast();
		}
		if (HasInputFocus())
		{
			Submit();
		}
		M_Pressed = -1;
		bM_Completed = false;
		if (M_Hold)
		{
			M_Hold->StopHold();
		}
		return;
	}
	if (M_Pressed < 0 && not bM_Sent)
	{
		M_Pressed = FPlatformTime::Seconds();
		M_Hold->StartHold();
	}
}

bool UCoopFilmPresenter::FullHold() const
{
#if RTS_WITH_MAP_TESTS
	if (M_DriveDuration > 0 && M_DriveDuration < 1.0)
	{
		return false;
	}
#endif
	return M_Pressed >= 0 && FPlatformTime::Seconds() - M_Pressed >= 1.0;
}

#if RTS_WITH_MAP_TESTS
bool UCoopFilmPresenter::DriveHold(const double Duration)
{
	RTS_COOP_COST(Film);
	if (not M_Hold && not bM_Sent)
	{
		return false;
	}
	if (not M_DriveDuration)
	{
		M_DriveDuration = Duration;
		Space(true, false);
	}
	if (not bM_Sent && FPlatformTime::Seconds() - M_Pressed < Duration)
	{
		return false;
	}
	Space(false, false);
	M_DriveDuration = 0;
	return true;
}
#endif

void UCoopFilmPresenter::Completed()
{
	if (M_Pressed < 0)
	{
		return;
	}
	bM_Completed = true;
	Submit();
}

void UCoopFilmPresenter::Submit()
{
	RTS_COOP_COST(Film);
	if (not bM_Completed || not FullHold() || bM_Sent
		|| M_Clock.bFrozen || not M_Row.Active(M_Clock.Now) || (M_Row.Votes & M_Viewer))
	{
		return;
	}
	bM_Sent = true;
	FCoopFilmVote Ballot;
	Ballot.Instance = M_Row.Instance;
	Ballot.Generation = M_Clock.Generation;
	Ballot.Round = M_Clock.Round;
	Ballot.bCompleted = true;
	Send(Ballot);
}

FText UCoopFilmPresenter::BallotLine() const
{
	const bool bOwn = (M_Row.Votes & M_Viewer) != 0;
	const bool bOther = (M_Row.Votes & ~M_Viewer & FCoopFilmDirector::Both) != 0;
	if (M_Row.Skip || bOwn == bOther)
	{
		return FText::GetEmpty();
	}
	const FString Known = OtherName ? OtherName() : FString();
	const FText Name = Known.IsEmpty() ? NSLOCTEXT("BerlinFilm", "OtherPlayer", "The other player")
		: FText::FromString(Known);
	return bOther
		? FText::Format(NSLOCTEXT("BerlinFilm", "OtherVoted", "{0} wants to skip the cinematic"), Name)
		: FText::Format(NSLOCTEXT("BerlinFilm", "WaitingForOther", "Waiting for {0}"), Name);
}

void UCoopFilmPresenter::ShowBallot()
{
	const FText Line = BallotLine();
	if (not IsValid(M_Overlay) || M_Ballot == Line.ToString())
	{
		return;
	}
	M_Ballot = Line.ToString();
	M_Overlay->Present(Line);
#if RTS_WITH_MAP_TESTS
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_FILM ballot viewer=%d instance=%u votes=%d text=\"%s\""),
		M_Viewer, M_Row.Instance, M_Row.Votes, *M_Ballot);
#endif
}

void UCoopFilmPresenter::Report() const
{
#if RTS_WITH_MAP_TESTS
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_FILM shot viewer=%d instance=%u cue=%d shot=%d offset=%lld %s"),
		M_Viewer, M_Row.Instance, M_Row.Cue, M_Segment, M_Clock.Now - M_Row.Start, *M_Scene->Describe());
#endif
}

void UCoopFilmPresenter::Show()
{
	FCoopFilmMoment Moment;
	Moment.Cue = M_Row.Cue;
	Moment.Offset = M_Clock.Now - M_Row.Start;
	Moment.Rate = M_Clock.Rate;
	Moment.bFrozen = M_Clock.bFrozen;
	Moment.bSkipped = M_Row.Skip != 0;
	if (Moment.bSkipped)
	{
		// Leave from the first frame this machine saw the skip, so the view never jumps when the news came late.
		M_LeaveFrom = M_LeaveFrom ? M_LeaveFrom : FMath::Max<int64>(M_Clock.Now, 1);
		const int64 Length = FMath::Max<int64>(M_Row.Until() - M_LeaveFrom, 1);
		Moment.Leaving = FMath::Clamp(float(M_Clock.Now - M_LeaveFrom) / Length, 0.f, 1.f);
		// Hold the moment itself: running on could cross into another part while the view goes home.
		Moment.Offset = FMath::Max<int64>(M_LeaveFrom - M_Row.Start, 0);
	}
	if (M_Row.Subject)
	{
		Moment.Subject = SubjectAt(M_Row.Subject, M_Clock.Now);
	}
	M_Scene->Show(Moment);
	ExtendReveal();
	if (M_Scene->Segment() != M_Segment)
	{
		M_Segment = M_Scene->Segment();
		Report();
	}
}

bool UCoopFilmPresenter::Seek(const FCoopFilmState Row, const FCoopFilmClock Clock)
{
	RTS_COOP_COST(Film);
	if (not Row.Valid() || not M_Data.Get() || not M_Controller.Get()
		|| (Row.End != Row.Start && Row.End - Row.Start != M_Data->Cut(Row.Cue).Duration()))
	{
		return false;
	}
	if (Row.Instance <= M_Closed || Row.Instance < M_Row.Instance)
	{
		return true;
	}
	if (Row.Instance != M_Row.Instance)
	{
		Close();
	}
	if (M_Clock.Generation != Clock.Generation || M_Clock.Round != Clock.Round || Clock.bFrozen)
	{
		RemovePrompt();
		bM_Sent = false;
	}
	M_Row = Row;
	M_Clock = Clock;
	if (Row.Phase == ECoopFilmPhase::Finished || Clock.Now >= Row.Until())
	{
		Close();
		M_Closed = Row.Instance;
		return true;
	}
	if (Clock.Now < Row.Start || (Clock.bFrozen && bM_Frozen))
	{
		return true;
	}
	if (not bM_Open && not Open())
	{
		Close();
		return false;
	}
	bM_Frozen = Clock.bFrozen;
	return ShowRunning();
}

bool UCoopFilmPresenter::ShowRunning()
{
	if (not M_Row.Active(M_Clock.Now))
	{
		// A live window: the part before it is put away and everything goes back to the player.
		GiveScreen();
		Show();
		return true;
	}
	if (not TakeScreen())
	{
		Close();
		return false;
	}
	if (M_Clock.bFrozen || (M_Row.Votes & M_Viewer) || M_Row.Skip)
	{
		RemovePrompt();
	}
	else if (not Prompt())
	{
		return false;
	}
	Show();
	ShowBallot();
	Submit();
	return true;
}

void UCoopFilmPresenter::Close()
{
	if (not bM_Open)
	{
		return;
	}
	bM_Open = false;
#if RTS_WITH_MAP_TESTS
	M_DriveDuration = 0;
#endif
	bM_Sent = bM_Frozen = false;
	M_Closed = M_Row.Instance;
	M_Segment = INDEX_NONE;
	RemovePrompt();
	GiveScreen();
	if (IsValid(M_Scene))
	{
		// A live window has no screen to give back, but its line has to stop.
		M_Scene->Rest();
		M_Scene->Reveal = nullptr;
	}
	M_Scene = nullptr;
	if (Edge)
	{
		Edge(M_Row.Instance, M_Clock.Now, false);
	}
}

void UCoopFilmPresenter::BeginDestroy()
{
	RemovePrompt();
	Super::BeginDestroy();
}

void UCoopFilmPresenter::Reveal(TArray<FVector> Circles, const int64 End)
{
	M_Circles = MoveTemp(Circles);
	M_RevealEnd = End;
	ExtendReveal();
}

void UCoopFilmPresenter::ExtendReveal()
{
	const auto* Controller = M_Controller.Get();
	const auto* World = Controller ? Controller->GetWorld() : nullptr;
	const int64 Left = M_RevealEnd - (M_Clock.Now - M_Row.Start);
	if (not World || M_Circles.IsEmpty() || Left <= 0)
	{
		return;
	}
	// World seconds stretch with the game speed exactly as the film clock does.
	M_RevealUntil = World->GetTimeSeconds() + Left / CoopViewer::Second;
}

bool UCoopFilmPresenter::Revealed(const FVector& Location) const
{
	const auto* Controller = M_Controller.Get();
	const auto* World = Controller ? Controller->GetWorld() : nullptr;
	if (M_Circles.IsEmpty() || not World || World->GetTimeSeconds() >= M_RevealUntil)
	{
		return false;
	}
	return M_Circles.ContainsByPredicate([Location](const FVector& Circle)
	{
		return FVector::DistSquared2D(Circle, Location) <= FMath::Square(Circle.Z);
	});
}

void UCoopFilmPresenter::AppendReveals(TArray<FVector>& Buffer, const double Scale) const
{
	const auto* Controller = M_Controller.Get();
	const auto* World = Controller ? Controller->GetWorld() : nullptr;
	if (M_Circles.IsEmpty() || not World || World->GetTimeSeconds() >= M_RevealUntil)
	{
		return;
	}
	for (const FVector& Circle : M_Circles)
	{
		Buffer.Emplace(Circle.X, Circle.Y, Circle.Z * Scale);
	}
}
