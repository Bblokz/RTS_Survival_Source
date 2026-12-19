#pragma once

#include "CoreMinimal.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
struct FRTSMatchStart;
struct FRTSOrderIntent;
struct FOwnerFrame;

/** @brief Exercises two seats on RTS_ToCopySmall with ordinary runtime spawns and authenticated requests. */
struct FRTSLiveFixture
{
	FString Scenario;
	void Step(UWorld& World);
	static void Sample(const FRTSMatchStart& Start, const FOwnerFrame& Frame);
private:
	TWeakObjectPtr<AActor> M_Tank, M_HostTank, M_Truck, M_Mine;
	FVector M_Site = FVector::ZeroVector;
	int32 M_Next = 0;
	double M_Due = 0;
	bool bM_Spawned = false, bM_Revealed = false, bM_Research = false, bM_KillReady = false;
	bool Spawn(UWorld& World);
	TWeakObjectPtr<AActor> M_WindowSquad;
	TWeakObjectPtr<class AApartmentDestructibleActor> M_Apartment;
	void WindowFixture(UWorld& World, bool bHost);
	enum class EWindowOrder : uint8
	{
		Enter, Evacuate, MissingApartment
	};
	void WindowOrders(FRTSMatchStart& Start, EWindowOrder StepKind);
	void Orders(FRTSMatchStart& Start, UWorld& World);
	void Research(UWorld& World);
	void Vision(FRTSMatchStart& Start, UWorld& World);
	void Return(FRTSMatchStart& Start, UWorld& World);
	bool Submit(FRTSMatchStart& Start, const TCHAR* Name, FRTSOrderIntent& Intent);
};
#endif
