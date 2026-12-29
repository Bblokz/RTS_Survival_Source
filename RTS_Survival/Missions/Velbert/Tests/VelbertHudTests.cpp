// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudModel.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertCheckpointRules.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertCueQueue.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertRepairLamps.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertTalk.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VelbertHudTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 WorkshopLine = 0;
	constexpr int32 LieLine = 1;
	constexpr int32 RowLine = 2;

	/** Places of layout C, and the lines over the workshop, over lie 1 and along the whole row. */
	FVelbertNumbers MakeHudNumbers()
	{
		FVelbertNumbers Numbers;
		Numbers.Places = {FVector2D(-4400.0, -30000.0), FVector2D(-400.0, -10800.0), FVector2D(4200.0, 11200.0), FVector2D(11000.0, 32000.0),
		                  FVector2D(22400.0, -12400.0), FVector2D(22400.0, 8200.0), FVector2D(24600.0, 30800.0)};
		Numbers.Guns.Places = {FVector2D(24500.0, -21000.0), FVector2D(26400.0, 1000.0), FVector2D(28600.0, 26200.0)};
		const auto AddLine = [&Numbers](const TArray<FVector2D>& Points) { Numbers.Flights.Lines.AddDefaulted_GetRef().Points = Points; };
		AddLine({FVector2D(6000.0, -37400.0), FVector2D(-4400.0, -30000.0), FVector2D(-29000.0, -20000.0)});
		AddLine({FVector2D(29600.0, -25000.0), FVector2D(-400.0, -10800.0), FVector2D(-29000.0, -6000.0)});
		AddLine({FVector2D(-6000.0, -37400.0), FVector2D(9800.0, 37400.0)});
		const auto AddStage = [&Numbers](const EVelbertStageId Stage, const int32 Line)
		{
			FVelbertStageFlights& Row = Numbers.Flights.Stages.AddDefaulted_GetRef();
			Row.Stage = Stage;
			Row.Lines = {Line};
		};
		AddStage(EVelbertStageId::DarkStart, WorkshopLine);
		AddStage(EVelbertStageId::Lie1, LieLine);
		AddStage(EVelbertStageId::GoHome, WorkshopLine);
		return Numbers;
	}

	FVelbertRules MakeFreshRules()
	{
		FVelbertRules Rules;
		const FVelbertNumbers Numbers = MakeHudNumbers();
		Rules.Start(Numbers, VelbertCheckpointRules::MakeFreshState(Numbers));
		return Rules;
	}

	/** The plane is 20 s away, the control bunker is ours. */
	FVelbertRules MakeHudRulesAt(const EVelbertStageId Stage)
	{
		FVelbertRules Rules;
		const FVelbertNumbers Numbers = MakeHudNumbers();
		FVelbertCheckpoint Checkpoint;
		Checkpoint.Stage = Stage;
		Checkpoint.Clock = 600.f;
		Checkpoint.FlightIn = 20.f;
		Checkpoint.ColumnIn = 40.f;
		Checkpoint.Sites = {EVelbertSite::ControlBunker};
		Rules.Start(Numbers, VelbertCheckpointRules::MakeState(Numbers, Checkpoint));
		return Rules;
	}

	/** The first lie, with three lit mills unless Change says something else. */
	FVelbertRules MakeRepairRules(const float Points, TFunctionRef<void(FVelbertState&)> Change = [](FVelbertState&) {})
	{
		FVelbertState State = MakeHudRulesAt(EVelbertStageId::Lie1).GetState();
		State.Repair.Points = Points;
		Change(State);
		FVelbertRules Rules;
		Rules.Start(MakeHudNumbers(), State);
		return Rules;
	}

	/** What the control panel says about the next tank, or nothing. */
	FString ReadRepair(const FVelbertRules& Rules)
	{
		const FVelbertRepairRow Row = VelbertHudModel::Make(Rules, FVelbertHudFacts()).Repair;
		if (not Row.bIsShown)
		{
			return FString();
		}
		return VelbertHudModel::GetRepairTitle(Row).ToString() + TEXT("; ") + VelbertHudModel::GetRepairCount(Row).ToString() + TEXT("; ")
			+ VelbertHudModel::GetRepairNote(Row).ToString();
	}

	/** Volume times six; negative when the engine draws the outsides. */
	double GetSignedVolume(const FVelbertLampMesh& Mesh)
	{
		double Volume = 0.0;
		for (int32 Index = 0; Index + 2 < Mesh.Triangles.Num(); Index += 3)
		{
			const FVector& A = Mesh.Vertices[Mesh.Triangles[Index]];
			const FVector& B = Mesh.Vertices[Mesh.Triangles[Index + 1]];
			const FVector& C = Mesh.Vertices[Mesh.Triangles[Index + 2]];
			Volume += FVector::DotProduct(A, FVector::CrossProduct(B, C));
		}
		return Volume;
	}

	const FVelbertMark* FindMark(const TArray<FVelbertMark>& Marks, const TCHAR* const Id)
	{
		return Marks.FindByPredicate([Id](const FVelbertMark& Row) { return Row.Id == Id; });
	}

	EMinimapIconType GetIcon(const TArray<FVelbertMark>& Marks, const TCHAR* const Id)
	{
		const FVelbertMark* const Mark = FindMark(Marks, Id);
		return Mark ? Mark->Icon : EMinimapIconType::None;
	}

	void AddCue(TMap<FName, FVelbertCue>& Cues, const FName Group, const int32 Priority, const int32 Variants = 1,
	            const float RepeatSeconds = 0.f)
	{
		FVelbertCue& Cue = Cues.Add(Group);
		Cue.Priority = Priority;
		Cue.RepeatSeconds = RepeatSeconds;
		Cue.Variants.SetNum(Variants);
	}

	FName TakeName(FVelbertCueQueue& Queue, const double Now, const EVelbertSpeaker Speaker = EVelbertSpeaker::Nobody)
	{
		constexpr bool bIsHeld = false;
		const TOptional<FVelbertCuePick> Pick = Queue.Take(Now, Speaker, bIsHeld);
		return Pick.IsSet() ? Pick->Group : FName();
	}

	/** The groups that are due, as one text in order, without their first word. */
	FString Listen(FVelbertTalk& Talk, const float Clock)
	{
		FString Text;
		for (const FName Group : Talk.TakeDue(Clock))
		{
			Text += Group.ToString().Replace(TEXT("Velbert_"), TEXT("")) + TEXT(";");
		}
		return Text;
	}

	FVelbertEvent MakeEvent(const EVelbertEventType Type, const EVelbertPlace Place = EVelbertPlace::None, const int32 Number = 0,
	                        const float Value = 0.f)
	{
		FVelbertEvent Event;
		Event.Type = Type;
		Event.Place = Place;
		Event.Number = Number;
		Event.Value = Value;
		return Event;
	}

	/** What is said when only this event happens now. */
	FString Tell(const FVelbertState& State, const FVelbertEvent& Event, const FVelbertTalkFacts& Facts = FVelbertTalkFacts())
	{
		FVelbertTalk Talk;
		Talk.Begin(MakeHudNumbers(), State, Facts);
		Talk.Hear(Event, State);
		return Listen(Talk, State.Clock);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudWorkshopTest, "RTS.Velbert.Hud.Workshop", VelbertHudTestsPrivate::Flags)

bool FVelbertHudWorkshopTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	FVelbertRules Rules = MakeFreshRules();
	FVelbertHudModel Model = VelbertHudModel::Make(Rules, FVelbertHudFacts());
	TestTrue(TEXT("Shown"), Model.bIsShown);
	TestFalse(TEXT("No panel before the bunker"), Model.bHasPanel);
	TestFalse(TEXT("No lie before the bunker"), Model.Lie.GetIsShown());
	TestFalse(TEXT("No bridge before the bunker"), Model.Bridge.bIsShown);
	TestEqual(TEXT("Lit"), VelbertHudModel::GetGlowText(not Model.Workshop.bIsDark, Model.Workshop.Glow).ToString(), TEXT("Lit, glow 60"));
	TestEqual(TEXT("Mills"), Model.Workshop.MillsStanding, 3);
	TestEqual(TEXT("Nobody knows the line yet"), VelbertHudModel::GetCourseText(Model.Flight).ToString(), TEXT("Course not known yet"));
	TestTrue(TEXT("The same state looks the same"), Model == VelbertHudModel::Make(Rules, FVelbertHudFacts()));
	Rules.OrderBlackout(true);
	Model = VelbertHudModel::Make(Rules, FVelbertHudFacts());
	TestEqual(TEXT("Waits for the lamps"), VelbertHudModel::GetBlackoutNote(Model.Workshop).ToString(), TEXT("Lamps go out"));
	Rules.Advance(5.f);
	Model = VelbertHudModel::Make(Rules, FVelbertHudFacts());
	TestEqual(TEXT("The price"), VelbertHudModel::GetBlackoutNote(Model.Workshop).ToString(), TEXT("Production stands still"));
	Rules.NoteHqLost();
	TestFalse(TEXT("Nothing after the end"), VelbertHudModel::Make(Rules, FVelbertHudFacts()).bIsShown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudRepairTest, "RTS.Velbert.Hud.Repair", VelbertHudTestsPrivate::Flags)

bool FVelbertHudRepairTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	TestEqual(TEXT("At the start"), ReadRepair(MakeRepairRules(0.f)), TEXT("Next tank 0 %; 0 of 6 done; "));
	TestEqual(TEXT("On the way"), ReadRepair(MakeRepairRules(558.f, [](FVelbertState& State) { State.Repair.TanksDone = 2; })),
	          TEXT("Next tank 62 %; 2 of 6 done; "));
	TestEqual(TEXT("Rounded down"), ReadRepair(MakeRepairRules(899.f)), TEXT("Next tank 99 %; 0 of 6 done; "));
	const FVelbertRules Dark = MakeRepairRules(450.f, [](FVelbertState& State) { State.bIsDark = true; });
	TestEqual(TEXT("Dark"), ReadRepair(Dark), TEXT("Next tank 50 %; 0 of 6 done; Paused: blackout"));
	const auto LoseMills = [](FVelbertState& State)
	{
		State.LostMills.Init(true, FVelbertState::MillCount);
		State.bIsDark = true;
	};
	TestEqual(TEXT("The light would not help"), ReadRepair(MakeRepairRules(450.f, LoseMills)),
	          TEXT("Next tank 50 %; 0 of 6 done; Paused: no mill stands"));
	const FVelbertRules AllOut = MakeRepairRules(0.f, [](FVelbertState& State) { State.Repair.TanksDone = 6; });
	TestEqual(TEXT("All six are out"), ReadRepair(AllOut), FString());
	const FVelbertRules Broken = MakeRepairRules(450.f, [](FVelbertState& State) { State.bIsLieBroken = true; });
	TestEqual(TEXT("The lie is broken"), ReadRepair(Broken), FString());

	const auto ReadMark = [](const FVelbertRules& Rules)
	{
		const TArray<FVelbertMark> Marks = VelbertHudModel::MakeMarks(Rules, FVelbertMapFacts());
		const FVelbertMark* const Mark = FindMark(Marks, TEXT("Velbert_workshop"));
		return Mark ? Mark->Name.ToString() : FString();
	};
	TestEqual(TEXT("On the map"), ReadMark(MakeRepairRules(450.f)), TEXT("Workshop, tank 50 %"));
	TestEqual(TEXT("On the map in the dark"), ReadMark(Dark), TEXT("Workshop"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairLampsTest, "RTS.Velbert.Hud.RepairLamps", VelbertHudTestsPrivate::Flags)

bool FVelbertRepairLampsTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	constexpr int32 Mill = 1;
	struct FRow
	{
		float Points;
		int32 Lamps;
	};
	const FRow Rows[] = {{0.f, 0}, {99.f, 0}, {100.f, 1}, {199.f, 1}, {200.f, 2}, {700.f, 7}, {800.f, 8}, {899.f, 8}};
	for (const FRow& Row : Rows)
	{
		const int32 Lit = VelbertRepairLamps::CountLit(MakeRepairRules(Row.Points), Mill);
		TestEqual(FString::Printf(TEXT("Lamps at %.0f points"), Row.Points), Lit, Row.Lamps);
	}
	const FVelbertRules Dark = MakeRepairRules(500.f, [](FVelbertState& State) { State.bIsDark = true; });
	TestEqual(TEXT("Paused"), VelbertRepairLamps::CountLit(Dark, Mill), 0);
	const FVelbertRules Over = MakeRepairRules(500.f, [](FVelbertState& State) { State.Repair.TanksDone = 6; });
	TestEqual(TEXT("Over"), VelbertRepairLamps::CountLit(Over, Mill), 0);
	const FVelbertRules Hit = MakeRepairRules(500.f, [](FVelbertState& State) { State.LostMills[1] = true; });
	TestEqual(TEXT("Destroyed"), VelbertRepairLamps::CountLit(Hit, Mill), 0);
	TestEqual(TEXT("The others work on"), VelbertRepairLamps::CountLit(Hit, 0), 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertRepairLampRowTest, "RTS.Velbert.Hud.RepairLampRow", VelbertHudTestsPrivate::Flags)

bool FVelbertRepairLampRowTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	constexpr double Near = 0.01;
	// Mill 1 as it is built; the yard lies south of the row of mills and far to the east.
	const FBox House(FVector(-1040.0, -1800.0, -40.0), FVector(950.0, 1800.0, 1556.0));
	const FTransform South = VelbertRepairLamps::MakePlace(House, FVector(-2000.0, 3400.0, 0.0), 650.0);
	TestTrue(TEXT("Before the long wall, to the right"), South.GetLocation().Equals(FVector(-1100.0, 650.0, -40.0), Near));
	const FVelbertLampMesh First = VelbertRepairLamps::BuildLamps(0, 1);
	const FVector Left = South.TransformPosition(FBox(First.Vertices).GetCenter());
	TestTrue(TEXT("The first lamp is the left one"), Left.Y < 650.0);
	const FTransform North = VelbertRepairLamps::MakePlace(House, FVector(2000.0, 0.0, 0.0), 650.0);
	TestTrue(TEXT("A yard on the other side"), North.GetLocation().Equals(FVector(1010.0, -650.0, -40.0), Near));

	const int32 PerLamp = First.Triangles.Num();
	TestTrue(TEXT("A lamp has a body"), PerLamp > 0);
	TestEqual(TEXT("None"), VelbertRepairLamps::BuildLamps(0, 0).Triangles.Num(), 0);
	TestEqual(TEXT("The dark rest"), VelbertRepairLamps::BuildLamps(4, VelbertRepairLamps::LampCount).Triangles.Num(), 5 * PerLamp);
	TestEqual(TEXT("Never more than nine"), VelbertRepairLamps::BuildLamps(0, 20).Triangles.Num(), 9 * PerLamp);
	TestTrue(TEXT("The lamps are seen from outside"), GetSignedVolume(First) < 0.0);
	TestTrue(TEXT("The stand is seen from outside"), GetSignedVolume(VelbertRepairLamps::BuildStand()) < 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudFlightTest, "RTS.Velbert.Hud.Flight", VelbertHudTestsPrivate::Flags)

bool FVelbertHudFlightTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	const auto Read = [](const FVelbertRules& Rules)
	{
		const FVelbertFlightRow Row = VelbertHudModel::Make(Rules, FVelbertHudFacts()).Flight;
		return VelbertHudModel::GetCourseText(Row).ToString() + TEXT("; ") + VelbertHudModel::GetForecastText(Row).ToString();
	};
	FVelbertRules Rules = MakeFreshRules();
	Rules.Advance(160.f);
	TestEqual(TEXT("Lit workshop"), Read(Rules), TEXT("Over the workshop; Would shell: Workshop"));
	Rules.OrderBlackout(true);
	Rules.Advance(5.f);
	TestEqual(TEXT("Dark workshop"), Read(Rules), TEXT("Over the workshop; Would see nothing"));
	Rules = MakeHudRulesAt(EVelbertStageId::Lie1);
	Rules.Advance(1.f);
	TestEqual(TEXT("Dark lie"), Read(Rules), TEXT("Over lie 1; Would see nothing"));
	(void)Rules.SwitchLie(0, true);
	TestEqual(TEXT("Lit lie"), Read(Rules), TEXT("Over lie 1; Would shell: Lie 1"));
	Rules = MakeHudRulesAt(EVelbertStageId::GoHome);
	Rules.Advance(1.f);
	TestEqual(TEXT("The column would hear of it"), Read(Rules), TEXT("Over the workshop; Would report the workshop"));
	TestEqual(TEXT("The row crosses all"), VelbertHudModel::FindPlacesUnder(MakeHudNumbers(), RowLine).Num(), 4);
	TestTrue(TEXT("No such line"), VelbertHudModel::FindPlacesUnder(MakeHudNumbers(), 9).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudPassedTest, "RTS.Velbert.Hud.PlaneRemembers", VelbertHudTestsPrivate::Flags)

bool FVelbertHudPassedTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	FVelbertRules Rules = MakeFreshRules();
	Rules.FlyNow(WorkshopLine);
	for (int32 Step = 0; Step < 40 && Rules.GetState().Flight.Reports.IsEmpty(); ++Step)
	{
		Rules.Advance(0.25f);
	}
	TestTrue(TEXT("It has seen the workshop"), Rules.GetState().Flight.Reports.Contains(EVelbertPlace::Workshop));
	Rules.OrderBlackout(true);
	TestTrue(TEXT("Still in the air"), Rules.GetState().Flight.bIsFlying);
	TestTrue(TEXT("Too late for the lamps"), VelbertHudModel::PredictFlight(Rules).Contains(EVelbertPlace::Workshop));
	const FVelbertFlightRow Row = VelbertHudModel::Make(Rules, FVelbertHudFacts()).Flight;
	TestTrue(TEXT("The workshop is the target"), Row.Forecast == EVelbertForecast::Target && Row.Target == EVelbertPlace::Workshop);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudLieTest, "RTS.Velbert.Hud.Lie", VelbertHudTestsPrivate::Flags)

bool FVelbertHudLieTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	FVelbertRules Rules = MakeHudRulesAt(EVelbertStageId::Lie1);
	(void)Rules.SwitchLie(0, true);
	Rules.SetConviction(0, 45.9f);
	FVelbertHudFacts Facts;
	Facts.Ring.bHasShield = true;
	TMap<ERTSResourceType, int32> Cost;
	Cost.Add(ERTSResourceType::Resource_VehicleParts, 100);
	Cost.Add(ERTSResourceType::Resource_Metal, 300);
	Cost.Add(ERTSResourceType::Resource_Fuel, 0);
	Facts.DummyPrice = VelbertHudModel::MakePrice(Cost);
	Facts.RaiseRefusal = EVelbertRefusal::TooExpensive;
	Facts.BridgeRefusal = EVelbertRefusal::NobodyThere;
	const FVelbertHudModel Model = VelbertHudModel::Make(Rules, Facts);
	const FVelbertLieRow& Row = Model.Lie;
	TestTrue(TEXT("Shown, lit and free to switch"), Row.Lie == 0 && Row.bIsLit && Row.bCanSwitch);
	TestEqual(TEXT("Ring lights and two dummies"), Row.Glow, 60);
	TestEqual(TEXT("Rounded down"), Row.ConvictionPercent, 45);
	TestEqual(TEXT("Ring"), VelbertHudModel::GetRingText(Row.Ring).ToString(), TEXT("Shield"));
	const TArray<EVelbertDummy> Expected = {EVelbertDummy::StandingAndLit, EVelbertDummy::EmptyPlot, EVelbertDummy::EmptyPlot,
	                                        EVelbertDummy::StandingAndLit};
	TestTrue(TEXT("Four dummies"), Row.Dummies == Expected);
	TestEqual(TEXT("Price"), VelbertHudModel::GetPriceText(Row.DummyPrice).ToString(), TEXT("300 Metal, 100 Vehicle Parts"));
	TestEqual(TEXT("Refusal"), VelbertHudModel::GetRaiseNote(Row).ToString(), TEXT("Not enough resources"));
	TestFalse(TEXT("No basket on this map"), Row.bHasBasket || Row.bIsBasketLit);
	TestTrue(TEXT("The bridge is broken"), Model.Bridge.bIsShown);
	TestEqual(TEXT("Somebody must be there"), VelbertHudModel::GetRefusalText(Model.Bridge.Refusal).ToString(), TEXT("Move a unit to the bridge"));
	TestEqual(TEXT("First empty plot"), VelbertHudModel::FindEmptyPlot(Rules.GetState().Lies[0]), 1);
	(void)Rules.RaiseDummy(0, 1);
	(void)Rules.RaiseDummy(0, 2);
	const FVelbertLieRow Full = VelbertHudModel::Make(Rules, Facts).Lie;
	TestEqual(TEXT("All plots used"), VelbertHudModel::GetRaiseNote(Full).ToString(), TEXT("No empty plot left"));
	Rules.NoteBridgeMended();
	TestFalse(TEXT("The bridge is mended"), VelbertHudModel::Make(Rules, Facts).Bridge.bIsShown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudSalvoTest, "RTS.Velbert.Hud.Salvo", VelbertHudTestsPrivate::Flags)

bool FVelbertHudSalvoTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	const auto Read = [](const FVelbertRules& Rules, const FVelbertHudFacts& Facts)
	{
		const FVelbertSalvoRow Row = VelbertHudModel::Make(Rules, Facts).Salvo;
		return VelbertHudModel::GetSalvoTitle(Row).ToString() + TEXT(" ") + VelbertHudModel::GetSalvoValue(Row).ToString();
	};
	FVelbertRules Rules = MakeHudRulesAt(EVelbertStageId::Lie1);
	FVelbertHudFacts Facts;
	TestEqual(TEXT("Waiting"), Read(Rules, Facts), TEXT("Next salvo 6 shells"));
	Rules.NoteTruckLost();
	TestEqual(TEXT("A lost truck"), Read(Rules, Facts), TEXT("Next salvo 4 shells"));
	Rules.AimNow(EVelbertPlace::Lie1);
	TestEqual(TEXT("Without a guns part"), Read(Rules, Facts), TEXT("4 shells: Lie 1 0:20"));
	Facts.Salvo.SecondsToImpact = 24.3f;
	TestEqual(TEXT("With the flight of the shells"), Read(Rules, Facts), TEXT("4 shells: Lie 1 0:25"));

	FVelbertSalvoWatch Watch;
	Watch.NoteFired(EVelbertPlace::Workshop, 4);
	Watch.Look(false, 3.f, 0.25f);
	TestTrue(TEXT("The guns may start late"), Watch.GetFacts().InAirOn == EVelbertPlace::Workshop);
	Watch.Look(true, 1.f, 0.25f);
	Watch.Look(false, FVelbertState::NotYet, 0.25f);
	TestTrue(TEXT("All shells are down"), Watch.GetFacts().InAirOn == EVelbertPlace::None);
	Watch.NoteFired(EVelbertPlace::Workshop, 4);
	Watch.Look(false, FVelbertState::NotYet, 10.f);
	TestTrue(TEXT("Guns that never fired"), Watch.GetFacts().InAirOn == EVelbertPlace::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudEndTest, "RTS.Velbert.Hud.ColumnAndHold", VelbertHudTestsPrivate::Flags)

bool FVelbertHudEndTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	const auto Read = [](const FVelbertRules& Rules)
	{
		const FVelbertHudModel Model = VelbertHudModel::Make(Rules, FVelbertHudFacts());
		return VelbertHudModel::GetEndTitle(Model.End).ToString() + TEXT(" ") + VelbertHudModel::GetEndValue(Model.End).ToString()
			+ TEXT("; ") + VelbertHudModel::GetEndNote(Model.End, Model.Workshop.bIsDark).ToString();
	};
	FVelbertRules Rules = MakeHudRulesAt(EVelbertStageId::GoHome);
	TestEqual(TEXT("Warning"), Read(Rules), TEXT("Column arrives in 0:40; The workshop is still lit"));
	TestFalse(TEXT("No salvo in the last stage"), VelbertHudModel::Make(Rules, FVelbertHudFacts()).Salvo.bIsShown);
	Rules.OrderBlackout(true);
	Rules.Advance(41.f);
	TestEqual(TEXT("On the map"), Read(Rules), TEXT("Inspection column Clues 0/3; Do not shoot, clear the road"));
	Rules.AddClueNow();
	TestEqual(TEXT("One clue"), VelbertHudModel::Make(Rules, FVelbertHudFacts()).End.Clues, 1);
	Rules.NoteColumnAttacked();
	TestEqual(TEXT("Broken"), Read(Rules), TEXT("Hold the workshop 6:00; Then its tanks drive out"));
	TestFalse(TEXT("No more flights"), VelbertHudModel::Make(Rules, FVelbertHudFacts()).Flight.bIsShown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHudMarksTest, "RTS.Velbert.Hud.Marks", VelbertHudTestsPrivate::Flags)

bool FVelbertHudMarksTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	FVelbertRules Rules = MakeFreshRules();
	TArray<FVelbertMark> Marks = VelbertHudModel::MakeMarks(Rules, FVelbertMapFacts());
	TestTrue(TEXT("The bunker is the goal"), GetIcon(Marks, TEXT("Velbert_control")) == EMinimapIconType::Objective);
	TestTrue(TEXT("One goal at a time"), GetIcon(Marks, TEXT("Velbert_post")) == EMinimapIconType::None);
	TestTrue(TEXT("No plane yet"), GetIcon(Marks, TEXT("Velbert_plane")) == EMinimapIconType::None);
	Rules = MakeHudRulesAt(EVelbertStageId::Lie1);
	Rules.Advance(1.f);
	Rules.AimNow(EVelbertPlace::Lie1);
	FVelbertMapFacts Facts;
	Facts.Trucks = {FVector2D(1.0, 2.0)};
	Marks = VelbertHudModel::MakeMarks(Rules, Facts);
	TestTrue(TEXT("The lie is warned"), GetIcon(Marks, TEXT("Velbert_lie_1")) == EMinimapIconType::IncomingWaveBadge);
	TestTrue(TEXT("Side target"), GetIcon(Marks, TEXT("Velbert_post")) != EMinimapIconType::None);
	TestTrue(TEXT("The plane is announced"), GetIcon(Marks, TEXT("Velbert_plane")) == EMinimapIconType::IncomingWave);
	TestTrue(TEXT("A truck in sight"), GetIcon(Marks, TEXT("Velbert_truck_1")) == EMinimapIconType::SupplyTruck);
	TestTrue(TEXT("Guns out of sight"), GetIcon(Marks, TEXT("Velbert_howitzers")) == EMinimapIconType::None);
	Rules.AimNow(EVelbertPlace::Basket1);
	TestTrue(TEXT("Nobody is seen"), GetIcon(Marks, TEXT("Velbert_seen_unit")) == EMinimapIconType::None);
	Facts.Guns = FVector2D(5.0, 6.0);
	Facts.SeenUnit = FVector2D(7.0, 8.0);
	Marks = VelbertHudModel::MakeMarks(Rules, Facts);
	TestTrue(TEXT("The unit that the column sees"), GetIcon(Marks, TEXT("Velbert_seen_unit")) == EMinimapIconType::IncomingWaveBadge);
	TestTrue(TEXT("A basket gets its own sign"), GetIcon(Marks, TEXT("Velbert_salvo")) == EMinimapIconType::IncomingWaveBadge);
	TestTrue(TEXT("The lie is safe again"), GetIcon(Marks, TEXT("Velbert_lie_1")) == EMinimapIconType::Objective);
	TestTrue(TEXT("Guns in sight"), GetIcon(Marks, TEXT("Velbert_howitzers")) != EMinimapIconType::None);
	TSet<FName> Ids;
	for (const FVelbertMark& Mark : Marks)
	{
		Ids.Add(Mark.Id);
		TestTrue(TEXT("This icon has no size"), Mark.Icon != EMinimapIconType::Warning);
	}
	TestEqual(TEXT("Every id once"), Ids.Num(), Marks.Num());
	TestTrue(TEXT("Seen"), VelbertHudModel::GetIsSeen(FVector::ZeroVector, {FVector(300.0, 400.0, 9000.0)}, 500.f));
	TestFalse(TEXT("Too far"), VelbertHudModel::GetIsSeen(FVector::ZeroVector, {FVector(300.0, 401.0, 0.0)}, 500.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertCueOrderTest, "RTS.Velbert.Cues.Order", VelbertHudTestsPrivate::Flags)

bool FVelbertCueOrderTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	constexpr EVelbertSpeaker Nobody = EVelbertSpeaker::Nobody;
	TMap<FName, FVelbertCue> Cues;
	AddCue(Cues, TEXT("Urgent"), 1);
	AddCue(Cues, TEXT("Front"), 2);
	AddCue(Cues, TEXT("Back"), 3);
	AddCue(Cues, TEXT("Small"), 4);
	AddCue(Cues, TEXT("Answer"), 2);
	FVelbertCueQueue Queue;
	TestTrue(TEXT("Queued"), Queue.Add(Cues, TEXT("Back"), 0.0, Nobody) == EVelbertCueAnswer::Queued);
	TestTrue(TEXT("Small talk needs silence"), Queue.Add(Cues, TEXT("Small"), 0.0, Nobody) == EVelbertCueAnswer::LeftOut);
	TestTrue(TEXT("Unknown"), Queue.Add(Cues, TEXT("Nothing"), 0.0, Nobody) == EVelbertCueAnswer::NoRow);
	Queue.Add(Cues, TEXT("Front"), 0.0, Nobody);
	TestEqual(TEXT("Not into another voice"), TakeName(Queue, 1.0, EVelbertSpeaker::Other), FName());
	TestFalse(TEXT("Not into a film"), Queue.Take(1.0, Nobody, true).IsSet());
	TestEqual(TEXT("Two before three"), TakeName(Queue, 1.0), FName(TEXT("Front")));
	Queue.AddFollowUp(Cues, TEXT("Answer"), 1.0);
	Queue.Add(Cues, TEXT("Urgent"), 2.0, EVelbertSpeaker::Mission);
	TestEqual(TEXT("One cuts in"), TakeName(Queue, 2.0, EVelbertSpeaker::Mission), FName(TEXT("Urgent")));
	TestEqual(TEXT("Nothing cuts one off"), TakeName(Queue, 3.0, EVelbertSpeaker::Mission), FName());
	TestEqual(TEXT("An answer may wait longer"), TakeName(Queue, 25.0), FName(TEXT("Answer")));
	TestEqual(TEXT("Three came too late"), TakeName(Queue, 25.0), FName());
	Queue.Add(Cues, TEXT("Urgent"), 40.0, Nobody);
	TestEqual(TEXT("One may wait longer as well"), TakeName(Queue, 64.0), FName(TEXT("Urgent")));
	Queue.Add(Cues, TEXT("Urgent"), 100.0, Nobody);
	TestEqual(TEXT("But not for ever"), TakeName(Queue, 126.0), FName());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertCueDropTest, "RTS.Velbert.Cues.HeldAndDropped", VelbertHudTestsPrivate::Flags)

bool FVelbertCueDropTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	constexpr EVelbertSpeaker Nobody = EVelbertSpeaker::Nobody;
	constexpr bool bIsHeld = true;
	TMap<FName, FVelbertCue> Cues;
	AddCue(Cues, TEXT("Urgent"), 1);
	AddCue(Cues, TEXT("Back"), 3);
	AddCue(Cues, TEXT("Once"), 1);
	Cues[TEXT("Once")].bOncePerMatch = true;
	FVelbertCueQueue Queue;
	Queue.Add(Cues, TEXT("Urgent"), 0.0, Nobody);
	Queue.Add(Cues, TEXT("Back"), 0.0, Nobody);
	for (double Now = 0.25; Now <= 60.0; Now += 0.25)
	{
		TestFalse(TEXT("Nothing in a film"), Queue.Take(Now, Nobody, bIsHeld).IsSet());
	}
	TestEqual(TEXT("A long film does not make an urgent line old"), TakeName(Queue, 60.25), FName(TEXT("Urgent")));
	TestEqual(TEXT("Small news is old by then"), TakeName(Queue, 60.25), FName());

	Queue.Add(Cues, TEXT("Once"), 70.0, Nobody);
	Queue.Add(Cues, TEXT("Urgent"), 70.0, Nobody);
	Queue.DropUnless([](const FName Group) { return Group == TEXT("Urgent"); });
	TestEqual(TEXT("What is no longer true is left out"), TakeName(Queue, 70.0), FName(TEXT("Urgent")));
	TestTrue(TEXT("It was never said"), Queue.Add(Cues, TEXT("Once"), 71.0, Nobody) == EVelbertCueAnswer::Queued);
	Queue.Clear();
	TestEqual(TEXT("Empty"), TakeName(Queue, 71.0), FName());
	TestTrue(TEXT("Nor was what is cleared"), Queue.Add(Cues, TEXT("Once"), 72.0, Nobody) == EVelbertCueAnswer::Queued);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertCueRepeatTest, "RTS.Velbert.Cues.RepeatsAndVariants", VelbertHudTestsPrivate::Flags)

bool FVelbertCueRepeatTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	constexpr EVelbertSpeaker Nobody = EVelbertSpeaker::Nobody;
	constexpr bool bIsHeld = false;
	TMap<FName, FVelbertCue> Cues;
	AddCue(Cues, TEXT("Turn"), 2, 2, 60.f);
	AddCue(Cues, TEXT("Once"), 2);
	Cues[TEXT("Once")].bOncePerMatch = true;
	FVelbertCueQueue Queue;
	for (int32 Round = 0; Round < 3; ++Round)
	{
		const double Now = 100.0 * Round;
		Queue.Add(Cues, TEXT("Turn"), Now, Nobody);
		TestTrue(TEXT("Too soon"), Queue.Add(Cues, TEXT("Turn"), Now + 30.0, Nobody) == EVelbertCueAnswer::AlreadySaid);
		const TOptional<FVelbertCuePick> Pick = Queue.Take(Now, Nobody, bIsHeld);
		TestTrue(TEXT("In turn"), Pick.IsSet() && Pick->Variant == Round % 2);
	}
	AddCue(Cues, TEXT("Mill"), 2, 2);
	Cues[TEXT("Mill")].VariantRule = EVelbertVariantRule::ByNumber;
	double Now = 500.0;
	for (const int32 Number : {1, 0, 7})
	{
		Now += 10.0;
		Queue.Add(Cues, TEXT("Mill"), Now, Nobody, Number);
		const TOptional<FVelbertCuePick> Pick = Queue.Take(Now, Nobody, bIsHeld);
		TestTrue(TEXT("By number, at most the last"), Pick.IsSet() && Pick->Variant == FMath::Min(Number, 1));
	}
	Queue.Add(Cues, TEXT("Once"), 1000.0, Nobody);
	TestEqual(TEXT("Dropped"), TakeName(Queue, 1020.0), FName());
	TestTrue(TEXT("Nobody heard it"), Queue.Add(Cues, TEXT("Once"), 1021.0, Nobody) == EVelbertCueAnswer::Queued);
	TestEqual(TEXT("Heard"), TakeName(Queue, 1021.0), FName(TEXT("Once")));
	TestTrue(TEXT("Once per match"), Queue.Add(Cues, TEXT("Once"), 9000.0, Nobody) == EVelbertCueAnswer::AlreadySaid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertTalkEventsTest, "RTS.Velbert.Talk.Events", VelbertHudTestsPrivate::Flags)

bool FVelbertTalkEventsTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	FVelbertState Fresh = VelbertCheckpointRules::MakeFreshState(MakeHudNumbers());
	Fresh.Flight.bIsAnnounced = true;
	FVelbertState State = MakeHudRulesAt(EVelbertStageId::Lie1).GetState();
	State.Flight.bIsAnnounced = true;
	const auto Plane = [](const int32 Line, const float Seconds)
	{
		return MakeEvent(EVelbertEventType::FlightAnnounced, EVelbertPlace::None, Line, Seconds);
	};
	TestEqual(TEXT("First plane"), Tell(Fresh, Plane(WorkshopLine, 25.f)), TEXT("First_Plane;"));
	TestEqual(TEXT("Over the workshop"), Tell(State, Plane(WorkshopLine, 25.f)), TEXT("Plane_Workshop;"));
	TestEqual(TEXT("Over lie 1"), Tell(State, Plane(LieLine, 25.f)), TEXT("Plane_Lie1;"));
	TestEqual(TEXT("Over the row"), Tell(State, Plane(RowLine, 25.f)), TEXT("Plane_Row;"));
	TestEqual(TEXT("Observation post"), Tell(State, Plane(LieLine, 85.f)), TEXT("Plane_Early;"));
	State.Flight.bIsAnnounced = false;
	TestEqual(TEXT("Nothing seen"), Tell(State, MakeEvent(EVelbertEventType::FlightOver)), TEXT("Report_Nothing;"));
	TestEqual(TEXT("A plane that has gone is no news"), Tell(State, Plane(LieLine, 25.f)), FString());

	FVelbertTalkFacts Facts;
	const FVelbertEvent Salvo = MakeEvent(EVelbertEventType::SalvoAimed, EVelbertPlace::Lie1, 6, 20.f);
	State.Guns.Target = EVelbertPlace::Lie1;
	TestEqual(TEXT("An empty lie needs no warning"), Tell(State, Salvo, Facts), FString());
	Facts.LiesWithUnits.Add(EVelbertPlace::Lie1);
	TestEqual(TEXT("Own units there"), Tell(State, Salvo, Facts), TEXT("Salvo_Lie;"));
	State.Guns.Target = EVelbertPlace::None;
	TestEqual(TEXT("After the salvo nobody is warned"), Tell(State, Salvo, Facts), FString());
	Facts.ShellsOn = EVelbertPlace::Lie1;
	TestEqual(TEXT("While the shells fall he still is"), Tell(State, Salvo, Facts), TEXT("Salvo_Lie;"));
	TestEqual(TEXT("A fire basket says nothing"), Tell(State, MakeEvent(EVelbertEventType::PlaceReported, EVelbertPlace::Basket1)), FString());

	TestEqual(TEXT("Main attack"), Tell(State, MakeEvent(EVelbertEventType::AttackDeparts, EVelbertPlace::Lie1, 1)), TEXT("Attack_1;"));
	TestEqual(TEXT("On a hill that is over"), Tell(State, MakeEvent(EVelbertEventType::AttackDeparts, EVelbertPlace::Lie2, 1)), FString());
	TestEqual(TEXT("Smaller attack"), Tell(State, MakeEvent(EVelbertEventType::AttackDeparts, EVelbertPlace::Lie2, 2)), TEXT("Attack_Again;"));
	TestEqual(TEXT("A hall burns"), Tell(State, MakeEvent(EVelbertEventType::DummyLost, EVelbertPlace::Lie1, 1)), TEXT("Hall_Hit;"));
	State.Lies[0].Dummies.Init(EVelbertDummy::Burnt, FVelbertLieState::DummyCount);
	TestEqual(TEXT("The last hall"), Tell(State, MakeEvent(EVelbertEventType::DummyLost, EVelbertPlace::Lie1, 1)), TEXT("LastHall;"));
	State.Lies[0].bHasFallen = true;
	TestEqual(TEXT("The film tells it"), Tell(State, MakeEvent(EVelbertEventType::DummyLost, EVelbertPlace::Lie1, 1)), FString());

	State = MakeHudRulesAt(EVelbertStageId::GoHome).GetState();
	FVelbertEvent Clue = MakeEvent(EVelbertEventType::ClueFound, EVelbertPlace::None, 2);
	Clue.Clue = EVelbertClue::WorkshopLit;
	TestEqual(TEXT("Two clues"), Tell(State, Clue), TEXT("Clue_Light;Clue_Two;"));
	Clue.Number = 3;
	TestEqual(TEXT("Three have a film"), Tell(State, Clue), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertTalkWatchTest, "RTS.Velbert.Talk.Watch", VelbertHudTestsPrivate::Flags)

bool FVelbertTalkWatchTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	const FVelbertNumbers Numbers = MakeHudNumbers();
	FVelbertTalk Talk;
	FVelbertState State = VelbertCheckpointRules::MakeFreshState(Numbers);
	Talk.Begin(Numbers, State, {});
	State.Clock = 3.f;
	Talk.Watch(State, {});
	TestEqual(TEXT("The orders"), Listen(Talk, State.Clock), TEXT("Orders;"));
	State.bIsDark = true;
	Talk.Hear(MakeEvent(EVelbertEventType::BlackoutChanged, EVelbertPlace::None, 1), State);
	TestEqual(TEXT("Not at once"), Listen(Talk, State.Clock), FString());
	State.Clock = 95.f;
	Talk.Watch(State, {});
	TestEqual(TEXT("The price, and dark for long"), Listen(Talk, State.Clock), TEXT("Blackout_Price;Blackout_Long;"));

	State = MakeHudRulesAt(EVelbertStageId::Lie1).GetState();
	Talk = FVelbertTalk();
	Talk.Begin(Numbers, State, {});
	Talk.Watch(State, {});
	TestEqual(TEXT("A checkpoint does not report the past"), Listen(Talk, State.Clock), FString());
	State.Lies[0].Conviction = 50.f;
	FVelbertTalkFacts Facts;
	Facts.bIsHeadquartersHit = true;
	Facts.bAreGunsNear = true;
	Talk.Watch(State, Facts);
	TestEqual(TEXT("Half dead, and two attacks"), Listen(Talk, State.Clock), TEXT("Half_Dead;HQ_Attacked;Guns_Near;"));

	State.Lies[0].bIsLit = true;
	Facts = FVelbertTalkFacts();
	Facts.bIsLieOutshone = true;
	Facts.SecondsToFlight = 21.f;
	Talk.Watch(State, Facts);
	Facts.SecondsToFlight = 19.f;
	Talk.Watch(State, Facts);
	Facts.SecondsToFlight = 18.f;
	Talk.Watch(State, Facts);
	TestEqual(TEXT("Outshone, once per plane"), Listen(Talk, State.Clock), TEXT("Outshone;"));

	TestEqual(TEXT("The first lie"), Talk.GetNumber(TEXT("Velbert_Half_Dead")), 0);
	State.LostMills[2] = true;
	Facts = FVelbertTalkFacts();
	Facts.BasketStates = {0, 0, 0};
	Talk.Watch(State, Facts);
	TestEqual(TEXT("The first lost mill"), Talk.GetNumber(TEXT("Velbert_Mill_Lost")), 0);
	for (const int32 Basket : {1, 2, 3})
	{
		Facts.BasketStates = {Basket, 0, 0};
		Talk.Watch(State, Facts);
	}
	TestEqual(TEXT("The first growth has a film"), Listen(Talk, State.Clock), TEXT("Basket_Lit;Death_Dry;"));
	Facts.BasketStates = {3, 2, 0};
	Talk.Watch(State, Facts);
	TestEqual(TEXT("The second one has not"), Listen(Talk, State.Clock), TEXT("Death_Again;"));
	TestEqual(TEXT("Its words"), Talk.GetNumber(TEXT("Velbert_Death_Again")), 0);

	Talk.Hear(MakeEvent(EVelbertEventType::ColumnAnnounced), State);
	Talk.Hear(MakeEvent(EVelbertEventType::Won), State);
	TestEqual(TEXT("Silence at the end"), Listen(Talk, State.Clock + 100.f), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertTalkBreakTest, "RTS.Velbert.Talk.Break", VelbertHudTestsPrivate::Flags)

bool FVelbertTalkBreakTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	FVelbertState State = MakeHudRulesAt(EVelbertStageId::GoHome).GetState();
	FVelbertTalk Talk;
	Talk.Begin(MakeHudNumbers(), State, {});
	FVelbertTalkFacts Facts;
	Facts.bIsColumnLooking = true;
	Talk.Watch(State, Facts);
	Talk.Hear(MakeEvent(EVelbertEventType::ColumnEnters), State);
	TestTrue(TEXT("On its hill the inspector speaks"), Talk.GetIsStillTrue(TEXT("Velbert_Hill_1")) && Talk.GetIsStillTrue(TEXT("Velbert_Hill_3")));
	State.Stage = EVelbertStageId::HoldWorkshop;
	State.bIsLieBroken = true;
	Talk.Hear(MakeEvent(EVelbertEventType::LieBroken), State);
	State.Clock += 60.f;
	Talk.Watch(State, {});
	TestEqual(TEXT("Only the new order is left"), Listen(Talk, State.Clock), TEXT("Hold_Go;"));
	TestFalse(TEXT("Nobody looks at canvas any more"), Talk.GetIsStillTrue(TEXT("Velbert_Hill_2")));
	TestFalse(TEXT("Nobody clears the road any more"), Talk.GetIsStillTrue(TEXT("Velbert_Column_Warning")));
	TestTrue(TEXT("The headquarters always counts"), Talk.GetIsStillTrue(TEXT("Velbert_HQ_Attacked")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertOutshoneTest, "RTS.Velbert.Hud.Outshone", VelbertHudTestsPrivate::Flags)

bool FVelbertOutshoneTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	const auto GetIsOutshone = [](const int32 Line, const bool bIsLit, const int32 Standing, const bool bIsDark)
	{
		FVelbertState State = MakeHudRulesAt(EVelbertStageId::Lie1).GetState();
		State.Flight.bIsAnnounced = true;
		State.Flight.Line = Line;
		State.bIsDark = bIsDark;
		State.bWantsBlackout = bIsDark;
		State.Lies[0].bIsLit = bIsLit;
		State.Lies[0].Dummies.Init(EVelbertDummy::EmptyPlot, FVelbertLieState::DummyCount);
		for (int32 Dummy = 0; Dummy < Standing; ++Dummy)
		{
			State.Lies[0].Dummies[Dummy] = EVelbertDummy::Standing;
		}
		FVelbertRules Rules;
		Rules.Start(MakeHudNumbers(), State);
		return VelbertHudModel::GetIsLieOutshone(Rules);
	};
	constexpr bool bIsLit = true;
	constexpr bool bIsDark = true;
	constexpr int32 All = FVelbertLieState::DummyCount;
	TestTrue(TEXT("One hall against three mills"), GetIsOutshone(RowLine, bIsLit, 1, not bIsDark));
	TestFalse(TEXT("A plane that does not see the lie compares nothing"), GetIsOutshone(WorkshopLine, bIsLit, 1, not bIsDark));
	TestFalse(TEXT("A dark lie shines at nobody"), GetIsOutshone(RowLine, not bIsLit, 1, not bIsDark));
	TestFalse(TEXT("A dark valley"), GetIsOutshone(RowLine, bIsLit, 1, bIsDark));
	TestFalse(TEXT("A full lie wins"), GetIsOutshone(RowLine, bIsLit, All, not bIsDark));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertTalkRepairTest, "RTS.Velbert.Talk.Repair", VelbertHudTestsPrivate::Flags)

bool FVelbertTalkRepairTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	FVelbertState State = MakeHudRulesAt(EVelbertStageId::Lie1).GetState();
	const auto ReadVariants = [&State](const TArray<ETankSubtype>& Tanks)
	{
		FVelbertUnits Row;
		for (const ETankSubtype Tank : Tanks)
		{
			Row.Units.Add(FEnemyPlacementUnit::MakeVehicle(Tank));
		}
		FVelbertTalk Talk;
		Talk.Begin(MakeHudNumbers(), State, {});
		Talk.SetPanthers(FVelbertTalk::FindPanthers(Row));
		FString Text;
		for (int32 Number = 1; Number <= Tanks.Num(); ++Number)
		{
			Talk.Hear(MakeEvent(EVelbertEventType::TankRepaired, EVelbertPlace::Workshop, Number), State);
			const FString Group = Listen(Talk, State.Clock);
			Text += Group == TEXT("TankRepaired;") ? FString::FromInt(Talk.GetNumber(TEXT("Velbert_TankRepaired"))) + TEXT(";") : Group;
		}
		return Text;
	};
	constexpr ETankSubtype Stug = ETankSubtype::Tank_Stug;
	constexpr ETankSubtype Panther = ETankSubtype::Tank_PantherD;
	constexpr ETankSubtype Tiger = ETankSubtype::Tank_TigerH1;
	TestEqual(TEXT("Panther as number four"), ReadVariants({Stug, Stug, Stug, Panther, Stug, Panther}), TEXT("0;2;3;1;2;LastTank;"));
	TestEqual(TEXT("A division without Panthers"), ReadVariants({Stug, Stug, Stug, Tiger, Stug, Tiger}), TEXT("0;2;3;2;3;LastTank;"));
	TestEqual(TEXT("The first one goes before the Panther"), ReadVariants({Panther, Panther}), TEXT("0;1;"));
	TestEqual(TEXT("A Jagdpanther is no Panther"), ReadVariants({Stug, ETankSubtype::Tank_JagdPanther}), TEXT("0;2;"));

	TestEqual(TEXT("The blackout has its own line at that moment"), Tell(State, MakeEvent(EVelbertEventType::RepairPaused)), FString());
	State.bIsDark = true;
	State.Flight.bIsAnnounced = false;
	FVelbertTalk Talk;
	Talk.Begin(MakeHudNumbers(), State, {});
	FVelbertTalkFacts Facts;
	Facts.bIsTankInWork = true;
	State.Clock += 91.f;
	Talk.Watch(State, Facts);
	TestEqual(TEXT("Dark for long, a tank waits"), Listen(Talk, State.Clock), TEXT("RepairPaused;"));
	State.Clock += 91.f;
	Talk.Watch(State, {});
	TestEqual(TEXT("Dark for long, no tank left"), Listen(Talk, State.Clock), TEXT("Blackout_Long;"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertTalkTooGoodTest, "RTS.Velbert.Talk.TooGood", VelbertHudTestsPrivate::Flags)

bool FVelbertTalkTooGoodTest::RunTest(const FString& Parameters)
{
	using namespace VelbertHudTestsPrivate;
	const FVelbertNumbers Numbers = MakeHudNumbers();
	FVelbertState State = MakeHudRulesAt(EVelbertStageId::Lie1).GetState();
	FVelbertTalk Talk;
	Talk.Begin(Numbers, State, {});
	FVelbertTalkFacts Facts;
	Facts.Attackers = 5;
	Talk.Watch(State, Facts);
	State.Clock += 60.f;
	Facts.Attackers = 0;
	Talk.Watch(State, Facts);
	TestEqual(TEXT("Not yet"), Listen(Talk, State.Clock), FString());
	State.Clock += 31.f;
	Talk.Watch(State, Facts);
	TestEqual(TEXT("Nobody believes it"), Listen(Talk, State.Clock), TEXT("TooGood;"));
	State.Clock += 91.f;
	Talk.Watch(State, Facts);
	TestEqual(TEXT("Nobody attacked"), Listen(Talk, State.Clock), FString());
	return true;
}

#endif
