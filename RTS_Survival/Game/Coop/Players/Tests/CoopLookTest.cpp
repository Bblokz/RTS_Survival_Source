// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopLookTest.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/PostProcessComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopLook, Log, All);

namespace CoopLookTestPrivate
{
	const TCHAR* const Argument = TEXT("RTSCoopLook=");
	// Long enough for the picture to settle after the camera jumped, and for the read-back to be of this place.
	constexpr double SettleSeconds = 4.0;
	constexpr double AfterPictureSeconds = 1.5;
	constexpr double SearchSeconds = 150.0;
	constexpr double WaitLogSeconds = 10.0;
	constexpr double GuestExitSeconds = 5.0;
	constexpr double HostExitSeconds = 60.0;
	// The whole screen must lie in the same kind of ground.
	constexpr double ScreenRadiusCm = 3500.0;
	// A lone vehicle sees a narrower strip than a whole screen.
	constexpr double TrailRadiusCm = 1500.0;
	constexpr double ScoutCm = 16000.0;

	float GetDelay()
	{
		float Seconds = 0.f;
		FParse::Value(FCommandLine::Get(), Argument, Seconds);
		return Seconds;
	}

	bool GetIsHiddenGround(const FRTSVisionBindings& Vision, const FVector2D& Middle, const bool bWasSeen)
	{
		constexpr int32 Spokes = 8;
		for (int32 Index = 0; Index <= Spokes; ++Index)
		{
			const FVector2D Place = Index == Spokes
				                        ? Middle
				                        : Middle + FVector2D(bWasSeen ? TrailRadiusCm : ScreenRadiusCm, 0.0).GetRotated(360.0 / Spokes * Index);
			if (Vision.Visible(Place) || Vision.Explored(Place) != bWasSeen)
			{
				return false;
			}
		}
		return true;
	}

	void LogMaterial(const UMaterialInterface& Material)
	{
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Material.GetAllScalarParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			float Value = 0.f;
			Material.GetScalarParameterValue(Info, Value);
			UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK value %s=%.4f"), *Info.Name.ToString(), Value);
		}
		Material.GetAllVectorParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			FLinearColor Value = FLinearColor::Black;
			Material.GetVectorParameterValue(Info, Value);
			UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK value %s=%s"), *Info.Name.ToString(), *Value.ToString());
		}
		Material.GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			UTexture* Value = nullptr;
			Material.GetTextureParameterValue(Info, Value);
			UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK value %s=%s"), *Info.Name.ToString(), *GetPathNameSafe(Value));
		}
	}
}

bool UCoopLookTest::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && CoopLookTestPrivate::GetDelay() > 0.f;
}

TStatId UCoopLookTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCoopLookTest, STATGROUP_Tickables);
}

const TCHAR* UCoopLookTest::GetStepName() const
{
	switch (M_Step)
	{
	case ECoopLookStep::OwnBase:
		return TEXT("base");
	case ECoopLookStep::MapMiddle:
		return TEXT("middle");
	case ECoopLookStep::NeverSeen:
		return TEXT("never");
	case ECoopLookStep::SeenBefore:
		return TEXT("before");
	case ECoopLookStep::FullScreen:
		return TEXT("fullscreen");
	default:
		return TEXT("none");
	}
}

bool UCoopLookTest::GetIsPlayerInCharge(const ACPPController& Controller) const
{
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	// A film can drive the player's own camera, so the view target says nothing about it.
	const UPlayerCameraController* const Camera = FRTS_Statics::GetPlayerCameraController(this);
	return Match && IsValid(Camera) && not Camera->GetIsCameraMovementDisabled() && Match->bReleased && Match->Owner.IsValid() && IsValid(Controller.GetCameraPawn())
		&& Controller.GetViewTarget() == Controller.GetCameraPawn();
}

void UCoopLookTest::LogWait(const ACPPController* const Controller)
{
	const double Now = FPlatformTime::Seconds();
	if (Now - M_LastWaitLogSeconds < CoopLookTestPrivate::WaitLogSeconds)
	{
		return;
	}
	M_LastWaitLogSeconds = Now;
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	const UPlayerCameraController* const Camera = FRTS_Statics::GetPlayerCameraController(this);
	UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK waits: released=%d camera=%d locked=%d controller=%s pawn=%s looks_at=%s"),
	       Match != nullptr && Match->bReleased, IsValid(Camera), IsValid(Camera) && Camera->GetIsCameraMovementDisabled(),
	       *GetNameSafe(Controller), IsValid(Controller) ? *GetNameSafe(Controller->GetCameraPawn()) : TEXT("none"),
	       IsValid(Controller) ? *GetNameSafe(Controller->GetViewTarget()) : TEXT("none"));
}

bool UCoopLookTest::FindHiddenGround(const bool bWasSeen, FVector& OutPlace) const
{
	const FRTSVisionBindings* const Vision = FRTSVisionBindings::Find(GetWorld());
	if (not Vision)
	{
		return false;
	}
	constexpr double StepCm = 1000.0;
	constexpr double FarthestCm = 45000.0;
	const AFowManager* const Fog = FRTS_Statics::GetFowManager(this);
	if (not IsValid(Fog))
	{
		return false;
	}
	const FBox2D Map(FVector2D(Fog->GetActorLocation()) - FVector2D(Fog->GetMapExtent() - CoopLookTestPrivate::ScreenRadiusCm),
	                 FVector2D(Fog->GetActorLocation()) + FVector2D(Fog->GetMapExtent() - CoopLookTestPrivate::ScreenRadiusCm));
	constexpr int32 Directions = 36;
	for (double Radius = StepCm; Radius < FarthestCm; Radius += StepCm)
	{
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			const FVector Place = M_Home + FVector(Radius, 0.0, 0.0).RotateAngleAxis(360.0 / Directions * Index, FVector::UpVector);
			if (Map.IsInside(FVector2D(Place)) && CoopLookTestPrivate::GetIsHiddenGround(*Vision, FVector2D(Place), bWasSeen))
			{
				OutPlace = Place;
				return true;
			}
		}
	}
	return false;
}

void UCoopLookTest::Begin(const ECoopLookStep Step, ACPPController& Controller)
{
	M_Step = Step;
	M_StepSeconds = FPlatformTime::Seconds();
	bM_HasPicture = false;
	if (Step == ECoopLookStep::Done)
	{
		UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK done"));
		return;
	}
	if (Step != ECoopLookStep::FullScreen)
	{
		Controller.FocusCameraOnLocation(M_Place);
		return;
	}
	if (not FParse::Param(FCommandLine::Get(), TEXT("RTSCoopLookFullScreen")) || GetWorld()->GetNetMode() == NM_Client)
	{
		Begin(ECoopLookStep::Done, Controller);
		return;
	}
	UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK pressing the full screen key"));
	// What F11 and Alt+Enter do.
	if (UGameViewportClient* const Viewport = GetWorld()->GetGameViewport(); IsValid(Viewport))
	{
		Viewport->Exec(GetWorld(), TEXT("TOGGLE_FULLSCREEN"), *GLog);
	}
	UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK full screen returned"));
}

void UCoopLookTest::LogFog(const AFowManager& Fog) const
{
	TInlineComponentArray<UPostProcessComponent*> Processes(&Fog);
	for (const UPostProcessComponent* const Process : Processes)
	{
		for (const FWeightedBlendable& Blend : Process->Settings.WeightedBlendables.Array)
		{
			UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK process=%s enabled=%d unbound=%d weight=%.2f material=%s share=%.2f"),
			       *Process->GetName(), Process->bEnabled, Process->bUnbound, Process->BlendWeight,
			       *GetNameSafe(Blend.Object), Blend.Weight);
			const UMaterialInterface* const Material = Cast<UMaterialInterface>(Blend.Object);
			if (IsValid(Material) && M_Step == ECoopLookStep::OwnBase)
			{
				CoopLookTestPrivate::LogMaterial(*Material);
			}
		}
	}
}

void UCoopLookTest::LogPlace(const ACPPController& Controller) const
{
	const FRTSVisionBindings* const Vision = FRTSVisionBindings::Find(GetWorld());
	const AFowManager* const Fog = Controller.GetFowManager();
	const UGameViewportClient* const Viewport = GetWorld()->GetGameViewport();
	if (not Vision || not IsValid(Fog) || not IsValid(Viewport))
	{
		UE_LOG(LogCoopLook, Warning, TEXT("RTS_COOP_LOOK step=%s has no fog: vision=%d manager=%d"), GetStepName(),
		       Vision != nullptr, IsValid(Fog));
		return;
	}
	const FVector2D Place(M_Place);
	UE_LOG(LogCoopLook, Display,
	       TEXT("RTS_COOP_LOOK step=%s place=%.0f,%.0f camera=%s visible=%d explored=%d extent=%.0f show=%d ticks=%d"),
	       GetStepName(), Place.X, Place.Y, *Controller.GetCameraPawn()->GetActorLocation().ToCompactString(),
	       Vision->Visible(Place), Vision->Explored(Place), Fog->GetMapExtent(),
	       Viewport->EngineShowFlags.PostProcessMaterial, Fog->IsActorTickEnabled());
	LogFog(*Fog);
}

bool UCoopLookTest::ChoosePlace(const ECoopLookStep Step, const ACPPController& Controller)
{
	if (Step == ECoopLookStep::MapMiddle && IsValid(Controller.GetFowManager()))
	{
		M_Place = Controller.GetFowManager()->GetActorLocation();
		return true;
	}
	const bool bNeedsGround = Step == ECoopLookStep::NeverSeen || Step == ECoopLookStep::SeenBefore;
	return not bNeedsGround || FindHiddenGround(Step == ECoopLookStep::SeenBefore, M_Place);
}

void UCoopLookTest::SendScout(const ACPPController& Controller)
{
	if (bM_HasScout || GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}
	const int32 Player = FRTSMatchSlots::Host;
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		ATankMaster* const Tank = *It;
		if (not RTSFunctionLibrary::RTSIsValid(Tank) || FRTSPlayers::GetOwningPlayerOfActor(Tank) != Player
			|| Tank->IsA<ANomadicVehicle>() || IsValid(Tank->FindComponentByClass<UHarvester>()))
		{
			continue;
		}
		const FVector Goal = M_Home + (Controller.GetFowManager()->GetActorLocation() - M_Home).GetSafeNormal2D()
			* CoopLookTestPrivate::ScoutCm;
		constexpr bool bReplacesOrders = true;
		const ECommandQueueError Answer = Tank->MoveToLocation(Goal, bReplacesOrders, FRotator::ZeroRotator);
		UE_LOG(LogCoopLook, Display, TEXT("RTS_COOP_LOOK scout %s answer=%d"), *Tank->GetName(), static_cast<int32>(Answer));
		bM_HasScout = true;
		return;
	}
}

void UCoopLookTest::TakePicture() const
{
	FString Tag;
	FParse::Value(FCommandLine::Get(), TEXT("RTSCoopLookTag="), Tag);
	const TCHAR* const Side = GetWorld()->GetNetMode() == NM_Client ? TEXT("guest") : TEXT("host");
	const FString Name = FString::Printf(TEXT("%s_%s_%s.png"), *Tag, Side, GetStepName());
	constexpr bool bShowUI = true;
	constexpr bool bAddSuffix = false;
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Paris/mission/look") / Name, bShowUI, bAddSuffix);
}

void UCoopLookTest::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace CoopLookTestPrivate;
	ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	const double Now = FPlatformTime::Seconds();
	if (M_Step == ECoopLookStep::Done)
	{
		// The guest first, so that its pictures are not cut short by the end of the match.
		if (Now - M_StepSeconds > (GetWorld()->GetNetMode() == NM_Client ? GuestExitSeconds : HostExitSeconds))
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (not IsValid(Controller) || not GetIsPlayerInCharge(*Controller))
	{
		LogWait(Controller);
		// The arrival film starts a moment after the match, so the wait begins again behind it.
		M_StepSeconds = M_Step == ECoopLookStep::WaitForPlayer ? 0.0 : M_StepSeconds;
		return;
	}
	M_StepSeconds = M_StepSeconds > 0.0 ? M_StepSeconds : Now;
	if (M_Step == ECoopLookStep::WaitForPlayer)
	{
		M_Home = M_Home.IsZero() ? Controller->GetCameraPawn()->GetActorLocation() : M_Home;
		M_Place = M_Home;
		if (Now - M_StepSeconds > GetDelay())
		{
			Begin(ECoopLookStep::OwnBase, *Controller);
		}
		return;
	}
	if (not bM_HasPicture && Now - M_StepSeconds > SettleSeconds)
	{
		bM_HasPicture = true;
		LogPlace(*Controller);
		SendScout(*Controller);
		TakePicture();
	}
	if (not bM_HasPicture || Now - M_StepSeconds < SettleSeconds + AfterPictureSeconds)
	{
		return;
	}
	const ECoopLookStep Next = static_cast<ECoopLookStep>(static_cast<uint8>(M_Step) + 1);
	if (not ChoosePlace(Next, *Controller))
	{
		// Vehicles that drive around leave seen ground behind them, so it may come later.
		if (Now - M_StepSeconds < SearchSeconds)
		{
			return;
		}
		UE_LOG(LogCoopLook, Warning, TEXT("RTS_COOP_LOOK no ground for the step after %s"), GetStepName());
		M_Step = Next;
	}
	else
	{
		Begin(Next, *Controller);
	}
}

#else

bool UCoopLookTest::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UCoopLookTest::Tick(float DeltaTime) { Super::Tick(DeltaTime); }
TStatId UCoopLookTest::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UCoopLookTest, STATGROUP_Tickables); }

#endif
