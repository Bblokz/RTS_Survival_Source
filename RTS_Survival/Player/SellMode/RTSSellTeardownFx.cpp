// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSSellTeardownFx.h"
#include "RTS_Survival/Player/SellMode/RTSSalePresentation.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"


#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundCue.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Collapse/VerticalCollapse/FRTS_VerticalCollapse.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSSellTeardownFxPrivate
{
	// A copy of the sink deaths' NS_DestructionSmoke_Large whose User.Color Smoke curve is dark dust instead of
	// light grey; one burst lasts longer than the sink.
	const TCHAR* const SmokePath = TEXT("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/"
		"NS_DestructionSmoke_Dusty.NS_DestructionSmoke_Dusty");

	// The sink is quick: a player who sells one structure after another is not kept waiting on it.
	constexpr float SinkSpeedCmPerSecond = 260.f;
	constexpr float MinSinkSeconds = 2.5f;
	constexpr float MaxSinkSeconds = 4.5f;
	// Past the structure's own height, so nothing is left above the ground.
	constexpr float ExtraSinkDepthCm = 150.f;
	constexpr float MinTiltDegrees = 1.5f;
	constexpr float MaxTiltDegrees = 4.f;
	constexpr float MaxYawDegrees = 3.f;
	// The copy goes even when its sink never finishes.
	constexpr float CopyLifeSpanMarginSeconds = 2.f;

	// The ring: one plume about every RingSpacingCm along the footprint's edge, just outside it.
	constexpr float RingSpacingCm = 320.f;
	constexpr float RingOutsetCm = 60.f;
	constexpr int32 MinRingPlumes = 6;
	constexpr int32 MaxRingPlumes = 16;
	constexpr float RingPlumeScale = 0.45f;
	// The second wave sits between the first wave's plumes and keeps the ring thick until the sink ends.
	constexpr float SecondWavePhase = 0.5f;
	constexpr float SecondWaveAtSinkFraction = 0.45f;
	constexpr float GroundTraceUpCm = 400.f;
	constexpr float GroundTraceDownCm = 1500.f;
	constexpr float FullTurnDegrees = 360.f;

	/** The sold structure's extent in its own (yaw only) frame; the smoke ring follows its edges. */
	struct FSellFootprint
	{
		FTransform Frame;
		FBox LocalBox = FBox(ForceInit);
	};

	bool GetIsCopyableMesh(const UMeshComponent& Mesh)
	{
		if (not Mesh.IsRegistered() || not Mesh.IsVisible() || not Mesh.bRenderInMainPass)
		{
			return false;
		}
		return Mesh.IsA<UStaticMeshComponent>() || Mesh.IsA<USkeletalMeshComponent>();
	}

	void GatherCopyableMeshes(const TArray<AActor*>& SoldActors, TArray<UMeshComponent*>& OutMeshes)
	{
		for (const AActor* const SoldActor : SoldActors)
		{
			if (not IsValid(SoldActor) || SoldActor->IsHidden())
			{
				continue;
			}
			const TInlineComponentArray<UMeshComponent*> Meshes(SoldActor);
			for (UMeshComponent* const Mesh : Meshes)
			{
				if (IsValid(Mesh) && GetIsCopyableMesh(*Mesh))
				{
					OutMeshes.Add(Mesh);
				}
			}
		}
	}

	FBox GetMeshBoxInFrame(const UMeshComponent& Mesh, const FTransform& MeshToFrame)
	{
		// A skeletal mesh's component bounds can span its physics asset or bounds extensions (the factory crane's
		// reach about 100 m); the imported bounds are the mesh as modelled.
		const USkeletalMeshComponent* const Skeletal = Cast<USkeletalMeshComponent>(&Mesh);
		const USkeletalMesh* const SkeletalAsset = Skeletal != nullptr
			                                           ? Cast<USkeletalMesh>(Skeletal->GetSkinnedAsset())
			                                           : nullptr;
		if (SkeletalAsset == nullptr)
		{
			return Mesh.CalcBounds(MeshToFrame).GetBox();
		}
		return SkeletalAsset->GetImportedBounds().GetBox().TransformBy(MeshToFrame);
	}

	FSellFootprint MakeFootprint(const AActor& Target, const TArray<UMeshComponent*>& Meshes)
	{
		FSellFootprint Footprint;
		// Yaw only: a structure on a slope still gets a level ring.
		Footprint.Frame = FTransform(FRotator(0.f, Target.GetActorRotation().Yaw, 0.f), Target.GetActorLocation());
		for (const UMeshComponent* const Mesh : Meshes)
		{
			const FTransform MeshToFrame = Mesh->GetComponentTransform().GetRelativeTransform(Footprint.Frame);
			Footprint.LocalBox += GetMeshBoxInFrame(*Mesh, MeshToFrame);
		}
		return Footprint;
	}

	float GetSinkDepth(const FSellFootprint& Footprint)
	{
		return Footprint.LocalBox.GetSize().Z + ExtraSinkDepthCm;
	}

	float GetSinkSeconds(const FSellFootprint& Footprint)
	{
		return FMath::Clamp(GetSinkDepth(Footprint) / SinkSpeedCmPerSecond, MinSinkSeconds, MaxSinkSeconds);
	}

	// ---------------------------------------------------------------------------------------------------------------
	// The sinking copy
	// ---------------------------------------------------------------------------------------------------------------

	void CopyMeshLook(const UMeshComponent& Source, UMeshComponent& Copy)
	{
		for (int32 MaterialIndex = 0; MaterialIndex < Source.GetNumMaterials(); ++MaterialIndex)
		{
			Copy.SetMaterial(MaterialIndex, Source.GetMaterial(MaterialIndex));
		}
		const TArray<float>& CustomData = Source.GetCustomPrimitiveData().Data;
		for (int32 DataIndex = 0; DataIndex < CustomData.Num(); ++DataIndex)
		{
			Copy.SetCustomPrimitiveDataFloat(DataIndex, CustomData[DataIndex]);
		}
		Copy.SetCastShadow(Source.CastShadow);
		Copy.SetMobility(EComponentMobility::Movable);
		Copy.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy.SetCanEverAffectNavigation(false);
		Copy.SetGenerateOverlapEvents(false);
	}

	UMeshComponent* MakeStaticMeshCopy(AActor& CopyActor, const UStaticMeshComponent& Source)
	{
		UStaticMeshComponent* Copy = nullptr;
		if (const USplineMeshComponent* const SourceSpline = Cast<USplineMeshComponent>(&Source))
		{
			USplineMeshComponent* const SplineCopy = NewObject<USplineMeshComponent>(&CopyActor);
			SplineCopy->SplineParams = SourceSpline->SplineParams;
			SplineCopy->SplineUpDir = SourceSpline->SplineUpDir;
			SplineCopy->ForwardAxis = SourceSpline->ForwardAxis;
			Copy = SplineCopy;
		}
		else if (Source.IsA<UInstancedStaticMeshComponent>())
		{
			Copy = NewObject<UInstancedStaticMeshComponent>(&CopyActor);
		}
		else
		{
			Copy = NewObject<UStaticMeshComponent>(&CopyActor);
		}
		Copy->SetStaticMesh(Source.GetStaticMesh());
		return Copy;
	}

	UMeshComponent* MakeSkeletalMeshCopy(AActor& CopyActor, const USkeletalMeshComponent& Source)
	{
		// A poseable mesh holds the pose the structure stood in, without running its animation.
		UPoseableMeshComponent* const Copy = NewObject<UPoseableMeshComponent>(&CopyActor);
		Copy->SetSkinnedAssetAndUpdate(Source.GetSkinnedAsset());
		return Copy;
	}

	UMeshComponent* MakeMeshCopy(AActor& CopyActor, const UMeshComponent& Source)
	{
		if (const UStaticMeshComponent* const SourceStatic = Cast<UStaticMeshComponent>(&Source))
		{
			return IsValid(SourceStatic->GetStaticMesh()) ? MakeStaticMeshCopy(CopyActor, *SourceStatic) : nullptr;
		}
		const USkeletalMeshComponent* const SourceSkeletal = Cast<USkeletalMeshComponent>(&Source);
		if (SourceSkeletal == nullptr || not IsValid(SourceSkeletal->GetSkinnedAsset()))
		{
			return nullptr;
		}
		return MakeSkeletalMeshCopy(CopyActor, *SourceSkeletal);
	}

	void CopyInstance(const UInstancedStaticMeshComponent& Source, const int32 InstanceIndex,
	                  UInstancedStaticMeshComponent& Copy)
	{
		FTransform InstanceTransform;
		Source.GetInstanceTransform(InstanceIndex, InstanceTransform, /*bWorldSpace=*/ false);
		const int32 CopyIndex = Copy.AddInstance(InstanceTransform, /*bWorldSpace=*/ false);
		const int32 CustomFloatCount = Source.NumCustomDataFloats;
		for (int32 DataIndex = 0; DataIndex < CustomFloatCount; ++DataIndex)
		{
			const int32 SourceDataIndex = InstanceIndex * CustomFloatCount + DataIndex;
			if (Source.PerInstanceSMCustomData.IsValidIndex(SourceDataIndex))
			{
				Copy.SetCustomDataValue(CopyIndex, DataIndex, Source.PerInstanceSMCustomData[SourceDataIndex]);
			}
		}
	}

	void CopyInstances(const UMeshComponent& Source, UMeshComponent& Copy)
	{
		const UInstancedStaticMeshComponent* const SourceInstances = Cast<UInstancedStaticMeshComponent>(&Source);
		UInstancedStaticMeshComponent* const InstancesCopy = Cast<UInstancedStaticMeshComponent>(&Copy);
		if (SourceInstances == nullptr || InstancesCopy == nullptr)
		{
			return;
		}
		InstancesCopy->SetNumCustomDataFloats(SourceInstances->NumCustomDataFloats);
		for (int32 InstanceIndex = 0; InstanceIndex < SourceInstances->GetInstanceCount(); ++InstanceIndex)
		{
			CopyInstance(*SourceInstances, InstanceIndex, *InstancesCopy);
		}
	}

	void CopyPose(UMeshComponent& Source, UMeshComponent& Copy)
	{
		USkeletalMeshComponent* const SourceSkeletal = Cast<USkeletalMeshComponent>(&Source);
		UPoseableMeshComponent* const PoseCopy = Cast<UPoseableMeshComponent>(&Copy);
		if (SourceSkeletal == nullptr || PoseCopy == nullptr)
		{
			return;
		}
		PoseCopy->CopyPoseFromSkeletalComponent(SourceSkeletal);
	}

	void AddMeshCopy(AActor& CopyActor, USceneComponent& CopyRoot, UMeshComponent& Source)
	{
		UMeshComponent* const Copy = MakeMeshCopy(CopyActor, Source);
		if (Copy == nullptr)
		{
			return;
		}
		CopyMeshLook(Source, *Copy);
		Copy->SetupAttachment(&CopyRoot);
		Copy->SetRelativeTransform(Source.GetComponentTransform().GetRelativeTransform(
			CopyRoot.GetComponentTransform()));
		CopyActor.AddInstanceComponent(Copy);
		Copy->RegisterComponent();
		// Instances and pose need the registered copy.
		CopyInstances(Source, *Copy);
		CopyPose(Source, *Copy);
	}

	AActor* SpawnSinkingCopy(UWorld& World, const FSellFootprint& Footprint, const TArray<UMeshComponent*>& Meshes)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.ObjectFlags |= RF_Transient;
		AActor* const CopyActor = World.SpawnActor<AActor>(AActor::StaticClass(), Footprint.Frame, SpawnParams);
		if (not IsValid(CopyActor))
		{
			return nullptr;
		}
		USceneComponent* const CopyRoot = NewObject<USceneComponent>(CopyActor, TEXT("SellSinkRoot"));
		CopyRoot->SetMobility(EComponentMobility::Movable);
		CopyActor->SetRootComponent(CopyRoot);
		CopyActor->AddInstanceComponent(CopyRoot);
		CopyRoot->RegisterComponent();
		CopyRoot->SetWorldTransform(Footprint.Frame);
		for (UMeshComponent* const Mesh : Meshes)
		{
			AddMeshCopy(*CopyActor, *CopyRoot, *Mesh);
		}
		CopyActor->SetCanBeDamaged(false);
		return CopyActor;
	}

	void StartSink(AActor& CopyActor, const FSellFootprint& Footprint)
	{
		const float SinkSeconds = GetSinkSeconds(Footprint);
		FRTSVerticalCollapseSettings Sink;
		Sink.DeltaZ = GetSinkDepth(Footprint);
		Sink.CollapseTime = SinkSeconds;
		Sink.MinPitchRoll = MinTiltDegrees;
		Sink.MaxPitchRoll = MaxTiltDegrees;
		Sink.MaxRandomYaw = MaxYawDegrees;
		Sink.bDestroyPostVerticalCollapse = true;
		CopyActor.SetLifeSpan(SinkSeconds + CopyLifeSpanMarginSeconds);
		// The smoke is spawned on its own so it stays at the ground while the copy sinks through it.
		FRTS_VerticalCollapse::StartVerticalCollapse(&CopyActor, Sink, FCollapseFX());
	}

	// ---------------------------------------------------------------------------------------------------------------
	// The smoke ring
	// ---------------------------------------------------------------------------------------------------------------

	/** @return The point DistanceAlongEdge along the rectangle's edge, counted from Min along +X. */
	FVector2D GetPointAlongEdge(const FBox2D& Rectangle, const float DistanceAlongEdge)
	{
		const FVector2D Size = Rectangle.GetSize();
		float Remaining = FMath::Fmod(DistanceAlongEdge, 2.f * (Size.X + Size.Y));
		if (Remaining < Size.X)
		{
			return FVector2D(Rectangle.Min.X + Remaining, Rectangle.Min.Y);
		}
		Remaining -= Size.X;
		if (Remaining < Size.Y)
		{
			return FVector2D(Rectangle.Max.X, Rectangle.Min.Y + Remaining);
		}
		Remaining -= Size.Y;
		if (Remaining < Size.X)
		{
			return FVector2D(Rectangle.Max.X - Remaining, Rectangle.Max.Y);
		}
		Remaining -= Size.X;
		return FVector2D(Rectangle.Min.X, Rectangle.Max.Y - Remaining);
	}

	/** @param Phase Fraction of one plume step the ring is shifted by; 0.5 puts plumes between those of phase 0. */
	TArray<FVector> MakeRingPoints(const FSellFootprint& Footprint, const float Phase)
	{
		const FVector2D Outset(RingOutsetCm);
		const FBox2D Rectangle(FVector2D(Footprint.LocalBox.Min) - Outset, FVector2D(Footprint.LocalBox.Max) + Outset);
		const FVector2D Size = Rectangle.GetSize();
		const float Perimeter = 2.f * (Size.X + Size.Y);
		const int32 PlumeCount = FMath::Clamp(FMath::RoundToInt32(Perimeter / RingSpacingCm), MinRingPlumes,
		                                      MaxRingPlumes);
		const float Step = Perimeter / PlumeCount;
		TArray<FVector> Points;
		for (int32 PlumeIndex = 0; PlumeIndex < PlumeCount; ++PlumeIndex)
		{
			const FVector2D LocalPoint = GetPointAlongEdge(Rectangle, Step * (PlumeIndex + Phase));
			Points.Add(Footprint.Frame.TransformPosition(FVector(LocalPoint, Footprint.LocalBox.Min.Z)));
		}
		return Points;
	}

	TArray<FVector> SnapToGround(const UWorld& World, const TArray<FVector>& Points,
	                             const FCollisionQueryParams& QueryParams)
	{
		TArray<FVector> Snapped;
		for (const FVector& Point : Points)
		{
			FHitResult Hit;
			const bool bHit = World.LineTraceSingleByObjectType(
				Hit, Point + FVector(0.f, 0.f, GroundTraceUpCm), Point - FVector(0.f, 0.f, GroundTraceDownCm),
				FCollisionObjectQueryParams(ECC_WorldStatic), QueryParams);
			Snapped.Add(bHit ? Hit.ImpactPoint : Point);
		}
		return Snapped;
	}

	void SpawnSmokeWave(UWorld* World, UNiagaraSystem* Smoke, const TArray<FVector>& Points)
	{
		for (const FVector& Point : Points)
		{
			const FRotator RandomYaw(0.f, FMath::FRandRange(0.f, FullTurnDegrees), 0.f);
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Smoke, Point, RandomYaw, FVector(RingPlumeScale));
		}
	}

	void SpawnSmokeRing(UWorld& World, const FSellFootprint& Footprint, const TArray<AActor*>& SoldActors)
	{
		UNiagaraSystem* const Smoke = LoadObject<UNiagaraSystem>(nullptr, SmokePath);
		if (not IsValid(Smoke))
		{
			RTSFunctionLibrary::ReportError(FString("Sell teardown smoke is missing: ") + SmokePath);
			return;
		}
		// The sold actors still stand: the ground under their edges is what counts.
		FCollisionQueryParams QueryParams(FName(TEXT("SellTeardownSmokeGround")), false);
		QueryParams.AddIgnoredActors(SoldActors);
		const TArray<FVector> FirstWave = SnapToGround(World, MakeRingPoints(Footprint, 0.f), QueryParams);
		const TArray<FVector> SecondWave = SnapToGround(World, MakeRingPoints(Footprint, SecondWavePhase),
		                                                QueryParams);
		SpawnSmokeWave(&World, Smoke, FirstWave);
		// A world timer: the sold actors are gone by then.
		const TWeakObjectPtr<UWorld> WeakWorld(&World);
		const TWeakObjectPtr<UNiagaraSystem> WeakSmoke(Smoke);
		FTimerHandle SecondWaveHandle;
		World.GetTimerManager().SetTimer(SecondWaveHandle, FTimerDelegate::CreateLambda(
			                                 [WeakWorld, WeakSmoke, SecondWave]()
			                                 {
				                                 if (not WeakWorld.IsValid() || not WeakSmoke.IsValid())
				                                 {
					                                 return;
				                                 }
				                                 SpawnSmokeWave(WeakWorld.Get(), WeakSmoke.Get(), SecondWave);
			                                 }), GetSinkSeconds(Footprint) * SecondWaveAtSinkFraction, false);
	}
}

void RTSSellTeardownFx::Play(AActor& Target, const TArray<AActor*>& SoldActors)
{
	using namespace RTSSellTeardownFxPrivate;
	UWorld* const World = Target.GetWorld();
	if (World == nullptr)
	{
		return;
	}
	TArray<UMeshComponent*> Meshes;
	GatherCopyableMeshes(SoldActors, Meshes);
	if (Meshes.IsEmpty())
	{
		return;
	}
	const FSellFootprint Footprint = MakeFootprint(Target, Meshes);
	if (not Footprint.LocalBox.IsValid)
	{
		return;
	}
	SpawnSmokeRing(*World, Footprint, SoldActors);
	AActor* const CopyActor = SpawnSinkingCopy(*World, Footprint, Meshes);
	if (IsValid(CopyActor))
	{
		StartSink(*CopyActor, Footprint);
	}
}

bool URTSSalePresentation::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void URTSSalePresentation::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_Removed = GetWorld()->AddOnActorDestroyedHandler(
		FOnActorDestroyed::FDelegate::CreateUObject(this, &URTSSalePresentation::OnRemoved));
}

void URTSSalePresentation::Deinitialize()
{
	if (UWorld* const World = GetWorld())
	{
		World->RemoveOnActorDestroyedHandler(M_Removed);
	}
	Super::Deinitialize();
}

void URTSSalePresentation::BeforeRemoval(AActor& Copy)
{
	const UWorld* const World = Copy.GetWorld();
	if (auto* const Presentation = World ? World->GetSubsystem<URTSSalePresentation>() : nullptr)
	{
		Presentation->OnRemoved(&Copy);
		Presentation->M_Pictured = &Copy;
	}
}

void URTSSalePresentation::OnRemoved(AActor* Actor)
{
	using namespace RTSSellTeardownFxPrivate;
	UWorld* const World = GetWorld();
	if (not IsValid(Actor) || M_Pictured == Actor || not FRTSNetRole::GetIsConnectedClient(World) || World->bIsTearingDown
		|| (not Actor->IsA<ABuildingExpansion>() && not Actor->IsA<ANomadicVehicle>())
		|| Actor->IsHidden() || not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(Actor)))
	{
		return;
	}
	auto* const Nomad = Cast<ANomadicVehicle>(Actor);
	if (Nomad && Nomad->GetIsInTruckMode())
	{
		return;
	}

	// OnActorDestroyed runs before the components unregister. A later cue cannot read their poses or materials.
	M_Snapshots.RemoveAll([](const FSnapshot& Entry)
	{
		return not Entry.Copy.IsValid();
	});
	TArray<AActor*> SoldActors;
	RTSSellRules::GatherActorsSoldWithTarget(*Actor, SoldActors);
	TArray<UMeshComponent*> Meshes;
	GatherCopyableMeshes(SoldActors, Meshes);
	const FSellFootprint Footprint = MakeFootprint(*Actor, Meshes);
	if (not Footprint.LocalBox.IsValid)
	{
		return;
	}
	AActor* const Copy = SpawnSinkingCopy(*World, Footprint, Meshes);
	if (not IsValid(Copy))
	{
		return;
	}
	Copy->SetActorHiddenInGame(true);
	Copy->SetLifeSpan(MaxSinkSeconds);
	M_Snapshots.Add(FSnapshot{Copy, Footprint.LocalBox, int32(FCrc::StrCrc32(*Actor->GetClass()->GetPathName())),
		Nomad ? Nomad->PickConstructionSound() : nullptr});
}

namespace RTSSalePresentation
{
	constexpr float PositionToleranceCm = 32.f;

	template <typename TStructure>
	AActor* FindStanding(UWorld& World, const FRTSNetCue& Cue)
	{
		for (TActorIterator<TStructure> Structure(&World); Structure; ++Structure)
		{
			if (Structure->IsHidden() || not Structure->GetActorLocation().Equals(Cue.Point.GetValue(), PositionToleranceCm)
				|| int32(FCrc::StrCrc32(*Structure->GetClass()->GetPathName())) != Cue.Amount
				|| not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(*Structure)))
			{
				continue;
			}
			return *Structure;
		}
		return nullptr;
	}
}

void URTSSalePresentation::PlaySaleSound(USoundBase* const Sound, const FVector& Location) const
{
	if (IsValid(Sound))
	{
		// The reach ANomadicVehicle::PlayRandomConstructionSound uses.
		constexpr float ReachCm = 4000.f;
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, FRotator::ZeroRotator, 1.f, 1.f, 0.f,
			RTSFunctionLibrary::CreateSoundAttenuation(ReachCm));
	}
}

void URTSSalePresentation::PlaySink(AActor* Target, const FRTSNetCue& Cue)
{
	using namespace RTSSellTeardownFxPrivate;
	using namespace RTSSalePresentation;
	if (not IsValid(Target))
	{
		Target = FindStanding<ABuildingExpansion>(*GetWorld(), Cue);
	}
	if (not IsValid(Target))
	{
		Target = FindStanding<ANomadicVehicle>(*GetWorld(), Cue);
	}
	if (IsValid(Target) && not Target->IsHidden())
	{
		if (auto* const Nomad = Cast<ANomadicVehicle>(Target))
		{
			PlaySaleSound(Nomad->PickConstructionSound(), Nomad->GetActorLocation());
		}
		TArray<AActor*> SoldActors;
		RTSSellRules::GatherActorsSoldWithTarget(*Target, SoldActors);
		RTSSellTeardownFx::Play(*Target, SoldActors);
		// The removal can follow later. Until then the building must not stand inside its own sinking copy.
		for (AActor* const Sold : SoldActors)
		{
			if (IsValid(Sold))
			{
				Sold->SetActorHiddenInGame(true);
			}
		}
		return;
	}

	for (int32 Index = M_Snapshots.Num() - 1; Index >= 0; --Index)
	{
		const FSnapshot Snapshot = M_Snapshots[Index];
		AActor* const Copy = Snapshot.Copy.Get();
		if (not Copy || Snapshot.ClassKey != Cue.Amount
			|| not Copy->GetActorLocation().Equals(Cue.Point.GetValue(), PositionToleranceCm))
		{
			continue;
		}
		M_Snapshots.RemoveAtSwap(Index);
		const FSellFootprint Footprint{Copy->GetActorTransform(), Snapshot.LocalBox};
		Copy->SetActorHiddenInGame(false);
		PlaySaleSound(Snapshot.Sound.Get(), Copy->GetActorLocation());
		SpawnSmokeRing(*GetWorld(), Footprint, {});
		StartSink(*Copy, Footprint);
		return;
	}
	// The copy may never have reached the guest. Keep the smoke independent of its lifetime too.
	const FVector Extent = Cue.End.GetValue();
	const FSellFootprint Fallback{FTransform(Cue.Point.GetValue()), FBox(-Extent, Extent)};
	SpawnSmokeRing(*GetWorld(), Fallback, {});
}
