#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "AuroraMaterialCommandlet.generated.h"

// Builds /Game/OpenGoffstown/Environment/M_Aurora, the northern-lights material for the
// map boundary. Run: UnrealEditor-Cmd <project> -run=AuroraMaterial -unattended -nop4 -AllowCommandletRendering
UCLASS()
class UAuroraMaterialCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
