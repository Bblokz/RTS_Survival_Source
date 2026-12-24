// Copyright (C) Bas Blokzijl - All rights reserved.

#include "DugInContactWarningSubsystem.h"

#include "DugInContactWarningSettings.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Enemy/DugInContactWarning/RTSContactLines.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Controller.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSDugInContactWarning, Log, All);

namespace DugInContactWarningPrivate
{
	bool IsLocalTeamContact(const ATankMaster* Tank, const int32 ContactPlayer)
	{
		if (not FRTSPlayers::IsHumanPlayer(ContactPlayer))
		{
			return false;
		}
		if (not FRTSPlayers::HasMatchRoles())
		{
			return true;
		}
		return IsValid(Tank) && FRTSPlayers::AreAllied(FRTSPlayerStates::GetLocalPlayer(Tank), ContactPlayer)
			&& FRTSPlayers::IsActorHostileToPlayer(Tank, ContactPlayer);
	}
}

UDugInContactWarningSubsystem* UDugInContactWarningSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	return IsValid(World) ? World->GetSubsystem<UDugInContactWarningSubsystem>() : nullptr;
}

void UDugInContactWarningSubsystem::OnTankDugIn(ATankMaster* Tank)
{
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	const bool bIsWatched = not bM_HasPlayedWarning && GetIsWatchedEnemyTank(Tank);
	UE_LOG(LogRTSDugInContactWarning, Verbose, TEXT("Dug in: %s watched=%d (warning played=%d)"),
	       IsValid(Tank) ? *Tank->GetName() : TEXT("null"), bIsWatched ? 1 : 0, bM_HasPlayedWarning ? 1 : 0);
	if (not bIsWatched)
	{
		return;
	}
	M_WatchedTanks.AddUnique(Tank);
	Tank->SetReportsDugInContact(true);
	PreloadVoiceLines();
}

void UDugInContactWarningSubsystem::PreloadVoiceLines()
{
	if (M_VoiceLinePreloadHandle.IsValid())
	{
		return;
	}
	const UDugInContactWarningSettings* Settings = GetDefault<UDugInContactWarningSettings>();
	TArray<FSoftObjectPath> LinePaths;
	for (const TSoftObjectPtr<USoundBase>& Line : Settings->EnemyCrewLine.VoiceLines)
	{
		LinePaths.Add(Line.ToSoftObjectPath());
	}
	for (const TSoftObjectPtr<USoundBase>& Line : Settings->AnnouncerLine.VoiceLines)
	{
		LinePaths.Add(Line.ToSoftObjectPath());
	}
	if (LinePaths.IsEmpty())
	{
		return;
	}
	M_VoiceLinePreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(LinePaths);
}

void UDugInContactWarningSubsystem::OnTankLeftDugIn(ATankMaster* Tank)
{
	if (not IsValid(Tank))
	{
		return;
	}
	Tank->SetReportsDugInContact(false);
	M_WatchedTanks.Remove(Tank);
}

void UDugInContactWarningSubsystem::OnWatchedTankFired(ATankMaster* Tank, const AActor* TargetActor)
{
	if (bM_HasPlayedWarning)
	{
		OnTankLeftDugIn(Tank);
		M_LastResult = EDugInContactWarningResult::AlreadyPlayed;
		return;
	}
	if (not DugInContactWarningPrivate::IsLocalTeamContact(Tank, FRTSPlayers::GetOwningPlayerOfActor(TargetActor)))
	{
		M_LastResult = EDugInContactWarningResult::NotHumanContact;
		return;
	}
	OnHumanContact();
}

void UDugInContactWarningSubsystem::OnWatchedTankDamaged(ATankMaster* Tank, const AActor* DamageCauser,
                                                        const AController* EventInstigator)
{
	if (bM_HasPlayedWarning)
	{
		OnTankLeftDugIn(Tank);
		M_LastResult = EDugInContactWarningResult::AlreadyPlayed;
		return;
	}
	if (not DugInContactWarningPrivate::IsLocalTeamContact(Tank, GetDamagingPlayer(DamageCauser, EventInstigator)))
	{
		M_LastResult = EDugInContactWarningResult::NotHumanContact;
		return;
	}
	OnHumanContact();
}

bool UDugInContactWarningSubsystem::GetIsWatchedEnemyTank(const ATankMaster* Tank) const
{
	if (not IsValid(Tank))
	{
		return false;
	}
	const URTSComponent* TankRTSComponent = Tank->GetRTSComponent();
	if (not IsValid(TankRTSComponent))
	{
		return false;
	}
	const bool bHostileToViewer = FRTSPlayers::HasMatchRoles()
		? FRTSPlayers::AreHostile(FRTSPlayerStates::GetLocalPlayer(this), TankRTSComponent->GetOwningPlayer())
		: FRTSPlayers::IsHostileToHuman(TankRTSComponent->GetOwningPlayer());
	if (not bHostileToViewer)
	{
		return false;
	}
	const UDugInContactWarningSettings* Settings = GetDefault<UDugInContactWarningSettings>();
	UE_LOG(LogRTSDugInContactWarning, Verbose, TEXT("%s subtype=%s; watched subtypes=%d"), *Tank->GetName(),
	       *UEnum::GetValueAsString(TankRTSComponent->GetSubtypeAsTankSubtype()),
	       Settings->WatchedTankSubtypes.Num());
	return Settings->WatchedTankSubtypes.Contains(TankRTSComponent->GetSubtypeAsTankSubtype());
}

int32 UDugInContactWarningSubsystem::GetDamagingPlayer(const AActor* DamageCauser, const AController* EventInstigator)
{
	// Projectiles are pooled actors without an RTS component; they carry the player that fired them.
	if (const AProjectile* Projectile = Cast<AProjectile>(DamageCauser))
	{
		return Projectile->GetOwningPlayer();
	}
	const int32 CauserOwner = FRTSPlayers::GetOwningPlayerOfActor(DamageCauser);
	if (CauserOwner != INDEX_NONE)
	{
		return CauserOwner;
	}
	return IsValid(EventInstigator) ? FRTSPlayers::GetOwningPlayerOfActor(EventInstigator->GetPawn()) : INDEX_NONE;
}

void UDugInContactWarningSubsystem::OnHumanContact()
{
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	const UDugInContactWarningSettings* Settings = GetDefault<UDugInContactWarningSettings>();
	const int32 Crew = ChooseAndQueueLine(Settings->EnemyCrewLine);
	// The portrait manager queues lines, so the advisor follows the crew's radio call.
	const int32 Advisor = ChooseAndQueueLine(Settings->AnnouncerLine);
	if (Crew == INDEX_NONE && Advisor == INDEX_NONE)
	{
		// No portrait in this world (or no lines set): keep watching so a later contact can still warn.
		M_LastResult = EDugInContactWarningResult::NoPortrait;
		return;
	}
	bM_HasPlayedWarning = true;
	// Both allies hear the intercept, even on a blind hit. Never disclose a tank address or location.
	if (FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		FRTSNetCue Cue;
		Cue.Kind = ERTSNetCue::AmbushWarning;
		Cue.Amount = RTSContactLines::Pack(Crew, Advisor);
		FRTSNetCues::NoteAt(GetWorld(), Cue);
	}
	M_LastResult = EDugInContactWarningResult::Played;
	UE_LOG(LogRTSDugInContactWarning, Log, TEXT("Dug-in contact warning played; releasing %d watched tanks"),
	       M_WatchedTanks.Num());
	ReleaseAllWatchedTanks();
}

void UDugInContactWarningSubsystem::ReleaseAllWatchedTanks()
{
	// Copy first: clearing the flag never calls back into this list, but keep the loop safe against it.
	const TArray<TWeakObjectPtr<ATankMaster>> TanksToRelease = M_WatchedTanks;
	M_WatchedTanks.Reset();
	for (const TWeakObjectPtr<ATankMaster>& WeakTank : TanksToRelease)
	{
		if (ATankMaster* Tank = WeakTank.Get())
		{
			Tank->SetReportsDugInContact(false);
		}
	}
}

int32 UDugInContactWarningSubsystem::ChooseAndQueueLine(const FDugInContactWarningLine& Line) const
{
	if (Line.VoiceLines.IsEmpty() || not IsValid(FRTS_Statics::GetPlayerPortraitManager(this)))
	{
		return INDEX_NONE;
	}
	const int32 Index = FMath::RandRange(0, Line.VoiceLines.Num() - 1);
	return QueueLine(Line, Index) ? Index : INDEX_NONE;
}

bool UDugInContactWarningSubsystem::QueueLine(const FDugInContactWarningLine& Line, const int32 LineIndex) const
{
	if (not Line.VoiceLines.IsValidIndex(LineIndex))
	{
		return false;
	}
	UPlayerPortraitManager* PortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (not IsValid(PortraitManager))
	{
		return false;
	}
	USoundBase* VoiceLine = Line.VoiceLines[LineIndex].LoadSynchronous();
	if (not IsValid(VoiceLine))
	{
		return false;
	}
	PortraitManager->PlayPortrait(Line.PortraitType, VoiceLine);
	return true;
}

void UDugInContactWarningSubsystem::PlayAmbushWarning(const FRTSNetCuePlayArgs& Args)
{
	auto* const Warning = Get(&Args.World);
	if (not Warning || Args.bEndStateOnly)
	{
		return;
	}
	const auto* const Settings = GetDefault<UDugInContactWarningSettings>();
	Warning->QueueLine(Settings->EnemyCrewLine, RTSContactLines::Crew(Args.Cue.Amount));
	Warning->QueueLine(Settings->AnnouncerLine, RTSContactLines::Advisor(Args.Cue.Amount));
}

namespace RTSAmbushWarning
{
	const bool Registered = []
	{
		FRTSNetCues::Register(ERTSNetCue::AmbushWarning, UDugInContactWarningSubsystem::PlayAmbushWarning);
		return true;
	}();
}
