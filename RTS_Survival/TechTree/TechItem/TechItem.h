// UTechItem.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "TechItem.generated.h"

class UPlayerResourceManager;
class UW_TechItemDescription;
class UW_CostDisplay;
struct FTechCost;
class UPlayerTechManager;
enum class ETechnology : uint8;


USTRUCT(Blueprintable, BlueprintType)
struct FTechCost
{
	GENERATED_BODY()

	FTechCost() : M_TechTime(0.0f)
	{
	}

	FTechCost(const TMap<ERTSResourceType, int32>& TechCosts, const float TechTime) : M_ResourceCostsMap(TechCosts),
		M_TechTime(TechTime)
	{
	}

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TMap<ERTSResourceType, int32> M_ResourceCostsMap;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float M_TechTime;
};


UCLASS()
class UTechItem : public UUserWidget
{
	GENERATED_BODY()

public:
	UTechItem(const FObjectInitializer& ObjectInitializer);

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	void RefreshOwnerResearch();

	/** Called when the tech item is clicked */
	UFUNCTION(BlueprintCallable, Category = "TechItem")
	void OnClickedTech();

protected:
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	// The cost of this technology.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TechItem")
	FTechCost TechCost;
	friend struct FRTSOrderExecutor;

	virtual void NativeOnInitialized() override;

	// Called from bluerpints after initializing the display widget.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void OnChangeAllVisuals(const bool bHasBeenResearched = false);


	/** Blueprint event called when the Technology property changes,
	 * do not call individually but use OnChangeAllVisuals instead.*/
	UFUNCTION(BlueprintImplementableEvent, Category = "TechItem")
	void OnChangeTechItemVisuals(ETechnology NewTechnology, const bool bHasBeenResearched = false);

	/** The technology represented by this tech item */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TechItem")
	ETechnology Technology;

	/** Array of tech items required before this tech can be researched */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TechItem")
	TArray<TObjectPtr<UTechItem>> Requirements;

	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	class UProgressBar* TechProgressBar;

	UPROPERTY(BlueprintReadWrite)
	UW_TechItemDescription* TechItemDescription;

private:
	/** Whether this technology has been researched */
	bool bM_HasBeenResearched;

	/** Reference to the player's tech manager */
	UPROPERTY()
	TObjectPtr<UPlayerTechManager> M_PlayerTechManager;

	UPROPERTY()
	TObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;


	/** Validates and retrieves the player tech manager */
	bool GetIsValidPlayerTechManager();

	/** Validates and retrieves the player resource manager */
	bool GetIsValidPlayerResourceManager();
	

	/** Shows the research that the player tech manager started for this item */
	void StartResearch();

	/** Updates the research progress; bound to the player tech manager's research progress event */
	void UpdateResearchProgress(ETechnology ResearchedTechnology, float ElapsedResearchTime, float ResearchTime);

	/** Called when research is completed; bound to the player tech manager's research completed event */
	void OnResearchCompleted(ETechnology ResearchedTechnology);

	/** Whether the player tech manager runs a research that this item started */
	bool bM_IsResearchInProgress;

	/** The technology this item asked the player tech manager to research */
	ETechnology M_TechnologyInResearch;
};
