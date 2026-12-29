// Copyright (C) Bas Blokzijl - All rights reserved.

// What a fall looks, sounds and does: dust, sounds, shake, harm and the rubble it leaves.

#include "RuinFallSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "ProfilingDebugging/ScopedTimers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSVehicleWreckShakeSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RuinSectionComponent.h"
#include "RuinSectionSet.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinFall, Log, All);

namespace RuinFallImpactConstants
{
	// Square metres of wall.
	constexpr float MediumArea = 10.f;
	constexpr float LargeArea = 26.f;

	constexpr float SmallHarmFactor = 0.5f;
	constexpr double HarmPauseSeconds = 1.5;
	constexpr float HarmMargin = 40.f;

	// Dust: so many at most within the time one of them is thick.
	constexpr int32 MaxPuffs = 18;
	constexpr int32 MaxClouds = 27;
	constexpr double DustSeconds = 2.;
	// The bank: small clouds side by side along the fallen wall. Only so many falls at once get all of them.
	constexpr double CloudSpacing = 250.;
	constexpr int32 MaxCloudsPerFall = 8;
	constexpr int32 MaxFullBanks = 3;
	// A wall higher than wide lies as a narrow strip: its dust still has to spread like that of a large wall.
	constexpr double NarrowBankSpread = 1.5;
	constexpr double BankSeconds = 5.;
	constexpr double EffectDistance = 16000.;

	constexpr float StoneArea = 1.6f;
	constexpr int32 MinStones = 4;
	constexpr int32 MaxStones = 18;
	constexpr int32 MaxInstancesPerMesh = 1500;
	// Footprint of the heap mesh at scale 1, cm, and its height share: vehicles drive over it.
	constexpr float HeapFlatness = 0.8f;
	constexpr float BlockArea = 3.f;
	constexpr int32 MaxBlocks = 14;
	constexpr double CoverScanSeconds = 1.;
}

// ---------------------------------------------------------------- harm

void URuinFallSubsystem::HarmUnder(const FRuinActiveFall& Active)
{
	const FScopedDurationTimer Part(M_PartSeconds[int32(ERuinCost::Harm)]);
	using namespace RuinFallImpactConstants;
	AActor* const House = Active.Event.Ruin.Get();
	if (House == nullptr || Active.Event.bSilentCopy || FRTSNetRole::GetIsConnectedClient(*House))
	{
		return;
	}
	const FBox Box = Active.Event.LiesIn.ExpandBy(HarmMargin);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinFallHarm), false, House);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Box.GetCenter(), FQuat::Identity, Objects,
	                                     FCollisionShape::MakeBox(Box.GetExtent()), Query);
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	const bool bIsSmall = Active.Ruin->GetRow(Active.Fall.Section).WallArea < MediumArea;
	const double Now = GetWorld()->GetTimeSeconds();
	TSet<AActor*> Units;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		Units.Add(Overlap.GetActor());
	}
	for (AActor* const Unit : Units)
	{
		const UHealthComponent* const Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
		const double* const Last = M_LastHarm.Find(Unit);
		if (not IsValid(Health) || (Last != nullptr && Now - *Last < HarmPauseSeconds))
		{
			continue;
		}
		M_LastHarm.Add(Unit, Now);
		const float Share = Unit->IsA<ASquadUnit>() ? Settings.InfantryHealthShare : Settings.OtherHealthShare;
		const float Damage = Health->GetMaxHealth() * Share * (bIsSmall ? SmallHarmFactor : 1.f);
		const URTSComponent* const Side = Unit->FindComponentByClass<URTSComponent>();
		const int32 Team = IsValid(Side) ? Side->GetOwningPlayer() : INDEX_NONE;
		const FString Name = Unit->GetName();
		const float Before = Health->GetCurrentHealth();
		Unit->TakeDamage(Damage, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, House);
		const float After = IsValid(Unit) && IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
		UE_LOG(LogRuinFall, Log, TEXT("RTS_RUINFALL HARM house=%s section=%d unit=%s team=%d damage=%.0f lost=%.0f killed=%d"), *House->GetName(),
		       Active.Fall.Section, *Name, Team, Damage, Before - After, After <= 0.f);
	}
	for (auto It = M_LastHarm.CreateIterator(); It; ++It)
	{
		if (not It.Key().IsValid() || Now - It.Value() > HarmPauseSeconds)
		{
			It.RemoveCurrent();
		}
	}
}

// ---------------------------------------------------------------- look and sound

bool URuinFallSubsystem::GetIsNearCamera(const FVector& Place) const
{
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Player) || not IsValid(Player->PlayerCameraManager))
	{
		return false;
	}
	return FVector::DistSquared(Player->PlayerCameraManager->GetCameraLocation(), Place)
		< FMath::Square(RuinFallImpactConstants::EffectDistance);
}

void URuinFallSubsystem::SpawnDust(const FRuinActiveFall& Active, const FRuinDust& Look, const FVector& Place, const float Scale,
                                    const bool bIsLarge)
{
	using namespace RuinFallImpactConstants;
	const double Now = GetWorld()->GetTimeSeconds();
	TArray<double>& Times = bIsLarge ? M_CloudTimes : M_PuffTimes;
	Times.RemoveAll([Now](const double Time) { return Now - Time > DustSeconds; });
	if (not IsValid(Look.System) || Times.Num() >= (bIsLarge ? MaxClouds : MaxPuffs) || not GetIsNearCamera(Place))
	{
		return;
	}
	Times.Add(Now);
	UNiagaraComponent* const Dust = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		// Never turned: the wind in it blows in the map's direction.
		GetWorld(), Look.System, Place, FRotator::ZeroRotator, FVector(Scale * Look.Scale), true, true,
		ENCPoolMethod::AutoRelease);
	if (not IsValid(Dust))
	{
		return;
	}
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	const FLinearColor& OwnColour = Active.bIsCoated ? Settings.WornDustColour : Settings.DustColour;
	// M_ParisRuinDust reads it there; the last number says that a colour was given.
	Dust->SetCustomPrimitiveDataVector4(0, FVector4(OwnColour.R, OwnColour.G, OwnColour.B, 1.));
	for (const TPair<FName, FLinearColor>& Colour : Look.Colours)
	{
		Dust->SetVariableLinearColor(Colour.Key, Colour.Value);
	}
	for (const TPair<FName, float>& Number : Look.Numbers)
	{
		Dust->SetVariableFloat(Number.Key, Number.Value);
	}
	for (const TPair<FName, bool>& Switch : Look.Switches)
	{
		Dust->SetVariableBool(Switch.Key, Switch.Value);
	}
}

FVector URuinFallSubsystem::FindJoint(const FRuinActiveFall& Active)
{
	const FBox Box = Active.Ruin->GetRow(Active.Fall.Section).GetBounds();
	const bool bAlongX = Box.GetSize().X > Box.GetSize().Y;
	// One of its two ends, or the crack below it.
	const int32 Side = FMath::RandHelper(3);
	const double Along = Side < 2 ? double(Side) : double(FMath::FRand());
	const double Up = Side < 2 ? double(FMath::FRand()) : 0.;
	const FVector Share(bAlongX ? Along : 0.5, bAlongX ? 0.5 : Along, Up);
	return Active.Ruin->GetHouseTransform().TransformPosition(Box.Min + Box.GetSize() * Share);
}

void URuinFallSubsystem::TickDust(FRuinActiveFall& Active, const float DeltaTime)
{
	using namespace RuinFallImpactConstants;
	Active.DustWait -= DeltaTime;
	if (Active.DustWait > 0.f || Active.bHasHit)
	{
		return;
	}
	constexpr bool bIsLarge = false;
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	if (Active.Motion.GetStage() == ERuinFallStage::Crack)
	{
		Active.DustWait = FMath::FRandRange(0.1f, 0.2f);
		SpawnDust(Active, Settings.CrackPuff, FindJoint(Active), FMath::FRandRange(0.7f, 1.2f), bIsLarge);
		return;
	}
	Active.DustWait = 0.16f;
	if (Active.Ruin->GetRow(Active.Fall.Section).WallArea < MediumArea)
	{
		return;
	}
	// Behind the wall and in its lower half: the wall itself stays in view while it falls.
	const FBox Box = Active.Motion.GetWorldBox();
	const FVector Half = Box.GetExtent();
	const FVector Direction = Active.Event.FallDirection.GetSafeNormal2D();
	const FVector Aside(-Direction.Y, Direction.X, 0.);
	const double Depth = FMath::Abs(Direction.X) * Half.X + FMath::Abs(Direction.Y) * Half.Y;
	const double Width = FMath::Abs(Aside.X) * Half.X + FMath::Abs(Aside.Y) * Half.Y;
	FVector Place = Box.GetCenter() - Direction * Depth + Aside * Width * FMath::FRandRange(-0.8f, 0.8f);
	Place.Z = FMath::Lerp(Box.Min.Z, Box.Max.Z, double(FMath::FRandRange(0.1f, 0.5f)));
	SpawnDust(Active, Settings.FallVeil, Place, FMath::FRandRange(0.8f, 1.2f), bIsLarge);
}

void URuinFallSubsystem::SpawnImpactClouds(const FRuinActiveFall& Active)
{
	using namespace RuinFallImpactConstants;
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	const FBox& Box = Active.Event.LiesIn;
	const bool bAlongX = Box.GetSize().X > Box.GetSize().Y;
	const FVector Wall = Active.Ruin->GetRow(Active.Fall.Section).GetBounds().GetSize();
	const double Spread = Wall.Z > FMath::Max(Wall.X, Wall.Y) ? NarrowBankSpread : 1.;
	const double Length = FMath::Max(Box.GetSize().X, Box.GetSize().Y) * Spread;
	const double Now = GetWorld()->GetTimeSeconds();
	M_BankTimes.RemoveAll([Now](const double Time) { return Now - Time > BankSeconds; });
	const bool bIsFull = M_BankTimes.Num() < MaxFullBanks;
	if (bIsFull)
	{
		M_BankTimes.Add(Now);
	}
	const int32 Clouds = bIsFull ? FMath::Clamp(FMath::RoundToInt32(Length / CloudSpacing), 1, MaxCloudsPerFall) : 1;
	constexpr float Scale = 1.f;
	constexpr bool bIsLarge = true;
	for (int32 Index = 0; Index < Clouds; ++Index)
	{
		// Side by side along the fallen wall, so they close to one low bank that rolls outwards.
		const double Along = 0.5 + ((Index + 0.5) / Clouds - 0.5) * Spread;
		const double Across = 0.5 + FMath::FRandRange(-0.2f, 0.2f) * Spread;
		const double X = FMath::Lerp(Box.Min.X, Box.Max.X, bAlongX ? Along : Across);
		const double Y = FMath::Lerp(Box.Min.Y, Box.Max.Y, bAlongX ? Across : Along);
		const FVector Place(X, Y, Active.Motion.GetGroundZ() + 20.);
		SpawnDust(Active, Settings.ImpactCloud, Place, Scale, bIsLarge);
		if (Active.Fall.bWornDown)
		{
			SpawnDust(Active, Settings.WornSplash, Place, Scale, bIsLarge);
		}
	}
}

void URuinFallSubsystem::PlayFallSound(const FRuinActiveFall& Active, TObjectPtr<USoundBase> FRuinFallSounds::* Layer,
                                       USoundConcurrency* const Limit) const
{
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	const FRuinFallSounds* const Sounds = Settings.FindSounds(Active.Ruin->GetRow(Active.Fall.Section).WallArea);
	USoundBase* const Sound = Sounds != nullptr ? (Sounds->*Layer).Get() : nullptr;
	if (not IsValid(Sound))
	{
		return;
	}
	const FVector Place = Active.bHasHit ? Active.Event.LiesIn.GetCenter() : Active.Motion.GetCentre();
	const float Pitch = FMath::FRandRange(0.92f, 1.06f);
	UE_LOG(LogRuinFall, Verbose, TEXT("sound %s for %.0f m2"), *Sound->GetName(), Active.Ruin->GetRow(Active.Fall.Section).WallArea);
	if (Layer != &FRuinFallSounds::Trickle)
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), Sound, Place, FRotator::ZeroRotator, Sounds->Volume, Pitch, 0.f,
		                                      Settings.Attenuation, Limit);
		return;
	}
	// A long recording of running rubble: any part of it, dying away from the start.
	constexpr float LatestStart = 14.f;
	constexpr float DieAwaySeconds = 6.f;
	UAudioComponent* const Running = UGameplayStatics::SpawnSoundAtLocation(GetWorld(), Sound, Place, FRotator::ZeroRotator, Sounds->Volume,
	                                                                        Pitch, FMath::FRandRange(0.f, LatestStart), Settings.Attenuation, Limit);
	if (IsValid(Running))
	{
		Running->FadeOut(DieAwaySeconds, 0.f);
	}
}

void URuinFallSubsystem::StartCrackEffects(const FRuinActiveFall& Active)
{
	UE_LOG(LogRuinFall, Log, TEXT("RTS_RUINFALL FALL house=%s section=%d cause=%s area=%.0f last=%d"), *GetNameSafe(Active.Event.Ruin.Get()),
	       Active.Fall.Section, Active.Fall.bWornDown ? TEXT("growth") : TEXT("shell"), Active.Ruin->GetRow(Active.Fall.Section).WallArea, Active.Event.bWasLast);
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	if (not Active.Fall.bWornDown)
	{
		PlayFallSound(Active, &FRuinFallSounds::Crack, Settings.CrackConcurrency);
	}
}

void URuinFallSubsystem::StartMoveEffects(const FRuinActiveFall& Active)
{
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	PlayFallSound(Active, &FRuinFallSounds::Fall, Settings.CrackConcurrency);
}

void URuinFallSubsystem::StartImpactEffects(const FRuinActiveFall& Active)
{
	using namespace RuinFallImpactConstants;
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	const float Area = Active.Ruin->GetRow(Active.Fall.Section).WallArea;
	PlayFallSound(Active, &FRuinFallSounds::Impact, Settings.ImpactConcurrency);
	PlayFallSound(Active, &FRuinFallSounds::Trickle, Settings.TrickleConcurrency);
	const FBox& Box = Active.Event.LiesIn;
	const FVector Ground(Box.GetCenter().X, Box.GetCenter().Y, Active.Motion.GetGroundZ());
	SpawnImpactClouds(Active);
	if (Settings.RubbleMeshes.IsEmpty() == false && GetIsNearCamera(Ground))
	{
		constexpr int32 MaxPieces = 16;
		const int32 Count = FMath::Clamp(FMath::RoundToInt32(Area * 0.6f), 4, MaxPieces);
		TArray<FWallDebrisPiece> Pieces;
		// From the lower part only: the box of a leaning wall reaches high into the air.
		FBox Low = Box;
		Low.Max.Z = FMath::Min(Low.Max.Z, Active.Motion.GetGroundZ() + 150.);
		Low.Min.Z = FMath::Min(Low.Min.Z, Low.Max.Z - 20.);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Pieces.Add(FWallDebrisPiece{FMath::RandPointInBox(Low), FMath::FRandRange(0.4f, 0.9f), FMath::RandHelper(Settings.RubbleMeshes.Num())});
		}
		WallDamageShared::ThrowDebrisPieces(*Active.Ruin->GetOwner(), Settings.DebrisSystem, Settings.RubbleMeshes, Pieces,
		                                    FQuat::Identity, Box.GetCenter(), Active.Event.FallDirection, 0.8f);
	}
	ShakeCamera(Active);
}

void URuinFallSubsystem::ShakeCamera(const FRuinActiveFall& Active) const
{
	using namespace RuinFallImpactConstants;
	const float Area = Active.Ruin->GetRow(Active.Fall.Section).WallArea;
	const EVehicleWreckShakeWeight Weight = Area >= LargeArea ? EVehicleWreckShakeWeight::Medium : EVehicleWreckShakeWeight::Light;
	const float Strength = Area >= MediumArea ? 0.8f : 0.4f;
	URTSVehicleWreckShakeSubsystem::RequestWreckShake(this, Active.Event.LiesIn, Weight, Strength);
}

// ---------------------------------------------------------------- rubble

AActor* URuinFallSubsystem::GetRubbleActor()
{
	if (IsValid(M_RubbleActor))
	{
		return M_RubbleActor;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	M_RubbleActor = GetWorld()->SpawnActor<AActor>(Parameters);
	if (not IsValid(M_RubbleActor))
	{
		return nullptr;
	}
	USceneComponent* const Root = NewObject<USceneComponent>(M_RubbleActor, TEXT("Root"));
	M_RubbleActor->SetRootComponent(Root);
	Root->RegisterComponent();
	return M_RubbleActor;
}

float URuinFallSubsystem::GetLandingTime(const FRuinActiveFall& Active) const
{
	// Zero is long ago: rubble of a coated wall lands with the coat on it.
	return Active.Event.bSilentCopy || Active.bIsCoated ? 0.f : static_cast<float>(GetWorld()->GetTimeSeconds());
}

void URuinFallSubsystem::AddRubble(UStaticMesh* const Mesh, const FTransform& Place, const float DrawDistance, const float LandedAt)
{
	if (not IsValid(Mesh) || GetRubbleActor() == nullptr)
	{
		return;
	}
	TObjectPtr<UInstancedStaticMeshComponent>& Instances = M_Rubble.FindOrAdd(Mesh);
	if (not IsValid(Instances))
	{
		Instances = NewObject<UInstancedStaticMeshComponent>(M_RubbleActor, NAME_None, RF_Transient);
		Instances->SetStaticMesh(Mesh);
		Instances->SetMobility(EComponentMobility::Movable);
		Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Instances->SetCanEverAffectNavigation(false);
		Instances->SetGenerateOverlapEvents(false);
		Instances->SetReceivesDecals(false);
		Instances->SetNumCustomDataFloats(1);
		Instances->SetCullDistances(FMath::RoundToInt32(DrawDistance * 0.8f), FMath::RoundToInt32(DrawDistance));
		Instances->SetupAttachment(M_RubbleActor->GetRootComponent());
		Instances->RegisterComponent();
	}
	constexpr bool bWorldSpace = true;
	if (Instances->GetInstanceCount() < RuinFallImpactConstants::MaxInstancesPerMesh)
	{
		const int32 Added = Instances->AddInstance(Place, bWorldSpace);
		Instances->SetCustomDataValue(Added, 0, LandedAt, true);
		return;
	}
	// The oldest stones move to the newest ruin.
	int32& Next = M_RubbleReuse.FindOrAdd(Mesh);
	Instances->SetCustomDataValue(Next, 0, LandedAt);
	Instances->UpdateInstanceTransform(Next, Place, bWorldSpace, true, true);
	Next = (Next + 1) % RuinFallImpactConstants::MaxInstancesPerMesh;
}

void URuinFallSubsystem::LeaveBlocks(const FRuinActiveFall& Active, FRandomStream& Random,
                                     const TFunctionRef<FVector(const FVector2D&)> OnGround)
{
	using namespace RuinFallImpactConstants;
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	const FRuinSectionRow& Row = Active.Ruin->GetRow(Active.Fall.Section);
	const float LandedAt = GetLandingTime(Active);
	const int32 Blocks = Settings.BlockMeshes.IsEmpty() ? 0 : FMath::Min(FMath::RoundToInt32(Row.WallArea / BlockArea), MaxBlocks);
	for (int32 Index = 0; Index < Blocks; ++Index)
	{
		// Every third one lies where the wall stood: a wall never breaks off clean at the ground.
		const bool bAtFoot = Row.bOnGround && Index % 3 == 0;
		const FBox& Around = bAtFoot ? Active.Event.StoodIn : Active.Event.LiesIn;
		const double X = FMath::Lerp(Around.Min.X, Around.Max.X, (Random.FRand() + Random.FRand()) / 2.f);
		const double Y = FMath::Lerp(Around.Min.Y, Around.Max.Y, (Random.FRand() + Random.FRand()) / 2.f);
		const FRotator Turn(Random.FRandRange(-16.f, 16.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-16.f, 16.f));
		UStaticMesh* const Block = Settings.BlockMeshes[Random.RandHelper(Settings.BlockMeshes.Num())];
		AddRubble(Block, FTransform(Turn, OnGround(FVector2D(X, Y)), FVector(Random.FRandRange(0.8f, 1.15f))), Settings.RubbleDrawDistance, LandedAt);
	}
	const bool bHadRail = Row.Kind == ERuinSectionKind::Facade && not Row.bOnGround && Row.WallArea >= MediumArea;
	if (bHadRail && IsValid(Settings.RailMesh) && Random.FRand() < 0.6f)
	{
		const FVector Place = OnGround(FVector2D(Active.Event.LiesIn.GetCenter()) + FVector2D(Random.FRandRange(-90.f, 90.f), Random.FRandRange(-90.f, 90.f)));
		AddRubble(Settings.RailMesh, FTransform(FRotator(12., Random.FRandRange(0.f, 360.f), 8.), Place + FVector(0., 0., 25.)), Settings.RubbleDrawDistance, LandedAt);
	}
}

void URuinFallSubsystem::LeaveRubble(const FRuinActiveFall& Active)
{
	using namespace RuinFallImpactConstants;
	const URuinFallSettings& Settings = *Active.Ruin->GetSettings();
	const float Area = Active.Ruin->GetRow(Active.Fall.Section).WallArea;
	const float LandedAt = GetLandingTime(Active);
	FRandomStream Random(Active.Fall.Section * 256 + Active.Fall.Yaw + 7);
	const FBox& Box = Active.Event.LiesIn;
	const auto OnGround = [this, &Active](const FVector2D& Place)
	{
		constexpr double Reach = 400.;
		const double Ground = Active.Motion.GetGroundZ();
		FHitResult Hit;
		const FVector From(Place, Ground + Reach);
		const FVector To(Place, Ground - Reach);
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, From, To, COLLISION_TRACE_LANDSCAPE,
		                                                       FCollisionQueryParams(SCENE_QUERY_STAT(RuinRubble), false));
		return FVector(Place, bHit ? Hit.ImpactPoint.Z : Ground);
	};
	if (Area >= MediumArea && not Settings.HeapMeshes.IsEmpty())
	{
		UStaticMesh* const Heap = Settings.HeapMeshes[Random.RandHelper(Settings.HeapMeshes.Num())];
		const FVector Size = IsValid(Heap) ? Heap->GetBounds().BoxExtent * 2. : FVector::OneVector * 400.;
		const double Along = FMath::Clamp(FMath::Sqrt(Box.GetSize().X * Box.GetSize().Y) / FMath::Max(100., (Size.X + Size.Y) / 2.), 0.5, 1.4);
		const FVector Place = OnGround(FVector2D(Box.GetCenter())) - FVector(0., 0., 8.);
		AddRubble(Heap, FTransform(FRotator(0., Random.FRandRange(0.f, 360.f), 0.), Place, FVector(Along, Along, Along * HeapFlatness)),
		          Settings.RubbleDrawDistance, LandedAt);
	}
	LeaveBlocks(Active, Random, OnGround);
	const int32 Stones = Settings.RubbleMeshes.IsEmpty() ? 0 : FMath::Clamp(FMath::RoundToInt32(Area / StoneArea), MinStones, MaxStones);
	for (int32 Index = 0; Index < Stones; ++Index)
	{
		// Thicker in the middle: the mean of two throws.
		const FVector2D Share((Random.FRand() + Random.FRand()) / 2.f, (Random.FRand() + Random.FRand()) / 2.f);
		const FVector2D Spread(Box.GetSize().X * 1.15, Box.GetSize().Y * 1.15);
		const FVector2D Place = FVector2D(Box.GetCenter()) + (Share - FVector2D(0.5, 0.5)) * Spread;
		const FRotator Turn(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-25.f, 25.f));
		UStaticMesh* const Stone = Settings.RubbleMeshes[Random.RandHelper(Settings.RubbleMeshes.Num())];
		AddRubble(Stone, FTransform(Turn, OnGround(Place), FVector(Random.FRandRange(0.6f, 1.5f))), Settings.RubbleDrawDistance, LandedAt);
	}
}

void URuinFallSubsystem::RescanCover(const FRuinActiveFall& Active)
{
	const FScopedDurationTimer Part(M_PartSeconds[int32(ERuinCost::Cover)]);
	const double Now = GetWorld()->GetTimeSeconds();
	URTSCoverFinderWorldSubsystem* const Cover = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not IsValid(Cover))
	{
		return;
	}
	if (IsValid(Active.Ruin) && IsValid(Active.Ruin->GetOwner()))
	{
		(void)Cover->ForgetCoverAtFallenPart(*Active.Ruin->GetOwner(), Active.Event.StoodIn);
	}
	if (Now - M_LastCoverScan < RuinFallImpactConstants::CoverScanSeconds)
	{
		return;
	}
	M_LastCoverScan = Now;
	Cover->RequestRescanSoon();
}
