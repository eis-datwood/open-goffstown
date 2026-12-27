#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "AleneExcavateCommandlet.generated.h"

// The garage and basement of 62 Alene Lane were dug after the GIS terrain was surveyed. This
// replaces the landscape around the house with a separate ground patch that follows the natural
// ground, has no ground inside the walls, and dips to the garage floor in front of the doors.
// The landscape under the patch is sunk out of sight and the driveway follows the patch.
// Run on a clean AleneTown (restore it first, the tool does not undo itself):
//   UnrealEditor-Cmd.exe <uproject> -run=AleneExcavate [-Verify] [-Obj=<file>]
UCLASS()
class UAleneExcavateCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
