#include "RTSBarsPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Components/SlateWrapperTypes.h"
#include "Components/WidgetComponent.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSBarsPlayCheck
{
	struct FSample
	{
		int32 ByOwner[FRTSMatchSlots::Soviet + 1] = {};
		int32 Hostile = 0;
		int32 FriendlyOrNeutral = 0;
		int32 Mismatches = 0;
		int32 SquadBars = 0;
		// Squads whose bar hangs nowhere near one of their soldiers.
		int32 StrayBars = 0;
		float WorstStrayCm = 0.f;
		FString Examples;

		void Check(const FRTSMatchSlots& Slots, const AActor& Actor, const UHealthComponent& Health, const int32 Owner)
		{
			const auto* const Bar = Health.GetHealthBarWidget();
			if (Health.GetMaxHealth() <= 0.f || Health.GetCurrentHealth() <= 0.f || not IsValid(Bar) || Bar->GetOwningHealthComponent() != &Health)
			{
				return;
			}
			const bool bValidOwner = FRTSMatchSlots::ValidOwner(Owner);
			if (bValidOwner)
			{
				++ByOwner[Owner];
			}
			const bool bHostile = bValidOwner && FRTSPlayers::AreHostile(Slots.Viewer(), Owner);
			if (bHostile)
			{
				++Hostile;
			}
			else
			{
				++FriendlyOrNeutral;
			}
			if (bValidOwner && Bar->MatchesBarPresentation(Slots, Owner))
			{
				return;
			}
			constexpr int32 MaxExamples = 5;
			if (++Mismatches <= MaxExamples)
			{
				Examples += FString::Printf(TEXT(" unit%d=%s owner%d=%d class%d=%s"), Mismatches, *Actor.GetName(),
					Mismatches, Owner, Mismatches, *Actor.GetClass()->GetName());
			}
		}

		void CheckPlace(const ASquadController& Squad, const UHealthComponent& Health)
		{
			// A gun crew stands around its gun, where the bar is.
			constexpr float MaxStrayCm = 1000.f;
			const auto* const Widget = Health.GetHealthBarWidgetComp();
			float Nearest = MAX_flt;
			for (const ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
			{
				if (IsValid(Widget) && IsValid(Soldier) && not Soldier->IsHidden())
				{
					Nearest = FMath::Min(Nearest,
						FVector::Dist2D(Widget->GetComponentLocation(), Soldier->GetActorLocation()));
				}
			}
			if (Nearest == MAX_flt)
			{
				return;
			}
			++SquadBars;
			StrayBars += int32(Nearest > MaxStrayCm);
			WorstStrayCm = FMath::Max(WorstStrayCm, Nearest);
		}

		void Read(const FRTSMatchSlots& Slots, AActor& Actor)
		{
			if (not Actor.HasActorBegunPlay() || Actor.IsActorBeingDestroyed() || FRTSNetRole::GetIsLingeringDeadPawn(&Actor))
			{
				return;
			}
			const auto* const Source = Actor.FindComponentByClass<URTSComponent>();
			if (not IsValid(Source))
			{
				return;
			}
			TInlineComponentArray<UHealthComponent*> Components;
			Actor.GetComponents(Components);
			for (const auto* const Health : Components)
			{
				if (IsValid(Health))
				{
					Check(Slots, Actor, *Health, Source->GetOwningPlayer());
				}
			}
			const auto* const Squad = Cast<ASquadController>(&Actor);
			const auto* const SquadHealth = Squad ? Squad->FindComponentByClass<UHealthComponent>() : nullptr;
			if (IsValid(SquadHealth))
			{
				CheckPlace(*Squad, *SquadHealth);
			}
		}

		void Report(const FRTSMatchSlots& Slots) const
		{
			const int32 Ready = Hostile + FriendlyOrNeutral;
			const uint8 Ally = Slots.Viewer() == FRTSMatchSlots::Host ? FRTSMatchSlots::Guest : FRTSMatchSlots::Host;
			const FLinearColor EnemyPaint = Slots.Paint(FRTSMatchSlots::Soviet);
			const bool bEnemyPainted = EnemyPaint.A > 0.f;
			// Compact sRGB RGBA values. With camo the fallback comes from each unit's own settings.
			const FString AllyColor = Slots.Paint(Ally).ToFColor(true).ToHex();
			const FString EnemyColor = bEnemyPainted ? EnemyPaint.ToFColor(true).ToHex() : TEXT("authored");
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK BARS viewer=%d ready=%d owner0=%d owner1=%d owner2=%d owner3=%d ")
				TEXT("hostile=%d nonhostile=%d own=%d ally=%d enemy=%d ally_color=%s enemy_color=%s enemy_painted=%d ")
				TEXT("squad_bars=%d stray=%d worst_cm=%.0f matched=%d mismatched=%d%s result=%s"),
				Slots.Viewer(), Ready, ByOwner[RTSPlayers::NeutralOwner], ByOwner[FRTSMatchSlots::Host],
				ByOwner[FRTSMatchSlots::Guest], ByOwner[FRTSMatchSlots::Soviet], Hostile, FriendlyOrNeutral,
				ByOwner[Slots.Viewer()], ByOwner[Ally], ByOwner[FRTSMatchSlots::Soviet], *AllyColor, *EnemyColor,
				int32(bEnemyPainted), SquadBars, StrayBars, WorstStrayCm, Ready - Mismatches, Mismatches, *Examples,
				Ready > 0 && Mismatches == 0 && StrayBars == 0 ? TEXT("PASS") : TEXT("FAIL"));
		}
	};
}

bool URTSBarsPlayCheck::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlayCheck"))
		&& Super::ShouldCreateSubsystem(Outer);
}

void URTSBarsPlayCheck::Tick(const float DeltaTime)
{
	const double Now = FPlatformTime::Seconds();
	if (Now < M_NextSample)
	{
		return;
	}
	UWorld* const World = GetWorld();
	const auto* const Start = FRTSMatchStart::Find(World);
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(World);
	if (not Start || not Start->bReleased || Start->CoopBlocked() || not Slots)
	{
		return;
	}
	constexpr double SampleIntervalSeconds = 10.0;
	M_NextSample = Now + SampleIntervalSeconds;
	RTSBarsPlayCheck::FSample Sample;
	for (TActorIterator<AActor> Actor(World); Actor; ++Actor)
	{
		Sample.Read(*Slots, **Actor);
	}
	Sample.Report(*Slots);
}

TStatId URTSBarsPlayCheck::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSBarsPlayCheck, STATGROUP_Tickables);
}
#else
bool URTSBarsPlayCheck::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void URTSBarsPlayCheck::Tick(float DeltaTime)
{
}

TStatId URTSBarsPlayCheck::GetStatId() const
{
	return TStatId();
}
#endif
