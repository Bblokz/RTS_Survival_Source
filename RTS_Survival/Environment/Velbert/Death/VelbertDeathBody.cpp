// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDeathBody.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "Components/BoxComponent.h"
#include "Components/MeshComponent.h"
#include "EngineUtils.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGround.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathOrganism.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTerrainProbe.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "VelbertDeathTuning.h"

namespace VelbertDeathBodyNumbers
{
	// A kneeling man's lowest flame meets the ground before the target, so the target starts deeper and has a low rim.
	// Measured on Ger_Warschau, see WarsawPurpleDeath.md.
	constexpr float TargetDepthCm = 20.f;
	constexpr float RimReachCm = 90.f;
	constexpr float RimOverGroundCm = 10.f;
	// Lower ground than this under the target is a shell hole.
	constexpr float DeepestSinkCm = 100.f;
	constexpr int32 GroundPoints = 12;
	const FName RimName(TEXT("VelbertRim"));
}

namespace VelbertDeathBody
{
	namespace
	{
		FPurpleDeathTerrainProbe MakeProbe(UWorld& World, const AActor* Ignored)
		{
			FPurpleDeathTerrainProbe Probe;
			Probe.SetWorld(&World);
			if (IsValid(Ignored))
			{
				Probe.Ignore(*Ignored);
			}
			return Probe;
		}

		void AddRim(APurpleDeathTarget& Target, const UBoxComponent& Box, const float BottomCm, const float TopCm)
		{
			using namespace VelbertDeathBodyNumbers;
			const URTSComponent* const Unit = Target.FindComponentByClass<URTSComponent>();
			if (not IsValid(Unit))
			{
				return;
			}
			const float HalfHeight = (TopCm - BottomCm) / 2.f;
			const float HalfWidth = Box.GetUnscaledBoxExtent().X + RimReachCm;
			UBoxComponent* const Rim = NewObject<UBoxComponent>(&Target, RimName, RF_Transient);
			Rim->SetBoxExtent(FVector(HalfWidth, HalfWidth, HalfHeight), false);
			Rim->SetCanEverAffectNavigation(false);
			FRTS_CollisionSetup::SetupArmorMeshCollision(Rim, Unit->GetOwningPlayer());
			Rim->SetGenerateOverlapEvents(false);
			Rim->SetupAttachment(Target.GetRootComponent());
			Rim->SetRelativeLocation(FVector(0.f, 0.f, BottomCm + HalfHeight - Target.GetActorLocation().Z));
			Rim->RegisterComponent();
		}

		void SinkTarget(UWorld& World, APurpleDeathTarget& Target, const AActor* Ignored)
		{
			using namespace VelbertDeathBodyNumbers;
			const UBoxComponent* const Box = Cast<UBoxComponent>(Target.GetRootComponent());
			if (not IsValid(Box))
			{
				return;
			}
			const FPurpleDeathTerrainProbe Probe = MakeProbe(World, Ignored);
			const FVector Extent = Box->GetUnscaledBoxExtent();
			const FVector Middle = Target.GetActorLocation();
			const float Level = Middle.Z - Extent.Z;
			float Lowest = Level;
			for (int32 Point = 0; Point < GroundPoints; ++Point)
			{
				const float Angle = UE_TWO_PI * Point / GroundPoints;
				const FVector OnEdge = FVector(Middle.X, Middle.Y, Level) +
					FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Extent.X;
				const float Ground = Probe.GetGroundAt(OnEdge);
				Lowest = Ground > Level - DeepestSinkCm ? FMath::Min(Lowest, Ground) : Lowest;
			}
			Target.SetActorLocation(FVector(Middle.X, Middle.Y, Lowest - TargetDepthCm + Extent.Z));
			AddRim(Target, *Box, Lowest - TargetDepthCm, Level + RimOverGroundCm);
		}
	}

	FVector FindGround(UWorld& World, const FVector& Location, const AActor* Ignored)
	{
		return FVector(Location.X, Location.Y, MakeProbe(World, Ignored).GetStreetLevel(Location));
	}

	void ReplaceNest(UWorld& World, const FName GrowthId, const UVelbertDeathTuning& Tuning, const AActor* Ignored)
	{
		const UPurpleDeathGrowthSubsystem* const Growth = World.GetSubsystem<UPurpleDeathGrowthSubsystem>();
		const FPurpleDeathBody* const Body = IsValid(Growth) ? Growth->FindBody(GrowthId) : nullptr;
		if (Body == nullptr)
		{
			return;
		}
		// The funnel, its light and its nav blocker; the growth code runs on without them.
		if (Body->Organism.IsValid())
		{
			(void)Body->Organism->Destroy();
		}
		APurpleDeathTarget* const Target = Body->Target.Get();
		if (not IsValid(Target))
		{
			return;
		}
		Target->SetHealth(UPurpleDeathGrowthSettings::HitsToHealth(Tuning.BloomHits), 1.f);
		Target->SetFlameDamageMultiplier(Tuning.FlameDamageFactor);
		// Flame soldiers would take cover at the very body they burn, and fire past it.
		Target->Tags.AddUnique(RTSCoverFinderConstants::NoCoverActorTag);
		SinkTarget(World, *Target, Ignored);
	}

	void DimCover(UWorld& World, const UVelbertDeathTuning& Tuning)
	{
		const TPair<FName, float> Values[] = {
			{TEXT("GlowStrength"), Tuning.CoverGlow}, {TEXT("ShadeLift"), Tuning.CoverShadeLight},
			{TEXT("Lift"), Tuning.CoverBrightness}};
		for (TActorIterator<APurpleDeathGround> Cover(&World); Cover; ++Cover)
		{
			Cover->ForEachComponent<UMeshComponent>(false, [&Values](const UMeshComponent* Mesh)
			{
				UMaterialInstanceDynamic* const Skin = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
				if (not IsValid(Skin))
				{
					return;
				}
				for (const TPair<FName, float>& Value : Values)
				{
					Skin->SetScalarParameterValue(Value.Key, Value.Value);
				}
			});
		}
	}
}
