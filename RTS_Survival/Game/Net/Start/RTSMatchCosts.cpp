#include "RTSMatchStart.h"

#if RTS_WITH_MAP_TESTS
void FRTSMatchStart::RecordCosts(const double OwnerSeconds, const double VisionSeconds)
{
	constexpr double Micros = 1000000.;
	const double OwnerBudget = bHost ? 20. : 30.;
	const double VisionBase = bHost ? 60. : 50.;
	constexpr double PerCell = 0.01;
	constexpr double MaxExtra = 40.;
	const int32 Cells = Vision ? Vision->DirtyCells() : 0;
	const double VisionBudget = VisionBase + FMath::Min(MaxExtra, PerCell * Cells);
	const double OwnerUs = OwnerSeconds * Micros;
	const double VisionUs = VisionSeconds * Micros;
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
	Costs.Owner.Sort();
	Costs.Vision.Sort();
	constexpr int32 Frames = FFrameCosts::Window;
	constexpr int32 P95 = (Frames * 95 + 99) / 100 - 1;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE cost frames=%d owner_budget_us=%.0f owner_mean_us=%.2f owner_p95_us=%.2f owner_max_us=%.2f owner_over=%d vision_base_us=%.0f vision_cell_us=%.2f vision_extra_cap_us=%.0f dirty=%lld vision_mean_us=%.2f vision_p95_us=%.2f vision_max_us=%.2f vision_over=%d"),
		Frames, OwnerBudget, Costs.OwnerSum / Frames, Costs.Owner[P95], Costs.Owner.Last(), Costs.OwnerOver,
		VisionBase, PerCell, MaxExtra, Costs.Dirty, Costs.VisionSum / Frames, Costs.Vision[P95], Costs.Vision.Last(), Costs.VisionOver);
	Costs = FFrameCosts();
}
#endif
