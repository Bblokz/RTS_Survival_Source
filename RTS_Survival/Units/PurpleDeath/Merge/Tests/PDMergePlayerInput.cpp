#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePlayerInput.h"

#if RTS_WITH_MAP_TESTS
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/PrimitiveComponent.h"
#include "Components/RichTextBlock.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/ActionUI/ItemActionUI/Description/W_ActionUIDescription.h"
#include "RTS_Survival/GameUI/ActionUI/ItemActionUI/W_ItemActionUI.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/GameUI_Utils/AGameUIController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/Tests/PlayerInput/PlayerInputTestPrivate.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeGiftsContinuity.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDMergePlayerInput, Log, All);

namespace PDMergePlayerInputPrivate
{
	using FInvoke = TFunctionRef<bool(const TCHAR*)>;
	using FShift = TFunctionRef<bool(bool)>;
	using FMembers = TArray<TWeakObjectPtr<ASquadUnit>>;
	using namespace PlayerInputTestPrivate;

	constexpr int32 PackSize = 6;
	constexpr int32 HalfPack = PackSize / 2;
	constexpr int32 Full = PackSize * 2;
	constexpr int32 MergeSlot = 5;
	constexpr int32 GiftSlot = 4;
	constexpr double PhaseTimeout = 100.0;
	constexpr double AfterStopTimeout = 3.0;
	constexpr double StartupSeconds = 4.0;
	constexpr double EnemySweepSeconds = 5.0;
	constexpr float GiftDistance = 450.f;
	constexpr float FarGiftDistance = 1300.f;
	constexpr float GoalRadius = 400.f;
	const FVector TestPad(-12145.f, -20000.f, 0.f);

	struct FOptions
	{
		bool bRequested;
		bool bVisual;
		bool bConflictingCase;
	};

	const FOptions& Options()
	{
		static const FOptions Flags = []()
		{
			const TCHAR* const CommandLine = FCommandLine::Get();
			return FOptions{
				FParse::Param(CommandLine, TEXT("PDMergePlayerInputValidate"))
					&& not FParse::Param(CommandLine, ValidateSwitch),
				FParse::Param(CommandLine, TEXT("PDMergePlayerInputVisual")),
				FParse::Param(CommandLine, TEXT("PDMergeScenario"))
					|| FParse::Param(CommandLine, TEXT("NetSmokePlayCheck"))};
		}();
		return Flags;
	}

	enum class EStep : uint8
	{
		Start, SpawnHost, SpawnWitness, SpawnPack, Card, Aim, ManualSelection, Queue,
		Feeding, Stopped, Growing, Trial, GiftAim, Spent, Tail, Cooldown, Done
	};

	enum class EProbe : uint8 { Plain, Escape, RightCancel, Refusal, Feed };
	enum class EMeal : uint8 { First, StopAtNine, Prefix };
	enum class ESpawn : uint8 { Host, Witness, Pack };
	const TCHAR* const StepNames[] = {
		TEXT("start"), TEXT("spawn_host"), TEXT("spawn_witness"), TEXT("spawn_donor"), TEXT("merge_card"),
		TEXT("merge_aim"), TEXT("manual_selection"), TEXT("shift_queue"), TEXT("feeding"), TEXT("stop_at_nine"),
		TEXT("growing"), TEXT("trial_card"), TEXT("gift_aim"), TEXT("spent"), TEXT("native_tail"), TEXT("cooldown"), TEXT("done")};
	static_assert(UE_ARRAY_COUNT(StepNames) == static_cast<int32>(EStep::Done) + 1);

	struct FSubmitSample
	{
		ERTSPlayerCommandType Type = ERTSPlayerCommandType::UnitOrder;
		ERTSUnitOrderKind Kind = ERTSUnitOrderKind::None;
		EAbilityID Ability = EAbilityID::IdNoAbility;
		TWeakObjectPtr<AActor> Unit;
		TWeakObjectPtr<AActor> Target;
		FVector Location = FVector::ZeroVector;
		TOptional<FVector> GiftPreviewPoint;
		FPDMergeOffer Offer;
		int32 Units = 0;
		int32 CustomType = 0;
		uint32 Accepted = 0;
		uint32 Pending = 0;
		bool bReset = false;
		bool bOffer = false;
	};

	struct FRun
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<ACPPController> Controller;
		TWeakObjectPtr<AActor> Host;
		TWeakObjectPtr<ASquadController> Witness;
		TWeakObjectPtr<ASquadController> RamWitness;
		TWeakObjectPtr<ASquadController> Pack;
		TWeakObjectPtr<AActor> AimActor;
		TWeakObjectPtr<AActor> ManualSelection;
		TOptional<FVector> AimGround;
		TOptional<FVector> GiftSample;
		FVector TailGoal = FVector::ZeroVector;
		FPDMergeSnapshot State;
		FPDMergeSettings Settings;
		PDMergeUI::FMergePreview Preview;
		FSubmitSample Submit;
		FMembers Original;
		FMembers Consenting;
		double Entered = 0.0;
		double LastTickAt = 0.0;
		double WorldClockChangedAt = 0.0;
		double NextSweep = 0.0;
		double TrialReady = 0.0;
		double NextPrefixQuote = 0.0;
		float InitialHealth = 0.f;
		uint64 Sequence = 0;
		uint64 PreviewSequence = 0;
		uint64 GiftSequence = 0;
		uint64 AwaitAfter = 0;
		uint64 SubmitCount = 0;
		uint64 SubmitBefore = 0;
		uint64 MoveSerial = 0;
		uint64 ExitFrame = 0;
		uint64 EscapeFrame = 0;
		int32 SpawnId = 0;
		int32 Lane = 0;
		int32 OfferId = 0;
		EPDMergeResult GiftVerdict = EPDMergeResult::Unavailable;
		EStep Step = EStep::Start;
		EProbe Probe = EProbe::Plain;
		EMeal Meal = EMeal::First;
		bool bManualApplied = false;
		bool bFarGift = true;
		bool bSawTail = false;
		bool bSawCooling = false;
		bool bVisualHover = false;
		bool bVisualBarred = false;
		bool bVisualAllowed = false;
		bool bVisualFeed = false;
	};

	TUniquePtr<FRun> Run;

	bool IsManualLane(const FRun& State) { return State.Lane == 2; }
	bool IsWalker(const FRun& State) { return State.Lane == 1; }
	const TCHAR* LaneName(const FRun& State)
	{
		return IsManualLane(State) ? TEXT("RamManual") : (IsWalker(State) ? TEXT("Walker") : TEXT("Ram"));
	}

	void Checkpoint(const FRun& State, const TCHAR* Name)
	{
		UE_LOG(LogPDMergePlayerInput, Display, TEXT("RTS.PDMerge.PlayerInput CHECK %s %s"), LaneName(State), Name);
	}

	void Enter(FRun& State, const EStep Step)
	{
		State.Step = Step;
		State.Entered = State.LastTickAt;
		State.AwaitAfter = State.Sequence;
	}

	void Finish(FRun& State, const TCHAR* Cause = nullptr)
	{
		if (Cause)
		{
			const ACPPController* const Controller = State.Controller.Get();
			UE_LOG(LogPDMergePlayerInput, Error, TEXT("RTS.PDMerge.PlayerInput RESULT FAIL %s stage=%s probe=%d meal=%d %s selected=%s host=%s pack=%s offer=%d preview=%llu gift=%llu submit=%llu paid=%d ripe=%.2f ready=%.2f"),
				LaneName(State), StepNames[static_cast<int32>(State.Step)], int32(State.Probe), int32(State.Meal), Cause,
				*GetNameSafe(Controller ? Controller->GetPrimarySelectedUnit() : nullptr), *GetNameSafe(State.Host.Get()),
				*GetNameSafe(State.Pack.Get()), State.OfferId, State.PreviewSequence, State.GiftSequence,
				State.SubmitCount, State.State.Paid, State.State.Ripe, State.State.ReadySeconds);
		}
		else
		{
			UE_LOG(LogPDMergePlayerInput, Display, TEXT("RTS.PDMerge.PlayerInput RESULT PASS %s"),
				Options().bVisual ? TEXT("visual") : TEXT("headless"));
		}
		State.AimActor.Reset();
		State.AimGround.Reset();
		State.Preview = {};
		State.Submit = {};
		State.ExitFrame = GFrameCounter + 4;
		Enter(State, EStep::Done);
	}

	void WorldCleanup(UWorld* World, bool, bool)
	{
		if (Run && Run->World.Get(true) == World)
		{
			Run.Reset();
		}
	}

	FRun* FindRun(const ACPPController& Controller)
	{
		return Run && Run->Step != EStep::Done && Run->Controller.Get() == &Controller
			&& Run->World.Get() == Controller.GetWorld() ? Run.Get() : nullptr;
	}

	void SweepEnemyFixture(FRun& State, UWorld& World)
	{
		if (State.LastTickAt < State.NextSweep)
		{
			return;
		}
		State.NextSweep = State.LastTickAt + EnemySweepSeconds;
		for (TActorIterator<AActor> Unit(&World); Unit; ++Unit)
		{
			const URTSComponent* const RTS = Unit->FindComponentByClass<URTSComponent>();
			if (IsValid(RTS) && RTS->GetOwningPlayer() == RTSPlayers::FirstAIPlayer && not Unit->IsA<ANomadicVehicle>())
			{
				Unit->Destroy();
			}
		}
	}

	float Health(const AActor& Actor)
	{
		const UHealthComponent* const Component = Actor.FindComponentByClass<UHealthComponent>();
		return IsValid(Component) ? Component->GetCurrentHealth() : 0.f;
	}

	FMembers Members(const ASquadController& Pack)
	{
		FMembers Result;
		for (ASquadUnit* Member : Pack.GetSquadUnitsForNetRoster())
		{
			if (IsValid(Member) && Member->IsUnitAlive())
			{
				Result.AddUnique(Member);
			}
		}
		return Result;
	}

	bool HasRoster(const ASquadController& Pack, const int32 Count)
	{
		const USquadReinforcementComponent* const Slots = Pack.FindComponentByClass<USquadReinforcementComponent>();
		return IsValid(Slots) && Slots->GetExpectedSquadUnitCount() == Count
			&& Pack.GetCurrentAliveSquadUnitCountPure() == Count;
	}

	void ReceiveSpawn(FRun& State, AActor* Actor, const ESpawn Kind)
	{
		if (not IsValid(Actor))
		{
			Finish(State, TEXT("fixture spawn returned no actor"));
			return;
		}
		PDMerge::Core::MarkPermanentSpawn(*Actor);
		if (Kind == ESpawn::Host)
		{
			State.Host = Actor;
			return;
		}
		ASquadController* const Pack = Cast<ASquadController>(Actor);
		if (not IsValid(Pack))
		{
			Finish(State, TEXT("fixture spawn returned no squad"));
			return;
		}
		(Kind == ESpawn::Pack ? State.Pack : State.Witness) = Pack;
		if (Kind == ESpawn::Witness && State.Lane == 0)
		{
			State.RamWitness = Pack;
		}
	}

	void Spawn(FRun& State, UObject& Owner, const ESpawn Kind)
	{
		const bool bHost = Kind == ESpawn::Host;
		const ETankSubtype Tank = IsWalker(State) ? ETankSubtype::Tank_PD_QuillWalker : ETankSubtype::Tank_PD_Ram;
		const FTrainingOption Option = bHost ? FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Tank))
			: FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers));
		const TCHAR* const Path = bHost ? (IsWalker(State)
			? TEXT("QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C") : TEXT("Ram/BP_PD_Ram.BP_PD_Ram_C"))
			: TEXT("Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C");
		const FVector LanePad = TestPad + FVector(IsWalker(State) ? 3000.f : 0.f, 0.f, 0.f);
		const FVector Probe = bHost ? LanePad : Kind == ESpawn::Witness ? LanePad + FVector(1000.f, -200.f, 0.f)
			: State.Host->GetActorLocation() + FVector(State.Meal == EMeal::Prefix ? -900.f : 0.f, -1600.f, 0.f);
		FVector Ground;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(&Owner, Probe, Ground))
		{
			Finish(State, TEXT("fixture pad has no terrain"));
			return;
		}
		const EStep Step = bHost ? EStep::SpawnHost : Kind == ESpawn::Witness ? EStep::SpawnWitness : EStep::SpawnPack;
		Enter(State, Step);
		const int32 SpawnId = ++State.SpawnId;
		const TWeakObjectPtr<UWorld> WeakWorld = State.World;
		const TSoftClassPtr<AActor> Asset(FSoftObjectPath(FString(TEXT("/Game/RTS_Survival/Units/PurpleDeath/")) + Path));
		ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&Owner);
		if (not IsValid(Spawner) || not Spawner->AsyncSpawnClassAtLocation(Asset, Option, Ground, &Owner, SpawnId,
			[WeakWorld, Step, Kind](const FTrainingOption&, AActor* Actor, const int32 Id)
			{
				if (Run && Run->World == WeakWorld && Run->SpawnId == Id && Run->Step == Step)
				{
					ReceiveSpawn(*Run, Actor, Kind);
				}
			}, FRotator(0.f, 90.f, 0.f), RTSPlayers::HumanPlayer))
		{
			if (State.Step != EStep::Done)
			{
				Finish(State, TEXT("fixture async spawn request refused"));
			}
		}
	}

	UCommandData* CommandData(AActor& Actor)
	{
		ICommands* const Orders = Cast<ICommands>(&Actor);
		return Orders ? Orders->GetIsValidCommandData() : nullptr;
	}

	bool GroundMove(ACPPController& Controller, AActor& Actor, const FVector& Probe, const bool bReplace, FVector& OutGround)
	{
		if (not GlobalAbilityHelpers::TryFindGroundLocation(&Actor, Probe, OutGround))
		{
			return false;
		}
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::MoveUnits;
		Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, bReplace);
		FRTSPlayerCommandUnit& Unit = Command.Units.AddDefaulted_GetRef();
		Unit.Unit.Actor = &Actor;
		Unit.Location = OutGround;
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
		return Result.NumAccepted == 1 && Result.PendingId == 0;
	}

	bool SelectPack(ACPPController& Controller, const ASquadController& Pack)
	{
		const FMembers Living = Members(Pack);
		if (Living.IsEmpty())
		{
			return false;
		}
		Controller.SelectSingleUnitFromUI(Living[0].Get());
		return Controller.GetPrimarySelectedUnit() == &Pack && Controller.TSelectedSquadControllers.Num() == 1;
	}

	template <typename WidgetType>
	WidgetType* FindWidget(ACPPController& Controller, TFunctionRef<bool(const WidgetType&)> Matches)
	{
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Controller, Widgets, WidgetType::StaticClass(), false);
		WidgetType* Found = nullptr;
		for (UUserWidget* Widget : Widgets)
		{
			WidgetType* const Item = Cast<WidgetType>(Widget);
			if (IsValid(Item) && Item->GetOwningPlayer() == &Controller && Matches(*Item))
			{
				if (Found)
				{
					return nullptr;
				}
				Found = Item;
			}
		}
		return Found;
	}

	UButton* CardButton(ACPPController& Controller, const EAbilityID Ability, const int32 Slot)
	{
		AGameUIController* const UI = Controller.GetGameUIController();
		const UMainGameUI* const HUD = Controller.GetMainMenuUI();
		const int32 Subtype = Ability == EAbilityID::IdPDGift ? PDMergeUI::GiftSubtype : 0;
		if (not IsValid(UI) || not IsValid(HUD) || UI->GetPrimarySelectedAbilityArray().IndexOfByPredicate(
			[Ability, Subtype](const FUnitAbilityEntry& Entry) { return Entry.AbilityId == Ability && Entry.CustomType == Subtype; }) != Slot
			|| UI->GetActiveAbilityEntry(Slot).AbilityId != Ability)
		{
			return nullptr;
		}
		const UObject* const Icon = HUD->GetActionButtonIconResource(Slot);
		if (not IsValid(Icon))
		{
			return nullptr;
		}
		const UW_ItemActionUI* const Item = FindWidget<UW_ItemActionUI>(Controller, [Ability, Icon](const UW_ItemActionUI& Widget)
		{
			return Widget.GetAbility() == Ability && Widget.GetActionIconResource() == Icon && Widget.IsVisible();
		});
		UButton* const Button = Item && Item->WidgetTree
			? Cast<UButton>(Item->WidgetTree->FindWidget(TEXT("M_ActionItemButton"))) : nullptr;
		return IsValid(Button) && Button->GetIsEnabled() && Button->IsVisible() ? Button : nullptr;
	}

	bool TooltipMatches(ACPPController& Controller, const EAbilityID Ability, const TCHAR* RequiredText = nullptr)
	{
		const UW_ActionUIDescription* const Tooltip = FindWidget<UW_ActionUIDescription>(Controller,
			[](const UW_ActionUIDescription&) { return true; });
		const UWidgetTree* const Tree = Tooltip ? Tooltip->WidgetTree.Get() : nullptr;
		const URichTextBlock* const Title = Tree ? Cast<URichTextBlock>(Tree->FindWidget(TEXT("M_AbilityTitle"))) : nullptr;
		const URichTextBlock* const Body = Tree ? Cast<URichTextBlock>(Tree->FindWidget(TEXT("M_AbilityDescription"))) : nullptr;
		FText ExpectedTitle;
		FText ExpectedBody;
		if (not Title || not Body || not PDMergeUI::CardDescription(Controller.GetPrimarySelectedUnit(), Ability, false,
			ExpectedTitle, ExpectedBody) || not Title->GetText().EqualTo(ExpectedTitle))
		{
			return false;
		}
		const FText ActualBody = Body->GetText();
		return ((Options().bVisual && RequiredText) || ActualBody.EqualTo(ExpectedBody))
			&& (not RequiredText || ActualBody.ToString().Contains(RequiredText));
	}

	bool Hover(ACPPController& Controller, UButton& Button, const EAbilityID Ability, const TCHAR* RequiredText = nullptr)
	{
		if (not Button.OnHovered.IsBound() || not Button.OnUnhovered.IsBound())
		{
			return false;
		}
		Button.OnHovered.Broadcast();
		const bool bMatches = TooltipMatches(Controller, Ability, RequiredText);
		Button.OnUnhovered.Broadcast();
		return bMatches;
	}

	bool Click(UButton& Button)
	{
		if (not Button.OnClicked.IsBound())
		{
			return false;
		}
		Button.OnClicked.Broadcast();
		return true;
	}

	bool RightClick(FInvoke Invoke)
	{
		return Invoke(SecondaryClickStartFunction) && Invoke(SecondaryClickFunction);
	}

	bool WithoutSubmit(const FRun& State, TFunctionRef<bool()> Input, const bool bCheckRouter = true)
	{
		const TGuardValue<bool> ObserveRouter(FRTSOrderSession::bCheckingSelection, true);
		const uint64 Calls = FRTSOrderSession::RouterCalls;
		const uint64 Submits = State.SubmitCount;
		return Input() && State.SubmitCount == Submits && (not bCheckRouter || FRTSOrderSession::RouterCalls == Calls);
	}

	void ResetLane(FRun& State, UObject& Owner)
	{
		State.Host.Reset();
		State.Witness.Reset();
		State.Pack.Reset();
		State.AimActor.Reset();
		State.AimGround.Reset();
		State.ManualSelection.Reset();
		State.InitialHealth = 0.f;
		State.State = {};
		State.Settings = {};
		State.Meal = EMeal::First;
		State.Probe = IsManualLane(State) || Options().bVisual ? EProbe::Feed : EProbe::Plain;
		State.bManualApplied = false;
		State.bSawCooling = false;
		State.bVisualHover = State.bVisualBarred = State.bVisualAllowed = State.bVisualFeed = false;
		Spawn(State, Owner, ESpawn::Host);
	}

	void NextLane(FRun& State, UObject& Owner)
	{
		const int32 Lanes = Options().bVisual ? 2 : 3;
		if (State.Lane + 1 == Lanes)
		{
			Finish(State);
			return;
		}
		++State.Lane;
		ResetLane(State, Owner);
	}

	bool HostReady(FRun& State, AActor& Host)
	{
		if (not PDMerge::Read(Host, State.State) || not PDMerge::GetSettings(Host, State.Settings))
		{
			return false;
		}
		const EPDGiftShape Expected = IsWalker(State) ? EPDGiftShape::Wire : EPDGiftShape::Fan;
		if (State.Settings.Capacity != Full || State.Settings.Weight != 1 || State.Settings.Shape != Expected
			|| FMath::CeilToInt(State.Settings.Capacity * State.Settings.TrialFraction) != PackSize)
		{
			Finish(State, TEXT("unexpected M1 intake table"));
			return false;
		}
		const UHealthComponent* const Component = Host.FindComponentByClass<UHealthComponent>();
		if (not IsValid(Component) || Component->GetMaxHealth() <= 0.f)
		{
			return false;
		}
		State.InitialHealth = Component->GetCurrentHealth();
		if (not FMath::IsNearlyEqual(State.InitialHealth, Component->GetMaxHealth()))
		{
			Finish(State, TEXT("fixture host started damaged"));
			return false;
		}
		return true;
	}

	void PreparePack(FRun& State, ACPPController& Controller, AActor& Host, ASquadController& Pack)
	{
		if (not Pack.GetIsSquadFullyLoadedAndInitialized() || not IsValid(PDMerge::Core::Component(Pack))
			|| not HasRoster(Pack, PackSize))
		{
			return;
		}
		const bool bPrefix = State.Meal == EMeal::Prefix;
		const double Elapsed = State.LastTickAt - State.Entered;
		if (bPrefix && State.LastTickAt < State.NextPrefixQuote && Elapsed < AfterStopTimeout)
		{
			return;
		}
		const FPDMergeQuote Quote = PDMerge::Quote(Pack, Host);
		const int32 Limit = bPrefix ? HalfPack : PackSize;
		// The roster has six originals. At nine paid the quote exposes just the three open places.
		UE_LOG(LogPDMergePlayerInput, Display,
			TEXT("RTS.PDMerge.PlayerInput %s paid=%d Quote.Result=%d allowed=%d Offer.Limit=%d Members.Num()=%d"),
			LaneName(State), Quote.Paid, static_cast<int32>(Quote.Result), Quote.Result == EPDMergeResult::Allowed,
			Quote.Offer.Limit, Quote.Offer.Members.Num());
		// A newly spawned pack may still be landing. Recheck the same actors without issuing an order.
		const bool bTransient = Quote.Result == EPDMergeResult::Unavailable || Quote.Result == EPDMergeResult::Wounded
			|| Quote.Result == EPDMergeResult::Busy || Quote.Result == EPDMergeResult::NoRoom;
		if (bPrefix && bTransient && Elapsed < AfterStopTimeout)
		{
			State.NextPrefixQuote = State.LastTickAt + 0.1;
			return;
		}
		if (Quote.Result != EPDMergeResult::Allowed || Quote.Offer.Limit != Limit || Quote.Offer.Members.Num() != Limit
			|| (bPrefix && Quote.Paid != Full - HalfPack))
		{
			Finish(State, TEXT("fixture lacks the expected fresh original-member quote"));
			return;
		}
		State.Original = Members(Pack);
		if (State.Original.Num() != PackSize || not SelectPack(Controller, Pack))
		{
			Finish(State, TEXT("fixture could not select the original donor pack"));
			return;
		}
		State.AimActor = &Host;
		State.OfferId = 0;
		State.MoveSerial = 0;
		State.SubmitBefore = State.SubmitCount;
		if (Options().bVisual)
		{
			Checkpoint(State, TEXT("hover_Merge_then_click_card_aim_at_other_Crawlers_then_host_and_confirm"));
		}
		if (State.Meal == EMeal::StopAtNine)
		{
			FVector Goal;
			if (not GroundMove(Controller, Pack, Pack.GetActorLocation() + FVector(-1000.f, 800.f, 0.f), true, Goal))
			{
				Finish(State, TEXT("could not seed donor movement for Shift"));
				return;
			}
		}
		Enter(State, EStep::Card);
	}

	void TickSpawn(FRun& State, UObject& Owner, ACPPController& Controller)
	{
		AActor* const Host = State.Host.Get();
		if (not Host)
		{
			return;
		}
		if (State.Step == EStep::SpawnHost && HostReady(State, *Host))
		{
			if (Options().bVisual)
			{
				Controller.FocusCameraOnLocation(Host->GetActorLocation() - FVector(0.f, 550.f, 0.f));
			}
			if (IsManualLane(State))
			{
				State.Witness = State.RamWitness;
				Spawn(State, Owner, ESpawn::Pack);
				return;
			}
			Spawn(State, Owner, ESpawn::Witness);
		}
		else if (State.Step == EStep::SpawnWitness)
		{
			const ASquadController* const Witness = State.Witness.Get();
			if (Witness && Witness->GetIsSquadFullyLoadedAndInitialized() && HasRoster(*Witness, PackSize))
			{
				Spawn(State, Owner, ESpawn::Pack);
			}
		}
		else if (State.Step == EStep::SpawnPack)
		{
			ASquadController* const Pack = State.Pack.Get();
			if (Pack)
			{
				PreparePack(State, Controller, *Host, *Pack);
			}
		}
	}

	void ReadMergeOrders(AActor& Pack, TArray<FQueueCommand>& Orders)
	{
		const UCommandData* const Data = CommandData(Pack);
		if (IsValid(Data))
		{
			Data->CopyPDMergeOrders(Orders);
		}
	}

	void PlainRmb(FRun& State, ACPPController& Controller, FInvoke Invoke)
	{
		// The existing unarmed RMB handler reads viewport coordinates even with the fixture world hit.
		FVector2D MousePosition = FVector2D::ZeroVector;
		if (not Controller.GetMousePosition(MousePosition.X, MousePosition.Y))
		{
			Finish(State, TEXT("unarmed RMB requires a viewport with readable mouse coordinates"));
			return;
		}
		AActor* const Pack = State.Pack.Get();
		TArray<FQueueCommand> Orders;
		if (not Pack || not WithoutSubmit(State, [&Invoke]() { return RightClick(Invoke); }, false))
		{
			Finish(State, TEXT("unarmed RMB submitted Merge or failed to reach controller"));
			return;
		}
		ReadMergeOrders(*Pack, Orders);
		UButton* const Stop = CardButton(Controller, EAbilityID::IdStop, 2);
		if (not Orders.IsEmpty() || State.State.Paid != 0 || not Stop || not Click(*Stop))
		{
			Finish(State, TEXT("unarmed RMB changed Merge state or ordinary Stop slot is missing"));
			return;
		}
		Checkpoint(State, TEXT("plain_rmb"));
		State.Probe = EProbe::Escape;
		Enter(State, EStep::Card);
	}

	void MergeCard(FRun& State, ACPPController& Controller, FInvoke Invoke)
	{
		UButton* const Button = CardButton(Controller, EAbilityID::IdPDMerge, MergeSlot);
		if (not Button)
		{
			return;
		}
		if (State.Probe == EProbe::Plain)
		{
			if (not Hover(Controller, *Button, EAbilityID::IdPDMerge))
			{
				Finish(State, TEXT("Merge slot did not publish its real hover description"));
				return;
			}
			Checkpoint(State, TEXT("slot_hover"));
			PlainRmb(State, Controller, Invoke);
			return;
		}
		if (State.Meal == EMeal::StopAtNine)
		{
			ASquadController* const Pack = State.Pack.Get();
			const UCommandData* const Data = Pack ? CommandData(*Pack) : nullptr;
			if (not IsValid(Data) || Data->GetCurrentlyActiveCommandType() != EAbilityID::IdMove)
			{
				return;
			}
			State.MoveSerial = Data->GetCurrentCommandExecutionSerial();
		}
		if (State.Probe == EProbe::Refusal)
		{
			const ASquadController* const Witness = State.Witness.Get();
			const FMembers Living = Witness ? Members(*Witness) : FMembers();
			if (Living.IsEmpty())
			{
				Finish(State, TEXT("missing refusal target"));
				return;
			}
			State.AimActor = Living[0].Get();
		}
		Enter(State, EStep::Aim);
		if (not WithoutSubmit(State, [Button]() { return Click(*Button); }))
		{
			Finish(State, TEXT("Merge card did not arm through its bound click without submitting"));
		}
	}

	void ConfirmCancel(FRun& State, ACPPController& Controller, FInvoke Invoke, AActor& Host, ASquadController& Pack)
	{
		if (State.Probe == EProbe::Escape && GFrameCounter <= State.EscapeFrame + 1)
		{
			return;
		}
		const bool bEscape = State.Probe == EProbe::Escape;
		if (bEscape)
		{
			State.EscapeFrame = GFrameCounter;
		}
		if (not WithoutSubmit(State, [&Invoke, bEscape]() { return bEscape ? Invoke(EscapeFunction) : RightClick(Invoke); })
			|| not WithoutSubmit(State, [&Invoke]() { return Invoke(PrimaryClickFunction); })
			|| Controller.GetPrimarySelectedUnit() != &Host || not SelectPack(Controller, Pack))
		{
			Finish(State, TEXT("cancel routed an order or failed to restore ordinary world selection"));
			return;
		}
		Checkpoint(State, bEscape ? TEXT("escape") : TEXT("armed_rmb"));
		State.Probe = bEscape ? EProbe::RightCancel : EProbe::Refusal;
		Enter(State, EStep::Card);
	}

	bool MergeAccepted(FRun& State, AActor& Host, ASquadController& Pack, const bool bShift)
	{
		const FSubmitSample& Submit = State.Submit;
		const int32 Limit = State.Meal == EMeal::Prefix ? HalfPack : PackSize;
		if (State.SubmitCount != State.SubmitBefore + 1 || Submit.Type != ERTSPlayerCommandType::UnitOrder
			|| Submit.Kind != ERTSUnitOrderKind::PDMerge || Submit.Ability != EAbilityID::IdPDMerge
			|| Submit.Units != 1 || Submit.Unit.Get() != &Pack || Submit.Target.Get() != &Host || Submit.bReset == bShift
			|| Submit.Accepted != 1 || Submit.Pending != 0 || not Submit.bOffer || Submit.Offer.Limit != Limit
			|| Submit.Offer.Members != State.Consenting)
		{
			Finish(State, TEXT("real Merge submission did not match the bounded selected offer"));
			return false;
		}
		TArray<FQueueCommand> Orders;
		ReadMergeOrders(Pack, Orders);
		if (Orders.Num() != 1 || Orders[0].TargetActor.Get() != &Host || Orders[0].CustomType == 0)
		{
			Finish(State, TEXT("accepted Merge missing its unique live queue offer and target"));
			return false;
		}
		State.OfferId = Orders[0].CustomType;
		Checkpoint(State, State.Meal == EMeal::Prefix ? TEXT("bounded_prefix_submit") : TEXT("confirm"));
		Enter(State, bShift ? EStep::Queue : EStep::Feeding);
		return true;
	}

	bool CaptureConsent(FRun& State, AActor& Host, ASquadController& Pack)
	{
		const int32 Limit = State.Meal == EMeal::Prefix ? HalfPack : PackSize;
		if (State.Preview.Sources.Num() != 1 || State.Preview.Sources[0].Source.Get() != &Pack)
		{
			return false;
		}
		const FPDMergeOffer& Offer = State.Preview.Sources[0].Offer;
		const FPDMergeQuote Quote = PDMerge::Quote(Pack, Host);
		if (Quote.Result != EPDMergeResult::Allowed || Quote.Offer.Limit != Limit || Offer.Limit != Limit
			|| Offer.Members.Num() != Limit || Quote.Offer.Members.Num() != Limit || State.Original.Num() != PackSize)
		{
			return false;
		}
		State.Consenting.Reset(Limit);
		for (int32 Index = 0; Index < Limit; ++Index)
		{
			const TWeakObjectPtr<ASquadUnit> Member = Offer.Members[Index];
			if ((State.Meal == EMeal::Prefix && Member != Quote.Offer.Members[Index])
				|| not State.Original.Contains(Member) || State.Consenting.Contains(Member))
			{
				return false;
			}
			State.Consenting.Add(Member);
		}
		return true;
	}

	void ConfirmMerge(FRun& State, ACPPController& Controller, AActor& Host, ASquadController& Pack, FInvoke Invoke, FShift SetShift)
	{
		if (not CaptureConsent(State, Host, Pack))
		{
			Finish(State, TEXT("preview did not contain the expected original-member prefix"));
			return;
		}
		const bool bShift = State.Meal == EMeal::StopAtNine;
		const bool bPrior = Controller.GetIsShiftPressed();
		const bool bSet = SetShift(bShift) && Controller.GetIsShiftPressed() == bShift;
		State.SubmitBefore = State.SubmitCount;
		const TGuardValue<bool> ObserveRouter(FRTSOrderSession::bCheckingSelection, true);
		const uint64 Calls = FRTSOrderSession::RouterCalls;
		const bool bInvoked = bSet && Invoke(PrimaryClickFunction);
		const bool bRestored = SetShift(bPrior) && Controller.GetIsShiftPressed() == bPrior;
		if (not bInvoked || not bRestored || FRTSOrderSession::RouterCalls != Calls + 1)
		{
			Finish(State, TEXT("confirmation did not route exactly once or the modifier could not be restored"));
			return;
		}
		if (MergeAccepted(State, Host, Pack, bShift) && bShift)
		{
			const UCommandData* const Data = CommandData(Pack);
			FPDMergeSourceSnapshot Lease;
			if (not IsValid(Data) || State.MoveSerial == 0 || Data->GetCurrentCommandExecutionSerial() != State.MoveSerial
				|| Data->GetCurrentlyActiveCommandType() != EAbilityID::IdMove
				|| not PDMerge::ReadSource(Pack, Lease) || Lease.Host.IsValid() || Lease.Phase != EPDMergePhase::None)
			{
				Finish(State, TEXT("Shift did not preserve the active Move and defer the Merge lease"));
			}
		}
	}

	void MergeAim(FRun& State, ACPPController& Controller, AActor& Host, FInvoke Invoke, FShift SetShift)
	{
		ASquadController* const Pack = State.Pack.Get();
		if (not Pack || State.PreviewSequence <= State.AwaitAfter || State.Preview.Host != State.AimActor)
		{
			return;
		}
		if (State.Probe == EProbe::Refusal)
		{
			if (State.Preview.Result != EPDMergeResult::WrongPair || not WithoutSubmit(State, [&Invoke]()
				{ return Invoke(PrimaryClickFunction); }))
			{
				Finish(State, TEXT("wrong-pair confirmation did not refuse without routing"));
				return;
			}
			Checkpoint(State, TEXT("refused"));
			State.Probe = EProbe::Feed;
			State.AimActor = &Host;
			Enter(State, EStep::Card);
			return;
		}
		if (State.Preview.Result != EPDMergeResult::Allowed)
		{
			Finish(State, TEXT("fresh Merge preview refused the healthy fixture host"));
			return;
		}
		if (State.Probe != EProbe::Feed)
		{
			ConfirmCancel(State, Controller, Invoke, Host, *Pack);
			return;
		}
		ConfirmMerge(State, Controller, Host, *Pack, Invoke, SetShift);
	}

	void TickQueued(FRun& State, AActor& Host)
	{
		ASquadController* const Pack = State.Pack.Get();
		const UCommandData* const Data = Pack ? CommandData(*Pack) : nullptr;
		if (not IsValid(Data))
		{
			Finish(State, TEXT("Shift donor vanished before execution"));
			return;
		}
		TArray<FQueueCommand> Orders;
		ReadMergeOrders(*Pack, Orders);
		if (not PDMergeUI::HasLiveOffer(Orders, State.OfferId, State.Host))
		{
			Finish(State, TEXT("queued Merge was replaced or dropped"));
			return;
		}
		FPDMergeSourceSnapshot Lease;
		if (Data->GetCurrentlyActiveCommandType() == EAbilityID::IdPDMerge && PDMerge::ReadSource(*Pack, Lease)
			&& Lease.Host.Get() == &Host && Lease.ExecutionSerial == Data->GetCurrentCommandExecutionSerial()
			&& Lease.ExecutionSerial != State.MoveSerial)
		{
			Checkpoint(State, TEXT("shift_queue"));
			Enter(State, EStep::Feeding);
		}
	}

	bool OriginalsRemaining(const FRun& State, const ASquadController& Pack, const bool bPrefix)
	{
		const FMembers Living = Members(Pack);
		if (Living.Num() != HalfPack || not HasRoster(Pack, HalfPack))
		{
			return false;
		}
		for (const TWeakObjectPtr<ASquadUnit>& Survivor : Living)
		{
			if (not State.Original.Contains(Survivor) || (bPrefix && State.Consenting.Contains(Survivor)))
			{
				return false;
			}
		}
		return true;
	}

	void StopSecondMeal(FRun& State, ACPPController& Controller)
	{
		const int32 StopPaid = PackSize + HalfPack;
		if (State.State.Paid < StopPaid)
		{
			return;
		}
		ASquadController* const Pack = State.Pack.Get();
		UButton* const Stop = CardButton(Controller, EAbilityID::IdStop, 2);
		if (State.State.Paid != StopPaid || not Pack || not OriginalsRemaining(State, *Pack, false)
			|| not Stop || not Click(*Stop))
		{
			Finish(State, TEXT("missed exact nine-paid Stop fixture or failed to use the real Stop slot"));
			return;
		}
		Enter(State, EStep::Stopped);
	}

	void AfterStop(FRun& State, UObject& Owner)
	{
		ASquadController* const Pack = State.Pack.Get();
		if (not Pack || State.State.Paid != PackSize + HalfPack || not OriginalsRemaining(State, *Pack, false))
		{
			Finish(State, TEXT("Stop did not preserve the three remaining originals and nine paid"));
			return;
		}
		FPDMergeSourceSnapshot Lease;
		TArray<FQueueCommand> Orders;
		ReadMergeOrders(*Pack, Orders);
		if (not Orders.IsEmpty() || not PDMerge::ReadSource(*Pack, Lease) || Lease.Host.IsValid())
		{
			if (State.LastTickAt - State.Entered >= AfterStopTimeout)
			{
				Finish(State, TEXT("Stop at nine did not release its order and lease within three seconds"));
			}
			return;
		}
		State.NextPrefixQuote = 0.0;
		Checkpoint(State, TEXT("stop_at_nine"));
		State.Pack.Reset();
		State.Meal = EMeal::Prefix;
		Spawn(State, Owner, ESpawn::Pack);
	}

	void CheckFinalOriginal(FRun& State, ACPPController& Controller, AActor& Host)
	{
		if (IsManualLane(State) && not State.bManualApplied && State.State.Paid > 0 && State.State.Paid < PackSize)
		{
			const ASquadController* const Witness = State.Witness.Get();
			if (not Witness || not SelectPack(Controller, *Witness))
			{
				Finish(State, TEXT("could not manually switch selection during real intake"));
				return;
			}
			State.ManualSelection = Controller.GetPrimarySelectedUnit();
			State.bManualApplied = true;
		}
		if (State.bManualApplied && Controller.GetPrimarySelectedUnit() != State.ManualSelection.Get())
		{
			Finish(State, TEXT("intake stole the manually changed selection"));
			return;
		}
		if (State.State.Paid != PackSize || State.Pack.IsValid() || State.Original.ContainsByPredicate(
			[](const TWeakObjectPtr<ASquadUnit>& Member) { return Member.IsValid(); }))
		{
			return;
		}
		if (IsManualLane(State))
		{
			if (not State.bManualApplied)
			{
				Finish(State, TEXT("all originals retired before the manual selection was exercised"));
				return;
			}
			// Confirm the witness is still selected on another controller tick after removal.
			State.ExitFrame = GFrameCounter + 2;
			Enter(State, EStep::ManualSelection);
			return;
		}
		if (Controller.GetPrimarySelectedUnit() == &Host)
		{
			Checkpoint(State, TEXT("handoff"));
			Enter(State, EStep::Growing);
			return;
		}
		// Queue cleanup can precede the deferred selection application. Keep waiting for the real handoff.
	}

	void TickFeeding(FRun& State, ACPPController& Controller, AActor& Host)
	{
		if (State.Meal == EMeal::First)
		{
			CheckFinalOriginal(State, Controller, Host);
			return;
		}
		if (State.TrialReady <= 0.0 || State.State.ReadySeconds != State.TrialReady || not State.State.bTrialSpent)
		{
			Finish(State, TEXT("native intake reset the trial or its shared cooldown"));
			return;
		}
		if (State.Meal == EMeal::StopAtNine)
		{
			StopSecondMeal(State, Controller);
			return;
		}
		if (State.State.Paid == Full)
		{
			ASquadController* const Pack = State.Pack.Get();
			if (not Pack || not OriginalsRemaining(State, *Pack, true))
			{
				Finish(State, TEXT("bounded offer consumed a non-consenting original or backfilled a slot"));
				return;
			}
			TArray<FQueueCommand> Orders;
			ReadMergeOrders(*Pack, Orders);
			if (Orders.IsEmpty())
			{
				Checkpoint(State, TEXT("bounded_prefix"));
				Controller.SelectSingleUnitFromUI(&Host);
				Enter(State, EStep::Cooldown);
			}
		}
	}

	void GrowingCard(FRun& State, ACPPController& Controller, AActor& Host)
	{
		UButton* const Button = CardButton(Controller, EAbilityID::IdPDGift, GiftSlot);
		if (not Button)
		{
			return;
		}
		const EPDMergeResult Verdict = PDMerge::CanSpend(Host);
		if (Verdict != EPDMergeResult::Growing || not Hover(Controller, *Button, EAbilityID::IdPDGift,
			*PDMergeUI::Refusal(EPDMergeResult::Growing)) || not WithoutSubmit(State, [Button]() { return Click(*Button); }))
		{
			Finish(State, TEXT("growing Gift card refusal or tooltip was not observed"));
			return;
		}
		Checkpoint(State, TEXT("gift_growing"));
		State.bFarGift = true;
		Enter(State, EStep::Trial);
	}

	bool BeginHostMoves(FRun& State, ACPPController& Controller, AActor& Host)
	{
		const FVector Start = Host.GetActorLocation();
		const FVector Forward = Host.GetActorForwardVector().GetSafeNormal2D();
		FVector FrontGoal;
		return GroundMove(Controller, Host, Start + Forward * 1100.f, true, FrontGoal)
			&& GroundMove(Controller, Host, Start + Forward * 2100.f, false, State.TailGoal);
	}

	void TrialCard(FRun& State, ACPPController& Controller, AActor& Host)
	{
		if (State.State.Paid != PackSize || State.State.Ripe < PackSize || PDMerge::CanSpend(Host) != EPDMergeResult::Allowed)
		{
			return;
		}
		UButton* const Button = CardButton(Controller, EAbilityID::IdPDGift, GiftSlot);
		if (not Button)
		{
			return;
		}
		if (State.bFarGift && not Hover(Controller, *Button, EAbilityID::IdPDGift, TEXT("Trial ready")))
		{
			Finish(State, TEXT("live six-ripe tooltip did not show a ready trial"));
			return;
		}
		FVector Point;
		FPDGiftCast Aim;
		const FVector Probe = Host.GetActorLocation() + Host.GetActorForwardVector() * (State.bFarGift ? FarGiftDistance : GiftDistance);
		const EPDMergeResult Expected = State.bFarGift ? EPDMergeResult::OutOfRange : EPDMergeResult::Allowed;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(&Host, Probe, Point) || PDMerge::Aim(Host, Point, Aim) != Expected
			|| not WithoutSubmit(State, [Button]() { return Click(*Button); }))
		{
			Finish(State, TEXT("could not arm Gift at the expected real landscape point"));
			return;
		}
		State.AimGround = Point;
		State.AimActor = &Host;
		Enter(State, EStep::GiftAim);
	}

	bool GiftAccepted(FRun& State, AActor& Host, const FVector& Point)
	{
		const FSubmitSample& Submit = State.Submit;
		FPDMergeSnapshot After;
		if (State.SubmitCount != State.SubmitBefore + 1 || Submit.Type != ERTSPlayerCommandType::UnitOrder
			|| Submit.Kind != ERTSUnitOrderKind::PDGift || Submit.Ability != EAbilityID::IdPDGift
			|| Submit.Units != 1 || Submit.Unit.Get() != &Host || Submit.Target.IsValid() || Submit.bReset || Submit.bOffer
			|| Submit.CustomType != PDMergeUI::GiftSubtype || not Submit.Location.Equals(Point, 0.1f)
			|| Submit.Accepted != 1 || Submit.Pending != 0 || not PDMerge::Read(Host, After)
			|| After.Paid != PackSize || not After.bTrialSpent || After.Cast.Shape != State.Settings.Shape
			|| After.Cast.Serial == 0 || not After.Cast.Aim.Equals(Point, 0.1f) || After.ReadySeconds <= State.LastTickAt
			|| not FMath::IsNearlyEqual(After.ReadySeconds - After.Cast.StartSeconds, double(State.Settings.CooldownSeconds), 0.11))
		{
			Finish(State, TEXT("real Gift did not spend one six-ripe trial at exactly the submitted point"));
			return false;
		}
		State.TrialReady = After.ReadySeconds;
		State.State = After;
		State.AimGround.Reset();
		State.AimActor.Reset();
		Checkpoint(State, TEXT("trial"));
		Enter(State, EStep::Spent);
		return true;
	}

	void GiftAim(FRun& State, ACPPController& Controller, AActor& Host, FInvoke Invoke)
	{
		if (State.GiftSequence <= State.AwaitAfter || not State.GiftSample.IsSet() || not State.AimGround.IsSet()
			|| not State.GiftSample.GetValue().Equals(State.AimGround.GetValue(), 0.1f))
		{
			return;
		}
		if (State.bFarGift)
		{
			FPDMergeSnapshot After;
			if (State.GiftVerdict != EPDMergeResult::OutOfRange || not WithoutSubmit(State, [&Invoke]()
				{ return Invoke(PrimaryClickFunction); }) || not PDMerge::Read(Host, After)
				|| After.bTrialSpent || After.ReadySeconds != State.State.ReadySeconds || not BeginHostMoves(State, Controller, Host))
			{
				Finish(State, TEXT("Gift failed to refuse out of range or native Move fixture failed"));
				return;
			}
			Checkpoint(State, TEXT("gift_range_refusal"));
			State.bFarGift = false;
			Enter(State, EStep::Trial);
			return;
		}
		const UCommandData* const Data = CommandData(Host);
		if (State.GiftVerdict != EPDMergeResult::Allowed || not IsValid(Data)
			|| Data->GetCurrentlyActiveCommandType() != EAbilityID::IdMove || not Data->GetHasQueuedMovementCommandAfterActive())
		{
			Finish(State, TEXT("valid Gift preview or live native Move and queued tail missing"));
			return;
		}
		State.MoveSerial = Data->GetCurrentCommandExecutionSerial();
		State.bSawTail = false;
		State.SubmitBefore = State.SubmitCount;
		const FVector Point = State.GiftSample.GetValue();
		FPDGiftCast ExpectedAim;
		if (PDMerge::Aim(Host, Point, ExpectedAim) != EPDMergeResult::Allowed)
		{
			Finish(State, TEXT("host moved out of the validated Gift preview before confirmation"));
			return;
		}
		const TGuardValue<bool> ObserveRouter(FRTSOrderSession::bCheckingSelection, true);
		const uint64 Calls = FRTSOrderSession::RouterCalls;
		const bool bContinuous = PDMergeGiftsTests::CheckContinuity(Host, [&State, &Invoke, Calls]()
		{
			return Invoke(PrimaryClickFunction) && FRTSOrderSession::RouterCalls == Calls + 1
				&& State.SubmitCount == State.SubmitBefore + 1 && State.Submit.Accepted == 1;
		});
		const UCommandData* const After = CommandData(Host);
		if (not bContinuous || not IsValid(After) || not After->GetHasQueuedMovementCommandAfterActive())
		{
			Finish(State, TEXT("Gift interrupted host command, weapon state or the queued tail"));
			return;
		}
		if (GiftAccepted(State, Host, Point) && not State.State.Cast.Origin.Equals(ExpectedAim.Origin, 0.1f))
		{
			Finish(State, TEXT("accepted Gift origin disagreed with the actual aim guide"));
		}
	}

	void SpentCard(FRun& State, ACPPController& Controller, AActor& Host)
	{
		UButton* const Button = CardButton(Controller, EAbilityID::IdPDGift, GiftSlot);
		if (not Button)
		{
			return;
		}
		const uint32 CastSerial = State.State.Cast.Serial;
		FPDMergeSnapshot After;
		if (PDMerge::CanSpend(Host) != EPDMergeResult::Spent || not Hover(Controller, *Button, EAbilityID::IdPDGift,
			*PDMergeUI::Refusal(EPDMergeResult::Spent)) || not WithoutSubmit(State, [Button]() { return Click(*Button); })
			|| not PDMerge::Read(Host, After) || After.Cast.Serial != CastSerial || After.ReadySeconds != State.TrialReady)
		{
			Finish(State, TEXT("spent trial accepted a second cast or reset its state"));
			return;
		}
		Checkpoint(State, TEXT("spent"));
		Checkpoint(State, TEXT("cooldown_started"));
		Enter(State, EStep::Tail);
	}

	void WaitTail(FRun& State, UObject& Owner, AActor& Host)
	{
		const UCommandData* const Data = CommandData(Host);
		if (not IsValid(Data))
		{
			Finish(State, TEXT("host lost its normal command queue after casting"));
			return;
		}
		if (Data->GetCurrentlyActiveCommandType() == EAbilityID::IdMove)
		{
			State.bSawTail |= Data->GetCurrentCommandExecutionSerial() != State.MoveSerial;
			return;
		}
		if (not State.bSawTail || FVector::DistSquared2D(Host.GetActorLocation(), State.TailGoal) > FMath::Square(GoalRadius))
		{
			return;
		}
		Checkpoint(State, TEXT("host_orders"));
		State.Meal = EMeal::StopAtNine;
		State.Probe = EProbe::Feed;
		Spawn(State, Owner, ESpawn::Pack);
	}

	void Cooldown(FRun& State, UObject& Owner, ACPPController& Controller, AActor& Host)
	{
		if (State.State.ReadySeconds != State.TrialReady || not State.State.bTrialSpent || State.State.Paid != Full)
		{
			Finish(State, TEXT("full size did not retain the six-ripe cast's cooldown deadline"));
			return;
		}
		if (State.State.Ripe < Full)
		{
			return;
		}
		if (State.LastTickAt < State.TrialReady)
		{
			if (PDMerge::CanSpend(Host) != EPDMergeResult::Cooling)
			{
				Finish(State, TEXT("full size allowed a cast before the original deadline"));
				return;
			}
			if (not State.bSawCooling)
			{
				State.bSawCooling = true;
				Checkpoint(State, TEXT("full_cooling"));
			}
			return;
		}
		if (PDMerge::CanSpend(Host) != EPDMergeResult::Allowed)
		{
			Finish(State, TEXT("full-size Gift failed to recover after the recorded game-time deadline"));
			return;
		}
		if (not State.bSawCooling)
		{
			Checkpoint(State, TEXT("full_cooling_no_overlap"));
		}
		Checkpoint(State, TEXT("cooldown_recovered"));
		NextLane(State, Owner);
	}

	bool Shot(FRun& State, const TCHAR* Cue)
	{
		if (FScreenshotRequest::IsScreenshotRequested())
		{
			return false;
		}
		const FString File = FString::Printf(TEXT("PDMergeInput_%s_%s.png"), LaneName(State), Cue);
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / File, true, false);
		Checkpoint(State, Cue);
		return true;
	}

	void VisualMerge(FRun& State, ACPPController& Controller, AActor& Host)
	{
		ASquadController* const Pack = State.Pack.Get();
		if (not Pack)
		{
			Finish(State, TEXT("visual donor vanished before confirmation"));
			return;
		}
		if (State.SubmitCount != State.SubmitBefore)
		{
			if (not State.bVisualHover || not State.bVisualBarred || not State.bVisualAllowed)
			{
				Finish(State, TEXT("visual Merge confirmed before the required hover and target captures"));
				return;
			}
			(void)MergeAccepted(State, Host, *Pack, false);
			return;
		}
		UButton* const Button = CardButton(Controller, EAbilityID::IdPDMerge, MergeSlot);
		if (not State.bVisualHover && Button && Button->IsHovered() && TooltipMatches(Controller, EAbilityID::IdPDMerge))
		{
			State.bVisualHover = Shot(State, TEXT("merge_hover"));
		}
		if (State.bVisualHover && State.PreviewSequence > State.AwaitAfter)
		{
			const AActor* const Target = State.Preview.Host.Get();
			const ASquadController* const Witness = State.Witness.Get();
			const ASquadUnit* const TargetMember = Cast<ASquadUnit>(Target);
			if (not State.bVisualBarred && Witness && TargetMember && Members(*Witness).Contains(TargetMember)
				&& State.Preview.Result == EPDMergeResult::WrongPair)
			{
				State.bVisualBarred = Shot(State, TEXT("merge_barred"));
			}
			if (State.bVisualBarred && Target == &Host && State.Preview.Result == EPDMergeResult::Allowed
				&& CaptureConsent(State, Host, *Pack) && not State.bVisualAllowed)
			{
				State.bVisualAllowed = Shot(State, TEXT("merge_target"));
			}
		}
	}

	void VisualGift(FRun& State, ACPPController& Controller, AActor& Host)
	{
		UButton* const Button = CardButton(Controller, EAbilityID::IdPDGift, GiftSlot);
		const FString Description = State.Step == EStep::Growing ? PDMergeUI::Refusal(EPDMergeResult::Growing) : TEXT("Trial ready");
		const bool bHovering = Button && Button->IsHovered() && TooltipMatches(Controller, EAbilityID::IdPDGift, *Description);
		if (State.Step == EStep::Growing && State.State.Ripe >= PackSize)
		{
			Finish(State, TEXT("the visual growing tooltip was not captured before trial ripeness"));
			return;
		}
		if (State.Step == EStep::Growing && bHovering && PDMerge::CanSpend(Host) == EPDMergeResult::Growing)
		{
			if (Shot(State, TEXT("gift_growing")))
			{
				State.SubmitBefore = State.SubmitCount;
				State.bVisualHover = false;
				State.bVisualAllowed = false;
				Enter(State, EStep::Trial);
			}
			return;
		}
		if (State.Step == EStep::Trial && State.SubmitCount != State.SubmitBefore)
		{
			if (not State.bVisualHover || not State.bVisualAllowed || not State.Submit.GiftPreviewPoint.IsSet())
			{
				Finish(State, TEXT("visual Gift was cast before its real trial hover and ground preview were observed"));
				return;
			}
			const FVector Point = State.Submit.GiftPreviewPoint.GetValue();
			if (GiftAccepted(State, Host, Point))
			{
				State.bVisualHover = false;
			}
			return;
		}
		if (State.Step == EStep::Trial && State.State.Paid == PackSize && State.State.Ripe >= PackSize)
		{
			if (not State.bVisualHover && bHovering && PDMerge::CanSpend(Host) == EPDMergeResult::Allowed)
			{
				State.bVisualHover = Shot(State, TEXT("gift_trial_hover"));
			}
			if (State.bVisualHover && not State.bVisualAllowed && State.GiftSequence > State.AwaitAfter
				&& State.GiftSample.IsSet() && State.GiftVerdict == EPDMergeResult::Allowed)
			{
				State.bVisualAllowed = Shot(State, TEXT("gift_range_guide"));
			}
		}
	}

	void VisualTick(FRun& State, UObject& Owner, ACPPController& Controller, AActor& Host)
	{
		if (State.Step == EStep::Card)
		{
			VisualMerge(State, Controller, Host);
			return;
		}
		if (State.Step == EStep::Feeding)
		{
			if (not State.bVisualFeed && State.State.FeedingMember.IsValid() && Controller.GetPrimarySelectedUnit() == State.Pack.Get())
			{
				State.bVisualFeed = Shot(State, TEXT("selected_feed_line"));
				return;
			}
			if (State.bVisualFeed && State.State.Paid > 0 && State.State.Paid < PackSize)
			{
				Controller.SelectSingleUnitFromUI(&Host);
				Checkpoint(State, TEXT("hover_Gift_now_then_aim_and_confirm_when_trial_ready"));
				Enter(State, EStep::Growing);
			}
			return;
		}
		if (State.Step != EStep::Spent)
		{
			VisualGift(State, Controller, Host);
			return;
		}
		const UButton* const Button = CardButton(Controller, EAbilityID::IdPDGift, GiftSlot);
		const float CooldownLeft = PDMergeUI::CooldownFraction(State.Settings, State.State, State.LastTickAt);
		if ((not State.bVisualHover && CooldownLeft < 0.75f) || CooldownLeft <= 0.0f)
		{
			Finish(State, TEXT("missed the visual cooldown sweep window"));
			return;
		}
		if (not State.bVisualHover && Button && Button->IsHovered() && CooldownLeft >= 0.75f
			&& TooltipMatches(Controller, EAbilityID::IdPDGift, *PDMergeUI::Refusal(EPDMergeResult::Spent))
			&& PDMerge::CanSpend(Host) == EPDMergeResult::Spent && State.TrialReady > State.LastTickAt)
		{
			State.bVisualHover = Shot(State, TEXT("gift_spent_sweep_start"));
		}
		if (State.bVisualHover && CooldownLeft > 0.0f && CooldownLeft <= 0.5f
			&& Shot(State, TEXT("gift_spent_sweep_half")))
		{
			NextLane(State, Owner);
		}
	}

	void TickHeadless(FRun& State, UObject& Owner, ACPPController& Controller, AActor& Host, FInvoke Invoke, FShift SetShift)
	{
		switch (State.Step)
		{
		case EStep::Card: MergeCard(State, Controller, Invoke); return;
		case EStep::Aim: MergeAim(State, Controller, Host, Invoke, SetShift); return;
		case EStep::Queue: TickQueued(State, Host); return;
		case EStep::Feeding: TickFeeding(State, Controller, Host); return;
		case EStep::Stopped: AfterStop(State, Owner); return;
		case EStep::Growing: GrowingCard(State, Controller, Host); return;
		case EStep::Trial: TrialCard(State, Controller, Host); return;
		case EStep::GiftAim: GiftAim(State, Controller, Host, Invoke); return;
		case EStep::Spent: SpentCard(State, Controller, Host); return;
		case EStep::Tail: WaitTail(State, Owner, Host); return;
		case EStep::Cooldown: Cooldown(State, Owner, Controller, Host); return;
		default: Finish(State, TEXT("unexpected headless phase")); return;
		}
	}

	void TickFixture(FRun& State, UObject& Owner, ACPPController& Controller, FInvoke Invoke, FShift SetShift)
	{
		if (State.Step == EStep::Start)
		{
			if (State.LastTickAt >= StartupSeconds && IsValid(Controller.GetMainMenuUI())
				&& IsValid(Controller.GetGameUIController()) && IsValid(FRTS_Statics::GetAsyncSpawner(&Owner)))
			{
				ResetLane(State, Owner);
			}
			return;
		}
		AActor* const Host = State.Host.Get();
		if (State.InitialHealth > 0.f && (not Host || not Host->IsUnitAlive()
			|| not FMath::IsNearlyEqual(Health(*Host), State.InitialHealth) || not PDMerge::Read(*Host, State.State)))
		{
			Finish(State, TEXT("fixture host lost, damaged or missing its authoritative snapshot"));
			return;
		}
		if (State.Step == EStep::SpawnHost || State.Step == EStep::SpawnPack || State.Step == EStep::SpawnWitness)
		{
			if (State.Step == EStep::SpawnPack && State.Meal == EMeal::Prefix
				&& State.LastTickAt - State.Entered > AfterStopTimeout + 0.1)
			{
				Finish(State, TEXT("fresh pack after Stop at nine did not become ready within three seconds"));
				return;
			}
			TickSpawn(State, Owner, Controller);
			return;
		}
		if (not Host)
		{
			Finish(State, TEXT("fixture lost its host"));
			return;
		}
		if (State.Step == EStep::ManualSelection)
		{
			if (Controller.GetPrimarySelectedUnit() != State.ManualSelection.Get() || not State.ManualSelection.IsValid())
			{
				Finish(State, TEXT("deferred retirement stole manual selection"));
			}
			else if (GFrameCounter >= State.ExitFrame)
			{
				Checkpoint(State, TEXT("manual_override"));
				NextLane(State, Owner);
			}
			return;
		}
		if (Options().bVisual)
		{
			VisualTick(State, Owner, Controller, *Host);
			return;
		}
		TickHeadless(State, Owner, Controller, *Host, Invoke, SetShift);
	}
}

bool PDMergePlayerInputTest::IsRequested()
{
	static const bool bRequested = PDMergePlayerInputPrivate::Options().bRequested;
	return bRequested;
}

void PDMergePlayerInputTest::Tick(UObject& LifetimeOwner, UWorld& World, ACPPController* Controller,
	TFunctionRef<bool(const TCHAR*)> InvokeController, TFunctionRef<bool(bool)> SetShiftHeld)
{
	using namespace PDMergePlayerInputPrivate;
	if (not IsRequested())
	{
		return;
	}
	if (not Run)
	{
		static const FDelegateHandle Cleanup = FWorldDelegates::OnWorldCleanup.AddStatic(&WorldCleanup);
		(void)Cleanup;
		Run = MakeUnique<FRun>();
		Run->World = &World;
		Run->WorldClockChangedAt = FPlatformTime::Seconds();
		Run->LastTickAt = World.GetTimeSeconds();
		Enter(*Run, EStep::Start);
	}
	FRun& State = *Run;
	if (State.World.Get() != &World)
	{
		return;
	}
	if (State.Step == EStep::Done)
	{
		if (not Options().bVisual && GFrameCounter >= State.ExitFrame)
		{
			FPlatformMisc::RequestExit(false, TEXT("PDMergePlayerInputValidate"));
		}
		return;
	}
	if (Options().bConflictingCase || World.GetNetMode() != NM_Standalone || FRTSPlayers::HasMatchRoles()
		|| not World.GetMapName().EndsWith(TEXT("RTS_ToCopySmall")))
	{
		Finish(State, TEXT("fixture requires standalone RTS_ToCopySmall without scenario, selection smoke or match roles"));
		return;
	}
	const double Now = World.GetTimeSeconds();
	const double RealNow = FPlatformTime::Seconds();
	if (Now > State.LastTickAt)
	{
		State.LastTickAt = Now;
		State.WorldClockChangedAt = RealNow;
	}
	if (Now - State.Entered > PhaseTimeout || RealNow - State.WorldClockChangedAt > PhaseTimeout)
	{
		Finish(State, TEXT("phase timed out before all required evidence was observed"));
		return;
	}
	if (IsValid(Controller) && Controller->IsLocalController() && Controller->HasAuthority() && Controller->GetWorld() == &World)
	{
		if (State.Controller.IsStale() || (State.Controller.IsValid() && State.Controller.Get() != Controller))
		{
			Finish(State, TEXT("fixture controller changed during the proof"));
			return;
		}
		State.Controller = Controller;
		if (Now >= StartupSeconds)
		{
			SweepEnemyFixture(State, World);
		}
		TickFixture(State, LifetimeOwner, *Controller, InvokeController, SetShiftHeld);
	}
}

bool PDMergePlayerInputTest::TryReadWorldCursor(const ACPPController& Controller, FHitResult& OutHit)
{
	using namespace PDMergePlayerInputPrivate;
	const FRun* const State = FindRun(Controller);
	AActor* const Actor = State && not Options().bVisual ? State->AimActor.Get() : nullptr;
	if (not IsValid(Actor) || Actor->GetWorld() != Controller.GetWorld())
	{
		return false;
	}
	UPrimitiveComponent* const Primitive = Actor->FindComponentByClass<UPrimitiveComponent>();
	if (not IsValid(Primitive))
	{
		return false;
	}
	const FVector Point = Actor->GetActorLocation();
	OutHit = FHitResult(Actor, Primitive, Point, FVector::UpVector);
	OutHit.bBlockingHit = true;
	return true;
}

bool PDMergePlayerInputTest::TryReadGiftGround(const ACPPController& Controller, FVector& OutPoint)
{
	using namespace PDMergePlayerInputPrivate;
	const FRun* const State = FindRun(Controller);
	if (not State || Options().bVisual || State->Step != EStep::GiftAim || not State->AimGround.IsSet()
		|| not State->Host.IsValid() || Controller.GetPrimarySelectedUnit() != State->Host.Get())
	{
		return false;
	}
	OutPoint = State->AimGround.GetValue();
	return true;
}

void PDMergePlayerInputTest::ObserveSubmit(const ACPPController& Controller, const FRTSPlayerCommand& Command,
	const FRTSPlayerCommandResult& Result)
{
	using namespace PDMergePlayerInputPrivate;
	FRun* const State = FindRun(Controller);
	if (not State)
	{
		return;
	}
	FSubmitSample& Sample = State->Submit;
	Sample.Type = Command.Type;
	Sample.Kind = Command.UnitOrderKind;
	Sample.Ability = Command.AbilityId;
	Sample.Units = Command.Units.Num();
	Sample.Unit = Sample.Units == 1 ? Command.Units[0].Unit.Actor.Get() : nullptr;
	Sample.Target = Command.Target.Actor;
	Sample.Location = Command.Location;
	Sample.CustomType = Command.CustomType;
	Sample.bReset = Command.HasFlag(RTSPlayerCommandFlags::ResetQueue);
	Sample.bOffer = Command.MergeOffer.IsValid();
	Sample.Offer = Sample.bOffer ? *Command.MergeOffer : FPDMergeOffer();
	Sample.GiftPreviewPoint = State->GiftVerdict == EPDMergeResult::Allowed ? State->GiftSample : TOptional<FVector>();
	Sample.Accepted = Result.NumAccepted;
	Sample.Pending = Result.PendingId;
	++State->SubmitCount;
	++State->Sequence;
}

void PDMergePlayerInputTest::ObserveMergePreview(const ACPPController& Controller, const PDMergeUI::FMergePreview& Preview)
{
	using namespace PDMergePlayerInputPrivate;
	if (FRun* const State = FindRun(Controller))
	{
		State->Preview = Preview;
		State->PreviewSequence = ++State->Sequence;
	}
}

void PDMergePlayerInputTest::ObserveGiftPreview(const ACPPController& Controller, const FVector* GroundPoint, const EPDMergeResult Verdict)
{
	using namespace PDMergePlayerInputPrivate;
	if (FRun* const State = FindRun(Controller))
	{
		State->GiftSample = GroundPoint ? TOptional<FVector>(*GroundPoint) : TOptional<FVector>();
		State->GiftVerdict = Verdict;
		State->GiftSequence = ++State->Sequence;
	}
}
#endif
