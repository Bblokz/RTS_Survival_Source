// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeAttachCase.h"

#if RTS_WITH_MAP_TESTS

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeAttach, Log, All);

namespace RTSNetSmokeAttachCasePrivate
{
	// After both vehicles are known to the client: long enough that the client draws them from keyframes first.
	constexpr double AttachAfterSeconds = 8.0;
	constexpr double AttachedSeconds = 5.0;
	constexpr float GroundTraceHalfHeightCm = 100000.f;
	constexpr float SetDownLiftCm = 50.f;

	enum class EAttachStage : uint8
	{
		Waiting,
		Attached,
		Done
	};

	struct FAttachCaseState
	{
		TWeakObjectPtr<UWorld> World;
		double ReadySeconds = 0.0;
		double AttachedAtSeconds = 0.0;
		EAttachStage Stage = EAttachStage::Waiting;
		bool bIsReady = false;
		bool bRootSimulatedPhysics = false;
	};

	FAttachCaseState& GetAttachState(UWorld& World)
	{
		static FAttachCaseState State;
		if (State.World.Get() != &World)
		{
			State = FAttachCaseState();
			State.World = &World;
		}
		return State;
	}

	void Attach(FAttachCaseState& State, AActor& Carrier, const uint64 CarrierNetId, AActor& Carried,
	            const uint64 CarriedNetId, const double NowSeconds)
	{
		const UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Carried.GetRootComponent());
		State.bRootSimulatedPhysics = Root != nullptr && Root->IsSimulatingPhysics();
		// A simulating chassis cannot hang on anything, and a carried one must not push what it is dragged through.
		Carried.DisableComponentsSimulatePhysics();
		Carried.SetActorEnableCollision(false);
		Carried.AttachToActor(&Carrier, FAttachmentTransformRules::KeepWorldTransform);
		const bool bIsAttached = Carried.GetAttachParentActor() == &Carrier;
		State.AttachedAtSeconds = NowSeconds;
		State.Stage = bIsAttached ? EAttachStage::Attached : EAttachStage::Done;
		UE_LOG(LogRTSNetSmokeAttach, Display,
		       TEXT("RTS_NET_SMOKE DRIVE %s lt=%.3f key=N:%llu to=N:%llu unit=%s carrier=%s was_simulating=%d"),
		       bIsAttached ? TEXT("attach") : TEXT("attach_failed"), NowSeconds, CarriedNetId, CarrierNetId,
		       *Carried.GetName(), *Carrier.GetName(), State.bRootSimulatedPhysics ? 1 : 0);
	}

	void Detach(FAttachCaseState& State, UWorld& World, AActor& Carried, const uint64 CarriedNetId,
	            const double NowSeconds)
	{
		Carried.DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		// Dragged along at the height it was picked up at: set down on the ground it is over now.
		FVector SetDown = Carried.GetActorLocation();
		FHitResult GroundHit;
		const FVector TraceStart(SetDown.X, SetDown.Y, GroundTraceHalfHeightCm);
		const FVector TraceEnd(SetDown.X, SetDown.Y, -GroundTraceHalfHeightCm);
		FCollisionQueryParams TraceParams;
		TraceParams.AddIgnoredActor(&Carried);
		const bool bHasGround = World.LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility, TraceParams);
		if (bHasGround)
		{
			SetDown = GroundHit.Location + FVector(0.f, 0.f, SetDownLiftCm);
			Carried.SetActorLocation(SetDown, false, nullptr, ETeleportType::TeleportPhysics);
		}
		Carried.SetActorEnableCollision(true);
		UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Carried.GetRootComponent());
		if (Root != nullptr && State.bRootSimulatedPhysics)
		{
			Root->SetSimulatePhysics(true);
		}
		State.Stage = EAttachStage::Done;
		UE_LOG(LogRTSNetSmokeAttach, Display,
		       TEXT("RTS_NET_SMOKE DRIVE detach lt=%.3f key=N:%llu unit=%s attached_s=%.2f on_ground=%d at=(%.0f,%.0f,%.0f) "
			       "still_attached=%d"),
		       NowSeconds, CarriedNetId, *Carried.GetName(), NowSeconds - State.AttachedAtSeconds, bHasGround ? 1 : 0,
		       SetDown.X, SetDown.Y, SetDown.Z, Carried.GetAttachParentActor() != nullptr ? 1 : 0);
	}
}

void RTSNetSmoke::TickAttachCase(UWorld& World, AActor* Carrier, const uint64 CarrierNetId, AActor* Carried,
                                 const uint64 CarriedNetId, const double NowSeconds)
{
	using namespace RTSNetSmokeAttachCasePrivate;
	FAttachCaseState& State = GetAttachState(World);
	if (State.Stage == EAttachStage::Done)
	{
		return;
	}
	if (not IsValid(Carried) || (State.Stage == EAttachStage::Waiting && not IsValid(Carrier)))
	{
		return;
	}
	if (State.Stage == EAttachStage::Attached)
	{
		// Also when the carrier is gone: the engine let go of the vehicle then, and it is set down all the same.
		if (NowSeconds - State.AttachedAtSeconds >= AttachedSeconds)
		{
			Detach(State, World, *Carried, CarriedNetId, NowSeconds);
		}
		return;
	}
	if (CarrierNetId == 0 || CarriedNetId == 0)
	{
		return;
	}
	if (not State.bIsReady)
	{
		State.bIsReady = true;
		State.ReadySeconds = NowSeconds;
	}
	if (NowSeconds - State.ReadySeconds >= AttachAfterSeconds)
	{
		Attach(State, *Carrier, CarrierNetId, *Carried, CarriedNetId, NowSeconds);
	}
}

#endif // RTS_WITH_MAP_TESTS
