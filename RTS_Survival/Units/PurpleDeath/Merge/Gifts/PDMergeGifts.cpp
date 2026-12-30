#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftQuery.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDContactWeaponComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	using PDMergeGifts::FGiftCandidate;
	using PDMergeGifts::FWireSample;

	struct FStingField
	{
		TWeakObjectPtr<AActor> Source;
		FPDGiftCast Cast;
		FPDMergeSettings Settings;
		FWeaponData Payload;
		int32 Owner = INDEX_NONE;
		FTimerHandle Timer;
		PDMergeGifts::FWireState Wire;
	};

	bool IsAuthoritative(const AActor& Source)
	{
		return Source.HasAuthority() && not FRTSNetRole::GetIsConnectedClient(Source.GetWorld());
	}

	AActor* GetActiveSource(const FStingField& Field)
	{
		AActor* const Source = Field.Source.Get();
		FPDMergeSnapshot State;
		return IsValid(Source) && IsAuthoritative(*Source) && Source->IsUnitAlive() &&
			FRTSPlayers::GetOwningPlayerOfActor(Source) == Field.Owner &&
			PDMerge::Read(*Source, State) && State.Cast.Serial == Field.Cast.Serial && State.Cast.Shape == Field.Cast.Shape
			? Source : nullptr;
	}

	bool GetOrigin(const AActor& Host, const EPDGiftShape Shape, FVector& OutOrigin)
	{
		if (Shape == EPDGiftShape::Wire)
		{
			OutOrigin = Host.GetActorLocation();
			return true;
		}
		const APDRam* const RamHost = Cast<APDRam>(&Host);
		UPDContactWeaponComponent* const Drill = IsValid(RamHost) ? RamHost->GetContactWeapon() : nullptr;
		if (Shape != EPDGiftShape::Fan || not IsValid(Drill) || Drill->GetWeapons().IsEmpty())
		{
			return false;
		}
		OutOrigin = Drill->GetBowLocation();
		return not OutOrigin.Equals(Host.GetActorLocation());
	}

	const FWeaponData* FindPayload(const AActor& Host, const int32 Owner)
	{
		ACPPGameState* const GameState = Host.GetWorld()->GetGameState<ACPPGameState>();
		return IsValid(GameState) ? GameState->GetWeaponDataOfPlayer(Owner, EWeaponName::PD_CrawlerSting) : nullptr;
	}

	bool IsValidPayload(const FWeaponData* Payload, const FPDMergeSettings& Settings)
	{
		return Payload && Payload->BaseDamage > 0.f &&
			FMath::IsFinite(Payload->BaseDamage * Settings.DamageMultiplier) &&
			FMath::IsFinite(Payload->ArmorPen) && Payload->DamageType != ERTSDamageType::None;
	}

	EPDMergeResult CheckAim(const AActor& Host, const int32 Owner, const FVector& Point,
	                        const FPDMergeSettings& Settings, FPDGiftCast& OutCast)
	{
		OutCast = FPDGiftCast();
		FVector Origin;
		if (not IsValid(Host.GetWorld()) || not FRTSPlayers::IsValidPlayer(Owner) ||
			not GetOrigin(Host, Settings.Shape, Origin))
		{
			return EPDMergeResult::Unavailable;
		}
		if (Point.ContainsNaN() || Point.GetAbsMax() >= HALF_WORLD_MAX || Origin.ContainsNaN())
		{
			return EPDMergeResult::OutOfRange;
		}
		OutCast.Shape = Settings.Shape;
		OutCast.Origin = Origin;
		OutCast.Aim = Point;
		return PDMergeGifts::CheckPlacement(Host, Owner, OutCast, &Settings);
	}

	void ResolvePulse(const FStingField& Field, const FVector& From, TArray<FGiftCandidate>& Candidates,
	                  const TWeakObjectPtr<ASquadUnit> Crosser = {})
	{
		const TStrongObjectPtr<UPDMergeGiftHit> Hit(NewObject<UPDMergeGiftHit>());
		Hit->Init(Field.Payload, Field.Owner, Field.Settings.DamageMultiplier);
		Hit->StingPulse(From, Candidates, Field.Settings.MaxVictims, [&Field]()
		{
			return GetActiveSource(Field);
		}, Crosser);
	}

	void ResolveFan(const FStingField& Field, const AActor& Source)
	{
		TArray<FGiftCandidate> Candidates = PDMergeGifts::FindFanCandidates(Source, Field.Owner, Field.Cast, Field.Settings);
		ResolvePulse(Field, Field.Cast.Origin, Candidates);
	}

	void ResolveBurst(const FStingField& Field, AActor& Source, const FWireSample& Current,
	                  const FGiftCandidate& Crossing)
	{
		TArray<FGiftCandidate> Candidates;
		const double ContactSeconds = Crossing.Priority.Metric;
		const FWireSample& Previous = Field.Wire.Previous();
		for (const auto& Entry : Current.Feet)
		{
			const FVector* const From = Previous.Feet.Find(Entry.Key);
			if (not From && ContactSeconds < Current.Seconds)
			{
				continue;
			}
			const FVector Position = From ?
				PDMergeGifts::PositionAt(*From, Entry.Value, Previous.Seconds, Current.Seconds, ContactSeconds) : Entry.Value;
			const double DistanceSquared = FVector::DistSquared2D(Crossing.Feet, Position);
			ASquadUnit* const Soldier = Entry.Key.Get();
			if (DistanceSquared <= FMath::Square(Field.Settings.BurstRadiusCm) && IsValid(Soldier))
			{
				Candidates.Add(PDMergeGifts::MakeCandidate(*Soldier, Position, DistanceSquared));
			}
		}
		PDMerge::Net::NoteSpring(Source, Crossing.Feet, Field.Cast.Serial);
		PDMerge::ShowTrigger(Source, Crossing.Feet, Field.Cast.Serial);
		ResolvePulse(Field, Crossing.Feet + PDMergeGifts::GroundClearance, Candidates, Crossing.Soldier);
	}

	bool SampleWire(FStingField& Field, AActor& Source, const double Now)
	{
		FWireSample Current = PDMergeGifts::SampleWireSoldiers(
			Source, Field.Owner, Field.Cast, Field.Settings, Field.Wire.Previous(), Now);
		const TOptional<FGiftCandidate> Crossing = Field.Wire.Advance(Source, Field.Owner, Field.Cast, Field.Settings, Current);
		if (Crossing.IsSet())
		{
			ResolveBurst(Field, Source, Current, Crossing.GetValue());
		}
		return Field.Wire.IsFinished();
	}

	void Schedule(UWorld& World, const TSharedRef<FStingField>& Field, double Delay);

	void TickField(const TSharedRef<FStingField> Field)
	{
		AActor* const Source = GetActiveSource(*Field);
		UWorld* const World = IsValid(Source) ? Source->GetWorld() : nullptr;
		if (IsValid(World))
		{
			const double Now = World->GetTimeSeconds();
			const double Arms = PDMergeGifts::Arms(Field->Cast, Field->Settings);
			if (Field->Cast.Shape == EPDGiftShape::Fan)
			{
				if (Now < Arms)
				{
					Schedule(*World, Field, Arms - Now);
					return;
				}
				ResolveFan(*Field, *Source);
			}
			else if (not SampleWire(*Field, *Source, Now))
			{
				const double Boundary = Now < Arms ? Arms : PDMergeGifts::Expiry(Field->Cast, Field->Settings);
				Schedule(*World, Field, FMath::Min<double>(Field->Settings.StepSeconds, Boundary - Now));
				return;
			}
		}
		if (AActor* const Remaining = Field->Source.Get(); IsValid(Remaining) && IsAuthoritative(*Remaining))
		{
			PDMerge::EndCast(*Remaining, Field->Cast.Serial);
		}
	}

	void Schedule(UWorld& World, const TSharedRef<FStingField>& Field, const double Delay)
	{
		World.GetTimerManager().SetTimer(Field->Timer, [Field]() { TickField(Field); },
		                                static_cast<float>(FMath::Max(Delay, static_cast<double>(UE_KINDA_SMALL_NUMBER))), false);
	}
}

EPDMergeResult PDMerge::Aim(const AActor& Host, const FVector& Point, FPDGiftCast& OutCast)
{
	FPDMergeSettings Settings;
	if (not GetSettings(Host, Settings))
	{
		OutCast = FPDGiftCast();
		return EPDMergeResult::Unavailable;
	}
	const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Host);
	const EPDMergeResult Geometry = CheckAim(Host, Owner, Point, Settings, OutCast);
	if (Geometry != EPDMergeResult::Allowed)
	{
		return Geometry;
	}
	// The driver can preview the replicated grant without a local copy of the owner's weapon table.
	if (FRTSNetRole::GetIsConnectedClient(Host))
	{
		return CanSpend(Host);
	}
	return IsValidPayload(FindPayload(Host, Owner), Settings) ? CanSpend(Host) : EPDMergeResult::Unavailable;
}

EPDMergeResult PDMerge::CastGift(AActor& Host, const FVector& Point)
{
	FPDMergeSettings Settings;
	if (not IsAuthoritative(Host) || not GetSettings(Host, Settings))
	{
		return EPDMergeResult::Unavailable;
	}
	const EPDMergeResult Ready = CanSpend(Host);
	if (Ready != EPDMergeResult::Allowed)
	{
		return Ready;
	}
	const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Host);
	FPDGiftCast Cast;
	const EPDMergeResult Geometry = CheckAim(Host, Owner, Point, Settings, Cast);
	if (Geometry != EPDMergeResult::Allowed)
	{
		return Geometry;
	}
	const FWeaponData* const Payload = FindPayload(Host, Owner);
	if (not IsValidPayload(Payload, Settings))
	{
		return EPDMergeResult::Unavailable;
	}

	const TSharedRef<FStingField> Field = MakeShared<FStingField>();
	Field->Source = &Host;
	Field->Settings = Settings;
	Field->Owner = Owner;
	Field->Payload = *Payload;
	if (not TrySpend(Host, Cast))
	{
		const EPDMergeResult Recheck = CanSpend(Host);
		return Recheck == EPDMergeResult::Allowed ? EPDMergeResult::Unavailable : Recheck;
	}
	Field->Cast = Cast;
	// A wire takes its baseline now. Both deliveries use this same serial-checked timer path thereafter.
	TickField(Field);
	return EPDMergeResult::Allowed;
}
