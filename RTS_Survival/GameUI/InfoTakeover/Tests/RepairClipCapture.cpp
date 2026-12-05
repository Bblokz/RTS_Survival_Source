// Copyright (C) Bas Blokzijl - All rights reserved.

// -RepairClip (best on RTS_ToCopySmall, -game -benchmark -fps=24 at 1280 x 720): films the clip of the Repair field
// manual. It starts the game, spawns a player Panther D and two player Scavenger squads beside it, looks at them through
// its own camera with the game HUD hidden (the Panther's health bar is a world-space widget, so it stays), knocks the
// Panther down to a fraction of its health, then saves one screenshot with the UI per game tick to
// Saved/InfoTakeover/Repair/Frames while it selects the squads and gives both the repair order (the same RepairActor
// call a right click on the damaged tank makes). It logs RP_CLIP lines (the frame of every event: order, first repaired
// HP, full health) and quits a few seconds after the Panther is fully repaired. Tools/InfoTakeover/Repair/README.md.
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
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRepairClip, Display, All);

namespace RepairClipPrivate
{
	const TCHAR* const DefaultTankClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherD/Ger_Vehicle_PantherD."
		"Ger_Vehicle_PantherD_C");
	const TCHAR* const DefaultSquadClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers."
		"Squad_Ger_Scavengers_C");

	constexpr float StartSettleSeconds = 3.f;
	// The squads spawn their soldiers over a few frames; record once the counts held this long.
	constexpr float SquadSettleSeconds = 2.f;
	// Auto exposure keeps adapting for a few seconds after the switch to our camera; record once it has settled.
	constexpr float CameraSettleSeconds = 5.f;
	constexpr float GiveUpSeconds = 180.f;
	// Frames of the recording (24 per second with -fps=24).
	constexpr int32 SelectFrame = 12;
	constexpr int32 OrderFrame = 24;
	constexpr int32 FramesAfterRepaired = 72;
	constexpr int32 DefaultMaxFrames = 4000;
	// The Panther is knocked down to this share of its health; the bar shows red-yellow and has a long way to fill.
	constexpr float DefaultDamagedHealthFraction = 0.3f;

	// Tank-local layout (cm): the squads stand off the tank's right rear so they walk in at an angle.
	constexpr float DefaultTankYaw = 0.f;
	const FVector2D DefaultFirstSquadOffset(-1300.f, 900.f);
	const FVector2D DefaultSecondSquadOffset(-1700.f, -300.f);
	const FVector2D DefaultLookOffset(-250.f, 150.f);
	constexpr float DefaultCameraYaw = 150.f;
	constexpr float DefaultCameraPitch = -48.f;
	constexpr float DefaultCameraDistance = 3400.f;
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
		SettlingScene,
		Recording,
		Done
	};
}

/** @brief Drives the clip from a core ticker, so nothing in the game has to know about it. */
class FRepairClipCapture
{
public:
	bool Tick()
	{
		using namespace RepairClipPrivate;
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
		case EPhase::SettlingScene:
			TickSettlingScene(*World);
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
	RepairClipPrivate::EPhase M_Phase = RepairClipPrivate::EPhase::StartingGame;
	TWeakObjectPtr<ACPPController> M_PlayerController;
	TWeakObjectPtr<ATankMaster> M_Tank;
	TArray<TWeakObjectPtr<ASquadController>> M_Squads;
	TWeakObjectPtr<ACameraActor> M_Camera;
	double M_StartSeconds = -1.0;
	int32 M_Frame = 0;
	int32 M_MaxFrames = RepairClipPrivate::DefaultMaxFrames;
	int32 M_LastSoldierTotal = INDEX_NONE;
	int32 M_FirstRepairFrame = INDEX_NONE;
	int32 M_RepairedFrame = INDEX_NONE;
	float M_DamagedHealth = 0.f;
	double M_SquadsStableSince = -1.0;
	double M_CameraLiveSince = -1.0;

	void Finish(const TCHAR* Reason)
	{
		UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP done frames=%d first_repair_frame=%d repaired_frame=%d (%s)"),
		       M_Frame, M_FirstRepairFrame, M_RepairedFrame, Reason);
		M_Phase = RepairClipPrivate::EPhase::Done;
		FPlatformMisc::RequestExit(false);
	}

	void TickStartingGame(UWorld& World)
	{
		using namespace RepairClipPrivate;
		if (M_StartSeconds < 0.0)
		{
			M_StartSeconds = World.GetRealTimeSeconds();
		}
		if (World.GetRealTimeSeconds() - M_StartSeconds < StartSettleSeconds)
		{
			return;
		}
		FParse::Value(FCommandLine::Get(), TEXT("RPMaxFrames="), M_MaxFrames);
		if (not SpawnScene(World))
		{
			Finish(TEXT("could not set up the scene"));
			return;
		}
		M_Phase = EPhase::SettlingScene;
	}

	int32 GetLivingSoldierTotal() const
	{
		int32 SoldierTotal = 0;
		for (const TWeakObjectPtr<ASquadController>& Squad : M_Squads)
		{
			if (Squad.IsValid())
			{
				SoldierTotal += FGrenadeTestHelpers::GetLivingSoldierCount(*Squad.Get());
			}
		}
		return SoldierTotal;
	}

	UHealthComponent* GetTankHealth() const
	{
		return M_Tank.IsValid() ? M_Tank->GetHealthComponent() : nullptr;
	}

	void TickSettlingScene(const UWorld& World)
	{
		using namespace RepairClipPrivate;
		if (not M_Tank.IsValid() || GetLivingSoldierTotal() == 0)
		{
			Finish(TEXT("tank or squads gone before recording"));
			return;
		}
		const int32 SoldierTotal = GetLivingSoldierTotal();
		if (SoldierTotal != M_LastSoldierTotal || M_SquadsStableSince < 0.0)
		{
			M_LastSoldierTotal = SoldierTotal;
			M_SquadsStableSince = World.GetTimeSeconds();
			return;
		}
		if (World.GetTimeSeconds() - M_SquadsStableSince < SquadSettleSeconds
			|| World.GetTimeSeconds() - M_CameraLiveSince < CameraSettleSeconds)
		{
			return;
		}
		if (not DamageTank())
		{
			Finish(TEXT("the Panther has no health component"));
			return;
		}
		UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP recording, %d soldiers in %d squads, tank health %.0f"),
		       SoldierTotal, M_Squads.Num(), M_DamagedHealth);
		M_Phase = EPhase::Recording;
	}

	bool DamageTank()
	{
		UHealthComponent* const Health = GetTankHealth();
		if (not IsValid(Health))
		{
			return false;
		}
		const float DamagedFraction = RepairClipPrivate::ParseFloat(
			TEXT("RPHealthFraction="), RepairClipPrivate::DefaultDamagedHealthFraction);
		M_DamagedHealth = Health->GetMaxHealth() * DamagedFraction;
		Health->SetCurrentHealth(M_DamagedHealth);
		// The player's health bar strategy may hide bars of unselected tanks; the clip is about this bar.
		Health->SetHealthBarForcedVisible(true);
		UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP tank damaged to %.0f of %.0f"), M_DamagedHealth,
		       Health->GetMaxHealth());
		return true;
	}

	bool SpawnScene(UWorld& World)
	{
		using namespace RepairClipPrivate;
		FVector Spot;
		if (not FGrenadeTestHelpers::FindTestSpot(World, TEXT("RepairAt="), Spot))
		{
			UE_LOG(LogRTSRepairClip, Error, TEXT("RP_CLIP no test spot on this map"));
			return false;
		}
		const float TankYaw = ParseFloat(TEXT("RPTankYaw="), DefaultTankYaw);
		const FRotator TankRotation(0.f, TankYaw, 0.f);
		FString TankClassPath = DefaultTankClassPath;
		FParse::Value(FCommandLine::Get(), TEXT("RPTank="), TankClassPath);
		ATankMaster* const Tank = Cast<ATankMaster>(FGrenadeTestHelpers::SpawnUnitForPlayer(
			World, *TankClassPath, FTransform(TankRotation, Spot), RTSPlayers::HumanPlayer));
		if (not IsValid(Tank))
		{
			UE_LOG(LogRTSRepairClip, Error, TEXT("RP_CLIP tank did not spawn: %s"), *TankClassPath);
			return false;
		}
		M_Tank = Tank;
		if (not SpawnSquad(World, Spot, TankRotation, ParseVector2D(TEXT("RPSquadOffset1="), DefaultFirstSquadOffset))
			|| not SpawnSquad(World, Spot, TankRotation,
			                  ParseVector2D(TEXT("RPSquadOffset2="), DefaultSecondSquadOffset)))
		{
			return false;
		}
		if (not SetUpCamera(World, Spot, TankRotation))
		{
			return false;
		}
		HideHudAndFog(World);
		M_LastSoldierTotal = GetLivingSoldierTotal();
		UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP scene spot=%s tank_yaw=%.0f tank=%s squads=%d soldiers=%d"),
		       *Spot.ToCompactString(), TankYaw, *Tank->GetName(), M_Squads.Num(), M_LastSoldierTotal);
		return true;
	}

	bool SpawnSquad(UWorld& World, const FVector& Spot, const FRotator& TankRotation, const FVector2D& LocalOffset)
	{
		const FVector SquadLocation = Spot + TankRotation.RotateVector(FVector(LocalOffset.X, LocalOffset.Y, 0.f));
		const FRotator SquadRotation = (Spot - SquadLocation).GetSafeNormal2D().Rotation();
		FString SquadClassPath = RepairClipPrivate::DefaultSquadClassPath;
		FParse::Value(FCommandLine::Get(), TEXT("RPSquad="), SquadClassPath);
		ASquadController* const Squad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
			World, *SquadClassPath, FTransform(SquadRotation, SquadLocation), RTSPlayers::HumanPlayer));
		if (not IsValid(Squad))
		{
			UE_LOG(LogRTSRepairClip, Error, TEXT("RP_CLIP squad did not spawn: %s"), *SquadClassPath);
			return false;
		}
		M_Squads.Add(Squad);
		return true;
	}

	bool SetUpCamera(UWorld& World, const FVector& Spot, const FRotator& TankRotation)
	{
		using namespace RepairClipPrivate;
		const FVector2D LookOffset = ParseVector2D(TEXT("RPLookOffset="), DefaultLookOffset);
		const FVector LookAt = Spot + TankRotation.RotateVector(FVector(LookOffset.X, LookOffset.Y, 0.f));
		const FRotator CameraRotation(ParseFloat(TEXT("RPCamPitch="), DefaultCameraPitch),
		                              TankRotation.Yaw + ParseFloat(TEXT("RPCamYaw="), DefaultCameraYaw), 0.f);
		const FVector CameraLocation = LookAt - CameraRotation.Vector()
			* ParseFloat(TEXT("RPCamDist="), DefaultCameraDistance);
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACameraActor* const Camera = World.SpawnActor<ACameraActor>(ACameraActor::StaticClass(), CameraLocation,
		                                                            CameraRotation, SpawnParameters);
		if (not IsValid(Camera) || not M_PlayerController.IsValid())
		{
			UE_LOG(LogRTSRepairClip, Error, TEXT("RP_CLIP camera or player controller missing"));
			return false;
		}
		Camera->GetCameraComponent()->SetFieldOfView(ParseFloat(TEXT("RPCamFov="), DefaultCameraFov));
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		M_PlayerController->SetViewTarget(Camera);
		M_Camera = Camera;
		M_CameraLiveSince = World.GetTimeSeconds();
		UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP camera=%s rot=%s"), *CameraLocation.ToCompactString(),
		       *CameraRotation.ToCompactString());
		return true;
	}

	static void HideHudAndFog(UWorld& World)
	{
		// Headless, the cursor sits at the window's top left: with the squads selected the move preview would draw
		// their soldiers there. The process ends with the clip, so the setting is never saved.
		GetMutableDefault<URTSCoverFinderDeveloperSettings>()->bM_EnableSquadMovePreview = false;
		// The HUD would cover the picture; the health bar is a world-space widget component outside it.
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
	}

	void TickRecording(UWorld& World)
	{
		RunEventsOfFrame(World);
		if (M_Phase == RepairClipPrivate::EPhase::Done)
		{
			return;
		}
		const FString FileName = FPaths::ProjectSavedDir() / FString::Printf(
			TEXT("InfoTakeover/Repair/Frames/Frame_%04d.png"), M_Frame);
		FScreenshotRequest::RequestScreenshot(FileName, true, false);
		++M_Frame;
		if (M_RepairedFrame != INDEX_NONE && M_Frame > M_RepairedFrame + RepairClipPrivate::FramesAfterRepaired)
		{
			Finish(TEXT("recorded"));
			return;
		}
		if (M_Frame > M_MaxFrames)
		{
			Finish(M_RepairedFrame == INDEX_NONE ? TEXT("max frames, tank not repaired") : TEXT("max frames"));
		}
	}

	void RunEventsOfFrame(UWorld& World)
	{
		using namespace RepairClipPrivate;
		// Keep our camera; the RTS controller must not take the view back mid-clip.
		if (M_Camera.IsValid() && M_PlayerController.IsValid()
			&& M_PlayerController->GetViewTarget() != M_Camera.Get())
		{
			M_PlayerController->SetViewTarget(M_Camera.Get());
		}
		HideHoverTooltips(World);
		if (M_Frame == SelectFrame)
		{
			SelectSquads();
		}
		if (M_Frame == OrderFrame)
		{
			OrderRepairs();
		}
		LogRepairProgress();
	}

	void SelectSquads() const
	{
		if (M_Squads.IsEmpty() || not M_Squads[0].IsValid() || not M_PlayerController.IsValid())
		{
			return;
		}
		// Both squads are on screen; the "same type" pick selects them together like a double click would.
		M_PlayerController->SelectSingleUnitFromUI(M_Squads[0].Get());
		M_PlayerController->SelectOnScreenUnitsOfSameTypeAs(M_Squads[0].Get());
		UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP frame=%d squads selected"), M_Frame);
	}

	void OrderRepairs() const
	{
		for (const TWeakObjectPtr<ASquadController>& Squad : M_Squads)
		{
			if (not Squad.IsValid())
			{
				continue;
			}
			const ECommandQueueError Error = Squad->RepairActor(M_Tank.Get(), true);
			UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP frame=%d repair order %s, error=%d"), M_Frame,
			       *Squad->GetName(), static_cast<int32>(Error));
		}
	}

	void LogRepairProgress()
	{
		const UHealthComponent* const Health = GetTankHealth();
		if (not IsValid(Health))
		{
			return;
		}
		if (M_FirstRepairFrame == INDEX_NONE && Health->GetCurrentHealth() > M_DamagedHealth + 1.f)
		{
			M_FirstRepairFrame = M_Frame;
			UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP frame=%d first repair tick, health %.0f"), M_Frame,
			       Health->GetCurrentHealth());
		}
		if (M_RepairedFrame == INDEX_NONE && M_FirstRepairFrame != INDEX_NONE && not Health->GetHasDamageToRepair())
		{
			M_RepairedFrame = M_Frame;
			UE_LOG(LogRTSRepairClip, Display, TEXT("RP_CLIP frame=%d fully repaired, health %.0f of %.0f"),
			       M_Frame, Health->GetCurrentHealth(), Health->GetMaxHealth());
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
};

static FDelayedAutoRegisterHelper GRegisterRepairClipCapture(EDelayedRegisterRunPhase::EndOfEngineInit, []()
{
	if (not FParse::Param(FCommandLine::Get(), TEXT("RepairClip")))
	{
		return;
	}
	const TSharedRef<FRepairClipCapture> Capture = MakeShared<FRepairClipCapture>();
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Capture](float)
	{
		return Capture->Tick();
	}));
});

#endif
