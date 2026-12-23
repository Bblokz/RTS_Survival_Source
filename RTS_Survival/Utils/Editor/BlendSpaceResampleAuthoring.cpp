// Copyright (C) Bas Blokzijl - All rights reserved.

// Editor-only: samples that an asset script sets on an aim offset do not rebuild its runtime grid, this command does.

#if WITH_EDITOR

#include "CoreMinimal.h"
#include "Animation/BlendSpace.h"
#include "HAL/IConsoleManager.h"

namespace BlendSpaceResampleAuthoring
{
	static void ResampleBlendSpace(const TArray<FString>& Args)
	{
		constexpr int32 ExpectedArgCount = 1;
		if (Args.Num() != ExpectedArgCount)
		{
			UE_LOG(LogTemp, Error, TEXT("RTS.Authoring.ResampleBlendSpace <BlendSpace>"));
			return;
		}
		UBlendSpace* const BlendSpace = LoadObject<UBlendSpace>(nullptr, *Args[0]);
		if (not IsValid(BlendSpace))
		{
			UE_LOG(LogTemp, Error, TEXT("RTS.Authoring.ResampleBlendSpace: no blend space %s"), *Args[0]);
			return;
		}
		BlendSpace->Modify();
		BlendSpace->ResampleData();
		UE_LOG(LogTemp, Display, TEXT("RTS.Authoring.ResampleBlendSpace: %s, %d samples"), *BlendSpace->GetName(),
		       BlendSpace->GetNumberOfBlendSamples());
	}

	static FAutoConsoleCommand ResampleBlendSpaceCommand(
		TEXT("RTS.Authoring.ResampleBlendSpace"),
		TEXT("<blend space or aim offset object path>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&ResampleBlendSpace));
}

#endif // WITH_EDITOR
