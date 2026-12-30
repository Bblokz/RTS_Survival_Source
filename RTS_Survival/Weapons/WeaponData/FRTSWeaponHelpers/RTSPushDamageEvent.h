// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Engine/DamageEvents.h"

/** @brief A blow with a direction but without an actor that dealt it: the body of a soldier it kills falls that way. */
struct FRTSPushDamageEvent : public FDamageEvent
{
	// Next to that of FRTSBlastDamageEvent.
	static constexpr int32 ClassID = 9101;

	FVector Direction = FVector::ZeroVector;

	virtual int32 GetTypeID() const override { return ClassID; }
	virtual bool IsOfType(const int32 InID) const override
	{
		return ClassID == InID || FDamageEvent::IsOfType(InID);
	}
};
