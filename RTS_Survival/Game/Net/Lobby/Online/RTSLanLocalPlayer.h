#pragma once

#include "Engine/LocalPlayer.h"
#include "RTSLanLocalPlayer.generated.h"

/** @brief Bind the one-use reservation to UE's current login challenge without putting the grant in a URL. */
UCLASS()
class URTSLanLocalPlayer final : public ULocalPlayer
{
	GENERATED_BODY()
public:
	virtual FString GetGameLoginOptions() const override;
};
