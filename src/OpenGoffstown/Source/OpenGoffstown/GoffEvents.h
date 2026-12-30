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
    AGoffEvents();
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    bool Active() const { return !EventId.IsNone(); }
    // Paintball takes over hands, items and boarding; the Midnight Mission leaves them alone.
    bool Locked() const { return EventId == TEXT("Paintball"); }
    FString StartPaintball(APlayerController* Host);
    FString StartMidnight(APlayerController* Host);
    // Every event begins with a 3, 2, 1 on all screens, then the given start runs.
    FString Countdown(APlayerController* Host,const FString& Title,FString (AGoffEvents::*Start)(APlayerController*));
    UPROPERTY(Replicated) FString CountTitle;
    UPROPERTY(Replicated) double CountStart = 0;
    static constexpr double CountSeconds = 3.0;
    void Caught(AWalker* Walker,class AGoffBear* Bear);
    // Midnight Mission: where the players are headed and how many times they were caught.
    UPROPERTY(Replicated) FVector_NetQuantize Destination = FVector::ZeroVector;
    UPROPERTY(Replicated) int32 Catches = 0;
    void Cancel(APlayerController* Host);
    void Fire(AWalker* Shooter);
    void Leaving(AWalker* Walker);
    UPROPERTY(ReplicatedUsing=OnEventChanged) FName EventId;
    int32 LiveMarks() const;
    UPROPERTY(Replicated) int32 Red = 0;
    UPROPERTY(Replicated) int32 Blue = 0;
    UPROPERTY(Replicated) int32 Goal = 0;
    UPROPERTY(Replicated) FString Result;
    UPROPERTY(Replicated) double ResultUntil = 0;
    // Town clock, hours 0 to 24. Negative leaves the map's own daylight alone.
    UPROPERTY(ReplicatedUsing=ApplyClock) float ClockHours = -1.f;
    void SetClock(float Hours) { ClockHours = FMath::Clamp(Hours,0.f,23.99f); ForceNetUpdate(); ApplyClock(); }
private:
    UFUNCTION() void ApplyClock();
    float SunBase = -1, SkyBase = -1, SunYaw = 0;
    UPROPERTY(Transient) TObjectPtr<class ADirectionalLight> Moon;
    UPROPERTY(Transient) TObjectPtr<class APostProcessVolume> NightGrade;
    struct FBall
    {
        TWeakObjectPtr<AWalker> Shooter;
        FVector Start, Velocity, VisualOffset;
        float Age, Duration;
        uint64 LaunchFrame;
        uint8 Team;
        TWeakObjectPtr<class UStaticMeshComponent> Visual;
    };
    TArray<FBall> Balls;
    UFUNCTION(NetMulticast,Unreliable)
    void Launch(AWalker* Shooter,FVector_NetQuantize Start,FVector_NetQuantize10 Velocity,float Duration,uint8 Team);
    void ResolveImpact(const FHitResult& Hit,uint8 Team);
    UPROPERTY(Config) float SpeedMeters = 160;
    UPROPERTY(Config) int32 PaintballGoal = 5;
    UPROPERTY(Config) float ShotInterval = .4f;
    UPROPERTY(Config) float RangeMeters = 180;
    TMap<TWeakObjectPtr<AWalker>,double> NextShot;
    UFUNCTION() void OnEventChanged();
    UFUNCTION(NetMulticast,Unreliable)
    void PaintImpact(AActor* MovingTarget,FVector_NetQuantize Point,FVector_NetQuantizeNormal Normal,uint8 Team);
    TArray<TWeakObjectPtr<class UDecalComponent>> Marks;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInterface> PaintMaterial;
    float ClockBefore = -1.f;
    FTimerHandle CountTimer;
    TMap<TWeakObjectPtr<AWalker>,FTransform> Origins;
    TSet<TWeakObjectPtr<AWalker>> GaveTorch;
    TArray<TWeakObjectPtr<class AGoffBear>> Bears;
    UPROPERTY(Config) int32 BearCount = 3;
    // Town-local centimeters, the driveway at 54 Alene Lane until the real Mountainview spot is mapped.
    UPROPERTY(Config) FVector MountainviewSpot = FVector(5900,16470,0);
    FVector StartAt = FVector::ZeroVector;
    void SpawnBears();
    void Finish(const FString& Message);
};
