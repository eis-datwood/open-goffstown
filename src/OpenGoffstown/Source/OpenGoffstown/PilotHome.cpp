#include "Exploration.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"

APilotHome::APilotHome()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Threshold"));
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube = Shape.Object;
    Surface = Paint.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Pane(TEXT("/Game/OpenGoffstown/Environment/Buildings/M_WindowGlass.M_WindowGlass"));
    Glass = Pane.Object;
}

void APilotHome::BeginPlay()
{
    Super::BeginPlay();
    // The original town export predates persistent actor tags. Match its unique
    // mesh pivot on packaged clients as well as the server.
    for (TActorIterator<AActor> It(GetWorld());It;++It)
    {
        if (It->ActorHasTag(TEXT("Building6040")) ||
            (It->GetActorLocation().Equals(FVector(7894.69,6406.45,3593.31),1) &&
             It->GetRootComponent() && It->GetRootComponent()->GetFName()==TEXT("MunicipalMesh")))
        {
            It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);
            if (!BuildFromBlender()) Build();
            ApplyState();
            return;
        }
    }
    UE_LOG(LogTemp,Error,TEXT("Building 6040 missing. Retaining the existing town geometry."));
}

// goff.BlenderHouse 0 brings back the original procedural house for comparison.
static TAutoConsoleVariable<int32> CVarBlenderHouse(TEXT("goff.BlenderHouse"),1,TEXT("Use the Blender model of 62 Alene Lane when it is imported"));

// The Blender model (blender/houses/62-alene-lane). Its origin is the front door threshold, the same
// anchor as this actor. Blender faces -Y and Unreal flips Y on import, so it is turned half a circle.
bool APilotHome::BuildFromBlender()
{
    if (!CVarBlenderHouse.GetValueOnGameThread()) return false;
    auto* Shell = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/OpenGoffstown/Buildings/62-alene-lane/SM_House62.SM_House62"));
    if (!Shell) return false;
    auto Add = [&](UStaticMesh* Mesh,const TCHAR* Name,bool bCollide)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this,Name);
        Part->SetupAttachment(RootComponent);
        Part->SetNetAddressable();
        Part->SetMobility(EComponentMobility::Static);
        Part->SetStaticMesh(Mesh);
        Part->SetRelativeRotation(FRotator(0,180,0));
        Part->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
        Part->RegisterComponent();
    };
    // Keep the floor in world space. A runtime movable floor causes character
    // moves to be relative to a component the peer may not have resolved.
    RootComponent->SetMobility(EComponentMobility::Static);
    Add(Shell,TEXT("BlenderShell"),true);
    // Garage doors: each is cut into horizontal panels (SM_House62_GarageN_Sk). Mesh space to actor space is a
    // half turn about Z. A door's width is its longer horizontal extent; it rolls into the garage along the other.
    for (int32 I=1;I<=2;++I)
    {
        TArray<UStaticMesh*> Panels;
        FBox Whole(ForceInit);
        for (int32 K=0;K<GarageSections;++K)
        {
            auto* Leaf = LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/OpenGoffstown/Buildings/62-alene-lane/SM_House62_Garage%d_S%d.SM_House62_Garage%d_S%d"),I,K,I,K));
            if (!Leaf) break;
            Panels.Add(Leaf);
            Whole += Leaf->GetBounds().GetBox();
        }
        if (Panels.Num() != GarageSections) continue;
        const FVector C = Whole.GetCenter(), E = Whole.GetExtent();
        const FVector Mid(-C.X,-C.Y,C.Z);
        const FVector Thin = E.X > E.Y ? FVector::YAxisVector : FVector::XAxisVector;
        const FVector House = Shell->GetBounds().Origin;
        const FVector Inward = Thin * (FVector::DotProduct(FVector(-House.X,-House.Y,0) - FVector(Mid.X,Mid.Y,0),Thin) >= 0 ? 1. : -1.);
        for (int32 K=0;K<GarageSections;++K)
        {
            auto* Part = NewObject<UStaticMeshComponent>(this,*FString::Printf(TEXT("GarageDoor%d_%d"),I,K));
            Part->SetupAttachment(RootComponent);
            Part->SetStaticMesh(Panels[K]);
            Part->SetRelativeRotation(FRotator(0,180,0));
            Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Part->RegisterComponent();
            const FVector O = Panels[K]->GetBounds().Origin;
            PanelAt.Add(FVector(-O.X,-O.Y,O.Z));
            Garage.Add(Part);
        }
        GarageAt.Add(Mid);
        GarageIn.Add(Inward);
        GarageAxis.Add(FVector::CrossProduct(FVector::UpVector,Inward).GetSafeNormal());
        GarageTop.Add(C.Z + E.Z);
        GarageT.Add(0.f);
    }
    // Doors: one mesh each, hinged on the edge the table (written by the Blender export) gives. Closed doors block.
    struct FLeafSpec { const TCHAR* Name; FVector Hinge; };
    static const FLeafSpec Specs[] = {
#include "PilotHomeDoors.inc"
    };
    for (const FLeafSpec& Spec : Specs)
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/OpenGoffstown/Buildings/62-alene-lane/SM_House62_%s.SM_House62_%s"),Spec.Name,Spec.Name));
        if (!Mesh) continue;
        auto* Part = NewObject<UStaticMeshComponent>(this,Spec.Name);
        Part->SetupAttachment(RootComponent);
        Part->SetStaticMesh(Mesh);
        Part->SetRelativeRotation(FRotator(0,180,0));
        Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Part->RegisterComponent();
        const FVector O = Mesh->GetBounds().Origin;
        LeafAt.Add(FVector(-O.X,-O.Y,O.Z));
        LeafHinge.Add(Spec.Hinge);
        LeafSlide.Add(FCString::Strcmp(Spec.Name,TEXT("Door_Slider")) == 0 ? FVector(73,0,0) : FVector::ZeroVector);
        LeafT.Add(0.f);
        Leaves.Add(Part);
    }
    return true;
}

void APilotHome::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(APilotHome,Open);
    DOREPLIFETIME(APilotHome,Lit);
    DOREPLIFETIME(APilotHome,GarageOpen);
    DOREPLIFETIME(APilotHome,LeafOpen);
}

namespace
{
    // The door leaf sits inside the jamb depth and swings inward on its left hinge.
    constexpr double DoorY = 6, DoorHalf = 69, DoorSwing = 90;
}

void APilotHome::ApplyState()
{
    // The garage doors move in Tick toward their replicated target.
    SetActorTickEnabled(true);
    if (!Door) return;
    const double Yaw = FMath::DegreesToRadians(Open ? DoorSwing : 0.);
    Door->SetRelativeLocation(FVector(-DoorHalf+DoorHalf*FMath::Cos(Yaw),
                                      DoorY+DoorHalf*FMath::Sin(Yaw),115));
    Door->SetRelativeRotation(FRotator(0,Open ? DoorSwing : 0.,0));
    for (auto& Light : Lights) Light->SetVisibility(Lit);
}

// A sectional door rolls up its track: panels rise straight up just inside the opening, follow a quarter
// bend and end lying flat under the ceiling, stacked in their original order. Each panel's place on the track
// is its distance below the bend plus how far the door has travelled.
void APilotHome::PoseGarage(int32 I)
{
    constexpr double Clear = 12;                    // how far the track sits inside the wall
    // The rolled-up door must lie under the garage ceiling, which is the family room floor just above the
    // top of the opening. A tight bend that ends 15 cm under the top of the opening keeps it below the floor.
    const double Radius = 8.;
    const double Head = GarageTop[I] - 15. - Radius;
    const double Quarter = HALF_PI * Radius;
    const FVector Up = FVector::UpVector;
    // The lowest panel must finish flat, so the door travels this far in all.
    double Lowest = Head;
    for (int32 K=0;K<GarageSections;++K) Lowest = FMath::Min(Lowest,PanelAt[I*GarageSections+K].Z);
    const double Travel = (Head - Lowest) + Quarter + 30;
    const float T = GarageT[I];
    const double U = Travel * (T*T*(3.f - 2.f*T));
    const double Ease = FMath::Min(1.,U / 30.);
    for (int32 K=0;K<GarageSections;++K)
    {
        const FVector At = PanelAt[I*GarageSections+K];
        const double Along = U - (Head - At.Z);      // distance past the bend (negative: still on the straight)
        double Phi = 0, Dx = 0, Dz = U;
        if (Along > Quarter) { Phi = HALF_PI; Dx = Radius + (Along - Quarter); Dz = Head + Radius - At.Z; }
        else if (Along > 0)  { Phi = Along / Radius; Dx = Radius * (1 - FMath::Cos(Phi)); Dz = Head + Radius * FMath::Sin(Phi) - At.Z; }
        Dx += Clear * Ease;
        const FQuat Turn(GarageAxis[I],Phi);
        auto* Part = Garage[I*GarageSections+K].Get();
        Part->SetRelativeRotation(Turn * FQuat(FRotator(0,180,0)));
        Part->SetRelativeLocation(At + GarageIn[I]*Dx + Up*Dz - Turn.RotateVector(At));
        // The panels keep blocking while they travel: nobody walks through a rising door.
        Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    }
}

// A hinged door swings 90 degrees about its hinge edge (a yaw of -90 in actor space, see the Blender export).
// It only blocks while closed.
void APilotHome::PoseLeaf(int32 I)
{
    const float T = LeafT[I];
    if (!LeafSlide[I].IsZero())
    {
        Leaves[I]->SetRelativeRotation(FRotator(0,180,0));
        Leaves[I]->SetRelativeLocation(LeafSlide[I] * (T*T*(3.f - 2.f*T)));
        Leaves[I]->SetCollisionEnabled(T > .02f ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
        return;
    }
    const double Angle = -90. * (T*T*(3.f - 2.f*T));
    const FQuat Turn(FVector::UpVector,FMath::DegreesToRadians(Angle));
    const FVector H = LeafHinge[I];
    Leaves[I]->SetRelativeRotation(Turn * FQuat(FRotator(0,180,0)));
    Leaves[I]->SetRelativeLocation(H - Turn.RotateVector(H));
    Leaves[I]->SetCollisionEnabled(T > .02f ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}

void APilotHome::Tick(float Delta)
{
    Super::Tick(Delta);
    bool bMoving = false;
    for (int32 I=0;I<Leaves.Num() && I<LeafT.Num() && I<LeafHinge.Num();++I)
    {
        const float Goal = ((LeafOpen >> I) & 1) ? 1.f : 0.f;
        if (FMath::IsNearlyEqual(LeafT[I],Goal)) continue;
        LeafT[I] = FMath::FInterpConstantTo(LeafT[I],Goal,Delta,1.f/.7f);
        PoseLeaf(I);
        bMoving = true;
    }
    for (int32 I=0;I<GarageT.Num() && I<GarageAxis.Num() && (I+1)*GarageSections<=Garage.Num();++I)
    {
        const float Goal = ((GarageOpen >> I) & 1) ? 1.f : 0.f;
        if (FMath::IsNearlyEqual(GarageT[I],Goal)) continue;
        GarageT[I] = FMath::FInterpConstantTo(GarageT[I],Goal,Delta,1.f/4.f);
        PoseGarage(I);
        bMoving = true;
    }
    if (!bMoving) SetActorTickEnabled(false);
}

void APilotHome::Use(AWalker* Walker)
{
    // The garage doors: the one you are close to and looking at.
    int32 Best = -1;
    double BestAim = .8;
    const FVector Eye = Walker->GetActorLocation() + FVector(0,0,76);
    for (int32 I=0;I<GarageAt.Num();++I)
    {
        const FVector At = GetActorTransform().TransformPosition(GarageAt[I]);
        if (FVector::Dist(At,Eye) > 420) continue;
        const double Aim = FVector::DotProduct(Walker->GetControlRotation().Vector(),(At-Eye).GetSafeNormal());
        if (Aim > BestAim) { BestAim = Aim; Best = I; }
    }
    // The hinged doors: the nearest one you are looking at wins over a garage door if you aim at it more squarely.
    int32 BestLeaf = -1;
    double LeafAim = .88;
    for (int32 I=0;I<LeafAt.Num();++I)
    {
        const FVector At = GetActorTransform().TransformPosition(LeafAt[I]);
        if (FVector::Dist(At,Eye) > 300) continue;
        const double Aim = FVector::DotProduct(Walker->GetControlRotation().Vector(),(At-Eye).GetSafeNormal());
        if (Aim > LeafAim) { LeafAim = Aim; BestLeaf = I; }
    }
    if (BestLeaf >= 0 && (Best < 0 || LeafAim > BestAim))
    {
        LeafOpen ^= (1 << BestLeaf);
        ApplyState();
        ForceNetUpdate();
        return;
    }
    if (Best >= 0)
    {
        GarageOpen ^= (1 << Best);
        ApplyState();
        ForceNetUpdate();
        return;
    }
    if (!Door) return;
    FVector P = GetActorTransform().InverseTransformPosition(Walker->GetActorLocation());
    if (FMath::Abs(P.Z-90)>130) return;
    const FVector Switch(135,18,135);
    const FVector Look = GetActorTransform().InverseTransformVectorNoScale(Walker->GetControlRotation().Vector());
    const FVector ToSwitch = (Switch-P-FVector(0,0,76)).GetSafeNormal();
    if (P.Y>0 && FVector::Dist2D(P,Switch)<185 && FVector::DotProduct(Look,ToSwitch)>.91)
        Lit = !Lit;
    else if (P.Size2D()<210 &&
             FVector::DotProduct(Look,(Door->GetRelativeLocation()-P-FVector(0,0,76)).GetSafeNormal())>.8)
    {
        if (Open)
            for (TActorIterator<AWalker> It(GetWorld());It;++It)
            {
                FVector Q = GetActorTransform().InverseTransformPosition(It->GetActorLocation());
                // Closing sweeps the whole interior arc of the leaf.
                if (FMath::Abs(Q.X)<104 && Q.Y>DoorY-38 && Q.Y<DoorY+2*DoorHalf+16 &&
                    FMath::Abs(Q.Z-90)<150) return;
            }
        else
            for (TActorIterator<AWalker> It(GetWorld());It;++It)
            {
                FVector Q = GetActorTransform().InverseTransformPosition(It->GetActorLocation());
                // Opening swings the leaf against the left jamb on the interior side.
                if (Q.X<-30 && Q.X>-110 && Q.Y>DoorY-20 && Q.Y<DoorY+2*DoorHalf+16 &&
                    FMath::Abs(Q.Z-90)<150) return;
            }
        Open = !Open;
    }
    else return;
    ApplyState();
    ForceNetUpdate();
}

void APilotHome::Build()
{
    enum Finish { Siding, Oak, Plaster, Roof, Trim, Blue, Brass, Stone,
                  Walnut, Rust, Sage, Linen, Slate, Brick, Honey, Pine,
                  Carpet, Vinyl, Counter, Taupe };
    TArray<UMaterialInstanceDynamic*> Paint;
    for (const TCHAR* Hex : {TEXT("D3D8D9"),TEXT("A57955"),TEXT("E7DDC9"),TEXT("26282B"),
                             TEXT("F9F3E2"),TEXT("235567"),TEXT("DFAB49"),TEXT("77766E"),
                             TEXT("644333"),TEXT("B65534"),TEXT("667965"),TEXT("D8C8AD"),
                             TEXT("23333B"),TEXT("8F493B"),TEXT("BF9068"),TEXT("315445"),TEXT("B9AD9D"),TEXT("E8E2CE"),
                             TEXT("D4D0C6"),TEXT("8A7660")})
    {
        auto* M = UMaterialInstanceDynamic::Create(Surface,this);
        M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
        Paint.Add(M);
    }
    int32 Serial = 0;
    auto Box = [&](double X,double Y,double Z,double W,double D,double H,Finish Color,double Pitch=0.)
    {
        // Stable names let every machine resolve the same wall when one breaks.
        auto* Part = NewObject<UStaticMeshComponent>(this,*FString::Printf(TEXT("Part%d"),Serial++));
        Part->SetupAttachment(RootComponent);
        Part->SetStaticMesh(Cube);
        Part->SetRelativeTransform(FTransform(FRotator(Pitch,0,0),FVector(X,Y,Z),FVector(W,D,H)/100));
        Part->SetMaterial(0,Paint[Color]);
        Part->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Part->RegisterComponent();
        return Part;
    };
    // Batch non-interactive details by finish. Furniture and the shell keep
    // simple blocking shapes so trim never catches the walking capsule.
    TMap<int32,UInstancedStaticMeshComponent*> Groups;
    auto Detail = [&](double X,double Y,double Z,double W,double D,double H,Finish Color,
                      double Pitch=0.,double Roll=0.)
    {
        auto*& Batch = Groups.FindOrAdd(Color);
        if (!Batch)
        {
            Batch = NewObject<UInstancedStaticMeshComponent>(this);
            Batch->SetupAttachment(RootComponent);
            Batch->SetStaticMesh(Cube);
            Batch->SetMaterial(0,Paint[Color]);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        Batch->AddInstance(FTransform(FRotator(Pitch,0,Roll),FVector(X,Y,Z),FVector(W,D,H)/100));
    };
    // Local frame: X runs along the front facade (wing on +X), Y runs from the
    // front wall (Y=0) to the back, Z=0 is the first floor. All dimensions in cm.
    // Dimensions follow the town's building record: main block 34 x 24 ft,
    // one-story west wing 14 x 22 ft set back 2 ft, 5 ft full-width front porch,
    // 12 x 12 ft rear deck, two-car garage under the wing.
    constexpr double HW = 518, Depth = 732, Wing0 = 518, Wing1 = 945, WingFront = 61;
    constexpr double Floor2 = 290, Eave = 535, Rise = 240, WingEave = 270, WingRise = 170;
    struct FHole { double C,W,Sill,Top; };
    // Oriented slab for sloped roofs. U runs along the slope, V across it.
    auto Slope = [&](FVector Center,FVector U,FVector V,double Length,double Width,double Thick,Finish Color)
    {
        auto*& Batch = Groups.FindOrAdd(Color);
        if (!Batch)
        {
            Batch = NewObject<UInstancedStaticMeshComponent>(this);
            Batch->SetupAttachment(RootComponent);
            Batch->SetStaticMesh(Cube);
            Batch->SetMaterial(0,Paint[Color]);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        const FQuat Rotation = FRotationMatrix::MakeFromXY(U.GetSafeNormal(),V.GetSafeNormal()).ToQuat();
        Batch->AddInstance(FTransform(Rotation,Center,FVector(Length,Width,Thick)/100));
    };
    // Wall with openings. Along X when AlongX, at Y=Fixed; otherwise along Y at X=Fixed.
    // Out is the outward side (-1, 0 or +1). Hole sills and tops are relative to Z0.
    auto Wall = [&](bool AlongX,double Fixed,double A0,double A1,double Z0,double Z1,
                    TArray<FHole> Holes,int Out)
    {
        Holes.Sort([](const FHole& L,const FHole& R){ return L.C<R.C; });
        auto Piece = [&](double P0,double P1,double B0,double B1)
        {
            if (P1-P0<1 || B1-B0<1) return;
            const double Mid = (P0+P1)/2, Length = P1-P0;
            if (AlongX) Box(Mid,Fixed,(B0+B1)/2,Length,20,B1-B0,Plaster);
            else Box(Fixed,Mid,(B0+B1)/2,20,Length,B1-B0,Plaster);
            if (!Out) return;
            for (double V=Z0+8+15*FMath::CeilToInt((B0-Z0-8)/15); V<B1; V+=15)
            {
                if (AlongX) Detail(Mid,Fixed+Out*11.5,V,Length,2,16,Siding,0,Out*6);
                else Detail(Fixed+Out*11.5,Mid,V,2,Length,16,Siding,Out*6);
            }
        };
        double From = A0;
        for (const FHole& H : Holes)
        {
            Piece(From,H.C-H.W/2,Z0,Z1);
            Piece(H.C-H.W/2,H.C+H.W/2,Z0,Z0+H.Sill);
            Piece(H.C-H.W/2,H.C+H.W/2,Z0+H.Top,Z1);
            From = H.C+H.W/2;
        }
        Piece(From,A1,Z0,Z1);
    };
    // Each window occupies a 120 x 132 cm opening (sill 96, head 228).
    auto Window = [&](int X,int Y,int Z,bool Side)
    {
        auto Frame = [&](int U,int V,int Width,int Thick,int Height)
        {
            Detail(X+(Side?0:U),Y+(Side?U:0),Z+V,Side?Thick:Width,Side?Width:Thick,Height,Trim);
        };
        auto* Pane = Box(X,Y,Z+162,Side?1:120,Side?120:1,132,Trim);
        Pane->SetMaterial(0,Glass);
        Pane->SetCastShadow(false);
        Frame(0,95,144,37,9);
        Frame(0,231,140,31,12);
        for (int U : {-61,61}) Frame(U,162,9,29,132);
        for (int U : {-20,20}) Frame(U,162,3,6,132);
        for (int V : {129,162,195}) Frame(0,V,120,8,V==162?6:3);
    };
    auto Glazed = [](double C){ return FHole{C,120,96,228}; };
    // Shutters on either side of a window along a front or back wall.
    auto Shutters = [&](double X,double Y,double Z,int Out)
    {
        for (int Sign : {-1,1}) Detail(X+Sign*76,Y+Out*15,Z+162,30,6,139,Slate);
    };

    // Foundation, floors and the garage level under the wing.
    Box(0,Depth/2,-158,2*HW+4,Depth+4,300,Stone);
    Box((Wing0+Wing1)/2+4,(WingFront+Depth)/2,-158,Wing1-Wing0+16,Depth-WingFront+4,300,Stone);
    Box(0,Depth/2,-8,2*HW,Depth,16,Carpet);
    Detail(-324,549,.5,388,366,1,Vinyl);
    Detail(324,549,.5,388,366,1,Vinyl);
    Detail(0,376,.5,260,712,1,Linen);
    Box((Wing0+Wing1)/2,(WingFront+Depth)/2,-8,Wing1-Wing0,Depth-WingFront,16,Carpet);
    // Two white panel garage doors with a row of small windows, as photographed.
    for (int Y : {261,531})
    {
        Detail(Wing1+12,Y,-103,6,250,185,Linen);
        for (int V : {-90,-140}) Detail(Wing1+16,Y,V,3,242,3,Trim);
        for (int X : {-90,-30,30,90}) Detail(Wing1+16,Y+X,-38,3,50,34,Slate);
        for (int Edge : {-127,127}) Detail(Wing1+15,Y+Edge,-103,4,8,188,Trim);
        Detail(Wing1+15,Y,-9,4,262,8,Trim);
    }

    // Front porch: deck, steps, posts, railings, shed roof.
    Box(0,-76,-8,2*HW+24,152,16,Oak);
    Box(0,-76,-158,2*HW+14,150,300,Stone);
    for (int I=0;I<2;++I) Box(0,-165-30*I,-17*(I+1)-60,240,30,120,Stone);
    for (double X : {-HW,-350.,-130.,130.,350.,HW}) Box(X,-142,126,14,14,252,Trim);
    for (int Sign : {-1,1})
    {
        const double From = Sign>0 ? 130 : -HW, To = Sign>0 ? HW : -130;
        Box((From+To)/2,-142,95,To-From,6,8,Trim);
        Box((From+To)/2,-142,15,To-From,6,8,Trim);
        for (double X=From+10;X<To;X+=20) Detail(X,-142,56,4,4,80,Trim);
    }
    // Both ends of the porch carry the same rail as the front: top and bottom rails with balusters.
    for (int Sign : {-1,1})
    {
        Box(Sign*HW,-76,95,6,152,8,Trim);
        Box(Sign*HW,-76,15,6,152,8,Trim);
        for (double Y=-132;Y<-5;Y+=20) Detail(Sign*HW,Y,56,4,4,80,Trim);
    }
    Slope(FVector(0,-95,262),FVector(0,-190,-30),FVector(1,0,0),192,2*HW+70,14,Roof);
    Slope(FVector(0,-95,254),FVector(0,-190,-30),FVector(1,0,0),194,2*HW+74,6,Trim);

    // Front wall and door.
    Door = Box(0,DoorY,115,2*DoorHalf,8,230,Slate);
    Detail(-78,24,237,310,8,6,Slate);
    for (int Face : {-1,1})
    {
        auto DoorPart = [&](double X,double Z,double W,double H,Finish Color)
        {
            auto* Part=Box(X,DoorY+Face*5,Z,W,3,H,Color);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->AttachToComponent(Door,FAttachmentTransformRules::KeepWorldTransform);
        };
        for (int X : {-32,32})
            for (int Z : {58,168}) DoorPart(X,Z,51,87,Slate);
        DoorPart(58,110,6,32,Brass);
    }
    Box(135,14,135,14,8,22,Brass);
    for (int Sign : {-1,1})
    {
        Box(Sign*74,0,115,8,26,230,Trim);
        for (int Edge : {Sign*92,Sign*118}) Detail(Edge,-8,117,4,10,200,Trim);
        auto* Light = Box(Sign*105,0,117,24,1,190,Trim);
        Light->SetMaterial(0,Glass);
        Light->SetCastShadow(false);
    }
    Box(0,0,235,156,26,10,Trim);
    {
        TArray<FHole> Ground{FHole{0,140,0,230},FHole{-105,30,20,215},FHole{105,30,20,215}};
        for (double C : {-410.,-210.,210.,410.}) Ground.Add(Glazed(C));
        Wall(true,0,-HW,HW,0,Floor2,Ground,-1);
        TArray<FHole> Upper;
        for (double C : {-410.,-205.,0.,205.,410.}) Upper.Add(Glazed(C));
        Wall(true,0,-HW,HW,Floor2,Eave,Upper,-1);
        for (double C : {-410.,-210.,210.,410.}) { Window(C,0,0,false); Shutters(C,0,0,-1); }
        for (double C : {-410.,-205.,0.,205.,410.}) { Window(C,0,Floor2,false); Shutters(C,0,Floor2,-1); }
    }

    // Back wall of the main block, with the door onto the deck.
    {
        TArray<FHole> Ground{FHole{-183,100,0,215},Glazed(-410),Glazed(183),Glazed(410)};
        Wall(true,Depth,-HW,HW,0,Floor2,Ground,1);
        for (double C : {-410.,183.,410.}) Window(C,Depth,0,false);
        TArray<FHole> Upper;
        for (double C : {-400.,-150.,150.,400.}) { Upper.Add(Glazed(C)); Window(C,Depth,Floor2,false); }
        Wall(true,Depth,-HW,HW,Floor2,Eave,Upper,1);
        for (double C : {-400.,-150.,150.,400.}) Shutters(C,Depth,Floor2,1);
        Detail(-183,Depth+10,110,100,4,215,Slate);
    }
    // West end of the main block (the gable end on the left of the facade).
    {
        TArray<FHole> Ground{Glazed(190),Glazed(540)};
        Wall(false,-HW,0,Depth,0,Floor2,Ground,-1);
        Wall(false,-HW,0,Depth,Floor2,Eave,Ground,-1);
        for (double Y : {190.,540.}) { Window(-HW,Y,0,true); Window(-HW,Y,Floor2,true); }
    }
    // East end of the main block. The opening to the wing is on the first floor.
    {
        TArray<FHole> Link{FHole{255,170,0,225}};
        Wall(false,Wing0,0,Depth,0,Floor2,Link,0);
        // Above the wing's vaulted ceiling this wall is exterior. Inside the great room
        // it is plain plaster, so only the part clear of the wing roof gets siding.
        Wall(false,Wing0,0,Depth,Floor2,WingEave+WingRise,{},0);
        Wall(false,Wing0,0,Depth,WingEave+WingRise,Eave,{},1);
        // The outside face is also exposed beside the porch (the wing sits back from the
        // front) and above both slopes of the wing roof, so clad those parts as well.
        const double WHalf = (Depth-WingFront)/2, WMid = (Depth+WingFront)/2;
        auto Strip = [&](double V,double Y0,double Y1)
        {
            if (Y1-Y0 > 2) Detail(Wing0+11.5,(Y0+Y1)/2,V,2,Y1-Y0,16,Siding,6);
        };
        for (double V=8; V<WingEave+WingRise; V+=15)
        {
            if (V < WingEave) { Strip(V,0,WingFront); continue; }
            const double Gap = WHalf*(1-(V-WingEave)/WingRise);   // half width of the roof at this height
            Strip(V,0,WMid-Gap);
            Strip(V,WMid+Gap,Depth);
        }
    }
    // One-story wing, set back from the porch, with the garage below it.
    {
        TArray<FHole> Front{Glazed(730)};
        Wall(true,WingFront,Wing0,Wing1,0,WingEave,Front,-1);
        Window(730,WingFront,0,false);
        Shutters(730,WingFront,0,-1);
        Wall(true,Depth,Wing0,Wing1,0,WingEave,Front,1);
        Window(730,Depth,0,false);
        TArray<FHole> End{FHole{396,150,70,230}};
        Wall(false,Wing1,WingFront,Depth,0,WingEave,End,1);
        // Double window with an arched transom on the gable end.
        auto* Pane = Box(Wing1,396,150,1,150,160,Trim);
        Pane->SetMaterial(0,Glass);
        Pane->SetCastShadow(false);
        for (int Edge : {-80,0,80}) Detail(Wing1+3,396+Edge,150,8,Edge ? 8 : 5,168,Trim);
        Detail(Wing1+3,396,66,12,176,8,Trim);
        Detail(Wing1+3,396,150,8,160,6,Trim);
        for (int H=0; H<75; H+=8)
        {
            const double Span = 2*FMath::Sqrt(75.*75.-H*H);
            Detail(Wing1+3,396,235+H,6,Span+12,9,Trim);
            Detail(Wing1+5,396,235+H,3,Span,9,Slate);
        }
    }

    // Second floor with a stairwell over the entrance hall.
    Box(-323,Depth/2,Floor2-9,390,Depth,18,Plaster);
    Box(245,Depth/2,Floor2-9,546,Depth,18,Plaster);
    Box(-78,85,Floor2-9,100,170,18,Plaster);
    Box(-78,675,Floor2-9,100,114,18,Plaster);
    Detail(-323,Depth/2,Floor2+.5,390,Depth,1,Carpet);
    Detail(245,Depth/2,Floor2+.5,546,Depth,1,Carpet);
    Detail(-78,85,Floor2+.5,100,170,1,Carpet);
    Detail(-78,675,Floor2+.5,100,114,1,Carpet);
    for (int I=0; I<16; ++I)
    {
        const double Top = (I+1)*Floor2/16.;
        Box(-78,170+28*I+14,Top/2,100,28,Top,Walnut);
    }
    Box(-28,394,Floor2+50,8,448,100,Trim);
    Box(-78,165,Floor2+50,100,8,100,Trim);
    // Attic floor (the finished third level) with the opening for the attic stairs.
    Box(-323,Depth/2,Eave+5,390,Depth,10,Plaster);
    Box(245,Depth/2,Eave+5,546,Depth,10,Plaster);
    Box(-78,95,Eave+5,100,190,10,Plaster);
    Box(-78,601,Eave+5,100,262,10,Plaster);
    // Attic flight: directly above the main flight, rising toward the back.
    for (int I=0; I<14; ++I)
    {
        const double Top = Floor2 + (I+1)*18.2;
        Box(-78,100+26*I+13,Top-7,100,26,14,Walnut); // Thin treads keep head room for the flight below.
        Detail(-78,100+26*I+1,Top-9.1,96,3,18.2,Walnut);  // Riser.
    }
    for (double X : {-HW+10,HW-10}) Box(X,366,Eave+75,20,300,130,Plaster);
    // Knee walls, with a gap where the stairs arrive, and a partition into rooms.
    // Stringers under each side of the flight, and a low rail along the open edge.
    for (double X : {-125.,-31.})
        Slope(FVector(X,282,(Floor2+Eave+10)/2-14),FVector(0,364,255),FVector(0,-255,364),444,34,5,Walnut);
    Wall(true,216,-HW,HW,Eave+10,Eave+135,{FHole{-78,100,0,135}},0);
    Wall(true,516,-HW,HW,Eave+10,Eave+135,{},0);
    Wall(false,-190,216,516,Eave+10,Eave+135,{FHole{366,90,0,130}},0);
    Wall(false,190,216,516,Eave+10,Eave+135,{FHole{366,90,0,130}},0);
    Detail(-354,366,Eave+10.5,328,300,1,Carpet);
    Detail(354,366,Eave+10.5,328,300,1,Carpet);
    // Partitions: a central hall with rooms to either side on both floors.
    for (int Floor : {0,1})
    {
        const double Z0 = Floor ? Floor2 : 0, Z1 = Floor ? Eave : Floor2;
        TArray<FHole> West, East;
        if (Floor)
        {
            West = {FHole{95,110,0,215},FHole{675,110,0,215}};
            East = {FHole{200,110,0,215},FHole{560,110,0,215}};
        }
        else
        {
            West = {FHole{200,110,0,215},FHole{560,110,0,215}};
            East = {FHole{200,110,0,215},FHole{560,110,0,215}};
        }
        Wall(false,-130,20,Depth,Z0,Z1,West,0);
        Wall(false,130,20,Depth,Z0,Z1,East,0);
        if (Floor)
        {
            Wall(true,366,-HW,-130,Z0,Z1,{},0);
            Wall(true,366,130,HW,Z0,Z1,{},0);
        }
        else
        {
            // Kitchen opens to the living room; the bath is closed off.
            Wall(true,366,-HW,-130,Z0,Z1,{FHole{-324,200,0,215}},0);
            Wall(true,366,130,HW,Z0,Z1,{},0);
        }
    }

    // Roofs. Both ridges run along X. The main block gets gable ends on the sides.
    {
        const double Half = Depth/2, Run = Half+30, Rate = Rise/Half;
        const double Slant = FMath::Sqrt(Run*Run+FMath::Square(Rate*Run));
        const double Mid = (Eave-30*Rate+Eave+Rise)/2+8;
        for (int Side : {-1,1})
            Slope(FVector(0,Side<0 ? (Half-30)/2 : (Half+Depth+30)/2,Mid),
                  FVector(0,Run,-Side*Rate*Run),FVector(1,0,0),Slant,2*HW+60,14,Roof);
        Detail(0,Half,Eave+Rise+10,2*HW+70,24,10,Trim);
        // Plaster ceiling under the roof so the attic does not show bare shingles.
        for (int Side : {-1,1})
            Slope(FVector(0,Side<0 ? (Half-30)/2 : (Half+Depth+30)/2,Mid-12),
                  FVector(0,Run,-Side*Rate*Run),FVector(1,0,0),Slant,2*HW,4,Plaster);
        for (double X : {-HW-3,HW+3})
            for (double V=0; V<Rise; V+=12)
                Detail(X,Half,Eave+V+6,8,2*Half*(1-V/Rise),12,Siding);
        const double WHalf = (Depth-WingFront)/2, WMid = (Depth+WingFront)/2;
        const double WRun = WHalf+25, WRate = WingRise/WHalf;
        const double WSlant = FMath::Sqrt(WRun*WRun+FMath::Square(WRate*WRun));
        const double WLift = (WingEave-25*WRate+WingEave+WingRise)/2+6;
        const double WCenter = (Wing0+Wing1+30)/2-15;
        for (int Side : {-1,1})
            Slope(FVector(WCenter,Side<0 ? (WingFront-25+WMid)/2 : (WMid+Depth+25)/2,WLift),
                  FVector(0,WRun,-Side*WRate*WRun),FVector(1,0,0),WSlant,Wing1-Wing0+50,12,Roof);
        for (int Side : {-1,1})
            Slope(FVector(WCenter,Side<0 ? (WingFront-25+WMid)/2 : (WMid+Depth+25)/2,WLift-14),
                  FVector(0,WRun,-Side*WRate*WRun),FVector(1,0,0),WSlant,Wing1-Wing0+30,4,Plaster);
        for (double V=0; V<WingRise; V+=12)
            Detail(Wing1-11,WMid,WingEave+V+6,4,2*WHalf*(1-V/WingRise),12,Plaster);
        Detail(WCenter,WMid,WingEave+WingRise+8,Wing1-Wing0+60,22,10,Trim);
        // Siding-clad chimney on the wing and a window in each main gable end.
        Detail(690,Depth-45,340,70,90,680,Siding);
        Detail(690,Depth-45,690,82,102,10,Slate);
        for (int Sign : {-1,1})
        {
            const double X = Sign*(HW+9);
            Detail(X,366,Eave+105,3,64,104,Slate);
            for (int Edge : {-36,36}) Detail(X,366+Edge,Eave+105,5,8,116,Trim);
            for (int V : {49,161}) Detail(X,366,Eave+V-4,5,80,8,Trim);
        }
        for (double V=0; V<WingRise; V+=12)
            Detail(Wing1+3,WMid,WingEave+V+6,8,2*WHalf*(1-V/WingRise),12,Siding);
    }

    // Rear deck, 12 x 12 ft, with stairs down to the yard on its west end.
    Box(-183,Depth+190,-8,366,380,16,Oak);
    for (int I=0;I<8;++I) Box(-380-28*I,Depth+190,-17*(I+1)-30,28,100,60,Oak);
    for (double Y : {Depth+10,Depth+380})
        for (double X : {-366.,-183.,0.}) Box(X,Y,52,8,8,104,Trim);
    Box(-183,Depth+380,95,372,6,8,Trim);
    Box(0,Depth+280,95,6,200,8,Trim);

    // Living room, kitchen and bedrooms. A rug and simple furniture only.
    auto Table = [&](int X,int Y,int Z,int Width,int Dep,int Height)
    {
        Box(X,Y,Z+Height-4,Width,Dep,8,Walnut);
        for (int I : {-1,1}) for (int J : {-1,1})
            Box(X+I*(Width/2-8),Y+J*(Dep/2-8),Z+Height/2,7,7,Height,Walnut);
    };
    // Living room (front left): sofa, armchair, coffee table, rug.
    Detail(-330,200,1,330,280,2,Rust);
    Detail(-330,200,2,310,260,1,Linen);
    Box(-465,200,25,80,200,50,Taupe);
    Box(-495,200,60,20,200,40,Taupe);
    Box(-300,60,25,85,85,50,Taupe);
    Table(-360,200,0,60,110,42);
    Box(-480,70,45,24,24,90,Rust);
    // Kitchen (back left): counters under the window, island, table by the deck door.
    for (int I=0; I<4; ++I) Box(-490+I*66,700,44,65,61,88,Honey);
    Box(-362,704,91,270,66,6,Counter);
    Box(-445,695,45,70,62,90,Slate);
    Box(-200,705,95,70,65,190,Linen);
    Box(-420,540,44,60,160,88,Honey);
    Box(-420,540,91,70,170,6,Counter);
    Table(-280,500,0,110,90,76);
    for (int Side : {-1,1}) Box(-280+Side*80,500,26,46,46,45,Pine);
    // Dining room (front right) with a sideboard, opening to the family room.
    Table(330,200,0,200,100,76);
    for (double X : {260.,330.,400.}) for (int Side : {-1,1}) Box(X,200+Side*80,26,46,46,45,Pine);
    Box(500,70,45,40,130,90,Walnut);
    // Bath and laundry (back right).
    Box(410,700,45,100,60,90,Honey);
    Box(300,700,20,40,60,40,Linen);
    Box(190,700,45,65,65,90,Linen);
    // Vaulted family room in the wing.
    Detail(760,260,1,280,230,2,Rust);
    Box(760,140,25,220,90,50,Taupe);
    Box(760,105,60,220,20,40,Taupe);
    Table(760,260,0,110,70,42);
    for (int Side : {-1,1}) Box(760+Side*150,260,25,60,60,50,Taupe);
    // Bedrooms upstairs: each has a bed, headboard and bookcase.
    for (const FVector2D& Room : {FVector2D(-330,200),FVector2D(-330,560),FVector2D(330,200),FVector2D(330,560)})
    {
        const double Side = Room.X<0 ? -1 : 1;
        Box(Room.X+Side*60,Room.Y,Floor2+25,190,150,50,Linen);
        Detail(Room.X+Side*60,Room.Y,Floor2+52,170,130,6,Rust);
        Box(Room.X+Side*160,Room.Y,Floor2+45,12,160,90,Walnut);
        Box(Side*495,Room.Y+120,Floor2+90,24,60,180,Walnut);
    }

    // Lighting. The wall switch controls every light together.
    for (int Floor : {0,1})
    {
        const double Z0 = Floor ? Floor2 : 0;
        const double Spots[][2] = {{0,150},{0,520},{-330,200},{-330,560},{330,200},{330,560},{760,420}};
        for (const auto& Spot : Spots)
        {
            if (Floor && Spot[0]>600) continue;
            Detail(Spot[0],Spot[1],Z0+(Floor ? 226 : 281),42,42,8,Trim);
            auto* Light = NewObject<UPointLightComponent>(this);
            Light->SetupAttachment(RootComponent);
            Light->SetRelativeLocation(FVector(Spot[0],Spot[1],Z0+(Floor ? 200 : 255)));
            Light->SetLightColor(FLinearColor(1,.81f,.60f));
            Light->SetIntensity(1500);
            Light->SetAttenuationRadius(560);
            Light->RegisterComponent();
            Lights.Add(Light);
        }
    }
    // Attic lights.
    for (double X : {-350.,350.})
    {
        auto* Light = NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(RootComponent);
        Light->SetRelativeLocation(FVector(X,366,Eave+125));
        Light->SetLightColor(FLinearColor(1,.81f,.60f));
        Light->SetIntensity(1200);
        Light->SetAttenuationRadius(480);
        Light->RegisterComponent();
        Lights.Add(Light);
    }
    // Roofs must carry weight. Everything else batched stays decoration.
    if (auto* Shingles = Groups.FindRef(Roof)) Shingles->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    for (const auto& Pair : Groups) Pair.Value->RegisterComponent();
}
