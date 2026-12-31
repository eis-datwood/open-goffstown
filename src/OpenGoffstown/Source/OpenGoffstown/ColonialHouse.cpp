#include "ColonialHouse.h"
#include "MapFeatures.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"

namespace
{
    struct FLook
    {
        const TCHAR* Address;
        int32 CellX, CellY;   // streamed tile that holds the house, (0,0) for the pilot
        double X, Y, Yaw, W, D;
        int32 Wing;   // -1 left, 1 right, seen from the road
        const TCHAR *Siding, *Shutters, *Door, *Roof, *Garage, *Features;
    };
    const FLook Looks[] = {
#include "Colonials.inc"
    };
    // Trees around modeled houses (SiteTrees.inc): tile cell, centre in cm, species, height in cm, yaw.
    struct FSiteTree { int32 CellX, CellY; double X, Y; int32 Species; double Height, Yaw; };
    const FSiteTree SiteTrees[] = {
#include "SiteTrees.inc"
    };
    // Street props around modeled houses (SiteProps.inc): tile cell, kind, centre in cm, yaw, size, variant.
    // Kinds: 0 stone wall, 1 boxwood (size = height in cm), 2 fence panel, 3 hydrant, 4 bollard, 5 stop sign, 6 mulch,
    // 7 boulder (size = percent, variant 1 = on its side).
    // Each piece is set on the ground where it stands, so the line follows a sloping lot.
    struct FSiteProp { int32 CellX, CellY, Kind; double X, Y, Yaw, Size; int32 Variant; };
    const FSiteProp SiteProps[] = {
#include "SiteProps.inc"
    };
    UStaticMesh* PropMesh(const FSiteProp& P)
    {
        FString Path;
        switch (P.Kind)
        {
        case 0: Path = FString::Printf(TEXT("/Game/Utility/StoneWall/SM_StoneWall_%d.SM_StoneWall_%d"),P.Variant % 4,P.Variant % 4); break;
        case 1: Path = TEXT("/Game/Utility/Boxwood/SM_Boxwood.SM_Boxwood"); break;
        case 7: Path = TEXT("/Game/Utility/Boulder/SM_Boulder.SM_Boulder"); break;
        default:
        {
            static const TCHAR* const Names[] = { TEXT("Fence"), TEXT("Hydrant"), TEXT("Bollard"), TEXT("Stop") };
            Path = FString::Printf(TEXT("/Game/OpenGoffstown/Buildings/1-tibbetts-hill-rd/SM_Tibbetts%s.SM_Tibbetts%s"),Names[P.Kind-2],Names[P.Kind-2]);
        }
        }
        return LoadObject<UStaticMesh>(nullptr,*Path);
    }

    // The ground under a point: the lowest upward-facing surface, so a roof or a prop above it never counts.
    bool GroundZ(UWorld* World,double X,double Y,double& Z)
    {
        TArray<FHitResult> Hits;
        World->LineTraceMultiByChannel(Hits,FVector(X,Y,60000),FVector(X,Y,-20000),ECC_WorldStatic);
        double Low = TNumericLimits<double>::Max();
        for (const FHitResult& H : Hits) if (H.ImpactNormal.Z > .6) Low = FMath::Min(Low,H.ImpactPoint.Z);
        if (Low == TNumericLimits<double>::Max()) return false;
        Z = Low;
        return true;
    }

    // Paving laid on the ground inside a rectangle of the house frame (cm): one surface set a hair above whatever
    // ground is under it, including the town driveway beside it, so there is no step from the drive onto the paving.
    void Pave(AActor* Owner,double X0,double X1,double Y0,double Y1)
    {
        UWorld* World = Owner->GetWorld();
        UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenGoffstown/Buildings/1-tibbetts-hill-rd/Materials/M_Asphalt_Tibbetts.M_Asphalt_Tibbetts"));
        if (!Look) return;
        constexpr int32 Nx = 14, Ny = 18;
        TArray<FVector> Verts; TArray<FVector2D> UVs; TArray<int32> Tris;
        const double Top = Owner->GetActorLocation().Z + 120;   // below the carport roof
        for (int32 J=0;J<Ny;++J)
            for (int32 I=0;I<Nx;++I)
            {
                const FVector At = Owner->GetActorTransform().TransformPosition(FVector(FMath::Lerp(X0,X1,I/double(Nx - 1)),FMath::Lerp(Y0,Y1,J/double(Ny - 1)),0));
                double Z = Owner->GetActorLocation().Z - 20;
                TArray<FHitResult> Hits;
                World->LineTraceMultiByChannel(Hits,FVector(At.X,At.Y,Top),FVector(At.X,At.Y,Top - 2500),ECC_WorldStatic);
                double Best = -TNumericLimits<double>::Max();
                for (const FHitResult& H : Hits) if (H.ImpactNormal.Z > .6 && H.GetActor() != Owner) Best = FMath::Max(Best,H.ImpactPoint.Z);
                if (Best > -TNumericLimits<double>::Max()) Z = Best;
                Verts.Add(FVector(At.X,At.Y,Z + 1.5));
                UVs.Add(FVector2D(At.X,At.Y)/200.);
                if (I && J) { const int32 B = J*Nx + I, A = B - Nx; Tris.Append({A - 1,B - 1,A, A,B - 1,B}); }
            }
        TArray<FVector> Normals; Normals.Init(FVector::UpVector,Verts.Num());
        auto* Slab = NewObject<UProceduralMeshComponent>(Owner,TEXT("CarportPaving"));
        Slab->SetupAttachment(Owner->GetRootComponent());
        Slab->RegisterComponent();
        Slab->CreateMeshSection(0,Verts,Tris,Normals,UVs,TArray<FColor>(),TArray<FProcMeshTangent>(),true);
        Slab->SetMaterial(0,Look);
        Slab->SetWorldTransform(FTransform::Identity);
    }

    void PlaceSite(AActor* Owner,FIntPoint Cell)
    {
        UWorld* World = Owner->GetWorld();
        int32 Serial = 0;
        // The wall and the hedge on it share one straight top line, so the top stays parallel to itself on a sloping lot.
        // It runs between the ground under the first and last wall chunk and is lifted until every chunk is above ground.
        FVector2D WallA(0,0), WallB(0,0);
        double GroundA = 0, GroundB = 0, Lift = 0;
        bool bWall = false;
        {
            const FSiteProp* First = nullptr; const FSiteProp* Last = nullptr;
            for (const FSiteProp& P : SiteProps) if (P.Kind == 0 && P.CellX == Cell.X && P.CellY == Cell.Y) { if (!First) First = &P; Last = &P; }
            if (First && GroundZ(World,First->X,First->Y,GroundA) && GroundZ(World,Last->X,Last->Y,GroundB))
            {
                bWall = true;
                WallA = FVector2D(First->X,First->Y); WallB = FVector2D(Last->X,Last->Y);
                for (const FSiteProp& P : SiteProps)
                {
                    double G;
                    if (P.Kind != 0 || P.CellX != Cell.X || P.CellY != Cell.Y || !GroundZ(World,P.X,P.Y,G)) continue;
                    const double T = FMath::Clamp(FVector2D::DotProduct(FVector2D(P.X,P.Y) - WallA,WallB - WallA)/FMath::Max(1.,(WallB - WallA).SizeSquared()),0.,1.);
                    Lift = FMath::Max(Lift,G + 5 - FMath::Lerp(GroundA,GroundB,T));
                }
            }
        }
        auto WallTop = [&](const FSiteProp& P)
        {
            const double T = FMath::Clamp(FVector2D::DotProduct(FVector2D(P.X,P.Y) - WallA,WallB - WallA)/FMath::Max(1.,(WallB - WallA).SizeSquared()),0.,1.);
            return FMath::Lerp(GroundA,GroundB,T) + Lift;
        };
        for (const FSiteProp& P : SiteProps)
        {
            if (P.CellX != Cell.X || P.CellY != Cell.Y) continue;
            if (P.Kind == 6) continue;   // the mulch strip is built below
            UStaticMesh* Mesh = PropMesh(P);
            if (!Mesh) continue;
            const double Half = P.Kind == 0 ? 55. : P.Kind == 2 ? 120. : 0.;
            const FVector2D Along(FMath::Cos(FMath::DegreesToRadians(P.Yaw)),FMath::Sin(FMath::DegreesToRadians(P.Yaw)));
            double Mid = 0, Front = 0, Back = 0;
            if (!GroundZ(World,P.X,P.Y,Mid)) continue;
            Front = Back = Mid;
            if (Half > 0)
            {
                if (!GroundZ(World,P.X + Along.X*Half,P.Y + Along.Y*Half,Front)) Front = Mid;
                if (!GroundZ(World,P.X - Along.X*Half,P.Y - Along.Y*Half,Back)) Back = Mid;
            }
            const bool bSlope = false;   // a fence stays level, stepped to the lowest ground under each panel
            if (P.Kind == 2) Mid = FMath::Min(Mid,FMath::Min(Front,Back));
            const double Pitch = bSlope && Half > 0 ? FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Front - Back,Half*2)),-12.,12.) : 0.;
            FVector Scale(1), At(P.X,P.Y,Mid);
            FRotator Turn(Pitch,P.Yaw + (P.Kind == 0 ? 180. : 0.),0);
            switch (P.Kind)
            {
            case 0: Scale = FVector(1,.45,.45); At.Z = (bWall ? WallTop(P) : Mid) - 40; break;   // the 2.1 m scan squeezed to a 95 cm wall
            case 1:
                Scale = FVector(P.Size/FMath::Max(1.,Mesh->GetBounds().BoxExtent.Z*2));
                At.Z = (bWall ? WallTop(P) : Mid) + 50;
                break;
            case 7:
            {
                // A boulder stands on its side when Variant is 1 (the tall one), and is sunk a quarter of its height into the ground.
                const double K = P.Size/100.;
                Scale = FVector(K);
                if (P.Variant) { Turn.Roll = 90; At.Z = Mid + 121*K - 30*K; }
                else At.Z = Mid - 8*K - 10*K;
                break;
            }
            default: break;
            }
            auto* Piece = NewObject<UStaticMeshComponent>(Owner,*FString::Printf(TEXT("Site%d"),Serial++));
            Piece->SetStaticMesh(Mesh);
            Piece->SetMobility(EComponentMobility::Movable);
            Piece->SetCollisionProfileName(P.Kind == 1 || P.Kind == 6 ? TEXT("NoCollision") : TEXT("BlockAll"));
            Piece->SetupAttachment(Owner->GetRootComponent());
            Piece->RegisterComponent();
            // The scan has one finished face. It is turned to face the road, which lies on the wall's local -Y side.
            Piece->SetWorldTransform(FTransform(Turn,At,Scale));
        }

        // The mulch bed is one mesh draped on the ground: a grid of points across the strip, each set 1.5 cm above
        // the terrain under it, so the bed bends with the slope instead of lying in flat tiles.
        TArray<FVector> Verts; TArray<FVector2D> UVs; TArray<int32> Tris;
        constexpr int32 Across = 17;
        TArray<const FSiteProp*> Bed;
        for (const FSiteProp& P : SiteProps) if (P.Kind == 6 && P.CellX == Cell.X && P.CellY == Cell.Y) Bed.Add(&P);
        const int32 Rows = Bed.Num();
        auto Hash = [](int32 N,int32 Salt) { return FMath::Frac(FMath::Sin(N*12.9898 + Salt*78.233)*43758.5453); };
        for (int32 R=0;R<Rows;++R)
        {
            const FSiteProp& P = *Bed[R];
            const double A = FMath::DegreesToRadians(P.Yaw);
            const FVector2D Side(-FMath::Sin(A),FMath::Cos(A));
            // The edges wander in and out and sink into the ground, so the bed fades into the lawn with no straight line.
            const double Wander = 0.5 + 0.5*FMath::Sin(R*0.45) + 0.35*Hash(R,1);
            const double ExtentL = 55. + 30.*FMath::Min(1.,Wander), ExtentR = 55. + 30.*Hash(R,2) + 10.*FMath::Sin(R*0.3);
            const double EndSink = FMath::Clamp(FMath::Min(R,Rows - 1 - R)/4.,0.,1.);
            for (int32 I=0;I<Across;++I)
            {
                const double T = -1. + 2.*I/(Across - 1);
                const double Off = T < 0 ? T*ExtentL : T*ExtentR;
                const double X = P.X + Side.X*Off, Y = P.Y + Side.Y*Off;
                double Z = 0;
                if (!GroundZ(World,X,Y,Z)) Z = Verts.Num() ? Verts.Last().Z : 0;
                const double Edge = FMath::Clamp((FMath::Abs(T) - .6)/.4,0.,1.);
                const double Sink = FMath::Max(Edge,1. - EndSink)*9.;
                Verts.Add(FVector(X,Y,Z + 3. - Sink));
                UVs.Add(FVector2D(X,Y)/60.);
            }
            if (R > 0)
                for (int32 I=0;I<Across - 1;++I)
                {
                    const int32 A0 = (R - 1)*Across + I, B0 = R*Across + I;
                    Tris.Append({A0,B0,A0 + 1, A0 + 1,B0,B0 + 1});
                }
        }
        if (Rows > 1)
        {
            if (UMaterialInterface* Mulch = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Utility/RedMulch/M_RedMulch.M_RedMulch")))
            {
                TArray<FVector> Normals; Normals.Init(FVector::ZeroVector,Verts.Num());
                for (int32 T=0;T + 2 < Tris.Num();T += 3)
                {
                    FVector N = FVector::CrossProduct(Verts[Tris[T + 2]] - Verts[Tris[T]],Verts[Tris[T + 1]] - Verts[Tris[T]]);
                    if (N.Z < 0) N = -N;
                    for (int32 K=0;K<3;++K) Normals[Tris[T + K]] += N;
                }
                for (FVector& N : Normals) N = N.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
                auto* Strip = NewObject<UProceduralMeshComponent>(Owner,TEXT("MulchBed"));
                Strip->SetupAttachment(Owner->GetRootComponent());
                Strip->RegisterComponent();
                Strip->CreateMeshSection(0,Verts,Tris,Normals,UVs,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
                Strip->SetMaterial(0,Mulch);
                Strip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Strip->SetWorldTransform(FTransform::Identity);
            }
        }
    }
}

AColonialHouse::AColonialHouse()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Origin"));
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(false);   // every machine lands the house on the ground itself
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Pane(TEXT("/Game/OpenGoffstown/Environment/Buildings/M_WindowGlass.M_WindowGlass"));
    Cube = Shape.Object;
    Surface = Paint.Object;
    Glass = Pane.Object;
}

void AColonialHouse::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AColonialHouse,Index);
}

bool AColonialHouse::Frame(const TCHAR* Address,FVector2D& Center,double& Yaw,double& Width,double& Depth)
{
    for (const FLook& L : Looks)
        if (L.Address && FCString::Strcmp(L.Address,Address) == 0)
        {
            Center = FVector2D(L.X,L.Y); Yaw = L.Yaw; Width = L.W; Depth = L.D;
            return true;
        }
    return false;
}

void AColonialHouse::SpawnAll(UWorld* World)
{
    for (int32 I=0;I<UE_ARRAY_COUNT(Looks);++I)
    {
        if (Looks[I].CellX || Looks[I].CellY) continue;   // streamed with its tile
        const FTransform Place(FRotator(0,Looks[I].Yaw,0),FVector(Looks[I].X,Looks[I].Y,0));
        if (auto* House = World->SpawnActorDeferred<AColonialHouse>(AColonialHouse::StaticClass(),Place))
        {
            House->Index = I;
            House->FinishSpawning(Place);
        }
    }
}

// Houses in a streamed tile exist only while it is visible. Every machine places them
// itself, so nothing is replicated and a client never meets a house before its tile.
void AColonialHouse::SpawnTile(UWorld* World,FIntPoint Cell,bool bOpen)
{
    static TMap<FIntPoint,TArray<TWeakObjectPtr<AColonialHouse>>> Placed;
    auto& Here = Placed.FindOrAdd(Cell);
    for (auto& House : Here) if (House.IsValid()) House->Destroy();
    Here.Reset();
    if (!bOpen || !World) return;
    for (int32 I=0;I<UE_ARRAY_COUNT(Looks);++I)
    {
        if (Looks[I].CellX != Cell.X || Looks[I].CellY != Cell.Y) continue;
        const FTransform Place(FRotator(0,Looks[I].Yaw,0),FVector(Looks[I].X,Looks[I].Y,0));
        if (auto* House = World->SpawnActorDeferred<AColonialHouse>(AColonialHouse::StaticClass(),Place))
        {
            House->Index = I;
            House->SetReplicates(false);
            House->FinishSpawning(Place);
            Here.Add(House);
        }
    }
    for (const FSiteTree& Tree : SiteTrees)
        if (Tree.CellX == Cell.X && Tree.CellY == Cell.Y)
            for (TActorIterator<AForest> Forest(World); Forest; ++Forest)
                Forest->PlantSite(Cell,Tree.Species,Tree.X,Tree.Y,Tree.Height,Tree.Yaw);
}

void AColonialHouse::BeginPlay()
{
    Super::BeginPlay();
    if (!Looks[0].Address || Index < 0 || Index >= UE_ARRAY_COUNT(Looks)) return;
    Build();
}

void AColonialHouse::Build()
{
    const FLook& L = Looks[Index];
    const FString Features = L.Features;
    const bool bPorch = Features.Contains(TEXT("porch")), bBay = Features.Contains(TEXT("bay")),
               bDormers = Features.Contains(TEXT("dormers")), bPediment = Features.Contains(TEXT("pediment"));

    // The plain shell this house replaces: the municipal mesh whose center sits on the footprint.
    for (TActorIterator<AActor> It(GetWorld());It;++It)
    {
        auto* Root = It->GetRootComponent();
        if (!Root || Root->GetFName() != TEXT("MunicipalMesh")) continue;
        FVector Center, Extent;
        It->GetActorBounds(false,Center,Extent);
        if (FVector2D::Distance(FVector2D(Center),FVector2D(L.X,L.Y)) < 350 && Extent.GetMax() > 350 && Extent.GetMax() < 1500)
        {
            It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);
        }
    }

    auto GroundAt = [&](const FVector& Local) -> double
    {
        const FVector World = GetActorTransform().TransformPosition(FVector(Local.X,Local.Y,0));
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ColonialGround),false,this);
        if (GetWorld()->LineTraceSingleByChannel(Hit,FVector(World.X,World.Y,20000),FVector(World.X,World.Y,-20000),ECC_WorldStatic,Query))
            return Hit.ImpactPoint.Z;
        return GetActorLocation().Z;
    };

    // A modeled house: place the imported mesh instead of building the colonial from boxes. The mesh is
    // centred on the footprint with its front toward +Y, and its z = 0 is the grade at the front door.
    const int32 ModelAt = Features.Find(TEXT("model="));
    if (ModelAt != INDEX_NONE)
    {
        FString Path = Features.Mid(ModelAt + 6);
        int32 End = INDEX_NONE;
        if (Path.FindChar(TEXT(' '),End)) Path.LeftInline(End);
        const FString Name = FPaths::GetBaseFilename(Path);
        const FString Asset = FString::Printf(TEXT("/Game/OpenGoffstown/Buildings/%s.%s"),*Path,*Name);
        if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr,*Asset))
        {
            SetActorLocation(FVector(L.X,L.Y,GroundAt(FVector(-220,L.D/2+60,0))));
            auto* Shell = NewObject<UStaticMeshComponent>(this,TEXT("Model"));
            Shell->SetStaticMesh(Model);
            Shell->SetupAttachment(GetRootComponent());
            Shell->SetCollisionProfileName(TEXT("BlockAll"));
            Shell->RegisterComponent();
            const int32 PavingAt = Features.Find(TEXT("paving="));
            if (PavingAt != INDEX_NONE)
            {
                TArray<FString> Box;
                Features.Mid(PavingAt + 7).ParseIntoArray(Box,TEXT(","));
                if (Box.Num() >= 4) Pave(this,FCString::Atod(*Box[0]),FCString::Atod(*Box[1]),FCString::Atod(*Box[2]),FCString::Atod(*Box[3]));
            }
            PlaceSite(this,FIntPoint(L.CellX,L.CellY));
            return;
        }
        UE_LOG(LogTemp,Warning,TEXT("Modeled house %s is missing, using the colonial shell"),*Asset);
    }

    // Layout, in the house frame: +X runs right as seen from the road, +Y toward the road.
    const double W = L.W, D = L.D, Side = L.Wing;
    const double PorchD = bPorch ? 300 : 0;
    const double MainW = W*.62, WingW = W-MainW;
    const double MainD = FMath::Min(D-PorchD,920.);
    const double FrontY = D/2 - PorchD, BackY = FrontY - MainD;
    const double MainX0 = Side > 0 ? -W/2 : W/2-MainW, MainX1 = MainX0+MainW;
    const double WingX0 = Side > 0 ? MainX1 : -W/2, WingX1 = Side > 0 ? W/2 : MainX0;
    const double WingFront = FrontY-40, WingD = MainD*.8, WingBack = WingFront-WingD;
    const double MainEave = 550, WingEave = 290;

    // The floor stands a little above the lawn at the front door. The wing's garage sits at the
    // ground beside it, lower on a slope.
    const double Floor = GroundAt(FVector((MainX0+MainX1)/2,FrontY+120,0)) + 90;
    SetActorLocation(FVector(L.X,L.Y,Floor));
    const double WingOutX = Side > 0 ? W/2+160 : -W/2-160;
    const double WingGround = FMath::Clamp(GroundAt(FVector(WingOutX,(WingFront+WingBack)/2,0)) - Floor,-380.,-200.);

    TMap<FString,UMaterialInstanceDynamic*> Paints;
    auto Paint = [&](const TCHAR* Hex)
    {
        auto*& Found = Paints.FindOrAdd(Hex);
        if (!Found)
        {
            Found = UMaterialInstanceDynamic::Create(Surface,this);
            Found->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
        }
        return Found;
    };
    int32 Serial = 0;
    auto Part = [&](FVector At,FVector Size,UMaterialInterface* Look,bool bSolid,FQuat Turn = FQuat::Identity)
    {
        auto* Piece = NewObject<UStaticMeshComponent>(this,*FString::Printf(TEXT("Part%d"),Serial++));
        Piece->SetupAttachment(RootComponent);
        Piece->SetStaticMesh(Cube);
        Piece->SetRelativeTransform(FTransform(Turn,At,Size/100));
        Piece->SetMaterial(0,Look);
        Piece->SetCollisionProfileName(bSolid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
        if (!bSolid) Piece->SetCastShadow(false);
        Piece->RegisterComponent();
        return Piece;
    };
    auto* Siding = Paint(L.Siding);
    auto* Trim = Paint(TEXT("F2F1EC"));
    auto* Shutter = Paint(L.Shutters);
    auto* Shingles = Paint(L.Roof);
    auto* Concrete = Paint(TEXT("B1AEA6"));
    auto* Granite = Paint(TEXT("A9A59B"));

    // A shingle slab from a high point to a low point, long across `Ridge`.
    auto Slab = [&](FVector High,FVector Low,FVector Ridge,double Across,UMaterialInterface* Look)
    {
        FVector Normal = FVector::CrossProduct(Ridge,Low-High).GetSafeNormal();
        if (Normal.Z < 0) Normal = -Normal;
        Part((High+Low)/2 + Normal*5,FVector(Across,(Low-High).Size()+10,12),Look,true,
             FRotationMatrix::MakeFromXZ(Ridge,Normal).ToQuat());
    };
    // Block with gable ends: walls, roof ridge parallel to the facade, triangular ends.
    auto Block = [&](double X0,double X1,double YFront,double YBack,double Bottom,double Eave,bool bBothEnds)
    {
        const double Mid = (YFront+YBack)/2, Depth = YFront-YBack, Rise = Depth/2*.55;
        Part(FVector((X0+X1)/2,Mid,(Bottom+Eave)/2),FVector(X1-X0,Depth,Eave-Bottom),Siding,true);
        const FVector Ridge(1,0,0);
        const double Across = X1-X0+70, Drop = 40*Rise/(Depth/2);
        Slab(FVector((X0+X1)/2,Mid,Eave+Rise),FVector((X0+X1)/2,YFront+40,Eave-Drop),Ridge,Across,Shingles);
        Slab(FVector((X0+X1)/2,Mid,Eave+Rise),FVector((X0+X1)/2,YBack-40,Eave-Drop),Ridge,Across,Shingles);
        constexpr int32 Steps = 9;
        for (int32 I=0;I<Steps;++I)
        {
            const double H = Rise/Steps, Run = Depth*(1-(I+.5)/Steps);
            Part(FVector(X0+9,Mid,Eave+I*H+H/2),FVector(18,Run,H+1.5),Siding,true);
            if (bBothEnds) Part(FVector(X1-9,Mid,Eave+I*H+H/2),FVector(18,Run,H+1.5),Siding,true);
        }
        return Rise;
    };

    // Foundation and the two blocks.
    Part(FVector((MainX0+MainX1)/2,(FrontY+BackY)/2,-200),FVector(MainW,MainD,400),Concrete,true);
    const double MainRise = Block(MainX0,MainX1,FrontY,BackY,0,MainEave,true);
    {
        const double Bottom = WingGround-60;
        // The wing's outer end is its gable; the inner end meets the main block.
        const double Mid = (WingFront+WingBack)/2, Depth = WingD, Rise = Depth/2*.55;
        Part(FVector((WingX0+WingX1)/2,Mid,(Bottom+WingEave)/2),FVector(WingW,Depth,WingEave-Bottom),Siding,true);
        const double Across = WingW+70, Drop = 40*Rise/(Depth/2);
        Slab(FVector((WingX0+WingX1)/2,Mid,WingEave+Rise),FVector((WingX0+WingX1)/2,WingFront+40,WingEave-Drop),FVector(1,0,0),Across,Shingles);
        Slab(FVector((WingX0+WingX1)/2,Mid,WingEave+Rise),FVector((WingX0+WingX1)/2,WingBack-40,WingEave-Drop),FVector(1,0,0),Across,Shingles);
        constexpr int32 Steps = 8;
        const double OutX = Side > 0 ? WingX1 : WingX0;
        for (int32 I=0;I<Steps;++I)
        {
            const double H = Rise/Steps, Run = Depth*(1-(I+.5)/Steps);
            Part(FVector(OutX - Side*9,Mid,WingEave+I*H+H/2),FVector(18,Run,H+1.5),Siding,true);
        }
        // Two garage doors on the outer end, a window or bay above them.
        auto* Door = Paint(L.Garage);
        for (double Offset : {-(WingD*.25),WingD*.25})
        {
            Part(FVector(OutX+Side*4,Mid+Offset,WingGround+112),FVector(8,235,225),Trim,false);
            Part(FVector(OutX+Side*7,Mid+Offset,WingGround+108),FVector(6,215,210),Door,false);
            for (double Rail : {-60.,0.,60.})
                Part(FVector(OutX+Side*10.5,Mid+Offset,WingGround+108+Rail),FVector(2,215,3),Concrete,false);
        }
        if (bBay)
        {
            Part(FVector(OutX+Side*22,Mid,150),FVector(44,170,135),Trim,false);
            Part(FVector(OutX+Side*45,Mid,150),FVector(4,150,115),Glass,false);
        }
        else
        {
            Part(FVector(OutX+Side*3,Mid,160),FVector(7,104,150),Trim,false);
            Part(FVector(OutX+Side*6,Mid,160),FVector(4,88,134),Glass,false);
        }
    }

    // Windows with trim, panes and shutters. Face is +1 toward the road, -1 for the back.
    auto Window = [&](double X,double Y,double Z,double Face,bool bShutters)
    {
        Part(FVector(X,Y+Face*3,Z),FVector(104,6,160),Trim,false);
        Part(FVector(X,Y+Face*6,Z),FVector(88,3,144),Glass,false);
        Part(FVector(X,Y+Face*8,Z),FVector(3,2,144),Trim,false);
        Part(FVector(X,Y+Face*8,Z),FVector(88,2,3),Trim,false);
        if (bShutters)
            for (double Sign : {-1.,1.})
                Part(FVector(X+Sign*(52+17),Y+Face*3,Z),FVector(34,5,160),Shutter,false);
    };
    const double Bay = MainW/5;
    for (int32 Bay5=0;Bay5<5;++Bay5)
    {
        const double X = MainX0 + Bay*(Bay5+.5);
        Window(X,FrontY,420,1,true);
        if (Bay5 != 2) Window(X,FrontY,150,1,true);
        Window(X,BackY,420,-1,false);
        Window(X,BackY,150,-1,false);
    }
    Window((WingX0+WingX1)/2,WingFront,150,1,true);

    // Front door, steps and (where the house has one) a pediment.
    const double DoorX = MainX0 + MainW/2;
    Part(FVector(DoorX,FrontY+3,110),FVector(150,6,225),Trim,false);
    Part(FVector(DoorX,FrontY+7,105),FVector(100,6,210),Paint(L.Door),false);
    Part(FVector(DoorX,FrontY+9,115),FVector(52,2,100),Paint(L.Door),false);
    if (bPediment)
    {
        Part(FVector(DoorX,FrontY+14,236),FVector(190,28,14),Trim,false);
        Part(FVector(DoorX,FrontY+14,252),FVector(130,22,16),Trim,false);
        for (double Sign : {-1.,1.})
            Part(FVector(DoorX+Sign*82,FrontY+10,120),FVector(14,12,240),Trim,false);
    }
    if (!bPorch)
    {
        Part(FVector(DoorX,FrontY+55,-12),FVector(190,80,30),Granite,true);
        Part(FVector(DoorX,FrontY+105,-47),FVector(170,60,30),Granite,true);
    }

    // Farmer's porch across the front, wrapping around the end away from the wing.
    if (bPorch)
    {
        const double PX0 = Side > 0 ? MainX0-260 : MainX0, PX1 = Side > 0 ? MainX1 : MainX1+260;
        const double Len = PX1-PX0, PMid = (PX0+PX1)/2, Out = FrontY+PorchD;
        Part(FVector(PMid,FrontY+PorchD/2,-8),FVector(Len,PorchD,20),Trim,true);
        Part(FVector(PMid,Out-2,-48),FVector(Len,3,60),Trim,false);   // lattice skirt
        Slab(FVector(PMid,FrontY,300),FVector(PMid,Out+25,235),FVector(1,0,0),Len+40,Shingles);
        for (double Post = PX0+10; Post <= PX1-10; Post += Len/6)
            Part(FVector(Post,Out-12,140),FVector(11,11,270),Trim,false);
        for (double Rail : {18.,92.})
            Part(FVector(PMid,Out-12,Rail),FVector(Len,5,6),Trim,false);
        // Wrapped end.
        const double EndX = Side > 0 ? PX0 : PX1;
        Part(FVector(EndX+Side*0,FrontY-80,-8),FVector(20,300,20),Trim,false);
        Part(FVector(DoorX,FrontY+PorchD/2+10,-28),FVector(150,150,40),Granite,true);
    }

    // Dormers on the front slope.
    if (bDormers)
    {
        for (double Frac : {.28,.72})
        {
            const double X = MainX0 + MainW*Frac, Mid = (FrontY+BackY)/2;
            const double Along = MainD/2*.5, Y = Mid+Along;
            const double Z = MainEave + MainRise*(1-Along/(MainD/2));
            Part(FVector(X,Y,Z+50),FVector(130,110,120),Siding,true);
            Part(FVector(X,Y+57,Z+52),FVector(100,5,130),Trim,false);
            Part(FVector(X,Y+60,Z+52),FVector(76,3,108),Glass,false);
            Slab(FVector(X,Y-30,Z+150),FVector(X,Y+70,Z+105),FVector(1,0,0),160,Shingles);
            Slab(FVector(X,Y-30,Z+150),FVector(X,Y-130,Z+105),FVector(1,0,0),160,Shingles);
        }
    }

    // Chimney at the back where wing and main block meet.
    Part(FVector(Side > 0 ? MainX1-50 : MainX0+50,BackY+60,MainEave),FVector(80,110,500),Siding,true);
    Part(FVector(Side > 0 ? MainX1-50 : MainX0+50,BackY+60,MainEave+260),FVector(94,124,16),Trim,false);
}
