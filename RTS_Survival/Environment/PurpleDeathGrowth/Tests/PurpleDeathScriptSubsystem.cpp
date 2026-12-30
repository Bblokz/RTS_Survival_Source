// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathScriptSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevour.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGround.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathOrganism.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathScript, Log, All);

namespace PurpleDeathScript
{
	const TCHAR* const FileSwitch = TEXT("PurpleDeathScript=");
	const TCHAR* const DirectorySwitch = TEXT("PurpleDeathOut=");
	constexpr double SettleSeconds = 6.0;
	constexpr double MaxShaderSeconds = 900.0;
	// A player sees the tank slow down and pulls it out; the clock has run back after this time on open ground.
	constexpr float LeaveAtClockShare = 0.6f;
	constexpr float RestSeconds = 18.f;

	FString GetWord(const TArray<FString>& Words, const int32 Index)
	{
		return Words.IsValidIndex(Index) ? Words[Index] : FString();
	}

	float GetNumber(const TArray<FString>& Words, const int32 Index)
	{
		return Words.IsValidIndex(Index) ? FCString::Atof(*Words[Index]) : 0.f;
	}

	FVector GetPlace(const TArray<FString>& Words, const int32 Index)
	{
		return FVector(GetNumber(Words, Index), GetNumber(Words, Index + 1), 0.f);
	}

	/** @return Metres to the nearest open ground, 0 outside the cover, 80 when it is further. */
	float GetMetresToEdge(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Place)
	{
		constexpr int32 NumDirections = 24;
		constexpr int32 MostMetres = 80;
		constexpr float CmPerMetre = 100.f;
		for (int32 Metres = 0; Metres < MostMetres; Metres += 2)
		{
			for (int32 Index = 0; Index < NumDirections; ++Index)
			{
				const FVector Way = FRotator(0.f, Index * 360.f / NumDirections, 0.f).Vector();
				if (not Growth.IsCovered(Place + Way * Metres * CmPerMetre))
				{
					return float(Metres);
				}
			}
		}
		return float(MostMetres);
	}

	float GetShare(TArray<float>& Values, const float Share)
	{
		if (Values.IsEmpty())
		{
			return 0.f;
		}
		Values.Sort();
		return Values[FMath::Clamp(FMath::FloorToInt(Share * (Values.Num() - 1)), 0, Values.Num() - 1)];
	}

	float GetMean(const TArray<float>& Values)
	{
		double Sum = 0.0;
		for (const float Value : Values)
		{
			Sum += Value;
		}
		return Values.IsEmpty() ? 0.f : float(Sum / Values.Num());
	}
}

bool UPurpleDeathScriptSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	FString File;
	return World && World->IsGameWorld() && FParse::Value(FCommandLine::Get(), PurpleDeathScript::FileSwitch, File);
}

void UPurpleDeathScriptSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	M_StartSeconds = FPlatformTime::Seconds();
	M_OutputDirectory = FPaths::ProjectSavedDir() / TEXT("Paris/death/shots");
	(void)FParse::Value(FCommandLine::Get(), PurpleDeathScript::DirectorySwitch, M_OutputDirectory);
	FString File;
	(void)FParse::Value(FCommandLine::Get(), PurpleDeathScript::FileSwitch, File);
	TArray<FString> Lines;
	(void)FFileHelper::LoadFileToStringArray(Lines, *File);
	for (const FString& Line : Lines)
	{
		FCommand Command;
		(void)Line.ParseIntoArrayWS(Command.Words);
		if (Command.Words.Num() < 2 || Command.Words[0].StartsWith(TEXT("#")))
		{
			continue;
		}
		Command.Time = FCString::Atof(*Command.Words[0]);
		Command.Words.RemoveAt(0);
		M_Commands.Add(MoveTemp(Command));
	}
	M_Commands.StableSort([](const FCommand& A, const FCommand& B) { return A.Time < B.Time; });
	UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_SCRIPT %d commands from %s"), M_Commands.Num(), *File);
	if (M_Commands.IsEmpty())
	{
		// Without a script the game would hold its place in the queue for ever.
		UE_LOG(LogPurpleDeathScript, Error, TEXT("PD_SCRIPT FAILED: nothing to play in %s"), *File);
		FPlatformMisc::RequestExit(false, TEXT("PurpleDeathScript"));
	}
}

TStatId UPurpleDeathScriptSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPurpleDeathScriptSubsystem, STATGROUP_Tickables);
}

bool UPurpleDeathScriptSubsystem::GetIsReady()
{
	const double Waited = FPlatformTime::Seconds() - M_StartSeconds;
	const bool bCompiling = GShaderCompilingManager != nullptr && GShaderCompilingManager->GetNumRemainingJobs() > 0;
	return Waited > PurpleDeathScript::SettleSeconds && (not bCompiling || Waited > PurpleDeathScript::MaxShaderSeconds);
}

void UPurpleDeathScriptSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	// A match of two PCs is paused until both are ready; whoever lets it run before that ends it.
	if (not GetWorld()->HasBegunPlay())
	{
		return;
	}
	if (UGameplayStatics::IsGamePaused(GetWorld()))
	{
		(void)UGameplayStatics::SetGamePaused(GetWorld(), false);
	}
	HoldView();
	if (not bM_IsRunning)
	{
		bM_IsRunning = GetIsReady();
		return;
	}
	M_ScriptTime += DeltaTime;
	RecordFrame();
	TickCutters();
	TickHolding();
	TickFalls();
	LogEnds();
	while (M_Commands.IsValidIndex(M_NextCommand) && M_Commands[M_NextCommand].Time <= M_ScriptTime)
	{
		const FCommand Command = M_Commands[M_NextCommand++];
		Run(Command);
	}
}

void UPurpleDeathScriptSubsystem::Run(const FCommand& Command)
{
	UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_SCRIPT %.1f %s"), M_ScriptTime, *FString::Join(Command.Words, TEXT(" ")));
	if (not RunGrowthCommand(Command))
	{
		RunToolCommand(Command);
	}
}

bool UPurpleDeathScriptSubsystem::RunGrowthCommand(const FCommand& Command)
{
	using namespace PurpleDeathScript;
	UPurpleDeathGrowthSubsystem& Growth = *GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const TArray<FString>& Words = Command.Words;
	const FName Id(*GetWord(Words, 1));
	if (Words[0] == TEXT("warn"))
	{
		Growth.WarnNest(Id, GetPlace(Words, 2), GetNumber(Words, 4));
		return true;
	}
	if (Words[0] == TEXT("nest"))
	{
		(void)Growth.OpenNest(Id, GetPlace(Words, 2), GetNumber(Words, 4), GetNumber(Words, 5));
		return true;
	}
	if (Words[0] == TEXT("artery"))
	{
		// artery id weakX weakY x y x y ...
		TArray<FVector> Spine;
		for (int32 Index = 4; Index + 1 < Words.Num(); Index += 2)
		{
			Spine.Add(GetPlace(Words, Index));
		}
		(void)Growth.OpenArtery(Id, Spine, GetPlace(Words, 2));
		return true;
	}
	if (Words[0] == TEXT("heart"))
	{
		(void)Growth.OpenHeart(Id, GetPlace(Words, 2), GetNumber(Words, 4), GetNumber(Words, 5), GetNumber(Words, 6),
		                       GetNumber(Words, 7));
		return true;
	}
	if (Words[0] == TEXT("vulnerable"))
	{
		Growth.SetHeartVulnerable(Id, GetNumber(Words, 2) > 0.f);
		return true;
	}
	if (Words[0] == TEXT("kill"))
	{
		Growth.KillGrowth(Id);
		return true;
	}
	if (Words[0] == TEXT("hit"))
	{
		// hit id times: direct hits of the reference gun.
		constexpr float ReferenceHit = 221.4f;
		const FDamageEvent Shell = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
		for (int32 Shot = 0; Shot < int32(GetNumber(Words, 2)); ++Shot)
		{
			const FPurpleDeathBody* const Body = Growth.FindBody(Id);
			if (Body != nullptr && Body->Target.IsValid())
			{
				(void)Body->Target->TakeDamage(ReferenceHit, Shell, nullptr, nullptr);
			}
		}
		return true;
	}
	if (Words[0] == TEXT("spine"))
	{
		// spine kind x y: 0 lancet, 1 tusk, 2 scythe, 3 quill.
		Growth.GrowSpineForTest(int32(GetNumber(Words, 1)), GetPlace(Words, 2));
		return true;
	}
	if (Words[0] == TEXT("danger"))
	{
		Growth.SetDangerous(GetNumber(Words, 1) > 0.f);
		return true;
	}
	if (Words[0] == TEXT("shell"))
	{
		UPurpleDeathGrowthSubsystem::NoteExplosion(this, GetPlace(Words, 1), GetNumber(Words, 3));
		return true;
	}
	return false;
}

void UPurpleDeathScriptSubsystem::RunToolCommand(const FCommand& Command)
{
	using namespace PurpleDeathScript;
	const TArray<FString>& Words = Command.Words;
	if (Words[0] == TEXT("unit"))
	{
		SpawnUnit(Command);
	}
	else if (Words[0] == TEXT("move"))
	{
		// move tag x y: the plain move order a player gives.
		OrderMove(GetWord(Words, 1), GetPlace(Words, 2));
	}
	else if (Words[0] == TEXT("hold"))
	{
		// hold tag: it never shoots, so that no smoke hides what is filmed. hold *: every tank and squad of the map.
		M_Holding.Add(GetWord(Words, 1));
	}
	else if (Words[0] == TEXT("mend"))
	{
		Mend(GetWord(Words, 1));
	}
	else if (Words[0] == TEXT("look"))
	{
		// look player x y radius
		LookAtSoldiers(int32(GetNumber(Words, 1)), GetPlace(Words, 2), GetNumber(Words, 4));
	}
	else if (Words[0] == TEXT("falls"))
	{
		bM_WatchesFalls = GetNumber(Words, 1) > 0.f;
	}
	else if (Words[0] == TEXT("attack"))
	{
		OrderAttack(GetWord(Words, 1), *GetWord(Words, 2));
	}
	else if (Words[0] == TEXT("cut"))
	{
		// cut tag nest [restX restY [clock share]]: the roots of the nest first, then the nest. Without such a nest it only leaves.
		FRootCutter& Cutter = M_Cutters.AddDefaulted_GetRef();
		Cutter.Tag = GetWord(Words, 1);
		Cutter.Body = *GetWord(Words, 2);
		Cutter.RestPlace = GetPlace(Words, 3);
		Cutter.bRests = Words.Num() > 3;
		Cutter.LeaveShare = Words.Num() > 5 ? GetNumber(Words, 5) : LeaveAtClockShare;
	}
	else if (Words[0] == TEXT("view"))
	{
		SetView(Command);
	}
	else if (Words[0] == TEXT("shot") || Words[0] == TEXT("shotui"))
	{
		// shotui also takes the health bars and the rest of the screen.
		const bool bWithUi = Words[0] == TEXT("shotui");
		FScreenshotRequest::RequestScreenshot(M_OutputDirectory / GetWord(Words, 1) + TEXT(".png"), bWithUi, false);
	}
	else if (Words[0] == TEXT("hide"))
	{
		HideGrowth(GetNumber(Words, 1) > 0.f);
	}
	else if (Words[0] == TEXT("measure"))
	{
		M_MeasureName = GetWord(Words, 1);
		M_MeasureFramesLeft = int32(GetNumber(Words, 2));
		M_GpuMs.Reset();
		M_CpuMs.Reset();
	}
	else if (Words[0] == TEXT("select"))
	{
		SelectUnit(GetWord(Words, 1));
	}
	else if (Words[0] == TEXT("start"))
	{
		// What the player's "Press To Start" does: the screen with the health bars shows.
		const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
		UPlayerStartGameControl* const Start = IsValid(Player) ? Player->FindComponentByClass<UPlayerStartGameControl>() : nullptr;
		if (IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
		}
	}
	else if (Words[0] == TEXT("probe"))
	{
		ProbeGround(GetPlace(Words, 1), GetPlace(Words, 3));
	}
	else if (Words[0] == TEXT("param"))
	{
		SetCoverParameter(*GetWord(Words, 1), GetNumber(Words, 2));
	}
	else if (Words[0] == TEXT("exec"))
	{
		TArray<FString> Rest = Words;
		Rest.RemoveAt(0);
		(void)GEngine->Exec(GetWorld(), *FString::Join(Rest, TEXT(" ")));
	}
	else if (Words[0] == TEXT("report"))
	{
		Report(GetWord(Words, 1));
	}
	else if (Words[0] == TEXT("quit"))
	{
		UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_SCRIPT DONE"));
		FPlatformMisc::RequestExit(false, TEXT("PurpleDeathScript"));
	}
	else
	{
		UE_LOG(LogPurpleDeathScript, Error, TEXT("PD_SCRIPT unknown command %s"), *Words[0]);
	}
}

void UPurpleDeathScriptSubsystem::SpawnUnit(const FCommand& Command)
{
	using namespace PurpleDeathScript;
	// unit tag owner x y yaw classpath
	const TArray<FString>& Words = Command.Words;
	UClass* const Class = LoadClass<AActor>(nullptr, *GetWord(Words, 6));
	if (Class == nullptr)
	{
		UE_LOG(LogPurpleDeathScript, Error, TEXT("PD_SCRIPT no class %s"), *GetWord(Words, 6));
		return;
	}
	constexpr float DropCm = 120.f;
	const FTransform Place(FRotator(0.f, GetNumber(Words, 5), 0.f), GetPlace(Words, 3) + FVector(0.f, 0.f, DropCm));
	AActor* const Unit = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Class, Place, uint8(GetNumber(Words, 2)));
	M_Units.Add({GetWord(Words, 1), Unit});
}

void UPurpleDeathScriptSubsystem::OrderAttack(const FString& Tag, const FName Body) const
{
	// attack tag id: the attack order a player gives on a nest, a weak spot or the heart.
	const FPurpleDeathBody* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>()->FindBody(Body);
	OrderAttackOn(Tag, Growth != nullptr ? Growth->Target.Get() : nullptr);
}

void UPurpleDeathScriptSubsystem::OrderAttackOn(const FString& Tag, AActor* const Target) const
{
	for (const FTrackedUnit& Unit : M_Units)
	{
		ICommands* const Ordered = Unit.Tag == Tag ? Cast<ICommands>(Unit.Actor.Get()) : nullptr;
		if (Ordered == nullptr || not IsValid(Target))
		{
			continue;
		}
		const ECommandQueueError Error = Ordered->AttackActor(Target, true);
		UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_SCRIPT %.1f %s attacks %s: %s"), M_ScriptTime, *Tag, *Target->GetName(),
		       Error == ECommandQueueError::NoError ? TEXT("taken") : TEXT("REFUSED"));
	}
}

void UPurpleDeathScriptSubsystem::TickHolding()
{
	if (M_Holding.IsEmpty())
	{
		return;
	}
	TArray<AActor*> Units;
	for (const FTrackedUnit& Unit : M_Units)
	{
		if (Unit.Actor.IsValid() && M_Holding.Contains(Unit.Tag))
		{
			Units.Add(Unit.Actor.Get());
		}
	}
	if (M_Holding.Contains(TEXT("*")))
	{
		for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
		{
			Units.AddUnique(*It);
		}
		for (TActorIterator<ASquadController> It(GetWorld()); It; ++It)
		{
			Units.AddUnique(*It);
		}
	}
	for (AActor* const Unit : Units)
	{
		if (not M_Silenced.Contains(Unit))
		{
			M_Silenced.Add(Unit);
			UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_SCRIPT %.1f holds %s at %.0f %.0f"), M_ScriptTime, *Unit->GetName(),
			       Unit->GetActorLocation().X, Unit->GetActorLocation().Y);
		}
		ATankMaster* const Tank = Cast<ATankMaster>(Unit);
		if (Tank != nullptr && not Tank->GetHasMountedWeaponLock())
		{
			Tank->AcquireMountedWeaponLock(this);
		}
		ASquadController* const Squad = Cast<ASquadController>(Unit);
		if (Squad == nullptr || not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			continue;
		}
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
		{
			AInfantryWeaponMaster* const Weapon = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
			if (IsValid(Weapon) && not M_Silenced.Contains(Weapon))
			{
				M_Silenced.Add(Weapon);
				Weapon->LockWeaponFire();
			}
		}
	}
}

void UPurpleDeathScriptSubsystem::TickCutters()
{
	const UPurpleDeathGrowthSubsystem& Growth = *GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	for (FRootCutter& Cutter : M_Cutters)
	{
		const FTrackedUnit* const Unit = M_Units.FindByPredicate([&Cutter](const FTrackedUnit& Other)
		{
			return Other.Tag == Cutter.Tag;
		});
		const FPurpleDeathBody* const Nest = Growth.FindBody(Cutter.Body);
		const bool bIsBusy = Cutter.bShootsRoot && Cutter.Target.IsValid();
		if (Unit == nullptr || not Unit->Actor.IsValid())
		{
			continue;
		}
		if (TickRest(Cutter, *Unit->Actor) || bIsBusy || Nest == nullptr)
		{
			continue;
		}
		AActor* Best = nullptr;
		float BestDistance = TNumericLimits<float>::Max();
		for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
		{
			AActor* const Root = Spine.bIsRoot && Spine.Source == Nest->Source ? Growth.GetSpineHost().FindTarget(Spine.Id) : nullptr;
			const float Distance = IsValid(Root) ? Root->GetDistanceTo(Unit->Actor.Get()) : BestDistance;
			if (Distance < BestDistance)
			{
				Best = Root;
				BestDistance = Distance;
			}
		}
		Cutter.bShootsRoot = Best != nullptr;
		Best = Best != nullptr ? Best : Nest->Target.Get();
		if (Best != Cutter.Target.Get())
		{
			Cutter.Target = Best;
			OrderAttackOn(Cutter.Tag, Best);
		}
	}
}

bool UPurpleDeathScriptSubsystem::TickRest(FRootCutter& Cutter, AActor& Unit) const
{
	using namespace PurpleDeathScript;
	if (M_ScriptTime < Cutter.RestUntil)
	{
		return true;
	}
	const float Share = FPurpleDeathDevour::GetClockShare(Unit);
	if (Cutter.RestUntil > 0.f && Share > 0.f)
	{
		// Still on its way out: a second order would only stop it.
		return true;
	}
	if (not Cutter.bRests || Share < Cutter.LeaveShare)
	{
		Cutter.RestUntil = 0.f;
		return false;
	}
	UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_SCRIPT %.1f %s pulls out share=%.2f"), M_ScriptTime, *Cutter.Tag, Share);
	Cutter.RestUntil = M_ScriptTime + RestSeconds;
	Cutter.Target = nullptr;
	Cutter.bShootsRoot = false;
	// Just beyond the edge on the way to the rest place, where a player sends a tank; the place itself may be covered by now.
	constexpr float StepCm = 200.f;
	constexpr float BeyondCm = 1500.f;
	constexpr float MostCm = 10000.f;
	const UPurpleDeathGrowthSubsystem& Growth = *GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const FVector From = Unit.GetActorLocation();
	const FVector Way = (Cutter.RestPlace - From).GetSafeNormal2D();
	float Along = 0.f;
	while (Along < MostCm && Growth.IsCovered(From + Way * Along))
	{
		Along += StepCm;
	}
	OrderMove(Cutter.Tag, From + Way * (Along + BeyondCm));
	return true;
}

void UPurpleDeathScriptSubsystem::OrderMove(const FString& Tag, const FVector& Place) const
{
	for (const FTrackedUnit& Unit : M_Units)
	{
		ICommands* const Ordered = Unit.Tag == Tag ? Cast<ICommands>(Unit.Actor.Get()) : nullptr;
		if (Ordered != nullptr)
		{
			(void)Ordered->MoveToLocation(Place, true, FRotator::ZeroRotator);
		}
	}
}

void UPurpleDeathScriptSubsystem::Mend(const FString& Tag) const
{
	const auto Heal = [](const AActor* const Unit)
	{
		UHealthComponent* const Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() > 0.f)
		{
			(void)Health->Heal(Health->GetMaxHealth());
		}
	};
	for (const FTrackedUnit& Unit : M_Units)
	{
		if (Unit.Tag != Tag)
		{
			continue;
		}
		Heal(Unit.Actor.Get());
		ASquadController* const Squad = Cast<ASquadController>(Unit.Actor.Get());
		if (Squad == nullptr || not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			continue;
		}
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
		{
			Heal(Soldier);
		}
	}
}

void UPurpleDeathScriptSubsystem::LookAtSoldiers(const int32 Player, const FVector& Place, const float Radius) const
{
	for (TActorIterator<ASquadUnit> It(GetWorld()); It; ++It)
	{
		ASquadUnit& Soldier = **It;
		if (Soldier.GetOwningPlayer() != Player || FVector::Dist2D(Soldier.GetActorLocation(), Place) > Radius)
		{
			continue;
		}
		const USquadUnitAnimInstance* const Anim = Soldier.GetAnimBP_SquadUnit();
		const UHealthComponent* const Health = Soldier.FindComponentByClass<UHealthComponent>();
		const bool bIsProne = IsValid(Anim) && Anim->GetIdleAnimationPose() == ESquadIdleAnimationPose::ProneCover;
		const bool bPlaysFall = IsValid(Anim) && Anim->IsSlotActive(TEXT("FullBody"));
		UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_LOOK %.2f %s alive=%d health=%.0f prone=%d fall=%d yaw=%.0f at %.0f %.0f"), M_ScriptTime,
		       *Soldier.GetName(), Soldier.IsUnitAlive(), IsValid(Health) ? Health->GetCurrentHealth() : 0.f, bIsProne, bPlaysFall,
		       Soldier.GetActorRotation().Yaw, Soldier.GetActorLocation().X, Soldier.GetActorLocation().Y);
	}
}

void UPurpleDeathScriptSubsystem::TickFalls()
{
	constexpr float LieSeconds = 0.6f;
	if (not bM_WatchesFalls)
	{
		return;
	}
	for (TActorIterator<ASquadUnit> It(GetWorld()); It; ++It)
	{
		// Without a graphics card the bones stand still, the bodies move.
		const FBodyInstance* const Body = It->GetMesh() != nullptr ? It->GetMesh()->GetBodyInstance() : nullptr;
		const FVector Now = Body != nullptr && Body->IsValidBodyInstance() ? Body->GetUnrealWorldTransform().GetLocation() : It->GetActorLocation();
		FFall* const Known = M_Falls.Find(*It);
		if (Known == nullptr && not It->IsUnitAlive())
		{
			FFall& Fall = M_Falls.Add(*It);
			Fall.From = It->GetActorLocation();
			Fall.Time = M_ScriptTime;
		}
		if (Known == nullptr || Known->Time < 0.f || M_ScriptTime < Known->Time + LieSeconds)
		{
			continue;
		}
		const FVector Way = Now - Known->From;
		UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_FALL %.2f %s died at %.0f %.0f body went yaw=%.0f by=%.0f looked=%.0f"), Known->Time, *It->GetName(),
		       Known->From.X, Known->From.Y, Way.Rotation().Yaw, Way.Size2D(), It->GetActorRotation().Yaw);
		// Told once.
		Known->Time = -1.f;
	}
}

void UPurpleDeathScriptSubsystem::LogEnds()
{
	const UPurpleDeathGrowthSubsystem& Growth = *GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const auto Note = [this](const FString& Name, const TCHAR* const How)
	{
		if (not M_Ended.Contains(Name))
		{
			M_Ended.Add(Name);
			UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_END %.1f %s %s"), M_ScriptTime, *Name, How);
		}
	};
	for (const FTrackedUnit& Unit : M_Units)
	{
		const bool bIsTaken = Unit.Actor.IsValid() && FPurpleDeathDevour::GetIsTaken(*Unit.Actor);
		if (bIsTaken || not Unit.Actor.IsValid())
		{
			Note(Unit.Tag, bIsTaken ? TEXT("swallowed") : TEXT("destroyed"));
		}
	}
	for (const FRootCutter& Cutter : M_Cutters)
	{
		if (Growth.FindBody(Cutter.Body) != nullptr && Growth.GetHealthShare(Cutter.Body) <= 0.f)
		{
			Note(Cutter.Body.ToString(), TEXT("dead"));
		}
	}
}

void UPurpleDeathScriptSubsystem::SetView(const FCommand& Command)
{
	using namespace PurpleDeathScript;
	// view lookX lookY lookZ distance pitch yaw fov
	const TArray<FString>& Words = Command.Words;
	if (not M_Camera.IsValid())
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>();
	}
	if (not M_Camera.IsValid())
	{
		return;
	}
	const FVector LookAt = GetPlace(Words, 1) + FVector(0.f, 0.f, GetNumber(Words, 3));
	const FRotator Rotation(GetNumber(Words, 5), GetNumber(Words, 6), 0.f);
	M_Camera->SetActorLocationAndRotation(LookAt - Rotation.Vector() * GetNumber(Words, 4), Rotation);
	M_Camera->GetCameraComponent()->SetFieldOfView(GetNumber(Words, 7));
	M_Camera->GetCameraComponent()->bConstrainAspectRatio = false;
}

void UPurpleDeathScriptSubsystem::HoldView() const
{
	APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (M_Camera.IsValid() && IsValid(Player) && Player->GetViewTarget() != M_Camera.Get())
	{
		Player->SetViewTarget(M_Camera.Get());
	}
}

void UPurpleDeathScriptSubsystem::SelectUnit(const FString& Tag) const
{
	ACPPController* const Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	const FTrackedUnit* const Unit = M_Units.FindByPredicate([&Tag](const FTrackedUnit& Known) { return Known.Tag == Tag; });
	if (IsValid(Player) && Unit != nullptr && Unit->Actor.IsValid())
	{
		Player->SelectSingleUnitFromUI(Unit->Actor.Get());
	}
}

void UPurpleDeathScriptSubsystem::SetCoverParameter(const FName Parameter, const float Value) const
{
	for (TActorIterator<APurpleDeathGround> It(GetWorld()); It; ++It)
	{
		It->ForEachComponent<UMeshComponent>(false, [&](const UMeshComponent* Mesh)
		{
			for (UMaterialInterface* const Material : Mesh->GetMaterials())
			{
				if (UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(Material))
				{
					Dynamic->SetScalarParameterValue(Parameter, Value);
				}
			}
		});
	}
}

void UPurpleDeathScriptSubsystem::ProbeGround(const FVector& From, const FVector& To) const
{
	// probe x1 y1 x2 y2: what stands between and what is ground, the way the growth looks at it.
	constexpr float StepCm = 200.f;
	constexpr float LookDownCm = 1500.f;
	constexpr float AcrossCm = 200.f;
	const FCollisionObjectQueryParams StaticOnly(ECC_WorldStatic);
	const FVector Direction = (To - From).GetSafeNormal2D();
	float Height = 0.f;
	FVector Before = From;
	for (float Along = 0.f; Along <= FVector::Dist2D(From, To); Along += StepCm)
	{
		const FVector Place = From + Direction * Along;
		FHitResult Across;
		FHitResult Down;
		const bool bWall = GetWorld()->LineTraceSingleByObjectType(Across, FVector(Before.X, Before.Y, Height + AcrossCm),
		                                                           FVector(Place.X, Place.Y, Height + AcrossCm), StaticOnly);
		const bool bGround = GetWorld()->LineTraceSingleByObjectType(Down, FVector(Place.X, Place.Y, Height + AcrossCm),
		                                                             FVector(Place.X, Place.Y, Height - LookDownCm), StaticOnly);
		UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_PROBE %.0f %.0f wall=%s ground=%s z=%.0f"), Place.X, Place.Y,
		       bWall ? *GetNameSafe(Across.GetActor()) : TEXT("-"), bGround ? *GetNameSafe(Down.GetActor()) : TEXT("-"),
		       bGround ? Down.ImpactPoint.Z : 0.f);
		Height = bGround ? Down.ImpactPoint.Z : Height;
		Before = Place;
	}
}

void UPurpleDeathScriptSubsystem::HideGrowth(const bool bHide) const
{
	for (TActorIterator<APurpleDeathGround> It(GetWorld()); It; ++It)
	{
		It->SetActorHiddenInGame(bHide);
	}
	for (TActorIterator<APurpleDeathOrganism> It(GetWorld()); It; ++It)
	{
		It->SetActorHiddenInGame(bHide);
	}
	for (TActorIterator<APurpleDeathTarget> It(GetWorld()); It; ++It)
	{
		It->SetActorHiddenInGame(bHide);
	}
}

void UPurpleDeathScriptSubsystem::Report(const FString& Name) const
{
	const UPurpleDeathGrowthSubsystem& Growth = *GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	int32 NumTiles = 0;
	int32 NumDetails = 0;
	int32 NumOnWalls = 0;
	for (TActorIterator<APurpleDeathGround> It(GetWorld()); It; ++It)
	{
		NumTiles = It->GetNumTiles();
		NumDetails = It->GetNumDetails();
		NumOnWalls = It->GetNumWallDetails();
	}
	UE_LOG(LogPurpleDeathScript, Display,
	       TEXT("PD_REPORT %s covered=%d cells=%d traces=%d boils=%d tiles=%d details=%d onwalls=%d owner=%d lost1=%d lost2=%d vehicle1=%.1f"),
	       *Name, Growth.GetField().CountCovered(Growth.GetGrowthTime()), Growth.GetField().GetNumCells(),
	       Growth.GetField().GetNumSamplesTaken(), Growth.GetNumBoils(), NumTiles, NumDetails, NumOnWalls, Growth.GetGrowthOwner(),
	       Growth.GetInfantryLost(1), Growth.GetInfantryLost(2), Growth.GetVehicleDamageSeconds(1));
	const FPurpleDeathSpineSet& Spines = Growth.GetSpines();
	const FPurpleDeathSpineHost& SpineHost = Growth.GetSpineHost();
	UE_LOG(LogPurpleDeathScript, Display,
	       TEXT("PD_REPORT %s dangerous=%d area=%.0f spines=%d standing=%d targets=%d hits: lancet=%d tusk=%d scythe=%d quill=%d"),
	       *Name, Growth.GetIsDangerous(), Growth.GetCoveredSquareMetres(), Spines.GetAll().Num(), Spines.CountStanding(),
	       SpineHost.GetNumTargets(), SpineHost.GetNumHits(EPurpleDeathSpineKind::Lancet),
	       SpineHost.GetNumHits(EPurpleDeathSpineKind::Tusk), SpineHost.GetNumHits(EPurpleDeathSpineKind::Scythe),
	       SpineHost.GetNumHits(EPurpleDeathSpineKind::Quill));
	for (const TCHAR* const Id : {TEXT("Nest_Arc"), TEXT("Nest_Invalides"), TEXT("Nest_Tower"), TEXT("Artery_Arc"), TEXT("Heart")})
	{
		UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_REPORT %s %s health=%.3f hit=%d surges=%d"), *Name, Id,
		       Growth.GetHealthShare(Id), Growth.GetHasBeenHit(Id), Growth.GetSurgeCount(Id));
	}
	for (const FTrackedUnit& Unit : M_Units)
	{
		const AActor* const Actor = Unit.Actor.Get();
		const UHealthComponent* const Health = IsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		const FString State = Health != nullptr
			? FString::Printf(TEXT("%.0f of %.0f"), Health->GetCurrentHealth(), Health->GetMaxHealth()) : TEXT("gone");
		const FVector Place = IsValid(Actor) ? Actor->GetActorLocation() : FVector::ZeroVector;
		UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_REPORT %s unit %s %s at %.0f %.0f covered=%d share=%.2f edge=%.0f"), *Name,
		       *Unit.Tag, *State, Place.X, Place.Y, Growth.IsCovered(Place),
		       Unit.Actor.IsValid() ? FPurpleDeathDevour::GetClockShare(*Unit.Actor) : 0.f, PurpleDeathScript::GetMetresToEdge(Growth, Place));
	}
}

void UPurpleDeathScriptSubsystem::RecordFrame()
{
	if (M_MeasureFramesLeft <= 0)
	{
		return;
	}
	M_GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
	M_CpuMs.Add(GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>()->GetLastTickMs());
	if (--M_MeasureFramesLeft == 0)
	{
		LogMeasurement();
	}
}

void UPurpleDeathScriptSubsystem::LogMeasurement()
{
	using namespace PurpleDeathScript;
	constexpr float Middle = 0.5f;
	constexpr float Worst = 1.f;
	const float CpuMean = GetMean(M_CpuMs);
	const float GpuMiddle = GetShare(M_GpuMs, Middle);
	UE_LOG(LogPurpleDeathScript, Display, TEXT("PD_MEASURE %s frames=%d gpu_mid=%.3f gpu_p10=%.3f cpu_mean=%.4f cpu_p99=%.4f cpu_worst=%.4f"),
	       *M_MeasureName, M_CpuMs.Num(), GpuMiddle, GetShare(M_GpuMs, 0.1f), CpuMean, GetShare(M_CpuMs, 0.99f), GetShare(M_CpuMs, Worst));
}

#else

bool UPurpleDeathScriptSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UPurpleDeathScriptSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UPurpleDeathScriptSubsystem::Tick(const float DeltaTime)
{
}

TStatId UPurpleDeathScriptSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPurpleDeathScriptSubsystem, STATGROUP_Tickables);
}

#endif
