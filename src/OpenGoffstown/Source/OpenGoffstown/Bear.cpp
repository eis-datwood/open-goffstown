#include "Bear.h"
#include "Exploration.h"
#include "GoffEvents.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

AGoffBear::AGoffBear()
{
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = true;
    SetReplicateMovement(true);
    NetUpdateFrequency = 30;
    SetNetCullDistanceSquared(1.0e9);
    bUseControllerRotationYaw = false;
    GetCapsuleComponent()->InitCapsuleSize(48.f,135.f);
    GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));
    auto* Move = GetCharacterMovement();
    Move->MaxWalkSpeed = WalkSpeed;
    Move->MaxStepHeight = 45.f;
    Move->bOrientRotationToMovement = false;
    Move->bRunPhysicsWithNoController = true;   // no controller drives a bear, so let it walk on its own
    Move->RotationRate = FRotator(0,70,0);
    Move->BrakingDecelerationWalking = 800.f;
    GetMesh()->SetRelativeLocation(FVector(0,0,-135));
    GetMesh()->SetRelativeRotation(FRotator(0,-90,0));   // the rig faces its own +Y
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    GetMesh()->bPauseAnims = false;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for (bool Left : {true,false})
    {
        const FName Bone = Left ? TEXT("eye_L") : TEXT("eye_R");
        auto* Eye = CreateDefaultSubobject<UStaticMeshComponent>(Left ? TEXT("EyeL") : TEXT("EyeR"));
        Eye->SetupAttachment(GetMesh(),Bone);
        Eye->SetStaticMesh(Ball.Object);
        Eye->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Eye->SetCastShadow(false);
        Eye->SetRelativeScale3D(FVector(.03f));
        auto* Glow = CreateDefaultSubobject<UPointLightComponent>(Left ? TEXT("GlowL") : TEXT("GlowR"));
        Glow->SetupAttachment(Eye);
        Glow->SetIntensityUnits(ELightUnits::Candelas);
        Glow->SetIntensity(1.2f);
        Glow->SetLightColor(FLinearColor(1.f,.03f,.02f));
        Glow->SetAttenuationRadius(60.f);
        Glow->SetCastShadows(false);
        (Left ? EyeL : EyeR) = Eye;
        (Left ? GlowL : GlowR) = Glow;
    }
}

void AGoffBear::BeginPlay()
{
    Super::BeginPlay();
    // The pack is private and git-ignored, so load it by path when the bear appears.
    if (auto* Skin = LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/OpenGoffstown/PrivateFalseBear/SK_FalseBear.SK_FalseBear")))
    {
        GetMesh()->SetSkeletalMesh(Skin);
        if (auto* Paint = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenGoffstown/PrivateFalseBear/M_FalseBear.M_FalseBear")))
            GetMesh()->SetMaterial(0,Paint);
        Walk = LoadObject<UAnimSequence>(nullptr,TEXT("/Game/OpenGoffstown/PrivateFalseBear/SK_FalseBear_Anim.SK_FalseBear_Anim"));
        for (const TCHAR* Clip : {TEXT("Grab1"),TEXT("Grab2")})
            Grabs.Add(LoadObject<UAnimSequence>(nullptr,*FString::Printf(TEXT("/Game/OpenGoffstown/PrivateFalseBear/SK_FalseBear_%s_Anim.SK_FalseBear_%s_Anim"),Clip,Clip)));
        ApplyGrab();
        ApplyEyes();
        GetMesh()->bPauseAnims = false;
        const FAttachmentTransformRules Rules(EAttachmentRule::SnapToTarget,EAttachmentRule::SnapToTarget,EAttachmentRule::KeepRelative,false);
        EyeL->AttachToComponent(GetMesh(),Rules,TEXT("eye_L"));
        EyeR->AttachToComponent(GetMesh(),Rules,TEXT("eye_R"));
        // The rig's bones carry a large scale, so the eyes keep their own world size.
        for (auto* Eye : {EyeL.Get(),EyeR.Get()}) { Eye->SetUsingAbsoluteScale(true); Eye->SetWorldScale3D(FVector(.04f)); }
    }
    if (auto* Glass = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenGoffstown/PrivateFalseBear/M_BearEye.M_BearEye")))
    {
        EyeL->SetMaterial(0,Glass);
        EyeR->SetMaterial(0,Glass);
    }
}

void AGoffBear::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AGoffBear,Grab);
    DOREPLIFETIME(AGoffBear,bHunting);
}

void AGoffBear::ApplyEyes()
{
    for (auto* Eye : {EyeL.Get(),EyeR.Get()}) if (Eye) Eye->SetVisibility(bHunting,true);
    for (auto* Glow : {GlowL.Get(),GlowR.Get()}) if (Glow) Glow->SetVisibility(bHunting);
}

void AGoffBear::ApplyGrab()
{
    UAnimSequence* Clip = Grab > 0 && Grabs.IsValidIndex(Grab-1) && Grabs[Grab-1] ? Grabs[Grab-1].Get() : Walk.Get();
    if (Clip && GetMesh()->GetSkeletalMeshAsset()) GetMesh()->PlayAnimation(Clip,true);
}

AWalker* AGoffBear::Target() const
{
    AWalker* Best = nullptr;
    double BestDist = TNumericLimits<double>::Max();
    for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
    {
        if (!It->GetController() || It->GetAttachParentActor() || It->Ride.IsValid() || It->IsDowned()) continue;
        const double Dist = FVector::Dist2D(It->GetActorLocation(),GetActorLocation());
        if (Dist < BestDist && Dist < NoticeRange) { BestDist = Dist; Best = *It; }
    }
    return Best;
}

bool AGoffBear::Blocked(const FVector& Dir,float Reach) const
{
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BearFeel),false,this);
    const FVector Here = GetActorLocation() + FVector(0,0,40);   // above the ground, so steps do not count
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(40.f,95.f);
    if (!GetWorld()->SweepSingleByChannel(Hit,Here,Here+Dir*Reach,FQuat::Identity,ECC_Pawn,Shape,Query)) return false;
    return !Cast<AWalker>(Hit.GetActor());
}

void AGoffBear::Tick(float Delta)
{
    Super::Tick(Delta);
    // Every machine plays the walk at a rate that matches the speed it sees.
    if (Walk && GetNetMode() != NM_DedicatedServer)
        GetMesh()->SetPlayRate(FMath::Clamp(GetVelocity().Size2D()/WalkSpeed,0.f,1.3f));
    if (!HasAuthority()) return;

    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Here = GetActorLocation();
    AWalker* Prey = Target();
    float Want;
    SetHunting(Prey != nullptr);
    if (Prey)
    {
        const FVector To = Prey->GetActorLocation() - Here;
        Want = FMath::RadiansToDegrees(FMath::Atan2(To.Y,To.X));
        if (FVector::Dist2D(Prey->GetActorLocation(),Here) < CatchRadius && FMath::Abs(To.Z) < 220 && Now > CatchCooldownUntil)
            if (auto* Events = GetWorld()->GetGameState<AGoffEvents>()) Events->Caught(Prey,this);
    }
    else
    {
        // Nobody close: stand where it is until someone walks into range.
        LastSpot = Here; StuckTimer = 0;
        SetHunting(false);
        if (Grab) { Grab = 0; ApplyGrab(); }
        return;
    }

    // Close enough to grab: pick one of the two reaching loops at random, and pick again now and then.
    {
        const float Gap = FVector::Dist2D(Prey->GetActorLocation(),Here);
        const uint8 Wanted = Gap < (Grab ? 800.f : 620.f) ? ((Grab && Now < RerollAt) ? Grab : (uint8)FMath::RandRange(1,2)) : 0;
        if (Wanted != Grab)
        {
            if (Wanted) RerollAt = Now + FMath::FRandRange(2.f,4.f);
            Grab = Wanted; ApplyGrab();
        }
        else if (Grab && Now >= RerollAt)
        {
            RerollAt = Now + FMath::FRandRange(2.f,4.f);
            Grab = (uint8)FMath::RandRange(1,2); ApplyGrab();
        }
    }

    // Feel ahead. When the way is shut, pick the clearer side and hold that turn for a moment, so the
    // bear lumbers round a wall instead of buzzing against it.
    const FVector Ahead = FRotator(0,Want,0).Vector();
    if (Now > VeerUntil)
    {
        Veer = 0;
        if (Blocked(Ahead,170))
        {
            const float Sign = FMath::RandBool() ? 1.f : -1.f;
            for (float Angle : {50.f,100.f,150.f})
                for (float Side : {Sign,-Sign})
                    if (!Blocked(FRotator(0,Want + Side*Angle,0).Vector(),170))
                    {
                        Veer = Side*Angle; VeerUntil = Now + FMath::FRandRange(1.2f,2.4f);
                        goto Chosen;
                    }
            Veer = Sign*170; VeerUntil = Now + 1.5;
        }
    }
    Chosen:
    // Stuck: little progress over a couple of seconds sends it off at a random angle for a while.
    StuckTimer += Delta;
    if (StuckTimer > 2.f)
    {
        if (FVector::Dist2D(Here,LastSpot) < 60.f)
        {
            Veer = FMath::FRandRange(-150.f,150.f); VeerUntil = Now + FMath::FRandRange(1.5f,3.f);
        }
        LastSpot = Here; StuckTimer = 0;
    }

    // Turn slowly toward the wanted heading; walk only once roughly facing it.
    const float Heading = Want + Veer;
    FRotator Face = GetActorRotation();
    Face.Yaw = FMath::FixedTurn(Face.Yaw,Heading,70.f*Delta);
    SetActorRotation(Face);
    const float Offset = FMath::Abs(FMath::FindDeltaAngleDegrees(Face.Yaw,Heading));
    if (Offset < 60.f) AddMovementInput(Face.Vector(),FMath::GetMappedRangeValueClamped(FVector2D(60,10),FVector2D(.2,1),Offset));
}
