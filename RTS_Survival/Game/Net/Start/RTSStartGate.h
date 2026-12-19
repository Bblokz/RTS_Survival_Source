#pragma once

#include "CoreMinimal.h"

class UWorldSubsystem;

/** @brief The fast negative path avoids even a world lookup outside marked matches. */
struct FRTSStartGate
{
	inline static int32 Matches = 0;
	static bool CoopBlocked(const UWorld* World);
	static bool Held(const UWorld* World);
	static bool Marked(const UWorld* World);
	static bool Defer(UWorldSubsystem& Subsystem);
	static bool Queue(UWorld* World, TFunction<void()> Work);

	template<class TObject>
	static bool Defer(TObject& Target, void (TObject::*Method)())
	{
		const TWeakObjectPtr<TObject> Weak(&Target);
		return Queue(Target.GetWorld(), [Weak, Method]()
		{
			if (TObject* const Object = Weak.Get())
			{
				(Object->*Method)();
			}
		});
	}
};
