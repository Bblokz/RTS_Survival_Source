#include "RTSNetSmokeSubsystem.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "Engine/World.h"
#include "RTSNetSmokeGateProbes.h"

void URTSNetSmokeSubsystem::MirrorDeployment(AActor& Truck, const int32 Before, const int32 After)
{
	if (not M_ClientGateWatch)
	{
		return;
	}
	for (auto& Entry : M_ClientGateWatch->NomadicStatusAtBegin)
	{
		if (Entry.Key.Get() == &Truck)
		{
			M_ClientGateWatch->LocalDeploymentChanges += int32(Entry.Value != Before);
			Entry.Value = After;
			return;
		}
	}
}

namespace RTSMagazineAudit
{
	int32 Mirror(int32& Last, const int32 Before, const int32 Replicated)
	{
		const int32 Unexplained = FMath::Max(0, Last - Before);
		Last = Replicated;
		return Unexplained;
	}
}

void URTSNetSmokeSubsystem::SampleMagazine(const UWeaponState& Weapon, const int32 Index, const int32 NewBaseline)
{
	const int32 Current = Weapon.GetCurrentMagCapacity();
	const int32 Last = M_LastMagOfWeapon[Index];
	M_Shots += RTSMagazineAudit::Mirror(M_LastMagOfWeapon[Index], Current, NewBaseline);
	if (Current < Last && GetWorld()->GetNetMode() == NM_Client)
	{
		UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE LOCAL_MAG_DROP weapon=%d before=%d after=%d path=%s"),
			Index, Last, Current, *Weapon.GetPathName());
	}
}

void URTSNetSmokeSubsystem::MirrorMagazine(const UWeaponState& Weapon, const int32 Amount, const uint32 Revision)
{
	const int32* Index = M_KnownWeapons.Find(FObjectKey(&Weapon));
	if (not Index)
	{
		return;
	}
	// Charge any local loss before advancing the baseline by this exact replicated write.
	const int32 Before = Weapon.GetCurrentMagCapacity();
	SampleMagazine(Weapon, *Index, Amount);
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE MAG_MIRROR weapon=%d revision=%u before=%d after=%d"),
		*Index, Revision, Before, Amount);
}
#endif

#if RTS_WITH_MAP_TESTS && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMagazineAuditTest, "RTS.Net.Owner.MagazineAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRTSMagazineAuditTest::RunTest(const FString&)
{
	int32 Last = 30;
	TestEqual(TEXT("host shot"), RTSMagazineAudit::Mirror(Last, 30, 29), 0);
	TestEqual(TEXT("client shot before host reload"), RTSMagazineAudit::Mirror(Last, 28, 30), 1);
	TestEqual(TEXT("reload establishes next baseline"), Last, 30);
	TestEqual(TEXT("client burst before host burst"), RTSMagazineAudit::Mirror(Last, 27, 24), 3);
	TestEqual(TEXT("no duplicate counting"), RTSMagazineAudit::Mirror(Last, 24, 23), 0);
	return true;
}
#endif
