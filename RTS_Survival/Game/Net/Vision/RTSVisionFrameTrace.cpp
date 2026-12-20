#include "RTSVisionBindings.h"

#if RTS_WITH_MAP_TESTS
SIZE_T FRTSVisionBindings::WorkingBytes() const
{
	return M_MutedQueue.GetAllocatedSize() + M_Muted.GetAllocatedSize() + M_DecalQueue.GetAllocatedSize()
		+ M_Entries.GetAllocatedSize() + M_Sources.GetAllocatedSize() + M_SourceKeys.GetAllocatedSize()
		+ M_DirtyCells.GetAllocatedSize() + M_Edges.GetAllocatedSize();
}

void FRTSVisionBindings::ReportFrame(const uint32 Tick, const double TotalUs, const uint64 Cycles) const
{
	constexpr double Micros = 1000000.;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE VISION_DETAIL frame=%u total_us=%.2f thread_cycles=%llu collect=%.2f coverage=%.2f visibility=%.2f decals=%.2f icons=%.2f texture=%.2f sources=%d entries=%d dirty=%d edges=%d transitions=%d hides=%d checks=%d muted=%d storage_delta=%lld"),
		Tick, TotalUs, Cycles, M_Detail.Collect * Micros, M_Detail.Coverage * Micros, M_Detail.Visibility * Micros,
		M_Detail.Decals * Micros, M_Detail.Icons * Micros, M_Detail.Texture * Micros, M_Sources.Num(), M_Entries.Num(),
		M_DirtyCells.Num(), M_Edges.Num() - M_ReadEdge, M_Detail.Transitions, M_Detail.Hides, M_Detail.Checks,
		M_MutedQueue.Num(), int64(WorkingBytes()) - int64(M_Detail.StorageBefore));
}
#endif
