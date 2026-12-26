#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GoffHUD.generated.h"

// Hotbar, crosshair and the label for whatever the crosshair is on.
UCLASS()
class AGoffHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    void DrawNameTags();
};
