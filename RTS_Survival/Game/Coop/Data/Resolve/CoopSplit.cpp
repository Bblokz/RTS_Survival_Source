#include "CoopEncounter.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

namespace CoopEncounter
{
	namespace Partition
	{
		constexpr uint32 MaxStates = 300000;
		constexpr uint32 Squad = 1;
		constexpr uint32 Vehicle = 2;
		constexpr uint32 SideShift = 2;
		constexpr uint32 CountShift = 4;
		constexpr uint32 ValueShift = 11;
		constexpr uint32 FlagsMask = 15;
		constexpr uint32 CountMask = 127;

		struct FBucket
		{
			FString Type;
			int32 Value = 0;
			uint32 Kind = 0;
			TArray<uint64> Prefix;
		};

		struct FChoice
		{
			int32 Mix = 0;
			uint64 Taken = 0;
		};

		using FLayer = TMap<uint32, FChoice>;

		static uint64 Bit(const int32 Ordinal)
		{
			return uint64(1) << (MaxUnits - 1 - Ordinal);
		}

		static TArray<FBucket> Buckets(const FCoopJob& Job, uint32& Required)
		{
			TArray<FBucket> Result;
			uint32 Seen = 0;
			for (int32 Index = 0; Index < Job.Units.Num(); ++Index)
			{
				const FCoopMember& Member = Job.Units[Index];
				const FString& Type = Member.Pick.Type;
				FBucket* Bucket = Result.FindByPredicate([&Type](const FBucket& Item)
				{
					return Item.Type == Type;
				});
				if (not Bucket)
				{
					Bucket = &Result.AddDefaulted_GetRef();
					Bucket->Type = Type;
					Bucket->Value = Member.Value;
					Bucket->Kind = Type.StartsWith(TEXT("Squad_")) ? Squad :
						Type.StartsWith(TEXT("Tank_")) ? Vehicle : 0;
					Bucket->Prefix.Add(0);
				}
				Required |= Seen & Bucket->Kind;
				Seen |= Bucket->Kind;
				const uint64 Next = Bucket->Prefix.Last() | Bit(Index);
				Bucket->Prefix.Add(Next);
			}
			Required |= Required << SideShift;
			return Result;
		}

		// Each prefix encodes the backtrack for this type count, preferring earlier authored ordinals.
		static bool Expand(const FBucket& Bucket, const TPair<uint32, FChoice>& Previous, FLayer& Next)
		{
			const int32 Count = Bucket.Prefix.Num() - 1;
			for (int32 Take = 0; Take <= Count; ++Take)
			{
				const uint32 Flags = (Take ? Bucket.Kind : 0) | (Take < Count ? Bucket.Kind << SideShift : 0);
				const uint32 Key = (Previous.Key | Flags) + (Take << CountShift) + ((Take * Bucket.Value) << ValueShift);
				const int32 Mix = Previous.Value.Mix + FMath::Abs(Count - 2 * Take);
				const uint64 Taken = Previous.Value.Taken | Bucket.Prefix[Take];
				FChoice* Existing = Next.Find(Key);
				if (Existing && (Existing->Mix < Mix || (Existing->Mix == Mix && Existing->Taken >= Taken)))
				{
					continue;
				}
				Next.Add(Key, FChoice{Mix, Taken});
				if (static_cast<uint32>(Next.Num()) > MaxStates)
				{
					return false;
				}
			}
			return true;
		}

		static bool Advance(const FBucket& Bucket, FLayer& Current)
		{
			FLayer Next;
			for (const auto& Entry : Current)
			{
				if (not Expand(Bucket, Entry, Next))
				{
					return false;
				}
			}
			Current = MoveTemp(Next);
			return true;
		}

		static bool Select(const FLayer& Final, const uint32 Required, FCoopJob& Job)
		{
			int64 Best = MAX_int64;
			uint64 Mask = 0;
			constexpr int64 Radix = MaxUnits + 1;
			for (const auto& Entry : Final)
			{
				const int32 First = Entry.Key >> ValueShift;
				const int32 Count = (Entry.Key >> CountShift) & CountMask;
				if ((Entry.Key & FlagsMask & Required) != Required || First * 2 < Job.Total ||
					(Job.Units.Num() > 1 && (Count == 0 || Count == Job.Units.Num())))
				{
					continue;
				}
				const int64 Score = ((First * 2 - Job.Total) * Radix +
					FMath::Abs(Job.Units.Num() - Count * 2)) * Radix + Entry.Value.Mix;
				if (Score < Best || (Score == Best && Entry.Value.Taken > Mask))
				{
					Best = Score;
					Mask = Entry.Value.Taken;
					Job.FirstCV = First;
					Job.SecondCV = Job.Total - First;
				}
			}
			for (int32 Index = 0; Index < Job.Units.Num(); ++Index)
			{
				Job.Units[Index].Share = (Mask & Bit(Index)) ? 1 : 2;
			}
			return Best != MAX_int64;
		}
	}

	bool Split(FCoopJob& Job)
	{
		RTS_COOP_COST(Wave);
		using namespace Partition;
		if (Job.Units.Num() > MaxUnits)
		{
			return false;
		}
		uint32 Required = 0;
		const TArray<FBucket> Groups = Buckets(Job, Required);
		FLayer Current;
		Current.Add(0, FChoice());
		for (const FBucket& Bucket : Groups)
		{
			if (not Advance(Bucket, Current))
			{
				return false;
			}
		}
		return Select(Current, Required, Job);
	}

	int32 Seat(const int32 Share, const int32 CommittedLaunches)
	{
		constexpr int32 BothSeats = 3;
		return Share && (CommittedLaunches & 1) ? BothSeats - Share : Share;
	}
}
