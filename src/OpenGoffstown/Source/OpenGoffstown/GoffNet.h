#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "GoffNet.generated.h"

// Build version, taken from the VERSION file at the repo root when the game is compiled.
FString GoffVersion();

// Adds our version and player name to the options sent when joining a server.
class APlayerController;

UCLASS()
class UGoffLocalPlayer : public ULocalPlayer
{
    GENERATED_BODY()
public:
    virtual FString GetGameLoginOptions() const override;
};

namespace GoffNet
{
    // Server side: why this join must be refused, or empty to let it in.
    FString CheckJoin(const FString& Options,const FString& Address);
    // Starts the admin console (kick, ban, list, say, stop...) on a server or host.
    void StartAdmin();
    // The name this machine joins with (never the computer name).
    FString LocalPlayerName();
    bool SavePlayerName(FString Name,FString& Message, APlayerController* PC);
    bool CanRename(const FString& Name);
    // True when running as the headless server (-goffserver or a dedicated server).
    bool IsHeadlessHost();
}
