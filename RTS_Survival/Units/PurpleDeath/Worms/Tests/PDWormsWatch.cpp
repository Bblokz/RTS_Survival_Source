// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormsWatch.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDReclaimer.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDRippleComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDWormsWatch, Log, All);

bool UPDWormsWatch::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("PDWormsWatch"));
}

TStatId UPDWormsWatch::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDWormsWatch, STATGROUP_Tickables);
}

void UPDWormsWatch::Tick(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || World->GetTimeSeconds() < M_NextLog)
	{
		return;
	}
	constexpr double LogEverySeconds = 0.5;
	M_NextLog = World->GetTimeSeconds() + LogEverySeconds;
	for (TActorIterator<APDWorm> It(World); It; ++It)
	{
		const UPDWormAnimInstance* const Body = It->GetWormBody();
		const UHealthComponent* const Health = It->FindComponentByClass<UHealthComponent>();
		const UPDRippleComponent* const Ripple = It->FindComponentByClass<UPDRippleComponent>();
		const APDReclaimer* const Worker = Cast<APDReclaimer>(*It);
		const AActor* const Wreck = IsValid(Worker) ? Worker->GetWreck() : nullptr;
		UE_LOG(LogPDWormsWatch, Display, TEXT("PD_WORM_WATCH %s health=%.0f at=%s below=%d raised=%d mouth=%s mounds=%d lying=%d ")
		       TEXT("rides=%s coiled=%d wreck=%s"),
		       *It->GetClass()->GetName(), IsValid(Health) ? Health->GetCurrentHealth() : -1.f,
		       *It->GetActorLocation().ToCompactString(), It->GetIsUnderGround(), IsValid(Body) && Body->GetIsRaised(),
		       IsValid(Body) ? *(Body->GetMouthPlace() - It->GetActorLocation()).ToCompactString() : TEXT("-"),
		       IsValid(Ripple) ? Ripple->GetRipple().GetMounds().Num() : 0, It->GetIsLyingDead(),
		       *GetNameSafe(It->GetAttachParentActor()), IsValid(Body) && Body->GetIsCoiled(),
		       IsValid(Wreck) ? *Wreck->GetActorLocation().ToCompactString() : TEXT("-"));
	}
}

#else

bool UPDWormsWatch::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDWormsWatch::Tick(float DeltaTime) {}
TStatId UPDWormsWatch::GetStatId() const { return TStatId(); }

#endif
