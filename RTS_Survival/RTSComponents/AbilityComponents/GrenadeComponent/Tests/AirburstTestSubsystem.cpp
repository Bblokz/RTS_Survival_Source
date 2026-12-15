#include "AirburstTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

TStatId UAirburstTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAirburstTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
#include "GrenadeTestHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Airburst/AirburstFragComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeAbilityTypes/GrenadeAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRockets.h"

bool UAirburstTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Cast<UWorld>(Outer) && CastChecked<UWorld>(Outer)->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), TEXT("AirburstValidate"));
}

void UAirburstTestSubsystem::SpawnUnits()
{
	const FString Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/");
	const TCHAR* Names[] = {
		TEXT("Ger_Heavy/TigerII/Ger_Vehicle_TigerII"),
		TEXT("Ger_Heavy/TigerII/Ger_Vehicle_TigerII_Rocketeer"),
		TEXT("Rus_Heavy/KV1/Rus_Vehicle_KV-1E"),
		TEXT("Rus_Heavy/KV1/Rus_Vehicle_KV-1E_Soviet"),
		TEXT("Rus_Heavy/KV1/Rus_Vehicle_KV-1_L11"),
		TEXT("Rus_Heavy/KV1/Rus_Vehicle_KV-1_L11_Soviet"),
		TEXT("Rus_Heavy/KV1/Siege/Rus_Vehicle_KV1_L11_Soviet_Siege")
	};
	const FVector Base(21200,-14820,100);
	for (const TCHAR* Name : Names)
	{
		const FString Path = Root + Name + TEXT(".") + FPaths::GetCleanFilename(Name) + TEXT("_C");
		const FVector Point = Base + FVector(0, M_Units.Num()*1600, 0);
		M_Units.Add(FGrenadeTestHelpers::SpawnUnitForPlayer(*GetWorld(), *Path, FTransform(Point), 2));
	}
	FVector Target = Base + FVector(2250,0,0);
	FGrenadeTestHelpers::DropToGround(*GetWorld(), Target);
	M_Target = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(*GetWorld(),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C"), FTransform(Target), 1));
	ASceneCapture2D* Camera = nullptr;
	UTextureRenderTarget2D* Texture = nullptr;
	if (FGrenadeTestHelpers::CreateCaptureCamera(*GetWorld(), 60.f, Camera, Texture))
	{
		M_Camera = Camera;
		M_Texture = Texture;
		const FVector View(0,-2650,1550);
		Camera->SetActorLocationAndRotation(Target + FVector(-1000,0,400) + View, (-View).Rotation());
	}
}

static int32 CountFlightsAtRoofSocket(UWorld& World, AActor& Vehicle)
{
	TArray<AActor*> Attached;
	Vehicle.GetAttachedActors(Attached, true, true);
	Attached.Add(&Vehicle);
	for (const AActor* Actor : Attached)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes;
		Actor->GetComponents(Meshes);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			const FName Socket(TEXT("AirburstRoofLaunch"));
			if (not IsValid(Mesh) || not Mesh->DoesSocketExist(Socket))
			{
				continue;
			}
			const FVector RoofPoint = Mesh->GetSocketLocation(Socket);
			int32 Count = 0;
			for (TActorIterator<AAirburstFragFlight> Flight(&World); Flight; ++Flight)
			{
				Count += Flight->GetActorLocation().Equals(RoofPoint, 0.1);
			}
			return Count;
		}
	}
	return 0;
}

void UAirburstTestSubsystem::CastVolleys()
{
	M_Living = M_Target.IsValid() ? FGrenadeTestHelpers::GetLivingSoldierCount(*M_Target) : 0;
	for (const auto& Unit : M_Units)
	{
		auto* Cmd = Cast<ICommands>(Unit.Get());
		auto* Ability = Cmd ? Unit->FindComponentByClass<UAirburstFragComponent>() : nullptr;
		if (not IsValid(Ability))
		{
			UE_LOG(LogTemp, Error, TEXT("AIRTEST missing %s"), *GetNameSafe(Unit.Get()));
			bM_Ok = false;
			continue;
		}
		FVector Aim = Cmd->GetOwnerLocation() + FVector(2250,0,0);
		FGrenadeTestHelpers::DropToGround(*GetWorld(), Aim);
		const auto Type = EGrenadeAbilityType::AirburstFrag;
		const auto Match = [Type](const FUnitAbilityEntry& E)
		{
			return E.AbilityId == EAbilityID::IdThrowGrenade && E.CustomType == static_cast<int32>(Type);
		};
		const auto Cards = Cmd->GetUnitAbilityEntries();
		const auto* Rockets = Unit->FindComponentByClass<UAttachedRockets>();
		const bool bRockets = IsValid(Rockets) && not Rockets->GetIsDisabled() &&
			Cards.ContainsByPredicate([](const FUnitAbilityEntry& E){ return E.AbilityId == EAbilityID::IdFireRockets; });
		UE_LOG(LogTemp, Display, TEXT("AIRTEST %s alive=%d range=%f target=%s"), *Unit->GetName(), Unit->IsUnitAlive(), Ability->Settings.CastRange, *Aim.ToString());
		if (not Ability->CanCast(Aim))
		{
			TInlineComponentArray<UMeshComponent*> Meshes;
			Unit->GetComponents(Meshes, true);
			TArray<AActor*> Children;
			Unit->GetAttachedActors(Children, true, true);
			for (const auto* Child : Children)
			{
				UE_LOG(LogTemp, Display, TEXT("AIRTEST child=%s"), *Child->GetName());
			}
			for (const auto* Mesh : Meshes)
			{
				UE_LOG(LogTemp, Display, TEXT("AIRTEST mesh=%s socket=%d"), *Mesh->GetName(),
					Mesh->DoesSocketExist(Ability->Settings.TurretSocket));
			}
		}
		const auto Far = Cmd->ThrowGrenade(Aim + FVector(4000,0,0), true, Type);
		const auto Result = Cmd->ThrowGrenade(Aim, true, Type);
		const int32 RoofFlights = CountFlightsAtRoofSocket(*GetWorld(), *Unit.Get());
		UE_LOG(LogTemp, Display, TEXT("AIRTEST %s roof launches=%d"), *Unit->GetName(), RoofFlights);
		bM_Ok &= RoofFlights == Ability->Settings.GrenadeCount;
		const auto After = Cmd->GetUnitAbilityEntries();
		const auto* Card = After.FindByPredicate(Match);
		UE_LOG(LogTemp, Display, TEXT("AIRTEST %s slot=%d rockets=%d far=%d cast=%d cooldown=%d"),
			*Unit->GetName(), Cards.IndexOfByPredicate(Match), bRockets, int(Far), int(Result), Card ? int(Card->CooldownRemaining) : -1);
		bM_Ok &= Cards.FilterByPredicate(Match).Num()==1 && Card && Card->CooldownRemaining>0 &&
			Far==ECommandQueueError::AbilityNotInCastRange && (Unit!=M_Units[1] || bRockets);
	}
}

void UAirburstTestSubsystem::Finish(bool bPass)
{
	UE_LOG(LogTemp, Display, TEXT("AIRTEST %s"), bPass ? TEXT("PASS") : TEXT("FAIL"));
	FPlatformMisc::RequestExitWithStatus(false, bPass ? 0 : 1);
}

void UAirburstTestSubsystem::Tick(float DeltaTime)
{
	if (M_Start == 0) M_Start = FPlatformTime::Seconds();
	const double Age = FPlatformTime::Seconds() - M_Start;
	if (Age > 100) return Finish(false);
	if (Age < 4 || (not M_Controller.IsValid() && not FGrenadeTestHelpers::TryStartGame(*GetWorld(), M_Controller))) return;
	FGrenadeTestHelpers::KeepGameRunning(*GetWorld(), M_Controller.Get());
	const float Now = GetWorld()->TimeSeconds;
	if (M_Spawn < 0)
	{
		M_Spawn = Now;
		return SpawnUnits();
	}
	if (Now-M_Spawn < 3) return;
	if (M_Cast < 0)
	{
		M_Cast = Now;
		return CastVolleys();
	}
	const float Time = Now - M_Cast;
	if (M_Camera.IsValid() && M_Texture.IsValid() && ((Time>.65f && not bM_Arc) || (Time>1.36f && not bM_Flash)))
	{
		FGrenadeTestHelpers::SaveCapture(*GetWorld(), *M_Texture, FPaths::ProjectSavedDir()/TEXT("Airburst"),
			bM_Arc ? TEXT("burst.png") : TEXT("arc.png"));
		bM_Flash = bM_Arc;
		bM_Arc = true;
	}
	if (Time>1.41f && not bM_Checked)
	{
		bM_Checked = true;
		TArray<FVector> Points;
		for (TActorIterator<AAirburstFragFlight> It(GetWorld()); It; ++It)
		{
			bM_Ok &= It->HasBurst() && FMath::IsNearlyEqual(It->GetBurstPoint().Z-It->GetFootprint().Z,240.,.01);
			Points.Add(It->GetFootprint());
		}
		UE_LOG(LogTemp, Display, TEXT("AIRTEST bursts=%d"), Points.Num());
		bM_Ok &= Points.Num()==21;
		for (const FVector& Point : Points)
		{
			const auto Neighbours = Points.FilterByPredicate([Point](const FVector& Other)
			{
				const double Distance = FVector::Dist2D(Point, Other);
				return Distance >= 399.99 && Distance <= 600.01;
			});
			bM_Ok &= Neighbours.Num()==2;
		}
	}
	if (Time>2.6f)
	{
		const int32 Remaining = M_Target.IsValid() ? FGrenadeTestHelpers::GetLivingSoldierCount(*M_Target) : 0;
		UE_LOG(LogTemp, Display, TEXT("AIRTEST living=%d -> %d"), M_Living, Remaining);
		Finish(bM_Ok && Remaining<M_Living);
	}
}
#else
bool UAirburstTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UAirburstTestSubsystem::Tick(float DeltaTime) {}
#endif
