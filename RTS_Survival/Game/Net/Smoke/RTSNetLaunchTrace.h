// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "CoreMinimal.h"

/** @brief Associate actual launch calls with the projectile even when muzzle and flight start in opposite orders. */
class FRTSNetLaunchTrace
{
public:
	explicit FRTSNetLaunchTrace(const UObject* Source);
	explicit FRTSNetLaunchTrace(uint16 Shot);
	~FRTSNetLaunchTrace();
	static void Sound();
	static void Request(const class UNiagaraSystem* Asset);
	static void Effect();
	static void Created(const class UNiagaraComponent* Component);
	/**
	 * @brief Join the host muzzle and flight within the same firing call.
	 * @param Source Weapon, barrage shell or attached rocket owner. Null for launches without a muzzle.
	 * @param Shot Initial shot identity.
	 * @param bBeforeMuzzle Attached rockets call their effect after starting the flight.
	 */
	static void Host(const UObject* Source, uint16 Shot, bool bBeforeMuzzle = false);
	void Started() const;
	static void ThrowerDied(uint16 Shot);
	void Prepared() const;

private:
	FRTSNetLaunchTrace* M_Previous = nullptr;
	const UObject* M_Source = nullptr;
	uint16 M_Shot = 0;
	int32 M_Sounds = 0;
	int32 M_Effects = 0;
	TArray<FString> M_Assets;
};
#define RTS_TRACE_MUZZLE(Source) FRTSNetLaunchTrace MuzzleTrace(Source)
#define RTS_TRACE_CREATED(Component) FRTSNetLaunchTrace::Created(Component)
#define RTS_TRACE_REQUEST(Asset) FRTSNetLaunchTrace::Request(Asset)
#define RTS_TRACE_LAUNCH_EFFECT() FRTSNetLaunchTrace::Effect()
#else
#define RTS_TRACE_MUZZLE(Source)
#define RTS_TRACE_CREATED(Component) static_cast<void>(Component)
#define RTS_TRACE_REQUEST(Asset)
#define RTS_TRACE_LAUNCH_EFFECT()
#endif
