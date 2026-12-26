#include "CoopBerlinAuthoring.h"

#if WITH_EDITOR
#include "../../Map/CoopBerlinBindings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SceneComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LandscapeProxy.h"
#include "EngineUtils.h"
#include "Misc/OutputDeviceNull.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

namespace CoopAuthoring
{
	struct FSlot
	{
		FProperty* Property = nullptr;
		void* Value = nullptr;
		UObject* Owner = nullptr;
	};

	FSlot Find(UObject* Target, const FString& Path)
	{
		FSlot Result;
		if (auto* Class = Cast<UClass>(Target))
		{
			Target = Class->GetDefaultObject();
		}
		if (not IsValid(Target))
		{
			return Result;
		}
		TArray<FString> Names;
		Path.ParseIntoArray(Names, TEXT("."));
		const UStruct* Scope = Target->GetClass();
		void* Container = Target;
		for (const FString& Name : Names)
		{
			Result.Property = Scope ? FindFProperty<FProperty>(Scope, *Name) : nullptr;
			if (not Result.Property)
			{
				return FSlot();
			}
			Result.Value = Result.Property->ContainerPtrToValuePtr<void>(Container);
			const auto* Struct = CastField<FStructProperty>(Result.Property);
			Scope = Struct ? Struct->Struct.Get() : nullptr;
			Container = Result.Value;
		}
		Result.Owner = Target;
		return Result;
	}
}
#endif

FString UCoopBerlinAuthoring::SetText(UObject* Target, const FString& Path, const FString& Text)
{
#if WITH_EDITOR
	const auto Slot = CoopAuthoring::Find(Target, Path);
	if (not Slot.Property)
	{
		return TEXT("no property ") + Path;
	}
	Slot.Owner->Modify();
	FStringOutputDevice Errors;
	const TCHAR* End = Slot.Property->ImportText_Direct(*Text, Slot.Value, Slot.Owner, PPF_None, &Errors);
	if (not End || not Errors.IsEmpty())
	{
		return FString::Printf(TEXT("import of %s failed: %s"), *Path, *Errors);
	}
	FPropertyChangedEvent Event(Slot.Property);
	Slot.Owner->PostEditChangeProperty(Event);
	Slot.Owner->MarkPackageDirty();
	return FString(End).TrimStartAndEnd().IsEmpty() ? FString() : TEXT("text left over: ") + FString(End).Left(80);
#else
	return TEXT("editor only");
#endif
}

FString UCoopBerlinAuthoring::GetText(UObject* Target, const FString& Path)
{
	FString Text;
#if WITH_EDITOR
	const auto Slot = CoopAuthoring::Find(Target, Path);
	if (Slot.Property)
	{
		Slot.Property->ExportTextItem_Direct(Text, Slot.Value, nullptr, Slot.Owner, PPF_None);
	}
#endif
	return Text;
}

UObject* UCoopBerlinAuthoring::AddInstanced(UObject* Owner, const FString& ArrayName, UClass* Class)
{
#if WITH_EDITOR
	const auto Slot = CoopAuthoring::Find(Owner, ArrayName);
	const auto* Array = CastField<FArrayProperty>(Slot.Property);
	const auto* Inner = Array ? CastField<FObjectPropertyBase>(Array->Inner) : nullptr;
	if (not Inner || not Class || not Class->IsChildOf(Inner->PropertyClass))
	{
		return nullptr;
	}
	Owner->Modify();
	// Under the defaults of a Blueprint the entry is the template of every placed copy, so a map must be able to name it.
	const EObjectFlags Flags = RF_Transactional | Owner->GetMaskedFlags(RF_PropagateToSubObjects);
	UObject* Entry = NewObject<UObject>(Owner, Class, NAME_None, Flags);
	FScriptArrayHelper Helper(Array, Slot.Value);
	const int32 Index = Helper.AddValue();
	Inner->SetObjectPropertyValue(Helper.GetRawPtr(Index), Entry);
	Owner->MarkPackageDirty();
	return Entry;
#else
	return nullptr;
#endif
}

USceneComponent* UCoopBerlinAuthoring::AddMarker(AActor* Owner, const TSubclassOf<USceneComponent> Class,
                                                 const FName Tag, const FTransform& World)
{
#if WITH_EDITOR
	if (not IsValid(Owner) || not Class)
	{
		return nullptr;
	}
	Owner->Modify();
	const FName Name = MakeUniqueObjectName(Owner, Class, Tag);
	auto* Marker = NewObject<USceneComponent>(Owner, Class, Name, RF_Transactional);
	Marker->CreationMethod = EComponentCreationMethod::Instance;
	Marker->ComponentTags.Add(Tag);
	if (Owner->GetRootComponent())
	{
		Marker->SetupAttachment(Owner->GetRootComponent());
	}
	else
	{
		Owner->SetRootComponent(Marker);
	}
	Owner->AddInstanceComponent(Marker);
	Marker->OnComponentCreated();
	Marker->RegisterComponent();
	Marker->SetWorldTransform(World);
	Owner->MarkPackageDirty();
	return Marker;
#else
	return nullptr;
#endif
}

UClass* UCoopBerlinAuthoring::MakeBlueprint(const FString& PackagePath, UClass* Parent)
{
#if WITH_EDITOR
	const FString Name = FPackageName::GetShortName(PackagePath);
	if (FPackageName::DoesPackageExist(PackagePath))
	{
		return LoadObject<UClass>(nullptr, *FString::Printf(TEXT("%s.%s_C"), *PackagePath, *Name));
	}
	UPackage* Package = CreatePackage(*PackagePath);
	if (not Package || not Parent)
	{
		return nullptr;
	}
	auto* Blueprint = FKismetEditorUtilities::CreateBlueprint(Parent, Package, *Name, BPTYPE_Normal,
		UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	if (not Blueprint)
	{
		return nullptr;
	}
	FAssetRegistryModule::AssetCreated(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	Package->MarkPackageDirty();
	return Blueprint->GeneratedClass;
#else
	return nullptr;
#endif
}

float UCoopBerlinAuthoring::GroundHeight(const UObject* Context, const FVector2D Point, bool& bFound)
{
	bFound = false;
#if WITH_EDITOR
	const UWorld* World = GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull);
	if (not World)
	{
		return 0.f;
	}
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		const TOptional<float> Height = It->GetHeightAtLocation(FVector(Point, 0.), EHeightfieldSource::Editor);
		if (Height.IsSet())
		{
			bFound = true;
			return Height.GetValue();
		}
	}
#endif
	return 0.f;
}

FString UCoopBerlinAuthoring::GateProblem(const UObject* Context, FString& OutDigest)
{
#if WITH_EDITOR
	UWorld* World = GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull);
	if (not World)
	{
		return TEXT("no world");
	}
	FCoopBerlinGate Gate;
	constexpr int32 MaxPolls = 20000;
	for (int32 Poll = 0; Poll < MaxPolls && Gate.Error.IsEmpty(); ++Poll)
	{
		if (Gate.Poll(*World))
		{
			OutDigest = Gate.Digest;
			return FString();
		}
		FlushAsyncLoading();
	}
	return Gate.Error.IsEmpty() ? TEXT("still loading") : Gate.Error;
#else
	return TEXT("editor only");
#endif
}
