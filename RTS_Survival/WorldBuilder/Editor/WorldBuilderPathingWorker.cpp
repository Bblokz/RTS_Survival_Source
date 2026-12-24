// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPathingWorker.h"

#include "Async/Async.h"

namespace WorldBuilderPathingWorkerPrivate
{
	constexpr double SecondsAfterChange = 0.4;
}

void FWorldBuilderPathingWorker::MarkOld(const bool bAtOnce)
{
	bM_IsOld = true;
	M_StartSeconds = FPlatformTime::Seconds() + (bAtOnce ? 0.0 : WorldBuilderPathingWorkerPrivate::SecondsAfterChange);
}

bool FWorldBuilderPathingWorker::Tick(const bool bMayStart, const TFunctionRef<FWorldBuilderPathingInput()> MakeInput)
{
	bool bHasNew = false;
	if (M_Result.IsValid() && M_Result.IsReady())
	{
		M_Map = M_Result.Consume();
		bHasNew = true;
	}
	if (bM_IsOld && bMayStart && not M_Result.IsValid() && FPlatformTime::Seconds() >= M_StartSeconds)
	{
		bM_IsOld = false;
		M_Result = Async(EAsyncExecution::ThreadPool, [Input = MakeInput()] { return WorldBuilderPathing::MakeMap(Input); });
	}
	return bHasNew;
}

void FWorldBuilderPathingWorker::Run(const FWorldBuilderPathingInput& Input)
{
	M_Result = TFuture<FWorldBuilderPathingMap>();
	M_Map = WorldBuilderPathing::MakeMap(Input);
	bM_IsOld = false;
}
