// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawNavProbe.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Components/PrimitiveComponent.h"
#include "Containers/Ticker.h"
#include "EngineUtils.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace WarsawNavProbePrivate
{
	/** Slower than this counts as standing, in cm per second. */
	constexpr double StandingSpeed = 20.0;

	/** One vehicle under watch. */
	struct FWatched
	{
		TWeakObjectPtr<ATankMaster> Vehicle;
		TWeakObjectPtr<USceneComponent> Root;
		FDelegateHandle Handle;
		FVector First = FVector::ZeroVector;
		FQuat FirstTurn = FQuat::Identity;
		FVector Last = FVector::ZeroVector;
		FQuat LastTurn = FQuat::Identity;
		double Way = 0.0;
		double Farthest = 0.0;
		double WidestTurn = 0.0;
		int32 Sets = 0;
		int32 Frames = 0;
		int32 MovedFrames = 0;
		int32 AwakeFrames = 0;
	};

	bool GetIsAwake(const USceneComponent& Root)
	{
		const UPrimitiveComponent* const Body = Cast<UPrimitiveComponent>(&Root);
		return IsValid(Body) && Body->IsSimulatingPhysics() && Body->RigidBodyIsAwake();
	}

	void Watch(FWatched& Row)
	{
		if (not Row.Vehicle.IsValid() || not Row.Root.IsValid())
		{
			return;
		}
		const FVector Place = Row.Root->GetComponentLocation();
		const FQuat Turn = Row.Root->GetComponentQuat();
		const double Step = FVector::Dist(Place, Row.Last);
		++Row.Frames;
		Row.MovedFrames += Step > 0.0 || not Turn.Equals(Row.LastTurn, 0.0);
		Row.AwakeFrames += GetIsAwake(*Row.Root);
		Row.Way += Step;
		Row.Farthest = FMath::Max(Row.Farthest, FVector::Dist(Place, Row.First));
		Row.WidestTurn = FMath::Max(Row.WidestTurn, FMath::RadiansToDegrees(Turn.AngularDistance(Row.FirstTurn)));
		Row.Last = Place;
		Row.LastTurn = Turn;
	}

	void Tell(const FWatched& Row)
	{
		if (not Row.Vehicle.IsValid() || not Row.Root.IsValid())
		{
			return;
		}
		Row.Root->TransformUpdated.Remove(Row.Handle);
		const URTSNavCollision* const Marks = Row.Vehicle->FindComponentByClass<URTSNavCollision>();
		UE_LOG(LogWarsaw, Display,
		       TEXT("RTS_WARSAW tremble %s frames=%d sets=%d moved=%d awake=%d way=%.4f farthest=%.4f turn=%.4f marks=%d root=%s"),
		       *Row.Vehicle->GetName(), Row.Frames, Row.Sets, Row.MovedFrames, Row.AwakeFrames, Row.Way, Row.Farthest, Row.WidestTurn,
		       IsValid(Marks) && Marks->CanEverAffectNavigation(), *Row.Root->GetClass()->GetName());
	}

	using FRows = TArray<TSharedRef<FWatched>>;

	FRows StartWatch(UWorld& World)
	{
		FRows Rows;
		for (TActorIterator<ATankMaster> It(&World); It; ++It)
		{
			USceneComponent* const Root = It->GetRootComponent();
			if (not IsValid(Root))
			{
				continue;
			}
			const TSharedRef<FWatched> Row = MakeShared<FWatched>();
			Row->Vehicle = *It;
			Row->Root = Root;
			Row->First = Row->Last = Root->GetComponentLocation();
			Row->FirstTurn = Row->LastTurn = Root->GetComponentQuat();
			Row->Handle = Root->TransformUpdated.AddLambda(
				[Weak = TWeakPtr<FWatched>(Row)](USceneComponent*, EUpdateTransformFlags, ETeleportType)
				{
					if (const TSharedPtr<FWatched> Pinned = Weak.Pin())
					{
						++Pinned->Sets;
					}
				});
			Rows.Add(Row);
		}
		return Rows;
	}
}

FString WarsawNavProbe::Tremble(UWorld& World, const double Seconds)
{
	using namespace WarsawNavProbePrivate;
	const FRows Rows = StartWatch(World);
	const double End = FPlatformTime::Seconds() + Seconds;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Rows, End](float)
	{
		for (const TSharedRef<FWatched>& Row : Rows)
		{
			Watch(*Row);
		}
		if (FPlatformTime::Seconds() < End)
		{
			return true;
		}
		for (const TSharedRef<FWatched>& Row : Rows)
		{
			Tell(*Row);
		}
		return false;
	}));
	return FString::Printf(TEXT("%d vehicles under watch"), Rows.Num());
}

FString WarsawNavProbe::SetMarks(UWorld& World, const bool bIsOn)
{
	int32 Changed = 0;
	int32 Driving = 0;
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		URTSNavCollision* const Marks = It->FindComponentByClass<URTSNavCollision>();
		if (not IsValid(Marks) || Marks->CanEverAffectNavigation() == bIsOn)
		{
			continue;
		}
		if (It->GetVelocity().Size() > WarsawNavProbePrivate::StandingSpeed)
		{
			++Driving;
			continue;
		}
		Marks->EnableAffectNavmesh(bIsOn);
		++Changed;
	}
	return FString::Printf(TEXT("%d standing vehicles changed, %d driving left alone"), Changed, Driving);
}
