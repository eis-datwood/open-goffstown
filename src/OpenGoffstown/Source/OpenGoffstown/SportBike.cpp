#include "GoffCar.h"
#include "Exploration.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

// The narrow visual rig uses centimetres independent of the scaled donor chassis.
void AGoffSportBike::BuildBike()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Round(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Disc(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Block(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Fairing=CreateDefaultSubobject<USceneComponent>(TEXT("BikeFrame"));
    Fairing->SetupAttachment(GetMesh());
    Fairing->SetRelativeScale3D(FVector(1./.38));
    int32 N=0;
    auto Part=[&](USceneComponent* Parent,UStaticMesh* Shape,int Paint,FVector P,FVector Size,FRotator Rotation=FRotator::ZeroRotator)
    {
        auto* Piece=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("BikePart%d"),N++));
        Piece->SetupAttachment(Parent);
        Piece->bDisallowNanite=true;
        Piece->SetStaticMesh(Shape);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetRelativeLocationAndRotation(P,Rotation);
        Piece->SetRelativeScale3D(Size/100.);
        Piece->ComponentTags.Add(*FString::FromInt(Paint));
    };
    auto Tube=[&](FVector A,FVector B,double Width,int Paint)
    {
        Part(Fairing,Disc.Object,Paint,(A+B)/2,FVector(Width,Width,(B-A).Size()),FRotationMatrix::MakeFromZ(B-A).Rotator());
    };
    for (int I=0;I<2;++I)
    {
        auto* Wheel=CreateDefaultSubobject<USceneComponent>(I ? TEXT("BackRim") : TEXT("FrontRim"));
        Wheel->SetupAttachment(Fairing);
        Wheel->SetRelativeLocation(FVector(I ? -64 : 78,0,21));
        Wheels.Add(Wheel);
        const FRotator Axle(0,0,90);
        const double T=I ? 19 : 13;
        Part(Wheel,Disc.Object,0,{},FVector(68,68,T),Axle);
        Part(Wheel,Disc.Object,1,{},FVector(53,53,T+1),Axle);
        Part(Wheel,Disc.Object,2,{},FVector(50,50,T+2),Axle);
        for (int J=0;J<3;++J)
            Part(Wheel,Block.Object,3,{},FVector(49,T+3,3),FRotator(J*60,0,0));
        Part(Wheel,Disc.Object,3,{},FVector(24,24,T+4),Axle);
        Part(Wheel,Disc.Object,2,{},FVector(12,12,T+6),Axle);
    }
    Part(Fairing,Round.Object,2,{1,0,30},{80,42,52});
    Part(Fairing,Round.Object,1,{20,0,65},{67,45,39},FRotator(9,0,0));
    Part(Fairing,Round.Object,0,{-19,0,68},{52,34,12},FRotator(-9,0,0));
    Part(Fairing,Round.Object,1,{-53,0,72},{73,30,18},FRotator(-16,0,0));
    Part(Fairing,Round.Object,0,{-50,0,80},{37,28,8},FRotator(-12,0,0));
    Part(Fairing,Block.Object,1,{-85,0,81},{6,22,4},FRotator(-18,0,0));
    Part(Fairing,Round.Object,1,{67,0,73},{60,44,30},FRotator(-14,0,0));
    Part(Fairing,Round.Object,2,{59,0,89},{48,33,14},FRotator(-31,0,0));
    Tube({42,-34,82},{42,34,82},3,0);
    for (double S : {-1.,1.})
    {
        Tube({-64,S*13,21},{-5,S*13,33},7,2);
        Tube({78,S*10,21},{50,S*10,82},5,4);
        Tube({-12,S*16,26},{35,S*16,63},5,3);
        Tube({-65,S*9,66},{0,S*16,39},4,2);
        Tube({40,S*18,82},{56,S*34,97},2,2);
        Part(Fairing,Round.Object,2,{56,S*34,97},{7,15,8});
        Part(Fairing,Round.Object,1,{30,S*18,39},{50,11,68},FRotator(-25,0,0));
        Part(Fairing,Round.Object,2,{29,S*23,45},{28,3,11},FRotator(26,0,0));
        Part(Fairing,Round.Object,5,{90,S*10,71},{9,17,6},FRotator(-14,0,S*17));
        Tube({-16,S*16,15},{-16,S*30,15},3,3);
    }
    Tube({6,17,15},{-65,23,38},10,3);
    Tube({-65,23,38},{-69,23,39},8,0);
    Pilot=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("SportRider"));
    Pilot->SetupAttachment(Fairing);
    Pilot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AGoffSportBike::BeginPlay()
{
    Super::BeginPlay();
    const FLinearColor Colors[]={{.009f,.012f,.015f},{.77f,.012f,.025f},{.025f,.04f,.063f},
        {.32f,.37f,.43f},{.95f,.44f,.035f},{.74f,.94f,1.f}};
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Base) return;
    TArray<UMaterialInstanceDynamic*> Paint;
    TInlineComponentArray<UStaticMeshComponent*> Pieces(this);
    for (auto* Piece:Pieces)
    {
        if (!Piece->GetName().StartsWith(TEXT("BikePart")) || Piece->ComponentTags.IsEmpty()) continue;
        if (Paint.IsEmpty())
            for (const auto& Color:Colors)
            {
                auto* M=UMaterialInstanceDynamic::Create(Base,this);
                M->SetVectorParameterValue(TEXT("Color"),Color);
                Paint.Add(M);
            }
        Piece->SetMaterial(0,Paint[FCString::Atoi(*Piece->ComponentTags[0].ToString())]);
    }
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
    Pilot->SetRelativeTransform(FTransform(Facing,FVector(-17,0,78)-Facing.RotateVector(Hips*Scale),Scale));
    auto Aim=[&](FName A,FName B,FVector Toward)
    {
        if (Pilot->GetBoneIndex(A)==INDEX_NONE || Pilot->GetBoneIndex(B)==INDEX_NONE) return;
        const FTransform Bone=Pilot->GetBoneTransformByName(A,Space);
        const FVector From=Pilot->GetBoneLocationByName(B,Space)-Bone.GetLocation();
        const FQuat Delta=FQuat::FindBetweenNormals(From.GetSafeNormal(),Facing.UnrotateVector(Toward.GetSafeNormal()));
        Pilot->SetBoneRotationByName(A,(Delta*Bone.GetRotation()).Rotator(),Space);
    };
    Aim(TEXT("spine_01"),TEXT("spine_02"),{.55,0,1});
    Aim(TEXT("neck_01"),TEXT("head"),{0,0,1});
    for (double S:{-1.,1.})
    {
        auto Bone=[S](const TCHAR* Name){ return FName(*(FString(Name)+(S<0 ? TEXT("_l") : TEXT("_r")))); };
        Aim(Bone(TEXT("thigh")),Bone(TEXT("calf")),{30,S*15,-23});
        Aim(Bone(TEXT("calf")),Bone(TEXT("foot")),{-24,0,-32});
        Aim(Bone(TEXT("foot")),Bone(TEXT("ball")),{15,0,-4});
        Aim(Bone(TEXT("upperarm")),Bone(TEXT("lowerarm")),{14,S*13,-25});
        Aim(Bone(TEXT("lowerarm")),Bone(TEXT("hand")),{23,-S*4,-9});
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
        Wheel->AddLocalRotation(FRotator(-FMath::RadiansToDegrees(GetVelocity().Dot(GetActorForwardVector())*Delta/34.),0,0));
}
