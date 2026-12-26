#include "Landscaping.h"
#include "ColonialHouse.h"
#include "MapFeatures.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/Paths.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
    // Ground height under X,Y. Prefers the terrain over trees and buildings above it.
    bool GroundAt(UWorld* World,double X,double Y,double NearZ,double& Z)
    {
        TArray<FHitResult> Hits;
        const FVector Top(X,Y,NearZ+4000);
        World->LineTraceMultiByChannel(Hits,Top,Top-FVector(0,0,12000),ECC_WorldStatic);
        for (const FHitResult& H : Hits)
            if (Cast<ALandscapeProxy>(H.GetActor())) { Z = H.ImpactPoint.Z; return true; }
        // Otherwise the upward-facing surface nearest the expected height. A tree crown or a
        // roof above the spot must not count as the ground (it put shrubs up in the oaks).
        const FHitResult* Best = nullptr;
        for (const FHitResult& H : Hits)
        {
            if (H.ImpactNormal.Z < .6 || Cast<ATreeSpot>(H.GetActor())) continue;
            if (!Best || FMath::Abs(H.ImpactPoint.Z - NearZ) < FMath::Abs(Best->ImpactPoint.Z - NearZ)) Best = &H;
        }
        if (Best) { Z = Best->ImpactPoint.Z; return true; }
        if (Hits.Num()) { Z = Hits[0].ImpactPoint.Z; return true; }
        return false;
    }

    UMaterialInstanceDynamic* Paint(UObject* Owner,const FLinearColor& Color)
    {
        auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        auto* M = UMaterialInstanceDynamic::Create(Base,Owner);
        M->SetVectorParameterValue(TEXT("Color"),Color);
        return M;
    }
}

// --- Mulch -----------------------------------------------------------------------------
AMulchBed::AMulchBed()
{
    Bed = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Bed"));
    RootComponent = Bed;
    Bed->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Bed->bCastDynamicShadow = false;
}

void AMulchBed::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    FRandomStream Rand(Seed);
    const int32 Edge = 56;
    const double P1 = Rand.FRand()*TWO_PI, P2 = Rand.FRand()*TWO_PI, P3 = Rand.FRand()*TWO_PI;
    const FVector Center = GetActorLocation();
    TArray<FVector> V,N; TArray<int32> T; TArray<FVector2D> UV;
    // Mulch is laid thick: a low mound that stands above the cut grass at its edge.
    auto Local = [&](double X,double Y,double Lift)
    {
        double Z = Center.Z;
        GroundAt(GetWorld(),Center.X+X,Center.Y+Y,Center.Z,Z);
        return FVector(X,Y,Z-Center.Z+Lift);
    };
    // Rotate by the actor's yaw so the bed turns with it, then keep vertices local.
    const FQuat Yaw = FRotator(0,GetActorRotation().Yaw,0).Quaternion();
    auto Ground = [&](double X,double Y,double Lift) { const FVector W = Yaw.RotateVector(FVector(X,Y,0)); FVector L = Local(W.X,W.Y,Lift); return Yaw.UnrotateVector(L); };
    V.Add(Ground(0,0,13));
    for (int32 R=1;R<=3;++R)
        for (int32 I=0;I<Edge;++I)
        {
            const double A = I*TWO_PI/Edge;
            const double Lump = 1 + Wobble*(.22*FMath::Sin(3*A+P1) + .14*FMath::Sin(5*A+P2) + .08*FMath::Sin(9*A+P3));
            const double Scale = R/3.*Lump;
            static const double Lift[] = {0,12,9,4};
            V.Add(Ground(FMath::Cos(A)*RadiusX*Scale,FMath::Sin(A)*RadiusY*Scale,Lift[R]));
        }
    for (int32 R=0;R<3;++R)
        for (int32 I=0;I<Edge;++I)
        {
            const int32 J = (I+1)%Edge;
            if (R == 0) T.Append({0,1+J,1+I});
            else
            {
                const int32 A0 = 1+(R-1)*Edge+I, A1 = 1+(R-1)*Edge+J, B0 = 1+R*Edge+I, B1 = 1+R*Edge+J;
                T.Append({A0,A1,B0, A1,B1,B0});
            }
        }
    N.Init(FVector::UpVector,V.Num());
    for (const FVector& P : V) UV.Add(FVector2D(P.X/200,P.Y/200));
    Bed->ClearAllMeshSections();
    Bed->CreateMeshSection(0,V,T,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
    // The stock mulch gets the scanned texture; a bed with its own color (the red one) keeps that.
    UMaterialInterface* Scan = Color.Equals(FLinearColor(.012f,.006f,.003f),.0001f)
        ? LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Utility/Mulch/M_Mulch.M_Mulch")) : nullptr;
    Bed->SetMaterial(0,Scan ? Scan : Paint(this,Color));
}

// --- Shrub -----------------------------------------------------------------------------
AShrub::AShrub()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for (int32 I=0;I<3;++I)
    {
        auto* C = CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Leaves%d"),I));
        C->SetupAttachment(RootComponent);
        C->SetStaticMesh(Ball.Object);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Clumps.Add(C);
    }
    Plant = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plant"));
    Plant->SetupAttachment(RootComponent);
    Plant->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AShrub::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (Kind == EShrubKind::Wild)
    {
        // Real shrub meshes from the Greenleaf pack (imported to /Game/GV_FreeShrubsPack).
        static const TCHAR* Meshes[] = {
            TEXT("Shrub_A/GV_Vol7_Shrub_A_full_type1"),   TEXT("Shrub_B/GV_Vol7_Shrub_B_full_type1"),
            TEXT("Shrub_C/GV_Vol7_Shrub_C_full_type1"),   TEXT("Shrub_D/GV_Vol7_Shrub_D_full_type1"),
            TEXT("Shrub_E/GV_Vol7_Shrub_E_full_type1_A"), TEXT("Shrub_F/GV_Vol7_Shrub_F_full_type1_B"),
            TEXT("Shrub_G/GV_Vol7_Shrub_G_full_type1_C"), TEXT("Shrub_H/GV_Vol7_Shrub_H_full_type1_D"),
            TEXT("Shrub_I/GV_Vol7_Shrub_I_full_type1")};
        const FString Entry = Meshes[FMath::Clamp(Variety,0,8)];
        const FString Path = TEXT("/Game/GV_FreeShrubsPack/Meshes/Shrubs/Wind/") + Entry + TEXT(".") + FPaths::GetCleanFilename(Entry);
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr,*Path);
        for (auto& C : Clumps) C->ClearInstances();
        Plant->SetVisibility(Mesh != nullptr);
        if (!Mesh) { UE_LOG(LogTemp,Warning,TEXT("Shrub mesh missing: %s"),*Path); return; }
        Plant->SetStaticMesh(Mesh);
        const FBoxSphereBounds B = Mesh->GetBounds();
        const double K = (Size*2)/FMath::Max(1.,FMath::Max(B.BoxExtent.X,B.BoxExtent.Y)*2);
        double Z = GetActorLocation().Z;
        GroundAt(GetWorld(),GetActorLocation().X,GetActorLocation().Y,Z,Z);
        FRandomStream Spin(Seed);
        Plant->SetWorldScale3D(FVector(K));
        Plant->SetWorldRotation(FRotator(0,Spin.FRand()*360,0));
        Plant->SetWorldLocation(FVector(GetActorLocation().X,GetActorLocation().Y,Z - (B.Origin.Z-B.BoxExtent.Z)*K));
        return;
    }
    Plant->SetVisibility(false);
    FLinearColor Shade[3];
    switch (Kind)
    {
    case EShrubKind::Rhododendron: Shade[0]=FLinearColor(.012f,.045f,.014f); Shade[1]=FLinearColor(.02f,.07f,.02f); Shade[2]=FLinearColor(.035f,.1f,.03f); break;
    case EShrubKind::Hydrangea:    Shade[0]=FLinearColor(.04f,.12f,.03f); Shade[1]=FLinearColor(.07f,.17f,.04f); Shade[2]=FLinearColor(.16f,.27f,.1f); break;
    case EShrubKind::Boxwood:      Shade[0]=FLinearColor(.02f,.07f,.02f); Shade[1]=FLinearColor(.03f,.09f,.025f); Shade[2]=FLinearColor(.045f,.12f,.03f); break;
    default:                       Shade[0]=FLinearColor(.12f,.025f,.02f); Shade[1]=FLinearColor(.2f,.03f,.02f); Shade[2]=FLinearColor(.09f,.12f,.03f); break;
    }
    FRandomStream Rand(Seed);
    double Z = GetActorLocation().Z;
    GroundAt(GetWorld(),GetActorLocation().X,GetActorLocation().Y,Z,Z);
    const double Drop = Z-GetActorLocation().Z;
    for (int32 I=0;I<3;++I) { Clumps[I]->ClearInstances(); Clumps[I]->SetMaterial(0,Paint(this,Shade[I])); }
    const int32 Count = 10 + FMath::RoundToInt(Size/12);
    for (int32 I=0;I<Count;++I)
    {
        const double Angle = Rand.FRand()*TWO_PI, Reach = FMath::Sqrt(Rand.FRand())*Size*.62;
        const double Radius = Size*(.4+.3*Rand.FRand());
        const FVector At(FMath::Cos(Angle)*Reach,FMath::Sin(Angle)*Reach,Drop + Radius*.55 + (1-Reach/(Size*.62))*Size*.28);
        const double K = Radius/50.;
        Clumps[Rand.RandRange(0,Kind==EShrubKind::Hydrangea?2:1)]->AddInstance(FTransform(FRotator(0,Rand.FRand()*360,0),At,FVector(K,K,K*.8)));
    }
}

// --- Boulder ---------------------------------------------------------------------------
ABoulder::ABoulder()
{
    Rock = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Rock"));
    RootComponent = Rock;
    Rock->bUseComplexAsSimpleCollision = true;
}

void ABoulder::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    FRandomStream Rand(Seed);
    // A subdivided octahedron, pushed out by low-frequency lumps and flattened.
    TArray<FVector> V; TArray<int32> T;
    const FVector Corner[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    const int32 Face[8][3] = {{0,2,4},{2,1,4},{1,3,4},{3,0,4},{2,0,5},{1,2,5},{3,1,5},{0,3,5}};
    TMap<uint64,int32> Mid;
    auto Add = [&](const FVector& P) { V.Add(P.GetSafeNormal()); return V.Num()-1; };
    for (const FVector& C : Corner) Add(C);
    TArray<int32> Tris;
    for (auto& F : Face) Tris.Append({F[0],F[1],F[2]});
    for (int32 Pass=0;Pass<3;++Pass)
    {
        TArray<int32> Next; Mid.Reset();
        auto Middle = [&](int32 A,int32 B)
        {
            const uint64 Key = (uint64(FMath::Min(A,B))<<32)|uint32(FMath::Max(A,B));
            if (int32* Found = Mid.Find(Key)) return *Found;
            return Mid.Add(Key,Add((V[A]+V[B])*.5));
        };
        for (int32 I=0;I<Tris.Num();I+=3)
        {
            const int32 A = Tris[I], B = Tris[I+1], C = Tris[I+2];
            const int32 AB = Middle(A,B), BC = Middle(B,C), CA = Middle(C,A);
            Next.Append({A,AB,CA, AB,B,BC, CA,BC,C, AB,BC,CA});
        }
        Tris = Next;
    }
    const double P1 = Rand.FRand()*TWO_PI, P2 = Rand.FRand()*TWO_PI, P3 = Rand.FRand()*TWO_PI;
    for (FVector& P : V)
    {
        const double Lump = 1 + .16*FMath::Sin(2.3*P.X+P1)*FMath::Cos(1.9*P.Y+P2) + .09*FMath::Sin(4.7*P.Z+3.1*P.X+P3);
        P = FVector(P.X*Size*Lump,P.Y*Size*.72*Lump,P.Z*Size*.5*Lump - Size*.12);
    }
    TArray<FVector> Normals; Normals.Init(FVector::ZeroVector,V.Num());
    for (int32 I=0;I<Tris.Num();I+=3)
    {
        const FVector Normal = ((V[Tris[I+1]]-V[Tris[I]])^(V[Tris[I+2]]-V[Tris[I]])).GetSafeNormal();
        for (int32 K=0;K<3;++K) Normals[Tris[I+K]] += Normal;
    }
    for (FVector& N : Normals) N = N.GetSafeNormal();
    TArray<FVector2D> UV; for (const FVector& P : V) UV.Add(FVector2D(P.X,P.Y)/Size);
    // Settle onto the terrain.
    double Z = GetActorLocation().Z;
    GroundAt(GetWorld(),GetActorLocation().X,GetActorLocation().Y,Z,Z);
    for (FVector& P : V) P.Z += Z-GetActorLocation().Z;
    for (int32 I=0;I<Tris.Num();I+=3) Swap(Tris[I+1],Tris[I+2]);
    Rock->ClearAllMeshSections();
    Rock->CreateMeshSection(0,V,Tris,Normals,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),true);
    Rock->SetMaterial(0,Paint(this,Color));
}

// --- Tree ------------------------------------------------------------------------------
ATreeSpot::ATreeSpot()
{
    Trunk = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tree"));
    RootComponent = Trunk;
    Trunk->SetCollisionProfileName(TEXT("BlockAll"));
}

void ATreeSpot::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    const TCHAR* Paths[] = {
        TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Pine/SM_Pine_1.SM_Pine_1"),
        TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Aspen/SM_Columnar_Aspen_1.SM_Columnar_Aspen_1"),
        TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Cork_Oak/SM_Cork_Oak_1.SM_Cork_Oak_1")};
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr,Paths[(int32)Kind]);
    if (!Mesh) return;
    Trunk->SetStaticMesh(Mesh);
    const double K = Height/FMath::Max(1.,Mesh->GetBounds().BoxExtent.Z*2);
    double Z = GetActorLocation().Z;
    // Search down from just above where the tree was put, not from far overhead: the first
    // thing a trace from high up hits can be the aurora barrier or a roof, not the ground.
    // The first thing a trace meets is often a roof or another tree's crown (the log showed
    // trees standing 7 m up on those), so take the lowest upward-facing surface near the spot.
    {
        TArray<FHitResult> Hits;
        const FVector P = GetActorLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(TreeGround),false,this);
        GetWorld()->LineTraceMultiByChannel(Hits,FVector(P.X,P.Y,Z+800),FVector(P.X,P.Y,Z-2500),ECC_WorldStatic,Query);
        double Low = TNumericLimits<double>::Max();
        for (const FHitResult& H : Hits)
            if (H.ImpactNormal.Z > .6 && Cast<ATreeSpot>(H.GetActor()) == nullptr) Low = FMath::Min(Low,H.ImpactPoint.Z);
        if (Low < TNumericLimits<double>::Max()) Z = Low;
    }
    Trunk->SetWorldScale3D(FVector(K));
    Trunk->SetWorldLocation(FVector(GetActorLocation().X,GetActorLocation().Y,Z-15));   // the pivot is the trunk base; the stilt roots go under the ground
}

// --- 62 Alene Lane ---------------------------------------------------------------------
// Positions in the house frame: +X toward the wing (the viewer's left from the road),
// -Y toward the street. Read from a dated street-level photo of the front yard.
AYardPlanting::AYardPlanting()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    bReplicates = true;
    bAlwaysRelevant = true;
}

void AYardPlanting::BeginPlay()
{
    Super::BeginPlay();
    UWorld* World = GetWorld();
    const FTransform House(FRotator(0,-102.5,0),FVector(6781,6109,3362));
    auto At = [&](double X,double Y) { return House.TransformPosition(FVector(X,Y,0)); };
    const double Yaw = House.GetRotation().Rotator().Yaw;
    auto Mulch = [&](double X,double Y,double RX,double RY,double Turn,int32 Seed)
    {
        if (auto* B = World->SpawnActorDeferred<AMulchBed>(AMulchBed::StaticClass(),FTransform(FRotator(0,Yaw+Turn,0),At(X,Y)))) { B->RadiusX = RX; B->RadiusY = RY; B->Seed = Seed; B->FinishSpawning(FTransform(FRotator(0,Yaw+Turn,0),At(X,Y))); }
    };
    auto Shrub = [&](double X,double Y,EShrubKind Kind,double Size,int32 Seed,int32 Variety=0)
    {
        if (auto* S = World->SpawnActorDeferred<AShrub>(AShrub::StaticClass(),FTransform(At(X,Y)))) { S->Kind = Kind; S->Size = Size; S->Seed = Seed; S->Variety = Variety; S->FinishSpawning(FTransform(At(X,Y))); }
    };
    // One compact bed on the lawn between the porch and the driveway, around the tree bases,
    // with its boulder. Measured from the driveway outline: the lawn edge is near X=1700.
    Mulch(1250,-850,430,250,-8,3);
    if (auto* Rock = World->SpawnActor<ABoulder>(At(1130,-760),FRotator(0,Yaw+25,0))) { Rock->Size = 65; Rock->Seed = 4; Rock->OnConstruction(Rock->GetActorTransform()); }
    // The tall trees of the front yard, from the same photo: two big trunks and a couple of
    // slim ones standing in the mulch bed on the wing side, and one huge trunk out on the right.
    AForest* Forest = nullptr;
    for (TActorIterator<AForest> It(World);It;++It) Forest = *It;
    auto Tree = [&](double X,double Y,ETreeKind Kind,double Height)
    {
        const FVector P = At(X,Y);
        if (Forest) Forest->Plant((int32)Kind,P.X,P.Y,P.Z,Height,FMath::Frac(X*.013)*360);
    };
    Tree(1400,-880,ETreeKind::Oak,2600);
    Tree(1020,-800,ETreeKind::Oak,2300);
    Tree(1500,-760,ETreeKind::Aspen,1700);
    Tree(1600,-890,ETreeKind::Aspen,1400);
    Tree(-1750,-1250,ETreeKind::Oak,2800);
    // Real Greenleaf shrubs. Varieties are a guess: change Variety to taste.
    // Right of the steps, in front of the porch railing, ending at the edge of the house.
    Shrub(-290,-290,EShrubKind::Wild,105,2,1);
    Shrub(-430,-300,EShrubKind::Wild,95,3,2);
    // Thick bank of shrubs at the wing corner, left of the porch.
    Shrub(640,-135,EShrubKind::Wild,125,1,3);
    Shrub(780,-115,EShrubKind::Wild,115,5,4);
    Shrub(910,-135,EShrubKind::Wild,105,6,6);
    Shrub(700,-260,EShrubKind::Wild,100,7,1);
    Shrub(860,-250,EShrubKind::Wild,95,8,5);
    Shrub(1000,-210,EShrubKind::Wild,95,9,2);
}

// 59 Alene Lane, across the street: foundation plants along the front, a stone-edged mulch bed
// at the road side with wild shrubs behind it. Positions follow a dated street-level photo.
void AYardPlanting::PlantAcross(UWorld* World)
{
    FVector2D Center; double Yaw, Width, Depth;
    if (!AColonialHouse::Frame(TEXT("59 Alene Lane"),Center,Yaw,Width,Depth)) return;
    double Floor = 0;
    if (!GroundAt(World,Center.X,Center.Y,3000,Floor)) return;
    const FTransform House(FRotator(0,Yaw,0),FVector(Center.X,Center.Y,Floor));
    const double Front = Depth/2;   // local +Y runs toward the road
    auto At = [&](double X,double Y) { return House.TransformPosition(FVector(X,Y,0)); };
    auto Shrub = [&](double X,double Y,EShrubKind Kind,double Size,int32 Seed,int32 Variety)
    {
        const FTransform T(FRotator(0,Yaw,0),At(X,Y));
        if (auto* S = World->SpawnActorDeferred<AShrub>(AShrub::StaticClass(),T)) { S->Kind = Kind; S->Size = Size; S->Seed = Seed; S->Variety = Variety; S->FinishSpawning(T); }
    };
    // Foundation beds along the front of the house.
    Shrub(-780,Front+110,EShrubKind::Wild,70,11,5);
    Shrub(-260,Front+110,EShrubKind::Wild,50,12,1);
    Shrub(190,Front+120,EShrubKind::Wild,40,13,0);
    Shrub(350,Front+110,EShrubKind::Wild,55,14,1);
    // The road runs along local X about 39 m out. The red mulch bed, edged in fieldstone,
    // sits at the road edge to the right of the house under the hemlocks.
    {
        const FTransform T(FRotator(0,Yaw+4,0),At(1100,3250));
        if (auto* B = World->SpawnActorDeferred<AMulchBed>(AMulchBed::StaticClass(),T)) { B->RadiusX = 420; B->RadiusY = 230; B->Seed = 9; B->Color = FLinearColor(.17f,.04f,.015f); B->FinishSpawning(T); }
    }
    FRandomStream Rand(59);
    for (int32 I=0;I<9;++I)
    {
        const double T = I/8.;
        const double X = 720 + 760*T, Y = 3030 + 40*FMath::Sin(T*PI);
        const FTransform P(FRotator(0,Yaw+Rand.FRand()*180,0),At(X,Y));
        if (auto* Rock = World->SpawnActorDeferred<ABoulder>(ABoulder::StaticClass(),P)) { Rock->Size = 34 + Rand.FRand()*16; Rock->Seed = 20+I; Rock->Color = FLinearColor(.3f,.29f,.27f); Rock->FinishSpawning(P); }
    }
    // Wild shrubs filling the corner behind and beside the bed.
    const double Behind[][4] = {{1500,3300,200,1},{1850,3250,240,6},{2250,3150,220,3},{1200,3600,230,7},{1650,3600,260,2},{2050,3550,230,0},{2500,3000,180,4}};
    int32 Seed = 30;
    for (const auto& S : Behind) Shrub(S[0],S[1],EShrubKind::Wild,S[2],Seed++,int32(S[3]));
}
