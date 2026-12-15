// Copyright (C) Bas Blokzijl - All rights reserved.

// -AircraftVtolEnginesValidate: the drop planes' turning radixite VTOL engines (UAircraftTestSubsystem).

#include "AircraftTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AircraftDropTypes.h"
#include "RTS_Survival/Units/Aircraft/AircraftState/AircraftState.h"
#include "RTS_Survival/Units/Aircraft/VtolEngines/AircraftVtolEnginesComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSAircraftVtolEnginesTest, Log, All);

namespace AircraftVtolEnginesTestPrivate
{
	struct FVtolPlaneDefinition
	{
		const TCHAR* Label;
		const TCHAR* ClassPath;
		// Landed set dressing (bM_StartedAsLanded): stands at the anchor instead of flying a drop.
		bool bParked = false;
	};

	const TCHAR* const AircraftRoot = TEXT("/Game/RTS_Survival/Blueprints/Aircraft/");
	constexpr uint8 HumanPlayer = 1;

	// The plane comes in from this far, at this height above the anchor, lands, waits and flies off.
	constexpr float ApproachDistance = 9000.f;
	constexpr float ApproachHeight = 2200.f;
	constexpr float RetreatDistance = 12000.f;
	constexpr float StayLandedSeconds = 7.f;
	constexpr float FlightTimeoutSeconds = 150.f;

	constexpr float RotorSampleDelay = 0.4f;
	constexpr int32 NozzleCount = 2;
	constexpr float CruiseSampleSeconds = 2.5f;
	constexpr float LandedSampleSeconds = 3.f;
	constexpr float RetreatSampleSeconds = 10.f;
	constexpr float FlatPitchTolerance = 5.f;
	constexpr float LandedPitchTolerance = 1.f;
	// The lowest engine point stays this far above the airframe's own lowest point (cm).
	constexpr float MinEngineGroundClearance = 2.f;
	// The parked Pe-8 stands on its wheels, this far below its origin (cm).
	constexpr float ParkedPe8WheelDepth = 91.f;
	constexpr float ParkedSampleSeconds = 2.f;
	constexpr float RetreatPictureSeconds = 4.f;

	TArray<FVtolPlaneDefinition> GetPlaneDefinitions()
	{
		return {
			{TEXT("Pe8Transport"), TEXT("RusAircraft/PE8Bomber/Rus_PE8_Aircraft_Transport.Rus_PE8_Aircraft_Transport_C")},
			{TEXT("Pe8DropShip"), TEXT("DropShips/BP_DropShip_Rus_PE8.BP_DropShip_Rus_PE8_C"), true},
			{TEXT("Ju390Unarmed"), TEXT("GerAircraft/JU390B/Ger_Aircraft_JU390B_AirborneUnarmed.Ger_Aircraft_JU390B_AirborneUnarmed_C")},
			{TEXT("Ju390"), TEXT("GerAircraft/JU390B/Ger_Aircraft_JU390B_Airbrone.Ger_Aircraft_JU390B_Airbrone_C")},
		};
	}

	UAircraftVtolEnginesComponent* GetEngines(const AAircraftMaster& Aircraft)
	{
		return Aircraft.FindComponentByClass<UAircraftVtolEnginesComponent>();
	}

	float ReadRotorPhase(const AAircraftMaster& Aircraft)
	{
		const UAircraftVtolEnginesComponent* Engines = GetEngines(Aircraft);
		const UStaticMeshComponent* Mesh = IsValid(Engines) ? Engines->GetEnginesComponent() : nullptr;
		if (not IsValid(Mesh) || Mesh->GetCustomPrimitiveData().Data.IsEmpty())
		{
			return -1.f;
		}
		return Mesh->GetCustomPrimitiveData().Data[0];
	}

	bool HasExhaustState(const AAircraftMaster& Aircraft, const bool bPowered)
	{
		const UAircraftVtolEnginesComponent* Engines = GetEngines(Aircraft);
		const UStaticMeshComponent* Mesh = IsValid(Engines) ? Engines->GetEnginesComponent() : nullptr;
		if (not IsValid(Mesh))
		{
			return false;
		}
		int32 Matching = 0;
		for (const USceneComponent* Child : Mesh->GetAttachChildren())
		{
			const UNiagaraComponent* Jet = Cast<UNiagaraComponent>(Child);
			if (IsValid(Jet) && IsValid(Jet->GetAsset()) && Jet->IsActive() == bPowered)
			{
				++Matching;
			}
		}
		return Matching == NozzleCount;
	}

	float GetPitch(const AAircraftMaster& Aircraft)
	{
		const UAircraftVtolEnginesComponent* Engines = GetEngines(Aircraft);
		return IsValid(Engines) ? Engines->GetCurrentTiltPitch() : -1000.f;
	}

	/** Where the engine mesh sits, in the aircraft actor's space: shows whether it rides the airframe. */
	FString DescribeEnginesPose(const AAircraftMaster& Aircraft)
	{
		const UAircraftVtolEnginesComponent* Engines = GetEngines(Aircraft);
		const UStaticMeshComponent* Mesh = IsValid(Engines) ? Engines->GetEnginesComponent() : nullptr;
		if (not IsValid(Mesh))
		{
			return TEXT("no engines mesh");
		}
		const FTransform InActor = Mesh->GetComponentTransform().GetRelativeTransform(Aircraft.GetActorTransform());
		return FString::Printf(TEXT("loc=%s rot=%s scale=%s parent=%s socket=%s bounds_min_z=%.1f"),
		                       *InActor.GetLocation().ToCompactString(), *InActor.Rotator().ToCompactString(),
		                       *InActor.GetScale3D().ToCompactString(),
		                       IsValid(Mesh->GetAttachParent()) ? *Mesh->GetAttachParent()->GetName() : TEXT("none"),
		                       *Mesh->GetAttachSocketName().ToString(), Mesh->Bounds.GetBox().Min.Z);
	}
}

void UAircraftTestSubsystem::StartAircraftVtolEngines()
{
	using namespace AircraftVtolEnginesTestPrivate;
	FString CaptureDirectory;
	if (FParse::Value(FCommandLine::Get(), TEXT("AircraftVtolCapture="), CaptureDirectory) && IsValid(GetWorld()))
	{
		M_CaptureRig.Init(*GetWorld(), CaptureDirectory);
	}
	FString OnlyLabel;
	FParse::Value(FCommandLine::Get(), TEXT("AircraftVtolOnly="), OnlyLabel);
	for (const FVtolPlaneDefinition& Definition : GetPlaneDefinitions())
	{
		if (not OnlyLabel.IsEmpty() && OnlyLabel != Definition.Label)
		{
			continue;
		}
		FAircraftVtolEnginesUnderTest Entry;
		Entry.Label = Definition.Label;
		Entry.ClassPath = FString(AircraftRoot) + Definition.ClassPath;
		Entry.bParked = Definition.bParked;
		M_VtolPlanes.Add(Entry);
	}
	EnterPhase(EAircraftTestPhase::AircraftVtolEnginesRunning);
	M_VtolPlaneIndex = -1;
	StartNextVtolPlane();
}

void UAircraftTestSubsystem::StartNextVtolPlane()
{
	using namespace AircraftVtolEnginesTestPrivate;
	++M_VtolPlaneIndex;
	if (not M_VtolPlanes.IsValidIndex(M_VtolPlaneIndex))
	{
		Finish();
		return;
	}
	FAircraftVtolEnginesUnderTest& Entry = M_VtolPlanes[M_VtolPlaneIndex];
	const FVector Direction = FVector::ForwardVector;
	const FVector SpawnLocation = Entry.bParked
		                              ? M_Anchor + FVector(0.f, 0.f, ParkedPe8WheelDepth)
		                              : M_Anchor - Direction * ApproachDistance + FVector(0.f, 0.f, ApproachHeight);
	AAircraftMaster* Aircraft = Cast<AAircraftMaster>(
		SpawnUnitForPlayer(Entry.ClassPath, FTransform(Direction.Rotation(), SpawnLocation), HumanPlayer));
	Check(IsValid(Aircraft), Entry.Label + TEXT("_spawned"), Entry.ClassPath);
	if (not IsValid(Aircraft))
	{
		StartNextVtolPlane();
		return;
	}
	Aircraft->SpawnDefaultController();
	Entry.Aircraft = Aircraft;
	Entry.StartSeconds = GetNow();
	const UAircraftVtolEnginesComponent* Engines = GetEngines(*Aircraft);
	Check(IsValid(Engines) && IsValid(Engines->GetEnginesComponent()), Entry.Label + TEXT("_has_vtol_engines"));
	UE_LOG(LogRTSAircraftVtolEnginesTest, Display, TEXT("RTS_AIRCRAFT_TEST VTOL_POSE %s spawn %s"), *Entry.Label,
	       *DescribeEnginesPose(*Aircraft));
	if (Entry.bParked)
	{
		return;
	}

	FAircraftDropRequest Request;
	Request.PayloadType = EAircraftDropPayloadType::None;
	Request.OwningPlayer = HumanPlayer;
	Request.ExecuteLocation = M_Anchor;
	Request.RetreatLocation = M_Anchor + Direction * RetreatDistance + FVector(0.f, 0.f, ApproachHeight);
	Request.HowLongStayLanded = StayLandedSeconds;
	Request.bHandPayloadToEnemyAI = false;
	Aircraft->OrderAircraftDrop(Request);
}

void UAircraftTestSubsystem::TickAircraftVtolEngines()
{
	using namespace AircraftVtolEnginesTestPrivate;
	if (not M_VtolPlanes.IsValidIndex(M_VtolPlaneIndex))
	{
		Finish();
		return;
	}
	FAircraftVtolEnginesUnderTest& Entry = M_VtolPlanes[M_VtolPlaneIndex];
	const float Waited = GetNow() - Entry.StartSeconds;
	if (not Entry.Aircraft.IsValid())
	{
		// A drop plane is removed when it reaches its retreat point.
		Check(Entry.AirborneAgainSeconds >= 0.f, Entry.Label + TEXT("_aircraft_alive_until_take_off"),
		      FString::Printf(TEXT("gone after=%.1fs"), Waited));
		FinishVtolPlane(Entry);
		return;
	}
	if (Entry.bParked)
	{
		TickVtolParked(Entry, Waited);
		return;
	}
	AAircraftMaster& Aircraft = *Entry.Aircraft;
	const EAircraftLandingState State = Aircraft.GetLandedState();
	Entry.MaxPitch = FMath::Max(Entry.MaxPitch, GetPitch(Aircraft));
	if (Entry.AirborneAgainSeconds >= 0.f)
	{
		Entry.LastPitchAfterTakeOff = GetPitch(Aircraft);
		Entry.MinPitchAfterTakeOff = FMath::Min(Entry.MinPitchAfterTakeOff, Entry.LastPitchAfterTakeOff);
		if (not Entry.bCapturedRetreat && GetNow() - Entry.AirborneAgainSeconds >= RetreatPictureSeconds)
		{
			Entry.bCapturedRetreat = true;
			UE_LOG(LogRTSAircraftVtolEnginesTest, Display, TEXT("RTS_AIRCRAFT_TEST VTOL_POSE %s retreat %s pitch=%.1f"),
			       *Entry.Label, *DescribeEnginesPose(Aircraft), Entry.LastPitchAfterTakeOff);
			CaptureVtolMoment(Entry, TEXT("4_retreat"));
		}
	}
	TickVtolCruiseSample(Entry, Waited);
	if (not Entry.bCheckedRotor && Waited >= CruiseSampleSeconds + RotorSampleDelay)
	{
		Entry.bCheckedRotor = true;
		const float Phase = ReadRotorPhase(Aircraft);
		Check(Entry.CruiseRotorPhase >= 0.f && Phase >= 0.f && not FMath::IsNearlyEqual(Phase, Entry.CruiseRotorPhase),
		      Entry.Label + TEXT("_rotor_vat_advances"), FString::Printf(TEXT("%.4f -> %.4f"), Entry.CruiseRotorPhase, Phase));
		CaptureVtolMoment(Entry, TEXT("1b_rotation"));
	}
	TickVtolLandedSample(Entry, State);
	if (State == EAircraftLandingState::VerticalLanding && not Entry.bCapturedLanding)
	{
		Entry.bCapturedLanding = true;
		CaptureVtolMoment(Entry, TEXT("2_landing"));
	}
	const bool bFlewOff = Entry.LandedSeconds >= 0.f && State == EAircraftLandingState::Airborne;
	if (bFlewOff && Entry.AirborneAgainSeconds < 0.f)
	{
		Entry.AirborneAgainSeconds = GetNow();
	}
	if (Entry.AirborneAgainSeconds >= 0.f && GetNow() - Entry.AirborneAgainSeconds >= RetreatSampleSeconds)
	{
		FinishVtolPlane(Entry);
		return;
	}
	if (Waited > FlightTimeoutSeconds)
	{
		Check(false, Entry.Label + TEXT("_flight_finished"),
		      FString::Printf(TEXT("state=%d landed_at=%.1f after=%.1fs"), static_cast<int32>(State),
		                      Entry.LandedSeconds, Waited));
		FinishVtolPlane(Entry);
	}
}

void UAircraftTestSubsystem::TickVtolCruiseSample(FAircraftVtolEnginesUnderTest& Entry, const float Waited)
{
	using namespace AircraftVtolEnginesTestPrivate;
	if (Entry.bSampledCruise || Waited < CruiseSampleSeconds)
	{
		return;
	}
	Entry.bSampledCruise = true;
	const AAircraftMaster& Aircraft = *Entry.Aircraft;
	const float Pitch = GetPitch(Aircraft);
	Check(Aircraft.GetLandedState() == EAircraftLandingState::Airborne && FMath::Abs(Pitch) <= FlatPitchTolerance,
	      Entry.Label + TEXT("_engines_flat_in_cruise"),
	      FString::Printf(TEXT("pitch=%.1f state=%d"), Pitch, static_cast<int32>(Aircraft.GetLandedState())));
	UE_LOG(LogRTSAircraftVtolEnginesTest, Display, TEXT("RTS_AIRCRAFT_TEST VTOL_POSE %s cruise %s"), *Entry.Label,
	       *DescribeEnginesPose(Aircraft));
	Entry.CruiseRotorPhase = ReadRotorPhase(Aircraft);
	Check(HasExhaustState(Aircraft, true), Entry.Label + TEXT("_both_jets_active"));
	CaptureVtolMoment(Entry, TEXT("1_cruise"));
}

void UAircraftTestSubsystem::TickVtolLandedSample(FAircraftVtolEnginesUnderTest& Entry,
                                                  const EAircraftLandingState State)
{
	using namespace AircraftVtolEnginesTestPrivate;
	if (State == EAircraftLandingState::Landed && Entry.LandedSeconds < 0.f)
	{
		Entry.LandedSeconds = GetNow();
	}
	if (Entry.bSampledLanded || Entry.LandedSeconds < 0.f || GetNow() - Entry.LandedSeconds < LandedSampleSeconds)
	{
		return;
	}
	Entry.bSampledLanded = true;
	const AAircraftMaster& Aircraft = *Entry.Aircraft;
	const UAircraftVtolEnginesComponent* Engines = GetEngines(Aircraft);
	const float LandedPitch = IsValid(Engines) ? Engines->GetLandedPitch() : 0.f;
	const float Pitch = GetPitch(Aircraft);
	Check(FMath::Abs(Pitch - LandedPitch) <= LandedPitchTolerance, Entry.Label + TEXT("_engines_down_when_landed"),
	      FString::Printf(TEXT("pitch=%.1f landed_pitch=%.1f state=%d"), Pitch, LandedPitch, static_cast<int32>(State)));
	Check(HasExhaustState(Aircraft, false), Entry.Label + TEXT("_jets_off_on_ground"));
	CheckVtolEnginesClearance(Entry);
	UE_LOG(LogRTSAircraftVtolEnginesTest, Display, TEXT("RTS_AIRCRAFT_TEST VTOL_POSE %s landed %s"), *Entry.Label,
	       *DescribeEnginesPose(Aircraft));
	CaptureVtolMoment(Entry, TEXT("3_landed"));
}

void UAircraftTestSubsystem::FinishVtolPlane(FAircraftVtolEnginesUnderTest& Entry)
{
	using namespace AircraftVtolEnginesTestPrivate;
	if (not Entry.bParked)
	{
		Check(Entry.AirborneAgainSeconds >= 0.f && Entry.MinPitchAfterTakeOff <= FlatPitchTolerance,
		      Entry.Label + TEXT("_engines_flat_after_take_off"),
		      FString::Printf(TEXT("lowest=%.1f last=%.1f max_seen=%.1f"), Entry.MinPitchAfterTakeOff,
		                      Entry.LastPitchAfterTakeOff, Entry.MaxPitch));
	}
	if (Entry.Aircraft.IsValid())
	{
		Entry.Aircraft->Destroy();
	}
	Check(Entry.bSampledLanded, Entry.Label + TEXT("_landed"));
	StartNextVtolPlane();
}

void UAircraftTestSubsystem::TickVtolParked(FAircraftVtolEnginesUnderTest& Entry, const float Waited)
{
	using namespace AircraftVtolEnginesTestPrivate;
	if (Waited < ParkedSampleSeconds)
	{
		return;
	}
	const AAircraftMaster& Aircraft = *Entry.Aircraft;
	const UAircraftVtolEnginesComponent* Engines = GetEngines(Aircraft);
	const float LandedPitch = IsValid(Engines) ? Engines->GetLandedPitch() : 0.f;
	const float Pitch = GetPitch(Aircraft);
	Entry.bSampledLanded = true;
	Check(FMath::Abs(Pitch - LandedPitch) <= LandedPitchTolerance, Entry.Label + TEXT("_engines_down_when_parked"),
	      FString::Printf(TEXT("pitch=%.1f state=%d"), Pitch, static_cast<int32>(Aircraft.GetLandedState())));
	Check(HasExhaustState(Aircraft, false), Entry.Label + TEXT("_jets_off_on_ground"));
	CheckVtolEnginesClearance(Entry);
	CaptureVtolMoment(Entry, TEXT("3_parked"));
	FinishVtolPlane(Entry);
}

void UAircraftTestSubsystem::CheckVtolEnginesClearance(const FAircraftVtolEnginesUnderTest& Entry)
{
	using namespace AircraftVtolEnginesTestPrivate;
	const AAircraftMaster& Aircraft = *Entry.Aircraft;
	const UAircraftVtolEnginesComponent* Engines = GetEngines(Aircraft);
	const UStaticMeshComponent* EnginesMesh = IsValid(Engines) ? Engines->GetEnginesComponent() : nullptr;
	if (not IsValid(EnginesMesh))
	{
		Check(false, Entry.Label + TEXT("_engines_above_airframe_bottom"), TEXT("no engines mesh"));
		return;
	}
	// The lowest point of the airframe itself (wheels or belly): lowered engines must not reach below it.
	float AirframeBottomZ = BIG_NUMBER;
	TArray<UMeshComponent*> Meshes;
	Aircraft.GetComponents<UMeshComponent>(Meshes);
	for (const UMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh != EnginesMesh && Mesh->IsVisible())
		{
			AirframeBottomZ = FMath::Min(AirframeBottomZ, static_cast<float>(Mesh->Bounds.GetBox().Min.Z));
		}
	}
	const float EnginesBottomZ = EnginesMesh->Bounds.GetBox().Min.Z;
	Check(EnginesBottomZ - AirframeBottomZ >= MinEngineGroundClearance, Entry.Label + TEXT("_engines_above_airframe_bottom"),
	      FString::Printf(TEXT("engines_bottom - airframe_bottom = %.1f cm"), EnginesBottomZ - AirframeBottomZ));
	FVector Ground = FVector::ZeroVector;
	const bool bFoundGround = GetGroundAt(FVector2D(Aircraft.GetActorLocation()), Ground);
	Check(bFoundGround && EnginesBottomZ - Ground.Z >= MinEngineGroundClearance,
	      Entry.Label + TEXT("_engines_above_ground"),
	      FString::Printf(TEXT("engines %.1f cm, airframe bottom %.1f cm above the ground"), EnginesBottomZ - Ground.Z,
	                      AirframeBottomZ - Ground.Z));
}

void UAircraftTestSubsystem::CaptureVtolMoment(const FAircraftVtolEnginesUnderTest& Entry, const FString& Moment)
{
	if (not M_CaptureRig.GetIsEnabled() || not IsValid(GetWorld()) || not Entry.Aircraft.IsValid())
	{
		return;
	}
	// The player's view (high, looking down), a low side view and a close look at the left engine.
	const bool bPe8 = Entry.Label.StartsWith(TEXT("Pe8"));
	const FVector Intake = bPe8 ? FVector(-45.f, -124.f, 17.f) : FVector(-186.f, -120.f, 66.f);
	const FVector IntakeView = Intake + FVector(255.f, -48.f, 65.f);
	const TArray<FB4HowitzerCameraView> Views = {
		{TEXT("Intake"), IntakeView, Intake, 42.f},
		{TEXT("Game"), FVector(-2600.f, -2600.f, 2600.f), FVector(-100.f, 0.f, 0.f), 50.f},
		{TEXT("Side"), FVector(-300.f, -3400.f, 250.f), FVector(-100.f, 0.f, 50.f), 45.f},
		{TEXT("Engine"), FVector(200.f, -900.f, 300.f), FVector(-160.f, -120.f, 30.f), 50.f},
	};
	M_CaptureRig.CaptureViews(*GetWorld(), Entry.Aircraft->GetActorTransform(), Views,
	                          Entry.Label + TEXT("_") + Moment);
}

#endif
