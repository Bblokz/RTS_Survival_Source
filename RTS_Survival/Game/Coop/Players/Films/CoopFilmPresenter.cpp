#include "CoopFilmPresenter.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/TextBlock.h"
#include "CoopFilmCatalogue.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Sound/SoundBase.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"

namespace CoopViewer
{
	constexpr int32 AboveBars = 8;
	constexpr int32 Letterbox = 7;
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
	auto* Controller = M_Controller.Get();
	auto* Data = M_Data.Get();
	if (not Controller || not Data || not Send || not SubjectAt)
	{
		return false;
	}
	auto* Viewer = Cast<ACPPController>(Controller);
	auto* CameraControl = Viewer ? Viewer->GetValidPlayerCameraController() : nullptr;
	if (not IsValid(CameraControl))
	{
		return false;
	}
	bM_WasCameraLocked = CameraControl->GetIsCameraMovementDisabled();
	CameraControl->SetCameraMovementDisabled(true);
	bM_Open = true;
	M_Return = Controller->GetViewTarget();
	Controller->SetIgnoreMoveInput(true);
	Controller->SetIgnoreLookInput(true);
	auto* World = Controller->GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_Camera = World->SpawnActor<ACameraActor>(Params);
	M_Overlay = CreateWidget<UCoopFilmOverlay>(Controller, Data->Overlay.Get());
	if (not M_Camera.Get() || not M_Overlay)
	{
		return false;
	}
	M_Overlay->AddToViewport(CoopViewer::Letterbox);
	M_Overlay->TakeScreen();
	Controller->SetViewTarget(M_Camera.Get());
	if (M_Row.Subject)
	{
		FMovieSceneSequencePlaybackSettings Settings;
		Settings.bDisableCameraCuts = true;
		ALevelSequenceActor* Actor = nullptr;
		M_Sequence = ULevelSequencePlayer::CreateLevelSequencePlayer(World, Data->Camera.Sequence.Get(), Settings, Actor);
		M_SequenceActor = Actor;
		if (not M_Sequence || not Actor)
		{
			return false;
		}
		M_Sequence->SetTimeRange(0.f, float((M_Row.End - M_Row.Start) / CoopViewer::Second));
	}
	if (Edge)
	{
		Edge(M_Row.Instance, M_Clock.Now, true);
	}
	return true;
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

int64 UCoopFilmPresenter::AudioOffset(const int64 Local) const
{
	// Consecutive captions sharing a recording form one seekable line, even across a camera cut.
	const auto& Shots = M_Data->Cut(M_Row.Cue).Shots;
	int64 Offset = Local;
	for (int32 Index = M_Segment; Index > 0 && Shots.IsValidIndex(Index); --Index)
	{
		const auto& Previous = Shots[Index - 1];
		if (Previous.Audio != Shots[Index].Audio || Previous.LineMs != Previous.DurationMs)
		{
			break;
		}
		Offset += Previous.DurationMs;
	}
	return Offset;
}

void UCoopFilmPresenter::Enter(const FCoopFilmShot& Shot, const int64 Local)
{
	M_Count = INDEX_NONE;
	const int64 Offset = AudioOffset(Local);
	auto* const Audio = M_Audio.Get();
	const bool bContinue = Offset > Local && IsValid(Audio) && Audio->GetSound() == Shot.Audio.Get();
	if (IsValid(Audio) && not bContinue)
	{
		Audio->Stop();
		M_Audio = nullptr;
	}
	const int64 Expiry = FMath::Min(M_Row.Until(), M_Clock.Now - Local + Shot.DurationMs);
	Reveal(FVector::ZeroVector, 0, 0);
	if (Shot.RevealRadius > 0)
	{
		Reveal(Shot.RevealCentre, Shot.RevealRadius, Expiry);
	}
	if (M_Row.Subject)
	{
		const auto& Settings = M_Data->Camera;
		Reveal(M_Data->Runway.LiftOff, Settings.RevealRadius, Expiry);
		Reveal(Settings.BackdropLocation, Settings.RevealRadius, Expiry);
	}
	if (not bContinue && Shot.Audio.Get() && Local < Shot.LineMs && not M_Clock.bFrozen)
	{
		M_Audio = UGameplayStatics::SpawnSound2D(M_Controller.Get(), Shot.Audio.Get(), 1.f, float(FMath::Max(M_Clock.Rate, 0.01)),
			float(Offset / CoopViewer::Second));
	}
}

void UCoopFilmPresenter::Pose(const FCoopFilmShot& Shot, const int64 Local)
{
	const float Alpha = float(Local) / Shot.DurationMs;
	FTransform Transform;
	Transform.Blend(Shot.From, Shot.To, FMath::SmoothStep(0.f, 1.f, Alpha));
	if (M_Row.Subject)
	{
		Transform = M_Data->RunwayPose(Alpha, SubjectAt(M_Row.Subject, M_Clock.Now));
		const FMovieSceneSequencePlaybackParams Position(float(Local / CoopViewer::Second), EUpdatePositionMethod::Jump);
		M_Sequence->SetPlaybackPosition(Position);
	}
	M_Camera->SetActorTransform(Transform);
	M_Camera->GetCameraComponent()->SetFieldOfView(M_Row.Subject ? M_Data->Camera.FieldOfView : Shot.Fov);
	const int32 Votes = int32(M_Row.Votes & 1) + int32(M_Row.Votes >> 1);
	const bool bLine = Local < Shot.LineMs;
	if (M_Count != Votes || bLine != bM_Line)
	{
		bM_Line = bLine;
		M_Count = Votes;
		M_Overlay->Present(Votes, bLine ? Shot.Subtitle : FText::GetEmpty());
	}
	if (auto* Audio = M_Audio.Get(); IsValid(Audio) && not bLine)
	{
		Audio->Stop();
		M_Audio = nullptr;
	}
}

bool UCoopFilmPresenter::Seek(const FCoopFilmState Row, const FCoopFilmClock Clock)
{
	RTS_COOP_COST(Film);
	if (not Row.Valid() || not M_Data.Get() || not M_Controller.Get()
		|| Row.End - Row.Start != M_Data->Cut(Row.Cue).Duration())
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
	if ((not bM_Open && not Open()) || not M_Camera.Get())
	{
		Close();
		return false;
	}
	if (Clock.bFrozen || (Row.Votes & M_Viewer) || Row.Skip)
	{
		RemovePrompt();
	}
	else if (not Prompt())
	{
		return false;
	}
	RefreshInput();
	return true;
}

void UCoopFilmPresenter::RefreshInput()
{
	int64 Local = 0;
	const auto& Cut = M_Data->Cut(M_Row.Cue);
	const int32 Segment = Cut.Segment(M_Clock.Now - M_Row.Start, Local);
	if (not Cut.Shots.IsValidIndex(Segment))
	{
		return;
	}
	const auto& Shot = Cut.Shots[Segment];
	if (Segment != M_Segment || (bM_Frozen && not M_Clock.bFrozen && not M_Audio))
	{
		M_Segment = Segment;
		Enter(Shot, Local);
	}
	bM_Frozen = M_Clock.bFrozen;
	if (auto* Audio = M_Audio.Get(); IsValid(Audio))
	{
		Audio->SetPaused(bM_Frozen);
		if (not bM_Frozen)
		{
			Audio->SetPitchMultiplier(float(M_Clock.Rate));
		}
	}
	Pose(Shot, Local);
	Submit();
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
	if (auto* Audio = M_Audio.Get(); IsValid(Audio))
	{
		Audio->Stop();
		M_Audio = nullptr;
	}
	if (M_Sequence)
	{
		M_Sequence->Stop();
		M_Sequence = nullptr;
	}
	if (auto* Actor = M_SequenceActor.Get())
	{
		Actor->Destroy();
		M_SequenceActor.Reset();
	}
	if (M_Overlay)
	{
		M_Overlay->ReleaseScreen();
		M_Overlay->RemoveFromParent();
		M_Overlay = nullptr;
	}
	if (auto* Controller = M_Controller.Get())
	{
		Controller->SetViewTarget(M_Return.Get() ? M_Return.Get() : Controller->GetPawnOrSpectator());
		Controller->SetIgnoreMoveInput(false);
		Controller->SetIgnoreLookInput(false);
		if (auto* Viewer = Cast<ACPPController>(Controller))
		{
			Viewer->SetCameraMovementDisabled(bM_WasCameraLocked);
		}
	}
	if (auto* Camera = M_Camera.Get())
	{
		Camera->Destroy();
		M_Camera.Reset();
	}
	Reveal(FVector::ZeroVector, 0, 0);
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


void UCoopFilmPresenter::Reveal(const FVector& Centre, const float Radius, const int64 Expiry)
{
	M_Expiry = Expiry;
	if (Radius <= 0)
	{
		M_Circles.Reset();
		return;
	}
	M_Circles.Emplace(Centre.X, Centre.Y, Radius);
}

bool UCoopFilmPresenter::Revealed(const FVector& Location) const
{
	if (not bM_Open || M_Clock.Now >= M_Expiry || not M_Row.Active(M_Clock.Now))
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
	if (not bM_Open || M_Clock.Now >= M_Expiry || not M_Row.Active(M_Clock.Now))
	{
		return;
	}
	for (const FVector& Circle : M_Circles)
	{
		Buffer.Emplace(Circle.X, Circle.Y, Circle.Z * Scale);
	}
}
