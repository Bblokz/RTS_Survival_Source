// Copyright (c) Bas Blokzijl. All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "BulletStreamComponent.generated.h"

struct FWeaponVFX;

enum class EBulletStreamStyle : uint8
{
	MachineGun,
	Flakvierling,
	DShK,
	EmplacedDShK,
	// Command tank hull MG 42 under the overload behaviour: HQ stream shape, blue flash and tracer, overload loop.
	CommanderOverload
};

/** @brief Each visual pulse retains its launch position so retargeting leaves the old streak in flight. */
struct FBulletStreamPulse
{
	FVector Start;
	FVector End;
	double LaunchedAt;
	bool bContact;
	uint32 ShellIndex = 0;
};

/** @brief Attach once to a turret socket. A single additive section draws every active pulse and both flashes. */
UCLASS()
class UBulletStreamComponent : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	explicit UBulletStreamComponent(const FObjectInitializer& Initializer);
	void Configure(const FWeaponVFX& Effects, float Interval, EBulletStreamStyle Style);
	void Emit(const FVector& Start, const FVector& End, bool bContact);
	void StopLoop();

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void RenderPulses(double Now, const FRotationMatrix& Camera);
	void DrawPulse(const FBulletStreamPulse& Pulse, double Now, const FRotationMatrix& Camera);
	/** @brief Build a feathered ellipse with its brightest point biased toward the moving tip.
	 * @param Center World-space center.
	 * @param Axis Long half axis.
	 * @param Side Short half axis.
	 * @param Color Linear tint and peak opacity.
	 * @param Bias Fractional offset of the brightest point.
	 */
	void Glow(const FVector& Center, const FVector& Axis, const FVector& Side, FLinearColor Color, float Bias = 0.f);
	void StartLoop();
	void PlayShellReport(const FVector& Start, double Now);
	void DrawEmplacedDShK(const FBulletStreamPulse& Pulse, float Age, const FRotationMatrix& Camera);
	void DrawShell(const FBulletStreamPulse& Pulse, float Age, const FRotationMatrix& Camera);
	void DrawShellImpact(const FBulletStreamPulse& Pulse, float Progress, const FRotationMatrix& Camera);
	bool GetIsSourceVisible() const;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAudioComponent> M_Loop;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> M_Sound;

	EBulletStreamStyle M_Style = EBulletStreamStyle::MachineGun;
	uint32 M_ShellIndex = 0;
	double M_LastReportTime = -1.;
	float M_ReportOverlap = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> M_Attenuation;

	UPROPERTY(Transient)
	TObjectPtr<USoundConcurrency> M_Concurrency;

	float M_LoopTimeout = 0.f;
	TArray<FBulletStreamPulse> M_Pulses;
	TArray<FVector> M_Positions;
	TArray<FColor> M_Colors;
	TArray<int32> M_Indices;
};
