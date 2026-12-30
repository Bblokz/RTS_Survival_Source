// Copyright (c) Bas Blokzijl. All rights reserved.
#include "BulletStreamComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundCue.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace BulletStream
{
	constexpr int32 Sides = 12;
	constexpr int32 MaxPulses = 8;
	constexpr int32 PlumeCount = 5;
	constexpr int32 GlowsPerPulse = 3 + PlumeCount;
	// Aircraft cannon: two guns at 10 rounds/s each, up to 0.6 s in the air plus the burst.
	constexpr int32 CannonMaxPulses = 24;
	constexpr int32 CannonGlowsPerPulse = 12;
	// One emitter serves every StG 44: about 30 of them hitting at 10 rounds/s.
	constexpr int32 ImpactFlashMaxPulses = 48;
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
	const FLinearColor RedTracer(1.f, .021f, .009f);
	const FLinearColor RedHalo(1.f, .004f, .012f);
	const FLinearColor Mist(.51f, .75f, 1.f);
	const FLinearColor Warm(1.f, .86f, .53f);
	const FLinearColor Amber(1.f, .32f, .055f);
	const FLinearColor Incandescent(1.f, .79f, .42f);
	constexpr float ShellBloom = .09f;

	/** @brief The MG stream's four tints; the commander overload swaps the white-hot ones for the MG 34 overload blue. */
	struct FStreamPalette
	{
		FLinearColor Core;
		FLinearColor Halo;
		FLinearColor FlashGlow;
		FLinearColor ImpactMist;
	};
	const FStreamPalette HQPalette{WhiteHot, Mist, Warm, Mist};
	const FStreamPalette OverloadPalette{
		FLinearColor(.55f, .82f, 1.f), FLinearColor(.06f, .34f, 1.f), FLinearColor(.16f, .52f, 1.f),
		FLinearColor(.12f, .42f, 1.f)};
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

void UBulletStreamComponent::Configure(const FWeaponVFX& Effects, const float Interval, const EBulletStreamStyle Style)
{
	M_Style = Style;
	constexpr float TimeoutMargin = 1.45f;
	constexpr float MinimumTimeout = .065f;
	M_LoopTimeout = FMath::Max(MinimumTimeout, Interval * TimeoutMargin);
	M_Attenuation = Effects.LaunchAttenuation;
	M_Concurrency = Effects.LaunchConcurrency;
	if (Style == EBulletStreamStyle::EmplacedDShK)
	{
		M_Sound = LoadObject<USoundWave>(nullptr, TEXT("/Game/RTS_Survival/SpecialEffects/BulletStream/SW_DShK_Emplacement.SW_DShK_Emplacement"));
	}
	else if (Style == EBulletStreamStyle::DShK)
	{
		M_Sound = LoadObject<USoundWave>(nullptr, TEXT("/Game/RTS_Survival/SpecialEffects/BulletStream/SW_DShK_Stream_Round.SW_DShK_Stream_Round"));
	}
	else if (Style == EBulletStreamStyle::Flakvierling)
	{
		M_Sound = LoadObject<USoundCue>(nullptr, TEXT("/Game/RTS_Survival/Sounds/WeaponSounds/SmallCaliber/Flakvierling_Recorded/SingleBarrel/Cue_Flak38_Barrel_Recorded.Cue_Flak38_Barrel_Recorded"));
	}
	else if (GetIsAircraftCannon() || Style == EBulletStreamStyle::ImpactFlash)
	{
		M_Sound = nullptr;
	}
	else if (Style == EBulletStreamStyle::CommanderOverload)
	{
		// HQ MG 42 loop mixed with the overloaded-MG rounds on the same 0.048 s grid (Tools/CommanderMG42).
		M_Sound = LoadObject<USoundCue>(nullptr, TEXT("/Game/RTS_Survival/SpecialEffects/BulletStream/Cue_CommanderMG42_Overload.Cue_CommanderMG42_Overload"));
	}
	else
	{
		M_Sound = LoadObject<USoundWave>(nullptr, TEXT("/Game/RTS_Survival/SpecialEffects/BulletStream/SW_BulletStream_Loop.SW_BulletStream_Loop"));
	}
	SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RTS_Survival/SpecialEffects/BulletStream/M_BulletStream.M_BulletStream")));

	// Fixed topology lets the render thread update one section in place throughout a burst.
	using namespace BulletStream;
	const int32 VertexCount = GetVertexCount();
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

int32 UBulletStreamComponent::GetMaxPulses() const
{
	if (M_Style == EBulletStreamStyle::ImpactFlash)
	{
		return BulletStream::ImpactFlashMaxPulses;
	}
	return GetIsAircraftCannon() ? BulletStream::CannonMaxPulses : BulletStream::MaxPulses;
}

int32 UBulletStreamComponent::GetVertexCount() const
{
	const int32 GlowsPerPulse = GetIsAircraftCannon()
		                            ? BulletStream::CannonGlowsPerPulse
		                            : BulletStream::GlowsPerPulse;
	return GetMaxPulses() * GlowsPerPulse * (BulletStream::Sides + 1);
}

float UBulletStreamComponent::GetLifetime(const FBulletStreamPulse& Pulse) const
{
	if (M_Style == EBulletStreamStyle::ImpactFlash)
	{
		return BulletStream::Bloom;
	}
	return GetIsAircraftCannon()
		       ? Pulse.Flight + (Pulse.bContact ? CannonBurstSeconds : 0.f)
		       : BulletStream::Lifetime;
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
	if (M_Pulses.Num() >= GetMaxPulses())
	{
		M_Pulses.RemoveAt(0, 1, EAllowShrinking::No);
	}
	const double Now = GetWorld()->GetTimeSeconds();
	M_Pulses.Add(FBulletStreamPulse{Start, End, Now, bContact, M_ShellIndex});
	if (M_Style == EBulletStreamStyle::DShK)
	{
		// One transient per actual round, including timing flux and interrupted bursts.
		constexpr float Pitch[] = {.98f, 1.02f, .96f, 1.f, .99f, 1.03f, .97f};
		constexpr float Volume = .86f;
		UGameplayStatics::PlaySoundAtLocation(this, M_Sound, Start, FRotator::ZeroRotator, Volume,
			Pitch[M_ShellIndex++ % UE_ARRAY_COUNT(Pitch)], 0.f, M_Attenuation, M_Concurrency, GetOwner());
	}
	else if (M_Style == EBulletStreamStyle::Flakvierling || M_Style == EBulletStreamStyle::EmplacedDShK)
	{
		PlayShellReport(Start, Now);
		++M_ShellIndex;
	}
	else
	{
		StartLoop();
	}
	SetComponentTickEnabled(true);
}

void UBulletStreamComponent::PlayShellReport(const FVector& Start, const double Now)
{
	// Estimate the energy left in the recorded tails. A pause restores the full opening transient.
	constexpr float TailSeconds = .15f;
	constexpr float TailWeight = .36f;
	constexpr float PeakVolume = .72f;
	constexpr float BarrelPitch[] = {.93f, .97f, .92f, .95f};
	const float Gap = static_cast<float>(Now - M_LastReportTime);
	M_ReportOverlap = (M_ReportOverlap + 1.f) * FMath::Exp(-Gap / TailSeconds);
	M_LastReportTime = Now;
	const float Volume = PeakVolume / FMath::Sqrt(1.f + TailWeight * M_ReportOverlap);
	constexpr float DShKPitch[] = {1.f, .979f, 1.015f, .963f, 1.022f, .992f, .975f};
	const float Pitch = M_Style == EBulletStreamStyle::EmplacedDShK
		                    ? DShKPitch[M_ShellIndex % UE_ARRAY_COUNT(DShKPitch)]
		                    : BarrelPitch[M_ShellIndex % UE_ARRAY_COUNT(BarrelPitch)];
	UGameplayStatics::PlaySoundAtLocation(this, M_Sound, Start, FRotator::ZeroRotator, Volume,
		Pitch, 0.f, M_Attenuation, M_Concurrency, GetOwner());
}

bool UBulletStreamComponent::GetIsSourceVisible() const
{
	if (M_Style == EBulletStreamStyle::ImpactFlash)
	{
		// Shared and not attached to a gun; the weapon checks its own visibility before it emits.
		return true;
	}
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
	M_Pulses.RemoveAll([this, Now](const FBulletStreamPulse& Pulse)
	{
		return Now - Pulse.LaunchedAt >= GetLifetime(Pulse);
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
	const int32 VertexCount = GetVertexCount();
	M_Positions.Reset(VertexCount);
	M_Colors.Reset(VertexCount);
	for (const FBulletStreamPulse& Pulse : M_Pulses)
	{
		DrawPulse(Pulse, Now, Camera);
	}
	while (M_Positions.Num() < VertexCount)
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

void UBulletStreamComponent::DrawShell(const FBulletStreamPulse& Pulse, const float Age, const FRotationMatrix& Camera)
{
	using namespace BulletStream;
	// Keep short-range shots visible for a frame and finish distant shots within the pulse pool lifetime.
	constexpr float VisualSpeed = 24000.f;
	constexpr float MinimumFlight = .04f;
	constexpr float MaximumFlight = .18f;
	constexpr float FlashSeconds = .033f;
	const FVector Path = Pulse.End - Pulse.Start;
	const float Distance = Path.Size();
	const float Flight = FMath::Clamp(Distance / VisualSpeed, MinimumFlight, MaximumFlight);
	if (Age >= Flight)
	{
		if (Pulse.bContact && Age < Flight + ShellBloom)
		{
			DrawShellImpact(Pulse, (Age - Flight) / ShellBloom, Camera);
		}
		return;
	}

	const FVector Direction = Path.GetSafeNormal();
	const FVector Across = FVector::CrossProduct(Camera.GetUnitAxis(EAxis::X), Direction).GetSafeNormal();
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	if (Age < FlashSeconds)
	{
		const float Heat = FMath::Square(1.f - Age / FlashSeconds);
		constexpr float FlashRadius = 41.f;
		constexpr float JetLength = 28.f;
		constexpr float JetWidth = 12.f;
		Glow(Pulse.Start, Right * FlashRadius, Up * FlashRadius, Amber.CopyWithNewOpacity(.28f * Heat));
		Glow(Pulse.Start + Direction * JetLength, Direction * JetLength, Across * JetWidth,
			Incandescent.CopyWithNewOpacity(.82f * Heat), -.35f);
	}

	// Alternate full tracers with dimmer, shorter streaks. Keep apparent length independent of target range.
	constexpr uint32 TracerSpacing = 3;
	const bool bTracer = Pulse.ShellIndex % TracerSpacing == 0;
	const float Travelled = Distance * Age / Flight;
	constexpr float TracerLength = 175.f;
	constexpr float ShellLength = 74.f;
	constexpr float CoreWidth = 3.8f;
	constexpr float HaloWidth = 9.f;
	const float HalfLength = .5f * FMath::Min(Travelled, bTracer ? TracerLength : ShellLength);
	const FVector Head = Pulse.Start + Direction * Travelled;
	const FVector Axis = Direction * HalfLength;
	const float Intensity = bTracer ? 1.f : .42f;
	Glow(Head - Axis, Axis, Across * HaloWidth, Amber.CopyWithNewOpacity(.24f * Intensity), .45f);
	Glow(Head - Axis, Axis, Across * CoreWidth, Incandescent.CopyWithNewOpacity(.84f * Intensity), .8f);
	Glow(Head, Right * CoreWidth, Up * CoreWidth, Warm.CopyWithNewOpacity(Intensity));
}

void UBulletStreamComponent::DrawShellImpact(const FBulletStreamPulse& Pulse, const float Progress,
                                             const FRotationMatrix& Camera)
{
	using namespace BulletStream;
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	const float Heat = FMath::Square(1.f - Progress);
	constexpr float ImpactRadius = 29.f;
	Glow(Pulse.End, Right * ImpactRadius, Up * ImpactRadius, Incandescent.CopyWithNewOpacity(.62f * Heat));
	// Cosmetic variation uses a private seed so rendering never changes combat rolls.
	FRandomStream Sparks(static_cast<int32>(Pulse.ShellIndex));
	constexpr int32 SparkCount = 4;
	constexpr float SparkWidth = 1.8f;
	for (int32 Index = 0; Index < SparkCount; ++Index)
	{
		const FVector Flight = (Up + Right * Sparks.FRandRange(-1.6f, 1.6f)).GetSafeNormal();
		const FVector Offset = Flight * Sparks.FRandRange(24.f, 68.f);
		Glow(Pulse.End + Offset * Progress, Offset * .14f, Right * SparkWidth, Amber.CopyWithNewOpacity(Heat));
	}
}

void UBulletStreamComponent::DrawEmplacedDShK(const FBulletStreamPulse& Pulse, const float Age,
                                               const FRotationMatrix& Camera)
{
	using namespace BulletStream;
	// Keep the bunker ports readable from above. The two side jets fade before the copper core.
	constexpr float JetLength = 47.f;
	constexpr float JetWidth = 12.f;
	constexpr float FlashRadius = 84.f;
	constexpr float JetSpread = .56f;
	const FVector Path = Pulse.End - Pulse.Start;
	const FVector Direction = Path.GetSafeNormal();
	const FVector Across = FVector::CrossProduct(Camera.GetUnitAxis(EAxis::X), Direction).GetSafeNormal();
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	if (Age < Flash)
	{
		const float Heat = 1.f - Age / Flash;
		Glow(Pulse.Start, Right * FlashRadius, Up * FlashRadius, Amber.CopyWithNewOpacity(.24f * Heat));
		for (const float Side : {-1.f, 1.f})
		{
			const FVector Jet = (Direction + Across * Side * JetSpread) * JetLength;
			Glow(Pulse.Start + Jet, Jet, Across * JetWidth, Amber.CopyWithNewOpacity(Heat * Heat), -.35f);
		}
		Glow(Pulse.Start + Direction * JetLength, Direction * JetLength, Across * JetWidth,
		     Incandescent.CopyWithNewOpacity(Heat));
	}

	// Leave impacts to the trace weapon's surface-specific effects.
	constexpr float MaxTrailLength = 380.f;
	constexpr float CoreWidth = 3.2f;
	constexpr float HaloWidth = 11.f;
	constexpr float TipRadius = 5.f;
	const float Progress = Age / Travel;
	const float HalfLength = .5f * FMath::Min(MaxTrailLength, static_cast<float>(Path.Size()) * FMath::Min(Progress, TrailFraction));
	const FVector Head = Pulse.Start + Path * Progress;
	const FVector Axis = Direction * HalfLength;
	Glow(Head - Axis, Axis, Across * HaloWidth, RedHalo.CopyWithNewOpacity(.31f), .52f);
	Glow(Head - Axis, Axis, Across * CoreWidth, RedTracer.CopyWithNewOpacity(.96f), .81f);
	Glow(Head, Right * TipRadius, Up * TipRadius, Incandescent);
}

void UBulletStreamComponent::DrawPulse(const FBulletStreamPulse& Pulse, const double Now, const FRotationMatrix& Camera)
{
	using namespace BulletStream;
	const float Age = static_cast<float>(Now - Pulse.LaunchedAt);
	if (GetIsAircraftCannon())
	{
		DrawCannonRound(Pulse, Age, Camera);
		return;
	}
	if (M_Style == EBulletStreamStyle::ImpactFlash)
	{
		DrawContactBloom(Pulse, Age / Bloom, Camera);
		return;
	}
	if (M_Style == EBulletStreamStyle::EmplacedDShK)
	{
		if (Age < Travel)
		{
			DrawEmplacedDShK(Pulse, Age, Camera);
		}
		return;
	}
	if (M_Style == EBulletStreamStyle::Flakvierling)
	{
		DrawShell(Pulse, Age, Camera);
		return;
	}
	const FVector Path = Pulse.End - Pulse.Start;
	const FVector Direction = Path.GetSafeNormal();
	const FVector Across = FVector::CrossProduct(Camera.GetUnitAxis(EAxis::X), Direction).GetSafeNormal();
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	const bool bOverload = M_Style == EBulletStreamStyle::CommanderOverload;
	const FStreamPalette& Palette = bOverload ? OverloadPalette : HQPalette;
	// Blue reads darker than white-hot on the additive material; lift the halos so the overload tint carries.
	const float HaloGain = bOverload ? 2.2f : 1.f;
	if (Age < Flash)
	{
		const float Heat = 1.f - Age / Flash;
		const FVector Origin = GetComponentLocation();
		Glow(Origin, Right * 72, Up * 66, Palette.FlashGlow.CopyWithNewOpacity(.15f * HaloGain * Heat));
		Glow(Origin + Direction * 29, Direction * 46, Across * 22, Palette.Core.CopyWithNewOpacity(Heat));
	}
	if (Age < Travel)
	{
		const float Head = Age / Travel;
		const float Tail = FMath::Max(0.f, Head - TrailFraction);
		const FVector Center = Pulse.Start + Path * ((Head + Tail) * .5f);
		const FVector Axis = Path * ((Head - Tail) * .5f);
		constexpr float TipBias = .73f;
		if (M_Style == EBulletStreamStyle::DShK)
		{
			constexpr float HeavyCoreWidth = 2.85f;
			constexpr float HeavyHaloWidth = 9.f;
			Glow(Center, Axis, Across * HeavyHaloWidth, RedHalo.CopyWithNewOpacity(.24f), TipBias);
			Glow(Center, Axis, Across * HeavyCoreWidth, RedTracer.CopyWithNewOpacity(.94f), TipBias);
			return;
		}
		Glow(Center, Axis, Across * GlowHalfWidth, Palette.Halo.CopyWithNewOpacity(.085f * HaloGain), TipBias);
		Glow(Center, Axis, Across * CoreHalfWidth, Palette.Core.CopyWithNewOpacity(.78f), TipBias);
		return;
	}
	if (not Pulse.bContact)
	{
		return;
	}
	DrawContactBloom(Pulse, (Age - Travel) / Bloom, Camera);
}

void UBulletStreamComponent::DrawContactBloom(const FBulletStreamPulse& Pulse, const float Progress,
                                              const FRotationMatrix& Camera)
{
	using namespace BulletStream;
	const FVector Direction = (Pulse.End - Pulse.Start).GetSafeNormal();
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	const bool bOverload = M_Style == EBulletStreamStyle::CommanderOverload;
	const FStreamPalette& Palette = bOverload ? OverloadPalette : HQPalette;
	const float HaloGain = bOverload ? 2.2f : 1.f;
	const float Heat = FMath::Square(1.f - Progress);
	const FVector Center = Pulse.End - Direction * 6 + FVector::UpVector * (8 + ImpactLift * Progress);
	const float Radius = 52 + 62 * Progress;
	Glow(Center, Right * Radius, Up * Radius, Palette.ImpactMist.CopyWithNewOpacity(.16f * HaloGain * Heat));
	Glow(Center, Right * 43, Up * 31, Palette.Core.CopyWithNewOpacity(.72f * Heat));
	Glow(Center, Right * 68, Up * 5, Palette.Core.CopyWithNewOpacity(.36f * Heat));
	for (int32 Plume = 0; Plume < PlumeCount; ++Plume)
	{
		const float Spread = 2.f * Plume / (PlumeCount - 1) - 1.f;
		const FVector Rise = (Up + Right * Spread).GetSafeNormal() * (PlumeLength * (.55f + Progress));
		Glow(Center + Rise * .58, Rise, Right * 14, Palette.ImpactMist.CopyWithNewOpacity(.045f * HaloGain * Heat),
		     -.65f);
	}
}
