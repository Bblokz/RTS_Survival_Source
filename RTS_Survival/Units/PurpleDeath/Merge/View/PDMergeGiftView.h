#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeGiftFrame.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewState.h"

class APDVehicle;
class UStaticMeshComponent;

namespace PDMergeView
{
	inline constexpr TCHAR ForkedStakesPath[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/Gifts/SM_PDMerge_ForkedStakes.SM_PDMerge_ForkedStakes");
	inline constexpr TCHAR TornRidgesPath[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/Gifts/SM_PDMerge_TornRidges.SM_PDMerge_TornRidges");
	inline constexpr TCHAR TendonMaterialPath[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/Gifts/M_PDMerge_ForkedStakes.M_PDMerge_ForkedStakes");
	inline constexpr TCHAR RedThreadMaterialPath[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/Gifts/M_PDMerge_ForkedStakesThread.M_PDMerge_ForkedStakesThread");
	inline constexpr TCHAR RidgesMaterialPath[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/Art/Gifts/M_PDMerge_TornRidges.M_PDMerge_TornRidges");

	bool IsShown(AActor& Actor);
	bool IsGroundShown(const AActor& Host, const FVector& Point);

	/** @brief Owns one cast's local presentation and keeps its fit across a component rebind. */
	class FGiftView
	{
	public:
		/** @brief Accepts the already filtered projection without starting old cues on a baseline.
		 * @param Host Actor owning the temporary component.
		 * @param Timeline Accepted local projection and serial checks.
		 * @param Settings Resolved settings for this gift.
		 * @param Now Local simulation seconds.
		 * @param bBaseline Whether transient presentation was suppressed by the caller.
		 * @param bHostShown Current host visibility.
		 */
		void Present(APDVehicle& Host, const FTimeline& Timeline, const FPDMergeSettings& Settings,
		             double Now, bool bBaseline, bool bHostShown);
		void Update(APDVehicle& Host, const FTimeline& Timeline, const FPDMergeSettings& Settings,
		            double Now, bool bHostShown);
		void Spring(APDVehicle& Host, const FTimeline& Timeline, const FPDMergeSettings& Settings, bool bShown);
		void Reset();
		bool HasPending() const { return M_Phase != EPhase::None; }

#if RTS_WITH_MAP_TESTS
		bool ReadFrame(APDVehicle& Host, FGiftFrame& Out) const;
#endif

	private:
		enum class EPhase : int8 { None = -1, Live = 0, Released = 1, QuietExpiry = 2 };

		FPDGiftCast M_Cast;
		EPhase M_Phase = EPhase::None;
		double M_EventSeconds = 0.0;
		FVector M_SpringPoint = FVector::ZeroVector;
		FTransform M_FrozenTransform = FTransform::Identity;
		FLinearColor M_GroundA{0, 0, 0, 0};
		FLinearColor M_GroundB{0, 0, 0, 0};
		FLinearColor M_Crossing{0, 0, 0, 0};
		FLinearColor M_SpringGrade{0, 0, 0, 0};
		TWeakObjectPtr<UStaticMeshComponent> M_Mesh;
		bool bM_HasFit = false;
		bool bM_MountFailed = false;
		// A deadline is a cosmetic expiry only when the live tell was continuously entitled.
		bool bM_LiveEntitled = false;

		void ReadProjection(const FTimeline& Timeline, const FPDMergeSettings& Settings, double Now, bool bBaseline);
		void EndCast(const FPDMergeSettings& Settings, double Now);
		void Begin(const FPDGiftCast& Cast);
		bool IsWire() const { return M_Cast.Shape == EPDGiftShape::Wire; }
		bool IsSpring() const { return IsWire() && M_Phase == EPhase::Released; }
		bool IsGroundEntitled(const APDVehicle& Host) const;
		bool IsAftermathActive(double Now) const;
		void Conceal(const FPDMergeSettings& Settings, double Now);
		void RemoveMesh();
		bool Fit(const APDVehicle& Host, const FPDMergeSettings& Settings);
		void FitSpring(const APDVehicle& Host, const FVector& Point);
		void Mount(APDVehicle& Host, const FPDMergeSettings& Settings);
		void ApplyFit(UStaticMeshComponent& Mesh, const FPDMergeSettings& Settings) const;
		void ApplyClock(UStaticMeshComponent& Mesh, double Now) const;
	};
}
