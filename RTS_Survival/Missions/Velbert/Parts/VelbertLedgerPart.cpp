// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertLedgerPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertLedgerPrivate
{
	constexpr float ReadSeconds = 1.f;
	constexpr double CmPerMetre = 100.0;
}

void UVelbertLedgerPart::Hear(const FVelbertEvent& Event)
{
	if (Event.Type == EVelbertEventType::SalvoFired)
	{
		M_SinceSalvo = 0.f;
	}
}

void UVelbertLedgerPart::Step(const float Seconds)
{
#if !UE_BUILD_SHIPPING
	M_SinceSalvo += M_SinceSalvo >= 0.f ? Seconds : 0.f;
	M_UntilNext -= Seconds;
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (M_UntilNext > 0.f || not IsValid(Manager))
	{
		return;
	}
	M_UntilNext = VelbertLedgerPrivate::ReadSeconds;
	const TArray<AActor*> Living = SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer);
	NoteLosses(Living);
	NoteGains(Living);
#endif
}

void UVelbertLedgerPart::NoteLosses(const TArray<AActor*>& Living)
{
	for (auto It = M_Units.CreateIterator(); It; ++It)
	{
		if (not Living.Contains(It->Key.Get()))
		{
			LogLoss(It->Value);
			It.RemoveCurrent();
		}
	}
}

void UVelbertLedgerPart::NoteGains(const TArray<AActor*>& Living)
{
	for (AActor* const Unit : Living)
	{
		const bool bIsNew = not M_Units.Contains(Unit);
		FEntry& Entry = M_Units.FindOrAdd(Unit);
		Entry.Place = Unit->GetActorLocation();
		if (bIsNew)
		{
			Entry.Name = Unit->GetName();
			UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT ledger gain unit=%s total=%d"), *Entry.Name, M_Units.Num());
		}
	}
}

void UVelbertLedgerPart::LogLoss(const FEntry& Lost) const
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return;
	}
	FString Nearest = TEXT("none");
	double NearestCm = TNumericLimits<double>::Max();
	for (const AActor* const Enemy : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::ShieldPlayer))
	{
		const double Cm = FVector::Dist2D(Enemy->GetActorLocation(), Lost.Place);
		if (Cm < NearestCm)
		{
			NearestCm = Cm;
			Nearest = Enemy->GetName();
		}
	}
	const double Metres = Nearest == TEXT("none") ? -1.0 : NearestCm / VelbertLedgerPrivate::CmPerMetre;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT ledger loss unit=%s total=%d at=%.0f,%.0f since_salvo=%.0f nearest=%s metres=%.0f"),
	       *Lost.Name, M_Units.Num() - 1, Lost.Place.X, Lost.Place.Y, M_SinceSalvo, *Nearest, Metres);
}
