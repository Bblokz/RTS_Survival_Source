// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of the play test for the film test of the map: a camera flight, a title, the words of the end screen, a crate,
// strikes and a capture point. The test captures the bunker itself. That the air drop patrols, the check of the forces sees.

#include "WorldBuilderPlayTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/GameUI/LocationIntro/W_LocationIntro.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Missions/MissionDebrief/W_MissionEnd.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/FlareAimAbility/FlareProjectile.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireManager/RTSFireManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderStrikeAbilities.h"
#include "WorldBuilderEditorTestPlaces.h"
#include "WorldBuilderTestChecks.h"

namespace WorldBuilderPlayTestFilmsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;

	constexpr int32 Human = 1;

	bool GetIsFilmTest(const FWorldBuilderTrigger& Trigger) { return Trigger.Name.StartsWith(FilmTestName); }

	bool GetIsAt(const AActor& Actor, const FVector2D& Place, const double RadiusCm)
	{
		return FVector2D::Distance(FVector2D(Actor.GetActorLocation()), Place) < RadiusCm;
	}

	template <typename ActorType>
	ActorType* FindAt(const UWorld& World, const FVector2D& Place, const double RadiusCm)
	{
		for (TActorIterator<ActorType> Each(&World); Each; ++Each)
		{
			if (GetIsAt(**Each, Place, RadiusCm))
			{
				return *Each;
			}
		}
		return nullptr;
	}

	/** @return Whether a fire was put there; without graphics its flames never become active. */
	bool GetHasFire(const UWorld& World, const FVector2D& Place, const double RadiusCm)
	{
		TActorIterator<ARTSFireManager> Manager(&World);
		TArray<UNiagaraComponent*> Fires;
		if (Manager)
		{
			Manager->GetComponents<UNiagaraComponent>(Fires);
		}
		return Fires.ContainsByPredicate([&Place, RadiusCm](const UNiagaraComponent* Fire)
		{
			return FVector2D::Distance(FVector2D(Fire->GetComponentLocation()), Place) < RadiusCm;
		});
	}

	/** @return How often the player can still call the strike of the test, or 0 without its button. */
	int32 CountGivenStrikes(const UWorld& World)
	{
		constexpr bool bIsSoviet = false;
		const EGlobalAbility Wanted = WorldBuilderStrikeAbilities::Get(GivenStrike, bIsSoviet);
		const UGlobalAbilitiesManager* const Manager = GlobalAirDelivery::Manager(&World, Human);
		int32 Left = 0;
		for (const UGlobalAbility* const Ability : IsValid(Manager) ? Manager->GetLoadedAbilities() : TArray<TObjectPtr<UGlobalAbility>>())
		{
			// The commander may have the same one, without a number.
			const bool bIsGiven = IsValid(Ability) && Ability->GetAbilityType() == Wanted;
			Left = bIsGiven ? FMath::Max(Left, Ability->GetRemainingCharges()) : Left;
		}
		return Left;
	}
}

void UWorldBuilderPlayTestSubsystem::WatchFilms()
{
	using namespace WorldBuilderPlayTestFilmsPrivate;
	constexpr double NearCm = 1500.0;
	// The plane drops its flares along a line.
	constexpr double FlareLineCm = 9000.0;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const int32 First = M_WatchedMap->Mission.Triggers.IndexOfByPredicate(GetIsFilmTest);
	if (First == INDEX_NONE || Mission->CountTriggerRuns(First) == 0)
	{
		return;
	}
	const ASupplyCratePickup* const Crate = bM_HasSeenCrate ? nullptr : FindAt<ASupplyCratePickup>(*GetWorld(), CratePlace, NearCm);
	bM_HasSeenCrate |= IsValid(Crate) && Crate->GetCrateResources().FindRef(ERTSResourceType::Resource_Metal) == CrateAmount;
	bM_HasSeenFlares = bM_HasSeenFlares || IsValid(FindAt<AFlareProjectile>(*GetWorld(), CratePlace, FlareLineCm));
	bM_HasSeenMines = bM_HasSeenMines || IsValid(FindAt<AFieldMine>(*GetWorld(), MinePlace, FlareLineCm));
	bM_HasSeenFire = bM_HasSeenFire || GetHasFire(*GetWorld(), FirePlace, FlareLineCm);
	// Not at the start: its gun could then hit the enemy that the trap of the other test waits for.
	const bool bMayCapture = not bM_HasBegunCapture && Mission->GetFilms().GetBegun() > 0;
	ACaptureActor* const Bunker = bMayCapture ? FindAt<ACaptureActor>(*GetWorld(), CapturePlace, NearCm) : nullptr;
	if (IsValid(Bunker))
	{
		// As a squad does when it has reached the bunker.
		bM_HasBegunCapture = true;
		Bunker->OnCaptureByPlayer(Human);
	}
	if (not Mission->GetFilms().GetIsPlaying())
	{
		return;
	}
	const APlayerCameraManager* const Camera = GetWorld()->GetFirstPlayerController()->PlayerCameraManager;
	bM_HasSeenFlight |= FVector2D::Distance(FVector2D(Camera->GetCameraLocation()), FlightPlace) < FlareLineCm;
	if (not bM_HasSeenTitle && WorldBuilderTestChecks::GetIsShown(*GetWorld(), *UW_LocationIntro::StaticClass(), TitleWords))
	{
		bM_HasSeenTitle = true;
		M_TitleSeenSeconds = FPlatformTime::Seconds();
	}
	// By then the screen is no longer black and both lines are written.
	constexpr double FadeInSeconds = 3.2;
	if (bM_HasSeenTitle && not bM_HasTitlePicture && FPlatformTime::Seconds() - M_TitleSeenSeconds > FadeInSeconds)
	{
		bM_HasTitlePicture = true;
		TakePicture(TEXT("trigger_title"));
	}
}

void UWorldBuilderPlayTestSubsystem::CheckFilms(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderPlayTestFilmsPrivate;
	constexpr int32 FlightAndTitle = 2;
	Check(Document.Mission.Triggers.ContainsByPredicate(GetIsFilmTest), TEXT("mission_has_a_film_test"));
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const FWorldBuilderFilms& Films = Mission->GetFilms();
	const FString Seen = FString::Printf(TEXT("%d films, flight %d, title %d"), Films.GetBegun(), bM_HasSeenFlight, bM_HasSeenTitle);
	Check(Films.GetBegun() == FlightAndTitle && bM_HasSeenFlight && bM_HasSeenTitle, TEXT("camera_flies_and_title_shows"), Seen);
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(this);
	const bool bIsGivenBack = not Films.GetIsPlaying() && IsValid(Controller) && Controller->GetCanStartScreenTakeover();
	Check(bIsGivenBack, TEXT("films_give_the_screen_back"));
	Check(bM_HasSeenCrate, TEXT("crate_comes_down"));
	Check(bM_HasSeenFlares, TEXT("flares_come_down"));
	Check(bM_HasSeenMines, TEXT("mines_come_down"));
	Check(bM_HasSeenFire, TEXT("fire_barrage_burns"));
	constexpr double JumpCm = 6000.0;
	const int32 Jumped = WorldBuilderTestChecks::CountUnitsNear(*GetWorld(), Human, JumpPlace, JumpCm);
	Check(Jumped > 0, TEXT("paratroopers_come_down"), FString::FromInt(Jumped));
	const int32 Strikes = CountGivenStrikes(*GetWorld());
	Check(Strikes == GivenTimes - CalledTimes, TEXT("player_gets_a_strike"), FString::Printf(TEXT("%d of %d"), Strikes, GivenTimes));
	const int32 Points = Mission->GetVariable(FilmVariable);
	Check(bM_HasBegunCapture && (Points & PointsForCapture) != 0, TEXT("capture_is_noticed"),
	      FString::Printf(TEXT("begun %d, points %d"), bM_HasBegunCapture, Points));
	Check(Mission->GetEndText() == EndWords, TEXT("end_text_is_kept"), Mission->GetEndText());
}

void UWorldBuilderPlayTestSubsystem::CheckEndWords()
{
	using namespace WorldBuilderPlayTestFilmsPrivate;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const bool bIsShown = WorldBuilderTestChecks::GetIsShown(*GetWorld(), *UW_MissionEnd::StaticClass(), EndWords);
	const bool bHasLostHQ = not IsValid(EnemyMissionPlayers::LivingHQ(this, Human));
	// A lost headquarters keeps the words of the game.
	Check(bIsShown == (not bHasLostHQ && not Mission->GetEndText().IsEmpty()), TEXT("end_screen_says_the_words"),
	      FString::Printf(TEXT("shown %d, headquarters lost %d"), bIsShown, bHasLostHQ));
}

#endif
