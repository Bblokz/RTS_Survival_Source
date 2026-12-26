// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailNetPart.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "ShieldRailBase.h"
#include "ShieldRailWire.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailNet, Log, All);

AShieldRailNetPart::AShieldRailNetPart()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetCanBeDamaged(false);
}

void AShieldRailNetPart::SetBytes(const int32 Player, const TArray<uint8>& Bytes)
{
	if (M_Player == Player && M_Bytes == Bytes)
	{
		return;
	}
	M_Player = Player;
	M_Bytes = Bytes;
	FRTSNetRuntimeActorNotes::NoteLookChanged(this);
}

void AShieldRailNetPart::NetCopy_SetBytes(const int32 Player, const TArray<uint8>& Bytes)
{
	if (M_Bytes == Bytes)
	{
		return;
	}
	M_Player = Player;
	M_Bytes = Bytes;
	const AShieldRailBase* Base = AShieldRailBase::NetCopy_FindOrSpawnForPlayer(*GetWorld(), Player);
	if (IsValid(Base))
	{
		Base->GetNet()->NetCopy_NotePart();
	}
}

void AShieldRailNetPart::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const AShieldRailBase* Base = AShieldRailBase::FindForPlayer(GetWorld(), M_Player);
	if (EndPlayReason == EEndPlayReason::Destroyed && IsValid(Base) && FRTSNetRole::GetIsConnectedClient(*this))
	{
		Base->GetNet()->NetCopy_NotePart();
	}
	Super::EndPlay(EndPlayReason);
}

void UShieldRailNetComponent::BeginPlay()
{
	Super::BeginPlay();
	AShieldRailBase* Base = Cast<AShieldRailBase>(GetOwner());
	const bool bIsHost = FRTSNetRole::GetIsNetworkedMatch(GetWorld()) && not FRTSNetRole::GetIsConnectedClient(*this);
	if (IsValid(Base) && bIsHost)
	{
		Base->OnChanged.AddUObject(this, &UShieldRailNetComponent::SendParts);
	}
}

void UShieldRailNetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ShowTimer);
	}
	for (const TPair<int32, TObjectPtr<AShieldRailNetPart>>& Part : M_Parts)
	{
		if (IsValid(Part.Value))
		{
			Part.Value->Destroy();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UShieldRailNetComponent::SendParts(AShieldRailBase& Base)
{
	TMap<int32, TObjectPtr<AShieldRailNetPart>> Old = MoveTemp(M_Parts);
	M_Parts.Reset();
	int32 PlatformCount = 0;
	for (const FShieldRailWirePart& Part : ShieldRailWire::Write(Base.GetState()))
	{
		if (Part.Bytes.Num() > ShieldRailWire::LargestPartSize)
		{
			UE_LOG(LogShieldRailNet, Warning, TEXT("SHIELD_RAIL_PART_TOO_LARGE part=%d bytes=%d"), Part.Key, Part.Bytes.Num());
			continue;
		}
		TObjectPtr<AShieldRailNetPart> Actor = nullptr;
		Old.RemoveAndCopyValue(Part.Key, Actor);
		if (not IsValid(Actor))
		{
			Actor = GetWorld()->SpawnActor<AShieldRailNetPart>();
		}
		if (IsValid(Actor))
		{
			Actor->SetBytes(Base.GetOwningPlayer(), Part.Bytes);
			M_Parts.Add(Part.Key, Actor);
			PlatformCount += Part.Key < 0 ? 1 : 0;
		}
	}
	UE_LOG(LogShieldRailNet, Verbose, TEXT("SHIELD_RAIL_SENT player=%d platforms=%d stretches=%d"), Base.GetOwningPlayer(),
	       PlatformCount, M_Parts.Num() - PlatformCount);
	for (const TPair<int32, TObjectPtr<AShieldRailNetPart>>& Gone : Old)
	{
		if (IsValid(Gone.Value))
		{
			Gone.Value->Destroy();
		}
	}
}

void UShieldRailNetComponent::NetCopy_NotePart()
{
	// The parts of one change come within a few frames.
	constexpr float WaitSeconds = 0.25f;
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (not Timers.IsTimerActive(M_ShowTimer))
	{
		Timers.SetTimer(M_ShowTimer, this, &UShieldRailNetComponent::ShowParts, WaitSeconds, false);
	}
}

void UShieldRailNetComponent::ShowParts()
{
	AShieldRailBase* Base = Cast<AShieldRailBase>(GetOwner());
	if (not IsValid(Base))
	{
		return;
	}
	TArray<TArray<uint8>> Parts;
	for (TActorIterator<AShieldRailNetPart> It(GetWorld()); It; ++It)
	{
		if (It->GetOwningPlayer() == Base->GetOwningPlayer() && not It->IsActorBeingDestroyed())
		{
			Parts.Add(It->GetBytes());
		}
	}
	TArray<FShieldRailPlatform> Platforms;
	FShieldRailNetwork Network;
	ShieldRailWire::Read(Parts, Platforms, Network);
	UE_LOG(LogShieldRailNet, Log, TEXT("SHIELD_RAIL_COPY player=%d platforms=%d stretches=%d"), Base->GetOwningPlayer(),
	       Platforms.Num(), Network.GetStretches().Num());
	Base->NetCopy_Show(MoveTemp(Platforms), MoveTemp(Network));
}
