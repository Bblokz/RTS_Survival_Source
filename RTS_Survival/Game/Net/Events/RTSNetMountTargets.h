// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetAddress.h"
#include "UObject/ObjectKey.h"

class AActor;
class ARTSNetStateChannel;

/** @brief Share target resolution across guns in one synchronous host presentation poll.
 * A fresh scope per poll keeps roster changes and newly assigned GUIDs immediately visible.
 */
class FRTSNetMountTargets
{
public:
	explicit FRTSNetMountTargets(const ARTSNetStateChannel& Channel)
		: M_Channel(Channel), M_Scope(M_Active, this)
	{
	}
	static FRTSNetAddress Resolve(const AActor& Target);

private:
	struct FEntry
	{
		FObjectKey Target;
		FRTSNetAddress Address;
	};
	static constexpr uint32 Slots = 64;
	inline static FRTSNetMountTargets* M_Active = nullptr;
	const ARTSNetStateChannel& M_Channel;
	TGuardValue<FRTSNetMountTargets*> M_Scope;
	FEntry M_Entries[Slots];
};
