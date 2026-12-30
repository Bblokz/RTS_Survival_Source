#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeGiftView.h"

#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"

namespace PDMergeView
{
	namespace
	{
		constexpr double QuietExpirySeconds = 0.52;
		constexpr double ResidueSeconds = 6.0;
		constexpr double FanFadeStart = 0.65;
		constexpr double FanMinimumCoverage = 0.003;
		// Core rounds its simulation timestamps to milliseconds.
		constexpr double StampTolerance = 0.001;
		constexpr double FitLimitCm = 250.0;
		constexpr double SpringProbeCm = 100.0;
		constexpr double SpringGradeLimit = 0.20;
		const FName AgeParameter(TEXT("GiftAge"));
		const FName EventAgeParameter(TEXT("GiftEventAge"));
		const FName PhaseParameter(TEXT("GiftPhase"));
		const FName DimensionsParameter(TEXT("GiftDimensions"));
		const FName GroundAParameter(TEXT("GiftGroundA"));
		const FName GroundBParameter(TEXT("GiftGroundB"));
		const FName CrossingParameter(TEXT("GiftCrossing"));
		const FName GradeParameter(TEXT("GiftSpringGrade"));

		TOptional<double> GroundHeight(const APDVehicle& Host, const FVector& Point)
		{
			const FVector Delta(0, 0, FitLimitCm);
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeGiftFit), false, &Host);
			FHitResult Hit;
			if (Host.GetWorld()->LineTraceSingleByChannel(Hit, Point + Delta, Point - Delta,
			                                             COLLISION_TRACE_LANDSCAPE, Params) &&
				Hit.ImpactNormal.Z > 0.0 && FMath::IsFinite(Hit.ImpactPoint.Z))
			{
				return Hit.ImpactPoint.Z;
			}
			return {};
		}

		float GroundOffset(const APDVehicle& Host, const FTransform& Frame, const double X, const double PackedY)
		{
			const FVector Point = Frame.TransformPositionNoScale(FVector(X, -PackedY, 0));
			return static_cast<float>(FMath::Clamp(GroundHeight(Host, Point).Get(Point.Z) - Point.Z, -FitLimitCm, FitLimitCm));
		}

		float SpringGrade(const APDVehicle& Host, const FVector& Point, const FVector& Axis)
		{
			const FVector Delta = Axis * SpringProbeCm;
			const TOptional<double> Above = GroundHeight(Host, Point + Delta);
			const TOptional<double> Below = GroundHeight(Host, Point - Delta);
			if (not Above.IsSet() || not Below.IsSet())
			{
				return 0.f;
			}
			return static_cast<float>(FMath::Clamp((*Above - *Below) / (2.0 * SpringProbeCm),
			                                      -SpringGradeLimit, SpringGradeLimit));
		}

		FLinearColor FanRing(const APDVehicle& Host, const FTransform& Frame, const double Radius, const double Angle)
		{
			const double EdgeX = Radius * FMath::Cos(Angle);
			const double EdgeY = Radius * FMath::Sin(Angle);
			return FLinearColor(GroundOffset(Host, Frame, EdgeX, -EdgeY), GroundOffset(Host, Frame, Radius, 0),
			                    GroundOffset(Host, Frame, EdgeX, EdgeY), 0);
		}

		FLinearColor Dimensions(const FPDMergeSettings& Settings, const bool bWire)
		{
			if (bWire)
			{
				return FLinearColor(Settings.DelaySeconds, Settings.WireLifeSeconds, Settings.WireLengthCm, Settings.BurstRadiusCm);
			}
			return FLinearColor(Settings.DelaySeconds, FMath::DegreesToRadians(Settings.FanHalfAngleDegrees), Settings.RangeCm, 0.f);
		}

		bool HasApprovedSlots(const UStaticMesh& Mesh, const bool bWire)
		{
			const auto& Slots = Mesh.GetStaticMaterials();
			if (Slots.Num() != (bWire ? 2 : 1))
			{
				return false;
			}
			for (int32 Index = 0; Index < Slots.Num(); ++Index)
			{
				const FName Name(bWire ? (Index == 0 ? TEXT("TendonAndBone") : TEXT("RedThread")) : TEXT("EarthFleshAndBone"));
				const TCHAR* const MaterialPath = bWire ? (Index == 0 ? TendonMaterialPath : RedThreadMaterialPath) : RidgesMaterialPath;
				const UMaterialInterface* const Material = Slots[Index].MaterialInterface;
				if (Slots[Index].MaterialSlotName != Name || not IsValid(Material) || Material->GetPathName() != MaterialPath)
				{
					return false;
				}
			}
			return true;
		}
	}

	void FGiftView::Present(APDVehicle& Host, const FTimeline& Timeline, const FPDMergeSettings& Settings,
	                       const double Now, const bool bBaseline, const bool bHostShown)
	{
		ReadProjection(Timeline, Settings, Now, bBaseline);
		Update(Host, Timeline, Settings, Now, bHostShown);
	}

	void FGiftView::ReadProjection(const FTimeline& Timeline, const FPDMergeSettings& Settings,
	                              const double Now, const bool bBaseline)
	{
		const FPDGiftCast& Cast = Timeline.State.Cast;
		if (Cast.Serial && Cast.Shape != EPDGiftShape::None)
		{
			if (Cast.Serial != M_Cast.Serial || Cast.Shape != M_Cast.Shape)
			{
				Begin(Cast);
			}
			if (M_Phase == EPhase::Live)
			{
				// Build 24 can rebase the local clock for the same serial.
				M_Cast.StartSeconds = Cast.StartSeconds;
			}
			return;
		}
		// A remote withdrawal is a silent empty projection. A spring can arrive immediately before
		// a silent, still-entitled cast clear, so keep an already accepted release if tissue remains.
		if (bBaseline && Timeline.State.Paid == 0)
		{
			Reset();
			return;
		}
		if (M_Phase == EPhase::Live)
		{
			// A still-entitled silent wire clear at its local deadline can finish an already
			// visible strand quietly. A silent fan clear never authorises a strike.
			if (bBaseline && (not IsWire() || Now < PDMergeGifts::Expiry(M_Cast, Settings)))
			{
				Reset();
				return;
			}
			EndCast(Settings, Now);
		}
	}

	void FGiftView::Begin(const FPDGiftCast& Cast)
	{
		Reset();
		if (Cast.Origin.ContainsNaN() || Cast.Aim.ContainsNaN() || not FMath::IsFinite(Cast.StartSeconds) ||
			PDMergeGifts::Direction(Cast).IsNearlyZero())
		{
			return;
		}
		M_Cast = Cast;
		M_Phase = EPhase::Live;
	}

	void FGiftView::EndCast(const FPDMergeSettings& Settings, const double Now)
	{
		const double Due = IsWire() ? PDMergeGifts::Expiry(M_Cast, Settings) : PDMergeGifts::Arms(M_Cast, Settings);
		const double Window = IsWire() ? QuietExpirySeconds : LateSeconds;
		if (not bM_LiveEntitled || Now < Due - StampTolerance || Now > Due + Window)
		{
			Reset();
			return;
		}
		M_EventSeconds = Due;
		M_Phase = IsWire() ? EPhase::QuietExpiry : EPhase::Released;
	}

	bool FGiftView::IsGroundEntitled(const APDVehicle& Host) const
	{
		return IsGroundShown(Host, IsSpring() ? M_SpringPoint : M_Cast.Aim);
	}

	void FGiftView::Update(APDVehicle& Host, const FTimeline& Timeline, const FPDMergeSettings& Settings,
	                      const double Now, const bool bHostShown)
	{
		if (M_Phase == EPhase::None)
		{
			return;
		}
		if (not bHostShown || not IsGroundEntitled(Host))
		{
			Conceal(Settings, Now);
			return;
		}
		if (M_Phase == EPhase::Live && IsWire() && Now >= PDMergeGifts::Expiry(M_Cast, Settings))
		{
			EndCast(Settings, Now);
		}
		if (M_Phase == EPhase::Live)
		{
			const bool bLive = IsWire() ? Timeline.HasWire(Now, Settings) : Timeline.HasFan(Now, Settings);
			if (not bLive)
			{
				// A guest may receive the authorised clear a tick after the warning ends.
				if (IsWire() ? Now >= M_Cast.StartSeconds : Now >= PDMergeGifts::Arms(M_Cast, Settings) + LateSeconds)
				{
					Reset();
				}
				else if (UStaticMeshComponent* const Mesh = M_Mesh.Get())
				{
					Mesh->SetVisibility(false);
				}
				return;
			}
			bM_LiveEntitled = true;
		}
		else if (not IsAftermathActive(Now))
		{
			// A projected clear can lead the local deadline by rounding a millisecond.
			if (M_Phase != EPhase::None && Now < M_EventSeconds)
			{
				if (UStaticMeshComponent* const Mesh = M_Mesh.Get())
				{
					Mesh->SetVisibility(false);
				}
				return;
			}
			Reset();
			return;
		}
		Mount(Host, Settings);
		if (UStaticMeshComponent* const Mesh = M_Mesh.Get())
		{
			ApplyClock(*Mesh, Now);
			Mesh->SetVisibility(true);
		}
	}

	bool FGiftView::IsAftermathActive(const double Now) const
	{
		const double Age = Now - M_EventSeconds;
		if (Age < 0.0)
		{
			return false;
		}
		if (M_Phase == EPhase::QuietExpiry)
		{
			return Age < QuietExpirySeconds;
		}
		return M_Phase == EPhase::Released && Age < ResidueSeconds &&
			(IsWire() || 1.0 - FMath::SmoothStep(FanFadeStart, ResidueSeconds, Age) >= FanMinimumCoverage);
	}

	void FGiftView::Spring(APDVehicle& Host, const FTimeline& Timeline, const FPDMergeSettings& Settings, const bool bShown)
	{
		if (not bShown)
		{
			Reset();
			return;
		}
		if (M_Cast.Serial != Timeline.State.Cast.Serial)
		{
			Begin(Timeline.State.Cast);
		}
		if (M_Phase != EPhase::Live || not Fit(Host, Settings))
		{
			return;
		}
		M_Phase = EPhase::Released;
		M_EventSeconds = Timeline.SpringTime;
		M_SpringPoint = Timeline.SpringPoint;
		FitSpring(Host, M_SpringPoint);
		if (UStaticMeshComponent* const Mesh = M_Mesh.Get())
		{
			ApplyFit(*Mesh, Settings);
		}
		Update(Host, Timeline, Settings, M_EventSeconds, true);
	}

	void FGiftView::RemoveMesh()
	{
		if (UStaticMeshComponent* const Mesh = M_Mesh.Get())
		{
			Mesh->SetVisibility(false);
			Mesh->DestroyComponent();
		}
		M_Mesh.Reset();
	}

	void FGiftView::Reset()
	{
		RemoveMesh();
		*this = {};
	}

	void FGiftView::Conceal(const FPDMergeSettings& Settings, const double Now)
	{
		const double Due = IsWire() ? PDMergeGifts::Expiry(M_Cast, Settings) : PDMergeGifts::Arms(M_Cast, Settings);
		if (M_Phase != EPhase::Live || Now >= Due)
		{
			Reset();
			return;
		}
		RemoveMesh();
		bM_LiveEntitled = false;
	}

	bool FGiftView::Fit(const APDVehicle& Host, const FPDMergeSettings& Settings)
	{
		if (bM_HasFit)
		{
			return true;
		}
		const FLinearColor Extent = Dimensions(Settings, IsWire());
		if (not FMath::IsFinite(Extent.R) || not FMath::IsFinite(Extent.G) || not FMath::IsFinite(Extent.B) ||
			not FMath::IsFinite(Extent.A) || Extent.R <= 0.f || Extent.G <= 0.f || Extent.B <= 0.f)
		{
			return false;
		}
		FVector Origin = IsWire() ? M_Cast.Aim : M_Cast.Origin;
		Origin.Z = GroundHeight(Host, Origin).Get(Origin.Z);
		M_FrozenTransform = FTransform(PDMergeGifts::Direction(M_Cast).Rotation(), Origin);
		if (IsWire())
		{
			const double Step = Settings.WireLengthCm * 0.25;
			M_GroundA = FLinearColor(GroundOffset(Host, M_FrozenTransform, 0, -2 * Step),
			                        GroundOffset(Host, M_FrozenTransform, 0, -Step), 0,
			                        GroundOffset(Host, M_FrozenTransform, 0, Step));
			M_GroundB.R = GroundOffset(Host, M_FrozenTransform, 0, 2 * Step);
		}
		else
		{
			const FLinearColor Near = FanRing(Host, M_FrozenTransform, Settings.RangeCm * 0.5, Extent.G);
			M_GroundA = FLinearColor(0, Near.R, Near.G, Near.B);
			M_GroundB = FanRing(Host, M_FrozenTransform, Settings.RangeCm, Extent.G);
		}
		bM_HasFit = true;
		return true;
	}

	void FGiftView::FitSpring(const APDVehicle& Host, const FVector& Point)
	{
		const FVector Local = M_FrozenTransform.InverseTransformPositionNoScale(Point);
		M_Crossing = FLinearColor(Local.X, -Local.Y, Local.Z, 0);
		M_SpringGrade = FLinearColor(SpringGrade(Host, Point, M_FrozenTransform.GetUnitAxis(EAxis::X)),
		                             SpringGrade(Host, Point, -M_FrozenTransform.GetUnitAxis(EAxis::Y)), 0, 0);
	}

	void FGiftView::Mount(APDVehicle& Host, const FPDMergeSettings& Settings)
	{
		if (M_Mesh.IsValid() || bM_MountFailed || not Fit(Host, Settings))
		{
			return;
		}
		UStaticMesh* const Asset = LoadObject<UStaticMesh>(nullptr, IsWire() ? ForkedStakesPath : TornRidgesPath, nullptr, LOAD_NoWarn);
		bM_MountFailed = not IsValid(Asset) || not HasApprovedSlots(*Asset, IsWire());
		if (bM_MountFailed)
		{
			return;
		}
		UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(&Host, NAME_None, RF_Transient);
		ConfigurePrimitive(*Mesh);
		Mesh->SetAbsolute(true, true, true);
		Mesh->SetCastShadow(true);
		Mesh->bCastHiddenShadow = false;
		Mesh->SetVisibility(false);
		Mesh->SetWorldTransform(M_FrozenTransform);
		Mesh->SetStaticMesh(Asset);
		for (int32 Index = 0; Index < Asset->GetStaticMaterials().Num(); ++Index)
		{
			if (not IsValid(Mesh->CreateDynamicMaterialInstance(Index)))
			{
				Mesh->DestroyComponent();
				bM_MountFailed = true;
				return;
			}
		}
		ApplyFit(*Mesh, Settings);
		Mesh->RegisterComponent();
		if (not Mesh->IsRegistered())
		{
			Mesh->DestroyComponent();
			bM_MountFailed = true;
			return;
		}
		M_Mesh = Mesh;
	}

	void FGiftView::ApplyFit(UStaticMeshComponent& Mesh, const FPDMergeSettings& Settings) const
	{
		for (int32 Index = 0; Index < Mesh.GetNumMaterials(); ++Index)
		{
			if (UMaterialInstanceDynamic* const Material = Cast<UMaterialInstanceDynamic>(Mesh.GetMaterial(Index)))
			{
				Material->SetVectorParameterValue(DimensionsParameter, Dimensions(Settings, IsWire()));
				Material->SetVectorParameterValue(GroundAParameter, M_GroundA);
				Material->SetVectorParameterValue(GroundBParameter, M_GroundB);
				Material->SetVectorParameterValue(CrossingParameter, M_Crossing);
				Material->SetVectorParameterValue(GradeParameter, M_SpringGrade);
			}
		}
	}

	void FGiftView::ApplyClock(UStaticMeshComponent& Mesh, const double Now) const
	{
		const float Age = static_cast<float>(Now - M_Cast.StartSeconds);
		const float EventAge = M_Phase == EPhase::Live ? 0.f : static_cast<float>(Now - M_EventSeconds);
		for (int32 Index = 0; Index < Mesh.GetNumMaterials(); ++Index)
		{
			if (UMaterialInstanceDynamic* const Material = Cast<UMaterialInstanceDynamic>(Mesh.GetMaterial(Index)))
			{
				Material->SetScalarParameterValue(AgeParameter, Age);
				Material->SetScalarParameterValue(EventAgeParameter, EventAge);
				Material->SetScalarParameterValue(PhaseParameter, static_cast<float>(M_Phase));
			}
		}
	}

#if RTS_WITH_MAP_TESTS
	bool FGiftView::ReadFrame(APDVehicle& Host, FGiftFrame& Out) const
	{
		Out = {};
		UStaticMeshComponent* const Mesh = M_Mesh.Get();
		if (not IsValid(Mesh) || not Mesh->IsRegistered() || not Mesh->IsVisible() || Mesh->bHiddenInGame || not IsShown(Host) ||
			not Host.IsUnitAlive() || Host.GetIsLyingDead() || not IsGroundEntitled(Host))
		{
			return false;
		}
		const UStaticMesh* const Asset = Mesh->GetStaticMesh();
		if (not IsValid(Asset) || Asset->GetPathName() != (IsWire() ? ForkedStakesPath : TornRidgesPath) ||
			Mesh->GetNumMaterials() != (IsWire() ? 2 : 1))
		{
			return false;
		}
		FGiftFrame Frame;
		Frame.Mesh = Mesh;
		Frame.Serial = M_Cast.Serial;
		for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
		{
			const UMaterialInstanceDynamic* const Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Index));
			float Phase = -1.f;
			float Age = 0.f;
			float EventAge = 0.f;
			if (not IsValid(Material) || Material->Parent != Asset->GetMaterial(Index) ||
				not Material->GetScalarParameterValue(FMaterialParameterInfo(PhaseParameter), Phase) ||
				not Material->GetScalarParameterValue(FMaterialParameterInfo(AgeParameter), Age) ||
				not Material->GetScalarParameterValue(FMaterialParameterInfo(EventAgeParameter), EventAge) ||
				Phase != static_cast<int32>(M_Phase) || not FMath::IsFinite(Age) || not FMath::IsFinite(EventAge) ||
				(Index > 0 && (Age != Frame.Age || EventAge != Frame.EventAge)))
			{
				return false;
			}
			Frame.Age = Age;
			Frame.EventAge = EventAge;
			Frame.Phase = static_cast<int32>(Phase);
		}
		Out = Frame;
		return true;
	}
#endif
}
