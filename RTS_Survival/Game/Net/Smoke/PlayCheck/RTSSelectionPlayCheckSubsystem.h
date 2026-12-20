#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTSSelectionPlayCheckSubsystem.generated.h"

class ACPPController;
struct FRTSOrderSession;

/** @brief Exercise local HUD selection and input on both peers once the play fixture releases them. */
UCLASS()
class URTSSelectionPlayCheckSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

#if RTS_WITH_MAP_TESTS
	/**
	 * @brief Counts a click of the press probe instead of letting it change the player's selection.
	 * @return Whether the probe is holding or has just released the button.
	 */
	static bool TryCountClick();
	/** @brief Logs one step of a probed press with its frame, to see in which order the input events arrive. */
	static void TracePress(const TCHAR* Step);
#endif

private:
#if RTS_WITH_MAP_TESTS
	double M_NextCheck = 0;
	double M_PressStep = 0;
	int32 M_PressIndex = 0;
	bool bM_Pressed = false;
	double M_OrbitStart = 0;
	bool bM_OrbitDone = false;
	FRotator M_OrbitFrom = FRotator::ZeroRotator;
	static bool bM_ProbingPress;
	static int32 M_Clicks;

	/**
	 * @brief Sends real button presses of a tap, a normal click and a long hold; each must click exactly once.
	 * @param Controller Local input endpoint.
	 */
	void ProbePress(ACPPController& Controller);
	/**
	 * @brief Drags once with the middle mouse button, which must turn the view; turns it back afterwards.
	 * @param Controller Local input endpoint.
	 * @param DeltaTime Frame time of the injected mouse movement.
	 */
	void ProbeOrbit(ACPPController& Controller, float DeltaTime);
	/** @brief Keep the player's previous selection intact across a real input probe.
	 * @param Controller Local input endpoint.
	 * @param Own Unit selected first, so that its abilities fill the panel.
	 * @param Ally Visible teammate chosen from the world.
	 * @param Orders Live order counters for this world.
	 */
	static void Probe(ACPPController& Controller, AActor* Own, AActor* Ally, const FRTSOrderSession& Orders);
	/** @brief Counts panel slots that still differ from an empty one while an ally is inspected. */
	static int32 CountFilledSlots(const ACPPController& Controller);
#endif
};
