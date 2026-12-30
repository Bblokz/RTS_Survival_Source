// Copyright (C) Bas Blokzijl - All rights reserved.
// Console commands to try the egg: PDEgg.Spawn [x y] puts one without a cup on the ground (without a place: middle of the
// screen). PDEgg.Grow [seconds], PDEgg.Pause, PDEgg.Resume, PDEgg.Hatch, PDEgg.Kill work on every egg of the map.

#if !UE_BUILD_SHIPPING

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PDEggComponent.h"
#include "UObject/UObjectIterator.h"

namespace PDEggCommandsPrivate
{
	constexpr float FarCm = 50000.f;
	// The middle of an egg above the ground, so that it lies on it.
	constexpr float EggHeightCm = 125.f;

	void ForEachEgg(const UWorld* const World, const TFunctionRef<void(UPDEggComponent&)> Do)
	{
		for (TObjectIterator<UPDEggComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->IsRegistered())
			{
				Do(**It);
			}
		}
	}

	bool TryFindGround(const UWorld& World, const TArray<FString>& Words, FVector& OutPlace)
	{
		FVector Start;
		FVector Direction = FVector::DownVector;
		if (Words.Num() >= 2)
		{
			Start = FVector(FCString::Atof(*Words[0]), FCString::Atof(*Words[1]), FarCm / 2.f);
		}
		else
		{
			const APlayerController* const Player = World.GetFirstPlayerController();
			if (not IsValid(Player))
			{
				return false;
			}
			FRotator View;
			Player->GetPlayerViewPoint(Start, View);
			Direction = View.Vector();
		}
		FHitResult Hit;
		if (not World.LineTraceSingleByObjectType(Hit, Start, Start + Direction * FarCm, FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			return false;
		}
		OutPlace = Hit.ImpactPoint;
		return true;
	}

	void Spawn(UWorld* const World, const TArray<FString>& Words)
	{
		UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, UPDEggComponent::MeshPath);
		FVector Place;
		if (not IsValid(World) || not IsValid(Mesh) || not TryFindGround(*World, Words, Place))
		{
			UE_LOG(LogTemp, Error, TEXT("PDEgg.Spawn: no ground or no mesh"));
			return;
		}
		AActor* const Nest = World->SpawnActor<AActor>();
		if (not IsValid(Nest))
		{
			return;
		}
		UPDEggComponent* const Egg = NewObject<UPDEggComponent>(Nest);
		Egg->SetStaticMesh(Mesh);
		Nest->SetRootComponent(Egg);
		Egg->SetWorldLocation(Place + FVector(0.f, 0.f, EggHeightCm));
		Egg->RegisterComponent();
		UE_LOG(LogTemp, Display, TEXT("PDEGG spawned at %s"), *Place.ToCompactString());
	}

	using FEggCommand = FConsoleCommandWithWorldAndArgsDelegate;

	FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("PDEgg.Spawn"), TEXT("Puts an egg on the ground: [x y], or nothing for the middle of the screen."),
		FEggCommand::CreateLambda([](const TArray<FString>& Words, UWorld* World) { Spawn(World, Words); }));

	FAutoConsoleCommandWithWorldAndArgs GrowCommand(
		TEXT("PDEgg.Grow"), TEXT("Every egg grows anew in that many seconds (25)."),
		FEggCommand::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			constexpr float DefaultSeconds = 25.f;
			const float Seconds = Words.IsEmpty() ? DefaultSeconds : FCString::Atof(*Words[0]);
			ForEachEgg(World, [Seconds](UPDEggComponent& Egg) { Egg.StartGrowing(Seconds); });
		}));

	FAutoConsoleCommandWithWorldAndArgs PauseCommand(
		TEXT("PDEgg.Pause"), TEXT("Growing eggs stop."),
		FEggCommand::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ForEachEgg(World, [](UPDEggComponent& Egg) { Egg.PauseGrowing(); });
		}));

	FAutoConsoleCommandWithWorldAndArgs ResumeCommand(
		TEXT("PDEgg.Resume"), TEXT("Paused eggs grow on."),
		FEggCommand::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ForEachEgg(World, [](UPDEggComponent& Egg) { Egg.ResumeGrowing(); });
		}));

	FAutoConsoleCommandWithWorldAndArgs HatchCommand(
		TEXT("PDEgg.Hatch"), TEXT("Every ripe egg hatches; nothing comes out."),
		FEggCommand::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ForEachEgg(World, [](UPDEggComponent& Egg) { Egg.Hatch(); });
		}));

	FAutoConsoleCommandWithWorldAndArgs KillCommand(
		TEXT("PDEgg.Kill"), TEXT("Every egg is destroyed."),
		FEggCommand::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ForEachEgg(World, [](UPDEggComponent& Egg) { Egg.Kill(); });
		}));
}

#endif
