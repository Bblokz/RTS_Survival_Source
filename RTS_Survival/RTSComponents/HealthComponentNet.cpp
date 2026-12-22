#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"

#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceInterface/ExperienceInterface.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"

void UHealthComponent::NetCopy_ApplyHealth(const float Points, const bool bMaximum)
{
	if (bMaximum)
	{
		M_NetMaxHealth = Points;
		TGuardValue<bool> Applying(bM_ApplyingNetHealth, true);
		SetMaxHealth(Points);
		if (M_NetHealthPoints.IsSet())
		{
			SetCurrentHealth(M_NetHealthPoints.GetValue());
		}
		return;
	}
	const bool bDropped = M_NetHealthPoints.IsSet() && Points < M_NetHealthPoints.GetValue();
	M_NetHealthPoints = Points;
	SetCurrentHealth(Points);
	if (bDropped)
	{
		OnUnitInCombat();
	}
}

void UShieldComponent::NetCopy_ApplyShield(const uint8 Share)
{
	if (Share == 0)
	{
		ClearShieldTimers();
		M_CurrentShields = 0.f;
		M_ShieldState = EShieldState::Inactive;
		UpdateShieldBarValues();
		DeactivateRuntimeShield();
		return;
	}
	if (not GetIsShieldActive())
	{
		if (not ResolveActivationSettings(FShieldActivationOverrides()) || not EnsureShieldMesh())
		{
			return;
		}
		EnsureShieldWidget();
		ApplyResolvedSettingsToShieldMesh();
		M_CurrentShields = M_MaxShields * Share / MAX_uint8;
		ActivateResolvedShield();
		return;
	}
	M_CurrentShields = M_MaxShields * Share / MAX_uint8;
	UpdateShieldBarValues();
}

bool URTSExperienceComp::NetCopy_ApplyLevel(const int32 Level)
{
	const bool bPromoted = bM_HasNetLevel && Level > GetCurrentLevel();
	M_UnitExperience.M_CurrentLevel = Level;
	bM_HasNetLevel = true;
	NetCopy_UpdateExperienceUI();
	if (bPromoted)
	{
		// Copies may never initialize the authority's M_Owner interface.
		AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(GetOwner());
		if (IsValid(Aircraft))
		{
			static_cast<IExperienceInterface*>(Aircraft)->OnUnitLevelUp(Level, GetVeterancyIconSet());
		}
		TryPlayVeterancyFX();
	}
	return bPromoted;
}
