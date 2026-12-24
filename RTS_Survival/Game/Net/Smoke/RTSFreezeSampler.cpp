// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if RTS_WITH_MAP_TESTS && PLATFORM_WINDOWS
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformStackWalk.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "HAL/ThreadManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Windows/WindowsHWrapper.h"
#include <atomic>

/**
 * Finds out what a frozen frame waits for, also in a packaged Shipping test exe: with -RTSFreezeStacks a watcher thread
 * notes the call stacks of the game, render and RHI threads every SampleMs of a frame that lasts longer than FreezeMs.
 * Logs "RTS_FREEZE thread=<name> ms=<into the frame> stack=<offsets in the exe>".
 * With -RTSStackEveryMs=<N> it also notes the stacks every N ms of play ("RTS_STACK"), however short the frame is:
 * a coarse profile that shows which work grows during a long match.
 * Source/Tools/Debugging/read_freeze_stacks.py turns the offsets into function names, for both kinds.
 */
namespace RTSFreezeSampler
{
	constexpr double FreezeMs = 40.;
	constexpr double SampleMs = 20.;
	constexpr uint32 PollMs = 5;
	constexpr int32 MaxDepth = 48;
	constexpr int32 MaxThreads = 4;

	std::atomic<uint64> FrameStart{0};
	std::atomic<uint64> FrameNumber{0};

	struct FStack
	{
		uint32 ThreadId = 0;
		uint32 Depth = 0;
		uint64 Addresses[MaxDepth];
	};

	class FWatcher final : public FRunnable
	{
	public:
		bool bFreezes = false;
		int32 StackEveryMs = 0;

		virtual uint32 Run() override
		{
			uint64 SampledFrame = 0;
			double NextSampleMs = FreezeMs;
			uint64 LastStack = FPlatformTime::Cycles64();
			while (not IsEngineExitRequested())
			{
				FPlatformProcess::Sleep(PollMs / 1000.f);
				const uint64 Frame = FrameNumber.load();
				if (Frame != SampledFrame)
				{
					SampledFrame = Frame;
					NextSampleMs = FreezeMs;
				}
				const uint64 Now = FPlatformTime::Cycles64();
				const double ElapsedMs = FPlatformTime::ToMilliseconds64(Now - FrameStart.load());
				if (Frame == 0)
				{
					continue;
				}
				if (StackEveryMs > 0 && FPlatformTime::ToMilliseconds64(Now - LastStack) >= StackEveryMs)
				{
					LastStack = Now;
					Sample(TEXT("RTS_STACK"), Frame, ElapsedMs);
					continue;
				}
				if (not bFreezes || ElapsedMs < NextSampleMs)
				{
					continue;
				}
				NextSampleMs = ElapsedMs + SampleMs;
				Sample(TEXT("RTS_FREEZE"), Frame, ElapsedMs);
			}
			return 0;
		}

	private:
		static void Sample(const TCHAR* Tag, const uint64 Frame, const double ElapsedMs)
		{
			FStack Stacks[MaxThreads];
			int32 NumStacks = 0;
			Stacks[NumStacks++].ThreadId = GGameThreadId;
			FThreadManager::Get().ForEachThread([&Stacks, &NumStacks](const uint32 ThreadId, FRunnableThread* const Thread)
			{
				const FString& Name = Thread->GetThreadName();
				if (NumStacks < MaxThreads && (Name.StartsWith(TEXT("RenderThread")) || Name.StartsWith(TEXT("RHIThread"))
					|| Name.StartsWith(TEXT("RHISubmissionThread"))))
				{
					Stacks[NumStacks++].ThreadId = ThreadId;
				}
			});
			// Nothing is logged or allocated between the captures: each one suspends its thread for a moment.
			for (int32 Index = 0; Index < NumStacks; ++Index)
			{
				Stacks[Index].Depth = FPlatformStackWalk::CaptureThreadStackBackTrace(
					Stacks[Index].ThreadId, Stacks[Index].Addresses, MaxDepth);
			}
			const uint64 Base = reinterpret_cast<uint64>(GetModuleHandleW(nullptr));
			for (int32 Index = 0; Index < NumStacks; ++Index)
			{
				FString Encoded;
				for (uint32 Depth = 0; Depth < Stacks[Index].Depth; ++Depth)
				{
					Encoded += FString::Printf(TEXT("%llx,"), Stacks[Index].Addresses[Depth] - Base);
				}
				const FString Name = Stacks[Index].ThreadId == GGameThreadId
					? FString(TEXT("GameThread")) : FThreadManager::Get().GetThreadName(Stacks[Index].ThreadId);
				UE_LOG(LogTemp, Display, TEXT("%s frame=%llu ms=%.0f thread=%s stack=%s"),
					Tag, Frame, ElapsedMs, *Name.Replace(TEXT(" "), TEXT("_")), *Encoded);
			}
		}
	};

	void NoteFrame()
	{
		FrameStart = FPlatformTime::Cycles64();
		++FrameNumber;
	}

	FDelayedAutoRegisterHelper Start(EDelayedRegisterRunPhase::EndOfEngineInit, []()
	{
		static FWatcher Watcher;
		Watcher.bFreezes = FParse::Param(FCommandLine::Get(), TEXT("RTSFreezeStacks"));
		FParse::Value(FCommandLine::Get(), TEXT("RTSStackEveryMs="), Watcher.StackEveryMs);
		if (not Watcher.bFreezes && Watcher.StackEveryMs <= 0)
		{
			return;
		}
		FCoreDelegates::OnBeginFrame.AddStatic(&NoteFrame);
		FRunnableThread::Create(&Watcher, TEXT("RTSFreezeSampler"), 0, TPri_TimeCritical);
	});
}
#endif
