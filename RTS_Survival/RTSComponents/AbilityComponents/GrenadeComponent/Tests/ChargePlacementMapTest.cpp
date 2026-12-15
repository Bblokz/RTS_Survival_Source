// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "GrenadeTestHelpers.h"
#include "Components/TextRenderComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "Misc/DelayedAutoRegister.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAISettings.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionTypes/FieldConstructionTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/BreachCharge/BreachChargeComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace ChargePlacementTest
{
	constexpr auto ChargeType = EGrenadeAbilityType::BreachCharge;
	constexpr int32 CooldownSeconds = 200;
	constexpr float FuseSeconds = 4.f;
	constexpr float ArmorPen = 30.f;
	constexpr float TimeoutSeconds = 120.f;
	constexpr float StartDelay = 4.f;
	constexpr float SettleSeconds = 2.f;
	constexpr float DamageWaitSeconds = 0.6f;
	constexpr float TimeTolerance = 0.2f;
	constexpr float DropTolerance = 10.f;
	constexpr float WalkDistance = 1500.f;
	constexpr float FriendlyDistance = 250.f;
	constexpr float ReserveDistance = 1600.f;
	constexpr float TargetDistance = 220.f;
	constexpr float TestHealth = 2000.f;
	constexpr uint8 Friendly = 1;
	constexpr uint8 Hostile = 2;

	enum ESquad : uint8
	{
		Scavengers, Engineers, Bazookas, Target, Count
	};
	const TCHAR* const Paths[Count] = {
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers.Squad_Ger_Scavengers_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_HazmatEngineers.Rus_Squad_HazmatEngineers_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_HazmatBazooka.Rus_Squad_HazmatBazooka_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C")
	};

	float Health(ASquadController& Squad)
	{
		float Total = 0.f;
		for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
		{
			const UHealthComponent* Component = IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
			Total += IsValid(Component) ? Component->GetCurrentHealth() : 0.f;
		}
		return Total;
	}

	bool InRange(ASquadController& Squad, const FVector& Location, const float Range)
	{
		for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
		{
			if (FGrenadeTestHelpers::GetIsLivingSoldier(Soldier) &&
				FVector::Dist(Soldier->GetActorLocation(), Location) <= Range)
			{
				return true;
			}
		}
		return false;
	}

	void Silence(ASquadController& Squad)
	{
		for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
		{
			if (FGrenadeTestHelpers::GetIsLivingSoldier(Soldier) && Soldier->GetIsValidWeapon())
			{
				Soldier->GetInfantryWeapon()->DisableWeaponSearch(false, false);
			}
		}
	}

	/** @brief Exercise the squad command and actual spawned Blueprints in -game on RTS_ToCopySmall. */
	struct FScenario
	{
		TWeakObjectPtr<ACPPController> Player;
		TWeakObjectPtr<ASquadController> Squads[Count];
		TWeakObjectPtr<AGrenadeActor> Charge;
		FVector Location = FVector::ZeroVector;
		double Started = FPlatformTime::Seconds();
		float SpawnTime = -1.f;
		float ArmedTime = -1.f;
		float DetonatedTime = -1.f;
		float Before[Count] = {};
		TSet<FString> Digits;
		TWeakObjectPtr<UTextureRenderTarget2D> Picture;
		bool bIssued = false;
		bool bFailed = false;
		bool bFinished = false;

		void Check(const bool bPassed, const TCHAR* Message)
		{
			bFailed |= not bPassed;
			UE_LOG(LogTemp, Display, TEXT("CHARGE_PLACEMENT %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), Message);
		}

		void Spawn(UWorld& World)
		{
			if (FPlatformTime::Seconds() - Started < StartDelay || not FGrenadeTestHelpers::TryStartGame(World, Player) ||
				not FGrenadeTestHelpers::FindTestSpot(World, TEXT("ChargeAt="), Location))
			{
				return;
			}
			GetMutableDefault<UEnemyUnitAbilityAISettings>()->bEnabled = false;
			const FVector Offsets[Count] = {
				FVector(-WalkDistance, 0., 0.), FVector(0., FriendlyDistance, 0.),
				FVector(0., ReserveDistance, 0.), FVector(TargetDistance, 0., 0.)
			};
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Squads[Index] = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
					World, Paths[Index], FTransform(Location + Offsets[Index]), Index == Target ? Hostile : Friendly));
				Check(Squads[Index].IsValid(), Paths[Index]);
			}
			SpawnTime = World.GetTimeSeconds();
			if (FParse::Param(FCommandLine::Get(), TEXT("ChargePictures")))
			{
				ASceneCapture2D* Capture = nullptr;
				UTextureRenderTarget2D* TargetTexture = nullptr;
				constexpr float ViewAngle = 65.f;
				if (FGrenadeTestHelpers::CreateCaptureCamera(World, ViewAngle, Capture, TargetTexture))
				{
					FGrenadeTestHelpers::AimLikeGameCamera(*Capture, Location);
					Picture = TargetTexture;
				}
			}
		}

		void CheckCard(ASquadController& Squad, const int32 Index)
		{
			const UBreachChargeComponent* Component = Squad.FindComponentByClass<UBreachChargeComponent>();
			Check(IsValid(Component), TEXT("Blueprint carries charge component"));
			if (not IsValid(Component))
			{
				return;
			}
			const FBreachChargeSettings& Settings = Component->ChargeSettings;
			const TArray<FUnitAbilityEntry> Entries = Squad.GetUnitAbilityEntries();
			const int32 Slot = Entries.IndexOfByPredicate([](const FUnitAbilityEntry& Entry)
			{
				return Entry.AbilityId == EAbilityID::IdThrowGrenade && Entry.CustomType == static_cast<int32>(ChargeType);
			});
			UE_LOG(LogTemp, Display, TEXT("CHARGE_PLACEMENT squad=%s slot=%d preferred=%d damage=%.1f radius=%.1f shock=%.1f"),
				*Squad.GetName(), Slot, Settings.PreferredAbilityIndex, Settings.Damage, Settings.DamageRadius, Settings.ShockRadius);
			Check(Entries.IsValidIndex(Slot) && Slot == Settings.PreferredAbilityIndex &&
				Entries[Slot].CooldownDuration == CooldownSeconds, TEXT("preferred slot and cooldown"));
			Check(Settings.CountdownSeconds == FuseSeconds && Settings.ArmorPenetration == ArmorPen &&
				Settings.DamageRadius == Component->GetGrenadeAoeRange(), TEXT("fuse, penetration and radius"));
			if (Index == Scavengers)
			{
				Check(not Entries.ContainsByPredicate([](const FUnitAbilityEntry& Entry)
				{
					return Entry.AbilityId == EAbilityID::IdFieldConstruction &&
						Entry.CustomType == static_cast<int32>(EFieldConstructionType::GerBarbedWire);
				}), TEXT("Scavengers no longer build wire"));
			}
			if (Index == Bazookas)
			{
				Check(Squad.GetUnitAbilities().Contains(EAbilityID::IdGrapple), TEXT("Grapple preserved"));
			}
		}

		void Issue()
		{
			for (int32 Index = 0; Index < Target; ++Index)
			{
				CheckCard(*Squads[Index], Index);
			}
			// Leave survivors so that an enemy knockdown can be observed independently of damage.
			for (ASquadUnit* Soldier : Squads[Target]->GetSquadUnitsChecked())
			{
				UHealthComponent* Component = IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
				if (IsValid(Component))
				{
					Component->SetMaxHealth(TestHealth);
					Component->SetCurrentHealth(TestHealth);
				}
			}
			if (bFailed)
			{
				bFinished = true;
				return;
			}
			Check(Squads[Scavengers]->ThrowGrenade(Location, true, ChargeType) == ECommandQueueError::NoError,
				TEXT("location command accepted"));
			if (FParse::Param(FCommandLine::Get(), TEXT("ChargeEarlyArrival")))
			{
				// Reproduce a formation member reporting completion while the planter is still walking.
				const TArray<ASquadUnit*> Soldiers = Squads[Scavengers]->GetSquadUnitsChecked();
				UBreachChargeComponent* ChargeComponent = Squads[Scavengers]->FindComponentByClass<UBreachChargeComponent>();
				if (Soldiers.IsEmpty() || not IsValid(ChargeComponent))
				{
					Check(false, TEXT("early arrival test setup"));
					bFinished = true;
					return;
				}
				Check(not InRange(*Squads[Scavengers], Location, ChargeComponent->GetThrowRange()),
					TEXT("early arrival before any soldier is in range"));
				ChargeComponent->OnSquadUnitArrivedAtThrowLocation(Soldiers[0]);
			}
			bIssued = true;
		}

		void FindCharge(UWorld& World)
		{
			for (TActorIterator<AGrenadeActor> Actor(&World); Actor; ++Actor)
			{
				if (Actor->GetGrenadeState() != EGrenadeActorState::Fusing)
				{
					continue;
				}
				Charge = *Actor;
				ArmedTime = World.GetTimeSeconds();
				break;
			}
			if (not Charge.IsValid())
			{
				return;
			}
			const UBreachChargeComponent* Component = Squads[Scavengers]->FindComponentByClass<UBreachChargeComponent>();
			if (not IsValid(Component))
			{
				Check(false, TEXT("charge component present at placement"));
				bFinished = true;
				return;
			}
			const FBreachChargeSettings& Settings = Component->ChargeSettings;
			Check(FVector::Dist2D(Charge->GetActorLocation(), Location) < DropTolerance &&
				InRange(*Squads[Scavengers], Location, Settings.PlacementRange), TEXT("soldier walked to placement"));
			Check(not Component->GetCanThrowGrenadeNow(), TEXT("cannot repeat during cooldown"));
			Check(InRange(*Squads[Engineers], Location, Settings.DamageRadius), TEXT("friendly inside radius"));
			Check(InRange(*Squads[Target], Location, Settings.DamageRadius), TEXT("enemy inside radius"));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Before[Index] = Health(*Squads[Index]);
			}
		}

		void WatchFuse(UWorld& World)
		{
			if (not Charge.IsValid())
			{
				Check(false, TEXT("pooled charge remains valid"));
				bFinished = true;
				return;
			}
			if (Charge->GetGrenadeState() != EGrenadeActorState::Fusing)
			{
				DetonatedTime = World.GetTimeSeconds();
				Check(FMath::IsNearlyEqual(DetonatedTime - ArmedTime, FuseSeconds, TimeTolerance),
					TEXT("four seconds from planting to detonation"));
				Check(Digits.Num() == static_cast<int32>(FuseSeconds), TEXT("four distinct visible countdown digits"));
				Check(Charge->IsHidden() && Charge->GetFuseWarningRadiusId() == INDEX_NONE, TEXT("warnings cleared"));
				return;
			}
			const UTextRenderComponent* Label = Charge->FindComponentByClass<UTextRenderComponent>();
			const URTSRadiusPoolSubsystem* Pool = World.GetSubsystem<URTSRadiusPoolSubsystem>();
			if (IsValid(Label) && Label->IsVisible() && not Charge->IsHidden() && IsValid(Pool) &&
				Pool->GetIsRTSRadiusIdActive(Charge->GetFuseWarningRadiusId()))
			{
				const FString Digit = Label->Text.ToString();
				if (not Digits.Contains(Digit))
				{
					UE_LOG(LogTemp, Display, TEXT("CHARGE_PLACEMENT digit=%s elapsed=%.2f"), *Digit, World.GetTimeSeconds() - ArmedTime);
					Digits.Add(Digit);
					SavePicture(World, FString::Printf(TEXT("Charge%d.png"), Digits.Num()));
				}
			}
		}

		void SavePicture(UWorld& World, const FString& Filename) const
		{
			UTextureRenderTarget2D* Texture = Picture.Get();
			if (not IsValid(Texture))
			{
				return;
			}
			const FString Directory = FPaths::ProjectSavedDir() / TEXT("ChargePlacement");
			IFileManager::Get().MakeDirectory(*Directory, true);
			FGrenadeTestHelpers::SaveCapture(World, *Texture, Directory, Filename);
		}

		void CheckBlast()
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const float Damage = Before[Index] - Health(*Squads[Index]);
				const UBehaviourComp* Behaviour = Squads[Index]->GetBehaviourComponentOfSquad();
				const UBehSquadKnockedDown* Fall = IsValid(Behaviour) ? Cast<UBehSquadKnockedDown>(
					Behaviour->GetBehaviourByClass(UBehSquadKnockedDown::StaticClass())) : nullptr;
				const int32 Fallen = IsValid(Fall) ? Fall->GetKnockedDownCount() : 0;
				const bool bShocked = UBehSquadSuppressed::GetIsSquadSuppressed(*Squads[Index]);
				UE_LOG(LogTemp, Display, TEXT("CHARGE_PLACEMENT squad=%d damage=%.1f thrown=%d shocked=%d"),
					Index, Damage, Fallen, bShocked);
				Check(Index == Target ? Damage > 0.f && Fallen > 0 && bShocked :
					FMath::IsNearlyZero(Damage) && Fallen == 0 && not bShocked, TEXT("hostile-only blast"));
			}
			bFinished = true;
		}

		void Step(UWorld& World)
		{
			if (SpawnTime < 0.f)
			{
				Spawn(World);
				return;
			}
			FGrenadeTestHelpers::KeepGameRunning(World, Player.Get());
			for (const TWeakObjectPtr<ASquadController>& Squad : Squads)
			{
				if (not Squad.IsValid() || not Squad->GetIsSquadFullyLoadedAndInitialized())
				{
					return;
				}
				Silence(*Squad);
			}
			if (World.GetTimeSeconds() - SpawnTime < SettleSeconds)
			{
				return;
			}
			if (not bIssued)
			{
				Issue();
			}
			else if (ArmedTime < 0.f)
			{
				FindCharge(World);
			}
			else if (DetonatedTime < 0.f)
			{
				WatchFuse(World);
			}
			else if (World.GetTimeSeconds() - DetonatedTime >= DamageWaitSeconds)
			{
				SavePicture(World, TEXT("AfterBlast.png"));
				CheckBlast();
			}
		}

		bool Tick()
		{
			if (FPlatformTime::Seconds() - Started > TimeoutSeconds)
			{
				Check(false, TEXT("timeout"));
				bFinished = true;
			}
			if (GEngine && not bFinished)
			{
				for (const FWorldContext& Context : GEngine->GetWorldContexts())
				{
					UWorld* World = Context.World();
					if (IsValid(World) && World->IsGameWorld() && World->HasBegunPlay())
					{
						Step(*World);
						break;
					}
				}
			}
			if (not bFinished)
			{
				return true;
			}
			UE_LOG(LogTemp, Display, TEXT("CHARGE_PLACEMENT RESULT %s"), bFailed ? TEXT("FAIL") : TEXT("PASS"));
			FPlatformMisc::RequestExit(false);
			return false;
		}
	};
}

static FDelayedAutoRegisterHelper GRegisterChargePlacementTest(EDelayedRegisterRunPhase::EndOfEngineInit, []()
{
	if (not FParse::Param(FCommandLine::Get(), TEXT("ChargePlacementValidate")))
	{
		return;
	}
	const auto Scenario = MakeShared<ChargePlacementTest::FScenario>();
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Scenario](float)
	{
		return Scenario->Tick();
	}));
});
#endif
