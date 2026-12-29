// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDecoyTrain.h"

#include "Algo/BinarySearch.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavAreas/NavArea_Null.h"
#include "NiagaraComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "VelbertLivingSubsystem.h"

namespace VelbertTrainStates
{
	constexpr int32 Still = 0;
	constexpr int32 Running = 1;
	constexpr int32 Derailed = 2;
}

namespace VelbertTrainConstants
{
	// The slide from the rails to the place where the wreck lies.
	constexpr double SlideSeconds = 1.3;
	constexpr float SlideHop = 45.f;
	constexpr double BlockedPatience = 6.0;
	constexpr double RestingSpeed = 1.0;
	constexpr float LookAhead = 650.f;
	constexpr float LookAheadRadius = 210.f;
	constexpr float LookAheadHeight = 120.f;
	constexpr float SmallestPitch = 0.55f;
	constexpr float FadeSeconds = 0.4f;
	constexpr float WreckSoot = 0.75f;
	constexpr float WreckGlow = 0.f;
}

double FVelbertTrainLeg::GetSpeed(const double Now) const
{
	return WantedSpeed + (StartSpeed - WantedSpeed) * FMath::Exp(-FMath::Max(Now - StartTime, 0.0) / EaseSeconds);
}

double FVelbertTrainLeg::GetDistance(const double Now) const
{
	const double Seconds = FMath::Max(Now - StartTime, 0.0);
	return StartDistance + WantedSpeed * Seconds
		+ (StartSpeed - WantedSpeed) * EaseSeconds * (1.0 - FMath::Exp(-Seconds / EaseSeconds));
}

AVelbertDecoyTrain::AVelbertDecoyTrain()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	for (int32 Index = 0; Index < CarCount; ++Index)
	{
		UStaticMeshComponent* const Car = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Car_%d"), Index));
		Car->SetupAttachment(RootComponent);
		Car->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Car->SetGenerateOverlapEvents(false);
		Car->SetCanEverAffectNavigation(false);
		Car->SetReceivesDecals(false);
		Cars.Add(Car);
	}
	RollingSound = CreateDefaultSubobject<UAudioComponent>(TEXT("RollingSound"));
	RollingSound->SetupAttachment(Cars[0]);
	RollingSound->bAutoActivate = false;
	WreckSound = CreateDefaultSubobject<UAudioComponent>(TEXT("WreckSound"));
	WreckSound->SetupAttachment(Cars[1]);
	WreckSound->bAutoActivate = false;
	StackSmoke = CreateDefaultSubobject<UNiagaraComponent>(TEXT("StackSmoke"));
	StackSmoke->SetupAttachment(Cars[0]);
	StackSmoke->SetAutoActivate(false);
	Fire = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Fire"));
	Fire->SetupAttachment(Cars[1]);
	Fire->SetAutoActivate(false);
	WreckNavBlock = CreateDefaultSubobject<UBoxComponent>(TEXT("WreckNavBlock"));
	WreckNavBlock->SetupAttachment(RootComponent);
	WreckNavBlock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WreckNavBlock->SetGenerateOverlapEvents(false);
	WreckNavBlock->SetCanEverAffectNavigation(false);
	WreckNavBlock->bDynamicObstacle = true;
	WreckNavBlock->SetAreaClassOverride(UNavArea_Null::StaticClass());
}

void AVelbertDecoyTrain::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	MeasureRing();
	if (M_State != VelbertTrainStates::Derailed)
	{
		ShowWhole();
		RestLeg(StartDistance);
		PlaceOnRails();
	}
}

void AVelbertDecoyTrain::BeginPlay()
{
	Super::BeginPlay();
	const double Now = GetNow();
	MeasureRing();
	for (int32 Index = 0; Index < Cars.Num(); ++Index)
	{
		// Lamps and hanging chains of the vehicles are not in step.
		M_CarMotions[Index].Start(*Cars[Index], FMath::FRandRange(0.f, VelbertLivingClock::LoopSeconds), Now);
		M_CarMotions[Index].SetGlow(*Cars[Index], 0.f, Now, true);
	}
	bM_HasBegun = true;
	if (UVelbertLivingSubsystem* const Living = GetWorld()->GetSubsystem<UVelbertLivingSubsystem>())
	{
		Living->RegisterTrain(this);
	}
	RestLeg(StartDistance);
	// The mission may have set a state before play began (checkpoint).
	ApplyState(VelbertTrainStates::Still, true);
}

void AVelbertDecoyTrain::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	const bool bIsKnown = State >= VelbertTrainStates::Still && State <= VelbertTrainStates::Derailed;
	if (State == M_State || not bIsKnown)
	{
		return;
	}
	const int32 OldState = M_State;
	M_State = State;
	if (bM_HasBegun)
	{
		ApplyState(OldState, bInstant);
	}
}

void AVelbertDecoyTrain::ApplyState(const int32 OldState, const bool bInstant)
{
	const double Now = GetNow();
	if (OldState == VelbertTrainStates::Derailed)
	{
		// Only a checkpoint puts it back on the rails.
		ShowWhole();
		RestLeg(StartDistance);
	}
	const float Glow = M_State == VelbertTrainStates::Running ? 1.f : 0.f;
	for (int32 Index = 0; Index < Cars.Num(); ++Index)
	{
		M_CarMotions[Index].SetGlow(*Cars[Index], Glow, Now, bInstant);
	}
	bM_IsBlocked = false;
	M_Direction = 1.0;
	StackSmoke->SetActive(M_State == VelbertTrainStates::Running);
	if (M_State == VelbertTrainStates::Derailed)
	{
		if (bInstant)
		{
			Derail(true);
			return;
		}
		const double Length = M_LengthUpTo.IsEmpty() ? 0.0 : M_LengthUpTo.Last();
		const double Here = M_Leg.GetDistance(Now);
		const double Rounds = Length > 0.0 ? FMath::CeilToDouble((Here - DerailDistance) / Length) : 0.0;
		M_WreckAtDistance = DerailDistance + Rounds * Length;
		Fire->Activate(true);
		WantSpeed(Speeds.Runaway, Speeds.EaseSeconds);
		UpdateTicking();
		return;
	}
	Fire->Deactivate();
	if (M_State == VelbertTrainStates::Running && bInstant)
	{
		WantSpeed(Speeds.Running, Speeds.EaseSeconds);
		M_Leg.StartSpeed = Speeds.Running;
	}
	else
	{
		WantSpeed(M_State == VelbertTrainStates::Running ? Speeds.Running : 0.0, Speeds.EaseSeconds);
	}
	PlaceOnRails();
	UpdateTicking();
}

void AVelbertDecoyTrain::ShowWhole()
{
	bM_IsWrecked = false;
	bM_IsBurntOut = false;
	GetWorldTimerManager().ClearTimer(M_BurnTimer);
	WreckNavBlock->SetCanEverAffectNavigation(false);
	for (int32 Index = 0; Index < Cars.Num(); ++Index)
	{
		Cars[Index]->SetStaticMesh(CarSetups.IsValidIndex(Index) ? CarSetups[Index].Mesh : nullptr);
		Cars[Index]->SetCustomPrimitiveDataFloat(VelbertLivingSlots::Soot, 0.f);
	}
	WreckSound->Stop();
}

void AVelbertDecoyTrain::Derail(const bool bInstant)
{
	const double Now = GetNow();
	bM_IsWrecked = true;
	M_DerailTime = bInstant ? Now - VelbertTrainConstants::SlideSeconds : Now;
	RestLeg(DerailDistance);
	for (int32 Index = 0; Index < Cars.Num(); ++Index)
	{
		if (CarSetups.IsValidIndex(Index) && IsValid(CarSetups[Index].WreckMesh))
		{
			Cars[Index]->SetStaticMesh(CarSetups[Index].WreckMesh);
		}
		Cars[Index]->SetCustomPrimitiveDataFloat(VelbertLivingSlots::Soot, VelbertTrainConstants::WreckSoot);
		M_CarMotions[Index].SetGlow(*Cars[Index], VelbertTrainConstants::WreckGlow, Now, true);
	}
	StackSmoke->Deactivate();
	if (bInstant)
	{
		OnBurntOut();
	}
	else
	{
		Fire->Activate();
		GetWorldTimerManager().SetTimer(M_BurnTimer, this, &AVelbertDecoyTrain::OnBurntOut, BurnDownSeconds, false);
	}
	PlaceAsWreck(bInstant ? 1.0 : 0.0);
	if (CarSetups.IsValidIndex(CarCount / 2))
	{
		WreckNavBlock->SetRelativeTransform(GetPlaceOnRails(CarSetups[CarCount / 2], DerailDistance));
	}
	WreckNavBlock->SetCanEverAffectNavigation(true);
	if (not bInstant)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DerailSound, Cars[0]->GetComponentLocation());
	}
	UpdateTicking();
}

void AVelbertDecoyTrain::OnBurntOut()
{
	bM_IsBurntOut = true;
	Fire->Deactivate();
}

void AVelbertDecoyTrain::Beat(const bool bIsWatched, const FVector& Ear)
{
	if (bIsWatched && not bM_IsWatched)
	{
		// It may have gone on or stopped while nobody looked.
		bM_IsWrecked ? PlaceAsWreck(1.0) : PlaceOnRails();
	}
	bM_IsWatched = bIsWatched;
	const bool bRunsAway = M_State == VelbertTrainStates::Derailed && not bM_IsWrecked;
	if (bRunsAway && M_Leg.GetDistance(GetNow()) >= M_WreckAtDistance)
	{
		Derail(false);
	}
	if (M_State == VelbertTrainStates::Running && bIsWatched)
	{
		BrakeForVehicles();
	}
	UpdateTicking();
	UpdateSounds(Ear);
}

void AVelbertDecoyTrain::UpdateTicking()
{
	const double Now = GetNow();
	const bool bSlides = bM_IsWrecked && Now - M_DerailTime < VelbertTrainConstants::SlideSeconds;
	const bool bRolls = not bM_IsWrecked && (M_Leg.WantedSpeed != 0.0
		|| FMath::Abs(M_Leg.GetSpeed(Now)) > VelbertTrainConstants::RestingSpeed);
	const bool bMustTick = bM_IsWatched && (bSlides || bRolls);
	if (IsActorTickEnabled() && not bMustTick)
	{
		// The last frame may be a little short of the end pose.
		bM_IsWrecked ? PlaceAsWreck(1.0) : PlaceOnRails();
	}
	SetActorTickEnabled(bMustTick);
}

void AVelbertDecoyTrain::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetNow();
	if (bM_IsWrecked)
	{
		PlaceAsWreck(FMath::Clamp((Now - M_DerailTime) / VelbertTrainConstants::SlideSeconds, 0.0, 1.0));
		return;
	}
	if (M_State == VelbertTrainStates::Derailed && M_Leg.GetDistance(Now) >= M_WreckAtDistance)
	{
		Derail(false);
		return;
	}
	PlaceOnRails();
}

void AVelbertDecoyTrain::WantSpeed(const double Speed, const double EaseSeconds)
{
	const double Now = GetNow();
	const double Distance = M_Leg.GetDistance(Now);
	const double CurrentSpeed = M_Leg.GetSpeed(Now);
	M_Leg.StartDistance = Distance;
	M_Leg.StartSpeed = CurrentSpeed;
	M_Leg.StartTime = Now;
	M_Leg.WantedSpeed = Speed;
	M_Leg.EaseSeconds = FMath::Max(EaseSeconds, 0.05);
}

void AVelbertDecoyTrain::RestLeg(const double Distance)
{
	M_Leg = FVelbertTrainLeg();
	M_Leg.StartDistance = Distance;
	M_Leg.StartTime = GetNow();
}

void AVelbertDecoyTrain::BrakeForVehicles()
{
	const double Now = GetNow();
	if (not GetIsVehicleAhead(M_Direction))
	{
		if (bM_IsBlocked)
		{
			bM_IsBlocked = false;
			WantSpeed(M_Direction * Speeds.Running, Speeds.EaseSeconds);
		}
		return;
	}
	if (not bM_IsBlocked)
	{
		bM_IsBlocked = true;
		M_BlockedSince = Now;
		WantSpeed(0.0, Speeds.BrakeSeconds);
		return;
	}
	// Somebody parked on the rails: it shuttles back the other way, as a small railway does.
	if (Now - M_BlockedSince > VelbertTrainConstants::BlockedPatience && not GetIsVehicleAhead(-M_Direction))
	{
		bM_IsBlocked = false;
		M_Direction = -M_Direction;
		WantSpeed(M_Direction * Speeds.Running, Speeds.EaseSeconds);
	}
}

bool AVelbertDecoyTrain::GetIsVehicleAhead(const double Direction) const
{
	const double EngineDistance = M_Leg.GetDistance(GetNow());
	const double TailDistance = CarSetups.IsEmpty() ? 0.0 : CarSetups.Last().DistanceBehind;
	const double Front = Direction > 0.0 ? EngineDistance : EngineDistance - TailDistance;
	const FVector Middle = GetActorTransform().TransformPosition(
		GetRingPoint(Front + Direction * VelbertTrainConstants::LookAhead * 0.5)
		+ FVector(0.0, 0.0, VelbertTrainConstants::LookAheadHeight));
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	TArray<FOverlapResult> Found;
	const FCollisionShape Shape = FCollisionShape::MakeSphere(VelbertTrainConstants::LookAhead * 0.5f
		+ VelbertTrainConstants::LookAheadRadius * 0.5f);
	GetWorld()->OverlapMultiByObjectType(Found, Middle, FQuat::Identity, Objects, Shape);
	return Found.ContainsByPredicate([](const FOverlapResult& Result)
	{
		return Cast<ATankMaster>(Result.GetActor()) != nullptr;
	});
}

void AVelbertDecoyTrain::UpdateSounds(const FVector& Ear)
{
	const double Speed = FMath::Abs(M_Leg.GetSpeed(GetNow()));
	const bool bIsNear = bM_IsWatched
		&& FVector::DistSquared(Ear, Cars[0]->GetComponentLocation()) < FMath::Square(HearDistance);
	const bool bRolls = bIsNear && not bM_IsWrecked && Speed > Speeds.Running * 0.1f;
	if (bRolls)
	{
		const float Share = static_cast<float>(Speed / FMath::Max(Speeds.Running, 1.f));
		RollingSound->SetPitchMultiplier(FMath::Clamp(Share, VelbertTrainConstants::SmallestPitch, 1.9f));
	}
	if (bRolls != RollingSound->IsPlaying())
	{
		bRolls ? RollingSound->FadeIn(VelbertTrainConstants::FadeSeconds)
			: RollingSound->FadeOut(VelbertTrainConstants::FadeSeconds, 0.f);
	}
	const bool bBurns = bIsNear && M_State == VelbertTrainStates::Derailed && not bM_IsBurntOut;
	if (bBurns != WreckSound->IsPlaying())
	{
		bBurns ? WreckSound->FadeIn(VelbertTrainConstants::FadeSeconds)
			: WreckSound->FadeOut(VelbertTrainConstants::FadeSeconds, 0.f);
	}
}

void AVelbertDecoyTrain::PlaceOnRails()
{
	const double Distance = M_Leg.GetDistance(GetNow());
	for (int32 Index = 0; Index < Cars.Num() && Index < CarSetups.Num(); ++Index)
	{
		Cars[Index]->SetRelativeTransform(GetPlaceOnRails(CarSetups[Index], Distance));
		Cars[Index]->SetCustomPrimitiveDataFloat(VelbertLivingSlots::Distance, static_cast<float>(Distance));
	}
}

void AVelbertDecoyTrain::PlaceAsWreck(const double Share)
{
	const float Slide = static_cast<float>(1.0 - FMath::Square(1.0 - Share));
	for (int32 Index = 0; Index < Cars.Num() && Index < CarSetups.Num(); ++Index)
	{
		const FTransform OnRails = GetPlaceOnRails(CarSetups[Index], DerailDistance);
		FTransform Place;
		Place.Blend(OnRails, GetWreckPlace(CarSetups[Index]), Slide);
		const double Hop = FMath::Sin(PI * Slide) * VelbertTrainConstants::SlideHop;
		Place.AddToTranslation(FVector(0.0, 0.0, Hop));
		Cars[Index]->SetRelativeTransform(Place);
	}
}

void AVelbertDecoyTrain::MeasureRing()
{
	M_LengthUpTo.Reset(RingPoints.Num() + 1);
	double Length = 0.0;
	for (int32 Index = 0; Index < RingPoints.Num(); ++Index)
	{
		M_LengthUpTo.Add(Length);
		Length += FVector::Dist(RingPoints[Index], RingPoints[(Index + 1) % RingPoints.Num()]);
	}
	M_LengthUpTo.Add(Length);
}

FVector AVelbertDecoyTrain::GetRingPoint(const double Distance) const
{
	const double Length = M_LengthUpTo.IsEmpty() ? 0.0 : M_LengthUpTo.Last();
	if (Length <= 0.0 || RingPoints.Num() < 2)
	{
		return FVector::ZeroVector;
	}
	double OnRing = FMath::Fmod(Distance, Length);
	OnRing += OnRing < 0.0 ? Length : 0.0;
	const int32 Next = FMath::Clamp(Algo::UpperBound(M_LengthUpTo, OnRing), 1, RingPoints.Num());
	const double Span = FMath::Max(M_LengthUpTo[Next] - M_LengthUpTo[Next - 1], UE_DOUBLE_KINDA_SMALL_NUMBER);
	return FMath::Lerp(RingPoints[Next - 1], RingPoints[Next % RingPoints.Num()],
	                   (OnRing - M_LengthUpTo[Next - 1]) / Span);
}

FTransform AVelbertDecoyTrain::GetPlaceOnRails(const FVelbertTrainCar& Car, const double EngineDistance) const
{
	const double Middle = EngineDistance - Car.DistanceBehind;
	const FVector Front = GetRingPoint(Middle + Car.AxleDistance * 0.5);
	const FVector Back = GetRingPoint(Middle - Car.AxleDistance * 0.5);
	return FTransform((Front - Back).Rotation(), (Front + Back) * 0.5);
}

FTransform AVelbertDecoyTrain::GetWreckPlace(const FVelbertTrainCar& Car) const
{
	return Car.WreckOffset * GetPlaceOnRails(Car, DerailDistance);
}

float AVelbertDecoyTrain::GetDistanceOnRing() const
{
	return static_cast<float>(M_Leg.GetDistance(GetNow()));
}

FTransform AVelbertDecoyTrain::GetCarTransform(const int32 Index) const
{
	return Cars.IsValidIndex(Index) ? Cars[Index]->GetComponentTransform() : GetActorTransform();
}

double AVelbertDecoyTrain::GetNow() const
{
	const UWorld* const World = GetWorld();
	return World != nullptr ? World->GetTimeSeconds() : 0.0;
}
