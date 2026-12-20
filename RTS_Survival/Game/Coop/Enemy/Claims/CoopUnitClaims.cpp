#include "CoopUnitClaims.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "GameFramework/Actor.h"

uint64 FCoopUnitClaims::Allocate(FCoopClaim Claim)
{
	Claim.Charge.Ticket = ++Sequence;
	if (Claim.Issuer == ECoopIssuer::Army && Claim.bPurchased)
	{
		ArmyCV += Claim.Charge.CV;
	}
	Rows.Add(Sequence, Claim);
	return Sequence;
}

bool FCoopUnitClaims::Bind(const uint64 Key, AActor* Unit)
{
	FCoopClaim* Claim = Rows.Find(Key);
	if (not Claim || Claim->bBound || not IsValid(Unit) || ByUnit.Contains(Unit))
	{
		return false;
	}
	Claim->Actor = Unit;
	Claim->bBound = true;
	ByUnit.Add(Unit, Key);
	return true;
}

bool FCoopUnitClaims::Quarantine(const uint64 Key)
{
	RTS_COOP_COST(Patrol);
	FCoopClaim* Claim = Rows.Find(Key);
	if (not Claim || Claim->Issuer != ECoopIssuer::ScriptPatrol || not Claim->bBound)
	{
		return false;
	}
	Claim->Issuer = ECoopIssuer::Transferring;
	return true;
}

bool FCoopUnitClaims::Adopt(const uint64 Key)
{
	RTS_COOP_COST(Patrol);
	FCoopClaim* Claim = Rows.Find(Key);
	if (not Claim || Claim->Issuer != ECoopIssuer::Transferring)
	{
		return false;
	}
	Claim->Issuer = ECoopIssuer::Army;
	ArmyCV += Claim->bPurchased ? Claim->Charge.CV : 0;
	return true;
}

void FCoopUnitClaims::Remove(const uint64 Key)
{
	FCoopClaim Claim;
	if (not Rows.RemoveAndCopyValue(Key, Claim))
	{
		return;
	}
	if (Claim.bBound)
	{
		ByUnit.Remove(Claim.Actor);
	}
	if (Claim.Issuer == ECoopIssuer::Army && Claim.bPurchased)
	{
		ArmyCV -= Claim.Charge.CV;
	}
}

const FCoopClaim* FCoopUnitClaims::Find(AActor* Unit) const
{
	return Rows.Find(ByUnit.FindRef(Unit));
}
