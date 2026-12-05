// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

// Editor-only authoring of the Radix Fuel Injection exhaust looks (Docs/Units/FieldKit_RadixFuelInjection.md).
// The vehicles' shared exhaust systems (NS_ExhaustTank, NS_ExhaustTank_Single) are never edited: each look is a NEW
// copy of one of them, changed by a JSON spec, so the copy keeps the PlayRate user parameter the chassis anim drives.
//   RTS.FieldKit.RadixFuelExhaust.Dump <system>      logs emitters, renderers, constants, curves and user parameters
//   RTS.FieldKit.RadixFuelExhaust.Build <spec.json>  (re)builds every target system of the spec and saves it
// Spec: {"systems":[{"source":..,"target":..,"set":[{"name":"InitializeParticle.Color","value":[r,g,b,a]}],
//   "scale":[{"name":"SpawnRate.SpawnRate","factor":1.5}],"tint_color_curves":[r,g,b,a],"material":<path>,
//   "add_emitters":[{"system":..,"emitter":..,"name":..}]}]}. A constant name matches the end of
//   "Constants.<Emitter>.<Module>.<Input>" on every emitter. Run it headless while no other editor has the targets open.

#if WITH_EDITOR

#include "CoreMinimal.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "FileHelpers.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "NiagaraDataInterfaceColorCurve.h"
#include "NiagaraDataInterfaceCurve.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRadixFuelExhaust, Log, All);

namespace RadixFuelExhaustAuthoring
{
	const TCHAR* const ConstantsPrefix = TEXT("Constants.");
	constexpr int32 ColorComponentCount = 4;

	FString DescribeValue(const FNiagaraParameterStore& Store, const FNiagaraVariable& Parameter)
	{
		const FNiagaraTypeDefinition& Type = Parameter.GetType();
		if (Type == FNiagaraTypeDefinition::GetFloatDef())
		{
			return FString::SanitizeFloat(Store.GetParameterValue<float>(Parameter));
		}
		if (Type == FNiagaraTypeDefinition::GetVec2Def())
		{
			return Store.GetParameterValue<FVector2f>(Parameter).ToString();
		}
		if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
		{
			return Store.GetParameterValue<FVector3f>(Parameter).ToString();
		}
		if (Type == FNiagaraTypeDefinition::GetVec4Def())
		{
			return Store.GetParameterValue<FVector4f>(Parameter).ToString();
		}
		if (Type == FNiagaraTypeDefinition::GetColorDef())
		{
			return Store.GetParameterValue<FLinearColor>(Parameter).ToString();
		}
		if (Type == FNiagaraTypeDefinition::GetIntDef() || Type.IsEnum())
		{
			return FString::FromInt(Store.GetParameterValue<int32>(Parameter));
		}
		if (Type == FNiagaraTypeDefinition::GetBoolDef())
		{
			return Store.GetParameterValue<FNiagaraBool>(Parameter).GetValue() ? TEXT("true") : TEXT("false");
		}
		return TEXT("?");
	}

	void DumpScriptConstants(const FString& EmitterName, const UNiagaraScript& Script)
	{
		TArray<FNiagaraVariable> Parameters;
		Script.RapidIterationParameters.GetParameters(Parameters);
		for (const FNiagaraVariable& Parameter : Parameters)
		{
			if (Parameter.IsDataInterface())
			{
				continue;
			}
			UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX constant emitter=%s script=%s name=%s type=%s value=%s"),
			       *EmitterName, *Script.GetName(), *Parameter.GetName().ToString(),
			       *Parameter.GetType().GetName(), *DescribeValue(Script.RapidIterationParameters, Parameter));
		}
	}

	void DumpEmitter(FNiagaraEmitterHandle& Handle)
	{
		FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
		if (EmitterData == nullptr)
		{
			return;
		}
		const FString EmitterName = Handle.GetName().ToString();
		UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX emitter=%s sim_target=%d local_space=%d"),
		       *EmitterName, static_cast<int32>(EmitterData->SimTarget), EmitterData->bLocalSpace ? 1 : 0);
		for (const UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers())
		{
			const UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer);
			UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX renderer emitter=%s class=%s material=%s"),
			       *EmitterName, *GetNameSafe(Renderer ? Renderer->GetClass() : nullptr),
			       Sprite != nullptr ? *GetPathNameSafe(Sprite->Material) : TEXT("-"));
		}
		TArray<UNiagaraScript*> Scripts;
		EmitterData->GetScripts(Scripts, false);
		for (const UNiagaraScript* Script : Scripts)
		{
			if (Script != nullptr)
			{
				DumpScriptConstants(EmitterName, *Script);
			}
		}
	}

	void DumpCurvesAndUserParameters(UNiagaraSystem& System)
	{
		TArray<UObject*> Objects;
		GetObjectsWithOuter(&System, Objects, true);
		for (const UObject* Object : Objects)
		{
			if (const UNiagaraDataInterfaceColorCurve* ColorCurve = Cast<UNiagaraDataInterfaceColorCurve>(Object))
			{
				UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX color_curve %s keys r=%d first=(%f,%f,%f,%f)"),
				       *ColorCurve->GetPathName(), ColorCurve->RedCurve.GetNumKeys(),
				       ColorCurve->RedCurve.Eval(0.f), ColorCurve->GreenCurve.Eval(0.f), ColorCurve->BlueCurve.Eval(0.f),
				       ColorCurve->AlphaCurve.Eval(0.f));
			}
			if (const UNiagaraDataInterfaceCurve* FloatCurve = Cast<UNiagaraDataInterfaceCurve>(Object))
			{
				UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX float_curve %s keys=%d start=%f end=%f"),
				       *FloatCurve->GetPathName(), FloatCurve->Curve.GetNumKeys(), FloatCurve->Curve.Eval(0.f),
				       FloatCurve->Curve.Eval(1.f));
			}
		}
		TArray<FNiagaraVariable> UserParameters;
		System.GetExposedParameters().GetParameters(UserParameters);
		for (const FNiagaraVariable& Parameter : UserParameters)
		{
			UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX user_parameter %s type=%s"),
			       *Parameter.GetName().ToString(), *Parameter.GetType().GetName());
		}
	}

	void DumpSystem(const TArray<FString>& Args)
	{
		UNiagaraSystem* System = Args.Num() > 0 ? LoadObject<UNiagaraSystem>(nullptr, *Args[0]) : nullptr;
		if (System == nullptr)
		{
			UE_LOG(LogRTSRadixFuelExhaust, Error, TEXT("RTS_RADIXFUEL_VFX RESULT FAIL dump: no system"));
			return;
		}
		System->WaitForCompilationComplete();
		UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX dump %s emitters=%d"), *System->GetPathName(),
		       System->GetEmitterHandles().Num());
		for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			DumpEmitter(Handle);
		}
		DumpCurvesAndUserParameters(*System);
		UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX RESULT DUMPED"));
	}

	UNiagaraSystem* CopySystem(const FString& SourcePath, const FString& TargetPath)
	{
		UNiagaraSystem* SourceSystem = LoadObject<UNiagaraSystem>(nullptr, *SourcePath);
		if (SourceSystem == nullptr)
		{
			return nullptr;
		}
		SourceSystem->WaitForCompilationComplete();
		const FString AssetName = FPackageName::GetShortName(TargetPath);
		UPackage* Package = CreatePackage(*TargetPath);
		Package->FullyLoad();
		if (UObject* Existing = StaticFindObject(UObject::StaticClass(), Package, *AssetName))
		{
			// A rebuild replaces the copy: the old one leaves the package and is left to the garbage collector.
			Existing->ClearFlags(RF_Public | RF_Standalone);
			Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			Existing->MarkAsGarbage();
		}
		UNiagaraSystem* NewSystem = DuplicateObject<UNiagaraSystem>(SourceSystem, Package, FName(*AssetName));
		NewSystem->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(NewSystem);
		return NewSystem;
	}

	bool ReadNumbers(const TSharedPtr<FJsonObject>& Object, const FString& Field, TArray<float>& OutNumbers)
	{
		OutNumbers.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (not Object->TryGetArrayField(Field, Values))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			OutNumbers.Add(static_cast<float>(Value->AsNumber()));
		}
		return true;
	}

	/** @return True when the parameter could take the numbers (its type's component count matches). */
	bool WriteNumbers(FNiagaraParameterStore& Store, const FNiagaraVariable& Parameter, const TArray<float>& Numbers)
	{
		const FNiagaraTypeDefinition& Type = Parameter.GetType();
		if (Type == FNiagaraTypeDefinition::GetFloatDef() && Numbers.Num() == 1)
		{
			Store.SetParameterValue(Numbers[0], Parameter);
			return true;
		}
		if (Type == FNiagaraTypeDefinition::GetVec2Def() && Numbers.Num() == 2)
		{
			Store.SetParameterValue(FVector2f(Numbers[0], Numbers[1]), Parameter);
			return true;
		}
		if (Type == FNiagaraTypeDefinition::GetVec3Def() && Numbers.Num() == 3)
		{
			Store.SetParameterValue(FVector3f(Numbers[0], Numbers[1], Numbers[2]), Parameter);
			return true;
		}
		if (Type == FNiagaraTypeDefinition::GetColorDef() && Numbers.Num() == ColorComponentCount)
		{
			Store.SetParameterValue(FLinearColor(Numbers[0], Numbers[1], Numbers[2], Numbers[3]), Parameter);
			return true;
		}
		if (Type == FNiagaraTypeDefinition::GetVec4Def() && Numbers.Num() == ColorComponentCount)
		{
			Store.SetParameterValue(FVector4f(Numbers[0], Numbers[1], Numbers[2], Numbers[3]), Parameter);
			return true;
		}
		return false;
	}

	/** @return The numbers of the parameter scaled by Factor; empty for a type that cannot be scaled. */
	TArray<float> ScaleNumbers(const FNiagaraParameterStore& Store, const FNiagaraVariable& Parameter, const float Factor)
	{
		const FNiagaraTypeDefinition& Type = Parameter.GetType();
		if (Type == FNiagaraTypeDefinition::GetFloatDef())
		{
			return {Store.GetParameterValue<float>(Parameter) * Factor};
		}
		if (Type == FNiagaraTypeDefinition::GetVec2Def())
		{
			const FVector2f Value = Store.GetParameterValue<FVector2f>(Parameter) * Factor;
			return {Value.X, Value.Y};
		}
		if (Type == FNiagaraTypeDefinition::GetVec3Def())
		{
			const FVector3f Value = Store.GetParameterValue<FVector3f>(Parameter) * Factor;
			return {Value.X, Value.Y, Value.Z};
		}
		return {};
	}

	TArray<UNiagaraScript*> GetAllEmitterScripts(UNiagaraSystem& System)
	{
		TArray<UNiagaraScript*> AllScripts;
		for (FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
			if (EmitterData == nullptr)
			{
				continue;
			}
			TArray<UNiagaraScript*> Scripts;
			EmitterData->GetScripts(Scripts, false);
			AllScripts.Append(Scripts);
		}
		return AllScripts;
	}

	/** @return How many constants (over all emitters and scripts) the operation wrote. */
	int32 ApplyConstantOperation(UNiagaraSystem& System, const FString& NameSuffix, const TArray<float>* SetNumbers,
	                             const float ScaleFactor)
	{
		int32 WrittenCount = 0;
		for (UNiagaraScript* Script : GetAllEmitterScripts(System))
		{
			if (Script == nullptr)
			{
				continue;
			}
			TArray<FNiagaraVariable> Parameters;
			Script->RapidIterationParameters.GetParameters(Parameters);
			for (const FNiagaraVariable& Parameter : Parameters)
			{
				const FString Name = Parameter.GetName().ToString();
				if (not Name.StartsWith(ConstantsPrefix) || not Name.EndsWith(TEXT(".") + NameSuffix))
				{
					continue;
				}
				const TArray<float> Numbers = SetNumbers != nullptr
					                              ? *SetNumbers
					                              : ScaleNumbers(Script->RapidIterationParameters, Parameter, ScaleFactor);
				Script->Modify();
				WrittenCount += WriteNumbers(Script->RapidIterationParameters, Parameter, Numbers) ? 1 : 0;
			}
		}
		return WrittenCount;
	}

	int32 ApplyConstantOperations(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Spec)
	{
		int32 MissingCount = 0;
		const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
		if (Spec->TryGetArrayField(TEXT("set"), Entries))
		{
			for (const TSharedPtr<FJsonValue>& Entry : *Entries)
			{
				const TSharedPtr<FJsonObject> Operation = Entry->AsObject();
				TArray<float> Numbers;
				ReadNumbers(Operation, TEXT("value"), Numbers);
				const FString Name = Operation->GetStringField(TEXT("name"));
				const int32 Written = ApplyConstantOperation(System, Name, &Numbers, 1.f);
				UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX set %s written=%d"), *Name, Written);
				MissingCount += Written == 0;
			}
		}
		if (Spec->TryGetArrayField(TEXT("scale"), Entries))
		{
			for (const TSharedPtr<FJsonValue>& Entry : *Entries)
			{
				const TSharedPtr<FJsonObject> Operation = Entry->AsObject();
				const FString Name = Operation->GetStringField(TEXT("name"));
				const float Factor = static_cast<float>(Operation->GetNumberField(TEXT("factor")));
				const int32 Written = ApplyConstantOperation(System, Name, nullptr, Factor);
				UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX scale %s x%f written=%d"), *Name, Factor,
				       Written);
				MissingCount += Written == 0;
			}
		}
		return MissingCount;
	}

	void TintCurve(FRichCurve& Curve, const float Factor)
	{
		for (FRichCurveKey& Key : Curve.Keys)
		{
			Key.Value *= Factor;
		}
		Curve.AutoSetTangents();
	}

	int32 TintColorCurves(UNiagaraSystem& System, const TArray<float>& Tint)
	{
		if (Tint.Num() != ColorComponentCount)
		{
			return 0;
		}
		int32 TintedCount = 0;
		TArray<UObject*> Objects;
		GetObjectsWithOuter(&System, Objects, true);
		for (UObject* Object : Objects)
		{
			UNiagaraDataInterfaceColorCurve* ColorCurve = Cast<UNiagaraDataInterfaceColorCurve>(Object);
			if (ColorCurve == nullptr)
			{
				continue;
			}
			ColorCurve->Modify();
			TintCurve(ColorCurve->RedCurve, Tint[0]);
			TintCurve(ColorCurve->GreenCurve, Tint[1]);
			TintCurve(ColorCurve->BlueCurve, Tint[2]);
			TintCurve(ColorCurve->AlphaCurve, Tint[3]);
			// Rebuilds the lookup table the scripts sample.
			ColorCurve->PostEditChange();
			++TintedCount;
		}
		return TintedCount;
	}

	int32 SetSpriteMaterials(UNiagaraSystem& System, const FString& MaterialPath)
	{
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
		if (Material == nullptr)
		{
			UE_LOG(LogRTSRadixFuelExhaust, Error, TEXT("RTS_RADIXFUEL_VFX no material %s"), *MaterialPath);
			return 0;
		}
		int32 ChangedCount = 0;
		for (FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
			if (EmitterData == nullptr)
			{
				continue;
			}
			for (UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers())
			{
				UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer);
				if (Sprite == nullptr)
				{
					continue;
				}
				Sprite->Modify();
				Sprite->Material = Material;
				Sprite->PostEditChange();
				++ChangedCount;
			}
		}
		return ChangedCount;
	}

	FNiagaraEmitterHandle* FindEmitterHandle(UNiagaraSystem& System, const FString& EmitterName)
	{
		for (FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			if (Handle.GetName().ToString() == EmitterName)
			{
				return &Handle;
			}
		}
		return nullptr;
	}

	FNiagaraEmitterHandle* FindEmitterHandleById(UNiagaraSystem& System, const FGuid& HandleId)
	{
		for (FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			if (Handle.GetId() == HandleId)
			{
				return &Handle;
			}
		}
		return nullptr;
	}

	FName MakeUniqueEmitterName(UNiagaraSystem& System, const FString& BaseName)
	{
		FString Candidate = BaseName;
		for (int32 Suffix = 1; FindEmitterHandle(System, Candidate) != nullptr
		     || StaticFindObjectFast(nullptr, &System, FName(*Candidate)) != nullptr; ++Suffix)
		{
			Candidate = FString::Printf(TEXT("%s_%d"), *BaseName, Suffix);
		}
		return FName(*Candidate);
	}

	bool AddEmitterCopy(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Entry)
	{
		const FString SourcePath = Entry->GetStringField(TEXT("system"));
		const FString SourceEmitterName = Entry->GetStringField(TEXT("emitter"));
		const FString NewName = Entry->HasField(TEXT("name")) ? Entry->GetStringField(TEXT("name")) : SourceEmitterName;
		UNiagaraSystem* SourceSystem = LoadObject<UNiagaraSystem>(nullptr, *SourcePath);
		if (SourceSystem != nullptr)
		{
			SourceSystem->WaitForCompilationComplete();
		}
		FNiagaraEmitterHandle* SourceHandle = SourceSystem != nullptr
			                                      ? FindEmitterHandle(*SourceSystem, SourceEmitterName)
			                                      : nullptr;
		if (SourceHandle == nullptr || SourceHandle->GetInstance().Emitter == nullptr)
		{
			UE_LOG(LogRTSRadixFuelExhaust, Error, TEXT("RTS_RADIXFUEL_VFX no emitter %s in %s"), *SourceEmitterName,
			       *SourcePath);
			return false;
		}
		const FVersionedNiagaraEmitter SourceInstance = SourceHandle->GetInstance();
		// A staging copy with a name nothing in the system uses: AddEmitterToSystem names the new object after it.
		UNiagaraEmitter* StagingEmitter = DuplicateObject<UNiagaraEmitter>(
			SourceInstance.Emitter, GetTransientPackage(), MakeUniqueEmitterName(System, NewName));
		const FGuid NewHandleId = FNiagaraEditorUtilities::AddEmitterToSystem(System, *StagingEmitter,
		                                                                      SourceInstance.Version);
		FNiagaraEmitterHandle* NewHandle = FindEmitterHandleById(System, NewHandleId);
		if (NewHandle == nullptr || NewHandle->GetEmitterData() == nullptr)
		{
			return false;
		}
		// The transient staging copy must not stay referenced as a parent: it would not be saved.
		NewHandle->GetEmitterData()->RemoveParent();
		UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX added emitter %s from %s"), *NewName,
		       *SourcePath);
		return true;
	}

	int32 AddEmitters(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Spec)
	{
		int32 FailedCount = 0;
		const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
		if (not Spec->TryGetArrayField(TEXT("add_emitters"), Entries))
		{
			return 0;
		}
		for (const TSharedPtr<FJsonValue>& Entry : *Entries)
		{
			FailedCount += AddEmitterCopy(System, Entry->AsObject()) ? 0 : 1;
		}
		return FailedCount;
	}

	bool BuildOneSystem(const TSharedPtr<FJsonObject>& Spec)
	{
		const FString SourcePath = Spec->GetStringField(TEXT("source"));
		const FString TargetPath = Spec->GetStringField(TEXT("target"));
		UNiagaraSystem* System = CopySystem(SourcePath, TargetPath);
		if (System == nullptr)
		{
			UE_LOG(LogRTSRadixFuelExhaust, Error, TEXT("RTS_RADIXFUEL_VFX no source %s"), *SourcePath);
			return false;
		}
		System->Modify();
		int32 ProblemCount = ApplyConstantOperations(*System, Spec);
		TArray<float> Tint;
		if (ReadNumbers(Spec, TEXT("tint_color_curves"), Tint))
		{
			UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX tinted_color_curves=%d"),
			       TintColorCurves(*System, Tint));
		}
		FString MaterialPath;
		if (Spec->TryGetStringField(TEXT("material"), MaterialPath))
		{
			ProblemCount += SetSpriteMaterials(*System, MaterialPath) == 0;
		}
		ProblemCount += AddEmitters(*System, Spec);
		System->RequestCompile(true);
		System->WaitForCompilationComplete();
		System->MarkPackageDirty();
		const bool bIsSaved = UEditorLoadingAndSavingUtils::SavePackages({System->GetOutermost()}, false);
		UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX built %s problems=%d saved=%d emitters=%d"),
		       *TargetPath, ProblemCount, bIsSaved ? 1 : 0, System->GetEmitterHandles().Num());
		return ProblemCount == 0 && bIsSaved;
	}

	void BuildFromSpec(const TArray<FString>& Args)
	{
		FString SpecText;
		if (Args.Num() == 0 || not FFileHelper::LoadFileToString(SpecText, *Args[0]))
		{
			UE_LOG(LogRTSRadixFuelExhaust, Error, TEXT("RTS_RADIXFUEL_VFX RESULT FAIL cannot read spec"));
			return;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(SpecText);
		const TArray<TSharedPtr<FJsonValue>>* Systems = nullptr;
		if (not FJsonSerializer::Deserialize(Reader, Root) || not Root.IsValid()
			|| not Root->TryGetArrayField(TEXT("systems"), Systems))
		{
			UE_LOG(LogRTSRadixFuelExhaust, Error, TEXT("RTS_RADIXFUEL_VFX RESULT FAIL bad spec json"));
			return;
		}
		int32 FailedCount = 0;
		for (const TSharedPtr<FJsonValue>& SystemSpec : *Systems)
		{
			FailedCount += BuildOneSystem(SystemSpec->AsObject()) ? 0 : 1;
		}
		UE_LOG(LogRTSRadixFuelExhaust, Display, TEXT("RTS_RADIXFUEL_VFX RESULT %s systems=%d failed=%d"),
		       FailedCount == 0 ? TEXT("PASS") : TEXT("FAIL"), Systems->Num(), FailedCount);
	}

	FAutoConsoleCommand DumpCommand(
		TEXT("RTS.FieldKit.RadixFuelExhaust.Dump"),
		TEXT("Logs a Niagara system's emitters, renderers, constants, curves and user parameters. Args: <system path>."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&DumpSystem));

	FAutoConsoleCommand BuildCommand(
		TEXT("RTS.FieldKit.RadixFuelExhaust.Build"),
		TEXT("Builds the Radix Fuel Injection exhaust copies from a JSON spec and saves them. Args: <spec.json>."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&BuildFromSpec));
}

#endif // WITH_EDITOR
