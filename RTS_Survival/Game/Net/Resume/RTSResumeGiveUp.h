// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSResumeWire.h"

class AActor;

/** One line in the log when the host cannot put its state together for a returning guest. Text only. */
namespace RTSResumeGiveUp
{
	/**
	 * @brief The attempt ends with this result, so there is one line for each failed attempt.
	 * @param Section Part of the state that was being written.
	 * @param Where What was missing.
	 * @param Object What it was missing for, when it is one object.
	 * @return Always Invalid.
	 */
	ERTSApplyResult At(ERTSSnapshotSection Section, const FString& Where, const AActor* Object = nullptr);

	/** @return Name, class and whether it lives, in one word group. */
	FString Describe(const AActor* Object);
}
