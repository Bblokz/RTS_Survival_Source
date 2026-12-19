#include "RTS_Survival/Player/CPPController.h"
#include "../../Net/Start/RTSStartGate.h"
#include "../../Net/Start/RTSMatchStart.h"

bool FRTSStartGate::CoopBlocked(const UWorld* World)
{
	const auto* Match = FRTSMatchStart::Find(World);
	return Match && Match->CoopBlocked();
}

void ACPPController::BuildInputStack(TArray<UInputComponent*>& InputStack)
{
	if (FRTSStartGate::Matches && FRTSStartGate::CoopBlocked(GetWorld()))
	{
		// The S7 overlay and the film's hold processor receive Slate input independently.
		InputStack.Reset();
		return;
	}
	Super::BuildInputStack(InputStack);
}
