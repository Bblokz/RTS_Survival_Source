// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSResumeGiveUp.h"

#include "GameFramework/Actor.h"

FString RTSResumeGiveUp::Describe(const AActor* const Object)
{
	if (not IsValid(Object))
	{
		return TEXT("object=none");
	}
	return FString::Printf(TEXT("object=%s class=%s alive=%d"), *Object->GetName(), *Object->GetClass()->GetName(),
	                       const_cast<AActor*>(Object)->IsUnitAlive());
}

ERTSApplyResult RTSResumeGiveUp::At(const ERTSSnapshotSection Section, const FString& Where, const AActor* const Object)
{
	UE_LOG(LogTemp, Warning, TEXT("RTS_NET capture gave up section=%d at=%s %s"), int32(Section), *Where, *Describe(Object));
	return ERTSApplyResult::Invalid;
}
