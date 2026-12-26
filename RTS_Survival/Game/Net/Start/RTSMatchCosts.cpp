#include "RTSMatchStart.h"
#include "Engine/World.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

namespace RTSFrameCosts
{
	// Pool all frames on the reader. A percentile of window percentiles is biased.
	template<class Samples>
	void Emit(const TCHAR* Metric, const Samples& Values)
	{
		FString Encoded;
		Encoded.Reserve(Values.Num() * 6);
		for (const double Value : Values)
		{
			Encoded.AppendInt(FMath::CeilToInt(Value * 10.));
			Encoded.AppendChar(TEXT(','));
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PERF %s %s"), Metric, *Encoded);
	}
}

namespace RTSMatchPaint
{
	extern double Seconds;
}

void FRTSMatchStart::RecordCosts(const double OwnerSeconds, const double VisionSeconds)
{
	constexpr double Micros = 1000000.;
	const double OwnerBudget = bHost ? 20. : 30.;
	const double VisionBase = bHost ? 60. : 50.;
	constexpr double PerCell = 0.;
	constexpr double MaxExtra = 0.;
	const int32 Cells = Vision ? Vision->DirtyCells() : 0;
	const double VisionBudget = VisionBase + FMath::Min(MaxExtra, PerCell * Cells);
	const double OwnerUs = OwnerSeconds * Micros;
	const double VisionUs = VisionSeconds * Micros;
	constexpr double PaintBudget = 15.;
	const double PaintUs = RTSMatchPaint::Seconds * Micros;
	RTSMatchPaint::Seconds = 0;
	const double Now = FPlatformTime::Seconds();
	if (PreviousFrame)
	{
		FrameIntervals.Add((Now - PreviousFrame) * Micros);
	}
	if (FrameTrace)
	{
		constexpr double DetailUs = 300.;
		if (OwnerUs >= DetailUs || PaintUs >= DetailUs || VisionUs >= DetailUs)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE COST_DETAIL frame=%u owner_tick=%.2f owner_apply=%.2f paint=%.2f vision=%.2f"),
				SimulationTick(), OwnerUs - OwnerApplySeconds * Micros, OwnerApplySeconds * Micros, PaintUs, VisionUs);
			FrameTrace->bDetail = true;
		}
		FrameTrace->Report(SimulationTick(), PreviousFrame, Now);
		if (Vision && VisionUs >= DetailUs)
		{
			Vision->ReportFrame(SimulationTick(), VisionUs, FrameTrace->VisionCycles);
		}
	}
	PreviousFrame = Now;
	static constexpr const TCHAR* Names[] = {
		TEXT("mission"), TEXT("policy"), TEXT("patrol"), TEXT("wave"), TEXT("supply"), TEXT("film"), TEXT("replication")
	};
	const bool bWarmup = World->GetTimeSeconds() < 2.f;
	const auto Spike = [this, bWarmup](const TCHAR* Metric, const double Us, const TCHAR* Cause)
	{
		constexpr double MaxUs = 1000.;
		if (Us > MaxUs)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PERF_SPIKE key=%s frame=%u us10=%d cause=%s phase=%s"),
				Metric, SimulationTick(), FMath::CeilToInt(Us * 10.), Cause,
				CostTransition ? CostTransition : bWarmup ? TEXT("startup") : TEXT("play"));
		}
	};
	Spike(TEXT("owner"), OwnerUs, bHost ? TEXT("capture_publish") : TEXT("apply_present"));
	Spike(TEXT("vision"), VisionUs, TEXT("update_coverage_view"));
	Spike(TEXT("paint"), PaintUs, TEXT("mesh_registration"));
	static_assert(UE_ARRAY_COUNT(CoopSamples) == FCoopCostScope::Count);
	for (int32 Index = 0; Index < FCoopCostScope::Count; ++Index)
	{
		uint64& Cycles = FCoopCostScope::Cycles[Index];
		if (not GetIsCoopMatch() && Cycles)
		{
			UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE co-op work outside match category=%d cycles=%llu"), Index, Cycles);
		}
		CoopSamples[Index].Add(FPlatformTime::ToSeconds64(Cycles) * Micros);
		if (FrameTrace && CoopSamples[Index].Last() >= 500. && FCoopCostScope::Cause[Index])
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE COOP_DETAIL frame=%u category=%s us=%.2f cause=%s"),
				SimulationTick(), Names[Index], CoopSamples[Index].Last(), ANSI_TO_TCHAR(FCoopCostScope::Cause[Index]));
		}
		if (CoopSamples[Index].Last() > 1000. && FCoopCostScope::Cause[Index])
		{
			Spike(Names[Index], CoopSamples[Index].Last(), ANSI_TO_TCHAR(FCoopCostScope::Cause[Index]));
		}
		FCoopCostScope::Peak[Index] = 0;
		FCoopCostScope::Cause[Index] = nullptr;
		Cycles = 0;
	}
	CostTransition = nullptr;
	Costs.Paint.Add(PaintUs);
	Costs.PaintSum += PaintUs;
	Costs.PaintOver += int32(PaintUs > PaintBudget);
	Costs.Owner.Add(OwnerUs);
	Costs.Vision.Add(VisionUs);
	Costs.OwnerSum += OwnerUs;
	Costs.VisionSum += VisionUs;
	Costs.Dirty += Cells;
	Costs.OwnerOver += int32(OwnerUs > OwnerBudget);
	Costs.VisionOver += int32(VisionUs > VisionBudget);
	if (Costs.Owner.Num() < FFrameCosts::Window)
	{
		return;
	}
	for (int32 Index = 0; Index < FCoopCostScope::Count; ++Index)
	{
		RTSFrameCosts::Emit(Names[Index], CoopSamples[Index]);
		CoopSamples[Index].Reset();
	}
	RTSFrameCosts::Emit(TEXT("frame"), FrameIntervals);
	FrameIntervals.Reset();
	RTSFrameCosts::Emit(TEXT("owner"), Costs.Owner);
	RTSFrameCosts::Emit(TEXT("vision"), Costs.Vision);
	if (Vision)
	{
		const double Scale = Micros / Costs.Vision.Num();
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE VISION_PHASE mean_us collect=%.3f coverage_publish=%.3f view=%.3f sources=%.2f entries=%.2f"),
			Vision->CollectSeconds * Scale, Vision->CoverageSeconds * Scale, Vision->ViewSeconds * Scale,
			double(Vision->SourceSamples) / Costs.Vision.Num(), double(Vision->ActorSamples) / Costs.Vision.Num());
		Vision->SourceSamples = Vision->ActorSamples = 0;
		Vision->CollectSeconds = Vision->CoverageSeconds = Vision->ViewSeconds = 0.;
	}
	RTSFrameCosts::Emit(TEXT("paint"), Costs.Paint);
	Costs.Paint.Sort();
	Costs.Owner.Sort();
	Costs.Vision.Sort();
	constexpr int32 Frames = FFrameCosts::Window;
	constexpr int32 P95 = (Frames * 95 + 99) / 100 - 1;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE cost frames=%d owner_budget_us=%.0f owner_mean_us=%.2f owner_p95_us=%.2f owner_max_us=%.2f owner_over=%d vision_base_us=%.0f vision_cell_us=%.2f vision_extra_cap_us=%.0f dirty=%lld vision_mean_us=%.2f vision_p95_us=%.2f vision_max_us=%.2f vision_over=%d paint_budget_us=%.0f paint_mean_us=%.2f paint_p95_us=%.2f paint_max_us=%.2f paint_over=%d"),
		Frames, OwnerBudget, Costs.OwnerSum / Frames, Costs.Owner[P95], Costs.Owner.Last(), Costs.OwnerOver,
		VisionBase, PerCell, MaxExtra, Costs.Dirty, Costs.VisionSum / Frames, Costs.Vision[P95], Costs.Vision.Last(), Costs.VisionOver,
		PaintBudget, Costs.PaintSum / Frames, Costs.Paint[P95], Costs.Paint.Last(), Costs.PaintOver);
	Costs = FFrameCosts();
}
#endif
