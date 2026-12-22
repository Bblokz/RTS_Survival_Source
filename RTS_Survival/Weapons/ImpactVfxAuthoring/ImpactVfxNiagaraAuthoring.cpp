// Copyright (C) Bas Blokzijl - All rights reserved.

// Editor-only authoring step for impact Niagara systems that are composed from layers of existing explosion systems
// (the howitzer impacts in ImpactSfxVfx/5Artillery/Howitzer). The console command
// RTS.ImpactVfx.BuildFromRecipe <recipe.json> builds every system the recipe lists and saves it:
// - "target": the system to (re)create, as a copy of "base";
// - "add": emitters copied in from other systems ({"from", "emitter", "name"}), without a parent link to them;
// - "rename" / "disable": emitter names to change / emitters to switch off (they are not cooked);
// - "spawn_scale": per emitter spawn count scale, written as a scalability override for every platform;
// - "materials": renderer materials to replace ({"/Game/Old.Old": "/Game/New.New"});
// - "user": user parameter values (number, bool, or a 3 / 4 number array for vectors and colours).
// - "stateless": stateless (lightweight) emitters copied from a system that has one ({"from", "emitter", "name"}),
//   then set up by reflection: "emitter_properties", "modules" ({"<Module>": {"<property>": text}}, the
//   module named after its class without "NiagaraStatelessModule_"), "renderer" (first renderer's properties) and
//   "sprite_scale_parameter" (a Vector2 user parameter the size curve is multiplied by; see ImpactVfxSpriteScale.h).
//   Every value is Unreal import text; make_recipe.py writes them from compact layer specs.
// Every Collision module of every emitter is disabled: impacts never collide.
// Recipes live in Source/Tools/ImpactVfx. Run it in a headless editor (see Tools/ImpactVfx/build_systems.sh) while
// the user's editor does not have the target packages loaded.

#if WITH_EDITOR

#include "CoreMinimal.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraEffectType.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraParameterBinding.h"
#include "NiagaraRibbonRendererProperties.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSImpactVfxAuthoring, Log, All);

namespace ImpactVfxNiagaraAuthoring
{
	const TCHAR* const CollisionModuleFolder = TEXT("/Modules/Collision/");
	const TCHAR* const UserNamespacePrefix = TEXT("User.");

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

	FString GetUserParameterShortName(const FNiagaraVariable& Parameter)
	{
		FString Name = Parameter.GetName().ToString();
		Name.RemoveFromStart(UserNamespacePrefix);
		return Name;
	}

	const FNiagaraVariable* FindUserParameter(const TArray<FNiagaraVariable>& Parameters, const FString& ShortName)
	{
		return Parameters.FindByPredicate([&ShortName](const FNiagaraVariable& Parameter)
		{
			return GetUserParameterShortName(Parameter) == ShortName;
		});
	}

	/** Emitters copied from another system read that system's user parameters; adds the ones the target lacks. */
	void CopyMissingUserParameters(const UNiagaraSystem& SourceSystem, UNiagaraSystem& TargetSystem)
	{
		const FNiagaraUserRedirectionParameterStore& SourceStore = SourceSystem.GetExposedParameters();
		FNiagaraUserRedirectionParameterStore& TargetStore = TargetSystem.GetExposedParameters();
		TArray<FNiagaraVariable> SourceParameters;
		SourceStore.GetParameters(SourceParameters);
		TArray<FNiagaraVariable> TargetParameters;
		TargetStore.GetParameters(TargetParameters);
		for (const FNiagaraVariable& SourceParameter : SourceParameters)
		{
			if (FindUserParameter(TargetParameters, GetUserParameterShortName(SourceParameter)) != nullptr)
			{
				continue;
			}
			TargetStore.AddParameter(SourceParameter, true);
			if (SourceParameter.IsDataInterface())
			{
				UNiagaraDataInterface* const SourceInterface = SourceStore.GetDataInterface(SourceParameter);
				if (SourceInterface != nullptr)
				{
					TargetStore.SetDataInterface(DuplicateObject(SourceInterface, &TargetSystem), SourceParameter);
				}
				continue;
			}
			const uint8* const SourceData = SourceStore.GetParameterData(SourceParameter);
			if (SourceData != nullptr)
			{
				TargetStore.SetParameterData(SourceData, SourceParameter);
			}
		}
	}

	UNiagaraSystem* CreateSystemFromBase(const FString& TargetPackageName, UNiagaraSystem& BaseSystem)
	{
		const FString AssetName = FPackageName::GetShortName(TargetPackageName);
		UPackage* const Package = CreatePackage(*TargetPackageName);
		Package->FullyLoad();
		if (UObject* const Existing = StaticFindObject(UObject::StaticClass(), Package, *AssetName))
		{
			// A rebuild replaces the system: the old one is moved out of the package and left to the garbage collector.
			Existing->ClearFlags(RF_Public | RF_Standalone);
			Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			Existing->MarkAsGarbage();
		}
		UNiagaraSystem* const NewSystem = DuplicateObject<UNiagaraSystem>(&BaseSystem, Package, FName(*AssetName));
		NewSystem->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(NewSystem);
		return NewSystem;
	}

	bool AddEmitterFromSystem(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& AddEntry)
	{
		const FString SourcePath = AddEntry->GetStringField(TEXT("from"));
		const FString SourceEmitterName = AddEntry->GetStringField(TEXT("emitter"));
		const FString NewName = AddEntry->HasField(TEXT("name")) ? AddEntry->GetStringField(TEXT("name")) : SourceEmitterName;
		UNiagaraSystem* const SourceSystem = LoadObject<UNiagaraSystem>(nullptr, *SourcePath);
		if (SourceSystem != nullptr)
		{
			// A freshly loaded system may still be compiling; its emitters are copied only once that is done.
			SourceSystem->WaitForCompilationComplete();
		}
		FNiagaraEmitterHandle* const SourceHandle = SourceSystem != nullptr
			                                            ? FindEmitterHandle(*SourceSystem, SourceEmitterName)
			                                            : nullptr;
		if (SourceHandle == nullptr || SourceHandle->GetInstance().Emitter == nullptr)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING no emitter %s in %s"),
			       *SourceEmitterName, *SourcePath);
			return false;
		}
		const FVersionedNiagaraEmitter SourceInstance = SourceHandle->GetInstance();
		// The copy is created as an object named after the emitter it is made from, and an object of that name
		// already in the system is overwritten (emitter object names need not match their handle names). A staging
		// copy carries a name no handle or object in the system uses.
		const FName UniqueName = MakeUniqueEmitterName(System, NewName);
		UNiagaraEmitter* const StagingEmitter = DuplicateObject<UNiagaraEmitter>(
			SourceInstance.Emitter, GetTransientPackage(), UniqueName);
		const FGuid NewHandleId = FNiagaraEditorUtilities::AddEmitterToSystem(
			System, *StagingEmitter, SourceInstance.Version);
		FNiagaraEmitterHandle* const NewHandle = FindEmitterHandleById(System, NewHandleId);
		if (NewHandle == nullptr || NewHandle->GetEmitterData() == nullptr)
		{
			return false;
		}
		// The staging copy must not stay referenced as a parent: it is transient and would not be saved.
		NewHandle->GetEmitterData()->RemoveParent();
		CopyMissingUserParameters(*SourceSystem, System);
		System.WaitForCompilationComplete();
		UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_AUTHORING added %s from %s:%s"), *NewName,
		       *FPackageName::GetShortName(SourcePath), *SourceEmitterName);
		return true;
	}

	const TCHAR* const StatelessModuleClassPrefix = TEXT("NiagaraStatelessModule_");

	/** Sets one property from Unreal import text and runs the owner's edit hook (stateless distributions build their
	 * runtime values and curve lookup tables there). */
	bool ImportPropertyText(UObject& Object, const FString& PropertyName, const FString& Text, const FString& Context)
	{
		FProperty* const Property = Object.GetClass()->FindPropertyByName(FName(*PropertyName));
		if (Property == nullptr)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING %s: no property %s on %s"), *Context,
			       *PropertyName, *Object.GetClass()->GetName());
			return false;
		}
		Object.Modify();
		void* const ValuePtr = Property->ContainerPtrToValuePtr<void>(&Object);
		const TCHAR* const ImportEnd = Property->ImportText_Direct(*Text, ValuePtr, &Object, PPF_None);
		if (ImportEnd == nullptr)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING %s: cannot import %s = %s"), *Context,
			       *PropertyName, *Text);
			return false;
		}
		FPropertyChangedEvent ChangedEvent(Property, EPropertyChangeType::ValueSet);
		ChangedEvent.MemberProperty = Property;
		Object.PostEditChangeProperty(ChangedEvent);
		return true;
	}

	int32 ImportPropertyMap(UObject& Object, const TSharedPtr<FJsonObject>& Properties, const FString& Context)
	{
		int32 FailedCount = 0;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : Properties->Values)
		{
			FailedCount += ImportPropertyText(Object, Entry.Key, Entry.Value->AsString(), Context) ? 0 : 1;
		}
		return FailedCount;
	}

	/** Reads an instanced object array (Modules, RendererProperties) of a stateless emitter by reflection. */
	TArray<UObject*> GetObjectArray(UObject& Owner, const FName ArrayName)
	{
		TArray<UObject*> Objects;
		const FArrayProperty* const ArrayProperty = CastField<FArrayProperty>(Owner.GetClass()->FindPropertyByName(ArrayName));
		const FObjectPropertyBase* const InnerProperty = ArrayProperty != nullptr
			                                                 ? CastField<FObjectPropertyBase>(ArrayProperty->Inner)
			                                                 : nullptr;
		if (InnerProperty == nullptr)
		{
			return Objects;
		}
		FScriptArrayHelper ArrayHelper(ArrayProperty, ArrayProperty->ContainerPtrToValuePtr<void>(&Owner));
		for (int32 Index = 0; Index < ArrayHelper.Num(); ++Index)
		{
			Objects.Add(InnerProperty->GetObjectPropertyValue(ArrayHelper.GetRawPtr(Index)));
		}
		return Objects;
	}

	UObject* FindStatelessModule(UObject& StatelessEmitter, const FString& ModuleName)
	{
		const FString ClassName = StatelessModuleClassPrefix + ModuleName;
		for (UObject* const Module : GetObjectArray(StatelessEmitter, TEXT("Modules")))
		{
			if (Module != nullptr && Module->GetClass()->GetName() == ClassName)
			{
				return Module;
			}
		}
		return nullptr;
	}

	int32 ApplyStatelessModules(UObject& StatelessEmitter, const TSharedPtr<FJsonObject>& Entry, const FString& Context)
	{
		const TSharedPtr<FJsonObject>* Modules = nullptr;
		if (not Entry->TryGetObjectField(TEXT("modules"), Modules))
		{
			return 0;
		}
		int32 FailedCount = 0;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& ModuleEntry : (*Modules)->Values)
		{
			UObject* const Module = FindStatelessModule(StatelessEmitter, ModuleEntry.Key);
			if (Module == nullptr)
			{
				UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING %s: no stateless module %s"), *Context,
				       *ModuleEntry.Key);
				++FailedCount;
				continue;
			}
			FailedCount += ImportPropertyMap(*Module, ModuleEntry.Value->AsObject(), Context + TEXT(".") + ModuleEntry.Key);
		}
		return FailedCount;
	}

	int32 ApplyStatelessRenderer(UObject& StatelessEmitter, const TSharedPtr<FJsonObject>& Entry, const FString& Context)
	{
		const TSharedPtr<FJsonObject>* RendererValues = nullptr;
		if (not Entry->TryGetObjectField(TEXT("renderer"), RendererValues))
		{
			return 0;
		}
		const TArray<UObject*> Renderers = GetObjectArray(StatelessEmitter, TEXT("RendererProperties"));
		if (Renderers.IsEmpty() || Renderers[0] == nullptr)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING %s: no renderer"), *Context);
			return 1;
		}
		return ImportPropertyMap(*Renderers[0], *RendererValues, Context + TEXT(".renderer"));
	}

	/** Sprite sizes do not follow the component scale (only positions do); the size curve is multiplied by a user
	 * parameter the impact pool sets to the weapon's ImpactScale (ImpactVfxSpriteScale.h). */
	bool BindSpriteScaleParameter(UNiagaraSystem& System, UObject& StatelessEmitter, const FString& ParameterName,
	                              const FString& Context)
	{
		UObject* const Module = FindStatelessModule(StatelessEmitter, TEXT("ScaleSpriteSize"));
		const FStructProperty* const BindingProperty = Module != nullptr
			                                               ? CastField<FStructProperty>(Module->GetClass()->FindPropertyByName(TEXT("ScaleCurveRange")))
			                                               : nullptr;
		if (BindingProperty == nullptr || not BindingProperty->Struct->IsChildOf(FNiagaraParameterBinding::StaticStruct()))
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING %s: no ScaleSpriteSize.ScaleCurveRange"),
			       *Context);
			return false;
		}
		const FNiagaraVariableBase UserVariable(FNiagaraTypeDefinition::GetVec2Def(),
		                                        FName(*(UserNamespacePrefix + ParameterName)));
		Module->Modify();
		FNiagaraParameterBinding* const Binding = BindingProperty->ContainerPtrToValuePtr<FNiagaraParameterBinding>(Module);
		Binding->ResolvedParameter = UserVariable;
		Binding->AliasedParameter = UserVariable;
		Module->PostEditChange();

		FNiagaraUserRedirectionParameterStore& Store = System.GetExposedParameters();
		TArray<FNiagaraVariable> Parameters;
		Store.GetParameters(Parameters);
		if (FindUserParameter(Parameters, ParameterName) == nullptr)
		{
			FNiagaraVariable NewParameter(UserVariable);
			NewParameter.SetValue(FVector2f::One());
			Store.AddParameter(NewParameter, true);
			Store.SetParameterValue(FVector2f::One(), NewParameter);
		}
		return true;
	}

	/** Copies a stateless emitter in from another system and sets it up; see the "stateless" recipe key. */
	bool AddStatelessEmitter(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Entry)
	{
		const FString SourcePath = Entry->GetStringField(TEXT("from"));
		const FString SourceEmitterName = Entry->GetStringField(TEXT("emitter"));
		const FString NewName = Entry->GetStringField(TEXT("name"));
		UNiagaraSystem* const SourceSystem = LoadObject<UNiagaraSystem>(nullptr, *SourcePath);
		if (SourceSystem != nullptr)
		{
			SourceSystem->WaitForCompilationComplete();
		}
		const FNiagaraEmitterHandle* const SourceHandle = SourceSystem != nullptr
			                                                  ? FindEmitterHandle(*SourceSystem, SourceEmitterName)
			                                                  : nullptr;
		if (SourceHandle == nullptr || SourceHandle->GetStatelessEmitter() == nullptr)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING no stateless emitter %s in %s"),
			       *SourceEmitterName, *SourcePath);
			return false;
		}
		const FNiagaraEmitterHandle NewHandle = System.DuplicateEmitterHandle(*SourceHandle, MakeUniqueEmitterName(System, NewName));
		// UNiagaraStatelessEmitter is only forward declared here; it derives from UObject alone.
		UObject* const StatelessEmitter = reinterpret_cast<UObject*>(NewHandle.GetStatelessEmitter());
		if (StatelessEmitter == nullptr)
		{
			return false;
		}
		const FString Context = TEXT("stateless ") + NewName;
		int32 FailedCount = 0;
		const TSharedPtr<FJsonObject>* EmitterValues = nullptr;
		if (Entry->TryGetObjectField(TEXT("emitter_properties"), EmitterValues))
		{
			FailedCount += ImportPropertyMap(*StatelessEmitter, *EmitterValues, Context);
		}
		FailedCount += ApplyStatelessModules(*StatelessEmitter, Entry, Context);
		FailedCount += ApplyStatelessRenderer(*StatelessEmitter, Entry, Context);
		FString SpriteScaleParameter;
		if (Entry->TryGetStringField(TEXT("sprite_scale_parameter"), SpriteScaleParameter))
		{
			FailedCount += BindSpriteScaleParameter(System, *StatelessEmitter, SpriteScaleParameter, Context) ? 0 : 1;
		}
		StatelessEmitter->PostEditChange();
		UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_AUTHORING added stateless %s from %s:%s failed=%d"),
		       *NewHandle.GetName().ToString(), *FPackageName::GetShortName(SourcePath), *SourceEmitterName, FailedCount);
		return FailedCount == 0;
	}

	void RenameEmitters(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Recipe)
	{
		const TSharedPtr<FJsonObject>* Renames = nullptr;
		if (not Recipe->TryGetObjectField(TEXT("rename"), Renames))
		{
			return;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Rename : (*Renames)->Values)
		{
			FNiagaraEmitterHandle* const Handle = FindEmitterHandle(System, Rename.Key);
			if (Handle == nullptr)
			{
				UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING rename: no emitter %s"), *Rename.Key);
				continue;
			}
			Handle->SetName(FName(*Rename.Value->AsString()), System);
		}
	}

	void DisableEmitters(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Recipe)
	{
		const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
		if (not Recipe->TryGetArrayField(TEXT("disable"), Names))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& Name : *Names)
		{
			FNiagaraEmitterHandle* const Handle = FindEmitterHandle(System, Name->AsString());
			if (Handle == nullptr)
			{
				UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING disable: no emitter %s"),
				       *Name->AsString());
				continue;
			}
			Handle->SetIsEnabled(false, System, false);
		}
	}

	void SetSpawnCountScale(FVersionedNiagaraEmitterData& EmitterData, const float SpawnCountScale)
	{
		// A platform set left at its default covers every platform and quality level.
		EmitterData.ScalabilityOverrides.Overrides.Reset();
		FNiagaraEmitterScalabilityOverride& Override = EmitterData.ScalabilityOverrides.Overrides.AddDefaulted_GetRef();
		Override.bOverrideSpawnCountScale = true;
		Override.bScaleSpawnCount = true;
		Override.SpawnCountScale = SpawnCountScale;
	}

	void ApplySpawnCountScales(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Recipe)
	{
		const TSharedPtr<FJsonObject>* Scales = nullptr;
		if (not Recipe->TryGetObjectField(TEXT("spawn_scale"), Scales))
		{
			return;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Scale : (*Scales)->Values)
		{
			FNiagaraEmitterHandle* const Handle = FindEmitterHandle(System, Scale.Key);
			if (Handle == nullptr || Handle->GetEmitterData() == nullptr)
			{
				UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING spawn_scale: no emitter %s"),
				       *Scale.Key);
				continue;
			}
			SetSpawnCountScale(*Handle->GetEmitterData(), static_cast<float>(Scale.Value->AsNumber()));
		}
	}

	bool ReplaceMaterial(TObjectPtr<UMaterialInterface>& Material, const TMap<FString, UMaterialInterface*>& Replacements)
	{
		if (Material == nullptr)
		{
			return false;
		}
		UMaterialInterface* const* const Replacement = Replacements.Find(Material->GetPathName());
		if (Replacement == nullptr)
		{
			return false;
		}
		Material = *Replacement;
		return true;
	}

	int32 ReplaceRendererMaterials(UNiagaraRendererProperties& Renderer, const TMap<FString, UMaterialInterface*>& Replacements)
	{
		int32 ReplacedCount = 0;
		if (UNiagaraSpriteRendererProperties* const Sprite = Cast<UNiagaraSpriteRendererProperties>(&Renderer))
		{
			ReplacedCount += ReplaceMaterial(Sprite->Material, Replacements) ? 1 : 0;
		}
		else if (UNiagaraRibbonRendererProperties* const Ribbon = Cast<UNiagaraRibbonRendererProperties>(&Renderer))
		{
			ReplacedCount += ReplaceMaterial(Ribbon->Material, Replacements) ? 1 : 0;
		}
		else if (UNiagaraMeshRendererProperties* const Mesh = Cast<UNiagaraMeshRendererProperties>(&Renderer))
		{
			for (FNiagaraMeshMaterialOverride& Override : Mesh->OverrideMaterials)
			{
				ReplacedCount += ReplaceMaterial(Override.ExplicitMat, Replacements) ? 1 : 0;
			}
		}
		return ReplacedCount;
	}

	/** Turns Pixel Coverage off on a sprite that draws one of the replacement materials. The engine applies coverage only
	 * to translucent materials (it fades and grows sub-pixel sprites), so the masked originals never had it; this keeps
	 * the swapped sprites drawing the way they did. Returns true when the mode changed. */
	bool DisablePixelCoverageOnReplacedSprite(UNiagaraRendererProperties& Renderer, const TSet<const UMaterialInterface*>& ReplacementMaterials)
	{
		UNiagaraSpriteRendererProperties* const Sprite = Cast<UNiagaraSpriteRendererProperties>(&Renderer);
		if (Sprite == nullptr || not ReplacementMaterials.Contains(Sprite->Material.Get()))
		{
			return false;
		}
		if (Sprite->PixelCoverageMode == ENiagaraRendererPixelCoverageMode::Disabled)
		{
			return false;
		}
		Sprite->PixelCoverageMode = ENiagaraRendererPixelCoverageMode::Disabled;
		return true;
	}

	void ApplyMaterialReplacements(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Recipe)
	{
		const TSharedPtr<FJsonObject>* MaterialMap = nullptr;
		if (not Recipe->TryGetObjectField(TEXT("materials"), MaterialMap))
		{
			return;
		}
		TMap<FString, UMaterialInterface*> Replacements;
		TSet<const UMaterialInterface*> ReplacementMaterials;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*MaterialMap)->Values)
		{
			UMaterialInterface* const NewMaterial = LoadObject<UMaterialInterface>(nullptr, *Entry.Value->AsString());
			if (NewMaterial == nullptr)
			{
				UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING no material %s"),
				       *Entry.Value->AsString());
				continue;
			}
			Replacements.Add(Entry.Key, NewMaterial);
			ReplacementMaterials.Add(NewMaterial);
		}
		int32 ReplacedCount = 0;
		for (FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			const FVersionedNiagaraEmitterData* const EmitterData = Handle.GetEmitterData();
			if (EmitterData == nullptr)
			{
				continue;
			}
			for (UNiagaraRendererProperties* const Renderer : EmitterData->GetRenderers())
			{
				if (Renderer == nullptr)
				{
					continue;
				}
				Renderer->Modify();
				const int32 RendererReplacements = ReplaceRendererMaterials(*Renderer, Replacements);
				const bool bCoverageChanged = DisablePixelCoverageOnReplacedSprite(*Renderer, ReplacementMaterials);
				if (RendererReplacements > 0 || bCoverageChanged)
				{
					Renderer->PostEditChange();
				}
				ReplacedCount += RendererReplacements;
			}
		}
		UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_AUTHORING replaced %d renderer materials"),
		       ReplacedCount);
	}

	bool SetUserParameterValue(FNiagaraUserRedirectionParameterStore& Store, const FNiagaraVariable& Parameter,
	                           const TSharedPtr<FJsonValue>& Value)
	{
		const FNiagaraTypeDefinition& Type = Parameter.GetType();
		if (Type == FNiagaraTypeDefinition::GetFloatDef())
		{
			return Store.SetParameterValue(static_cast<float>(Value->AsNumber()), Parameter);
		}
		if (Type == FNiagaraTypeDefinition::GetIntDef())
		{
			return Store.SetParameterValue(static_cast<int32>(Value->AsNumber()), Parameter);
		}
		if (Type == FNiagaraTypeDefinition::GetBoolDef())
		{
			FNiagaraBool BoolValue;
			BoolValue.SetValue(Value->AsBool());
			return Store.SetParameterValue(BoolValue, Parameter);
		}
		const TArray<TSharedPtr<FJsonValue>>& Numbers = Value->AsArray();
		auto GetNumber = [&Numbers](const int32 Index, const float Default)
		{
			return Numbers.IsValidIndex(Index) ? static_cast<float>(Numbers[Index]->AsNumber()) : Default;
		};
		if (Type == FNiagaraTypeDefinition::GetColorDef())
		{
			return Store.SetParameterValue(FLinearColor(GetNumber(0, 1.f), GetNumber(1, 1.f), GetNumber(2, 1.f), GetNumber(3, 1.f)),
			                               Parameter);
		}
		if (Type == FNiagaraTypeDefinition::GetVec3Def())
		{
			return Store.SetParameterValue(FVector3f(GetNumber(0, 0.f), GetNumber(1, 0.f), GetNumber(2, 0.f)), Parameter);
		}
		return false;
	}

	void ApplyUserParameters(UNiagaraSystem& System, const TSharedPtr<FJsonObject>& Recipe)
	{
		const TSharedPtr<FJsonObject>* UserValues = nullptr;
		if (not Recipe->TryGetObjectField(TEXT("user"), UserValues))
		{
			return;
		}
		FNiagaraUserRedirectionParameterStore& Store = System.GetExposedParameters();
		TArray<FNiagaraVariable> Parameters;
		Store.GetParameters(Parameters);
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*UserValues)->Values)
		{
			const FNiagaraVariable* const Parameter = FindUserParameter(Parameters, Entry.Key);
			const bool bIsSet = Parameter != nullptr && SetUserParameterValue(Store, *Parameter, Entry.Value);
			UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_AUTHORING user %s set=%d"), *Entry.Key,
			       bIsSet ? 1 : 0);
		}
	}

	/** Impacts must never collide; disabled modules are compiled out, so they cost nothing. */
	int32 DisableCollisionModules(UNiagaraSystem& System)
	{
		int32 DisabledCount = 0;
		for (FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			const FVersionedNiagaraEmitterData* const EmitterData = Handle.GetEmitterData();
			const UNiagaraScriptSource* const ScriptSource = EmitterData != nullptr
				                                                 ? Cast<UNiagaraScriptSource>(EmitterData->GraphSource)
				                                                 : nullptr;
			if (ScriptSource == nullptr || ScriptSource->NodeGraph == nullptr)
			{
				continue;
			}
			for (UEdGraphNode* const Node : ScriptSource->NodeGraph->Nodes)
			{
				UNiagaraNodeFunctionCall* const FunctionCall = Cast<UNiagaraNodeFunctionCall>(Node);
				const bool bIsCollisionModule = FunctionCall != nullptr && FunctionCall->FunctionScript != nullptr
					&& FunctionCall->FunctionScript->GetPathName().Contains(CollisionModuleFolder);
				if (not bIsCollisionModule || not FunctionCall->IsNodeEnabled())
				{
					continue;
				}
				FNiagaraStackGraphUtilities::SetModuleIsEnabled(*FunctionCall, false);
				++DisabledCount;
			}
		}
		return DisabledCount;
	}

	void LogSystemLayout(const UNiagaraSystem& System)
	{
		for (const FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			if (Handle.GetStatelessEmitter() != nullptr)
			{
				UObject* const StatelessEmitter = reinterpret_cast<UObject*>(Handle.GetStatelessEmitter());
				FString EnabledModules;
				for (const UObject* const Module : GetObjectArray(*StatelessEmitter, TEXT("Modules")))
				{
					const FBoolProperty* const EnabledProperty = Module != nullptr
						? CastField<FBoolProperty>(Module->GetClass()->FindPropertyByName(TEXT("bModuleEnabled")))
						: nullptr;
					if (EnabledProperty != nullptr && EnabledProperty->GetPropertyValue_InContainer(Module))
					{
						EnabledModules += TEXT(" ") + Module->GetClass()->GetName().RightChop(FCString::Strlen(StatelessModuleClassPrefix));
					}
				}
				UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_AUTHORING   stateless %s enabled=%d modules:%s"),
				       *Handle.GetName().ToString(), Handle.GetIsEnabled() ? 1 : 0, *EnabledModules);
				continue;
			}
			const FVersionedNiagaraEmitterData* const EmitterData = Handle.GetEmitterData();
			if (EmitterData == nullptr)
			{
				continue;
			}
			FString Materials;
			for (const UNiagaraRendererProperties* const Renderer : EmitterData->GetRenderers())
			{
				if (const UNiagaraSpriteRendererProperties* const Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer))
				{
					Materials += TEXT(" ") + GetNameSafe(Sprite->Material);
				}
			}
			const float SpawnScale = EmitterData->ScalabilityOverrides.Overrides.IsEmpty()
				                         ? 1.f
				                         : EmitterData->ScalabilityOverrides.Overrides[0].SpawnCountScale;
			UE_LOG(LogRTSImpactVfxAuthoring, Display,
			       TEXT("RTS_IMPACT_VFX_AUTHORING   emitter %s enabled=%d gpu=%d local=%d spawn_scale=%.2f renderers=%d%s"),
			       *Handle.GetName().ToString(), Handle.GetIsEnabled() ? 1 : 0,
			       EmitterData->SimTarget == ENiagaraSimTarget::GPUComputeSim ? 1 : 0, EmitterData->bLocalSpace ? 1 : 0,
			       SpawnScale, EmitterData->GetRenderers().Num(), *Materials);
		}
	}

	/** A script shared by two emitters gets no DDC handle for the second compile task and asserts in the DDC. */
	int32 LogSharedScripts(const UNiagaraSystem& System)
	{
		TMap<const UNiagaraScript*, FString> ScriptOwners;
		int32 SharedCount = 0;
		for (const FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			const FVersionedNiagaraEmitterData* const EmitterData = Handle.GetEmitterData();
			if (EmitterData == nullptr)
			{
				continue;
			}
			TArray<UNiagaraScript*> Scripts;
			EmitterData->GetScripts(Scripts, false, true);
			for (const UNiagaraScript* const Script : Scripts)
			{
				if (const FString* const Owner = ScriptOwners.Find(Script))
				{
					UE_LOG(LogRTSImpactVfxAuthoring, Warning, TEXT("RTS_IMPACT_VFX_AUTHORING shared script %s: %s and %s"),
					       *Script->GetPathName(), **Owner, *Handle.GetName().ToString());
					++SharedCount;
					continue;
				}
				ScriptOwners.Add(Script, Handle.GetName().ToString());
			}
		}
		return SharedCount;
	}

	bool SaveSystem(UNiagaraSystem& System)
	{
		UPackage* const Package = System.GetOutermost();
		Package->MarkPackageDirty();
		const FString FileName = FPackageName::LongPackageNameToFilename(
			Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, &System, *FileName, SaveArgs);
	}

	bool BuildSystem(const TSharedPtr<FJsonObject>& Recipe)
	{
		const FString TargetPath = Recipe->GetStringField(TEXT("target"));
		const FString BasePath = Recipe->GetStringField(TEXT("base"));
		UNiagaraSystem* const BaseSystem = LoadObject<UNiagaraSystem>(nullptr, *BasePath);
		if (BaseSystem == nullptr)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING no base system %s"), *BasePath);
			return false;
		}
		BaseSystem->WaitForCompilationComplete();
		UNiagaraSystem* const System = CreateSystemFromBase(TargetPath, *BaseSystem);
		// The copy starts compiling right away; editing it while that runs and then forcing a new compile trips the
		// DDC (a pending task is replaced while it is being waited on).
		System->WaitForCompilationComplete();
		const TArray<TSharedPtr<FJsonValue>>* AddEntries = nullptr;
		if (Recipe->TryGetArrayField(TEXT("add"), AddEntries))
		{
			for (const TSharedPtr<FJsonValue>& AddEntry : *AddEntries)
			{
				AddEmitterFromSystem(*System, AddEntry->AsObject());
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* StatelessEntries = nullptr;
		if (Recipe->TryGetArrayField(TEXT("stateless"), StatelessEntries))
		{
			for (const TSharedPtr<FJsonValue>& StatelessEntry : *StatelessEntries)
			{
				AddStatelessEmitter(*System, StatelessEntry->AsObject());
			}
		}
		RenameEmitters(*System, Recipe);
		DisableEmitters(*System, Recipe);
		ApplySpawnCountScales(*System, Recipe);
		ApplyMaterialReplacements(*System, Recipe);
		ApplyUserParameters(*System, Recipe);
		const int32 DisabledCollisionCount = DisableCollisionModules(*System);
		if (LogSharedScripts(*System) > 0)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING %s not compiled: shared scripts"), *TargetPath);
			return false;
		}
		System->RequestCompile(false);
		System->WaitForCompilationComplete();
		LogSystemLayout(*System);
		const bool bIsSaved = SaveSystem(*System);
		UE_LOG(LogRTSImpactVfxAuthoring, Display,
		       TEXT("RTS_IMPACT_VFX_AUTHORING built %s from %s: emitters=%d collision_modules_disabled=%d saved=%d"),
		       *TargetPath, *FPackageName::GetShortName(BasePath), System->GetEmitterHandles().Num(),
		       DisabledCollisionCount, bIsSaved ? 1 : 0);
		return bIsSaved;
	}

	void BuildFromRecipe(const TArray<FString>& Args)
	{
		if (Args.IsEmpty())
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING RESULT FAIL usage: <recipe.json>"));
			return;
		}
		FString RecipeText;
		TSharedPtr<FJsonObject> Root;
		const bool bIsRead = FFileHelper::LoadFileToString(RecipeText, *Args[0])
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RecipeText), Root) && Root.IsValid();
		const TArray<TSharedPtr<FJsonValue>>* Systems = nullptr;
		if (not bIsRead || not Root->TryGetArrayField(TEXT("systems"), Systems))
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_AUTHORING RESULT FAIL cannot read %s"), *Args[0]);
			return;
		}
		int32 BuiltCount = 0;
		for (const TSharedPtr<FJsonValue>& SystemRecipe : *Systems)
		{
			BuiltCount += BuildSystem(SystemRecipe->AsObject()) ? 1 : 0;
		}
		UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_AUTHORING RESULT DONE built=%d of %d"),
		       BuiltCount, Systems->Num());
	}

	/** Swaps the materials of one renderer and, when a sprite got a new material and sorts nothing, turns on view-depth
	 * sorting: the replacements are translucent, so overlapping sprites of one emitter must be drawn back to front.
	 * Sprites drawing a replacement material also lose Pixel Coverage (see DisablePixelCoverageOnReplacedSprite).
	 * Returns the number of materials replaced plus the number of renderer settings changed. */
	int32 SwapRendererMaterialsInPlace(UNiagaraRendererProperties& Renderer, const TMap<FString, UMaterialInterface*>& Replacements,
	                                   const TSet<const UMaterialInterface*>& ReplacementMaterials,
	                                   const bool bSortSwappedSprites, const FString& Context)
	{
		FString OldMaterials;
		if (const UNiagaraSpriteRendererProperties* const Sprite = Cast<UNiagaraSpriteRendererProperties>(&Renderer))
		{
			OldMaterials = GetNameSafe(Sprite->Material);
		}
		else if (const UNiagaraRibbonRendererProperties* const Ribbon = Cast<UNiagaraRibbonRendererProperties>(&Renderer))
		{
			OldMaterials = GetNameSafe(Ribbon->Material);
		}
		else if (const UNiagaraMeshRendererProperties* const Mesh = Cast<UNiagaraMeshRendererProperties>(&Renderer))
		{
			for (const FNiagaraMeshMaterialOverride& Override : Mesh->OverrideMaterials)
			{
				OldMaterials += GetNameSafe(Override.ExplicitMat) + TEXT(",");
			}
		}
		Renderer.Modify();
		const int32 Replaced = ReplaceRendererMaterials(Renderer, Replacements);
		bool bSortChanged = false;
		if (Replaced > 0 && bSortSwappedSprites)
		{
			if (UNiagaraSpriteRendererProperties* const Sprite = Cast<UNiagaraSpriteRendererProperties>(&Renderer))
			{
				if (Sprite->SortMode == ENiagaraSortMode::None)
				{
					Sprite->SortMode = ENiagaraSortMode::ViewDepth;
					bSortChanged = true;
				}
			}
		}
		const bool bCoverageChanged = DisablePixelCoverageOnReplacedSprite(Renderer, ReplacementMaterials);
		if (Replaced > 0 || bCoverageChanged)
		{
			Renderer.PostEditChange();
		}
		UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_SWAP   %s %s [%s] replaced=%d sort_set=%d coverage_off=%d"),
		       *Context, *Renderer.GetClass()->GetName(), *OldMaterials, Replaced, bSortChanged ? 1 : 0, bCoverageChanged ? 1 : 0);
		return Replaced + (bCoverageChanged ? 1 : 0);
	}

	/** RTS.ImpactVfx.SwapMaterials <json>: {"systems": [paths], "materials": {"/Game/Old.Old": "/Game/New.New"},
	 * "sort_swapped_sprites": true, "dry": false}. Replaces renderer materials of the listed systems IN PLACE (stateful
	 * and stateless emitters, every emitter kept as it is), turns Pixel Coverage off on sprites drawing a new material,
	 * compiles and saves them. Safe to re-run. Used to move the artillery impacts
	 * from dithered masked materials to translucent copies (Source/Tools/ImpactVfx/arty_translucent_swap.json). */
	void SwapMaterials(const TArray<FString>& Args)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (Args.IsEmpty() || not FFileHelper::LoadFileToString(Text, *Args[0])
			|| not FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || not Root.IsValid())
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_SWAP RESULT FAIL cannot read %s"),
			       Args.IsEmpty() ? TEXT("<none>") : *Args[0]);
			return;
		}
		const bool bDry = Root->HasField(TEXT("dry")) && Root->GetBoolField(TEXT("dry"));
		const bool bSort = not Root->HasField(TEXT("sort_swapped_sprites")) || Root->GetBoolField(TEXT("sort_swapped_sprites"));
		TMap<FString, UMaterialInterface*> Replacements;
		// The new materials themselves: sprites drawing one lose Pixel Coverage, also on a re-run after the swap.
		TSet<const UMaterialInterface*> ReplacementMaterials;
		const TSharedPtr<FJsonObject>* MaterialMap = nullptr;
		int32 MissingMaterials = 0;
		if (Root->TryGetObjectField(TEXT("materials"), MaterialMap))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*MaterialMap)->Values)
			{
				UMaterialInterface* const NewMaterial = LoadObject<UMaterialInterface>(nullptr, *Entry.Value->AsString());
				if (NewMaterial == nullptr)
				{
					UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_SWAP no material %s"), *Entry.Value->AsString());
					++MissingMaterials;
					continue;
				}
				Replacements.Add(Entry.Key, NewMaterial);
				ReplacementMaterials.Add(NewMaterial);
			}
		}
		if (MissingMaterials > 0)
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_SWAP RESULT FAIL %d replacement materials missing"),
			       MissingMaterials);
			return;
		}
		const TArray<TSharedPtr<FJsonValue>>* Systems = nullptr;
		if (not Root->TryGetArrayField(TEXT("systems"), Systems))
		{
			UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_SWAP RESULT FAIL no systems"));
			return;
		}
		int32 SavedCount = 0;
		int32 TotalReplaced = 0;
		for (const TSharedPtr<FJsonValue>& SystemValue : *Systems)
		{
			const FString Path = SystemValue->AsString();
			UNiagaraSystem* const System = LoadObject<UNiagaraSystem>(nullptr, *Path);
			if (System == nullptr)
			{
				UE_LOG(LogRTSImpactVfxAuthoring, Error, TEXT("RTS_IMPACT_VFX_SWAP no system %s"), *Path);
				continue;
			}
			System->WaitForCompilationComplete();
			UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_SWAP system %s"), *Path);
			int32 Replaced = 0;
			for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
			{
				const FString Context = FString::Printf(TEXT("%s enabled=%d"), *Handle.GetName().ToString(), Handle.GetIsEnabled() ? 1 : 0);
				TArray<UNiagaraRendererProperties*> Renderers;
				if (Handle.GetStatelessEmitter() != nullptr)
				{
					for (UObject* const Object : GetObjectArray(*reinterpret_cast<UObject*>(Handle.GetStatelessEmitter()), TEXT("RendererProperties")))
					{
						if (UNiagaraRendererProperties* const Renderer = Cast<UNiagaraRendererProperties>(Object))
						{
							Renderers.Add(Renderer);
						}
					}
				}
				else if (const FVersionedNiagaraEmitterData* const EmitterData = Handle.GetEmitterData())
				{
					Renderers = EmitterData->GetRenderers();
				}
				for (UNiagaraRendererProperties* const Renderer : Renderers)
				{
					if (Renderer != nullptr)
					{
						Replaced += SwapRendererMaterialsInPlace(*Renderer, bDry ? TMap<FString, UMaterialInterface*>() : Replacements,
						                                         bDry ? TSet<const UMaterialInterface*>() : ReplacementMaterials, bSort,
						                                         (Handle.GetStatelessEmitter() != nullptr ? TEXT("stateless ") : TEXT("emitter ")) + Context);
					}
				}
			}
			TotalReplaced += Replaced;
			if (bDry || Replaced == 0)
			{
				continue;
			}
			System->RequestCompile(false);
			System->WaitForCompilationComplete();
			const bool bIsSaved = SaveSystem(*System);
			SavedCount += bIsSaved ? 1 : 0;
			UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_SWAP %s replaced=%d saved=%d"), *Path, Replaced, bIsSaved ? 1 : 0);
		}
		UE_LOG(LogRTSImpactVfxAuthoring, Display, TEXT("RTS_IMPACT_VFX_SWAP RESULT DONE systems=%d replaced=%d saved=%d dry=%d"),
		       Systems->Num(), TotalReplaced, SavedCount, bDry ? 1 : 0);
	}

	FAutoConsoleCommand SwapMaterialsCommand(
		TEXT("RTS.ImpactVfx.SwapMaterials"),
		TEXT("Replaces renderer materials (stateful and stateless emitters) of the listed Niagara systems in place, then saves them."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&SwapMaterials));

	FAutoConsoleCommand BuildFromRecipeCommand(
		TEXT("RTS.ImpactVfx.BuildFromRecipe"),
		TEXT("Builds the impact Niagara systems a JSON recipe lists from layers of existing systems, then saves them."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&BuildFromRecipe));
}

#endif // WITH_EDITOR
