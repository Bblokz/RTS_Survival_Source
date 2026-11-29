// Copyright (C) Bas Blokzijl - All rights reserved.

// -CapturableBunkerClip (best on RTS_ToCopySmall, -game -benchmark -fps=24 at 1280 x 720): films the clip of the
// Capturable Bunkers field manual. It starts the game, spawns the abandoned Flak 88 bunker (BP_CaptureGerBunker_Flak88)
// and a player infantry squad beside it, looks at them through its own camera with the game HUD hidden (the capture
// progress bar is a screen-space widget, so it stays), then saves one screenshot with the UI per game tick to
// Saved/InfoTakeover/CapturableBunkers/Frames while it selects the squad and gives it the capture order (the same
// CaptureActor call a right click on the bunker makes). It logs CB_CLIP lines (the frame of every event: order, men
// entering, the manned bunker) and quits 3 s after the bunker is manned. Tools/InfoTakeover/CapturableBunkers/README.md.
// Behind RTS_WITH_MAP_TESTS.

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "Components/PostProcessComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MouseHovering/UW_HoveringActor.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSCapturableBunkerClip, Display, All);

namespace CapturableBunkerClipPrivate
{
	const TCHAR* const BunkerClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerBunkers/BP_CaptureGerBunker_Flak88."
		"BP_CaptureGerBunker_Flak88_C");
	// Spawned in place of the capture actor by its BP_OnCapturedByPlayer; the class name is enough to find it.
	const TCHAR* const MannedBunkerClassFragment = TEXT("Ger_BXP_Flak88Bunker");
	// 4 men: exactly what the bunker needs, so the whole squad enters (Squad_Ger_Mauser has only 3 and is refused).
	const TCHAR* const DefaultSquadClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp."
		"Squad_Ger_JagerTrupp_C");

	constexpr float StartSettleSeconds = 3.f;
	// The squad spawns its soldiers over a few frames; record once the count held this long.
	constexpr float SquadSettleSeconds = 2.f;
	// Auto exposure keeps adapting for a few seconds after the switch to our camera; record once it has settled.
	constexpr float CameraSettleSeconds = 5.f;
	constexpr float GiveUpSeconds = 180.f;
	// Frames of the recording (24 per second with -fps=24).
	constexpr int32 SelectFrame = 12;
	constexpr int32 OrderFrame = 24;
	constexpr int32 FramesAfterManned = 72;
	constexpr int32 DefaultMaxFrames = 1500;

	// Bunker-local layout (cm). The doors and stairs face local +X; yaw 90 turns them to world +Y, the lit side on
	// RTS_ToCopySmall, where the squad and the camera sit (the owner's screenshot angle).
	constexpr float DefaultBunkerYaw = 90.f;
	const FVector2D DefaultSquadOffset(1650.f, 700.f);
	const FVector2D DefaultLookOffset(450.f, 350.f);
	constexpr float DefaultCameraYaw = -180.f;
	constexpr float DefaultCameraPitch = -50.f;
	constexpr float DefaultCameraDistance = 4300.f;
	constexpr float DefaultCameraFov = 55.f;

	float ParseFloat(const TCHAR* Switch, const float Default)
	{
		float Value = Default;
		FParse::Value(FCommandLine::Get(), Switch, Value);
		return Value;
	}

	FVector2D ParseVector2D(const TCHAR* Switch, const FVector2D& Default)
	{
		FString Text;
		// Read past the comma; FParse::Value stops at separators by default.
		if (not FParse::Value(FCommandLine::Get(), Switch, Text, false))
		{
			return Default;
		}
		FString Left;
		FString Right;
		if (not Text.Split(TEXT(","), &Left, &Right))
		{
			return Default;
		}
		return FVector2D(FCString::Atof(*Left), FCString::Atof(*Right));
	}

	UWorld* FindGameWorld()
	{
		if (GEngine == nullptr)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* const World = Context.World();
			if (IsValid(World) && World->IsGameWorld() && World->HasBegunPlay())
			{
				return World;
			}
		}
		return nullptr;
	}

	enum class EPhase : uint8
	{
		StartingGame,
		SettlingSquad,
		Recording,
		Done
	};
}

/** @brief Drives the clip from a core ticker, so nothing in the game has to know about it. */
class FCapturableBunkerClipCapture
{
public:
	bool Tick()
	{
		using namespace CapturableBunkerClipPrivate;
		UWorld* const World = FindGameWorld();
		if (not IsValid(World))
		{
			return true;
		}
		TWeakObjectPtr<ACPPController> PlayerController;
		if (not FGrenadeTestHelpers::TryStartGame(*World, PlayerController))
		{
			return true;
		}
		M_PlayerController = PlayerController;
		if (World->GetRealTimeSeconds() > GiveUpSeconds && M_Phase != EPhase::Recording)
		{
			Finish(TEXT("gave up waiting"));
			return false;
		}
		switch (M_Phase)
		{
		case EPhase::StartingGame:
			TickStartingGame(*World);
			break;
		case EPhase::SettlingSquad:
			TickSettlingSquad(*World);
			break;
		case EPhase::Recording:
			TickRecording(*World);
			break;
		case EPhase::Done:
			return false;
		}
		return M_Phase != EPhase::Done;
	}

private:
	CapturableBunkerClipPrivate::EPhase M_Phase = CapturableBunkerClipPrivate::EPhase::StartingGame;
	TWeakObjectPtr<ACPPController> M_PlayerController;
	TWeakObjectPtr<AActor> M_Bunker;
	TWeakObjectPtr<ASquadController> M_Squad;
	TWeakObjectPtr<ACameraActor> M_Camera;
	double M_StartSeconds = -1.0;
	int32 M_Frame = 0;
	int32 M_MaxFrames = CapturableBunkerClipPrivate::DefaultMaxFrames;
	int32 M_LastSoldierCount = INDEX_NONE;
	int32 M_MannedFrame = INDEX_NONE;
	double M_SquadStableSince = -1.0;
	double M_CameraLiveSince = -1.0;

	void Finish(const TCHAR* Reason)
	{
		UE_LOG(LogRTSCapturableBunkerClip, Display, TEXT("CB_CLIP done frames=%d manned_frame=%d (%s)"), M_Frame,
		       M_MannedFrame, Reason);
		M_Phase = CapturableBunkerClipPrivate::EPhase::Done;
		FPlatformMisc::RequestExit(false);
	}

	void TickStartingGame(UWorld& World)
	{
		using namespace CapturableBunkerClipPrivate;
		if (M_StartSeconds < 0.0)
		{
			M_StartSeconds = World.GetRealTimeSeconds();
		}
		if (World.GetRealTimeSeconds() - M_StartSeconds < StartSettleSeconds)
		{
			return;
		}
		FParse::Value(FCommandLine::Get(), TEXT("CBMaxFrames="), M_MaxFrames);
		if (not SpawnScene(World))
		{
			Finish(TEXT("could not set up the scene"));
			return;
		}
		M_Phase = EPhase::SettlingSquad;
	}

	void TickSettlingSquad(const UWorld& World)
	{
		ASquadController* const Squad = M_Squad.Get();
		if (not IsValid(Squad))
		{
			Finish(TEXT("squad gone before recording"));
			return;
		}
		const int32 SoldierCount = FGrenadeTestHelpers::GetLivingSoldierCount(*Squad);
		if (SoldierCount != M_LastSoldierCount || M_SquadStableSince < 0.0)
		{
			M_LastSoldierCount = SoldierCount;
			M_SquadStableSince = World.GetTimeSeconds();
			return;
		}
		if (World.GetTimeSeconds() - M_SquadStableSince < CapturableBunkerClipPrivate::SquadSettleSeconds
			|| World.GetTimeSeconds() - M_CameraLiveSince < CapturableBunkerClipPrivate::CameraSettleSeconds)
		{
			return;
		}
		UE_LOG(LogRTSCapturableBunkerClip, Display, TEXT("CB_CLIP recording, squad has %d soldiers"), SoldierCount);
		M_Phase = CapturableBunkerClipPrivate::EPhase::Recording;
	}

	bool SpawnScene(UWorld& World)
	{
		using namespace CapturableBunkerClipPrivate;
		FVector Spot;
		if (not FGrenadeTestHelpers::FindTestSpot(World, TEXT("CapturableBunkerAt="), Spot))
		{
			UE_LOG(LogRTSCapturableBunkerClip, Error, TEXT("CB_CLIP no test spot on this map"));
			return false;
		}
		const float BunkerYaw = ParseFloat(TEXT("CBBunkerYaw="), DefaultBunkerYaw);
		const FRotator BunkerRotation(0.f, BunkerYaw, 0.f);
		UClass* const BunkerClass = LoadClass<AActor>(nullptr, BunkerClassPath);
		if (BunkerClass == nullptr)
		{
			UE_LOG(LogRTSCapturableBunkerClip, Error, TEXT("CB_CLIP bunker class missing: %s"), BunkerClassPath);
			return false;
		}
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* const Bunker = World.SpawnActor<AActor>(BunkerClass, Spot, BunkerRotation, SpawnParameters);
		if (not IsValid(Bunker))
		{
			UE_LOG(LogRTSCapturableBunkerClip, Error, TEXT("CB_CLIP bunker did not spawn"));
			return false;
		}
		M_Bunker = Bunker;

		// The squad stands on the lit side, offset in bunker-local space so it walks in at an angle.
		const FVector2D SquadOffset = ParseVector2D(TEXT("CBSquadOffset="), DefaultSquadOffset);
		const FVector SquadLocation = Spot + BunkerRotation.RotateVector(FVector(SquadOffset.X, SquadOffset.Y, 0.f));
		const FRotator SquadRotation = (Spot - SquadLocation).GetSafeNormal2D().Rotation();
		FString SquadClassPath = DefaultSquadClassPath;
		FParse::Value(FCommandLine::Get(), TEXT("CBSquad="), SquadClassPath);
		ASquadController* const Squad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
			World, *SquadClassPath, FTransform(SquadRotation, SquadLocation), RTSPlayers::HumanPlayer));
		if (not IsValid(Squad))
		{
			UE_LOG(LogRTSCapturableBunkerClip, Error, TEXT("CB_CLIP squad did not spawn: %s"), *SquadClassPath);
			return false;
		}
		M_Squad = Squad;

		const FVector2D LookOffset = ParseVector2D(TEXT("CBLookOffset="), DefaultLookOffset);
		const FVector LookAt = Spot + BunkerRotation.RotateVector(FVector(LookOffset.X, LookOffset.Y, 0.f));
		const FRotator CameraRotation(ParseFloat(TEXT("CBCamPitch="), DefaultCameraPitch),
		                              BunkerYaw + ParseFloat(TEXT("CBCamYaw="), DefaultCameraYaw), 0.f);
		const FVector CameraLocation = LookAt - CameraRotation.Vector()
			* ParseFloat(TEXT("CBCamDist="), DefaultCameraDistance);
		ACameraActor* const Camera = World.SpawnActor<ACameraActor>(ACameraActor::StaticClass(), CameraLocation,
		                                                            CameraRotation, SpawnParameters);
		if (not IsValid(Camera) || not M_PlayerController.IsValid())
		{
			UE_LOG(LogRTSCapturableBunkerClip, Error, TEXT("CB_CLIP camera or player controller missing"));
			return false;
		}
		Camera->GetCameraComponent()->SetFieldOfView(ParseFloat(TEXT("CBCamFov="), DefaultCameraFov));
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		M_PlayerController->SetViewTarget(Camera);
		M_Camera = Camera;
		M_CameraLiveSince = World.GetTimeSeconds();

		// The HUD would cover the picture; the capture bar is a screen-space widget component outside it.
		if (UMainGameUI* const MainGameUI = FRTS_Statics::GetMainGameUI(&World))
		{
			MainGameUI->SetVisibility(ESlateVisibility::Collapsed);
		}
		// Units reveal nothing for this camera's framing, so the fog post process would black the picture out.
		for (TActorIterator<AFowManager> It(&World); It; ++It)
		{
			TInlineComponentArray<UPostProcessComponent*> PostProcesses(*It);
			for (UPostProcessComponent* const PostProcess : PostProcesses)
			{
				PostProcess->bEnabled = false;
			}
		}
		M_LastSoldierCount = FGrenadeTestHelpers::GetLivingSoldierCount(*Squad);
		UE_LOG(LogRTSCapturableBunkerClip, Display,
		       TEXT("CB_CLIP scene spot=%s bunker_yaw=%.0f squad=%s soldiers=%d camera=%s rot=%s"),
		       *Spot.ToCompactString(), BunkerYaw, *Squad->GetName(), M_LastSoldierCount,
		       *CameraLocation.ToCompactString(), *CameraRotation.ToCompactString());
		return true;
	}

	void TickRecording(UWorld& World)
	{
		RunEventsOfFrame(World);
		if (M_Phase == CapturableBunkerClipPrivate::EPhase::Done)
		{
			return;
		}
		const FString FileName = FPaths::ProjectSavedDir() / FString::Printf(
			TEXT("InfoTakeover/CapturableBunkers/Frames/Frame_%04d.png"), M_Frame);
		FScreenshotRequest::RequestScreenshot(FileName, true, false);
		++M_Frame;
		if (M_MannedFrame != INDEX_NONE && M_Frame > M_MannedFrame + CapturableBunkerClipPrivate::FramesAfterManned)
		{
			Finish(TEXT("recorded"));
			return;
		}
		if (M_Frame > M_MaxFrames)
		{
			Finish(M_MannedFrame == INDEX_NONE ? TEXT("max frames, bunker not manned") : TEXT("max frames"));
		}
	}

	void RunEventsOfFrame(UWorld& World)
	{
		using namespace CapturableBunkerClipPrivate;
		// Keep our camera; the RTS controller must not take the view back mid-clip.
		if (M_Camera.IsValid() && M_PlayerController.IsValid()
			&& M_PlayerController->GetViewTarget() != M_Camera.Get())
		{
			M_PlayerController->SetViewTarget(M_Camera.Get());
		}
		HideHoverTooltips(World);
		ASquadController* const Squad = M_Squad.Get();
		if (M_Frame == SelectFrame && IsValid(Squad) && M_PlayerController.IsValid())
		{
			M_PlayerController->SelectSingleUnitFromUI(Squad);
			UE_LOG(LogRTSCapturableBunkerClip, Display, TEXT("CB_CLIP frame=%d squad selected"), M_Frame);
		}
		if (M_Frame == OrderFrame && IsValid(Squad))
		{
			const ECommandQueueError Error = Squad->CaptureActor(M_Bunker.Get(), true);
			UE_LOG(LogRTSCapturableBunkerClip, Display, TEXT("CB_CLIP frame=%d capture order, error=%d"), M_Frame,
			       static_cast<int32>(Error));
		}
		if (IsValid(Squad))
		{
			const int32 SoldierCount = FGrenadeTestHelpers::GetLivingSoldierCount(*Squad);
			if (SoldierCount != M_LastSoldierCount)
			{
				UE_LOG(LogRTSCapturableBunkerClip, Display, TEXT("CB_CLIP frame=%d soldiers %d -> %d"), M_Frame,
				       M_LastSoldierCount, SoldierCount);
				M_LastSoldierCount = SoldierCount;
			}
		}
		else if (M_LastSoldierCount != 0)
		{
			UE_LOG(LogRTSCapturableBunkerClip, Display, TEXT("CB_CLIP frame=%d squad gone (all men entered)"),
			       M_Frame);
			M_LastSoldierCount = 0;
		}
		if (M_MannedFrame == INDEX_NONE && GetIsBunkerManned(World))
		{
			M_MannedFrame = M_Frame;
			UE_LOG(LogRTSCapturableBunkerClip, Display, TEXT("CB_CLIP frame=%d bunker manned (capture actor %s)"),
			       M_Frame, M_Bunker.IsValid() ? TEXT("still there") : TEXT("gone"));
		}
	}

	// The mouse sits over the window, so the hover tooltip ("Terrain", the unit names) would show in the clip.
	static void HideHoverTooltips(UWorld& World)
	{
		TArray<UUserWidget*> HoverWidgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&World, HoverWidgets, UW_HoveringActor::StaticClass(), false);
		for (UUserWidget* const HoverWidget : HoverWidgets)
		{
			if (IsValid(HoverWidget))
			{
				HoverWidget->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	static bool GetIsBunkerManned(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->GetClass()->GetName().Contains(CapturableBunkerClipPrivate::MannedBunkerClassFragment))
			{
				return true;
			}
		}
		return false;
	}
};

static FDelayedAutoRegisterHelper GRegisterCapturableBunkerClipCapture(EDelayedRegisterRunPhase::EndOfEngineInit, []()
{
	if (not FParse::Param(FCommandLine::Get(), TEXT("CapturableBunkerClip")))
	{
		return;
	}
	const TSharedRef<FCapturableBunkerClipCapture> Capture = MakeShared<FCapturableBunkerClipCapture>();
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Capture](float)
	{
		return Capture->Tick();
	}));
});

#endif
