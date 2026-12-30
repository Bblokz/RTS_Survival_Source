#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeGiftsContinuity.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillTurret.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDContactWeaponComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDMergeGiftContinuity, Log, All);

namespace PDMergeGiftsTests::ContinuityPrivate
{
	struct FNativeSnapshot
	{
		TWeakObjectPtr<UCommandData> CommandData;
		TWeakObjectPtr<UObject> Mount;
		TWeakObjectPtr<UWeaponState> Weapon;
		TWeakObjectPtr<AActor> CommandTarget;
		TWeakObjectPtr<AActor> WeaponTarget;
		uint64 Serial = 0;
		EAbilityID Ability = EAbilityID::IdIdle;
		int32 Magazine = 0;
		float ReloadProgress = 0.0f;
		float ReloadSecondsLeft = 0.0f;
		bool bReloading = false;
		bool bBraced = false;
		bool bHasQuillOrder = false;
		bool bHadLiveTarget = false;
	};

	template <typename TMount>
	const TCHAR* ReadMountedWeapon(TMount* Mount, FNativeSnapshot& Snapshot)
	{
		if (not IsValid(Mount))
		{
			return TEXT("missing native drill or quill mount");
		}
		const TArray<UWeaponState*> Weapons = Mount->GetWeapons();
		if (Weapons.Num() != 1 || not IsValid(Weapons[0]))
		{
			return TEXT("expected one initialized native weapon");
		}
		const UWeaponState& Weapon = *Weapons[0];
		AActor* const Target = Mount->GetCurrentTargetActor();
		Snapshot.Mount = Mount;
		Snapshot.Weapon = Weapons[0];
		Snapshot.WeaponTarget = Target;
		Snapshot.bHadLiveTarget = IsValid(Target) && Target->IsUnitAlive();
		Snapshot.Magazine = Weapon.GetCurrentMagCapacity();
		Snapshot.bReloading = Weapon.GetIsReloading();
		Snapshot.ReloadProgress = Weapon.GetReloadProgress();
		Snapshot.ReloadSecondsLeft = Weapon.GetReloadSecondsLeft();
		return nullptr;
	}

	const TCHAR* ReadNativeSnapshot(AActor* Host, FNativeSnapshot& Snapshot)
	{
		if (not IsValid(Host) || Host->IsActorBeingDestroyed() || not Host->IsUnitAlive())
		{
			return TEXT("host lost");
		}
		if (not Host->HasAuthority() || FRTSNetRole::GetIsConnectedClient(Host->GetWorld()))
		{
			return TEXT("host is not authoritative");
		}
		APDVehicle* const Vehicle = Cast<APDVehicle>(Host);
		if (not IsValid(Vehicle))
		{
			return TEXT("unsupported host");
		}
		UCommandData* const Data = Vehicle->GetIsValidCommandData();
		if (not IsValid(Data))
		{
			return TEXT("missing host command data");
		}
		Snapshot.CommandData = Data;
		Snapshot.Serial = Data->GetCurrentCommandExecutionSerial();
		Snapshot.Ability = Data->GetCurrentlyActiveCommandType();
		Snapshot.CommandTarget = Vehicle->GetActiveCommandTargetActor();
		if (const APDRam* RamHost = Cast<APDRam>(Host))
		{
			return ReadMountedWeapon(RamHost->GetContactWeapon(), Snapshot);
		}
		if (const APDQuillWalker* Walker = Cast<APDQuillWalker>(Host))
		{
			Snapshot.bBraced = Walker->GetIsBraced();
			APDQuillTurret* const Quill = Walker->GetQuillTurret();
			Snapshot.bHasQuillOrder = IsValid(Quill) && Quill->GetHasTargetOrGroundOrder();
			return ReadMountedWeapon(Quill, Snapshot);
		}
		return TEXT("unsupported host");
	}

	const TCHAR* FirstDivergence(const FNativeSnapshot& Before, const FNativeSnapshot& After)
	{
		if (not Before.Mount.HasSameIndexAndSerialNumber(After.Mount))
		{
			return TEXT("native mount changed");
		}
		if (not Before.Weapon.HasSameIndexAndSerialNumber(After.Weapon))
		{
			return TEXT("native weapon changed");
		}
		if (not Before.CommandData.HasSameIndexAndSerialNumber(After.CommandData) || Before.Serial != After.Serial ||
			Before.Ability != After.Ability)
		{
			return TEXT("host command execution changed");
		}
		if (not Before.CommandTarget.HasSameIndexAndSerialNumber(After.CommandTarget))
		{
			return TEXT("host command target changed");
		}
		if (not Before.WeaponTarget.HasSameIndexAndSerialNumber(After.WeaponTarget) ||
			Before.bHadLiveTarget != After.bHadLiveTarget || Before.bHasQuillOrder != After.bHasQuillOrder)
		{
			return TEXT("native weapon target changed");
		}
		if (Before.bBraced != After.bBraced)
		{
			return TEXT("Walker brace changed");
		}
		if (Before.Magazine != After.Magazine)
		{
			return TEXT("native magazine changed");
		}
		if (Before.bReloading != After.bReloading || Before.ReloadProgress != After.ReloadProgress ||
			Before.ReloadSecondsLeft != After.ReloadSecondsLeft)
		{
			return TEXT("native reload changed");
		}
		return nullptr;
	}
}

bool PDMergeGiftsTests::CheckContinuity(AActor& Host, TFunctionRef<bool()> Submit)
{
	using namespace ContinuityPrivate;
	const TWeakObjectPtr<AActor> HostIdentity(&Host);
	const FString HostName = GetNameSafe(HostIdentity.Get());
	FNativeSnapshot Before;
	FNativeSnapshot After;
	const TCHAR* Failure = ReadNativeSnapshot(HostIdentity.Get(), Before);
	const bool bAccepted = Submit();
	if (not Failure)
	{
		Failure = ReadNativeSnapshot(HostIdentity.Get(), After);
	}
	if (not Failure)
	{
		Failure = FirstDivergence(Before, After);
	}
	if (Failure || not bAccepted)
	{
		UE_LOG(LogPDMergeGiftContinuity, Warning, TEXT("%s host=%s liveTarget=%s accepted=%d command=%llu/%llu"),
			Failure ? Failure : TEXT("gift refused"), *HostName, Before.bHadLiveTarget ? TEXT("yes") : TEXT("no"),
			bAccepted, Before.Serial, After.Serial);
		return false;
	}
	UE_LOG(LogPDMergeGiftContinuity, Log, TEXT("Unchanged host=%s liveTarget=%s command=%llu"),
		*HostName, Before.bHadLiveTarget ? TEXT("yes") : TEXT("no"), Before.Serial);
	return true;
}
#endif
