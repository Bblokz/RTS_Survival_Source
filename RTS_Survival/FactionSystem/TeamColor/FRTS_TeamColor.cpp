// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FRTS_TeamColor.h"
#include "ProfilingDebugging/ScopedTimers.h"
#include "TeamChevron/FTeamChevronPlacements.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"

#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "EngineUtils.h"
#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/FactionSystem/FactionSelection/FactionBanner/FactionBanner.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace RTSMatchRegistration
{
	void QueuePaint(UMeshComponent& Mesh, const FVector4& Value);
}

namespace RTSMatchPaint
{
#if RTS_WITH_MAP_TESTS
	double Seconds = 0;
#endif

	bool IsCurrent(const UPrimitiveComponent& Primitive, const int32 Index, const FVector4& Color)
	{
		const auto& Data = Primitive.GetCustomPrimitiveData().Data;
		return Data.IsValidIndex(Index + 3) && Data[Index] == float(Color.X) && Data[Index + 1] == float(Color.Y)
			&& Data[Index + 2] == float(Color.Z) && Data[Index + 3] == float(Color.W);
	}

	void Write(UPrimitiveComponent& Primitive, const FVector4& Color)
	{
		// Without a colour the materials skip their paint, so the place of the chevron does not matter.
		if (Color.W > 0.)
		{
			FTeamChevronPlacements::WriteToPrimitive(Primitive);
		}
		Primitive.SetCustomPrimitiveDataVector4(FRTS_TeamColor::TeamColorPrimitiveDataIndex, Color);
	}
}

namespace TeamColorConstants
{
	// The owning player index of the human player.
	constexpr int32 PlayerIndex = 1;
}

void FRTS_TeamColor::ApplyPlayerTeamColorToActor(AActor* Actor)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		RefreshPlayerTeamColorOnActor(Actor);
		return;
	}
	if (not IsValid(Actor) || not GetIsOwnedByPlayer(Actor))
	{
		return;
	}
	const FLinearColor TeamColor = GetPlayerTeamColor(Actor);
	// Without a colour the primitive data stays unset: the camo is untouched, exactly as before team colours existed.
	if (TeamColor.A <= 0.f)
	{
		return;
	}
	SetTeamColorOnActorAndChildren(Actor, TeamColor);
}

void FRTS_TeamColor::RefreshPlayerTeamColorOnActor(AActor* Actor)
{
	if (not IsValid(Actor))
	{
		return;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		RefreshTeamColorForOwningPlayer(Actor, ResolveOwner(Actor));
		return;
	}
	const FLinearColor TeamColor = GetIsOwnedByPlayer(Actor) ? GetPlayerTeamColor(Actor) : FLinearColor::Transparent;
	SetTeamColorOnActorAndChildren(Actor, TeamColor);
}

void FRTS_TeamColor::RefreshTeamColorForOwningPlayer(AActor* Actor, const int32 OwningPlayer)
{
	if (not IsValid(Actor))
	{
		return;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		if (const auto* const Slots = URTSPlayerStatesSubsystem::Match(Actor->GetWorld()))
		{
			PaintMatchActor(*Actor, Slots->Paint(OwningPlayer));
		}
		return;
	}
	const bool bIsPlayerOwned = OwningPlayer == TeamColorConstants::PlayerIndex;
	const FLinearColor TeamColor = bIsPlayerOwned ? GetPlayerTeamColor(Actor) : FLinearColor::Transparent;
	SetTeamColorOnActorAndChildren(Actor, TeamColor);
}

void FRTS_TeamColor::RefreshSoldierTeamColor(const ASquadUnit& Soldier)
{
	USkeletalMeshComponent* const Body = Soldier.GetMesh();
	if (FRTSPlayers::HasMatchRoles() || not IsValid(Body))
	{
		return;
	}
	const FLinearColor TeamColor = GetIsOwnedByPlayer(&Soldier) ? GetPlayerTeamColor(&Soldier) : FLinearColor::Transparent;
	// Most soldiers have nothing to clear: their primitive data was never written.
	if (TeamColor.A <= 0.f && Body->GetCustomPrimitiveData().Data.Num() <= TeamColorPrimitiveDataIndex)
	{
		return;
	}
	Body->SetCustomPrimitiveDataVector4(TeamColorPrimitiveDataIndex,
	                                    FVector4(TeamColor.R, TeamColor.G, TeamColor.B, TeamColor.A));
}

void FRTS_TeamColor::ApplyPlayerTeamColorToWorldVehicles(const UObject* WorldContextObject)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		return;
	}
	UWorld* const World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return;
	}
	const FLinearColor TeamColor = GetPlayerTeamColor(WorldContextObject);
	for (TActorIterator<ATankMaster> TankIterator(World); TankIterator; ++TankIterator)
	{
		ATankMaster* const Tank = *TankIterator;
		if (IsValid(Tank) && GetIsOwnedByPlayer(Tank))
		{
			SetTeamColorOnActorAndChildren(Tank, TeamColor);
		}
	}
	for (TActorIterator<ATeamWeapon> TeamWeaponIterator(World); TeamWeaponIterator; ++TeamWeaponIterator)
	{
		ATeamWeapon* const TeamWeapon = *TeamWeaponIterator;
		if (IsValid(TeamWeapon) && GetIsOwnedByPlayer(TeamWeapon))
		{
			SetTeamColorOnActorAndChildren(TeamWeapon, TeamColor);
		}
	}
	// Guns on building expansions, which no unit reaches; vehicle turrets get the same colour a second time.
	for (TActorIterator<ACPPTurretsMaster> TurretIterator(World); TurretIterator; ++TurretIterator)
	{
		ACPPTurretsMaster* const Turret = *TurretIterator;
		if (IsValid(Turret) && Turret->GetOwningPlayer() == TeamColorConstants::PlayerIndex)
		{
			SetTeamColorOnActorAndChildren(Turret, TeamColor);
		}
	}
	for (TActorIterator<ASquadUnit> SoldierIterator(World); SoldierIterator; ++SoldierIterator)
	{
		const ASquadUnit* const Soldier = *SoldierIterator;
		if (IsValid(Soldier))
		{
			RefreshSoldierTeamColor(*Soldier);
		}
	}
	for (TActorIterator<AFactionBanner> BannerIterator(World); BannerIterator; ++BannerIterator)
	{
		FRTS_FactionFlags::PaintFlags(**BannerIterator, TeamColor);
	}
}

FLinearColor FRTS_TeamColor::GetPlayerTeamColor(const UObject* WorldContextObject)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(WorldContextObject ? WorldContextObject->GetWorld() : nullptr);
		return Slots ? Slots->Paint(Slots->Viewer()) : FLinearColor::Transparent;
	}
	const URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(WorldContextObject);
	if (not IsValid(GameInstance))
	{
		return FLinearColor::Transparent;
	}
	return GameInstance->GetPlayerTeamColor();
}

FLinearColor FRTS_TeamColor::GetTeamColorOfPlayer(const UObject* WorldContextObject, const int32 OwningPlayer)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(
			IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr);
		return Slots ? Slots->Paint(OwningPlayer) : FLinearColor::Transparent;
	}
	return OwningPlayer == TeamColorConstants::PlayerIndex
		       ? GetPlayerTeamColor(WorldContextObject)
		       : FLinearColor::Transparent;
}

void FRTS_TeamColor::SetTeamColorOnActorAndChildren(const AActor* TargetActor, const FLinearColor& TeamColor)
{
	if (not IsValid(TargetActor))
	{
		return;
	}
	const FVector4 TeamColorData(TeamColor.R, TeamColor.G, TeamColor.B, TeamColor.A);
	const bool bMatchPaint = FRTSPlayers::HasMatchRoles();
	TInlineComponentArray<UActorComponent*> Components(TargetActor);
	for (UActorComponent* EachComponent : Components)
	{
		if (UPrimitiveComponent* const Primitive = Cast<UPrimitiveComponent>(EachComponent))
		{
			if (not bMatchPaint || not RTSMatchPaint::IsCurrent(*Primitive, TeamColorPrimitiveDataIndex, TeamColorData))
			{
				RTSMatchPaint::Write(*Primitive, TeamColorData);
			}
			continue;
		}
		// Turrets are child actors; recursion also reaches child actors nested in those.
		UChildActorComponent* const ChildActorComponent = Cast<UChildActorComponent>(EachComponent);
		if (IsValid(ChildActorComponent))
		{
			SetTeamColorOnActorAndChildren(ChildActorComponent->GetChildActor(), TeamColor);
		}
	}
}

bool FRTS_TeamColor::GetIsOwnedByPlayer(const AActor* Actor)
{
	const URTSComponent* const RTSComponent = Actor->FindComponentByClass<URTSComponent>();
	return IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == TeamColorConstants::PlayerIndex;
}

int32 FRTS_TeamColor::ResolveOwner(const AActor* Actor)
{
	if (not IsValid(Actor))
	{
		return INDEX_NONE;
	}
	if (const auto* const Point = Cast<ASupplyPoint>(Actor))
	{
		return Point->GetOwningPlayer();
	}
	// Native health objects only cache their component after initialization.
	if (const auto* const Component = Actor->FindComponentByClass<URTSComponent>())
	{
		return Component->GetOwningPlayer();
	}
	constexpr int32 MaxAttachmentDepth = 4;
	const AActor* Parent = Actor;
	for (int32 Depth = 0; Depth < MaxAttachmentDepth; ++Depth)
	{
		const AActor* const ChildParent = Parent->GetParentActor();
		Parent = ChildParent ? ChildParent : Parent->GetAttachParentActor();
		if (not IsValid(Parent))
		{
			break;
		}
		if (const auto* const Point = Cast<ASupplyPoint>(Parent))
		{
			return Point->GetOwningPlayer();
		}
		if (const auto* const Component = Parent->FindComponentByClass<URTSComponent>())
		{
			return Component->GetOwningPlayer();
		}
	}
	return INDEX_NONE;
}

FLinearColor FRTS_TeamColor::IconForActor(const AActor* Actor, const FLinearColor& Default)
{
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(IsValid(Actor) ? Actor->GetWorld() : nullptr);
	const int32 Owner = Slots ? ResolveOwner(Actor) : INDEX_NONE;
	return Owner == INDEX_NONE ? Default : Slots->Icon(Owner);
}

void FRTS_TeamColor::RefreshMatchPrimitive(UActorComponent* Component, const TOptional<FVector4>& Paint)
{
	if (not IsInGameThread() || not IsValid(Component))
	{
		return;
	}
	auto* const Primitive = Cast<UMeshComponent>(Component);
	if (not Primitive)
	{
		return;
	}
	if (Paint.IsSet())
	{
		if (not RTSMatchPaint::IsCurrent(*Primitive, TeamColorPrimitiveDataIndex, Paint.GetValue()))
		{
			RTSMatchPaint::Write(*Primitive, Paint.GetValue());
		}
		return;
	}
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(Primitive->GetWorld());
	const int32 Owner = Slots ? ResolveOwner(Primitive->GetOwner()) : INDEX_NONE;
	if (Owner == INDEX_NONE)
	{
		return;
	}
	const FLinearColor Color = Slots->Paint(Owner);
	const FVector4 Value(Color.R, Color.G, Color.B, Color.A);
	if (not RTSMatchPaint::IsCurrent(*Primitive, TeamColorPrimitiveDataIndex, Value))
	{
		RTSMatchPaint::Write(*Primitive, Value);
	}
}

void FRTS_TeamColor::RefreshMatchChild(AActor* Child)
{
	if (not IsValid(Child) || not FRTSPlayers::HasMatchRoles())
	{
		return;
	}
	WatchCapture(*Child);
	const int32 Owner = ResolveOwner(Child);
	if (Owner != INDEX_NONE)
	{
		RefreshTeamColorForOwningPlayer(Child, Owner);
	}
	if (auto* const Parent = Child->GetParentComponent())
	{
		// UE broadcasts spawn before a child finishes its construction script.
		Parent->OnChildActorCreated().AddWeakLambda(Child, [](AActor* Created)
		{
			RefreshPlayerTeamColorOnActor(Created);
		});
	}
}

void FRTS_TeamColor::WatchCapture(AActor& Actor)
{
	auto* const Point = Cast<ASupplyPoint>(&Actor);
	auto* const World = Actor.GetWorld();
	if (not Point || not URTSPlayerStatesSubsystem::Match(World))
	{
		return;
	}
	auto* const Table = World->GetSubsystem<URTSPlayerStatesSubsystem>();
	if (Point->OnSupplyPointOwnerChanged.IsBoundToObject(Table))
	{
		return;
	}
	Point->OnSupplyPointOwnerChanged.AddWeakLambda(Table, [](ASupplyPoint* Changed, uint8)
	{
		if (IsValid(Changed) && URTSPlayerStatesSubsystem::Match(Changed->GetWorld()))
		{
			RefreshTeamColorForOwningPlayer(Changed, Changed->GetOwningPlayer());
		}
	});
	RefreshTeamColorForOwningPlayer(Point, Point->GetOwningPlayer());
}

void FRTS_TeamColor::PaintMatchActor(AActor& Actor, const FLinearColor& Paint)
{
#if RTS_WITH_MAP_TESTS
	FScopedDurationTimer PaintTime(RTSMatchPaint::Seconds);
#endif
	// Walk registered components in place, including nested child actors. No per-actor
	// component array, and collision shapes have no material colour to refresh.
	const FVector4 Value(Paint.R, Paint.G, Paint.B, Paint.A);
	const auto Apply = [&Value](UMeshComponent* Mesh)
	{
		if (not IsValid(Mesh))
		{
			return;
		}
		RTSMatchRegistration::QueuePaint(*Mesh, Value);
	};
	Actor.ForEachComponent<UMeshComponent>(true, Apply);
	TArray<AActor*> Attached;
	Actor.GetAttachedActors(Attached);
	for (const AActor* const Attachment : Attached)
	{
		if (IsValid(Attachment) && Attachment->IsA<AInfantryWeaponMaster>())
		{
			Attachment->ForEachComponent<UMeshComponent>(true, Apply);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/StaticMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPaintGuardTest, "RTS.Net.Slots.PrimitiveChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPaintGuardTest::RunTest(const FString&)
{
	auto* const Primitive = NewObject<UStaticMeshComponent>();
	const FVector4 Blue(0., 0., 1., 1.);
	TestFalse(TEXT("Spawn needs colour"), RTSMatchPaint::IsCurrent(*Primitive, 0, Blue));
	Primitive->SetCustomPrimitiveDataVector4(0, Blue);
	TestTrue(TEXT("Repeated notification has no write"), RTSMatchPaint::IsCurrent(*Primitive, 0, Blue));
	TestFalse(TEXT("Changed owner"), RTSMatchPaint::IsCurrent(*Primitive, 0, FVector4(1., 0., 0., 1.)));
	return true;
}
#endif
