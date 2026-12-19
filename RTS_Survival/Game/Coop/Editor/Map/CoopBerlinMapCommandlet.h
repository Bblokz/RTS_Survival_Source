#pragma once

#include "Commandlets/Commandlet.h"
#include "CoopBerlinMapCommandlet.generated.h"

/** @brief Check the saved Berlin copy in a fresh editor process without entering gameplay. */
UCLASS()
class UCoopBerlinMapCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
