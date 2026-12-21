#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "EnemyRunwaySortieBase.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

bool FCoopEnemyPolicy::GetIsAircraftClassLoaded(AEnemyRunwaySortieBase& Base, FCoopScriptJob& Job)
{
	// The aircraft class is a soft reference: it streams in as in single player while the job waits.
	constexpr int64 LoadRetryMs = 500;
	const TSoftClassPtr<AAircraftMaster> PlaneClass = Base.M_StrafeSettings.AircraftClasses[0];
	if (PlaneClass.IsValid())
	{
		return true;
	}
	const TSharedPtr<FStreamableHandle>& Handle = Base.M_AircraftClassLoadHandle;
	if (Handle.IsValid() && Handle->HasLoadCompleted())
	{
		M_Map.Fault(Job.Spec.Id, TEXT("Aircraft class did not load"));
		Job.Retry = M_Now + LoadRetryMs;
		return false;
	}
	if (not Handle.IsValid())
	{
		Base.M_AircraftClassLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			PlaneClass.ToSoftObjectPath());
	}
	Job.Retry = M_Now + LoadRetryMs;
	return false;
}

void FCoopEnemyPolicy::Sortie(FCoopScriptJob& Job)
{
	constexpr int64 GapMs = 6000;
	auto* Base = M_Map.Runway.Get();
	if (not IsValid(Base) || (M_LastPlane >= 0 && M_Now - M_LastPlane < GapMs) || Job.Reserved.IsEmpty())
	{
		return;
	}
	if (not bM_Filmed && M_Map.RunwayFree && M_Now < M_Map.RunwayFree())
	{
		return;
	}
	Base->M_Difficulty = Difficulty();
	if (not Base->GetAreSortiesAllowed())
	{
		// The players destroyed the airstrip: as in single player, no more sorties. A game event, not a fault.
		UE_LOG(LogTemp, Display, TEXT("COOP_ENEMY %s airstrip gone (%s), sorties end"), *Job.Spec.Id.ToString(),
			*GetNameSafe(Base->SortiesOnlyWhileAlive.Get()));
		StopSource(Job.Spec.Id, Job.Occurrence);
		return;
	}
	if (not Base->TryCopyStrafeTemplate()
		|| Base->M_StrafeSettings.AircraftClasses.IsEmpty() || Base->M_StrafeSettings.AircraftClasses[0].IsNull())
	{
		M_Map.Fault(Job.Spec.Id,TEXT("Runway unavailable"));
		Job.Retry = M_Now + GapMs;
		return;
	}
	if (not GetIsAircraftClassLoaded(*Base, Job))
	{
		return;
	}
	const uint64 Key = Job.Reserved[0];
	const auto RouteData = Base->BuildTakeOffRoute();
	Base->M_AircraftClass = Base->M_StrafeSettings.AircraftClasses[0].Get();
	auto* Plane = Cast<AAircraftMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*Base->GetWorld(),
		Base->M_AircraftClass.Get(),FTransform(RouteData.RollStart),CoopEnemy::Soviet));
	if (not IsValid(Plane))
	{
		Job.Retry = M_Now + GapMs;
		return;
	}
	Plane->SpawnDefaultController();
	Plane->SetUnitSelectable(false);
	if (not Plane->StartRunwayTakeOff(RouteData))
	{
		Plane->Destroy();
		Job.Retry = M_Now + GapMs;
		return;
	}
	Delivered(Job.Spec.Id,Key,Plane);
	Job.Flying.Add(Key);
	M_LastPlane = M_Now;
	Plane->OnRunwayTakeOffCompleted.AddUObject(Base,&AEnemyRunwaySortieBase::HandleAircraftAirborne);
	if (not bM_Filmed)
	{
		bM_Filmed = true;
		constexpr double RemainingCm = 6000;
		constexpr double Milliseconds = 1000;
		const FVector Roll = RouteData.LiftOff - RouteData.RollStart;
		const double Speed = Plane->GetMaxMoveSpeedForTests() * FMath::Clamp(RouteData.Tuning.LiftOffSpeedFraction,.1f,1.f);
		if (Speed <= UE_SMALL_NUMBER || Roll.Size2D() <= UE_SMALL_NUMBER)
		{
			M_Map.Fault(Job.Spec.Id,TEXT("Invalid runway trajectory"));
			return;
		}
		const double Fraction = FMath::Max(0.,1. - RemainingCm / Roll.Size2D());
		const double Seconds = 2. * Roll.Size() * FMath::Sqrt(Fraction) / Speed;
		M_Map.RequestFilm(*Plane,RouteData,M_Now + FMath::RoundToInt64(Seconds * Milliseconds));
	}
}

FVector FCoopEnemyPolicy::AircraftTarget(AActor* Unit) const
{
	const auto* Claim = M_Claims.Find(Unit);
	if (not Claim || not M_Pressure.Alive)
	{
		return M_Map.Home.GetLocation();
	}
	return M_Map.HQ(M_Pressure.Alive == CoopEnemy::Both ? Claim->Charge.Owner : M_Pressure.Alive);
}
