#pragma once

#include "CoreMinimal.h"
#include "WheeledVehiclePawn.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "GoffCar.generated.h"

// The engine's wheeled movement, accepting inputs even with nobody possessing the car. In
// multiplayer the driver stays in their own player and the server feeds the pedals.
UCLASS() class UGoffVehicleMovement : public UChaosWheeledVehicleMovementComponent
{
    GENERATED_BODY()
public:
    UGoffVehicleMovement() { bRequiresControllerForInputs = false; }
};

UCLASS() class UGoffWheelFront : public UChaosVehicleWheel
{
    GENERATED_BODY()
public:
    UGoffWheelFront();
};

UCLASS() class UGoffWheelRear : public UChaosVehicleWheel
{
    GENERATED_BODY()
public:
    UGoffWheelRear();
};

class AWalker;

// Everything that differs between cars. Paths are Content paths; bones are the wheel
// bones the Chaos simulation drives and the bones the tire meshes ride on.
struct FCarSpec
{
    const TCHAR* Body; const TCHAR* Anim; const TCHAR* Hull; const TCHAR* Tire;
    const TCHAR* PhysBones[4]; const TCHAR* VisBones[4];
    double Scale; FVector Seat; double BoomHeight; double HeadX, HeadZ; float Mass;
    TSubclassOf<UChaosVehicleWheel> Front, Rear;
    double TireYaw;   // left tires; right tires are turned 180 more
    bool bCustomAxles = false;
    bool bBike = false;
    double HeadY = 60, HeadDrop = 0;   // headlamp half spacing and setback, mesh units
    double TailX = 0, TailZ = 0;   // tail lamps in mesh units; zero puts them just inside the rear of the headlight position
};

// A drivable off-road car. The player walks up and right-clicks to get in; F or right
// click gets out. Wheels, engine and suspension are Chaos Vehicles. Input is sent by the
// driver's machine (the movement component replicates it), enter/exit run on the server.
UCLASS() class UGoffQ5WheelFront : public UGoffWheelFront
{
    GENERATED_BODY()
public:
    UGoffQ5WheelFront();
};

UCLASS() class UGoffQ5WheelRear : public UGoffWheelRear
{
    GENERATED_BODY()
public:
    UGoffQ5WheelRear();
};

UCLASS()
class AGoffCar : public AWheeledVehiclePawn
{
    GENERATED_BODY()
public:
    AGoffCar(const FObjectInitializer& Init);
    AGoffCar(const FObjectInitializer& Init, const FCarSpec& Spec);
    void RefreshControls() { if (InputComponent) SetupPlayerInputComponent(InputComponent); }
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void PossessedBy(AController* NewController) override;
    virtual void UnPossessed() override;
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    // Server: put this walker behind the wheel.
    void Enter(AWalker* Walker);
    void ReleaseDriveInput();
    bool HasFreeSeat() const;
    float SpeedKmh() const;
    // Server: a seated passenger steps out.
    void Exit(AWalker* Walker);
    // Server: a rider vanished (disconnected). Frees their seat without placing anyone.
    void Release(AWalker* Walker);
    // In multiplayer the driver stays in their own player and only sends steering and pedals;
    // the server alone runs the car, so every screen shows the same car.
    bool IsDriver(const AWalker* Walker) const { return Driver == Walker; }
    void ApplyDriverOutfitPreference();
    bool IsPassenger(const AWalker* Walker) const { return Passenger == Walker; }
    FVector ChasePivot() const { return ChaseCenter + FVector(0,0,BoomRest); }
    double ChaseYaw() const { return FollowYaw; }
    FVector SeatEye(const AWalker* Rider) const;
    // How far from the vehicle's origin a right click can board it, in cm.
    virtual double BoardingReach() const { return 440; }
    bool NeedsOutsideView(bool AlreadyOutside) const
    {
        return GetActorUpVector().Z < (AlreadyOutside ? .5 : .25);
    }
    // Server: a rider pressed unstick (0), return home (1) or lights (2).
    void NetCommand(int32 Which);
    void NetDrive(float InGas,float InBrake,float InSteer,bool InHand) { Gas = InGas; Brake = InBrake; Steer = InSteer; bHand = InHand; }
protected:
    AWalker* RiderOnBike() const { return Driver.Get(); }
    bool InsideBike() const { return bSeatView && !bRolloverView; }
    float BikeSteer() const { return SteerNow; }
private:
    UPROPERTY() TObjectPtr<class UInputMappingContext> Controls;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Hull;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> CustomTires;
    UPROPERTY() TObjectPtr<class USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<class UCameraComponent> Eyes;
    UPROPERTY() TArray<TObjectPtr<class USpotLightComponent>> Lamps;
    UPROPERTY() TArray<TObjectPtr<class UPointLightComponent>> TailGlows;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TailLenses;
    UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> TailPaint;
    UPROPERTY(ReplicatedUsing=ApplyLamps) bool bBraking = false;
    UPROPERTY(Replicated) TObjectPtr<AWalker> Driver;
    UPROPERTY(Replicated) TObjectPtr<AWalker> Passenger;
    UPROPERTY(ReplicatedUsing=ApplyLamps) bool bLamps = false;
    float Gas = 0, Brake = 0, Steer = 0, SteerNow = 0;
    bool bHand = false;
    bool bParkedDamped = false;
    bool bSeatView = false; // requested view survives a rollover
    float FollowDistance = 650.f;
    bool bRolloverView = false;
    void ApplyCameraMode();
    double BoardedAt = -10;      // server time of the last entry, so a click cannot also leave
    double LocalBoardedAt = -10; // the same on the riding client
    virtual void PawnClientRestart() override;
    FRotator SeatLook = FRotator(-3,0,0);   // where the driver is looking, relative to the car
    FVector SeatPos = FVector(-10,-35,185);
    double BoomRest = 150;
    FVector ChaseCenter = FVector::ZeroVector;
    double FollowYaw = 0;
    void UpdateChase(float Delta);
    double LastLook = 0;
    float FlippedFor = 0, RightT = -1;
    FQuat RightFrom = FQuat::Identity;
    FVector RightAt = FVector::ZeroVector;
    FTransform Home;
    void StartRight();
    UFUNCTION(Server,Reliable) void ServerHome();
    UFUNCTION(Server,Reliable) void ServerRight();
    void ToggleView();
    void ZoomFollow(int32 Step);
    void OpenMenu();

    void Axis(const struct FInputActionValue& Value, int32 Direction);
    void Look(const struct FInputActionValue& Value, int32 Direction);   // right stick, scaled by frame time
    void Drive(int32 Which, bool Down);
    void Lights();
    void Leave();
    UFUNCTION() void ApplyLamps();
    UFUNCTION(Server,Reliable) void ServerLeave();
    // Diagnostic: names what the car body strikes (upright surfaces only) in the game log.
    UFUNCTION() void LogHit(UPrimitiveComponent* Comp,AActor* Other,UPrimitiveComponent* OtherComp,FVector Impulse,const FHitResult& Hit);
    double LastHitLog = 0;
    UFUNCTION(Server,Reliable) void ServerLamps(bool On);
};

UCLASS()
class AGoffSportBike : public AGoffCar
{
    GENERATED_BODY()
public:
    AGoffSportBike(const FObjectInitializer& Init);
    virtual void Tick(float Delta) override;
    virtual double BoardingReach() const override { return 190; }   // a bike is short: stand next to it
private:
    UPROPERTY() TObjectPtr<class UPoseableMeshComponent> Pilot;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> Wheels;
    UPROPERTY() TObjectPtr<USceneComponent> Fairing;
    TWeakObjectPtr<AWalker> LastPilot;
    uint8 LastSkin=255;
    float Bank=0;
    void BuildBike();
    void FitRider(AWalker* Rider);
};

// Silver 2019 Q5 on the template Chaos chassis.
UCLASS()
class AGoffQ5 : public AGoffCar
{
    GENERATED_BODY()
public:
    AGoffQ5(const FObjectInitializer& Init);
};
