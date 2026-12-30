#include "GoffCar.h"
#include "Exploration.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

// The bike art is a private Fab model (see CREDITS.md), split into a body and two wheel meshes in centimetres.
void AGoffSportBike::BuildBike()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Game/OpenGoffstown/PrivateSplitBike/SM_SplitBike_Body.SM_SplitBike_Body"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> WheelF(TEXT("/Game/OpenGoffstown/PrivateSplitBike/SM_SplitBike_WheelF.SM_SplitBike_WheelF"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> WheelR(TEXT("/Game/OpenGoffstown/PrivateSplitBike/SM_SplitBike_WheelR.SM_SplitBike_WheelR"));
    Fairing=CreateDefaultSubobject<USceneComponent>(TEXT("BikeFrame"));
    Fairing->SetupAttachment(GetMesh());
    Fairing->SetRelativeScale3D(FVector(1./.38));
    auto Piece=[&](const TCHAR* Name,UStaticMesh* Shape,FVector P)
    {
        auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);
        C->SetupAttachment(Fairing);
        C->SetStaticMesh(Shape);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetRelativeLocation(P);
        return C;
    };
    // The road is 13 cm below the chassis origin and the axles sit 7 cm forward of it.
    Piece(TEXT("BikeBody"),Body.Object,{7,0,-13});
    Wheels.Add(Piece(TEXT("FrontRim"),WheelF.Object,{76.8,0,18}));
    Wheels.Add(Piece(TEXT("BackRim"),WheelR.Object,{-62.8,0,18}));
    Pilot=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("SportRider"));
    Pilot->SetupAttachment(Fairing);
    Pilot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AGoffSportBike::FitRider(AWalker* Rider)
{
    auto* Source=Rider->GetMesh();
    Pilot->SetSkinnedAssetAndUpdate(Source->GetSkeletalMeshAsset(),true);
    Pilot->EmptyOverrideMaterials();
    for (int I=0;I<Source->GetNumMaterials();++I) Pilot->SetMaterial(I,Source->GetMaterial(I));
    const auto Space=EBoneSpaces::ComponentSpace;
    const FQuat Facing=Source->GetRelativeRotation().Quaternion();
    const FVector Scale=Source->GetRelativeScale3D();
    const FVector Hips=Pilot->GetBoneLocationByName(TEXT("pelvis"),Space);
    Pilot->SetRelativeTransform(FTransform(Facing,FVector(-15,0,70)-Facing.RotateVector(Hips*Scale),Scale));
    auto Aim=[&](FName A,FName B,FVector Toward)
    {
        if (Pilot->GetBoneIndex(A)==INDEX_NONE || Pilot->GetBoneIndex(B)==INDEX_NONE) return;
        const FTransform Bone=Pilot->GetBoneTransformByName(A,Space);
        const FVector From=Pilot->GetBoneLocationByName(B,Space)-Bone.GetLocation();
        const FQuat Delta=FQuat::FindBetweenNormals(From.GetSafeNormal(),Facing.UnrotateVector(Toward.GetSafeNormal()));
        Pilot->SetBoneRotationByName(A,(Delta*Bone.GetRotation()).Rotator(),Space);
    };
    Aim(TEXT("spine_01"),TEXT("spine_02"),{.8,0,1});
    Aim(TEXT("neck_01"),TEXT("head"),{.25,0,1});
    for (double S:{-1.,1.})
    {
        auto Bone=[S](const TCHAR* Name){ return FName(*(FString(Name)+(S<0 ? TEXT("_l") : TEXT("_r")))); };
        Aim(Bone(TEXT("thigh")),Bone(TEXT("calf")),{22,S*8,-6});
        Aim(Bone(TEXT("calf")),Bone(TEXT("foot")),{-30,0,-46});
        Aim(Bone(TEXT("foot")),Bone(TEXT("ball")),{15,0,-4});
        Aim(Bone(TEXT("upperarm")),Bone(TEXT("lowerarm")),{6,S*12,-26});
        Aim(Bone(TEXT("lowerarm")),Bone(TEXT("hand")),{19.2,S*1.4,-12});
    }
    LastPilot=Rider;
    LastSkin=Rider->RiderSkin();
}

void AGoffSportBike::Tick(float Delta)
{
    Super::Tick(Delta);
    AWalker* Rider=RiderOnBike();
    if (HasAuthority() && IsValid(Rider) && GetActorUpVector().Z<.3)
    {
        const FVector Momentum=GetVelocity();
        // Shed crash energy before the empty chassis hits the ground.
        GetMesh()->SetPhysicsLinearVelocity(Momentum.GetClampedToMaxSize(1250));
        GetMesh()->SetPhysicsAngularVelocityInDegrees(GetMesh()->GetPhysicsAngularVelocityInDegrees().GetClampedToMaxSize(240));
        Exit(Rider);
        Rider->EjectBike(Momentum);
        Rider=nullptr;
    }
    if (GetNetMode()==NM_DedicatedServer) return;
    const bool Occupied=IsValid(Rider);
    if (Occupied && (LastPilot!=Rider || LastSkin!=Rider->RiderSkin())) FitRider(Rider);
    if (!Occupied) LastPilot.Reset();
    const bool Inside=IsLocallyControlled() ? InsideBike() : Occupied && Rider->IsLocallyControlled() && !Rider->IsChasing();
    Pilot->SetVisibility(Occupied && !Inside);
    const float Steering=HasAuthority() ? BikeSteer() : GetVehicleMovement()->GetSteeringInput();
    Bank=FMath::FInterpTo(Bank,Occupied ? Steering*FMath::Min(SpeedKmh()*.4f,28.f) : 0.f,Delta,6.f);
    Fairing->SetRelativeRotation(FRotator(0,0,Bank));
    for (auto& Wheel:Wheels)
        Wheel->AddLocalRotation(FRotator(-FMath::RadiansToDegrees(GetVelocity().Dot(GetActorForwardVector())*Delta/31.),0,0));
}
