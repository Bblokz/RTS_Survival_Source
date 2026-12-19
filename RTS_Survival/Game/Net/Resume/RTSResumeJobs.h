#pragma once

#include "../Start/RTSStartGate.h"
#include "UObject/Object.h"

namespace RTSResumeJobs
{
	uint64 Token(const UObject& Owner);
	bool Held(const UObject& Owner);
	void Defer(UObject& Owner, uint64 WorldToken, TFunction<void(UObject&)> Work);

	/** @brief Keep worker results in their original world and deliver them only after the frozen cut.
	 * @param Owner Manager dispatching the work on the game thread.
	 * @param Callback Existing game-thread completion accepting value data or weak handles.
	 * @return Original callable outside co-op, otherwise a generation-checked completion.
	 */
	template<typename TResult>
	TFunction<void(const TResult&)> Guard(UObject& Owner, TFunction<void(const TResult&)> Callback)
	{
		const uint64 WorldToken = Token(Owner);
		if (not WorldToken || not Callback)
		{
			return Callback;
		}
		const TWeakObjectPtr<UObject> WeakOwner(&Owner);
		return [WeakOwner, WorldToken, Callback = MoveTemp(Callback)](const TResult& Result)
		{
			auto* const Manager = WeakOwner.Get();
			if (not Manager || Token(*Manager) != WorldToken)
			{
				return;
			}
			if (not Held(*Manager))
			{
				Callback(Result);
				return;
			}
			Defer(*Manager, WorldToken, [Callback, Result](UObject&)
			{
				Callback(Result);
			});
		};
	}
}
