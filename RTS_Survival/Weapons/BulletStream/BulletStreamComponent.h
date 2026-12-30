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
	CommanderOverload,
	// Ho 229's twin MK 108: fat white-hot 30 mm slugs with a red glow and embers, bursting where they land.
	AircraftCannon30,
	// Il-2's twin VYa-23: the same round, thinner, faster and in Soviet green.
	AircraftCannon23,
	// Only the MG stream's flash and mist where rounds land; silent, shared by the trace weapons that opted in.
	ImpactFlash
};

/** @brief Each visual pulse retains its launch position so retargeting leaves the old streak in flight. */
struct FBulletStreamPulse
{
	FVector Start;
	FVector End;
	double LaunchedAt;
	bool bContact;
	uint32 ShellIndex = 0;
	// Aircraft cannon only: seconds until the round lands (the gun times its damage the same way), and the muzzle in
	// the component's space, so the flash stays on the moving aircraft.
	float Flight = 0.f;
	FVector LocalMuzzle = FVector::ZeroVector;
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
	/** @brief Draw one aircraft cannon round. Silent: the aircraft gun audio player has the fire loop.
	 * @param Start Muzzle when the round left.
	 * @param End Where it lands or, on a miss, leaves its reach.
	 * @param bContact Whether it bursts at End.
	 * @param LaunchedAt World seconds at which it left the muzzle; may lie a little in the past.
	 * @param FlightSeconds Time from Start to End.
	 */
	void EmitCannonRound(const FVector& Start, const FVector& End, bool bContact, double LaunchedAt, float FlightSeconds);
	void StopLoop();

	/** @return Rounds that are drawn now; for tests. */
	int32 GetPulseCount() const { return M_Pulses.Num(); }

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// How long a landed aircraft cannon round's burst glows.
	static constexpr float CannonBurstSeconds = .24f;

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
	/** @brief Draw the MG stream's flash and rising mist at the pulse end.
	 * @param Pulse Round that landed.
	 * @param Progress 0 on contact, 1 when faded.
	 * @param Camera Axes the glows face.
	 */
	void DrawContactBloom(const FBulletStreamPulse& Pulse, float Progress, const FRotationMatrix& Camera);
	void DrawEmplacedDShK(const FBulletStreamPulse& Pulse, float Age, const FRotationMatrix& Camera);
	void DrawShell(const FBulletStreamPulse& Pulse, float Age, const FRotationMatrix& Camera);
	void DrawShellImpact(const FBulletStreamPulse& Pulse, float Progress, const FRotationMatrix& Camera);
	void DrawCannonRound(const FBulletStreamPulse& Pulse, float Age, const FRotationMatrix& Camera);
	void DrawCannonBurst(const FBulletStreamPulse& Pulse, float Progress, const FRotationMatrix& Camera);
	bool GetIsSourceVisible() const;
	bool GetIsAircraftCannon() const
	{
		return M_Style == EBulletStreamStyle::AircraftCannon30 || M_Style == EBulletStreamStyle::AircraftCannon23;
	}
	int32 GetMaxPulses() const;
	int32 GetVertexCount() const;
	float GetLifetime(const FBulletStreamPulse& Pulse) const;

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
