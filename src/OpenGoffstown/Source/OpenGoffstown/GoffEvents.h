#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GoffEvents.generated.h"

class AWalker;

UCLASS(Config=Game)
class AGoffEvents : public AGameStateBase
{
    GENERATED_BODY()
public:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    bool Active() const { return !EventId.IsNone(); }
    FString StartPaintball(APlayerController* Host);
    void Cancel(APlayerController* Host);
    void Fire(AWalker* Shooter);
    void Leaving(AWalker* Walker);
    UPROPERTY(Replicated) FName EventId;
    UPROPERTY(Replicated) int32 Red = 0;
    UPROPERTY(Replicated) int32 Blue = 0;
    UPROPERTY(Replicated) int32 Goal = 0;
    UPROPERTY(Replicated) FString Result;
    UPROPERTY(Replicated) double ResultUntil = 0;
private:
    UPROPERTY(Config) int32 PaintballGoal = 5;
    UPROPERTY(Config) float ShotInterval = .4f;
    UPROPERTY(Config) float RangeMeters = 60;
    TMap<TWeakObjectPtr<AWalker>,double> NextShot;
    void Finish(const FString& Message);
};
