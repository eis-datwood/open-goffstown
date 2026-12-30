#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Exploration.generated.h"

UCLASS()
class UWalkerMesh : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    virtual void FinalizeBoneTransform() override;
};

UCLASS()
class AExplorationMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AExplorationMode();
    virtual void ChangeName(AController* Other,const FString& Name,bool bRename) override;
    virtual void StartPlay() override;
    virtual void PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
};

class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;
class USpotLightComponent;
class UInventoryComponent;
class UAnimSequenceBase;
class UMaterialInstanceDynamic;
class AGoffCar;

UCLASS()
class AWalker : public ACharacter
{
    GENERATED_BODY()
public:
    AWalker(const FObjectInitializer& Init);
    friend class UWalkerMesh;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Marker;
    UPROPERTY(ReplicatedUsing=ApplyHeld) uint8 EventTeam = 0;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShieldGlow;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInterface> PriorOverlay;
    UPROPERTY(Replicated) double ProtectedUntil = 0;
    void SetEventTeam(uint8 Team) { ProtectedUntil=0; EventTeam = Team; ApplyHeld(); ForceNetUpdate(); }
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void UnPossessed() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void PossessedBy(AController* NewController) override;
    virtual void PawnClientRestart() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UInventoryComponent* GetInventory() const { return Inventory; }
    bool IsDowned() const { return bDowned; }
    // Set by the server while this walker rides in a car.
    TWeakObjectPtr<AGoffCar> Ride;
    // The loose item under the crosshair, if one is within reach.
    class APickup* FocusedPickup() const;
    // The placed ladder under the crosshair, if one is within reach.
    class AGoffLadder* FocusedLadder() const;
    bool IsClimbing() const { return Climbing != nullptr; }
    // Server: a punch or swing from another player. Throws this player back and down for a moment.
    void Knock(const FVector& Direction,float Damage);
    // Re-applies the run/walk preference (after it is changed in Settings).
    void ApplyRunSetting();
    // Server: seated in a car. Replicated, because collision settings are not: every machine
    // must turn this walker's capsule off, or it fights the car it rides in.
    void SetSeated(bool bSeat) { bSeated = bSeat; ApplySeated(); }
    bool HasSeatedPreview() const;
    void RefreshSeatAppearance();
    static int32 OutfitCount();
    static const TCHAR* OutfitName(int32 Index);
    static const TCHAR* OutfitId(int32 Index);
    static int32 PreferredOutfit();
    static int32 OutfitIndex(const FString& Id);
    static bool SetupOutfitPreview(USkeletalMeshComponent* Mesh,int32 Index);
    void ApplyPreferredOutfit();
    // Server to the owning client after leaving a car: walking mode is restored there too,
    // otherwise the client keeps the "seated" state and cannot move though the server can.
    UFUNCTION(Client,Reliable) void ClientResumeWalking(FVector ExitLocation, FRotator Facing);
    // Rebuilds the key bindings after the player changes them in Settings.
    void RefreshControls() { if (InputComponent) SetupPlayerInputComponent(InputComponent); }
    // Ignore the use key for a moment: the click that got you out of a car must not also get you back in.
    UFUNCTION(Server,Reliable,BlueprintCallable) void ServerUse();
    int32 ScopePower() const { return bScoped ? (2 << ZoomIndex) : 1; }
    void ReleaseScope();
    uint8 RiderSkin() const { return Skin; }
    bool IsChasing() const { return bThirdPerson; }
    void EjectBike(FVector Velocity);
    UFUNCTION(Client,Reliable) void ClientBikeLaunch(FVector Velocity);
    void HoldUse(float Seconds) { NextUse = GetWorld()->GetTimeSeconds() + Seconds; }
private:
    UPROPERTY(ReplicatedUsing=ApplyClimb) TObjectPtr<class AGoffLadder> Climbing;
    UFUNCTION() void ApplyClimb();
    bool bWasClimbing = false;
    void PlaceLadder();
    void StartClimb(AGoffLadder* Ladder);
    void StopClimb(FVector Where);
    UPROPERTY(ReplicatedUsing=ApplyDowned) bool bDowned = false;
    UPROPERTY(ReplicatedUsing=ApplySeated) bool bSeated = false;
    UFUNCTION() void ApplySeated();
    UFUNCTION() void ApplyDowned();
    UPROPERTY(ReplicatedUsing=OnBikeCrash) bool bBikeCrash=false;
    UFUNCTION() void OnBikeCrash();
    double CrashTime=0;
    FTimerHandle GetUpTimer;
    double NextUse = 0;
    double LastLookAt = 0;
    bool bTumbling = false;   // the car is on its side or roof: watch from outside instead
    TWeakObjectPtr<AActor> LastCar;
    bool bCarCam = false;     // camera follows the car's tilt while seated
    UPROPERTY() TObjectPtr<class UInputMappingContext> Controls;
    UPROPERTY() TObjectPtr<UCameraComponent> Eyes;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UInventoryComponent> Inventory;
    UPROPERTY() TObjectPtr<USpotLightComponent> Beam;
    UPROPERTY() TObjectPtr<USceneComponent> HandRoot;
    UPROPERTY() TObjectPtr<USceneComponent> ViewRoot;
    UPROPERTY() TArray<TObjectPtr<UPrimitiveComponent>> HeldParts;
    UPROPERTY() TArray<TObjectPtr<UPrimitiveComponent>> ViewParts;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Lenses;
    UPROPERTY() TObjectPtr<UAnimSequenceBase> SwingAnim;
    UPROPERTY() TObjectPtr<UAnimSequenceBase> ToolAnim;
    TWeakObjectPtr<class APickup> Focus;
    UPROPERTY(ReplicatedUsing=ApplySkin) uint8 Skin = 0;
    UPROPERTY(ReplicatedUsing=ApplyHeld) bool bTorch = false;
    bool bThirdPerson = false;
    float WalkFollowDistance = 260.f;
    float RideFollowDistance = 650.f;
    double BobPhase = 0;
    double SwingStart = -100, SwingLength = .7, NextSwing = 0;
    FTimerHandle StrikeTimer;

    void TogglePerspective();
    void ZoomFollow(int32 Step);
    friend class AGoffController;
    void UseOrScope();
    bool bScoped = false;
    int32 ZoomIndex = 0;
    void ScrollWheel(int32 Step);
    void FlipLook();
    void OpenMenu();
    void Axis(const struct FInputActionValue& Value, int32 Direction);
    void Look(const struct FInputActionValue& Value, int32 Direction);   // stick look, scaled by frame time
    void Run(bool Enabled);
    void Stoop(bool Down);
    void Choose(int32 Slot);
    void Cycle(int32 Step);
    void OpenCharacterMenu();
    UFUNCTION() void ApplySkin();
    UFUNCTION() void ApplyHeld();
    void RefreshHeld();
    void ApplyView();
    void ResolveStrike();
    void TickBlower(float Delta);
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Leaves;
    TArray<FVector> LeafVelocity;
    TArray<float> LeafAge, LeafLife;
    double NextBlowSound = 0;
    void Strike(const FHitResult& Hit, float Damage, const FVector& Direction);

    UFUNCTION(Server,Reliable) void ServerRun(bool Running);
    UFUNCTION(Server,Reliable) void ServerCarCommand(int32 Which);
    void CarCommand(int32 Which) { ServerCarCommand(Which); }
    UFUNCTION(Server,Reliable) void ServerDriveState(float Gas,float Brake,float Steer,bool Hand);
    void SendDrive();
    float SentGas = 0, SentBrake = 0, SentSteer = 0; bool bSentHand = false; double SentAt = 0;

    UFUNCTION(Server,Reliable) void ServerSelect(int32 Slot);
    UFUNCTION(Server,Reliable) void ServerDrop();
    UFUNCTION(Server,Reliable) void ServerPrimary();
    UFUNCTION(Server,Reliable) void ServerSetSkin(uint8 Value);
    UFUNCTION(NetMulticast,Reliable) void MulticastSwing(float Length, bool bTool);
    UFUNCTION(NetMulticast,Unreliable) void MulticastDent(AActor* Target, FName Component, int32 Instance,
                                                           bool bWholeActor, float Amount, FVector_NetQuantize Point,
                                                           FVector_NetQuantizeNormal Direction);
    UFUNCTION(NetMulticast,Reliable) void MulticastBreak(AActor* Target, FName Component, int32 Instance,
                                                          bool bWholeActor, FVector_NetQuantize Point,
                                                          FVector_NetQuantizeNormal Direction);
};

UCLASS()
class APilotHome : public AActor
{
    GENERATED_BODY()
public:
    APilotHome();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void Use(AWalker* Walker);
    virtual void Tick(float Delta) override;
private:
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UMaterialInterface> Surface;
    UPROPERTY() TObjectPtr<UMaterialInterface> Glass;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
    UPROPERTY() TArray<TObjectPtr<class UPointLightComponent>> Lights;
    UPROPERTY(ReplicatedUsing=ApplyState) bool Open = false;
    UPROPERTY(ReplicatedUsing=ApplyState) bool Lit = true;
    // Blender house: one bit per garage door, set when it is rolled up out of the opening.
    UPROPERTY(ReplicatedUsing=ApplyState) uint8 GarageOpen = 0;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Garage;
    TArray<FVector> GarageAt;
    // Each door is GarageSections panels (Garage holds them door by door). Panels ride a track: straight up,
    // round a bend, then flat under the ceiling. All of this is in actor space, in centimetres.
    static constexpr int32 GarageSections = 4;
    // Blender house doors (front, pantry, basement, bathroom, garage to basement): one bit each, set when open.
    UPROPERTY(ReplicatedUsing=ApplyState) uint16 LeafOpen = 0;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Leaves;
    TArray<FVector> LeafSlide;     // a sliding leaf's travel in actor space (zero for a hinged door)
    TArray<FVector> LeafHinge;     // hinge edge in actor space, centimetres
    TArray<FVector> LeafAt;        // centre, for aiming
    TArray<float> LeafT;           // 0 closed .. 1 open
    void PoseLeaf(int32 I);
    TArray<FVector> GarageIn;     // per door: horizontal direction into the garage
    TArray<FVector> GarageAxis;    // per door: axis that tips a panel's top toward GarageIn
    TArray<double> GarageTop;      // per door: height of the door head
    TArray<FVector> PanelAt;       // per panel: centre when closed
    TArray<float> GarageT;         // per door: 0 closed .. 1 open, moves toward the replicated state
    void PoseGarage(int32 I);
    UFUNCTION() void ApplyState();
    void Build();
    bool BuildFromBlender();
};
