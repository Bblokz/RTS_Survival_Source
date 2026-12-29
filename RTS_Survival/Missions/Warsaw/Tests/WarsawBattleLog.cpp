// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawBattleLog.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Missions/Warsaw/Poles/WarsawPolesPart.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawBattleUnits.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"

namespace WarsawBattleLogPrivate
{
	constexpr int32 HarvestPlayer = 2;
	constexpr int32 NearestCount = 3;
	constexpr double CountEverySeconds = 10.0;
	constexpr double PlaceRadiusCm = 7000.0;
	constexpr double CmPerMetre = 100.0;
	const TCHAR* const Places[] = {
		TEXT("hq"), TEXT("slip_m"), TEXT("cp_gate_road"), TEXT("g_gate"), TEXT("dz_breach"), TEXT("dz_breach_2"), TEXT("vault")
	};

#if RTS_WITH_MAP_TESTS
	FDelegateHandle DamageHandle;
	constexpr double SumEverySeconds = 30.0;
	// A shell that lay still longer than this did not cause the blast.
	constexpr double FreshSeconds = 1.0;
	constexpr double BlastCm = 2500.0;
	// No unit of the Harvest in this mission has a gun this big, only the pits of the battery.
	constexpr int32 BatteryMm = 152;

	struct FShell
	{
		FVector Place = FVector::ZeroVector;
		double MovedAt = -1000.0;
		FVector FiredFrom = FVector::ZeroVector;
		double FiredAt = 0.0;
		bool bIsFlying = false;
	};

	TMap<TWeakObjectPtr<AProjectile>, FShell> Shells;
	// Damage by player that was hit, and by what hit it.
	TMap<FString, float> Sums[2];
	// Damage that arrived although something of the map stood on the straight line, by what it was.
	TMap<FString, float> ThroughSums;

	/** @brief Writes when a shell of the battery leaves its gun and where it comes down. Accurate to one step of the script. */
	void NoteFlight(const AProjectile& Projectile, FShell& Shell, const bool bMoves, const double Now)
	{
		const bool bIsBattery = Projectile.GetOwningPlayer() == HarvestPlayer && Projectile.GetWeaponCalibre() == BatteryMm;
		if (bMoves == Shell.bIsFlying || (bMoves && not bIsBattery))
		{
			return;
		}
		Shell.bIsFlying = bMoves;
		if (bMoves)
		{
			Shell.FiredFrom = Projectile.GetActorLocation();
			Shell.FiredAt = Now;
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle shell_fired=%s t=%.2f"), *Projectile.GetName(), Now);
			return;
		}
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle shell_landed=%s t=%.2f flight=%.2f metres=%.0f at=(%.1f, %.1f)"),
		       *Projectile.GetName(), Now, Shell.MovedAt - Shell.FiredAt, FVector::Dist2D(Shell.FiredFrom, Shell.Place) / CmPerMetre,
		       Shell.Place.X / CmPerMetre, Shell.Place.Y / CmPerMetre);
	}

	void WatchShells(const UWorld& World)
	{
		const double Now = World.GetTimeSeconds();
		for (TActorIterator<AProjectile> It(&World); It; ++It)
		{
			const bool bIsKnown = Shells.Contains(*It);
			FShell& Shell = Shells.FindOrAdd(*It);
			const bool bMoves = bIsKnown && not It->GetActorLocation().Equals(Shell.Place);
			NoteFlight(**It, Shell, bMoves, Now);
			Shell.MovedAt = bMoves ? Now : Shell.MovedAt;
			Shell.Place = It->GetActorLocation();
		}
	}

	/** @return The shell that burst next to the victim just now: whoever deals damage in a circle names only the player. */
	FString FindBlast(const AActor& Victim, const int32 Player)
	{
		const AProjectile* Best = nullptr;
		double Nearest = BlastCm;
		for (TActorIterator<AProjectile> It(Victim.GetWorld()); It; ++It)
		{
			const FShell* const Shell = Shells.Find(*It);
			const bool bIsFresh = Shell == nullptr || not It->GetActorLocation().Equals(Shell->Place)
				|| Victim.GetWorld()->GetTimeSeconds() - Shell->MovedAt < FreshSeconds;
			const double Distance = FVector::Dist2D(It->GetActorLocation(), Victim.GetActorLocation());
			if (bIsFresh && It->GetOwningPlayer() == Player && Distance < Nearest)
			{
				Nearest = Distance;
				Best = *It;
			}
		}
		if (Best == nullptr)
		{
			return TEXT("blast_without_shell");
		}
		const bool bIsBattery = Player == HarvestPlayer && Best->GetWeaponCalibre() == BatteryMm;
		return bIsBattery ? FString(TEXT("battery_152mm")) : FString::Printf(TEXT("blast_%dmm"), Best->GetWeaponCalibre());
	}

	const AActor* GetUnit(const AActor* Unit)
	{
		while (IsValid(Unit) && IsValid(Unit->GetParentActor()))
		{
			Unit = Unit->GetParentActor();
		}
		return Unit;
	}

	/** @return The vehicle and not its turret. */
	FString GetUnitName(const AActor* Unit)
	{
		return GetNameSafe(GetUnit(Unit));
	}

	/**
	 * @brief What stands on the straight line between two units. Units do not count, and shells of a howitzer fly over it.
	 * @param bAsksWeapons True asks what stops a shot, false what solid piece of the map stands there at all.
	 */
	FString FindBetween(const AActor& Attacker, const AActor& Victim, const int32 Player, const bool bAsksWeapons)
	{
		constexpr double GunHeightCm = 130.0;
		constexpr double BodyHeightCm = 80.0;
		const FVector From = Attacker.GetActorLocation() + FVector(0.0, 0.0, GunHeightCm);
		const FVector To = Victim.GetActorLocation() + FVector(0.0, 0.0, BodyHeightCm);
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(GetUnit(&Attacker));
		Query.AddIgnoredActor(&Attacker);
		Query.AddIgnoredActor(GetUnit(&Victim));
		Query.AddIgnoredActor(&Victim);
		FHitResult Hit;
		const UWorld& World = *Victim.GetWorld();
		const bool bIsHit = bAsksWeapons
			? World.LineTraceSingleByChannel(Hit, From, To, FRTSPlayerCollision::GetWeaponTraceChannel(Player), Query)
			: World.LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Query);
		return bIsHit ? GetNameSafe(Hit.GetActor()) : FString(TEXT("-"));
	}

	/** @return The words for the log: who stood where, and what stood between them. */
	FString NoteBetween(const AActor& Attacker, const AActor& Victim, const FMapTestDamageReport& Report)
	{
		const FString Stops = FindBetween(Attacker, Victim, Report.AttackingPlayer, true);
		const FString Stands = FindBetween(Attacker, Victim, Report.AttackingPlayer, false);
		if (Stops != TEXT("-") || Stands != TEXT("-"))
		{
			ThroughSums.FindOrAdd(FString::Printf(TEXT("of=%d|%s|%s"), Report.VictimOwner, *Stops, *Stands)) += Report.AppliedDamage;
		}
		const FVector From = Attacker.GetActorLocation() / CmPerMetre;
		const FVector To = Victim.GetActorLocation() / CmPerMetre;
		return FString::Printf(TEXT("from=(%.0f, %.0f, %.0f) to=(%.0f, %.0f, %.0f) stops=%s stands=%s"), From.X, From.Y, From.Z,
		                       To.X, To.Y, To.Z, *Stops, *Stands);
	}

	void NoteKill(const FMapTestDamageReport& Report)
	{
		const AActor* const Victim = Report.Victim.Get();
		if (not IsValid(Victim) || Report.VictimOwner < 1 || Report.VictimOwner > HarvestPlayer)
		{
			return;
		}
		const AActor* const Attacker = Report.AttackingActor.Get();
		const FString By = IsValid(Attacker) ? GetUnitName(Attacker) : FindBlast(*Victim, Report.AttackingPlayer);
		FString Kind = By;
		int32 Suffix = INDEX_NONE;
		// Name_C_12 -> Name: all units of a kind in one sum.
		Kind = IsValid(Attacker) && Kind.FindLastChar(TEXT('_'), Suffix) ? Kind.Left(Suffix) : Kind;
		Sums[Report.VictimOwner - 1].FindOrAdd(Kind) += Report.AppliedDamage;
		if (By.StartsWith(TEXT("battery")))
		{
			const FVector Place = Victim->GetActorLocation() / CmPerMetre;
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle battery_hit=%s damage=%.0f at=(%.1f, %.1f) t=%.2f"), *GetUnitName(Victim),
			       Report.AppliedDamage, Place.X, Place.Y, Victim->GetWorld()->GetTimeSeconds());
		}
		const FString Between = IsValid(Attacker) ? NoteBetween(*Attacker, *Victim, Report) : FString(TEXT("blast"));
		if (not Report.bKilled)
		{
			return;
		}
		const double Metres = IsValid(Attacker) ? FVector::Dist2D(Attacker->GetActorLocation(), Victim->GetActorLocation()) / CmPerMetre : -1.0;
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle killed=%s of=%d by=%s of=%d metres=%.0f %s"), *GetUnitName(Victim),
		       Report.VictimOwner, *By, Report.AttackingPlayer, Metres, *Between);
	}

	void TellSums()
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Sums); ++Index)
		{
			Sums[Index].ValueSort([](const float First, const float Second) { return First > Second; });
			FString Text;
			for (const TPair<FString, float>& Row : Sums[Index])
			{
				Text += FString::Printf(TEXT("%s=%.0f "), *Row.Key, Row.Value);
			}
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle damage_to=%d %s"), Index + 1, *Text);
		}
		ThroughSums.ValueSort([](const float First, const float Second) { return First > Second; });
		constexpr int32 MostRows = 12;
		int32 Row = 0;
		for (const TPair<FString, float>& Piece : ThroughSums)
		{
			if (++Row > MostRows)
			{
				break;
			}
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle through %s damage=%.0f"), *Piece.Key, Piece.Value);
		}
	}
#endif

	TArray<AActor*> GetUnits(const AWarsawDirector& Director, const int32 Player)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		return IsValid(Manager) ? SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, Player) : TArray<AActor*>();
	}

	int32 CountNear(const TArray<AActor*>& Units, const FVector& Place)
	{
		int32 Count = 0;
		for (AActor* const Unit : Units)
		{
			Count += FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Place) < PlaceRadiusCm ? 1 : 0;
		}
		return Count;
	}
}

void FWarsawBattleLog::Start()
{
	bM_IsOn = true;
	M_Units.Reset();
	M_NextCountAt = 0.0;
#if RTS_WITH_MAP_TESTS
	WarsawBattleLogPrivate::Shells.Reset();
	WarsawBattleLogPrivate::Sums[0].Reset();
	WarsawBattleLogPrivate::Sums[1].Reset();
	WarsawBattleLogPrivate::ThroughSums.Reset();
	FDamageMapTestHooks::OnDamageApplied().Remove(WarsawBattleLogPrivate::DamageHandle);
	WarsawBattleLogPrivate::DamageHandle = FDamageMapTestHooks::OnDamageApplied().AddStatic(&WarsawBattleLogPrivate::NoteKill);
#endif
}

void FWarsawBattleLog::Step(AWarsawDirector& Director)
{
	using namespace WarsawBattleLogPrivate;
	if (not bM_IsOn)
	{
		return;
	}
	NoteLosses(Director);
	for (AActor* const Unit : GetUnits(Director, UWarsawSitesPart::HumanPlayer))
	{
		M_Units.Add(Unit, {Unit->GetName(), SkirmishUnitOrders::GetUnitLocation(*Unit)});
	}
	const double Now = Director.GetWorld()->GetTimeSeconds();
#if RTS_WITH_MAP_TESTS
	WatchShells(*Director.GetWorld());
	if (Now >= M_NextSumAt)
	{
		M_NextSumAt = Now + SumEverySeconds;
		TellSums();
	}
#endif
	if (Now >= M_NextCountAt)
	{
		M_NextCountAt = Now + CountEverySeconds;
		CountPlaces(Director);
	}
}

void FWarsawBattleLog::NoteLosses(AWarsawDirector& Director)
{
	for (auto Entry = M_Units.CreateIterator(); Entry; ++Entry)
	{
		if (WarsawUnits::GetIsLiving(Entry->Key.Get()))
		{
			continue;
		}
		const FVector Place = Entry->Value.Place / WarsawBattleLogPrivate::CmPerMetre;
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle lost=%s at=(%.0f, %.0f) near=%s"), *Entry->Value.Name, Place.X, Place.Y,
		       *DescribeNearest(Director, Entry->Value.Place));
		Entry.RemoveCurrent();
	}
}

FString FWarsawBattleLog::DescribeNearest(const AWarsawDirector& Director, const FVector& Place)
{
	using namespace WarsawBattleLogPrivate;
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
	TArray<FWarsawBody> Enemies = IsValid(Manager) ? WarsawBattleUnits::GetBodies(*Manager, HarvestPlayer) : TArray<FWarsawBody>();
	Enemies.Sort([&Place](const FWarsawBody& One, const FWarsawBody& Other)
	{
		return FVector::DistSquared2D(One.Place, Place) < FVector::DistSquared2D(Other.Place, Place);
	});
	TSet<FString> Told;
	FString Text;
	for (const FWarsawBody& Enemy : Enemies)
	{
		// One line per squad, not per soldier.
		if (Told.Num() < NearestCount && not Told.Contains(Enemy.Name))
		{
			Told.Add(Enemy.Name);
			Text += FString::Printf(TEXT("%s %.0f m | "), *Enemy.Name, FVector::Dist2D(Enemy.Place, Place) / CmPerMetre);
		}
	}
	return Text;
}

void FWarsawBattleLog::CountPlaces(const AWarsawDirector& Director)
{
	using namespace WarsawBattleLogPrivate;
	TArray<AActor*> Ours = GetUnits(Director, UWarsawSitesPart::HumanPlayer);
	Ours.RemoveAll([&Director](const AActor* const Unit) { return Director.GetPoles()->GetIsPole(Unit); });
	const TArray<AActor*> Theirs = GetUnits(Director, HarvestPlayer);
	FString Text;
	for (const TCHAR* const Name : Places)
	{
		FVector Place;
		if (Director.TryGetGround(Name, Place))
		{
			Text += FString::Printf(TEXT("%s=%d:%d "), Name, CountNear(Ours, Place), CountNear(Theirs, Place));
		}
	}
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battle units=%d:%d %s"), Ours.Num(), Theirs.Num(), *Text);
}
