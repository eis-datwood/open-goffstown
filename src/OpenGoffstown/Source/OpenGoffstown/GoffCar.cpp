#include "GoffCar.h"
#include "GoffSettings.h"
#include "GoffMenu.h"
#include "Exploration.h"
#include "MapFeatures.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // Epic's off-road car from the Vehicle template (copied to Content/OffroadCar).
    constexpr const TCHAR* BodyPath = TEXT("/Game/Vehicles/OffroadCar/SKM_Offroad.SKM_Offroad");
    constexpr const TCHAR* AnimPath = TEXT("/Game/Vehicles/OffroadCar/Offroad_AnimBP.Offroad_AnimBP_C");
}

UGoffWheelFront::UGoffWheelFront()
{
    AxleType = EAxleType::Front;
    WheelRadius = 39; WheelWidth = 28; WheelMass = 20;
    bAffectedBySteering = true; MaxSteerAngle = 38;
    bAffectedByEngine = true; bAffectedByBrake = true; bAffectedByHandbrake = true;
    FrictionForceMultiplier = 3.f;
    SuspensionMaxRaise = 10; SuspensionMaxDrop = 10;
    SuspensionDampingRatio = .8f; SpringRate = 90;
    MaxBrakeTorque = 3000;
}

UGoffWheelRear::UGoffWheelRear()
{
    AxleType = EAxleType::Rear;
    WheelRadius = 39; WheelWidth = 28; WheelMass = 20;
    bAffectedBySteering = false;
    bAffectedByEngine = true; bAffectedByBrake = true; bAffectedByHandbrake = true;
    FrictionForceMultiplier = 4.f;
    SuspensionMaxRaise = 10; SuspensionMaxDrop = 10;
    SuspensionDampingRatio = .8f; SpringRate = 90;
    MaxBrakeTorque = 3000; MaxHandBrakeTorque = 6000;
}

namespace
{
    FCarSpec Buggy()
    {
        return {BodyPath,AnimPath,TEXT("/Game/Vehicles/OffroadCar/SM_Offroad_Body.SM_Offroad_Body"),
                TEXT("/Game/Vehicles/OffroadCar/SM_Offroad_Tire.SM_Offroad_Tire"),
                {TEXT("PhysWheel_FL"),TEXT("PhysWheel_FR"),TEXT("PhysWheel_BL"),TEXT("PhysWheel_BR")},
                {TEXT("VisWheel_FL"),TEXT("VisWheel_FR"),TEXT("VisWheel_BL"),TEXT("VisWheel_BR")},
                .75,FVector(-10,-35,185),150,230,60,1700,UGoffWheelFront::StaticClass(),UGoffWheelRear::StaticClass(),0};
    }
    FCarSpec SportBike()
    {
        FCarSpec Bike=Buggy();
        Bike.Scale=.38;
        Bike.Mass=1400;
        // Mesh units (scale .38): the rider's eye, 20 cm ahead of the chassis origin and 122 cm up,
        // above the windscreen of the Split Studios bike.
        Bike.Seat=FVector(53,0,321);
        Bike.BoomHeight=124;
        Bike.HeadX=218;   // headlight, in mesh units (scale .38): near the nose of the bike
        Bike.HeadZ=166;
        Bike.TailX=-208;  // tail lamp, in mesh units: the back of the seat cowl
        Bike.TailZ=150;
        Bike.bBike=true;
        return Bike;
    }
    FVector Q5Hub(int32 Index)
    {
        // Wheelbase 282 cm, track 160 cm. Rig origin is 11 cm above the road.
        return FVector(Index < 2 ? 141 : -141, Index % 2 ? 80 : -80, 25);
    }

    FCarSpec Q5()
    {
        FCarSpec Car{TEXT("/Game/Vehicles/SportsCar/SKM_SportsCar.SKM_SportsCar"),
                TEXT("/Game/Vehicles/SportsCar/ABP_SportsCar.ABP_SportsCar_C"),
                TEXT("/Game/Vehicles/Q5/SM_Q5.SM_Q5"),
                TEXT("/Game/Vehicles/Q5/SM_Q5Wheel.SM_Q5Wheel"),
                {TEXT("Phys_Wheel_FL"),TEXT("Phys_Wheel_FR"),TEXT("Phys_Wheel_BL"),TEXT("Phys_Wheel_BR")},
                {TEXT("Phys_Wheel_FL"),TEXT("Phys_Wheel_FR"),TEXT("Phys_Wheel_BL"),TEXT("Phys_Wheel_BR")},
                1.0,FVector(22,-37,136),185,238,66,1850,UGoffQ5WheelFront::StaticClass(),UGoffQ5WheelRear::StaticClass(),0,true};
        Car.HeadY=72; Car.HeadDrop=8; // the real lamps sit in the corners of the nose, 8 cm behind its face
        return Car;
    }
}

UGoffQ5WheelFront::UGoffQ5WheelFront() { WheelRadius = 36; WheelWidth = 24; SuspensionMaxRaise = 8; SuspensionMaxDrop = 10; SpringRate = 140; }
UGoffQ5WheelRear::UGoffQ5WheelRear() { WheelRadius = 36; WheelWidth = 24; SuspensionMaxRaise = 8; SuspensionMaxDrop = 10; SpringRate = 140; }

AGoffSportBike::AGoffSportBike(const FObjectInitializer& Init) : Super(Init,SportBike())
{
    BuildBike();
}

AGoffQ5::AGoffQ5(const FObjectInitializer& Init) : Super(Init,Q5()) {}
AGoffCar::AGoffCar(const FObjectInitializer& Init) : AGoffCar(Init,Buggy()) {}

AGoffCar::AGoffCar(const FObjectInitializer& Init, const FCarSpec& Spec) : Super(Init.SetDefaultSubobjectClass<UGoffVehicleMovement>(AWheeledVehiclePawn::VehicleMovementComponentName))
{
    ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(Spec.Body);
    ConstructorHelpers::FClassFinder<UAnimInstance> Anim(Spec.Anim);
    if (Body.Succeeded()) GetMesh()->SetSkeletalMesh(Body.Object);
    if (Anim.Succeeded()) GetMesh()->SetAnimInstanceClass(Anim.Class);
    // The skeletal mesh is suspension and wheels only. The body is a separate mesh.
    ConstructorHelpers::FObjectFinder<UStaticMesh> Shell(Spec.Hull);
    Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hull"));
    Hull->SetupAttachment(GetMesh());
    Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Shell.Succeeded()) Hull->SetStaticMesh(Shell.Object);
    if (Spec.bBike)
    {
        GetMesh()->SetVisibility(false,false);
        Hull->SetVisibility(false);
    }
    if (Spec.bCustomAxles)
    {
        // Keep the donor physics bodies, hiding the template suspension geometry.
        GetMesh()->SetVisibility(false, false);
        Hull->SetRelativeLocation(FVector(0,0,-11));
    }
    // Epic's buggy is nearly 3 m wide, so it is scaled to fit Alene Lane.
    GetMesh()->SetRelativeScale3D(FVector(Spec.Scale));
    SeatPos = Spec.Seat; BoomRest = Spec.BoomHeight;
    // The base class leaves physics off (the template turns it on in Blueprint).
    GetMesh()->BodyInstance.bSimulatePhysics = true;
    // Tires ride on the visual wheel bones the animation drives.
    ConstructorHelpers::FObjectFinder<UStaticMesh> Tire(Spec.Tire);
    const TCHAR* const* Visual = Spec.VisBones;
    for (int32 I=0;I<4;++I)
    {
        auto* Rubber = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Tire%d"),I));
        if (Spec.bCustomAxles)
        {
            Rubber->SetupAttachment(GetMesh());
            Rubber->SetRelativeLocation(Q5Hub(I));
            CustomTires.Add(Rubber);
        }
        else Rubber->SetupAttachment(GetMesh(),Visual[I]);
        Rubber->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Rubber->SetRelativeRotation(FRotator(0,Spec.TireYaw + (I % 2 ? 180 : 0),0));
        if (Spec.bBike) Rubber->SetVisibility(false);
        if (Tire.Succeeded()) Rubber->SetStaticMesh(Tire.Object);
    }
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    bReplicates = true;
    SetNetUpdateFrequency(60.f);      // smoother car for other screens
    SetMinNetUpdateFrequency(30.f);
    SetReplicateMovement(true);

    auto* Move = CastChecked<UChaosWheeledVehicleMovementComponent>(GetVehicleMovement());
    const TCHAR* const* Bones = Spec.PhysBones;
    Move->WheelSetups.SetNum(4);
    for (int32 I=0;I<4;++I)
    {
        Move->WheelSetups[I].BoneName = Bones[I];
        if (Spec.bCustomAxles && Body.Succeeded())
        {
            const FVector Rest = Body.Object->GetComposedRefPoseMatrix(Bones[I]).GetOrigin();
            Move->WheelSetups[I].AdditionalOffset = Q5Hub(I) - Rest;
        }
        Move->WheelSetups[I].WheelClass = I < 2 ? Spec.Front : Spec.Rear;
    }
    Move->DifferentialSetup.DifferentialType = EVehicleDifferential::AllWheelDrive;
    // An empty torque curve means no torque at all, so give it a plain engine curve.
    FRichCurve* Curve = Move->EngineSetup.TorqueCurve.GetRichCurve();
    Curve->Reset();
    const float Pull[][2] = {{0,.9f},{1500,.95f},{3000,1.f},{4500,.85f},{5500,.5f}};
    for (const auto& Key : Pull) Curve->AddKey(Key[0],Key[1]);
    Move->EngineSetup.MaxTorque = 800;
    Move->EngineSetup.MaxRPM = 5500;
    Move->EngineSetup.EngineRevUpMOI = 1.5f;
    Move->bReverseAsBrake = true;
    Move->Mass = Spec.Mass;
    Move->DragCoefficient = Spec.bCustomAxles ? .32f : .4f;
    Move->TransmissionSetup.FinalRatio = 4.f;
    if (Spec.bCustomAxles) Move->EngineSetup.MaxTorque = 370.f;
    if (Spec.bBike)
    {
        // Same engine redline and wheel radius as the buggy. Taller top gear.
        Move->TransmissionSetup.FinalRatio=4.f/2.5f;

        Move->ChassisWidth=55;
        Move->ChassisHeight=95;
        Move->EngineSetup.MaxTorque=750;
        Move->bEnableCenterOfMassOverride=true;
        Move->CenterOfMassOverride=FVector(4,0,6);
        Move->InertiaTensorScale=FVector(2,3,2);
        Move->DragCoefficient=.045f;
        Move->EngineSetup.EngineRevUpMOI=.6f;
    }
    // Steady handling: more drive to the front, steering that eases off with speed.
    Move->DifferentialSetup.FrontRearSplit = .4f;
    FRichCurve* Lock = Move->SteeringSetup.SteeringCurve.GetRichCurve();
    Lock->Reset();
    const float Eased[][2] = {{0,1.f},{15,.7f},{40,.35f},{80,.2f},{120,.12f}};
    for (const auto& Key : Eased) Lock->AddKey(Key[0],Key[1]);

    if (Spec.bBike)
    {
        Lock->AddKey(200,.045f);
        Lock->AddKey(500,.014f);
    }
    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
    Boom->SetupAttachment(GetMesh());
    Boom->TargetArmLength = 650;
    Boom->SetRelativeLocation(FVector(0,0,Spec.BoomHeight));
    Boom->SocketOffset = FVector::ZeroVector;
    Boom->bUsePawnControlRotation = true;
    // The chase pivot follows the car's position but stays upright in the world, so a car
    // on its roof does not drag the camera underground.
    Boom->SetUsingAbsoluteLocation(true);
    Boom->bEnableCameraLag = false; // UpdateChase filters the pivot independently per axis.
    Boom->bDoCollisionTest = true;
    Eyes = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eyes->SetupAttachment(Boom,USpringArmComponent::SocketName);
    Eyes->PostProcessSettings.bOverride_MotionBlurAmount = true;
    Eyes->PostProcessSettings.MotionBlurAmount = 0;

    // Bikes have one headlight on the centre line. Cars have a pair. Each car also has tail lamps that
    // glow dimly with the headlights and brightly under braking.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Lens(TEXT("/Engine/BasicShapes/Cube.Cube"));
    const double TailAt = Spec.TailX != 0 ? Spec.TailX : -Spec.HeadX*.97, TailUp = Spec.TailX != 0 ? Spec.TailZ : Spec.HeadZ + 24;
    for (double Side : (Spec.bBike ? TArray<double>{0.} : TArray<double>{-60.,60.}))
    {
        const FString Name = FString::Printf(TEXT("Tail%d"),Side<0);
        auto* Glow = CreateDefaultSubobject<UPointLightComponent>(*(Name + TEXT("Glow")));
        Glow->SetupAttachment(GetMesh());
        Glow->SetRelativeLocation(FVector(TailAt - 6,Side*1.05,TailUp));
        Glow->SetIntensityUnits(ELightUnits::Candelas);
        Glow->SetLightColor(FLinearColor(1.f,.02f,.02f));
        Glow->SetAttenuationRadius(220);
        Glow->SetCastShadows(false);
        Glow->SetVisibility(false);
        TailGlows.Add(Glow);
        auto* Piece = CreateDefaultSubobject<UStaticMeshComponent>(*(Name + TEXT("Lens")));
        Piece->SetupAttachment(GetMesh());
        Piece->SetStaticMesh(Lens.Object);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCastShadow(false);
        Piece->SetRelativeLocation(FVector(TailAt,Side*1.05,TailUp));
        // 12 by 4 by 4 cm for a bike, wider on a car, in mesh units.
        Piece->SetRelativeScale3D(FVector(.04,Spec.bBike ? .07 : .22,.05)/Spec.Scale*1.f);
        TailLenses.Add(Piece);
    }
    for (double Side : (Spec.bBike ? TArray<double>{0.} : TArray<double>{-Spec.HeadY,Spec.HeadY}))
    {
        USpotLightComponent* Lamp = CreateDefaultSubobject<USpotLightComponent>(*FString::Printf(TEXT("Lamp%d"),Side<0));
        Lamp->SetupAttachment(GetMesh());
        Lamp->SetRelativeLocation(FVector(Spec.HeadX-Spec.HeadDrop,Spec.bBike ? Side*.15 : Side,Spec.HeadZ));
        Lamp->SetRelativeRotation(FRotator(-1.5,0,0));
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(22000);
        Lamp->SetAttenuationRadius(10000);
        Lamp->SetSourceRadius(6);
        Lamp->SetSoftSourceRadius(25);
        Lamp->SetInnerConeAngle(3);
        Lamp->SetOuterConeAngle(42);
        Lamp->SetVisibility(false);
        Lamps.Add(Lamp);
    }
}

void AGoffCar::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AGoffCar,Driver);
    DOREPLIFETIME(AGoffCar,Passenger);
    DOREPLIFETIME(AGoffCar,bLamps);
    DOREPLIFETIME(AGoffCar,bBraking);
}

float AGoffCar::SpeedKmh() const { return FMath::Abs(GetVehicleMovement()->GetForwardSpeed())*.036f; }

void AGoffCar::PossessedBy(AController* NewController)
{
    Super::PossessedBy(NewController);
    // Leaving sets the parking brake; getting back in must release it, or the wheels
    // spin against it until Space is tapped.
    Gas = Brake = Steer = 0; bHand = false;
    GetVehicleMovement()->SetHandbrakeInput(false);
    if (bParkedDamped && GetMesh()) { GetMesh()->SetLinearDamping(.01f); GetMesh()->SetAngularDamping(0.f); bParkedDamped = false; }
}

void AGoffCar::UnPossessed()
{
    if (auto* PC = Cast<APlayerController>(Controller))
        if (auto* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
            if (Controls) Sub->RemoveMappingContext(Controls);
    Super::UnPossessed();
    Gas = Brake = Steer = 0; bHand = true;
    GetVehicleMovement()->SetThrottleInput(0);
    GetVehicleMovement()->SetBrakeInput(0);
    GetVehicleMovement()->SetSteeringInput(0);
    GetVehicleMovement()->SetHandbrakeInput(true);
}

void AGoffCar::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    auto* Player = CastChecked<APlayerController>(Controller)->GetLocalPlayer();
    auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player);
    auto* Bindings = CastChecked<UEnhancedInputComponent>(Input);
    if (!Subsystem) return;
    if (Controls) Subsystem->RemoveMappingContext(Controls);
    Bindings->ClearBindingsForObject(this);
    Controls = NewObject<UInputMappingContext>(this);
    auto Action = [&](FKey Key)
    {
        auto* A = NewObject<UInputAction>(Controls);
        A->ValueType = EInputActionValueType::Axis1D;
        Controls->MapKey(A,Key);
        return A;
    };
    // Which: 0 gas, 1 brake/reverse, 2 left, 3 right, 4 handbrake.
    using GoffSettings::EBind;
    const TPair<FKey,int32> Keys[] = {{GoffSettings::Key(EBind::Forward),0},{EKeys::Up,0},{GoffSettings::Key(EBind::Back),1},{EKeys::Down,1},
                                      {GoffSettings::Key(EBind::Left),2},{EKeys::Left,2},{GoffSettings::Key(EBind::Right),3},{EKeys::Right,3},{GoffSettings::Key(EBind::Jump),4},{EKeys::Gamepad_FaceButton_Bottom,4}};
    for (const auto& Pair : Keys)
    {
        auto* A = Action(Pair.Key);
        Bindings->BindAction(A,ETriggerEvent::Started,this,&AGoffCar::Drive,Pair.Value,true);
        Bindings->BindAction(A,ETriggerEvent::Completed,this,&AGoffCar::Drive,Pair.Value,false);
    }
    Bindings->BindAction(Action(EKeys::Escape),ETriggerEvent::Started,this,&AGoffCar::OpenMenu);
    Bindings->BindAction(Action(EKeys::MouseX),ETriggerEvent::Triggered,this,&AGoffCar::Axis,0);
    Bindings->BindAction(Action(EKeys::MouseY),ETriggerEvent::Triggered,this,&AGoffCar::Axis,1);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Leave)),ETriggerEvent::Started,this,&AGoffCar::Leave);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Use)),ETriggerEvent::Started,this,&AGoffCar::Leave);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::View)),ETriggerEvent::Started,this,&AGoffCar::ToggleView);
    for (const FKey& Key : {EKeys::PageUp,EKeys::MouseScrollUp})
        Bindings->BindAction(Action(Key),ETriggerEvent::Started,this,&AGoffCar::ZoomFollow,-1);
    for (const FKey& Key : {EKeys::PageDown,EKeys::MouseScrollDown})
        Bindings->BindAction(Action(Key),ETriggerEvent::Started,this,&AGoffCar::ZoomFollow,1);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Flip)),ETriggerEvent::Started,this,&AGoffCar::ServerRight);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Home)),ETriggerEvent::Started,this,&AGoffCar::ServerHome);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Lights)),ETriggerEvent::Started,this,&AGoffCar::Lights);
    // Controller: RT gas, LT brake, left stick steer (read in Tick), A handbrake, right stick look,
    // X exit, Y view, bumpers zoom, D-pad up unstick / down return home / left lights, Start menu.
    Bindings->BindAction(Action(EKeys::Gamepad_RightX),ETriggerEvent::Triggered,this,&AGoffCar::Look,0);
    Bindings->BindAction(Action(EKeys::Gamepad_RightY),ETriggerEvent::Triggered,this,&AGoffCar::Look,1);
    Bindings->BindAction(Action(EKeys::Gamepad_FaceButton_Left),ETriggerEvent::Started,this,&AGoffCar::Leave);
    Bindings->BindAction(Action(EKeys::Gamepad_FaceButton_Top),ETriggerEvent::Started,this,&AGoffCar::ToggleView);
    Bindings->BindAction(Action(EKeys::Gamepad_LeftShoulder),ETriggerEvent::Started,this,&AGoffCar::ZoomFollow,-1);
    Bindings->BindAction(Action(EKeys::Gamepad_RightShoulder),ETriggerEvent::Started,this,&AGoffCar::ZoomFollow,1);
    Bindings->BindAction(Action(EKeys::Gamepad_DPad_Up),ETriggerEvent::Started,this,&AGoffCar::ServerRight);
    Bindings->BindAction(Action(EKeys::Gamepad_DPad_Down),ETriggerEvent::Started,this,&AGoffCar::ServerHome);
    Bindings->BindAction(Action(EKeys::Gamepad_DPad_Left),ETriggerEvent::Started,this,&AGoffCar::Lights);
    Bindings->BindAction(Action(EKeys::Gamepad_Special_Right),ETriggerEvent::Started,this,&AGoffCar::OpenMenu);
    Subsystem->AddMappingContext(Controls,0);
}

// Seat look turns a head, chase look turns the camera, so they need different speeds.
void AGoffCar::Look(const FInputActionValue& Value,int32 Direction)
{
    const float Rate = bSeatView && !bRolloverView ? 170.f : 50.f;
    Axis(FInputActionValue(Value.Get<float>()*Rate*GetWorld()->GetDeltaSeconds()),Direction);
}

void AGoffCar::Axis(const FInputActionValue& Value,int32 Direction)
{
    const float Amount = Value.Get<float>();
    if (FMath::Abs(Amount) > .01f) LastLook = GetWorld()->GetTimeSeconds();
    if (bSeatView && !bRolloverView)
    {
        // Head turn inside the cabin, in the car's own frame so the view rolls with it.
        if (Direction == 0) SeatLook.Yaw = FMath::Clamp(SeatLook.Yaw + Amount*.7,-140.,140.);
        else SeatLook.Pitch = FMath::Clamp(SeatLook.Pitch + (GoffSettings::bInvertLook ? -Amount : Amount)*.7,-75.,75.);
        return;
    }
    if (Direction == 0) AddControllerYawInput(Amount);
    else AddControllerPitchInput(GoffSettings::bInvertLook ? Amount : -Amount);
}

void AGoffCar::ReleaseDriveInput()
{
    Gas = Brake = Steer = SteerNow = 0;
    bHand = false;
}

void AGoffCar::OpenMenu()
{
    if (auto* GI = Cast<UGoffGameInstance>(GetGameInstance()))
    {
        ReleaseDriveInput();
        GI->ShowMenu(true);
    }
}

void AGoffCar::Drive(int32 Which,bool Down)
{
    const float On = Down ? 1.f : 0.f;
    switch (Which)
    {
        case 0: Gas = On; break;
        case 1: Brake = On; break;
        case 2: Steer = Down ? -1.f : (Steer < 0 ? 0.f : Steer); break;
        case 3: Steer = Down ? 1.f : (Steer > 0 ? 0.f : Steer); break;
        case 4: bHand = Down; break;
    }
}

void AGoffCar::Tick(float Delta)
{
    Super::Tick(Delta);
#if WITH_EDITOR
    if (IsValid(Passenger) && FParse::Param(FCommandLine::Get(),TEXT("CheckRideNet")))
        UE_LOG(LogTemp,Display,TEXT("RideFrame %.5f %.2f %.2f %.2f"),Delta,GetActorLocation().Y,GetVelocity().Y,GetMesh()->GetLinearDamping());
#endif
    // Bone animation only accounts for suspension travel, not the axle offsets.
    if (!CustomTires.IsEmpty() && GetNetMode() != NM_DedicatedServer)
    {
        const auto* Vehicle = CastChecked<UChaosWheeledVehicleMovementComponent>(GetVehicleMovement());
        for (int32 I=0; I<CustomTires.Num() && I<Vehicle->Wheels.Num(); ++I)
        {
            if (const UChaosVehicleWheel* Wheel = Vehicle->Wheels[I])
            {
                const FVector Hub = Q5Hub(I) - Wheel->GetSuspensionAxis() * Wheel->GetSuspensionOffset();
                CustomTires[I]->SetRelativeLocationAndRotation(Hub, FRotator(Wheel->GetRotationAngle(),Wheel->GetSteerAngle(),0));
            }
        }
    }
    // A simulated proxy parked before the driver joined also has heavy damping.
    // Release it on every machine, even though only authority supplies inputs.
    if (bParkedDamped && (GetController() || IsValid(Driver)))
    {
        GetMesh()->SetLinearDamping(.01f);
        GetMesh()->SetAngularDamping(0.f);
        bParkedDamped = false;
    }
    if (IsLocallyControlled() || (HasAuthority() && Driver && !GetController()))
    {
        // Ease the wheel toward the key instead of snapping to full lock.
        // Controller triggers and stick add to the keyboard values.
        float PadGas = 0, PadBrake = 0, PadSteer = 0;
        if (const auto* PC = Cast<APlayerController>(Controller); PC && PC->IsLocalController())
            if (const auto* Menu = Cast<UGoffGameInstance>(GetGameInstance()); Menu && !Menu->IsMenuOpen())
            {
                PadGas = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis);
                PadBrake = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
                PadSteer = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
            }
        const float Throttle = FMath::Max(Gas,PadGas), Braking = FMath::Max(Brake,PadBrake);
        const float Aim = FMath::Clamp(Steer + PadSteer,-1.f,1.f);
        SteerNow = FMath::FInterpConstantTo(SteerNow,Aim,Delta,Aim == 0 ? 4.f : 2.2f);
        auto* Move = GetVehicleMovement();
        Move->SetThrottleInput(Throttle);
        Move->SetBrakeInput(Braking);
        Move->SetSteeringInput(SteerNow);
        const auto* GI = Cast<UGoffGameInstance>(GetGameInstance());
        Move->SetHandbrakeInput(bHand || (Controller && GI && GI->IsMenuOpen()));
        if (HasAuthority())
        {
            const bool bStopping = Braking > .05f || bHand;
            if (bStopping != bBraking) { bBraking = bStopping; ApplyLamps(); }
        }
    }
    else if (!GetController() && !IsValid(Driver))
    {
        if (HasAuthority() && bBraking) { bBraking = false; ApplyLamps(); }
        // Parked and empty: every wheel locked, so a push or a bump cannot spin them freely.
        auto* Move = GetVehicleMovement();
        Move->SetThrottleInput(0); Move->SetSteeringInput(0);
        Move->SetBrakeInput(1); Move->SetHandbrakeInput(true);
        // Hold it against a slope: heavy damping while it is nearly still (a hard push still moves it).
        if (UPrimitiveComponent* Body = GetMesh())
            if (Body->GetPhysicsLinearVelocity().Size() < 60.f) { Body->SetLinearDamping(6.f); Body->SetAngularDamping(6.f); bParkedDamped = true; }
    }
    // At the tall final ratio add thrust at the centre of mass to avoid
    // wheelies. Taper near 2.5 times the buggy's measured 202 km/h.
    if (IsA<AGoffSportBike>() && HasAuthority() && Driver && Gas>0 && Brake<=0 && !bHand && SpeedKmh()>40 && GetActorUpVector().Z>.75)
    {
        const double Speed=GetVelocity().Dot(GetActorForwardVector());
        constexpr double BikeLimit=2.5*202.4/.036;
        const double Assist=FMath::Clamp((BikeLimit-Speed)*3.,0.,410.);
        if (Speed>0) GetMesh()->AddForce(GetActorForwardVector()*Assist,NAME_None,true);
    }
    // Like most driving games: after a moment without mouse input the view swings back
    // behind (or ahead of) the car so you can see where you are going.
    UpdateChase(Delta);
    const bool bOutside = NeedsOutsideView(bRolloverView);
    if (bOutside != bRolloverView)
    {
        bRolloverView = bOutside;
        ApplyCameraMode();
        if (auto* PC = Cast<APlayerController>(Controller))
            PC->SetControlRotation(FRotator(-15,GetActorRotation().Yaw,0));
    }
    if (!bSeatView || bRolloverView)
        Boom->SetWorldLocation(ChasePivot());
    if (bSeatView && !bRolloverView)
    {
        if (auto* PC = Cast<APlayerController>(Controller); PC && PC->IsLocalController())
        {
            float Dx = 0, Dy = 0;
            PC->GetInputMouseDelta(Dx,Dy);
            if (FMath::Abs(Dx) + FMath::Abs(Dy) > .01f) LastLook = GetWorld()->GetTimeSeconds();
            if (GetWorld()->GetTimeSeconds() - LastLook > 1.2 && SpeedKmh() > 2)
                SeatLook = FMath::RInterpTo(SeatLook,FRotator(-3,0,0),Delta,2.5f);
        }
        Boom->SetRelativeRotation(SeatLook);
    }
    else if (auto* PC = Cast<APlayerController>(Controller); PC && PC->IsLocalController()
        && SpeedKmh() > 2)
    {
        float Dx = 0, Dy = 0;
        PC->GetInputMouseDelta(Dx,Dy);
        if (FMath::Abs(Dx) + FMath::Abs(Dy) > .01f) LastLook = GetWorld()->GetTimeSeconds();
        if (GetWorld()->GetTimeSeconds() - LastLook > 1.2)
        {
        const FRotator Now = PC->GetControlRotation();
        const FRotator Goal(-15,GetActorRotation().Yaw,0);
        PC->SetControlRotation(FMath::RInterpTo(Now,Goal,Delta,2.5f));
        }
    }
    // Mailboxes give way to a car at speed: it ploughs through and they burst apart.
    if (HasAuthority() && SpeedKmh() > 12)
    {
        const FTransform Frame = GetActorTransform();
        const FVector Velocity = GetVelocity();
        for (TActorIterator<AMailbox> It(GetWorld());It;++It)
        {
            if (It->IsSmashed()) continue;
            const FVector Local = Frame.InverseTransformPositionNoScale(It->GetActorLocation());
            if (FMath::Abs(Local.X) < 330 && FMath::Abs(Local.Y) < 150 && FMath::Abs(Local.Z) < 220)
                It->Smash(Velocity.GetSafeNormal() + FVector(0,0,.4),FMath::Clamp(SpeedKmh()/40,.6f,2.5f));
        }
    }
    // Righting a flipped car: after it has sat on its side or roof for a while (or when R is
    // pressed) it is eased upright over a moment instead of being snapped.
    if (HasAuthority())
    {
        const bool bFlipped = GetActorUpVector().Z < .35 && SpeedKmh() < 8;
        FlippedFor = bFlipped ? FlippedFor + Delta : 0;
        if (RightT < 0 && (Controller || IsValid(Driver) || IsValid(Passenger) || IsA<AGoffSportBike>()) && FlippedFor > 1.5) StartRight();
        if (RightT >= 0)
        {
            RightT += Delta/.8f;
            const float A = FMath::SmoothStep(0.f,1.f,FMath::Min(RightT,1.f));
            const FQuat Turn = FQuat::Slerp(RightFrom,FQuat(FRotator(0,RightFrom.Rotator().Yaw,0)),A);
            const FVector Where = RightAt + FVector(0,0,110*FMath::Sin(A*PI) + 40*A);
            SetActorLocationAndRotation(Where,Turn,false,nullptr,ETeleportType::TeleportPhysics);
            GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
            GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
            if (RightT >= 1) { RightT = -1; FlippedFor = 0; }
        }
    }
}

// Filter the chassis once for both the possessed pawn and attached riders.
// The seat and mouse look stay unfiltered. Reset on teleports and rollovers.
void AGoffCar::UpdateChase(float Delta)
{
    const FVector Center = GetMesh()->GetComponentLocation();
    const double Yaw = GetActorRotation().Yaw;
    if (Delta <= 0 || bRolloverView || NeedsOutsideView(false) ||
        FVector::DistSquared(Center,ChaseCenter) > FMath::Square(500.0))
    {
        ChaseCenter = Center;
        FollowYaw = Yaw;
        return;
    }

    // On a joined client the car arrives in uneven steps. Filtering the camera against those steps makes the
    // car itself wobble on screen in third person, so hold the camera rigidly to the car there.
    if (!HasAuthority())
    {
        ChaseCenter = Center;
        FollowYaw = FRotator::NormalizeAxis(Yaw + FMath::FindDeltaAngleDegrees(Yaw,FollowYaw) * FMath::Exp(-6.0 * Delta));
        return;
    }

    // Quick planar tracking avoids pulling far behind at speed. Absorb short
    // suspension kicks but limit height error on sustained grades.
    FVector Lag = ((ChaseCenter - Center) * FMath::Exp(-14.0 * Delta)).GetClampedToMaxSize2D(85.0);
    Lag.Z = FMath::Clamp((ChaseCenter.Z - Center.Z) * FMath::Exp(-3.5 * Delta), -35.0, 35.0);
    ChaseCenter = Center + Lag;
    FollowYaw = FRotator::NormalizeAxis(Yaw + FMath::FindDeltaAngleDegrees(Yaw,FollowYaw) * FMath::Exp(-6.0 * Delta));
}

void AGoffCar::ToggleView()
{
    bSeatView = !bSeatView;
    ApplyCameraMode();
}

void AGoffCar::ZoomFollow(int32 Step)
{
    if (bSeatView || bRolloverView) return;
    FollowDistance = GoffSettings::StepFollowZoom(FollowDistance,Step,true);
    Boom->TargetArmLength = FollowDistance;
}

FVector AGoffCar::SeatEye(const AWalker* Rider) const
{
    FVector Eye = SeatPos;
    if (IsPassenger(Rider)) Eye.Y = -Eye.Y;
    return GetMesh()->GetComponentTransform().TransformPosition(Eye);
}

void AGoffCar::ApplyCameraMode()
{
    const bool bInside = bSeatView && !bRolloverView;
    Boom->SetUsingAbsoluteLocation(!bInside);
    Boom->TargetArmLength = bInside ? 0 : bRolloverView ? 650 : FollowDistance;
    Boom->bDoCollisionTest = !bRolloverView;
    Boom->bUsePawnControlRotation = !bInside;
    if (bInside)
    {
        SeatLook = FRotator(-3,0,0);
        Boom->SetRelativeLocationAndRotation(SeatPos,SeatLook);
    }
    else
    {
        Boom->SetWorldLocation(ChasePivot());
        Boom->SetRelativeRotation(FRotator::ZeroRotator);
    }
}

void AGoffCar::BeginPlay()
{
    // Only authority feeds unpossessed cars. Proxies consume replicated Chaos inputs.
    GetVehicleMovement()->SetRequiresControllerForInputs(!HasAuthority());
    Super::BeginPlay();
    UpdateChase(0);
    ApplyLamps();
    Home = GetActorTransform();   // where it was parked, for the return key
    GetMesh()->BodyInstance.bNotifyRigidBodyCollision = true;
    GetMesh()->OnComponentHit.AddDynamic(this,&AGoffCar::LogHit);
}

void AGoffCar::LogHit(UPrimitiveComponent* Comp,AActor* Other,UPrimitiveComponent* OtherComp,FVector Impulse,const FHitResult& Hit)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastHitLog < .25 || FMath::Abs(Hit.ImpactNormal.Z) > .7) return;
    LastHitLog = Now;
    UE_LOG(LogTemp,Display,TEXT("CarHit: %s / %s at %.0f,%.0f,%.0f normal %.2f,%.2f,%.2f speed %.0f"),
        Other ? *Other->GetClass()->GetName() : TEXT("?"),OtherComp ? *OtherComp->GetName() : TEXT("?"),
        Hit.ImpactPoint.X,Hit.ImpactPoint.Y,Hit.ImpactPoint.Z,Hit.ImpactNormal.X,Hit.ImpactNormal.Y,Hit.ImpactNormal.Z,GetVelocity().Size());
}

void AGoffCar::StartRight()
{
    if (RightT >= 0) return;
    RightT = 0;
    RightFrom = GetActorQuat();
    RightAt = GetActorLocation();
    // Upright but wedged: back out a couple of meters as it is lifted.
    if (GetActorUpVector().Z >= .35) RightAt -= GetActorForwardVector()*250;
}

void AGoffCar::ServerHome_Implementation()
{
    RightT = -1; FlippedFor = 0;
    SetActorTransform(Home,false,nullptr,ETeleportType::TeleportPhysics);
    UpdateChase(0);
    GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
    GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
}

void AGoffCar::ServerRight_Implementation() { StartRight(); }

void AGoffCar::NetCommand(int32 Which)
{
    if (Which == 0) StartRight();
    else if (Which == 1) ServerHome_Implementation();
    else ServerLamps_Implementation(!bLamps);
}

void AGoffCar::Lights() { ServerLamps(!bLamps); }
void AGoffCar::ServerLamps_Implementation(bool On) { bLamps = On; ApplyLamps(); }
void AGoffCar::ApplyLamps()
{
    for (auto& Lamp : Lamps) Lamp->SetVisibility(bLamps);
    // Tail lamps: off, dim running lamps with the headlights, bright when the brakes are on.
    const int32 State = bBraking ? 2 : bLamps ? 1 : 0;
    if (TailPaint.IsEmpty() && GetNetMode() != NM_DedicatedServer)
    {
        auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        for (auto& Piece : TailLenses)
        {
            auto* Paint = Base ? UMaterialInstanceDynamic::Create(Base,this) : nullptr;
            if (Paint) Piece->SetMaterial(0,Paint);
            TailPaint.Add(Paint);
        }
    }
    for (auto& Glow : TailGlows)
    {
        Glow->SetVisibility(State > 0);
        Glow->SetIntensity(State == 2 ? 220.f : 25.f);
    }
    for (auto& Paint : TailPaint)
        if (Paint) Paint->SetVectorParameterValue(TEXT("Color"),State == 2 ? FLinearColor(.6f,.005f,.005f) : State == 1 ? FLinearColor(.2f,0.f,0.f) : FLinearColor(.04f,0.f,0.f));
}

void AGoffCar::PawnClientRestart()
{
    Super::PawnClientRestart();
    LocalBoardedAt = FPlatformTime::Seconds();
    UE_LOG(LogTemp,Display,TEXT("Car: client took the wheel (local=%d, input=%d)"),IsLocallyControlled(),InputComponent != nullptr);
}

void AGoffCar::Release(AWalker* Walker)
{
    if (!HasAuthority()) return;
    if (Walker == Driver)
    {
        Driver = nullptr;
        if (!GetController())
        {
            Gas = Brake = Steer = SteerNow = 0; bHand = true;
            GetVehicleMovement()->SetThrottleInput(0); GetVehicleMovement()->SetBrakeInput(0);
            GetVehicleMovement()->SetSteeringInput(0); GetVehicleMovement()->SetHandbrakeInput(true);
        }
    }
    if (Walker == Passenger) Passenger = nullptr;
}

bool AGoffCar::HasFreeSeat() const
{
    return !IsValid(Driver) || (!IsA<AGoffSportBike>() && !IsValid(Passenger));
}

void AGoffCar::Enter(AWalker* Walker)
{
    if (!HasAuthority() || !Walker || Walker->Ride.IsValid() || !HasFreeSeat()) return;
    auto* PC = Cast<APlayerController>(Walker->GetController());
    if (!PC) return;
    // Prefer the approached side, but an exit can put us on the occupied side.
    const bool bLeft = !IsValid(Driver) && (IsA<AGoffSportBike>() || IsValid(Passenger) ||
        FVector::DotProduct(Walker->GetActorLocation() - GetActorLocation(),GetActorRightVector()) < 0);
    BoardedAt = GetWorld()->GetTimeSeconds();
    Walker->SetActorEnableCollision(false);
    Walker->SetSeated(true);
    Walker->GetCharacterMovement()->DisableMovement();
    Walker->Ride = this;
    if (bLeft)
    {
        Driver = Walker;
        Walker->AttachToComponent(GetMesh(),FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        Walker->SetActorRelativeLocation(FVector(SeatPos.X,SeatPos.Y,SeatPos.Z-70));
        if (GetNetMode() == NM_Standalone)
        {
            PC->Possess(this);
            // Possess resets control rotation after PossessedBy returns.
            PC->SetControlRotation(FRotator(-15,GetActorRotation().Yaw,0));
        }
    }
    else
    {
        Passenger = Walker;
        // Sit in the right seat. The walker keeps its own camera, so the passenger can look around.
        Walker->AttachToComponent(GetMesh(),FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        Walker->SetActorRelativeLocation(FVector(SeatPos.X,-SeatPos.Y,SeatPos.Z-70));
        PC->SetControlRotation(FRotator(0,GetActorRotation().Yaw,0));
    }
}

void AGoffCar::ApplyDriverOutfitPreference()
{
    if (GetNetMode() == NM_Standalone && IsLocallyControlled() && IsValid(Driver))
        Driver->ApplyPreferredOutfit();
}

void AGoffCar::Leave() { if (FPlatformTime::Seconds() - LocalBoardedAt < .7) return; ServerLeave(); }

void AGoffCar::ServerLeave_Implementation() { if (GetWorld()->GetTimeSeconds() - BoardedAt < .6) return; Exit(Driver); }

void AGoffCar::Exit(AWalker* Walker)
{
    if (!HasAuthority() || !Walker) return;
    const bool bDriver = Walker == Driver;
    // Step out on your own side, as far as there is room: inside a garage the open floor is close to the
    // car, outside it is farther. The ground must be near the car's own level and the capsule must fit.
    FCollisionQueryParams Ignore(NAME_None,false,this);
    Ignore.AddIgnoredActor(Walker);
    const float Half = Walker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const float Rad = Walker->GetCapsuleComponent()->GetScaledCapsuleRadius();
    const FVector Origin = GetActorLocation();
    FVector Spot = Origin + FVector(0,0,250);
    bool bFound = false;
    const float Sides[2] = { bDriver ? -1.f : 1.f, bDriver ? 1.f : -1.f };
    const float Dists[7] = { 260,200,150,120,330,420,90 };
    for (int32 Pass = 0; Pass < 2 && !bFound; ++Pass)
        for (float Dist : Dists)
        {
            const FVector Side = Origin + GetActorRightVector()*(Sides[Pass]*Dist);
            FHitResult Ground;
            if (!GetWorld()->LineTraceSingleByChannel(Ground,FVector(Side.X,Side.Y,Origin.Z + 120),FVector(Side.X,Side.Y,Origin.Z - 150),ECC_WorldStatic,Ignore)) continue;
            if (Ground.ImpactNormal.Z < .7f) continue;
            const FVector Try = Ground.ImpactPoint + FVector(0,0,Half + 4);
            if (GetWorld()->OverlapBlockingTestByChannel(Try,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Rad,Half),Ignore)) continue;
            Spot = Try; bFound = true; break;
        }
    const FRotator Facing(0,GetActorRotation().Yaw,0);
    Walker->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Walker->SetActorScale3D(FVector::OneVector);
    // The walker was standing on the car's mesh: forget it as the ground, or its position stays relative to the car.
    Walker->SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
    Walker->SetActorLocationAndRotation(Spot,Facing,false,nullptr,ETeleportType::TeleportPhysics);
    Walker->HoldUse(.8f);
    Walker->SetActorEnableCollision(true);
    Walker->SetSeated(false);
    Walker->SetActorHiddenInGame(false);
    Walker->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Walker->Ride = nullptr;
    Walker->ForceNetUpdate();
    auto* PC = Cast<APlayerController>(bDriver && GetController() ? GetController() : Walker->GetController());
    if (bDriver)
    {
        Driver = nullptr;
        if (GetController()) { if (PC) PC->Possess(Walker); }
        else
        {
            Gas = Brake = Steer = SteerNow = 0; bHand = true;
            GetVehicleMovement()->SetThrottleInput(0); GetVehicleMovement()->SetBrakeInput(0);
            GetVehicleMovement()->SetSteeringInput(0); GetVehicleMovement()->SetHandbrakeInput(true);
        }
    }
    else Passenger = nullptr;
    if (PC) PC->SetControlRotation(Facing);
    Walker->ClientResumeWalking(Walker->GetActorLocation(),Facing);
}
