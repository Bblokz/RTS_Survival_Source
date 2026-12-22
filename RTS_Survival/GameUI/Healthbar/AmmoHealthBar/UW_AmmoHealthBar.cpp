#include "UW_AmmoHealthBar.h"
#include "RTSNetAmmoBar.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"

#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

// -------------------- Public API --------------------

void UW_AmmoHealthBar::SetTrackedWeapon(UWeaponState* WeaponToTrack, AActor* DisplayActor)
{
	UnbindFromCurrentWeapon();

	M_TrackedWeapon = WeaponToTrack;
	M_DisplayActor = DisplayActor;

	if (not GetIsValidTrackedWeapon(TEXT("SetTrackedWeapon")))
	{
		return;
	}

	BindMagazine();

	if (M_DMI_AmmoIcon != nullptr)
	{
		// If we already have a DMI, push initial values now
		ApplyInitialDMIParamsFromWeapon();
	}

	Debug(TEXT("SetTrackedWeapon: bound and initialized"), FColor::Green);
}

void UW_AmmoHealthBar::ConfigureAmmoIcon(UMaterialInterface* AmmoIconMaterial, float VerticalSliceUVRatio)
{
	// Avoid magic numbers: keep a local default value here.
	constexpr float DefaultUVRatio = 0.33f;

	if (FMath::IsNearlyZero(VerticalSliceUVRatio) || VerticalSliceUVRatio < 0.f)
	{
		RTSFunctionLibrary::ReportError(TEXT("Invalid UVRatio supplied; falling back to default."));
		VerticalSliceUVRatio = DefaultUVRatio;
	}
	M_VerticalSliceUVRatio = VerticalSliceUVRatio;

	if (not GetIsValidAmmoIcon(TEXT("ConfigureAmmoIcon")))
	{
		return;
	}
	if (not IsValid(AmmoIconMaterial))
	{
		ReportError(TEXT("Invalid AmmoIconMaterial provided to ConfigureAmmoIcon"));
		return;
	}

	// Create/update the DMI and apply static params
	M_DMI_AmmoIcon = UMaterialInstanceDynamic::Create(AmmoIconMaterial, this);
	AmmoIcon->SetBrushFromMaterial(M_DMI_AmmoIcon);

	SetDMIParam_VerticalUVRatio(M_VerticalSliceUVRatio);

	if (M_TrackedWeapon != nullptr)
	{
		// If we already know the weapon, initialize capacity/current amounts now
		ApplyInitialDMIParamsFromWeapon();
	}
	NetCopy_ShowReceived();
	Debug(TEXT("ConfigureAmmoIcon: DMI created and parameters applied"), FColor::Green);
}

// -------------------- Blueprint init --------------------

void UW_AmmoHealthBar::InitAmmoHealthBar(FHealthBarDMIAmmoParameter AmmoDMIParams)
{
	M_AmmoDMIParams = AmmoDMIParams;
}

// -------------------- UUserWidget lifecycle --------------------

void UW_AmmoHealthBar::NativeConstruct()
{
	Super::NativeConstruct();

	if (M_TrackedWeapon != nullptr && not M_MagConsumedHandle.IsValid())
	{
		BindMagazine();
	}
}

void UW_AmmoHealthBar::NativeDestruct()
{
	// S6 hides screen widgets while fog registration is pending. Slate removal is temporary.
	// AddUObject is weak and SetTrackedWeapon still detaches the old weapon on reassignment.
	if (not FRTSStartGate::Matches || not FRTSStartGate::Marked(GetWorld()))
	{
		UnbindFromCurrentWeapon();
	}

	Super::NativeDestruct();
}

// -------------------- Validation helpers --------------------

bool UW_AmmoHealthBar::GetIsValidTrackedWeapon(const TCHAR* CallingFunction) const
{
	if (IsValid(M_TrackedWeapon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_TrackedWeapon"), CallingFunction, this);
	return false;
}

bool UW_AmmoHealthBar::GetIsValidAmmoIcon(const TCHAR* CallingFunction) const
{
	if (IsValid(AmmoIcon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("AmmoIcon"), CallingFunction, this);
	return false;
}

bool UW_AmmoHealthBar::GetIsValidAmmoDMI(const TCHAR* CallingFunction) const
{
	if (IsValid(M_DMI_AmmoIcon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_DMI_AmmoIcon"), CallingFunction, this);
	return false;
}

// -------------------- Internal helpers --------------------

void UW_AmmoHealthBar::ApplyInitialDMIParamsFromWeapon()
{
	if (not GetIsValidAmmoDMI(TEXT("ApplyInitialDMIParamsFromWeapon")))
	{
		return;
	}
	if (not GetIsValidTrackedWeapon(TEXT("ApplyInitialDMIParamsFromWeapon")))
	{
		return;
	}

	const int32 MagCapacity = M_TrackedWeapon->GetRawWeaponData().MagCapacity;
	SetDMIParam_MaxCapacity(MagCapacity);
	SetDMIParam_CurrentMagAmount(MagCapacity);
	SetDMIParam_VerticalUVRatio(M_VerticalSliceUVRatio);
}

void UW_AmmoHealthBar::UnbindFromCurrentWeapon()
{
	if (M_MagConsumedHandle.IsValid() && GetIsValidTrackedWeapon(TEXT("UnbindFromCurrentWeapon")))
	{
		M_TrackedWeapon->OnMagConsumed.Remove(M_MagConsumedHandle);
	}
	M_MagConsumedHandle.Reset();
	M_DisplayActor.Reset();
	M_TrackedWeapon = nullptr;
}

// -------------------- Delegate sink --------------------

void UW_AmmoHealthBar::OnMagConsumed(const int32 BulletsLeft)
{
	SetDMIParam_CurrentMagAmount(BulletsLeft);
}

void UW_AmmoHealthBar::BindMagazine()
{
	if (not GetIsValidTrackedWeapon(TEXT("BindMagazine")))
	{
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		// A copy never spends its own rounds. The host tells what its bar shows, see RTSNetAmmoBar.
		return;
	}
	M_MagConsumedHandle = M_TrackedWeapon->OnMagConsumed.AddUObject(this, &UW_AmmoHealthBar::OnMagConsumed);
}

bool UW_AmmoHealthBar::GetShownMagazine(int32& OutRounds, int32& OutCapacity) const
{
	OutRounds = M_ShownRounds;
	OutCapacity = M_ShownCapacity;
	return M_ShownRounds >= 0 && M_ShownCapacity > 0;
}

bool UW_AmmoHealthBar::NetCopy_ShowMagazine(const int32 Rounds, const int32 Capacity)
{
	if (M_DMI_AmmoIcon == nullptr)
	{
		// ConfigureAmmoIcon asks for the count again once there is an icon.
		return false;
	}
	SetDMIParam_MaxCapacity(Capacity);
	SetDMIParam_CurrentMagAmount(Rounds);
	return true;
}

void UW_AmmoHealthBar::NetCopy_ShowReceived()
{
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		RTSNetAmmoBar::Ready(*this, GetDisplayActor());
	}
}

const AActor* UW_AmmoHealthBar::GetDisplayActor() const
{
	return M_DisplayActor.Get();
}

// -------------------- DMI setters --------------------

void UW_AmmoHealthBar::SetDMIParam_MaxCapacity(const int32 MaxMagCapacity)
{
	if (not GetIsValidAmmoDMI(TEXT("SetDMIParam_MaxCapacity")))
	{
		return;
	}
	M_DMI_AmmoIcon->SetScalarParameterValue(M_AmmoDMIParams.MaxMagCapacity, MaxMagCapacity);
	M_ShownCapacity = MaxMagCapacity;
}

void UW_AmmoHealthBar::SetDMIParam_CurrentMagAmount(const int32 CurrentAmount)
{
	if (not GetIsValidAmmoDMI(TEXT("SetDMIParam_CurrentMagAmount")))
	{
		return;
	}
	M_DMI_AmmoIcon->SetScalarParameterValue(M_AmmoDMIParams.CurrentMagAmount, CurrentAmount);
	M_ShownRounds = CurrentAmount;
}

void UW_AmmoHealthBar::SetDMIParam_VerticalUVRatio(const float Ratio) const
{
	if (not GetIsValidAmmoDMI(TEXT("SetDMIParam_VerticalUVRatio")))
	{
		return;
	}
	M_DMI_AmmoIcon->SetScalarParameterValue(M_AmmoDMIParams.VerticalSliceUVRatio, Ratio);
}

// -------------------- Logging --------------------

void UW_AmmoHealthBar::ReportError(const FString& ErrorMessage) const
{
	const FString OwnerName = IsValid(GetOuter()) ? GetOuter()->GetName() : TEXT("Unknown Owner");
	RTSFunctionLibrary::ReportError(ErrorMessage + TEXT("\n")
		+ TEXT(" On W_AmmoHealthBar: ") + GetName()
		+ TEXT("\nWith owner: ") + OwnerName);
}

void UW_AmmoHealthBar::Debug(const FString& DebugMessage, const FColor Color) const
{
	if constexpr (DeveloperSettings::Debugging::GAmmoTracking_Compile_DebugSymbols)
	{
		const FString OwnerName = IsValid(GetOuter()) ? GetOuter()->GetName() : TEXT("Unknown Owner");
		const FString WeaponName = GetNameSafe(M_TrackedWeapon);
		RTSFunctionLibrary::PrintString(DebugMessage + TEXT("\n") + OwnerName + TEXT("\n") + WeaponName, Color);
	}
}
