#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeScenario.h"

#if RTS_WITH_MAP_TESTS
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftHit.h"
#include "CoreGlobals.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Materials/Material.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeGiftFrame.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDMergeGiftCapture, Log, All);

namespace PDMergeGiftCapture
{
	enum class ECase : int32 { Cross = 11, Quiet = 12, Fan = 13 };
	constexpr int32 CastCue = 20;
	constexpr int32 MoveCue = 30;
	constexpr int32 FinishCue = 40;
	constexpr int32 VerdictCue = 90;
	constexpr int32 TakeCount = 6;
	constexpr float CaptureStepSeconds = 1.f / 30.f;
	constexpr double ClockTolerance = 2.25 * CaptureStepSeconds;
	constexpr double SettleTail = 6.0;
	constexpr double FanFadeMargin = .25;
	constexpr double QuietSink = 0.52;
	constexpr double HostBackCm = 555.;
	constexpr double PackGapCm = 925.;
	constexpr double CrossBackCm = 230.;
	constexpr double CrossStartCm = 405.;
	constexpr double ObserverAsideCm = 660.;
	constexpr double FanTargetCm = 105.;
	constexpr float SettledSpeed = 30.f;

	enum EBeat : uint32
	{
		Baseline = 1 << 0, Grow = 1 << 1, Armed = 1 << 2, Peak = 1 << 3,
		Settle = 1 << 4, Residue = 1 << 5, Empty = 1 << 6, Sink = 1 << 7
	};

	struct FBeat
	{
		uint32 Bit = 0;
		const TCHAR* Name = TEXT("none");
	};

	struct FTake
	{
		ECase Kind = ECase::Cross;
		TWeakObjectPtr<AActor> Host;
		TWeakObjectPtr<ASquadController> Donors;
		TWeakObjectPtr<ASquadController> Infantry;
		TArray<TWeakObjectPtr<ASquadUnit>> Targets;
		TSet<TWeakObjectPtr<ASquadUnit>> HitTargets;
		TMap<TWeakObjectPtr<ASquadUnit>, FVector> PreviousBodies;
		FPDMergeSettings Settings;
		FPDGiftCast Cast;
		FVector Aim = FVector::ZeroVector;
		double TargetDeadline = 0.;
		double OfferDeadline = 0.;
		double NextOfferLog = 0.;
		double LastFrameTime = 0.;
		double EventTime = 0.;
		double ClearTime = 0.;
		double ImpactTime = 0.;
		int32 Phase = -1;
		uint32 Reached = 0;
		uint32 Saved = 0;
		int32 Impacts = 0;
		bool bIssuedFeed = false;
		bool bReady = false;
		bool bMoving = false;
		bool bCrossed = false;
		bool bClosed = false;
		bool bEmpty = false;
	};

	IConsoleVariable* Cue()
	{
		// Register only for an opted-in world, before the picture script's first cue.
		static IConsoleVariable* const Variable = IConsoleManager::Get().RegisterConsoleVariable(
			TEXT("pd.GiftCaptureCue"), 0, TEXT("Standalone Gift picture fixture cue"), ECVF_Default);
		return Variable;
	}

	bool InWindow(const float Age, const float First, const float Last)
	{
		return Age >= First && Age <= Last;
	}

	FBeat Beat(const FTake& Take, const PDMergeView::FGiftFrame& Frame)
	{
		if (Take.bEmpty && not Frame.Mesh.IsValid())
		{
			return {Empty, TEXT("empty")};
		}
		if (not Frame.Mesh.IsValid())
		{
			return {};
		}
		const bool bFan = Take.Kind == ECase::Fan;
		if (Frame.Phase == 0)
		{
			if (InWindow(Frame.Age, .18f, .34f))
			{
				return {Grow, bFan ? TEXT("warning") : TEXT("growth")};
			}
			if (not bFan && InWindow(Frame.Age, Take.Settings.DelaySeconds + .10f, Take.Settings.DelaySeconds + .30f))
			{
				return {Armed, TEXT("armed_thread")};
			}
			return {};
		}
		if (Frame.Phase == 2 && InWindow(Frame.EventAge, .16f, .32f))
		{
			return {Sink, TEXT("quiet_sink")};
		}
		if (Frame.Phase != 1)
		{
			return {};
		}
		if (InWindow(Frame.EventAge, bFan ? .052f : .03f, bFan ? .10f : .105f))
		{
			return {Peak, bFan ? TEXT("talons_wet_edge") : TEXT("spring_red_ends")};
		}
		if (InWindow(Frame.EventAge, bFan ? .20f : .13f, .28f))
		{
			return {Settle, bFan ? TEXT("talons_settle") : TEXT("tails_droplets")};
		}
		return InWindow(Frame.EventAge, .90f, 1.16f) ? FBeat{Residue, TEXT("low_wet_residue")} : FBeat{};
	}

	const TCHAR* MissingBeat(const uint32 Mask)
	{
		const FBeat Order[] = {{Baseline, TEXT("empty control")}, {Grow, TEXT("growth or warning")},
			{Armed, TEXT("armed wire")}, {Peak, TEXT("strike or snap")}, {Settle, TEXT("settle or tails")},
			{Sink, TEXT("quiet sink")}, {Residue, TEXT("low residue")}, {Empty, TEXT("empty ground")}};
		for (const FBeat& Witness : Order)
		{
			if (Mask & Witness.Bit)
			{
				return Witness.Name;
			}
		}
		return TEXT("none");
	}

	void HoldSquad(const ASquadController& Squad)
	{
		for (ASquadUnit* Soldier : Squad.GetSquadUnitsForNetRoster())
		{
			AInfantryWeaponMaster* Weapon = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
			if (IsValid(Weapon) && not Weapon->GetIsWeaponFireLocked())
			{
				Weapon->LockWeaponFire();
			}
		}
	}
}

struct FPDMergeGiftCapture final : TSharedFromThis<FPDMergeGiftCapture>
{
	using ECase = PDMergeGiftCapture::ECase;
	using FBeat = PDMergeGiftCapture::FBeat;

	explicit FPDMergeGiftCapture(UPDMergeScenario& InScenario) : Scenario(&InScenario), World(InScenario.GetWorld())
	{
	}

	~FPDMergeGiftCapture()
	{
		FDamageMapTestHooks::OnDamageApplied().Remove(DamageHandle);
		UGameViewportClient::OnViewportRendered().Remove(DrawHandle);
		FScreenshotRequest::OnScreenshotRequestProcessed().Remove(SaveHandle);
	}

	void Tick();
	bool ConfigureRun();
	void Prepare(ECase Kind);
	void Spawn(int32 Slot, const FVector& Position);
	void OnSpawned(int32 TakeNumber, int32 Slot, AActor* Unit);
	// Reproduce the original Paris wire with its exact pads, order and click on take one.
	bool UseSettledLane() const { return bParis && Number != 1; }
	bool ChooseParisPad(FVector& HostPad) const;
	bool SeatParisTarget(AActor& Host);
	void CastGift();
	bool CheckInfantry(const ASquadController& Infantry, const FPDGiftCast& Preview);
	void MoveInfantry();
	void AdvancePreparation();
	void Observe();
	void ObserveCrossing();
	void ObserveFrame(const PDMergeView::FGiftFrame& Frame, double Now);
	void Damage(const FMapTestDamageReport& Hit);
	void Draw(FViewport* Viewport);
	void Saved();
	void FinishTake();
	void Fail(const TCHAR* Reason);
	bool CheckArt(const PDMergeView::FGiftFrame& Frame) const;
	bool CheckCamera(const FViewport& Viewport, FVector& Eye, FRotator& Rotation, float& Fov) const;
	FString Prefix() const;

	TWeakObjectPtr<UPDMergeScenario> Scenario;
	TWeakObjectPtr<UWorld> World;
	FDelegateHandle DamageHandle;
	FDelegateHandle DrawHandle;
	FDelegateHandle SaveHandle;
	PDMergeGiftCapture::FTake Take;
	FString Output;
	FString PendingFile;
	FVector Pad = FVector::ZeroVector;
	bool bParis = false;
	uint32 PendingBit = 0;
	int32 Number = 0;
	int32 Completed = 0;
	int32 LastCue = 0;
	int32 Owner = INDEX_NONE;
	int32 Viewer = INDEX_NONE;
	const TCHAR* Missing = TEXT("prepare cue");
	bool bNull = false;
	bool bFailed = false;
	bool bDone = false;
};

void FPDMergeGiftCapture::Fail(const TCHAR* Reason)
{
	if (bFailed)
	{
		return;
	}
	bFailed = true;
	UE_LOG(LogPDMergeGiftCapture, Error, TEXT("PD_GIFT_CAPTURE FAIL take=%d cue=%d reason=\"%s\""), Number, LastCue, Reason);
	FPlatformMisc::RequestExit(false);
}

void FPDMergeGiftCapture::Tick()
{
	using namespace PDMergeGiftCapture;
	if (bFailed || bDone)
	{
		return;
	}
	const int32 Current = Cue()->GetInt();
	if (Take.Cast.Serial && Number != Completed)
	{
		Observe();
	}
	else if (Number > Completed)
	{
		AdvancePreparation();
	}
	if (bFailed || Current == LastCue)
	{
		return;
	}
	LastCue = Current;
	switch (Current)
	{
	case int32(ECase::Cross):
	case int32(ECase::Quiet):
	case int32(ECase::Fan):
		Prepare(static_cast<ECase>(Current));
		return;
	case CastCue: CastGift(); return;
	case MoveCue: MoveInfantry(); return;
	case FinishCue: FinishTake(); return;
	case VerdictCue:
		if (Number != TakeCount || Completed != TakeCount)
		{
			Fail(TEXT("six completed takes"));
			return;
		}
		bDone = true;
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_CAPTURE PASS takes=%d screenshots=%d"), Completed, bNull ? 0 : 1);
		return;
	default: Fail(TEXT("unknown cue")); return;
	}
}

bool FPDMergeGiftCapture::ConfigureRun()
{
	if (FParse::Param(FCommandLine::Get(), TEXT("PDMergeScenario"))
		|| FParse::Param(FCommandLine::Get(), TEXT("PDMergeShots"))
		|| FParse::Param(FCommandLine::Get(), TEXT("PDMergeReachTest"))
		|| FParse::Param(FCommandLine::Get(), TEXT("PDMergeWalkerShots")))
	{
		Fail(TEXT("Gift capture must be a separate scenario"));
		return false;
	}
	const FString Map = World->GetMapName();
	if (Map == TEXT("SM_Desert_01"))
	{
		Pad = FVector(2100., 24541., 1250.);
	}
	else if (Map == TEXT("Coop_Paris"))
	{
		bParis = true;
		Pad = FVector(-9314., -6760., 35.);
	}
	else
	{
		Fail(TEXT("map must be SM_Desert_01 or Coop_Paris"));
		return false;
	}
	bNull = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	if (not FParse::Value(FCommandLine::Get(), TEXT("PurpleDeathOut="), Output) || Output.IsEmpty())
	{
		Fail(TEXT("PurpleDeathOut"));
		return false;
	}
	Output = FPaths::ConvertRelativePathToFull(Output);
	FPaths::NormalizeDirectoryName(Output);
	DamageHandle = FDamageMapTestHooks::OnDamageApplied().AddSP(AsShared(), &FPDMergeGiftCapture::Damage);
	if (not bNull)
	{
		DrawHandle = UGameViewportClient::OnViewportRendered().AddSP(AsShared(), &FPDMergeGiftCapture::Draw);
		SaveHandle = FScreenshotRequest::OnScreenshotRequestProcessed().AddSP(AsShared(), &FPDMergeGiftCapture::Saved);
	}
	return true;
}

void FPDMergeGiftCapture::Prepare(const ECase Kind)
{
	using namespace PDMergeGiftCapture;
	if (Number != Completed || Number >= TakeCount || int32(Kind) != int32(ECase::Cross) + Number % 3)
	{
		Fail(TEXT("prepare order or incomplete prior take"));
		return;
	}
	if (not Number && not ConfigureRun())
	{
		return;
	}
	Viewer = FRTSPlayerStates::GetLocalPlayer(World.Get());
	Owner = FRTSPlayers::EnemySeat();
	if (not World->GetFirstPlayerController() || not FRTSPlayers::AreHostile(Owner, Viewer)
		|| not FMath::IsNearlyEqual(World->GetDeltaSeconds(), PDMergeGiftCapture::CaptureStepSeconds, .003f))
	{
		Fail(TEXT("started standalone local viewer, hostile caster and -benchmark -fps=30"));
		return;
	}
	AActor* Actors[] = {Take.Host.Get(), Take.Donors.Get(), Take.Infantry.Get()};
	for (AActor* Actor : Actors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	Take = FTake{};
	Take.OfferDeadline = World->GetTimeSeconds() + 10.;
	Take.Kind = Kind;
	++Number;
	Missing = TEXT("spawned host, donor and infantry");
	FVector HostPad = Pad - FVector::ForwardVector * HostBackCm;
	if (UseSettledLane() && not ChooseParisPad(HostPad))
	{
		Fail(TEXT("Paris has no clear grounded staging lane near camera"));
		return;
	}
	const FVector TargetPad = Kind == ECase::Quiet ? Pad + FVector::RightVector * ObserverAsideCm
		: Pad + FVector::ForwardVector * (Kind == ECase::Fan ? FanTargetCm : CrossStartCm);
	Spawn(0, HostPad);
	Spawn(1, HostPad - FVector::ForwardVector * PackGapCm);
	if (not UseSettledLane())
	{
		Spawn(2, TargetPad);
	}
}

void FPDMergeGiftCapture::Spawn(const int32 Slot, const FVector& Position)
{
	if (bFailed)
	{
		return;
	}
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(World.Get());
	if (not IsValid(Spawner))
	{
		Fail(TEXT("map RTS async spawner"));
		return;
	}
	FVector Ground;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Position, Ground))
	{
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_GROUND slot=%d wanted=%s"), Slot, *Position.ToString());
		Fail(TEXT("landscape trace for staged unit"));
		return;
	}
	const bool bFan = Take.Kind == ECase::Fan;
	const TCHAR* Path = Slot == 0
		? (bFan ? TEXT("/Game/RTS_Survival/Units/PurpleDeath/Ram/BP_PD_Ram.BP_PD_Ram_C")
		        : TEXT("/Game/RTS_Survival/Units/PurpleDeath/QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C"))
		: (Slot == 1 ? TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C")
		             : TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C"));
	const uint8 Subtype = Slot == 0 ? (bFan ? PDMerge::Ram : PDMerge::QuillWalker)
		: (Slot == 1 ? PDMerge::Crawler : static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
	const FTrainingOption Option(Slot == 0 ? EAllUnitType::UNType_Tank : EAllUnitType::UNType_Squad, Subtype);
	const TWeakPtr<FPDMergeGiftCapture> WeakCapture = AsShared();
	if (not Spawner->AsyncSpawnClassAtLocation(TSoftClassPtr<AActor>(FSoftObjectPath(Path)), Option, Ground,
		Scenario.Get(), Slot,
		[WeakCapture, TakeNumber = Number](const FTrainingOption&, AActor* Unit, int32 Index)
		{
			if (const auto Capture = WeakCapture.Pin())
			{
				Capture->OnSpawned(TakeNumber, Index, Unit);
			}
		}, FRotator::ZeroRotator, Slot == 2 ? Viewer : Owner))
	{
		Fail(TEXT("async class spawn request"));
	}
}

void FPDMergeGiftCapture::OnSpawned(const int32 TakeNumber, const int32 Slot, AActor* Unit)
{
	if (bFailed || TakeNumber != Number)
	{
		return;
	}
	if (not IsValid(Unit) || FRTSPlayers::GetOwningPlayerOfActor(Unit) != (Slot == 2 ? Viewer : Owner))
	{
		Fail(TEXT("spawned class or actual owner"));
		return;
	}
	if (Slot == 0)
	{
		ATankMaster* Tank = ::Cast<ATankMaster>(Unit);
		if (not IsValid(Tank))
		{
			Fail(TEXT("spawned Gift vehicle"));
			return;
		}
		Tank->AcquireMountedWeaponLock(Scenario.Get());
		Take.Host = Unit;
	}
	else
	{
		ASquadController* Squad = ::Cast<ASquadController>(Unit);
		if (not IsValid(Squad))
		{
			Fail(TEXT("spawned original squad"));
			return;
		}
		Squad->SetSpawnRallyOrder([](ASquadController&) { return true; });
		if (Slot == 2)
		{
			Squad->SetAutomaticCoverBlocked(true);
			Squad->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
		}
		PDMergeGiftCapture::HoldSquad(*Squad);
		(Slot == 1 ? Take.Donors : Take.Infantry) = Squad;
	}
	PDMerge::Core::MarkPermanentSpawn(*Unit);
}

void FPDMergeGiftCapture::AdvancePreparation()
{
	using namespace PDMergeGiftCapture;
	AActor* Host = Take.Host.Get();
	ASquadController* Donors = Take.Donors.Get();
	ASquadController* Infantry = Take.Infantry.Get();
	if (not Take.bIssuedFeed)
	{
		const double Now = World->GetTimeSeconds();
		const bool bExpired = Now >= Take.OfferDeadline;
		const bool bSpawned = IsValid(Host) && (UseSettledLane() || IsValid(Infantry)) && IsValid(Donors);
		const bool bLoaded = bSpawned && Donors->GetIsSquadFullyLoadedAndInitialized();
		if (bSpawned)
		{
			HoldSquad(*Donors);
			if (IsValid(Infantry))
			{
				HoldSquad(*Infantry);
			}
		}
		// Read can succeed from settings alone. Quote needs both registered components.
		FPDMergeSnapshot Initial;
		const bool bRead = bLoaded && PDMerge::Read(*Host, Initial);
		const FPDMergeQuote Quote = bRead ? PDMerge::Quote(*Donors, *Host) : FPDMergeQuote{};
		const bool bWaiting = Quote.Result == EPDMergeResult::Unavailable;
		if (not bWaiting || bExpired || Now >= Take.NextOfferLog)
		{
			Take.NextOfferLog = Now + 1.;
			UE_LOG(LogPDMergeGiftCapture, Display,
				TEXT("PD_GIFT_OFFER result=%d limit=%d members=%d take=%d now=%.3f deadline=%.3f host=%s source=%s target=%s ")
				TEXT("loaded=%d read=%d owners=%d/%d registered=%d/%d permanent=%d/%d usable=%d/%d"),
				int32(Quote.Result), Quote.Offer.Limit, Quote.Offer.Members.Num(), Number, Now, Take.OfferDeadline,
				*GetNameSafe(Host), *GetNameSafe(Donors), *GetNameSafe(Infantry), bLoaded, bRead,
				IsValid(Host) ? int32(PDMerge::Core::Owner(*Host)) : -1,
				IsValid(Donors) ? int32(PDMerge::Core::Owner(*Donors)) : -1,
				IsValid(Host) && PDMerge::Core::Component(*Host), IsValid(Donors) && PDMerge::Core::Component(*Donors),
				IsValid(Host) && PDMerge::Core::HasPermanentOrigin(*Host), IsValid(Donors) && PDMerge::Core::HasPermanentOrigin(*Donors),
				IsValid(Host) && PDMerge::Core::CanUseHost(*Host), bLoaded && PDMerge::Core::CanUseSource(*Donors));
		}
		if (bWaiting)
		{
			Missing = not bSpawned ? TEXT("spawn callbacks") : not bLoaded ? TEXT("squad initialization")
				: not bRead ? TEXT("host snapshot") : TEXT("registered, eligible Merge pair");
			if (bExpired)
			{
				Fail(Missing);
			}
			return;
		}
		if (Quote.Result != EPDMergeResult::Allowed || Quote.Offer.Limit <= 0)
		{
			Fail(TEXT("real Merge offer refused"));
			return;
		}
		if (PDMerge::IssueMerge(*Donors, *Host, Quote.Offer, true) != ECommandQueueError::NoError)
		{
			Fail(TEXT("real Merge order refused"));
			return;
		}
		Take.bIssuedFeed = true;
	}
	if (not IsValid(Host) || (not UseSettledLane() && not IsValid(Infantry)))
	{
		Fail(TEXT("lost host or target during feeding"));
		return;
	}
	if (IsValid(Infantry))
	{
		HoldSquad(*Infantry);
	}
	FPDMergeSnapshot State;
	Missing = TEXT("donation, ripening and native Gift available");
	Take.bReady = false;
	if (not PDMerge::Read(*Host, State) || PDMerge::CanSpend(*Host) != EPDMergeResult::Allowed
		|| State.FeedingMember.IsValid() || State.Paid <= 0 || State.Ripe < State.Paid
		|| not PDMerge::GetSettings(*Host, Take.Settings))
	{
		return;
	}
	if (UseSettledLane() && not Take.TargetDeadline)
	{
		Missing = TEXT("settled Paris caster and grounded lane");
		if (Host->GetVelocity().SizeSquared2D() <= FMath::Square(SettledSpeed) && not SeatParisTarget(*Host))
		{
			Fail(TEXT("no legal Paris lane from actual caster, see PD_GIFT_PROBE"));
		}
		return;
	}
	if (not IsValid(Infantry))
	{
		Missing = TEXT("Paris target spawn callback");
		if (World->GetTimeSeconds() >= Take.TargetDeadline)
		{
			Fail(Missing);
		}
		return;
	}
	Missing = TEXT("live settled target squad with normal sight");
	if (not Infantry->GetIsSquadFullyLoadedAndInitialized() || not Infantry->GetIsUnitIdle()
		|| Host->IsHidden() || Host->GetVelocity().SizeSquared2D() > FMath::Square(SettledSpeed))
	{
		return;
	}
	Take.bReady = true;
}

// Use exactly one street lane. Let the real placement check diagnose any obstruction.
bool FPDMergeGiftCapture::ChooseParisPad(FVector& HostPad) const
{
	using namespace PDMergeGiftCapture;
	FVector Centre, Pack;
	return GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Pad, Centre)
		&& GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Pad - FVector::ForwardVector * HostBackCm, HostPad)
		&& GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), HostPad - FVector::ForwardVector * PackGapCm, Pack);
}

bool FPDMergeGiftCapture::SeatParisTarget(AActor& Host)
{
	using namespace PDMergeGiftCapture;
	const FVector Forward = Host.GetActorForwardVector().GetSafeNormal2D();
	const bool bFan = Take.Kind == ECase::Fan;
	const FVector Desired = Host.GetActorLocation() + Forward * HostBackCm;
	FVector Aim;
	if (FVector::DistSquared2D(Desired, Pad) > FMath::Square(250.)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Desired, Aim))
	{
		return false;
	}
	FPDGiftCast Preview;
	const EPDMergeResult Verdict = PDMerge::Aim(Host, Aim, Preview);
	const bool bInRange = PDMergeGifts::InAimRange(Forward, Preview, Take.Settings);
	const bool bClear = PDMergeGifts::HasClearAimLine(Host, Owner, Preview);
	const FVector Axis = PDMergeGifts::Direction(Preview);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Axis);
	const FVector Target = Take.Kind == ECase::Quiet ? Aim + Side * ObserverAsideCm
		: Aim + Axis * (bFan ? FanTargetCm : CrossStartCm);
	FVector TargetFloor, Probe;
	bool bFloor = GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Target, TargetFloor);
	if (Take.Kind == ECase::Cross)
	{
		bFloor &= GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Aim - Axis * CrossBackCm, Probe);
	}
	// Probe the same five strand samples or seven ridge samples used by the view.
	if (bFan)
	{
		bFloor &= GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Preview.Origin, Probe);
		for (const double Fraction : {.5, 1.})
		{
			for (const double Bearing : {-1., 0., 1.})
			{
				const FVector Ray = Axis.RotateAngleAxis(Bearing * Take.Settings.FanHalfAngleDegrees, FVector::UpVector);
				bFloor &= GlobalAbilityHelpers::TryFindGroundLocation(World.Get(),
					Preview.Origin + Ray * (Fraction * Take.Settings.RangeCm), Probe);
			}
		}
	}
	else
	{
		for (const double Fraction : {-.5, -.25, .25, .5})
		{
			bFloor &= GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Aim + Side * (Fraction * Take.Settings.WireLengthCm), Probe);
		}
	}
	UE_LOG(LogPDMergeGiftCapture, Display,
		TEXT("PD_GIFT_PROBE take=%d host=%s origin=%s aim=%s distance=%.2f inRange=%d clearLine=%d floor=%d verdict=%d"),
		Number, *Host.GetActorLocation().ToString(), *Preview.Origin.ToString(), *Aim.ToString(),
		FVector::Dist2D(Preview.Origin, Aim), bInRange, bClear, bFloor, int32(Verdict));
	if (Verdict != EPDMergeResult::Allowed || not bFloor)
	{
		return false;
	}
	Take.Aim = Aim;
	Take.TargetDeadline = World->GetTimeSeconds() + 10.;
	Spawn(2, TargetFloor);
	return true;
}

void FPDMergeGiftCapture::CastGift()
{
	using namespace PDMergeGiftCapture;
	AActor* Host = Take.Host.Get();
	ASquadController* Infantry = Take.Infantry.Get();
	if (Number == Completed || Take.Cast.Serial || not IsValid(Host) || not IsValid(Infantry) || not Take.bReady)
	{
		FPDMergeSnapshot Readback;
		if (IsValid(Host) && PDMerge::Read(*Host, Readback))
		{
			UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_READY paid=%d ripe=%.2f feed_end_s=%.4f availability=%d"),
				Readback.Paid, Readback.Ripe, Readback.FeedEndSeconds, int32(PDMerge::CanSpend(*Host)));
		}
		Fail(Missing);
		return;
	}
	const FVector ChosenAim = UseSettledLane() ? Take.Aim : Pad;
	if (bParis && Number == 1)
	{
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_ORIGINAL_PARIS take=1 host=%s fixedClick=%s"),
			*Host->GetActorLocation().ToString(), *ChosenAim.ToString());
	}
	if (not GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), ChosenAim, Take.Aim))
	{
		Fail(TEXT("Gift aim landscape at camera anchor"));
		return;
	}
	FPDGiftCast Preview;
	FPDMergeSnapshot State;
	const EPDMergeResult AimResult = PDMerge::Aim(*Host, Take.Aim, Preview);
	if (AimResult != EPDMergeResult::Allowed || not PDMerge::Read(*Host, State)
		|| Preview.Shape != (Take.Kind == ECase::Fan ? EPDGiftShape::Fan : EPDGiftShape::Wire))
	{
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_AIM verdict=%d origin=%s aim=%s inRange=%d clearLine=%d"),
			int32(AimResult), *Preview.Origin.ToString(), *Take.Aim.ToString(),
			PDMergeGifts::InAimRange(Host->GetActorForwardVector(), Preview, Take.Settings),
			PDMergeGifts::HasClearAimLine(*Host, Owner, Preview));
		Fail(TEXT("production aim, range, ground, cover or sight"));
		return;
	}
	if (const auto* Vision = FRTSVisionBindings::Find(World.Get()); Vision
		&& (not Vision->IsTrackedAndShown(*Host) || not Vision->Visible(FVector2D(Take.Aim.X, Take.Aim.Y))))
	{
		Fail(TEXT("opposing local view of caster and aim"));
		return;
	}
	if (not CheckInfantry(*Infantry, Preview))
	{
		return;
	}
	if (PDMerge::IssueGift(*Host, Take.Aim) != ECommandQueueError::NoError || not PDMerge::Read(*Host, State)
		|| not State.Cast.Serial || State.Cast.Shape != Preview.Shape || not State.bTrialSpent)
	{
		Fail(TEXT("real Gift acceptance and spent trial"));
		return;
	}
	Take.Cast = State.Cast;
	UE_LOG(LogPDMergeGiftCapture, Display,
		TEXT("PD_GIFT_EVENT take=%d event=cast serial=%u frame=%llu world_s=%.4f paid=%d ripe=%.2f owner=%d viewer=%d sight=%s origin=%s aim=%s arm_s=%.4f end_s=%.4f"),
		Number, Take.Cast.Serial, GFrameCounter, Take.Cast.StartSeconds, State.Paid, State.Ripe, Owner, Viewer,
		FRTSVisionBindings::Find(World.Get()) ? TEXT("bound") : TEXT("solo"),
		*Take.Cast.Origin.ToString(), *Take.Cast.Aim.ToString(), PDMergeGifts::Arms(Take.Cast, Take.Settings),
		Take.Kind == ECase::Fan ? PDMergeGifts::Arms(Take.Cast, Take.Settings) : PDMergeGifts::Expiry(Take.Cast, Take.Settings));
}

bool FPDMergeGiftCapture::CheckInfantry(const ASquadController& Infantry, const FPDGiftCast& Preview)
{
	using namespace PDMergeGiftCapture;
	const FVector Direction = PDMergeGifts::Direction(Preview);
	bool bFanTarget = false;
	for (ASquadUnit* Soldier : Infantry.GetSquadUnitsForNetRoster())
	{
		const UHealthComponent* HP = IsValid(Soldier) ? Soldier->FindComponentByClass<UHealthComponent>() : nullptr;
		if (not IsValid(HP) || not Soldier->IsUnitAlive() || HP->GetCurrentHealth() <= 0.f
			|| not FMath::IsNearlyEqual(HP->GetCurrentHealth(), HP->GetMaxHealth())
			|| Soldier->GetVelocity().SizeSquared2D() > FMath::Square(SettledSpeed))
		{
			Fail(TEXT("staged infantry health and stillness before cast"));
			return false;
		}
		const FVector Point = Soldier->GetActorLocation();
		double Contact;
		if ((Take.Kind == ECase::Quiet && PDMergeGifts::FirstWireContact(Preview, Take.Settings, Point, Point, Contact))
			|| (Take.Kind == ECase::Cross && FVector::DotProduct(Point - Preview.Aim, Direction) <= Take.Settings.WireWidthCm * .5))
		{
			Fail(TEXT("original infantry outside the unopened wire"));
			return false;
		}
		bFanTarget |= Take.Kind == ECase::Fan && PDMergeGifts::InFan(Preview, Take.Settings, Point);
		Take.Targets.Add(Soldier);
	}
	if (Take.Targets.IsEmpty() || (Take.Kind == ECase::Fan && not bFanTarget))
	{
		Fail(TEXT("original staged infantry in the intended sector or crossing lane"));
		return false;
	}
	return true;
}

void FPDMergeGiftCapture::MoveInfantry()
{
	using namespace PDMergeGiftCapture;
	ASquadController* Infantry = Take.Infantry.Get();
	const FVector Axis = PDMergeGifts::Direction(Take.Cast);
	FVector Goal;
	if (Take.Kind != ECase::Cross || Take.bMoving || not Take.Cast.Serial || not IsValid(Infantry)
		|| not (Take.Reached & Armed) || not PDMergeGifts::IsArmedAt(Take.Cast, Take.Settings, World->GetTimeSeconds())
		|| not GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Take.Cast.Aim - Axis * CrossBackCm, Goal)
		|| Infantry->MoveToLocation(Goal, true, (-Axis).Rotation()) != ECommandQueueError::NoError)
	{
		Fail(TEXT("native crossing move from the observed armed strand"));
		return;
	}
	for (const TWeakObjectPtr<ASquadUnit>& Original : Take.Targets)
	{
		if (const ASquadUnit* Soldier = Original.Get(); IsValid(Soldier))
		{
			Take.PreviousBodies.Add(Original, Soldier->GetActorLocation());
		}
	}
	Take.bMoving = true;
	UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_EVENT take=%d event=move frame=%llu world_s=%.4f goal=%s"),
		Number, GFrameCounter, World->GetTimeSeconds(), *Goal.ToString());
}

void FPDMergeGiftCapture::ObserveCrossing()
{
	using namespace PDMergeGiftCapture;
	if (not Take.bMoving || Take.bCrossed)
	{
		return;
	}
	for (auto& Original : Take.PreviousBodies)
	{
		const ASquadUnit* Soldier = Original.Key.Get();
		if (not IsValid(Soldier))
		{
			continue;
		}
		const FVector Point = Soldier->GetActorLocation();
		double Intersection;
		if (not Point.Equals(Original.Value, .01)
			&& PDMergeGifts::FirstWireContact(Take.Cast, Take.Settings, Original.Value, Point, Intersection))
		{
			Take.bCrossed = true;
			UE_LOG(LogPDMergeGiftCapture, Display,
				TEXT("PD_GIFT_EVENT take=%d event=original_crossing serial=%u frame=%llu world_s=%.4f soldier=%s from=%s to=%s"),
				Number, Take.Cast.Serial, GFrameCounter, World->GetTimeSeconds(), *GetNameSafe(Soldier),
				*Original.Value.ToString(), *Point.ToString());
			return;
		}
		Original.Value = Point;
	}
}

void FPDMergeGiftCapture::Damage(const FMapTestDamageReport& Hit)
{
	AActor* Host = Take.Host.Get();
	if (bFailed || Number == Completed || not IsValid(Host) || Hit.AttackingActor.Get() != Host)
	{
		return;
	}
	ASquadUnit* Soldier = ::Cast<ASquadUnit>(Hit.Victim.Get());
	if (not Take.Cast.Serial || not IsValid(Soldier) || not Take.Targets.Contains(TWeakObjectPtr<ASquadUnit>(Soldier))
		|| Hit.AttackingPlayer != Owner || Hit.VictimOwner != Viewer || Hit.AppliedDamage <= 0.f
		|| Take.Kind == ECase::Quiet || (Take.Kind == ECase::Cross && not Take.bMoving))
	{
		Fail(TEXT("Gift direct loss on an original hostile infantry target"));
		return;
	}
	const double Now = World->GetTimeSeconds();
	const TWeakObjectPtr<ASquadUnit> Original(Soldier);
	if (Take.HitTargets.Contains(Original) || (Take.Impacts && Take.ImpactTime != Now)
		|| Take.Impacts >= Take.Settings.MaxVictims)
	{
		Fail(TEXT("single direct burst on unique originals within the victim cap"));
		return;
	}
	Take.HitTargets.Add(Original);
	Take.ImpactTime = Now;
	++Take.Impacts;
	UE_LOG(LogPDMergeGiftCapture, Display,
		TEXT("PD_GIFT_EVENT take=%d event=impact serial=%u frame=%llu world_s=%.4f soldier=%s hp_loss=%.4f"),
		Number, Take.Cast.Serial, GFrameCounter, Now, *GetNameSafe(Soldier), Hit.AppliedDamage);
}

bool FPDMergeGiftCapture::CheckArt(const PDMergeView::FGiftFrame& Frame) const
{
	const UStaticMeshComponent* Component = Frame.Mesh.Get();
	const bool bFan = Take.Kind == ECase::Fan;
	const UStaticMesh* Asset = IsValid(Component) ? Component->GetStaticMesh() : nullptr;
	const FVector Frozen = bFan ? Take.Cast.Origin : Take.Cast.Aim;
	FVector Floor;
	if (not IsValid(Component) || not GlobalAbilityHelpers::TryFindGroundLocation(World.Get(), Frozen, Floor)
		|| not Component->GetComponentLocation().Equals(Floor, 12.)
		|| not Component->GetForwardVector().Equals(PDMergeGifts::Direction(Take.Cast), .01)
		|| not Component->GetComponentScale().Equals(FVector::OneVector, .01))
	{
		return false;
	}
	// ReadGiftFrame already verifies the approved mesh, material assignments and the MIDs on every section.
	for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
	{
		const UMaterialInterface* Material = Component->GetMaterial(Slot);
		const UMaterial* Root = IsValid(Material) ? Material->GetMaterial() : nullptr;
		if (not IsValid(Asset) || not IsValid(Root))
		{
			return false;
		}
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_ART take=%d mesh=%s slot=%d material=%s"),
			Number, *Asset->GetPathName(), Slot, *Root->GetPathName());
	}
	return true;
}

void FPDMergeGiftCapture::ObserveFrame(const PDMergeView::FGiftFrame& Frame, const double Now)
{
	using namespace PDMergeGiftCapture;
	const int32 ExpectedPhase = Take.Kind == ECase::Quiet ? 2 : 1;
	if (Frame.Serial != Take.Cast.Serial || (Frame.Phase != 0 && Frame.Phase != ExpectedPhase) || Frame.Phase < Take.Phase
		|| not FMath::IsFinite(Frame.Age) || not FMath::IsFinite(Frame.EventAge) || Frame.EventAge < 0.f
		|| FMath::Abs(Frame.Age - (Now - Take.Cast.StartSeconds)) > ClockTolerance)
	{
		Fail(TEXT("actual Gift component serial, phase or shader clock"));
		return;
	}
	if (Frame.Phase != Take.Phase)
	{
		if (Take.Phase < 0 && (Frame.Phase != 0 || not CheckArt(Frame)))
		{
			Fail(TEXT("live onset with approved mesh and dynamic materials"));
			return;
		}
		Take.Phase = Frame.Phase;
		if (Frame.Phase)
		{
			Take.EventTime = Now - Frame.EventAge;
			const double Arms = PDMergeGifts::Arms(Take.Cast, Take.Settings);
			const double Expiry = PDMergeGifts::Expiry(Take.Cast, Take.Settings);
			const bool bAtExpectedBeat = Frame.Phase == 2 ? FMath::Abs(Take.EventTime - Expiry) <= ClockTolerance
				: Take.Kind == ECase::Fan ? FMath::Abs(Take.EventTime - Arms) <= ClockTolerance
				: Take.bMoving && Take.EventTime + ClockTolerance >= Arms && Take.EventTime < Expiry;
			if (not bAtExpectedBeat)
			{
				Fail(TEXT("release or quiet expiry boundary, or spring inside the armed window"));
				return;
			}
		}
		const TCHAR* Event = Frame.Phase == 0 ? TEXT("onset") : Frame.Phase == 2 ? TEXT("expiry")
			: Take.Kind == ECase::Fan ? TEXT("release") : TEXT("spring");
		UE_LOG(LogPDMergeGiftCapture, Display,
			TEXT("PD_GIFT_EVENT take=%d event=%s serial=%u frame=%llu world_s=%.4f age=%.4f event_age=%.4f"),
			Number, Event, Frame.Serial, GFrameCounter, Now, Frame.Age, Frame.EventAge);
	}
	if (Frame.Phase != 0 && FMath::Abs((Now - Frame.EventAge) - Take.EventTime) > ClockTolerance)
	{
		Fail(TEXT("stable single terminal event clock"));
		return;
	}
	Take.LastFrameTime = Now;
}

void FPDMergeGiftCapture::Observe()
{
	using namespace PDMergeGiftCapture;
	AActor* Host = Take.Host.Get();
	FPDMergeSnapshot State;
	const double Now = World->GetTimeSeconds();
	ObserveCrossing();
	if (not IsValid(Host) || not Host->IsUnitAlive() || not PDMerge::Read(*Host, State))
	{
		Fail(TEXT("living authority caster throughout the take"));
		return;
	}
	if (State.Cast.Serial && State.Cast.Serial != Take.Cast.Serial)
	{
		Fail(TEXT("authority cast serial changed within a take"));
		return;
	}
	if (not Take.bClosed && not State.Cast.Serial)
	{
		const double Limit = Take.Kind == ECase::Quiet ? PDMergeGifts::Expiry(Take.Cast, Take.Settings)
			: PDMergeGifts::Arms(Take.Cast, Take.Settings);
		if (Now + ClockTolerance < Limit)
		{
			Fail(TEXT("Gift cleared before its armed boundary"));
			return;
		}
		Take.bClosed = true;
		Take.ClearTime = Now;
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_EVENT take=%d event=authority_clear serial=%u frame=%llu world_s=%.4f"),
			Number, Take.Cast.Serial, GFrameCounter, Now);
	}
	PDMergeView::FGiftFrame Frame;
	if (PDMergeView::ReadGiftFrame(*Host, Frame))
	{
		if (Take.bEmpty)
		{
			Fail(TEXT("expired visual reappeared"));
			return;
		}
		ObserveFrame(Frame, Now);
		if (bFailed)
		{
			return;
		}
	}
	else if (Take.EventTime > 0. && Now + ClockTolerance >= Take.EventTime
		+ (Take.Kind == ECase::Quiet ? QuietSink : Take.Kind == ECase::Fan ? SettleTail - FanFadeMargin : SettleTail))
	{
		// The View may cull the fan when its remaining coverage is negligible. Still photograph at the full deadline.
		Take.bEmpty = Now >= Take.EventTime + (Take.Kind == ECase::Quiet ? QuietSink : SettleTail);
	}
	else if ((Take.Phase < 0 && Now - Take.Cast.StartSeconds > ClockTolerance)
		|| (Take.Phase >= 0 && Now - Take.LastFrameTime > ClockTolerance))
	{
		Fail(TEXT("visible component onset or continuous lifetime"));
		return;
	}
	const FBeat Witness = Beat(Take, Frame);
	if (Witness.Bit && not (Take.Reached & Witness.Bit))
	{
		Take.Reached |= Witness.Bit;
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_BEAT take=%d beat=%s frame=%llu age=%.4f event_age=%.4f"),
			Number, Witness.Name, GFrameCounter, Frame.Age, Frame.EventAge);
	}
}

FString FPDMergeGiftCapture::Prefix() const
{
	return FString::Printf(TEXT("%s_t%02d_%s"), *FPaths::GetCleanFilename(Output), Number,
		Number <= 3 ? TEXT("play45") : TEXT("close14"));
}

bool FPDMergeGiftCapture::CheckCamera(const FViewport& Viewport, FVector& Eye, FRotator& Rotation, float& Fov) const
{
	APlayerController* Player = World->GetFirstPlayerController();
	if (not IsValid(Player) || not IsValid(Player->PlayerCameraManager) || Viewport.GetSizeXY() != FIntPoint(1920, 1080))
	{
		return false;
	}
	Player->GetPlayerViewPoint(Eye, Rotation);
	Fov = Player->PlayerCameraManager->GetFOVAngle();
	const bool bPlay = Number <= 3;
	const FRotator Expected(bPlay ? -50. : -25., bPlay ? 285. : 330., 0.);
	const FVector ExpectedEye = Pad - Expected.Vector() * (bPlay ? 4500. : 1400.);
	return Eye.Equals(ExpectedEye, 12.) && Rotation.Equals(Expected, .2) && FMath::IsNearlyEqual(Fov, 60.f, .2f);
}

void FPDMergeGiftCapture::Draw(FViewport* Viewport)
{
	using namespace PDMergeGiftCapture;
	if (bFailed || Number == Completed || not Viewport || Viewport->GetClient() != World->GetGameViewport())
	{
		return;
	}
	PDMergeView::FGiftFrame Frame;
	AActor* Host = Take.Host.Get();
	if (IsValid(Host) && Take.Cast.Serial)
	{
		PDMergeView::ReadGiftFrame(*Host, Frame);
	}
	FBeat Witness = Beat(Take, Frame);
	if (FScreenshotRequest::IsScreenshotRequested())
	{
		const FString Shot = FPaths::GetBaseFilename(FScreenshotRequest::GetFilename());
		if (Take.Cast.Serial || not Shot.EndsWith(FString::Printf(TEXT("_t%02d_baseline"), Number)))
		{
			Fail(TEXT("unexpected pending screenshot or two requests on one draw"));
			return;
		}
		Witness = {Baseline, TEXT("baseline")};
	}
	else if (Witness.Bit && not (Take.Saved & Witness.Bit))
	{
		FScreenshotRequest::RequestScreenshot(Output / (Prefix() + TEXT("_") + Witness.Name + TEXT(".png")), false, false);
	}
	else
	{
		return;
	}
	FVector Eye;
	FRotator Rotation;
	float Fov;
	if (not CheckCamera(*Viewport, Eye, Rotation, Fov))
	{
		FScreenshotRequest::Reset();
		Fail(TEXT("actual native viewport size and locked camera"));
		return;
	}
	PendingFile = FScreenshotRequest::GetFilename();
	if (IFileManager::Get().FileExists(*PendingFile))
	{
		FScreenshotRequest::Reset();
		Fail(TEXT("screenshot already exists"));
		return;
	}
	PendingBit = Witness.Bit;
	UE_LOG(LogPDMergeGiftCapture, Display,
		TEXT("PD_GIFT_SHOT take=%d name=%s beat=%s frame=%llu world_s=%.4f serial=%u phase=%d age=%.4f event_age=%.4f eye=%s rot=%s fov=%.2f size=1920x1080 shader_jobs=%d"),
		Number, *FPaths::GetCleanFilename(PendingFile), Witness.Name, GFrameCounter, World->GetTimeSeconds(),
		Frame.Serial, Frame.Phase, Frame.Age, Frame.EventAge, *Eye.ToString(), *Rotation.ToString(), Fov,
		GShaderCompilingManager ? GShaderCompilingManager->GetNumRemainingJobs() : 0);
}

void FPDMergeGiftCapture::Saved()
{
	if (PendingFile.IsEmpty() || bFailed)
	{
		return;
	}
	if (IFileManager::Get().FileSize(*PendingFile) <= 0)
	{
		Fail(TEXT("native PNG write"));
		return;
	}
	Take.Saved |= PendingBit;
	UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_PNG take=%d frame=%llu name=%s"),
		Number, GFrameCounter, *FPaths::GetCleanFilename(PendingFile));
	PendingFile.Reset();
	PendingBit = 0;
}

void FPDMergeGiftCapture::FinishTake()
{
	using namespace PDMergeGiftCapture;
	const uint32 Required = Grow | Empty | (Take.Kind != ECase::Fan ? Armed : 0u)
		| (Take.Kind == ECase::Quiet ? Sink : Peak | Settle | Residue);
	if (Number == Completed || not Take.bClosed || not Take.bEmpty || (Take.Reached & Required) != Required
		|| (Take.Kind == ECase::Cross && not Take.bCrossed))
	{
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_MISSING reached=%u expected=%u phase=%d first_beat=\"%s\""),
			Take.Reached, Required, Take.Phase, MissingBeat(Required & ~Take.Reached));
		Fail(Number == Completed ? TEXT("no prepared take") : not Take.bClosed ? TEXT("authority cast clear")
			: Take.Kind == ECase::Cross && not Take.bCrossed ? TEXT("swept movement of an original across the live strand")
			: not Take.bEmpty ? TEXT("empty ground after the approved lifetime") : TEXT("one or more required actual phase beats"));
		return;
	}
	if (FMath::Abs(Take.ClearTime - Take.EventTime) > ClockTolerance
		|| (Take.Kind == ECase::Quiet && Take.Impacts != 0)
		|| (Take.Kind != ECase::Quiet && (Take.Impacts == 0 || FMath::Abs(Take.ImpactTime - Take.EventTime) > ClockTolerance)))
	{
		Fail(TEXT("matching terminal visual/authority clock and real HP loss on impact takes only"));
		return;
	}
	if (not bNull && (Take.Saved & (Required | Baseline)) != (Required | Baseline))
	{
		UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_MISSING saved=%u first_png=\"%s\""),
			Take.Saved, MissingBeat((Required | Baseline) & ~Take.Saved));
		Fail(TEXT("rendered and saved PNG at every required beat"));
		return;
	}
	++Completed;
	UE_LOG(LogPDMergeGiftCapture, Display, TEXT("PD_GIFT_TAKE PASS take=%d reached=%u saved=%u impacts=%d"),
		Number, Take.Reached, Take.Saved, Take.Impacts);
}

bool UPDMergeScenario::WantsGiftCapture()
{
	static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("PDMergeGiftCapture"));
	return bRequested;
}

void UPDMergeScenario::TickGiftCapture()
{
	(void)PDMergeGiftCapture::Cue();
	if (not GetWorld()->HasBegunPlay())
	{
		return;
	}
	if (not M_GiftCapture)
	{
		M_GiftCapture = MakeShared<FPDMergeGiftCapture>(*this);
	}
	M_GiftCapture->Tick();
}
#endif

void UPDMergeScenario::Deinitialize()
{
#if RTS_WITH_MAP_TESTS
	M_GiftCapture.Reset();
#endif
	Super::Deinitialize();
}
