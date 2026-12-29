// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MoveStartSmoke.h"

#include "Engine/AssetManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StreamableManager.h"
#include "SceneView.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RHIGlobals.h"
#include "TimerManager.h"
#include "Widgets/SWindow.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/GroundSurface/GroundSurfaceSubsystem.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/ApplyBehaviourAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/StealthTechComponent/StealthTechComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackRunningGearData.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackSuspensionComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/WheeledAnimationInstance/WheeledAnimationInstance.h"

URTSMoveStartSmokeSettings::URTSMoveStartSmokeSettings()
{
	CategoryName = TEXT("Game");
	System = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/TrackSmoke/MoveStart/NS_MoveStartSmoke.NS_MoveStartSmoke")));
}

namespace MoveStartSmoke
{
	using namespace MoveStartSmokeRules;

	TAutoConsoleVariable<int32> Enabled(TEXT("rts.MoveStartSmoke"), 1, TEXT("Show local vehicle move-start smoke (0 off, 1 on)."));
	constexpr float LeaseSeconds = 2.6f;
	constexpr double Left = -1.;
	constexpr double Right = 1.;

	bool IsConcealed(const ATrackedTankMaster& Vehicle)
	{
		const auto* Stealth = Vehicle.FindComponentByClass<UStealthTechComponent>();
		if (IsValid(Stealth) && Stealth->GetIsStealthActive())
		{
			return true;
		}
		TInlineComponentArray<UApplyBehaviourAbilityComponent*> Abilities(&Vehicle);
		for (const auto* Ability : Abilities)
		{
			const auto Type = Ability->GetBehaviourAbilityType();
			if (Type != EBehaviourAbilityType::PzJagerAmbush && Type != EBehaviourAbilityType::E25HunterAmbush)
			{
				continue;
			}
			const auto* Effects = Vehicle.FindComponentByClass<UBehaviourComp>();
			if (not IsValid(Effects))
			{
				return false;
			}
			// Includes the guest's presentation copies of host behaviours.
			const auto Shown = Effects->GetShownBehaviours();
			if (Shown.ContainsByPredicate([Class = Ability->GetAppliedBehaviourClass()](const UBehaviour* Effect)
			{
				return IsValid(Effect) && Effect->GetClass() == Class.Get();
			}))
			{
				return true;
			}
		}
		return false;
	}

	FVisibility Visibility(ATrackedTankMaster& Vehicle)
	{
		const auto* Mesh = Vehicle.GetTankMesh();
		const auto* Fog = Vehicle.GetFowComponent();
		const int32 Viewer = FRTSPlayerStates::GetLocalPlayer(&Vehicle);
		const int32 Owner = IsValid(Fog) ? Fog->GetVisionOwner() : INDEX_NONE;
		const bool bAllied = FRTSPlayers::AreAllied(Viewer, FRTSPlayers::IsValidPlayer(Owner)
			? Owner : FRTSPlayers::GetOwningPlayerOfActor(&Vehicle));
		// In a match the local bShown is authoritative, even for allies and while waiting for the first sample.
		const auto* Vision = FRTSVisionBindings::Find(Vehicle.GetWorld());
		const bool bShown = Vision ? Vision->IsTrackedAndShown(Vehicle) : not FRTSNetRole::GetIsNetworkedMatch(Vehicle.GetWorld());
		return FVisibility
		{
			bShown,
			Vehicle.IsUnitAlive() && not Vehicle.IsActorBeingDestroyed() && not FRTSNetRole::GetIsLingeringDeadPawn(&Vehicle),
			Vehicle.IsHidden() || not IsValid(Mesh) || not Mesh->IsRegistered() || Mesh->bHiddenInGame || not Mesh->IsVisible(),
			Vehicle.GetAttachParentActor() != nullptr,
			bAllied,
			not bAllied && bShown && not Vehicle.IsHidden() && IsConcealed(Vehicle),
			not Vision && Vehicle.ActorHasTag(DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog)
		};
	}

	FPlacement Placement(const USkeletalMeshComponent& Mesh)
	{
		const USkeletalMesh& Asset = *Mesh.GetSkeletalMeshAsset();
		const auto* Gear = UTrackRunningGearData::FindOn(&Asset);
		const bool bWheeled = Gear ? Gear->Layout.GetIsWheeled() : IsValid(Cast<UWheeledAnimationInstance>(Mesh.GetAnimInstance()));
		FPlacement Result{Asset.GetImportedBounds().GetBox(), bWheeled, {}};
		if (not Gear || not bWheeled)
		{
			return Result;
		}
		for (const FTrackAxle& Axle : Gear->Layout.Axles)
		{
			const int32 Bone = Mesh.GetBoneIndex(Axle.LeftBone);
			if (Bone == INDEX_NONE || Axle.Role == ETrackAxleRole::ReturnRoller)
			{
				continue;
			}
			const double AxleX = Asset.GetComposedRefPoseMatrix(Bone).GetOrigin().X;
			Result.RearAxleX = FMath::Min(AxleX, Result.RearAxleX.Get(AxleX));
		}
		return Result;
	}

	bool Ground(const USkeletalMeshComponent& Mesh, const FPlacement& Hull, const FTransform& Pose, const double Side, FTransform& OutTransform)
	{
		constexpr double TravelCm = 65.;
		const FVector Contact = Pose.TransformPosition(Hull.Contact(Side));
		const FVector Range = FVector::UpVector * TravelCm;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(MoveStartSmoke), false, Mesh.GetOwner());
		FHitResult Hit;
		if (not Mesh.GetWorld()->LineTraceSingleByChannel(Hit, Contact + Range, Contact - Range, COLLISION_TRACE_LANDSCAPE, Query)
			|| Hit.bStartPenetrating || Hit.ImpactNormal.Z <= 0.)
		{
			return false;
		}
		OutTransform = OnGround(Hit.ImpactPoint, Hit.ImpactNormal, Pose.GetUnitAxis(EAxis::X), Side);
		return true;
	}

	// Reuse a nearby suspension hit on level ground. Trace independently on slopes, rough ground and after teleports.
	bool ContactOnSide(const USkeletalMeshComponent& Mesh, const FPlacement& Hull, const double Side,
		const TConstArrayView<FTrackGroundSample> Samples, FTransform& Out)
	{
		constexpr double Radius = 65.;
		constexpr double MinUp = 0.99999;
		FVector Contact = Mesh.GetComponentTransform().TransformPosition(Hull.Contact(Side));
		for (const auto& Hit : Samples)
		{
			if (Hit.bHasGround && Hit.Normal.Z >= MinUp && FVector::DistSquared(Hit.Point, Contact) <= FMath::Square(Radius))
			{
				Contact.Z = Hit.Point.Z;
				Out = OnGround(Contact, Hit.Normal, Mesh.GetForwardVector(), Side);
				return true;
			}
		}
		return Ground(Mesh, Hull, Mesh.GetComponentTransform(), Side, Out);
	}

	void SetLook(UNiagaraComponent& Smoke, const FLinearColor& Tint, const float Size, const FVector& Mirror)
	{
		static const FName SizeName(TEXT("User.SizeScale"));
		// The material adds one to these slots, so a primitive without data is white at full opacity.
		constexpr int32 TintSlot = 0;
		Smoke.SetVariableVec2(SizeName, FVector2D(Size, Size));
		Smoke.SetCustomPrimitiveDataVector4(TintSlot, FVector4(Tint.R - 1.f, Tint.G - 1.f, Tint.B - 1.f, Tint.A - 1.f));
		Smoke.SetWorldScale3D(Mirror * Size);
	}

	void Release(UNiagaraComponent* Smoke)
	{
		if (not IsValid(Smoke))
		{
			return;
		}
		Smoke->DeactivateImmediate();
		Smoke->ReleaseToPool();
	}

	UNiagaraComponent* Acquire(UWorld& World, UNiagaraSystem& System, const FTransform& Transform)
	{
		return UNiagaraFunctionLibrary::SpawnSystemAtLocation(&World, &System, Transform.GetLocation(), Transform.Rotator(),
			Transform.GetScale3D(), false, false, ENCPoolMethod::ManualRelease);
	}

	bool Spawn(UWorld& World, UNiagaraSystem& System, const USkeletalMeshComponent& Mesh,
		const FPlacement& Hull, const URTSMoveStartSmokeSettings& Settings, FMoveStartSmokeBurst& Burst)
	{
		TArray<FTrackGroundSample> Samples;
		const auto* Suspension = Mesh.GetOwner()->FindComponentByClass<UTrackSuspensionComponent>();
		if (IsValid(Suspension))
		{
			Suspension->CopyGroundSamples(Samples);
		}
		FTransform LeftGround, RightGround;
		if (not ContactOnSide(Mesh, Hull, Left, Samples, LeftGround) || not ContactOnSide(Mesh, Hull, Right, Samples, RightGround))
		{
			return false;
		}
		auto* LeftSmoke = Acquire(World, System, LeftGround);
		auto* RightSmoke = Acquire(World, System, RightGround);
		if (not IsValid(LeftSmoke) || not IsValid(RightSmoke))
		{
			Release(LeftSmoke);
			Release(RightSmoke);
			return false;
		}
		FLinearColor Tint = FLinearColor::White;
		if (const auto* Surface = World.GetSubsystem<UGroundSurfaceSubsystem>())
		{
			const auto& Look = Surface->GetSmokeLookAt(Mesh.GetOwner()->GetActorLocation());
			Tint = Look.SmokeTint;
			Tint.A = Look.SmokeOpacity;
		}
		const float Size = Hull.Size(Mesh.GetComponentScale().Y, Settings.TrackedSize, Settings.WheeledSize);
#if WITH_DEV_AUTOMATION_TESTS
		Tint = UMoveStartSmoke::TestTint.Get(Tint);
#endif
		SetLook(*LeftSmoke, Tint, Size, LeftGround.GetScale3D());
		SetLook(*RightSmoke, Tint, Size, RightGround.GetScale3D());
		Burst.Left = LeftSmoke;
		Burst.Right = RightSmoke;
		LeftSmoke->Activate(true);
		RightSmoke->Activate(true);
		return true;
	}
}

bool UMoveStartSmoke::GetIsValidSystem(const URTSMoveStartSmokeSettings& Settings)
{
	if (bM_LoadAttempted)
	{
		return IsValid(M_System);
	}
	const FSoftObjectPath Path = Settings.System.ToSoftObjectPath();
	if (not M_Load && not Settings.System.IsValid() && Path.IsValid() && FPackageName::DoesPackageExist(Path.GetLongPackageName()))
	{
		M_Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path);
	}
	if (M_Load && M_Load->IsLoadingInProgress())
	{
		return false;
	}
	bM_LoadAttempted = true;
	M_System = Settings.System.Get();
	M_Load.Reset();
	if (IsValid(M_System))
	{
		return true;
	}
	static bool bReported = false;
	if (not bReported)
	{
		bReported = true;
		UE_LOG(LogTemp, Warning, TEXT("Move start smoke unavailable (%s). Skipping vehicle bursts."), *Path.ToString());
	}
	return false;
}

void UMoveStartSmoke::TryStart(ATrackedTankMaster& Vehicle, const float LateSeconds)
{
	if (not MoveStartSmokeRules::IsFresh(LateSeconds))
	{
		return;
	}
#if WITH_DEV_AUTOMATION_TESTS
	if (ObserveStart)
	{
		ObserveStart(Vehicle);
	}
#endif
	const double Begin = FPlatformTime::Seconds();
	UWorld* World = Vehicle.GetWorld();
	if (not IsValid(World) || not World->IsGameWorld() || World->IsNetMode(NM_DedicatedServer)
		|| not FApp::CanEverRender() || GUsingNullRHI || MoveStartSmoke::Enabled.GetValueOnGameThread() == 0)
	{
		return;
	}
	if (auto* Smoke = World->GetSubsystem<UMoveStartSmoke>())
	{
		Smoke->BeginFrame();
		Smoke->Start(Vehicle, LateSeconds);
		Smoke->RecordWork(Begin);
	}
}

void UMoveStartSmoke::BeginFrame()
{
	if (M_WorkFrame == GFrameCounter)
	{
		return;
	}
	M_WorkFrame = GFrameCounter;
	M_FrameSeconds = 0.;
	M_FocalPixels = 0.;
	auto* World = GetWorld();
	M_Queue.Prune(World->GetTimeSeconds());
	auto* Viewport = World->GetGameViewport();
	const auto* Controller = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	auto* Player = IsValid(Controller) ? Controller->GetLocalPlayer() : nullptr;
	if (not IsValid(Viewport) || not Viewport->Viewport || not IsValid(Player))
	{
		return;
	}
	const auto Window = Viewport->GetWindow();
	FSceneViewProjectionData Data;
	if ((Window && Window->IsWindowMinimized()) || not Player->GetProjectionData(Viewport->Viewport, Data))
	{
		return;
	}
	M_ViewSize = FVector2D(Data.GetConstrainedViewRect().Size());
	M_ViewProjection = Data.ComputeViewProjectionMatrix();
	M_FocalPixels = Data.ProjectionMatrix.M[0][0] * M_ViewSize.X * 0.5;
}

bool UMoveStartSmoke::InCamera(const USkeletalMeshComponent& Mesh, const float MinimumPixels, double& DistanceSquared) const
{
	const FVector4 Clip = M_ViewProjection.TransformFVector4(FVector4(Mesh.Bounds.Origin, 1.));
	if (M_FocalPixels <= 0. || Clip.W <= 0.)
	{
		return false;
	}
	const FVector2D Half = M_ViewSize * 0.5;
	const FVector2D Offset = FVector2D(Clip.X, -Clip.Y) * Half / Clip.W;
	DistanceSquared = Offset.SizeSquared();
	const double Width = Mesh.GetSkeletalMeshAsset()->GetImportedBounds().BoxExtent.Y * 2. * FMath::Abs(Mesh.GetComponentScale().Y);
	return MoveStartSmokeRules::InView(Half + Offset, M_ViewSize, Width * M_FocalPixels / Clip.W, MinimumPixels);
}

void UMoveStartSmoke::RecordWork(const double Begin)
{
	const double Seconds = FPlatformTime::Seconds() - Begin;
	M_FrameSeconds += Seconds;
#if WITH_DEV_AUTOMATION_TESTS
	if (ObserveStart)
	{
		TestStartSeconds += Seconds;
		TestPeakSeconds = FMath::Max(TestPeakSeconds, M_FrameSeconds);
		TestPeakVehicles = FMath::Max(TestPeakVehicles, M_Budget.Frame == GFrameCounter ? M_Budget.Started : 0);
	}
#endif
}

void UMoveStartSmoke::Start(ATrackedTankMaster& Vehicle, const float LateSeconds)
{
	const auto& Settings = *GetDefault<URTSMoveStartSmokeSettings>();
	const int32 Capacity = Settings.MaxActiveVehicles - M_Bursts.Num();
	const double Order = GetWorld()->GetTimeSeconds() - LateSeconds;
	const auto* Mesh = Vehicle.GetTankMesh();
	double Priority = 0.;
	if (Capacity <= 0 || Settings.VehiclesPerFrame <= 0 || (bM_LoadAttempted && not M_System)
		|| not IsValid(Mesh) || not IsValid(Mesh->GetSkeletalMeshAsset()) || not InCamera(*Mesh, Settings.MinimumWidthPixels, Priority)
		|| M_Bursts.ContainsByPredicate([&Vehicle, Order](const FMoveStartSmokeBurst& Burst)
		{
			return Burst.Vehicle.Get() == &Vehicle && MoveStartSmokeRules::IsDuplicate(Order - Burst.OrderSeconds);
		})
		|| not MoveStartSmoke::Visibility(Vehicle).AllowsSmoke())
	{
		return;
	}
	if (not M_Queue.Enqueue({&Vehicle, Priority, Order}, Capacity) || M_Dispatch.IsValid())
	{
		return;
	}
	// Collect the whole MoveUnits batch before choosing the closest vehicles. No subscription while idle.
	M_Dispatch = FWorldDelegates::OnWorldTickEnd.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float)
	{
		if (World == GetWorld())
		{
			Dispatch();
		}
	});
}

void UMoveStartSmoke::Dispatch()
{
	const double Begin = FPlatformTime::Seconds();
	BeginFrame();
	const auto& Settings = *GetDefault<URTSMoveStartSmokeSettings>();
	if (MoveStartSmoke::Enabled.GetValueOnGameThread() == 0 || M_FocalPixels <= 0. || M_Queue.Pending.IsEmpty())
	{
		StopDispatch();
		RecordWork(Begin);
		return;
	}
	if (not GetIsValidSystem(Settings))
	{
		// A cold load shares the same deadline. Never block an order waiting for the asset.
		if (not M_Load)
		{
			StopDispatch();
		}
		RecordWork(Begin);
		return;
	}
	M_Queue.Drain(M_Budget, GFrameCounter, M_Bursts.Num(), Settings.VehiclesPerFrame, Settings.MaxActiveVehicles,
		[this, &Settings](const FQueue::FRequest& Item) { return Play(Item, Settings); },
		[this, Begin]() { return M_FrameSeconds + (FPlatformTime::Seconds() - Begin) >= MoveStartSmokeRules::YieldSeconds; });
	if (M_Queue.Pending.IsEmpty() || M_Bursts.Num() >= Settings.MaxActiveVehicles)
	{
		StopDispatch();
	}
	RecordWork(Begin);
}

bool UMoveStartSmoke::Play(const FQueue::FRequest& Item, const URTSMoveStartSmokeSettings& Settings)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (not MoveStartSmokeRules::IsFresh(float(Now - Item.OrderSeconds)))
	{
		return false;
	}
	auto* Vehicle = Item.Vehicle.Get();
	const auto* Mesh = Vehicle ? Vehicle->GetTankMesh() : nullptr;
	double Priority = 0.;
	if (not IsValid(Mesh) || not IsValid(Mesh->GetSkeletalMeshAsset()) || not InCamera(*Mesh, Settings.MinimumWidthPixels, Priority)
		|| not MoveStartSmoke::Visibility(*Vehicle).AllowsSmoke())
	{
		return false;
	}
	auto* Asset = Mesh->GetSkeletalMeshAsset();
	const auto* Hull = M_Placements.Find(Asset);
	if (not Hull)
	{
		Hull = &M_Placements.Add(Asset, MoveStartSmoke::Placement(*Mesh));
	}
	FMoveStartSmokeBurst Burst;
	Burst.Vehicle = Vehicle;
	Burst.StartSeconds = Now;
	Burst.OrderSeconds = Item.OrderSeconds;
#if WITH_DEV_AUTOMATION_TESTS
	Burst.TestPose = Mesh->GetComponentTransform();
#endif
	if (not MoveStartSmoke::Spawn(*GetWorld(), *M_System, *Mesh, *Hull, Settings, Burst))
	{
		return false;
	}
	M_Bursts.Add(Burst);
	if (M_Bursts.Num() == 1)
	{
		GetWorld()->GetTimerManager().SetTimer(M_Expiry, this, &UMoveStartSmoke::ExpireOldest, MoveStartSmoke::LeaseSeconds, false);
	}
	return true;
}

void UMoveStartSmoke::StopDispatch()
{
	FWorldDelegates::OnWorldTickEnd.Remove(M_Dispatch);
	M_Dispatch.Reset();
	M_Queue.Pending.Reset();
}

void UMoveStartSmoke::HideUnseen(TSet<FPrimitiveComponentId>& Hidden)
{
	for (auto& Burst : M_Bursts)
	{
		auto* Vehicle = Burst.Vehicle.Get();
		const auto* Mesh = Vehicle ? Vehicle->GetTankMesh() : nullptr;
		Burst.bVisible = Burst.bVisible && MoveStartSmoke::Enabled.GetValueOnGameThread() != 0
			&& IsValid(Mesh) && not Hidden.Contains(Mesh->GetPrimitiveSceneId())
			&& MoveStartSmokeRules::KeepVisible(Burst.bVisible, MoveStartSmoke::Visibility(*Vehicle));
		if (Burst.bVisible)
		{
			continue;
		}
		if (const auto* Smoke = Burst.Left.Get())
		{
			Hidden.Add(Smoke->GetPrimitiveSceneId());
		}
		if (const auto* Smoke = Burst.Right.Get())
		{
			Hidden.Add(Smoke->GetPrimitiveSceneId());
		}
	}
}

void UMoveStartSmoke::ExpireOldest()
{
	const double Now = GetWorld()->GetTimeSeconds();
	int32 Count = 0;
	for (const auto& Burst : M_Bursts)
	{
		const float Remaining = float(Burst.StartSeconds + MoveStartSmoke::LeaseSeconds - Now);
		if (Remaining > KINDA_SMALL_NUMBER)
		{
			GetWorld()->GetTimerManager().SetTimer(M_Expiry, this, &UMoveStartSmoke::ExpireOldest, Remaining, false);
			break;
		}
		MoveStartSmoke::Release(Burst.Left.Get());
		MoveStartSmoke::Release(Burst.Right.Get());
		++Count;
	}
	M_Bursts.RemoveAt(0, Count, EAllowShrinking::No);
}

void UMoveStartSmoke::Deinitialize()
{
	StopDispatch();
	M_Load.Reset();
	GetWorld()->GetTimerManager().ClearTimer(M_Expiry);
	for (const auto& Burst : M_Bursts)
	{
		MoveStartSmoke::Release(Burst.Left.Get());
		MoveStartSmoke::Release(Burst.Right.Get());
	}
	M_Bursts.Reset();
	Super::Deinitialize();
}
