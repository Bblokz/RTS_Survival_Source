#pragma once

#include "../Pressure/CoopPressureLedger.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

class UStaticMesh;

enum class ECoopIssuer : uint8
{
	ScriptPatrol, ScriptAttack, FixedPost, Transferring, Army
};

struct FCoopClaim
{
	FCoopCharge Charge;
	FTrainingOption Type;
	FName Source;
	FVector Spawn = FVector::ZeroVector;
	TWeakObjectPtr<UStaticMesh> Flatcar;
	TWeakObjectPtr<UClass> OverrideClass;
	uint32 Occurrence = 0;
	ECoopIssuer Issuer = ECoopIssuer::FixedPost;
	TWeakObjectPtr<AActor> Actor;
	bool bBound = false;
	bool bPurchased = false;
	bool bEngaged = false;
	bool bDetached = false;
	bool bAdvancing = false;
	bool bAircraft = false;
	bool bReady = false;
	bool bBoss = false;
	int64 LastOrder = 0;
	FVector Target = FVector::ZeroVector;
};

struct FCoopUnitClaims
{
	TMap<uint64,FCoopClaim> Rows;
	TMap<TWeakObjectPtr<AActor>,uint64> ByUnit;
	uint64 Sequence = 0;
	// Only what the base paid for. Guards placed on the map would otherwise fill the quiet army limit on their own.
	int32 ArmyCV = 0;
	uint64 Allocate(FCoopClaim Claim);
	bool Bind(uint64 Key, AActor* Unit);
	bool Quarantine(uint64 Key);
	bool Adopt(uint64 Key);
	void Remove(uint64 Key);
	const FCoopClaim* Find(AActor* Unit) const;
};

struct FCoopPatrolHandoff
{
	TSet<FName> Released;
	TArray<uint64> Retry;
	uint64 Registering = 0;
};
