// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGround.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTerrainProbe.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "WarsawBlightField.h"
#include "WarsawBloomFooting.h"
#include "WarsawDeathSubsystem.h"
#include "WarsawGrainBloom.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarsawDeathReport, Log, All);

namespace WarsawDeathCommands
{
	constexpr float TraceCm = 50000.f;

	APurpleDeathTarget* FindNearestGrowth(const AActor& Unit)
	{
		APurpleDeathTarget* Nearest = nullptr;
		for (TActorIterator<APurpleDeathTarget> Target(Unit.GetWorld()); Target; ++Target)
		{
			if (Nearest == nullptr || Unit.GetSquaredDistanceTo(*Target) < Unit.GetSquaredDistanceTo(Nearest))
			{
				Nearest = *Target;
			}
		}
		return Nearest;
	}

	ATankMaster* FindNearestEnemyTank(const AActor& Unit)
	{
		ATankMaster* Nearest = nullptr;
		for (TActorIterator<ATankMaster> Tank(Unit.GetWorld()); Tank; ++Tank)
		{
			if (FRTSPlayers::IsHostileToHuman(FRTSPlayers::GetOwningPlayerOfActor(*Tank)) &&
				(Nearest == nullptr || Unit.GetSquaredDistanceTo(*Tank) < Unit.GetSquaredDistanceTo(Nearest)))
			{
				Nearest = *Tank;
			}
		}
		return Nearest;
	}

	// The ground in the middle of the screen, or X Y Z behind the first argument.
	bool FindSpot(const TArray<FString>& Args, const UWorld& World, FVector& OutSpot)
	{
		if (Args.Num() >= 3)
		{
			OutSpot = FVector(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Args.Num() > 3 ? FCString::Atof(*Args[3]) : 0.f);
			return true;
		}
		const APlayerController* const Player = World.GetFirstPlayerController();
		if (not IsValid(Player))
		{
			return false;
		}
		FVector Eye;
		FRotator Look;
		Player->GetPlayerViewPoint(Eye, Look);
		FHitResult Hit;
		const bool bHit = World.LineTraceSingleByObjectType(Hit, Eye, Eye + Look.Vector() * TraceCm,
		                                                    FCollisionObjectQueryParams(ECC_WorldStatic));
		OutSpot = Hit.ImpactPoint;
		return bHit;
	}

	FAutoConsoleCommandWithWorldAndArgs Spill(
		TEXT("WAR.Death.Spill"), TEXT("[trucks] [x y z]: spills grain there, or in the middle of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UWarsawDeathSubsystem* const Death = IsValid(World) ? World->GetSubsystem<UWarsawDeathSubsystem>() : nullptr;
			FVector Spot;
			if (IsValid(Death) && FindSpot(Args, *World, Spot))
			{
				(void)Death->SpillGrain(Spot, Args.IsEmpty() ? 1 : FMath::Max(FCString::Atoi(*Args[0]), 1));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs Phase(
		TEXT("WAR.Death.Phase"), TEXT("<0-3> [instant]: sets the stage of the Purple Death only, not of the mission."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UWarsawDeathSubsystem* const Death = IsValid(World) ? World->GetSubsystem<UWarsawDeathSubsystem>() : nullptr;
			if (IsValid(Death) && not Args.IsEmpty())
			{
				Death->SetDeathPhase(static_cast<EWarsawDeathPhase>(FMath::Clamp(FCString::Atoi(*Args[0]), 0, 3)), Args.Num() > 1);
			}
		}));

	// Shows the fields of the map, hides them, or puts fields of another class in their place, to compare the frame time.
	void SwapFields(const TArray<FString>& Args, UWorld* World)
	{
		static const FName CopyTag(TEXT("WarsawFieldCopy"));
		if (not IsValid(World) || Args.IsEmpty())
		{
			return;
		}
		TArray<AWarsawBlightField*> Fields;
		for (TActorIterator<AWarsawBlightField> Field(World); Field; ++Field)
		{
			if (Field->ActorHasTag(CopyTag))
			{
				Field->Destroy();
			}
			else if (Field->GetFollowsMission())
			{
				Fields.Add(*Field);
			}
		}
		UClass* const Other = Args[0].StartsWith(TEXT("/")) ? LoadClass<AWarsawBlightField>(nullptr, *Args[0]) : nullptr;
		for (AWarsawBlightField* const Field : Fields)
		{
			Field->SetActorHiddenInGame(Args[0] != TEXT("map"));
			if (AWarsawBlightField* const Copy = Other ? Field->SpawnCopyOfClass(Other) : nullptr)
			{
				Copy->Tags.Add(CopyTag);
			}
		}
		UE_LOG(LogWarsawDeathReport, Display, TEXT("WAR_FIELDS %s: %d fields, class %s"), *Args[0], Fields.Num(), *GetNameSafe(Other));
	}

	FAutoConsoleCommandWithWorldAndArgs Fields(
		TEXT("WAR.Death.Fields"), TEXT("map | none | <class path>: the trial fields as placed, hidden, or replaced by another class."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SwapFields));

	// Height of the growth where it is thinnest (M_PD_Ground: measured height - 32 + 38), between the middles of its cells.
	bool GetThinnestCover(const FPurpleDeathField& Field, const FVector2D& Location, float& OutHeight)
	{
		const FVector2D InCells = Location / PurpleDeath::CellCm - FVector2D(0.5f);
		const FVector2D Low(FMath::FloorToFloat(InCells.X), FMath::FloorToFloat(InCells.Y));
		float Heights[4];
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector2D Middle = (Low + FVector2D(Corner % 2, Corner / 2) + 0.5f) * PurpleDeath::CellCm;
			const int32 Index = Field.FindCell(Middle);
			if (Index == INDEX_NONE || Field.GetCell(Index).Terrain != FPurpleDeathField::TerrainOpen)
			{
				return false;
			}
			Heights[Corner] = Field.GetCell(Index).Height;
		}
		const FVector2D Share = InCells - Low;
		OutHeight = 6.f + FMath::BiLerp(Heights[0], Heights[1], Heights[2], Heights[3], FMath::SmoothStep(0.f, 1.f, float(Share.X)),
		                                FMath::SmoothStep(0.f, 1.f, float(Share.Y)));
		return true;
	}

	// Every half metre under one bloom: does a pavement of 14 cm come through, and what else does?
	void ReportGround(const AWarsawGrainBloom& Bloom, const FPurpleDeathField& Field, const float ReachCm)
	{
		constexpr float StepCm = 50.f;
		constexpr float PavementCm = 14.f;
		// More than this over the cover is a wreck or a wall.
		constexpr float WreckCm = 45.f;
		FPurpleDeathTerrainProbe Probe;
		Probe.SetWorld(Bloom.GetWorld());
		Probe.Ignore(Bloom);
		int32 NumPlaces = 0, NumPavement = 0, NumGround = 0;
		float Highest = -WreckCm;
		TArray<float> Heights;
		FVector HighestAt = FVector::ZeroVector;
		const int32 Side = FMath::CeilToInt(ReachCm / StepCm);
		for (int32 Index = 0; Index < FMath::Square(2 * Side + 1); ++Index)
		{
			const FVector2D Offset(Index % (2 * Side + 1) - Side, Index / (2 * Side + 1) - Side);
			const FVector Location = Bloom.GetActorLocation() + FVector(Offset * StepCm, 0.f);
			float Cover = 0.f;
			if (Offset.Size() > Side || not GetThinnestCover(Field, FVector2D(Location), Cover))
			{
				continue;
			}
			const float Over = Probe.GetGroundAt(Location) - Cover;
			if (Over > WreckCm)
			{
				continue;
			}
			++NumPlaces;
			Heights.Add(-Over);
			NumPavement += Over + PavementCm > 0.f ? 1 : 0;
			NumGround += Over > 0.f ? 1 : 0;
			HighestAt = Over > Highest ? Location : HighestAt;
			Highest = FMath::Max(Highest, Over);
		}
		Heights.Sort();
		const auto GetHeight = [&Heights](const float Share)
		{
			return Heights.IsEmpty() ? 0.f : Heights[FMath::FloorToInt(Share * (Heights.Num() - 1))];
		};
		UE_LOG(LogWarsawDeathReport, Display,
		       TEXT("WAR_THICK thinnest cover over the ground: middle %.0f cm, 95 of 100 places under %.0f cm, most %.0f cm"), GetHeight(0.5f),
		       GetHeight(0.95f), GetHeight(1.f));
		UE_LOG(LogWarsawDeathReport, Display,
		       TEXT("WAR_GROUND at %s: %d places, a pavement would show in %d, the ground itself in %d, highest %.0f cm over the cover at %s, %d plates, longest step %.3f ms"),
		       *Bloom.GetActorLocation().ToCompactString(), NumPlaces, NumPavement, NumGround, Highest, *HighestAt.ToCompactString(),
		       Bloom.GetFooting()->GetNumLaid(), Bloom.GetFooting()->GetLongestStepMs());
	}

	FAutoConsoleCommandWithWorldAndArgs Plates(
		TEXT("WAR.Death.Plates"), TEXT("Logs how many plates lie on the map now, the most that one bloom laid, and where the player's vehicles drive."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			int32 NumNow = 0, Most = 0, NumBlooms = 0, NumSteps = 0, NumSlow = 0;
			double Longest = 0.0, AllMs = 0.0;
			for (TActorIterator<AWarsawGrainBloom> Bloom(World); Bloom; ++Bloom)
			{
				NumNow += Bloom->GetFooting()->GetInstanceCount();
				NumBlooms += Bloom->GetFooting()->GetInstanceCount() > 0 ? 1 : 0;
				Most = FMath::Max(Most, Bloom->GetFooting()->GetNumLaid());
				Longest = FMath::Max(Longest, Bloom->GetFooting()->GetLongestStepMs());
				NumSteps += Bloom->GetFooting()->GetNumSteps();
				NumSlow += Bloom->GetFooting()->GetNumSlowSteps();
				AllMs += Bloom->GetFooting()->GetAverageStepMs() * Bloom->GetFooting()->GetNumSteps();
			}
			UE_LOG(LogWarsawDeathReport, Display, TEXT("WAR_PLATES now %d under %d blooms, the most that one bloom laid %d, longest step %.3f ms, average %.3f ms, %d of %d steps over 1 ms"),
			       NumNow, NumBlooms, Most, Longest, NumSteps > 0 ? AllMs / NumSteps : 0.0, NumSlow, NumSteps);
			for (TActorIterator<ATankMaster> Tank(World); Tank; ++Tank)
			{
				if (FRTSPlayers::GetOwningPlayerOfActor(*Tank) == 1)
				{
					UE_LOG(LogWarsawDeathReport, Display, TEXT("WAR_DRIVE %.1f s %s, %.0f cm/s"), World->GetTimeSeconds(),
					       *Tank->GetActorLocation().ToCompactString(), Tank->GetVelocity().Size());
				}
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs Ground(
		TEXT("WAR.Death.Ground"), TEXT("Logs for every living bloom where a pavement or the ground comes through the cover."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const UWarsawDeathSubsystem* const Death = World->GetSubsystem<UWarsawDeathSubsystem>();
			const UPurpleDeathGrowthSubsystem* const Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
			if (not IsValid(Death) || not IsValid(Growth))
			{
				return;
			}
			for (const FWarsawSpill& Grown : Death->GetSpills())
			{
				if (Grown.State == EWarsawSpillState::Living && Grown.Bloom.IsValid())
				{
					ReportGround(*Grown.Bloom, Growth->GetField(), Grown.ReachCm);
				}
			}
		}));

	// Hides one part of all blooms, to measure what it costs.
	void ShowPart(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 2)
		{
			return;
		}
		const bool bIsShown = Args[1] != TEXT("0");
		if (Args[0] == TEXT("cover"))
		{
			for (TActorIterator<APurpleDeathGround> Cover(World); Cover; ++Cover)
			{
				Cover->SetActorHiddenInGame(not bIsShown);
			}
			return;
		}
		for (TActorIterator<AWarsawGrainBloom> Bloom(World); Bloom; ++Bloom)
		{
			Bloom->ForEachComponent<USceneComponent>(false, [&Args, bIsShown](USceneComponent* Part)
			{
				const UInstancedStaticMeshComponent* const Mesh = Cast<UInstancedStaticMeshComponent>(Part);
				const FString Name = Mesh != nullptr && not Mesh->IsA<UWarsawBloomFooting>() ? GetNameSafe(Mesh->GetStaticMesh()) : FString();
				if (Name.Contains(Args[0]))
				{
					Part->SetVisibility(bIsShown);
				}
			});
		}
	}

	FAutoConsoleCommandWithWorldAndArgs Show(
		TEXT("WAR.Death.Show"), TEXT("<cover | ears | mound | heap> <0 | 1>: hides or shows this part of every bloom."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ShowPart));

	FAutoConsoleCommandWithWorldAndArgs End(
		TEXT("WAR.Death.End"), TEXT("Removes every bloom of a truck at once."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (UWarsawDeathSubsystem* const Death = IsValid(World) ? World->GetSubsystem<UWarsawDeathSubsystem>() : nullptr)
			{
				Death->EndAllBlooms(true);
			}
		}));

	// What every growth target has left, and what every tank turret aims at.
	void ReportFire(const TArray<FString>& Args, UWorld* World)
	{
		const UWarsawDeathSubsystem* const Death = IsValid(World) ? World->GetSubsystem<UWarsawDeathSubsystem>() : nullptr;
		if (not IsValid(Death))
		{
			return;
		}
		const FString Name = Args.IsEmpty() ? FString() : Args[0];
		for (TActorIterator<APurpleDeathTarget> Target(World); Target; ++Target)
		{
			UE_LOG(LogWarsawDeathReport, Display, TEXT("WAR_FIRE %s %.1f growth %s health=%.2f leftalone=%d"), *Name,
			       World->GetTimeSeconds(), *Target->GetName(), Target->GetHealthShare(), Death->GetFireRule().GetIsLeftAlone(**Target));
		}
		for (TActorIterator<ATankMaster> Tank(World); Tank; ++Tank)
		{
			for (const ACPPTurretsMaster* const Turret : Tank->GetTurrets())
			{
				UE_LOG(LogWarsawDeathReport, Display, TEXT("WAR_FIRE %s %.1f tank %s of %d at %s aims at %s"), *Name,
				       World->GetTimeSeconds(), *Tank->GetName(), FRTSPlayers::GetOwningPlayerOfActor(*Tank),
				       *Tank->GetActorLocation().ToCompactString(),
				       IsValid(Turret) ? *GetNameSafe(Turret->GetCurrentTargetActor()) : TEXT("no turret"));
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs Fire(
		TEXT("WAR.Death.Fire"), TEXT("[name]: logs what the growth has left and what every tank aims at."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ReportFire));

	// Every shot of a tank from now on: who fired, with what, and at whom the turret aimed.
	void LogShots(const TArray<FString>&, UWorld* World)
	{
		for (TActorIterator<ATankMaster> Tank(World); Tank; ++Tank)
		{
			for (ACPPTurretsMaster* const Turret : Tank->GetTurrets())
			{
				if (not IsValid(Turret))
				{
					continue;
				}
				for (UWeaponState* const Weapon : Turret->GetWeapons())
				{
					if (not IsValid(Weapon))
					{
						continue;
					}
					Weapon->OnMagConsumed.AddWeakLambda(Turret, [Turret, Name = Tank->GetName(), Weapon](int32)
					{
						UE_LOG(LogWarsawDeathReport, Display, TEXT("WAR_SHOT %.1f %s calibre %.0f at %s"),
						       Turret->GetWorld()->GetTimeSeconds(), *Name, Weapon->GetRawWeaponData().WeaponCalibre,
						       *GetNameSafe(Turret->GetCurrentTargetActor()));
					});
				}
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs Shots(
		TEXT("WAR.Death.Shots"), TEXT("Logs every shot of the tanks that stand on the map now, with its target."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LogShots));

	FAutoConsoleCommandWithWorldAndArgs Order(
		TEXT("WAR.Death.Order"), TEXT("[x y radius [tank]]: orders the units of player 1 (there) to attack the nearest growth, or the nearest enemy tank."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const bool bOnlyThere = Args.Num() > 2;
			const FVector Centre = bOnlyThere ? FVector(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 0.f) : FVector::ZeroVector;
			const float Radius = bOnlyThere ? FCString::Atof(*Args[2]) : 0.f;
			for (TActorIterator<AActor> Unit(World); Unit; ++Unit)
			{
				if (bOnlyThere && FVector::Dist2D(Unit->GetActorLocation(), Centre) > Radius)
				{
					continue;
				}
				ICommands* const Commands = Cast<ICommands>(*Unit);
				if (Commands == nullptr)
				{
					continue;
				}
				AActor* const Target = Args.Num() > 3
					? static_cast<AActor*>(FindNearestEnemyTank(**Unit)) : FindNearestGrowth(**Unit);
				if (IsValid(Target) && FRTSPlayers::GetOwningPlayerOfActor(*Unit) == RTSPlayers::HumanPlayer)
				{
					(void)Commands->AttackActor(Target, true);
				}
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs Guard(
		TEXT("WAR.Death.Guard"), TEXT("<x> <y>: sends every enemy tank there on an attack move, the order of a convoy guard."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 2)
			{
				return;
			}
			const FVector Goal(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 0.f);
			for (TActorIterator<ATankMaster> Tank(World); Tank; ++Tank)
			{
				if (FRTSPlayers::IsHostileToHuman(FRTSPlayers::GetOwningPlayerOfActor(*Tank)))
				{
					(void)Tank->AttackMoveToLocation(Goal, true, FRotator::ZeroRotator);
				}
			}
		}));
}

#endif
