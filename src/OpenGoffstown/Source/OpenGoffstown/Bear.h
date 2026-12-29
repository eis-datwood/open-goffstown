#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Bear.generated.h"

class AWalker;

// A slow, heavy animatronic that hunts the nearest player on foot. The server steers it by feel, not by
// path: it turns toward its target a little at a time, feels ahead with sweeps and sidesteps what blocks it.
UCLASS()
class AGoffBear : public ACharacter
{
    GENERATED_BODY()
public:
    AGoffBear();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    // Where the last catch happened, so the event can send the bear off after it.
    double CatchCooldownUntil = 0;
    static constexpr float WalkSpeed = 250.f;
    static constexpr float CatchRadius = 140.f;
    static constexpr float NoticeRange = 2800.f;   // a player must come this close before it moves
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> EyeL;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> EyeR;
    UPROPERTY() TObjectPtr<class UPointLightComponent> GlowL;
    UPROPERTY() TObjectPtr<class UPointLightComponent> GlowR;
    UPROPERTY() TObjectPtr<class UAnimSequence> Walk;
    // Steering memory, server only.
    float Veer = 0, VeerUntil = 0, StuckTimer = 0;
    FVector LastSpot = FVector::ZeroVector;
    float WanderYaw = 0, WanderUntil = 0;
    AWalker* Target() const;
    bool Blocked(const FVector& Dir,float Reach) const;
};
