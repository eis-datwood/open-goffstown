#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GoffCookList.generated.h"

// Names assets that the game loads by path at runtime, so the packager cooks exactly these
// (and what they reference) instead of whole pack folders. Built by the Goff.BuildCookList command.
UCLASS()
class OPENGOFFSTOWN_API UGoffCookList : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) TArray<TSoftObjectPtr<UObject>> Assets;
};
