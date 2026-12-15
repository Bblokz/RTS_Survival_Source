// Copyright (c) Bas Blokzijl. All rights reserved.
#include "BulletStreamComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWave.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace BulletStream
{
	constexpr int32 Sides = 12;
	constexpr int32 MaxPulses = 8;
	constexpr int32 PlumeCount = 5;
	constexpr int32 GlowsPerPulse = 3 + PlumeCount;
	constexpr int32 VertexCount = MaxPulses * GlowsPerPulse * (Sides + 1);
	constexpr float Travel = .145f;
	constexpr float Flash = .045f;
	constexpr float Bloom = .145f;
	constexpr float Lifetime = Travel + Bloom;
	constexpr float TrailFraction = .195f;
	constexpr float CoreHalfWidth = 1.65f;
	constexpr float GlowHalfWidth = 6.f;
	constexpr float ImpactLift = 38.f;
	constexpr float PlumeLength = 72.f;
	const FLinearColor WhiteHot(.84f, 1.f, .95f);
	const FLinearColor Mist(.51f, .75f, 1.f);
	const FLinearColor Warm(1.f, .86f, .53f);
}

UBulletStreamComponent::UBulletStreamComponent(const FObjectInitializer& Initializer) : Super(Initializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	SetGenerateOverlapEvents(false);
	SetCastShadow(false);
	SetVisibility(false);
}

void UBulletStreamComponent::Configure(const FWeaponVFX& Effects, const float Interval)
{
	constexpr float TimeoutMargin = 1.45f;
	constexpr float MinimumTimeout = .065f;
	M_LoopTimeout = FMath::Max(MinimumTimeout, Interval * TimeoutMargin);
	M_Attenuation = Effects.LaunchAttenuation;
	M_Concurrency = Effects.LaunchConcurrency;
	M_Sound = LoadObject<USoundWave>(nullptr, TEXT("/Game/RTS_Survival/SpecialEffects/BulletStream/SW_BulletStream_Loop.SW_BulletStream_Loop"));
	SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RTS_Survival/SpecialEffects/BulletStream/M_BulletStream.M_BulletStream")));

	// Fixed topology lets the render thread update one section in place throughout a burst.
	using namespace BulletStream;
	for (int32 Base = 0; Base < VertexCount; Base += Sides + 1)
	{
		for (int32 Corner = 0; Corner < Sides; ++Corner)
		{
			M_Indices.Add(Base);
			M_Indices.Add(Base + 1 + Corner);
			M_Indices.Add(Base + 1 + (Corner + 1) % Sides);
		}
	}
}

void UBulletStreamComponent::StartLoop()
{
	if (M_Loop.Get() || not M_Sound)
	{
		return;
	}
	constexpr float LaunchVolume = .85f;
	M_Loop = UGameplayStatics::SpawnSoundAttached(M_Sound, this, NAME_None, FVector::ZeroVector,
		EAttachLocation::KeepRelativeOffset, true, LaunchVolume, 1.f, 0.f, M_Attenuation, M_Concurrency);
}

void UBulletStreamComponent::StopLoop()
{
	UAudioComponent* Audio = M_Loop.Get();
	M_Loop.Reset();
	if (not IsValid(Audio))
	{
		return;
	}
	constexpr float ReleaseSeconds = .042f;
	Audio->FadeOut(ReleaseSeconds, 0.f);
}

void UBulletStreamComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopLoop();
	Super::EndPlay(Reason);
}

void UBulletStreamComponent::Emit(const FVector& Start, const FVector& End, const bool bContact)
{
	if (M_Pulses.Num() >= BulletStream::MaxPulses)
	{
		M_Pulses.RemoveAt(0, 1, EAllowShrinking::No);
	}
	M_Pulses.Add(FBulletStreamPulse{Start, End, GetWorld()->GetTimeSeconds(), bContact});
	StartLoop();
	SetComponentTickEnabled(true);
}

bool UBulletStreamComponent::GetIsSourceVisible() const
{
	if (not GetAttachParent() || not GetAttachParent()->IsVisible())
	{
		return false;
	}
	for (const AActor* Parent = GetOwner(); Parent; Parent = Parent->GetAttachParentActor())
	{
		if (Parent->IsHidden())
		{
			return false;
		}
	}
	return true;
}

void UBulletStreamComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                           FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	const double Now = GetWorld()->GetTimeSeconds();
	if (not GetIsSourceVisible())
	{
		M_Pulses.Reset();
	}
	if (M_Pulses.IsEmpty() || Now - M_Pulses.Last().LaunchedAt >= M_LoopTimeout)
	{
		StopLoop();
	}
	M_Pulses.RemoveAll([Now](const FBulletStreamPulse& Pulse)
	{
		return Now - Pulse.LaunchedAt >= BulletStream::Lifetime;
	});
	if (M_Pulses.IsEmpty())
	{
		StopLoop();
		SetVisibility(false);
		SetMeshSectionVisible(0, false);
		SetComponentTickEnabled(false);
		return;
	}
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (not Camera)
	{
		SetVisibility(false);
		return;
	}
	RenderPulses(Now, FRotationMatrix(Camera->GetCameraRotation()));
	if (not IsMeshSectionVisible(0))
	{
		SetMeshSectionVisible(0, true);
	}
	SetVisibility(true);
}

void UBulletStreamComponent::RenderPulses(const double Now, const FRotationMatrix& Camera)
{
	M_Positions.Reset(BulletStream::VertexCount);
	M_Colors.Reset(BulletStream::VertexCount);
	for (const FBulletStreamPulse& Pulse : M_Pulses)
	{
		DrawPulse(Pulse, Now, Camera);
	}
	while (M_Positions.Num() < BulletStream::VertexCount)
	{
		M_Positions.Add(FVector::ZeroVector);
		M_Colors.Add(FColor::Transparent);
	}
	if (GetNumSections() == 0)
	{
		CreateMeshSection(0, M_Positions, M_Indices, {}, {}, M_Colors, {}, false);
		return;
	}
	UpdateMeshSection(0, M_Positions, {}, {}, M_Colors, {});
}

void UBulletStreamComponent::Glow(const FVector& Center, const FVector& Axis, const FVector& Side,
                                  const FLinearColor Color, const float Bias)
{
	const FTransform& Transform = GetComponentTransform();
	const FVector LocalCenter = Transform.InverseTransformPosition(Center);
	const FVector LocalAxis = Transform.InverseTransformVector(Axis);
	const FVector LocalSide = Transform.InverseTransformVector(Side);
	M_Positions.Add(LocalCenter + LocalAxis * Bias);
	FColor Vertex = Color.ToFColor(false);
	M_Colors.Add(Vertex);
	Vertex.A = 0;
	for (int32 Corner = 0; Corner < BulletStream::Sides; ++Corner)
	{
		const float Angle = UE_TWO_PI * Corner / BulletStream::Sides;
		M_Positions.Add(LocalCenter + LocalAxis * FMath::Cos(Angle) + LocalSide * FMath::Sin(Angle));
		M_Colors.Add(Vertex);
	}
}

void UBulletStreamComponent::DrawPulse(const FBulletStreamPulse& Pulse, const double Now, const FRotationMatrix& Camera)
{
	using namespace BulletStream;
	const float Age = static_cast<float>(Now - Pulse.LaunchedAt);
	const FVector Path = Pulse.End - Pulse.Start;
	const FVector Direction = Path.GetSafeNormal();
	const FVector Across = FVector::CrossProduct(Camera.GetUnitAxis(EAxis::X), Direction).GetSafeNormal();
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	if (Age < Flash)
	{
		const float Heat = 1.f - Age / Flash;
		const FVector Origin = GetComponentLocation();
		Glow(Origin, Right * 72, Up * 66, Warm.CopyWithNewOpacity(.15f * Heat));
		Glow(Origin + Direction * 29, Direction * 46, Across * 22, WhiteHot.CopyWithNewOpacity(Heat));
	}
	if (Age < Travel)
	{
		const float Head = Age / Travel;
		const float Tail = FMath::Max(0.f, Head - TrailFraction);
		const FVector Center = Pulse.Start + Path * ((Head + Tail) * .5f);
		const FVector Axis = Path * ((Head - Tail) * .5f);
		constexpr float TipBias = .73f;
		Glow(Center, Axis, Across * GlowHalfWidth, Mist.CopyWithNewOpacity(.085f), TipBias);
		Glow(Center, Axis, Across * CoreHalfWidth, WhiteHot.CopyWithNewOpacity(.78f), TipBias);
		return;
	}
	if (not Pulse.bContact)
	{
		return;
	}
	const float Progress = (Age - Travel) / Bloom;
	const float Heat = FMath::Square(1.f - Progress);
	const FVector Center = Pulse.End - Direction * 6 + FVector::UpVector * (8 + ImpactLift * Progress);
	const float Radius = 52 + 62 * Progress;
	Glow(Center, Right * Radius, Up * Radius, Mist.CopyWithNewOpacity(.16f * Heat));
	Glow(Center, Right * 43, Up * 31, WhiteHot.CopyWithNewOpacity(.72f * Heat));
	Glow(Center, Right * 68, Up * 5, WhiteHot.CopyWithNewOpacity(.36f * Heat));
	for (int32 Plume = 0; Plume < PlumeCount; ++Plume)
	{
		const float Spread = 2.f * Plume / (PlumeCount - 1) - 1.f;
		const FVector Rise = (Up + Right * Spread).GetSafeNormal() * (PlumeLength * (.55f + Progress));
		Glow(Center + Rise * .58, Rise, Right * 14, Mist.CopyWithNewOpacity(.045f * Heat), -.65f);
	}
}
