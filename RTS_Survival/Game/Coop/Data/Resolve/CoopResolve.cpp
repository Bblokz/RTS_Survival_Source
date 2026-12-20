#include "CoopEncounter.h"

namespace CoopEncounter
{
	const FCoopPrice* PriceFor(const FString& Type);

	static bool Attack(const ECoopGroup Group)
	{
		return Group >= ECoopGroup::Attack;
	}

	static int32 Limit(const FCoopRecipe& Recipe)
	{
		constexpr int32 Ground = 20;
		constexpr int32 Patrol = 12;
		constexpr int32 Strike = 5;
		constexpr int32 Pads = 4;
		const int32 Maximum = Recipe.Group == ECoopGroup::Strike ? Strike :
			Recipe.Group == ECoopGroup::Patrol ? Patrol : Recipe.Group == ECoopGroup::Pad ? Pads : Ground;
		constexpr int32 Sectors = 2;
		const int32 WithSeats = Attack(Recipe.Group) ? Sectors * FMath::Min(Recipe.PerSeat, Ground / Sectors) : Ground;
		return FMath::Min3(Maximum, Recipe.Capacity, WithSeats);
	}

	static bool Eligible(const FCoopPick& Pick)
	{
		const FCoopPrice* Price = PriceFor(Pick.Type);
		return Price && Price->bCombat && not Pick.bUnique;
	}

	static bool CheckPick(const FCoopPick& Pick, const FCoopRecipe& Recipe, FString& Error)
	{
		const FCoopPrice* Price = PriceFor(Pick.Type);
		if (not Price || Price->bComparison)
		{
			Error = TEXT("UnknownCV:") + Pick.Type;
			return false;
		}
		if (Pick.SpawnIndex < INDEX_NONE || Pick.SpawnIndex >= Recipe.Points || Pick.Rank < 0)
		{
			Error = TEXT("MissingSpawnPointOrRank:") + Recipe.Source;
			return false;
		}
		if (not Pick.ClassPath.IsEmpty() && ((not Pick.ClassPath.StartsWith(TEXT("/Game/")) &&
			not Pick.ClassPath.StartsWith(TEXT("/Script/"))) ||
			Pick.ClassPath.Contains(TEXT("/GerCampaign/")) || not FSoftObjectPath(Pick.ClassPath).IsValid()))
		{
			Error = TEXT("InvalidClass:") + Pick.ClassPath;
			return false;
		}
		return true;
	}

	static bool CheckSlot(const FCoopSlot& Slot, const FCoopRecipe& Recipe, FString& Error)
	{
		if (Slot.Options.IsEmpty() || Slot.Count <= 0 || Slot.Maximum < Slot.Count ||
			Slot.Maximum > MaxUnits || Slot.Growth < 0 || Slot.Growth > MaxUnits ||
			Slot.From > ERTSGameDifficulty::Ironman)
		{
			Error = TEXT("BadOptions:") + Recipe.Source;
			return false;
		}
		for (const FCoopPick& Pick : Slot.Options)
		{
			if (not CheckPick(Pick, Recipe, Error))
			{
				return false;
			}
		}
		return true;
	}

	bool Validate(const FCoopRecipe& Recipe, FString& Error)
	{
		if (Recipe.Source.IsEmpty() || Recipe.Difficulty > ERTSGameDifficulty::Ironman ||
			Recipe.Group > ECoopGroup::Strike || Recipe.Points <= 0 || Recipe.Capacity <= 0 ||
			Recipe.PerSeat <= 0 || Recipe.Waves <= 0 || Recipe.Waves > MaxWaves || Recipe.Slots.IsEmpty())
		{
			Error = TEXT("InvalidRecipe:") + Recipe.Source;
			return false;
		}
		const FCoopSchedule& Timing = Recipe.Schedule;
		if (Timing.FirstMs < 0 || Timing.IntervalMs < 0 || Timing.VariancePPM < 0 || Timing.VariancePPM >= 1000000 ||
			Timing.SpacingMs < 0 || Timing.DurationMs < 0 || Timing.WaitMs < 0 || Timing.WatchOwner != 3 ||
			Timing.UnloadMs < 0 || Timing.DepartMs < 0 || Timing.Reward.Contains(TEXT("/GerCampaign/")) ||
			(not Recipe.Boss.Type.IsEmpty() && Recipe.Group != ECoopGroup::Rail))
		{
			Error = TEXT("InvalidSettings:") + Recipe.Source;
			return false;
		}
		int32 Maximum = Recipe.Boss.Type.IsEmpty() ? 0 : 1;
		for (const FCoopSlot& Slot : Recipe.Slots)
		{
			if (not CheckSlot(Slot, Recipe, Error))
			{
				return false;
			}
			if (Slot.From <= Recipe.Difficulty)
			{
				Maximum += Slot.Maximum + (Recipe.Waves - 1) * Slot.Growth;
			}
			if (Maximum > MaxUnits)
			{
				Error = TEXT("OriginalCapacity:") + Recipe.Source;
				return false;
			}
		}
		if (Maximum == 0)
		{
			Error = TEXT("OriginalCapacity:") + Recipe.Source;
			return false;
		}
		for (const FCoopPick& Escort : Recipe.Escorts)
		{
			if (not CheckPick(Escort, Recipe, Error) || not Eligible(Escort))
			{
				Error = TEXT("BadEscort:") + Escort.Type;
				return false;
			}
		}
		return Recipe.Boss.Type.IsEmpty() || CheckPick(Recipe.Boss, Recipe, Error);
	}

	// Explicit byte order and unsigned overflow keep rolls independent of FName indices and platform RNG.
	static uint32 SeedFor(const FCoopRecipe& Recipe, const FCoopRoll Roll)
	{
		constexpr uint32 Offset = 2166136261u;
		constexpr uint32 Prime = 16777619u;
		const FString Key = FString::Printf(TEXT("%d/%d/%d/%d/%d/"), StreamVersion, Roll.Seed,
			static_cast<int32>(Recipe.Difficulty), Roll.Occurrence, Roll.Wave) + Recipe.Source;
		const FTCHARToUTF8 Bytes(*Key);
		uint32 Hash = Offset;
		for (int32 Index = 0; Index < Bytes.Length(); ++Index)
		{
			Hash = (Hash ^ static_cast<uint8>(Bytes.Get()[Index])) * Prime;
		}
		return Hash;
	}

	static int32 Draw(uint32& State, const int32 Size)
	{
		constexpr uint32 Multiplier = 1664525u;
		constexpr uint32 Increment = 1013904223u;
		constexpr int32 WordBits = 32;
		State = State * Multiplier + Increment;
		return static_cast<int32>((uint64(State) * Size) >> WordBits);
	}

	static void Append(FCoopJob& Job, const FCoopPick& Pick, const bool bBoss = false)
	{
		FCoopMember& Unit = Job.Units.AddDefaulted_GetRef();
		Unit.Pick = Pick;
		Unit.bBoss = bBoss;
		Unit.Pick.bUnique |= bBoss;
		Unit.Value = Value(Pick.Type);
		Job.Total += Unit.Value;
	}

	static void SealOriginals(FCoopJob& Job, const FCoopRecipe& Recipe)
	{
		constexpr int64 Numerator = 7;
		constexpr int64 Denominator = 5;
		Job.Capacity = Limit(Recipe);
		Job.Originals = Job.Units.Num();
		Job.OriginalCV = Job.Total;
		const int64 Target = (Numerator * Job.Total + Denominator - 1) / Denominator;
		if (Target > MAX_int32 || Target < 0)
		{
			Job.Error = TEXT("CVOverflow");
			return;
		}
		Job.Target = static_cast<int32>(Target);
	}

	FCoopJob Originals(const FCoopRecipe& Recipe, const FCoopRoll Roll)
	{
		FCoopJob Job;
		if (not Validate(Recipe, Job.Error))
		{
			return Job;
		}
		if (Roll.Wave <= 0 || (Recipe.Group == ECoopGroup::Rail && Roll.Wave > Recipe.Waves))
		{
			Job.Error = TEXT("BadWave");
			return Job;
		}
		uint32 State = SeedFor(Recipe, Roll);
		for (const FCoopSlot& Slot : Recipe.Slots)
		{
			if (Slot.From > Recipe.Difficulty)
			{
				continue;
			}
			const int32 Count = Slot.Count + Draw(State, Slot.Maximum - Slot.Count + 1) +
				Slot.Growth * (FMath::Min(Roll.Wave, Recipe.Waves) - 1);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Append(Job, Slot.Options[Draw(State, Slot.Options.Num())]);
			}
		}
		if (Roll.Wave == Recipe.Waves && not Recipe.Boss.Type.IsEmpty())
		{
			Append(Job, Recipe.Boss, true);
		}
		SealOriginals(Job, Recipe);
		return Job;
	}

	struct FFiller
	{
		TArray<FCoopPick> Vehicles;
		TArray<FCoopPick> Squads;
		TSet<FString> Types;
		TSet<FString> Occupied;
		TArray<FCoopPick> PostOptions;

		bool AssignPost(FCoopPick& Pick)
		{
			for (const FCoopPick& Option : PostOptions)
			{
				if (Option.Type != Pick.Type)
				{
					continue;
				}
				const FString* Free = Option.Adjacent.FindByPredicate([this](const FString& Key)
				{
					return not Key.IsEmpty() && not Occupied.Contains(Key);
				});
				if (Free)
				{
					Pick = Option;
					Pick.Post = *Free;
					Occupied.Add(Pick.Post);
					return true;
				}
			}
			return false;
		}

		void Offer(const FCoopPick& Pick)
		{
			if (not Pick.Post.IsEmpty() && Eligible(Pick))
			{
				PostOptions.Add(Pick);
			}
			if (not Eligible(Pick) || Types.Contains(Pick.Type))
			{
				return;
			}
			Types.Add(Pick.Type);
			(Pick.Type.StartsWith(TEXT("Squad_")) ? Squads : Vehicles).Add(Pick);
		}

		bool Add(FCoopJob& Job, FCoopPick Pick)
		{
			if (Job.Units.Num() >= MaxUnits)
			{
				Job.Error = TEXT("ScaledCapacity");
				return false;
			}
			if (not Pick.Post.IsEmpty() && not AssignPost(Pick))
			{
				Job.Error = TEXT("NoAdjacentPost:") + Pick.Post;
				return false;
			}
			Append(Job, Pick);
			return true;
		}

		bool Prepare(FCoopJob& Job, const FCoopRecipe& Recipe)
		{
			for (const FCoopMember& Member : Job.Units)
			{
				if (not Member.Pick.Post.IsEmpty() && Occupied.Contains(Member.Pick.Post))
				{
					Job.Error = TEXT("DuplicatePost:") + Member.Pick.Post;
					return false;
				}
				Occupied.Add(Member.Pick.Post);
				Offer(Member.Pick);
			}
			if (Types.IsEmpty())
			{
				for (const FCoopPick& Escort : Recipe.Escorts)
				{
					Offer(Escort);
				}
			}
			Vehicles.StableSort([](const FCoopPick& Left, const FCoopPick& Right)
			{
				return Value(Left.Type) > Value(Right.Type);
			});
			if (Types.IsEmpty() && Job.Total < Job.Target)
			{
				Job.Error = TEXT("MissingEscort:") + Recipe.Source;
				return false;
			}
			return true;
		}

		bool VehiclePass(FCoopJob& Job)
		{
			for (const FCoopPick& Pick : Vehicles)
			{
				if (Value(Pick.Type) <= Job.Target - Job.Total && not Add(Job, Pick))
				{
					return false;
				}
			}
			return true;
		}

		bool Close(FCoopJob& Job, const ECoopGroup Group)
		{
			if (Job.Total >= Job.Target)
			{
				return true;
			}
			int32 Gap = Job.Target - Job.Total;
			int32 Extra = 0;
			// A pad patrol is one payload across loads. Fill its last load before
			// replacing a squad with a vehicle to avoid opening another load.
			const int32 FillLimit = Group == ECoopGroup::Pad
				? FMath::DivideAndRoundUp(Job.Units.Num(), Job.Capacity) * Job.Capacity
				: Job.Capacity;
			while (Gap > 0 && not Squads.IsEmpty() && Job.Units.Num() + Extra < FillLimit)
			{
				Gap -= Value(Squads[Extra++ % Squads.Num()].Type);
			}
			if (Gap > 0)
			{
				const FCoopPick* Cover = nullptr;
				for (const FCoopPick& Pick : Vehicles)
				{
					const int32 Cost = Value(Pick.Type);
					if (Cost >= Job.Target - Job.Total && (not Cover || Cost < Value(Cover->Type)))
					{
						Cover = &Pick;
					}
				}
				if (Cover)
				{
					return Add(Job, *Cover);
				}
			}
			int32 Index = 0;
			while (Job.Total < Job.Target)
			{
				if (Squads.IsEmpty() || not Add(Job, Squads[Index++ % Squads.Num()]))
				{
					return false;
				}
			}
			return true;
		}
	};

	static void LoadShare(FCoopJob& Job, const TArray<int32>& Queue, TArray<int32>& Loads,
		const int32 Offset, const bool bRail)
	{
		const int32 Base = Queue.Num() / Job.Departures;
		const int32 Extra = Queue.Num() % Job.Departures;
		int32 Next = 0;
		for (int32 Departure = 0; Departure < Job.Departures; ++Departure)
		{
			const int32 Position = (Departure + Job.Departures - Offset) % Job.Departures;
			const int32 Count = Base + int32(Position < Extra);
			for (int32 Loaded = 0; Loaded < Count; ++Loaded)
			{
				FCoopMember& Unit = Job.Units[Queue[Next++]];
				Unit.Departure = Departure;
				Unit.Car = bRail ? Loads[Departure] : INDEX_NONE;
				++Loads[Departure];
			}
		}
	}

	static bool Dispatch(const FCoopRecipe& Recipe, FCoopJob& Job)
	{
		constexpr int32 PerHQ = 10;
		const int32 SeatLimit = FMath::Min(PerHQ, Recipe.PerSeat);
		Job.Departures = FMath::DivideAndRoundUp(Job.Units.Num(), Job.Capacity);
		if (not Attack(Recipe.Group))
		{
			for (int32 Index = 0; Index < Job.Units.Num(); ++Index)
			{
				Job.Units[Index].Departure = Index / Job.Capacity;
			}
			return true;
		}
		if (not Split(Job))
		{
			Job.Error = TEXT("InfeasibleSplit");
			return false;
		}
		if (Job.Units.IsEmpty())
		{
			return true;
		}
		TArray<int32> First;
		TArray<int32> Second;
		for (int32 Index = 0; Index < Job.Units.Num(); ++Index)
		{
			(Job.Units[Index].Share == 1 ? First : Second).Add(Index);
		}
		Job.Departures = FMath::Max(Job.Departures,
			FMath::DivideAndRoundUp(FMath::Max(First.Num(), Second.Num()), SeatLimit));
		if (Job.Departures > 1 && FMath::Min(First.Num(), Second.Num()) < Job.Departures)
		{
			Job.Error = TEXT("UnpairedCapacity");
			return false;
		}
		// Stagger the remainders so the combined count on every departure is at most ceil(N / departures).
		TArray<int32> Loads;
		Loads.SetNumZeroed(Job.Departures);
		const bool bRail = Recipe.Group == ECoopGroup::Rail;
		LoadShare(Job, First, Loads, 0, bRail);
		LoadShare(Job, Second, Loads, First.Num() % Job.Departures, bRail);
		return true;
	}

	static FCoopJob Scale(const FCoopRecipe& Recipe, FCoopJob Job)
	{
		FFiller Filler;
		if (not Job.Error.IsEmpty() || not Filler.Prepare(Job, Recipe))
		{
			return Job;
		}
		constexpr int32 SquadThreshold = 12;
		int32 Before;
		do
		{
			Before = Job.Total;
			if (not Filler.VehiclePass(Job))
			{
				return Job;
			}
		}
		while (Before < Job.Total && (Filler.Squads.IsEmpty() || Job.Target - Job.Total > SquadThreshold));
		if (not Filler.Close(Job, Recipe.Group) || not Dispatch(Recipe, Job))
		{
			if (Job.Error.IsEmpty())
			{
				Job.Error = TEXT("CannotCloseGap");
			}
			return Job;
		}
		Job.Overshoot = Job.Total - Job.Target;
		return Job;
	}

	FCoopJob Resolve(const FCoopRecipe& Recipe, const FCoopRoll Roll)
	{
		return Scale(Recipe, Originals(Recipe, Roll));
	}

	FCoopJob Muster(const FCoopRecipe& Recipe, const TArray<FCoopPick>& Survivors)
	{
		FCoopJob Job;
		if (Recipe.Group != ECoopGroup::Muster || Survivors.Num() > MaxUnits || not Validate(Recipe, Job.Error))
		{
			Job.Error = TEXT("InvalidMuster");
			return Job;
		}
		for (const FCoopPick& Pick : Survivors)
		{
			if (not CheckPick(Pick, Recipe, Job.Error))
			{
				return Job;
			}
			const bool bInPool = Recipe.Slots.ContainsByPredicate([&Pick, &Recipe](const FCoopSlot& Slot)
			{
				return Slot.From <= Recipe.Difficulty && Slot.Options.ContainsByPredicate([&Pick](const FCoopPick& Option)
				{
					return Pick.Type == Option.Type && Pick.ClassPath == Option.ClassPath && Pick.bUnique == Option.bUnique;
				});
			});
			if (not bInPool)
			{
				Job.Error = TEXT("InvalidSurvivor:") + Pick.Type;
				return Job;
			}
			Append(Job, Pick);
		}
		SealOriginals(Job, Recipe);
		return Scale(Recipe, MoveTemp(Job));
	}
}
