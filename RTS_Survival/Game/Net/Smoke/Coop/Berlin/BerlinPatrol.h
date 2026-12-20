#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "BerlinRun.h"
#include "RTS_Survival/Game/Coop/Berlin/Effects/CoopPatrolMarker.h"
#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace BerlinPatrolTrace
{
	using Marker = FCoopPatrolMarker;
	constexpr double TravelCm = 300.;
	inline const FName Sources[] =
	{
		TEXT("BerlinPatrol_Central"), TEXT("BerlinPatrol_North"), TEXT("BerlinPatrol_South"), TEXT("AirPatrol_South")
	};
	static_assert(UE_ARRAY_COUNT(Sources) == Marker::Count);

	/** @brief Compare actual deliveries with the original difficulty recipe before combat-value scaling. */
	struct FSample
	{
		int32 Spawned = 0;
		bool bMoved = false;

		void Log(const FName Source, const int32 Authored, const bool bMarker) const
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN patrol=%s spawned=%d authored=%d moved=%d marker=%d"),
				*Source.ToString(), Spawned, Authored, int32(bMoved), int32(bMarker));
		}
	};

	inline int32 Originals(const FCoopRecipe* Recipe)
	{
		if (not Recipe)
		{
			return INDEX_NONE;
		}
		int32 Total = 0;
		for (const auto& Slot : Recipe->Slots)
		{
			Total += Slot.Count;
		}
		return Total;
	}

	/**
	 * @brief Measure travel from the quiet-army samples before the patrol check is synchronized.
	 * @param Run Holds first observed positions and deduplicates the report.
	 * @param Frame Supplies difficulty recipes and the local journal.
	 * @param Claims Authoritative unit-to-source mapping.
	 */
	inline void Host(FBerlinRun& Run, const FBerlinFrame& Frame, const FCoopUnitClaims& Claims)
	{
		const FString Evidence(TEXT("patrol_evidence"));
		if (not Run.Passed.Contains(TEXT("patrol")) || Run.Passed.Contains(Evidence))
		{
			return;
		}
		Run.Passed.Add(Evidence);
		TMap<FName, FSample> Samples;
		for (const auto& Pair : Claims.Rows)
		{
			const auto& Claim = Pair.Value;
			auto* Unit = Claim.Actor.Get();
			if (not Unit || not Claim.bBound || Claim.Issuer != ECoopIssuer::ScriptPatrol)
			{
				continue;
			}
			auto& Sample = Samples.FindOrAdd(Claim.Source);
			++Sample.Spawned;
			const FVector* Origin = Run.PatrolOrigins.Find(Pair.Key);
			Sample.bMoved |= Origin && FVector::Dist2D(*Origin, SkirmishUnitOrders::GetUnitLocation(*Unit)) >= TravelCm;
		}
		for (uint32 Index = 0; Index < Marker::Count; ++Index)
		{
			const FName Source = Sources[Index];
			Samples.FindRef(Source).Log(Source, Originals(Frame.Context.Recipes.Find(Source)),
				Frame.Row(ECoopRow::Marker, Marker::First + Index) != nullptr);
		}
	}

	inline TMap<FName, int32> GuestOriginals(UWorld* World)
	{
		TMap<FName, int32> Counts;
		const auto* Setup = URTSLobbyService::Frozen(World);
		const auto* Start = Setup ? FRTSMatchStart::Find(World) : nullptr;
		if (not Start || not Start->Coop || not Start->Coop->Berlin)
		{
			return Counts;
		}
		const auto Recipes = Start->Coop->Berlin->Provider.Recipes();
		for (const auto& Recipe : Recipes)
		{
			if (Recipe.Difficulty == Setup->Shared.Difficulty)
			{
				Counts.Add(FName(*Recipe.Source), Originals(&Recipe));
			}
		}
		return Counts;
	}

	/**
	 * @brief War runs only on authority, so mirror its watch transition using public rows on the guest.
	 * @param World Provides the local difficulty catalogue.
	 * @param Picture Current filtered mission snapshot.
	 * @param Origins First group positions observed by this viewer.
	 * @return True when no further samples are needed.
	 */
	inline bool Guest(UWorld* World, const FCoopMissionPicture& Picture, TMap<uint32, FVector2D>& Origins)
	{
		if (not FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinCheck")))
		{
			return true;
		}
		const auto* Watch = Picture.Persistent.FindByPredicate([](const FCoopRow& Row)
		{
			return Row.Kind == ECoopRow::Stage && Row.Id == uint32(EBerlinStage::StayUndetected);
		});
		const bool bPassed = Watch && Watch->Fields[FCoopRow::Progress]
			&& Watch->Fields[FCoopRow::State] == uint32(ECoopStageState::Active);
		const auto Counts = bPassed ? GuestOriginals(World) : TMap<FName, int32>();
		for (uint32 Index = 0; Index < Marker::Count; ++Index)
		{
			const uint32 Id = Marker::First + Index;
			const auto* Row = Picture.Persistent.FindByPredicate([Id](const FCoopRow& Entry)
			{
				return Entry.Kind == ECoopRow::Marker && Entry.Id == Id;
			});
			FSample Sample;
			// The guest receives no per-source roster. Never count unrelated actors under fog.
			Sample.Spawned = INDEX_NONE;
			if (Row)
			{
				const FVector2D Point(int32(Row->Fields[FCoopRow::X]), int32(Row->Fields[FCoopRow::Y]));
				Sample.bMoved = FVector2D::Distance(Origins.FindOrAdd(Id, Point), Point) >= TravelCm;
			}
			if (bPassed)
			{
				const int32* Count = Counts.Find(Sources[Index]);
				Sample.Log(Sources[Index], Count ? *Count : INDEX_NONE, Row != nullptr);
			}
		}
		return bPassed;
	}
}
#endif
