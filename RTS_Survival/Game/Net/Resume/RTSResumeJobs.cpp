#include "RTSResumeJobs.h"
#include "RTSResumeSession.h"
#include "../Start/RTSMatchStart.h"

namespace RTSResumeJobs
{
	static FRTSFreezeGuard* Fence(const UObject& Owner)
	{
		check(IsInGameThread());
		const auto* const Context = FRTSMatchStart::Find(Owner.GetWorld());
		return Context && Context->bHost && Context->Resume ? &Context->Resume->Host.Fence : nullptr;
	}

	uint64 Token(const UObject& Owner)
	{
		const auto* const Guard = Fence(Owner);
		return Guard ? Guard->Token : 0;
	}

	bool Held(const UObject& Owner)
	{
		const auto* const Guard = Fence(Owner);
		return Guard && Guard->bHeld;
	}

	void Defer(UObject& Owner, const uint64 WorldToken, TFunction<void(UObject&)> Work)
	{
		if (auto* const Guard = Fence(Owner))
		{
			Guard->Complete({TWeakObjectPtr<UObject>(&Owner), WorldToken, MoveTemp(Work)});
		}
	}
}
