#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "AleneTerrainCommandlet.generated.h"

UCLASS()
class UAleneTerrainCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
