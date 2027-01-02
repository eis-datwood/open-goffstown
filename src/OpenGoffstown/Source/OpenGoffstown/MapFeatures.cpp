#include "MapFeatures.h"
#include "GoffHUD.h"
#include "TownPosts.h"
#include "LandscapeProxy.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "Misc/PackageName.h"
#include "Landscaping.h"
#include "GoffSettings.h"
#include "ColonialHouse.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

namespace
{
    UStaticMesh* BasicCube()
    {
        static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Cube.Cube"));
        return Shape.Object;
    }
}

AMailbox::AMailbox()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
    bReplicates = true;
    bAlwaysRelevant = true;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    UStaticMesh* Cube = BasicCube();
    // Local +X faces the road. Dimensions in cm.
    auto Part = [&](const TCHAR* Name,FVector Place,FVector Size,const TCHAR* Hex)
    {
        auto* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        C->SetupAttachment(RootComponent);
        C->SetStaticMesh(Cube);
        C->SetRelativeLocation(Place);
        C->SetRelativeScale3D(Size/100);
        auto* M = UMaterialInstanceDynamic::Create(Paint.Object,this);
        M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
        C->SetMaterial(0,M);
        C->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    };
    Part(TEXT("Post"),FVector(0,0,55),FVector(10,10,110),TEXT("644333"));
    Part(TEXT("Arm"),FVector(0,0,108),FVector(40,8,8),TEXT("644333"));
    Part(TEXT("Box"),FVector(0,0,125),FVector(48,19,24),TEXT("23333B"));
    Part(TEXT("Flag"),FVector(-12,12,132),FVector(4,3,20),TEXT("B65534"));
    for (int Side : {-1,1})
    {
        auto* Face = CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("Number%d"),Side<0 ? 0 : 1));
        Face->SetupAttachment(RootComponent);
        Face->SetRelativeLocation(FVector(0,Side*10.2,125));
        Face->SetRelativeRotation(FRotator(0,Side<0 ? -90 : 90,0));
        Face->SetHorizontalAlignment(EHTA_Center);
        Face->SetVerticalAlignment(EVRTA_TextCenter);
        Face->SetWorldSize(14);
        Face->SetTextRenderColor(FColor::White);
        Faces.Add(Face);
    }
}

void AMailbox::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AMailbox,Number);
}

void AMailbox::SetNumber(const FString& Value)
{
    Number = Value;
    ApplyNumber();
}

void AMailbox::ApplyNumber()
{
    for (auto& Face : Faces)
    {
        Face->SetWorldSize(Number.Len()>3 ? 11.f : 14.f);
        Face->SetText(FText::FromString(Number));
    }
}

void GoffSmashEffect(UWorld* World,const FBox& Box,UMaterialInterface* Paint,const FVector& Point,const FVector& Direction,float Power); // Exploration.cpp

void AMailbox::Smash(const FVector& Direction, float Power)
{
    if (bSmashed) return;
    bSmashed = true;
    MulticastSmash(Direction.GetSafeNormal(),Power);
    SetLifeSpan(2.f); // Long enough for the multicast to reach every client.
}

void AMailbox::MulticastSmash_Implementation(FVector_NetQuantizeNormal Direction, float Power)
{
    bSmashed = true;
    TArray<UStaticMeshComponent*> Parts;
    GetComponents<UStaticMeshComponent>(Parts);
    for (auto* Part : Parts)
        GoffSmashEffect(GetWorld(),Part->Bounds.GetBox(),Part->GetMaterial(0),Part->Bounds.Origin,Direction,Power);
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
}

namespace
{
    // Three height bands, six color/phase combos along the wall: 18 layers.
    constexpr int32 Bands = 3, Combos = 6;
}

AMapBoundary::AMapBoundary()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Origin"));
    bReplicates = true;
    bAlwaysRelevant = true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sheet(TEXT("/Engine/BasicShapes/Plane.Plane"));
    for (int32 I=0;I<Bands*Combos;++I)
    {
        auto* Layer = CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Aurora%d"),I));
        Layer->SetupAttachment(RootComponent);
        Layer->SetStaticMesh(Sheet.Object);
        Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Layer->SetCastShadow(false);
        Layer->SetCullDistances(0,18000);
        Curtains.Add(Layer);
    }
    Unlocked = {FIntPoint(0,0)};
}

void AMapBoundary::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AMapBoundary,Unlocked);
}

void AMapBoundary::BeginPlay()
{
    Super::BeginPlay();
    if (GetWorld()->GetMapName().EndsWith(TEXT("AleneTown")))
    {
        TArray<FString> Cells;
        FFileHelper::LoadFileToStringArray(Cells,*(FPaths::ProjectContentDir()/TEXT("OpenGoffstown/LocalGIS/Atlas/tiles.csv")));
        for (const FString& Row : Cells)
        {
            FString X,Y;
            if (!Row.Split(TEXT(","),&X,&Y)) continue;
            const FIntPoint Cell(FCString::Atoi(*X),FCString::Atoi(*Y));
            if (Cell==FIntPoint::ZeroValue || Streams.Contains(Cell)) continue;
            const FString Path = FString::Printf(TEXT("/Game/OpenGoffstown/LocalGIS/Tile_%d_%d"),Cell.X,Cell.Y);
            if (!FPackageName::DoesPackageExist(Path)) continue;
            auto* Level = NewObject<ULevelStreamingDynamic>(GetWorld());
            Level->SetWorldAssetByPackageName(FName(*Path));
            Level->LevelTransform = FTransform(FVector(Cell.X*TileSize,Cell.Y*TileSize,0));
            Level->SetShouldBeLoaded(false);
            Level->SetShouldBeVisible(false);
            GetWorld()->AddStreamingLevel(Level);
            Streams.Add(Cell,Level);
        }
    }
    // A translucent unlit material whose Color (alpha included) we animate each frame.
    // The aurora material animates itself. Build it once with: -run=AuroraMaterial
    if (auto* Aurora = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenGoffstown/Environment/M_Aurora.M_Aurora")))
    {
        UE_LOG(LogTemp,Display,TEXT("Map boundary: aurora material loaded"));
        for (auto& Layer : Curtains) Layer->SetMaterial(0,Aurora);
        Rebuild();
        return;
    }
    UMaterialInterface* Sheet = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
    for (int32 I=0;I<Curtains.Num();++I)
    {
        auto* Material = UMaterialInstanceDynamic::Create(Sheet,this);
        Curtains[I]->SetMaterial(0,Material);
        Shimmer.Add(Material);
    }
    Rebuild();
}

// The server keeps collision around every player. Clients only need their local views.
// Leave the wall up on each machine until that neighbor has actually become visible.
bool AMapBoundary::TravelReady(FVector At) const
{
    const FIntPoint Cell(FMath::FloorToInt(At.X/TileSize+.5),FMath::FloorToInt(At.Y/TileSize+.5));
    if (Cell!=FIntPoint::ZeroValue && !VisibleTiles.Contains(Cell)) return false;
    // The entrance and some frontages straddle tile seams.
    for (const auto& Pair : Streams)
        if (FMath::Abs(At.X-Pair.Key.X*TileSize)<TileSize/2+500 &&
            FMath::Abs(At.Y-Pair.Key.Y*TileSize)<TileSize/2+500 &&
            !VisibleTiles.Contains(Pair.Key)) return false;
    return true;
}

void AMapBoundary::UpdateStreaming()
{
    TArray<FVector> Sources;
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (const auto* PC=It->Get())
        {
            if (const APawn* Pawn=PC->GetPawn()) Sources.Add(Pawn->GetActorLocation());
            if (const auto* Goff=Cast<AGoffController>(PC); Goff && Goff->TravelSource.IsSet())
                Sources.Add(Goff->TravelSource.GetValue());
        }
    bool Changed=false;
    for (auto& Pair : Streams)
    {
        auto* Level=Pair.Value.Get();
        if (!Level) continue;
        const FVector Center=Level->LevelTransform.GetLocation();
        const double Range=TileSize/2 + (Level->ShouldBeLoaded() ? 60000 : 40000);
        const bool Near=Sources.ContainsByPredicate([&](const FVector& P)
        {
            return FMath::Abs(P.X-Center.X)<Range && FMath::Abs(P.Y-Center.Y)<Range;
        });
        Level->SetShouldBeLoaded(Near);
        Level->SetShouldBeVisible(Near);
        const bool Open=Near && Level->IsLevelVisible();
        if (Open==VisibleTiles.Contains(Pair.Key)) continue;
        if (Open) { VisibleTiles.Add(Pair.Key); GoffSettings::ApplyDrawDistance(Level->GetLoadedLevel()); }
        else VisibleTiles.Remove(Pair.Key);
        for (TActorIterator<AForest> Forest(GetWorld()); Forest; ++Forest)
            Forest->StreamTrees(Pair.Key,Open);
        AColonialHouse::SpawnTile(GetWorld(),Pair.Key,Open);   // after the woodland, which skips a tile that already has stands
        for (TActorIterator<APowerLines> Power(GetWorld()); Power; ++Power)
            Power->StreamPower(Pair.Key,Open);
        if (Pair.Key==FIntPoint(0,1))
            for (TActorIterator<ATransmissionLine> Towers(GetWorld()); Towers; ++Towers)
                Towers->BuildTowers(Open);
        Changed=true;
    }
    if (Changed) Rebuild();
    if (HasAuthority()) UpdateMailboxes(Sources);
}

// Only the server creates mailboxes. Keep a smashed post absent even after
// everyone leaves its neighborhood and the streamed landscape unloads.
void AMapBoundary::UpdateMailboxes(const TArray<FVector>& Sources)
{
    for (int32 I=0; I<UE_ARRAY_COUNT(TownPosts); ++I)
    {
        if (BrokenMail.Contains(I)) continue;
        const auto& Post=TownPosts[I];
        const FVector Position(Post.X,Post.Y,Post.Z);
        const FIntPoint Tile(FMath::FloorToInt(Post.X/TileSize+.5),FMath::FloorToInt(Post.Y/TileSize+.5));
        AMailbox* Existing=NearbyMail.FindRef(I).Get();
        if (Existing && Existing->IsSmashed())
        {
            BrokenMail.Add(I);
            NearbyMail.Remove(I);
            continue;
        }
        const double Range=Existing ? 26000. : 21000.;
        const bool Near=(Tile==FIntPoint::ZeroValue || VisibleTiles.Contains(Tile)) &&
            Sources.ContainsByPredicate([&](const FVector& P)
            {
                return FVector::DistSquared2D(P,Position)<Range*Range;
            });
        if (Existing && !Near)
        {
            Existing->Destroy();
            NearbyMail.Remove(I);
        }
        else if (!Existing && Near)
        {
            if (auto* Box=GetWorld()->SpawnActor<AMailbox>(Position,FRotator(0,Post.Yaw,0)))
            {
                Box->bAlwaysRelevant=false;
                Box->SetNetCullDistanceSquared(26000.f*26000.f);
                Box->SetNumber(Post.Number);
                NearbyMail.Add(I,Box);
            }
        }
    }
}

void AMapBoundary::Tick(float Delta)
{
#if !UE_BUILD_SHIPPING
    // Fixed-view regression captures for periodic foliage deformation.
    static const bool CaptureWoods=FParse::Param(FCommandLine::Get(),TEXT("WoodlandCheck"));
    if (CaptureWoods && GetWorld()->GetGameViewport())
    {
        static int32 Sample=0;
        if (Sample<8 && GetWorld()->GetTimeSeconds()>=10.f+Sample*.73f)
        {
            const TCHAR* Mode=FParse::Param(FCommandLine::Get(),TEXT("CheckBeechWind")) ? TEXT("Wind") : TEXT("Still");
            const FString File=FPaths::ScreenShotDir()/FString::Printf(TEXT("Woods%s%d.png"),Mode,Sample++);
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(File),false,false);
        }
    }
#endif
#if WITH_EDITOR
    // Diagnostic (-CheckGoTo=45_Main_St): send the local player there eight seconds in.
    {
        static bool bSent=false;
        FString Where;
        if (!bSent && GetWorld()->GetTimeSeconds()>8 && FParse::Value(FCommandLine::Get(),TEXT("CheckGoTo="),Where))
            if (auto* PC=Cast<AGoffController>(GetWorld()->GetFirstPlayerController()))
            {
                bSent=true;
                PC->TestGoTo(Where.Replace(TEXT("_"),TEXT(" ")));
            }
    }
    // Diagnostic (-CheckHostCost): average frame time and connected players, logged every 5 s.
    if (HasAuthority() && FParse::Param(FCommandLine::Get(),TEXT("CheckHostCost")))
    {
        static double Sum=0; static int32 Frames=0; static double Next=0;
        Sum+=Delta; ++Frames;
        if (GetWorld()->GetTimeSeconds()>=Next)
        {
            Next=GetWorld()->GetTimeSeconds()+5;
            UE_LOG(LogTemp,Display,TEXT("HostCost avg %.2f ms (%.0f fps) players %d actors %d"),Sum/FMath::Max(Frames,1)*1000,Frames/FMath::Max(Sum,.001),GetWorld()->GetNumPlayerControllers(),GetWorld()->GetActorCount());
            Sum=0; Frames=0;
        }
    }
#endif
    if (!Streams.IsEmpty() && GetWorld()->GetTimeSeconds()>=NextStreamCheck)
    {
        NextStreamCheck=GetWorld()->GetTimeSeconds()+.2;
        UpdateStreaming();
    }
    Super::Tick(Delta);
    if (GetNetMode() == NM_DedicatedServer || Shimmer.IsEmpty()) return;
    // Northern lights: slow green and violet curtains that brighten and fade as a
    // wave rolls along the wall.
    const double T = GetWorld()->GetTimeSeconds();
    const FLinearColor Hues[Combos] = {{.1f,1.f,.35f},{.1f,1.f,.5f},{.05f,.9f,.8f},{.15f,1.f,.4f},{.6f,.25f,1.f},{.1f,.8f,.9f}};
    const float Strength[Bands] = {.35f,.9f,.45f};
    for (int32 Band=0;Band<Bands;++Band)
        for (int32 Combo=0;Combo<Combos;++Combo)
        {
            const double Wave = .5 + .5*FMath::Sin(T*.8 + Combo*1.05 + Band*.6);
            const double Flicker = .85 + .15*FMath::Sin(T*3.1 + Combo*2.3);
            FLinearColor Color = Hues[Combo]*1.6f;
            Color.A = Strength[Band]*(.12 + .5*Wave)*Flicker;
            Shimmer[Band*Combos + Combo]->SetVectorParameterValue(TEXT("Color"),Color);
        }
}

void AMapBoundary::Unlock(FIntPoint Tile)
{
    if (!HasAuthority() || Unlocked.Contains(Tile)) return;
    Unlocked.Add(Tile);
    Rebuild();
    ForceNetUpdate();
}

void AMapBoundary::Rebuild()
{
    for (auto& Layer : Curtains) Layer->ClearInstances();
    for (auto& Wall : Walls) Wall->DestroyComponent();
    Walls.Reset();
    // The wall is thick and tall so a fast car
    // cannot step through it in a single physics frame.
    constexpr double Inset = 100, Floor = -2000, Top = 12000, Thick = 400, Strip = 400;
    const double BandHeight = (Top-Floor)/Bands;
    TArray<FIntPoint> Active=Unlocked;
    for (FIntPoint Cell : VisibleTiles) Active.AddUnique(Cell);
    for (const FIntPoint& Tile : Active)
    {
        const FVector2D Center(Tile.X*TileSize,Tile.Y*TileSize);
        const double Half = TileSize/2-Inset;
        for (const FIntPoint Out : {FIntPoint(1,0),FIntPoint(-1,0),FIntPoint(0,1),FIntPoint(0,-1)})
        {
            if (Active.Contains(Tile+Out)) continue;
            const bool Vertical = Out.X!=0;   // wall runs along Y when it faces east or west
            const FVector Run = Vertical ? FVector(0,1,0) : FVector(1,0,0);
            // Inner face stays at Half; the wall extends outward from there.
            const FVector Mid(Center.X+Out.X*(Half+Thick),Center.Y+Out.Y*(Half+Thick),(Top+Floor)/2);
            auto* Wall = NewObject<UBoxComponent>(this);
            Wall->SetupAttachment(RootComponent);
            Wall->SetBoxExtent(Vertical ? FVector(Thick,TileSize/2+Thick,(Top-Floor)/2) : FVector(TileSize/2+Thick,Thick,(Top-Floor)/2));
            Wall->SetWorldLocation(Mid);
            Wall->SetCollisionProfileName(TEXT("BlockAllDynamic"));
            Wall->RegisterComponent();
            Walls.Add(Wall);
            // A two-sided additive shader on a box shades both faces. Use one vertical sheet.
            const FRotator Facing(0,Vertical ? 90 : 0,(Vertical ? Out.X : -Out.Y)*90);
            const FVector Wide(Strip/100,BandHeight/100,1);
            int32 Index = 0;
            for (double T=-TileSize/2+Strip/2; T<TileSize/2; T+=Strip, ++Index)
                for (int32 Band=0;Band<Bands;++Band)
                {
                    const FVector Where = FVector(Center.X+Out.X*Half,Center.Y+Out.Y*Half,Floor + BandHeight*(Band+.5)) + Run*T;
                    Curtains[Band*Combos + Index%Combos]->AddInstance(FTransform(Facing,Where,Wide),true);
                }
        }
    }
}

AForest::AForest()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    bReplicates = true;
    bAlwaysRelevant = true;
}

void AForest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AForest,bTreeCollision);
}

void AForest::SetTreeCollision(bool Enabled)
{
    if (!HasAuthority()) return;
    bTreeCollision = Enabled;
    ApplyTreeCollision();
    ForceNetUpdate();
}

void AForest::ApplyTreeCollision()
{
    SetActorEnableCollision(bTreeCollision);
    for (TActorIterator<ATreeSpot> Tree(GetWorld()); Tree; ++Tree)
        Tree->SetActorEnableCollision(bTreeCollision);
}

void AForest::RefreshDrawDistance()
{
    for (auto& Stand : Stands)
    {
        const int32 Limit = Stand->ComponentHasTag(TEXT("Brush")) ? 12000 :
            Stand->ComponentHasTag(TEXT("Sapling")) ? 20000 : MAX_int32;
        Stand->SetCullDistances(0,FMath::Min(Limit,GoffSettings::TreeDistance()));
    }
}

void AForest::StreamTrees(FIntPoint Cell, bool Visible)
{
    if (!Visible)
    {
        for (auto It=TileStands.CreateKeyIterator(Cell); It; ++It)
        {
            if (auto* Stand=It.Value().Get())
            {
                Stands.RemoveSingleSwap(Stand);
                Stand->DestroyComponent();
            }
        }
        TileStands.Remove(Cell);
        return;
    }
    if (Stands.Num()<3 || TileStands.Contains(Cell)) return;
    const FString Path=FPaths::ProjectContentDir()/TEXT("OpenGoffstown/LocalGIS/Trees")/
        FString::Printf(TEXT("Tile_%d_%d.bin"),Cell.X,Cell.Y);
    TArray<uint8> Data;
    struct FPlacement { float X,Y,Z,Height,Yaw,Species; };
    static_assert(sizeof(FPlacement)==24);
    if (!FFileHelper::LoadFileToArray(Data,*Path) || Data.Num()%sizeof(FPlacement))
    {
        UE_LOG(LogTemp,Warning,TEXT("Missing or invalid tree placements %s"),*Path);
        return;
    }
    const FVector Offset(Cell.X*AMapBoundary::TileSize,Cell.Y*AMapBoundary::TileSize,0);
    TArray<FTransform> Groups[3];
    for (int32 I=0; I<Data.Num(); I+=sizeof(FPlacement))
    {
        FPlacement Tree;
        FMemory::Memcpy(&Tree,Data.GetData()+I,sizeof(Tree));
        const int32 Species=int32(Tree.Species);
        if (Species<0 || Species>2) return;
        const double Native=FMath::Max(1.,Stands[Species]->GetStaticMesh()->GetBounds().BoxExtent.Z*2);
        Groups[Species].Emplace(FRotator(0,Tree.Yaw,0),Offset+FVector(Tree.X,Tree.Y,Tree.Z),FVector(Tree.Height/Native));
    }
    for (int32 I=0; I<3; ++I)
    {
        if (Groups[I].IsEmpty()) continue;
        auto* Stand=NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
        Stand->SetupAttachment(RootComponent);
        Stand->SetStaticMesh(Stands[I]->GetStaticMesh());
        Stand->SetCollisionProfileName(TEXT("BlockAll"));
        Stand->SetCullDistances(0,GoffSettings::TreeDistance());
        Stand->AddInstances(Groups[I],false,false,false);
        Stand->RegisterComponent();
        Stands.Add(Stand);
        TileStands.Add(Cell,Stand);
    }

    AddWoodland(Cell);
}

void AForest::AddWoodland(FIntPoint Cell)
{
    if (GetNetMode()==NM_DedicatedServer || FParse::Param(FCommandLine::Get(),TEXT("NoWoodland"))) return;
    const FVector Offset(Cell.X*AMapBoundary::TileSize,Cell.Y*AMapBoundary::TileSize,0);
    struct FPlacement { float X,Y,Z,Height,Yaw,Species; };
    TArray<uint8> Data;
    const FString Extra=FPaths::ProjectContentDir()/TEXT("OpenGoffstown/LocalGIS/Trees")/FString::Printf(TEXT("Woodland_%d_%d.bin"),Cell.X,Cell.Y);
    if (!FPaths::FileExists(Extra) || !FFileHelper::LoadFileToArray(Data,*Extra) || Data.Num()%sizeof(FPlacement)) return;
    const TCHAR* Meshes[] = {
        TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_01"),
        TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Sapling_01"),
        TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Sapling_02"),
        TEXT("/Game/GV_FreeShrubsPack/Meshes/Shrubs/Wind/Shrub_B/GV_Vol7_Shrub_B_full_type1")
    };
    TArray<FTransform> Plants[UE_ARRAY_COUNT(Meshes)];
    for (int32 I=0; I<Data.Num(); I+=sizeof(FPlacement))
    {
        FPlacement Tree;
        FMemory::Memcpy(&Tree,Data.GetData()+I,sizeof(Tree));
        if (!(Tree.Species>=0 && Tree.Species<UE_ARRAY_COUNT(Meshes))) return;
        Plants[int32(Tree.Species)].Emplace(FRotator(0,Tree.Yaw,0),Offset+FVector(Tree.X,Tree.Y,Tree.Z),FVector(Tree.Height));
    }
    for (int32 I=0; I<int32(UE_ARRAY_COUNT(Meshes)); ++I)
    {
        if (Plants[I].IsEmpty()) continue;
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,Meshes[I]);
        if (!Mesh) continue;
        const double Native=FMath::Max(1.,Mesh->GetBounds().BoxExtent.Z*2);
        for (auto& Plant : Plants[I]) Plant.SetScale3D(Plant.GetScale3D()/Native);
        auto* Stand=NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
        Stand->SetupAttachment(RootComponent);
        Stand->SetStaticMesh(Mesh);
        Stand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Stand->SetCanEverAffectNavigation(false);
        Stand->SetCastShadow(I==0);
        // Beech SimpleWind can stretch an entire instanced tree around the shared pivot.
        // Keep shrubs animated and leave LOD selection and instance scale alone.
        if (I<3)
        {
#if !UE_BUILD_SHIPPING
            if (!FParse::Param(FCommandLine::Get(),TEXT("CheckBeechWind")))
#endif
            {
                Stand->SetEvaluateWorldPositionOffset(false);
                Stand->SetEvaluateWorldPositionOffsetInRayTracing(false);
            }
        }
        if (I>0) Stand->ComponentTags.Add(I==3 ? TEXT("Brush") : TEXT("Sapling"));
        Stand->AddInstances(Plants[I],false,false,false);
        Stand->RegisterComponent();
        Stands.Add(Stand);
        TileStands.Add(Cell,Stand);
        UE_LOG(LogTemp,Display,TEXT("Woodland %s: %d instances, %d LODs"),*Mesh->GetName(),Plants[I].Num(),Mesh->GetNumLODs());
    }
    RefreshDrawDistance();
}

void AForest::BeginPlay()
{
    Super::BeginPlay();
    // Pine, aspen as a birch stand-in, and oak. Skipped quietly if the pack is absent.
    const TCHAR* Paths[] = {
        TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Pine/SM_Pine_1.SM_Pine_1"),
        TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Aspen/SM_Columnar_Aspen_1.SM_Columnar_Aspen_1"),
        TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Cork_Oak/SM_Cork_Oak_1.SM_Cork_Oak_1")};
    const TCHAR* Names[] = {TEXT("Pine"),TEXT("Aspen"),TEXT("Oak")};
    UStaticMesh* Meshes[3];
    for (int32 I=0;I<3;++I)
    {
        Meshes[I] = LoadObject<UStaticMesh>(nullptr,Paths[I]);
        if (!Meshes[I]) { UE_LOG(LogTemp,Warning,TEXT("Tree pack missing, keeping the generated trees.")); return; }
        auto* Stand = NewObject<UInstancedStaticMeshComponent>(this,Names[I]);
        Stand->SetupAttachment(RootComponent);
        Stand->SetStaticMesh(Meshes[I]);
        Stand->SetCollisionProfileName(TEXT("BlockAll"));
        Stand->SetCullDistances(0,GoffSettings::TreeDistance());
        Stand->RegisterComponent();
        Stands.Add(Stand);
    }
    struct FTree { double X,Y; int32 Species; double Height,Yaw; };
    const FTree Trees[] = {
#include "Trees.inc"
    };
    for (const FTree& Tree : Trees)
    {
        if (GoffInPowerCorridor(Tree.X,Tree.Y)) continue;
        FHitResult Ground;
        const FVector Top(Tree.X,Tree.Y,12000);
        if (!GetWorld()->LineTraceSingleByChannel(Ground,Top,Top-FVector(0,0,20000),ECC_WorldStatic)) continue;
        // Size each mesh so the tree reaches the mapped height, whatever the pack's native scale.
        const double Native = FMath::Max(1.,Meshes[Tree.Species]->GetBounds().BoxExtent.Z*2);
        const double Scale = Tree.Height/Native;
        Stands[Tree.Species]->AddInstance(FTransform(FRotator(0,Tree.Yaw,0),Ground.ImpactPoint - FVector(0,0,15),FVector(Scale)));
    }
    if (GetWorld()->GetMapName().EndsWith(TEXT("AleneTown"))) AddWoodland(FIntPoint::ZeroValue);
    // The generated placeholder trees are now redundant. Their actors carry a tag
    // after the next map generation. Until then match editor labels in PIE.
    for (TActorIterator<AActor> It(GetWorld());It;++It)
    {
        bool bPlaceholder = It->ActorHasTag(TEXT("PlaceholderTrees"));
#if WITH_EDITOR
        const FString Label = It->GetActorLabel();
        bPlaceholder |= Label.StartsWith(TEXT("Town trees ")) || Label.StartsWith(TEXT("Woodland "));
#endif
        if (bPlaceholder) { It->SetActorHiddenInGame(true); It->SetActorEnableCollision(false); }
    }
}

void AForest::Plant(int32 Species,double X,double Y,double NearZ,double Height,double Yaw)
{
    if (!Stands.IsValidIndex(Species) || !Stands[Species]->GetStaticMesh()) return;
    // The lowest upward-facing surface within reach of NearZ: not a roof or another tree's crown.
    TArray<FHitResult> Hits;
    GetWorld()->LineTraceMultiByChannel(Hits,FVector(X,Y,NearZ+800),FVector(X,Y,NearZ-2500),ECC_WorldStatic);
    double Low = TNumericLimits<double>::Max();
    for (const FHitResult& H : Hits) if (H.ImpactNormal.Z > .6) Low = FMath::Min(Low,H.ImpactPoint.Z);
    if (Low == TNumericLimits<double>::Max()) return;
    const double Native = FMath::Max(1.,Stands[Species]->GetStaticMesh()->GetBounds().BoxExtent.Z*2);
    Stands[Species]->AddInstance(FTransform(FRotator(0,Yaw,0),FVector(X,Y,Low - 15),FVector(Height/Native)));
}

void AForest::PlantSite(FIntPoint Cell,int32 Species,double X,double Y,double Height,double Yaw)
{
    if (!Stands.IsValidIndex(Species) || !Stands[Species]->GetStaticMesh()) return;
    TArray<FHitResult> Hits;
    GetWorld()->LineTraceMultiByChannel(Hits,FVector(X,Y,60000),FVector(X,Y,-20000),ECC_WorldStatic);
    double Low = TNumericLimits<double>::Max();
    for (const FHitResult& H : Hits) if (H.ImpactNormal.Z > .6) Low = FMath::Min(Low,H.ImpactPoint.Z);
    if (Low == TNumericLimits<double>::Max()) return;
    UStaticMesh* Mesh = Stands[Species]->GetStaticMesh();
    const double Native = FMath::Max(1.,Mesh->GetBounds().BoxExtent.Z*2);
    auto* Stand = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
    Stand->SetupAttachment(RootComponent);
    Stand->SetStaticMesh(Mesh);
    Stand->SetCollisionProfileName(TEXT("BlockAll"));
    Stand->SetCullDistances(0,GoffSettings::TreeDistance());
    Stand->AddInstance(FTransform(FRotator(0,Yaw,0),FVector(X,Y,Low - 15),FVector(Height/Native)),true);
    Stand->RegisterComponent();
    Stands.Add(Stand);
    TileStands.Add(Cell,Stand);
}

// ---------------------------------------------------------------------------------------
APowerLines::APowerLines()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    bReplicates = true;
    bAlwaysRelevant = true;
}

void APowerLines::BeginPlay()
{
    Super::BeginPlay();
    StreamPower(FIntPoint::ZeroValue,true);
    for (TActorIterator<AMapBoundary> Map(GetWorld()); Map; ++Map)
        for (FIntPoint Cell : Map->LoadedCells()) StreamPower(Cell,true);
}

namespace TownPower
{
    FIntPoint CellAt(double X,double Y)
    {
        return FIntPoint(FMath::FloorToInt(X/AMapBoundary::TileSize+.5),FMath::FloorToInt(Y/AMapBoundary::TileSize+.5));
    }

    bool Terrain(UWorld* World,double X,double Y,FVector& Base)
    {
        TArray<FHitResult> Hits;
        World->LineTraceMultiByObjectType(Hits,FVector(X,Y,50000),FVector(X,Y,-50000),
            FCollisionObjectQueryParams(ECC_WorldStatic));
        for (const auto& Hit : Hits)
            if (Hit.GetActor() && Hit.GetActor()->IsA<ALandscapeProxy>())
            {
                Base=Hit.ImpactPoint;
                return true;
            }
        return false;
    }

    struct FPole
    {
        int32 Kind;
        double X,Y;
        FIntPoint Tile() const { return CellAt(X,Y); }
    };
    constexpr FPole Poles[] = {
#include "Poles.inc"
    };
    struct FWire { int32 A,B; };
    constexpr FWire Wires_[] = {
#include "PoleWires.inc"
    };
    struct FIndex
    {
        TMultiMap<FIntPoint,int32> ByCell;
        TArray<FVector2D> Along;
        TMultiMap<FIntPoint,int32> Spans;
        FIndex()
        {
            Along.Init(FVector2D::ZeroVector,UE_ARRAY_COUNT(Poles));
            for (int32 I=0; I<UE_ARRAY_COUNT(Poles); ++I) ByCell.Add(Poles[I].Tile(),I);
            for (int32 I=0; I<UE_ARRAY_COUNT(Wires_); ++I)
            {
                const auto& W=Wires_[I];
                const auto& A=Poles[W.A];
                const auto& B=Poles[W.B];
                Spans.Add(A.Tile(),I);
                if (A.Tile()!=B.Tile()) Spans.Add(B.Tile(),I);
                FVector2D Dir(B.X-A.X,B.Y-A.Y);
                Dir.Normalize();
                for (int32 End : {W.A,W.B})
                    Along[End]+=(Along[End]|Dir)<0 ? -Dir : Dir;
            }
        }
    };
}

void APowerLines::StreamPower(FIntPoint Cell,bool Open)
{
    using namespace TownPower;
    static const FIndex Index;
    if (!Open)
    {
        for (auto It=Supports.CreateKeyIterator(Cell); It; ++It)
            if (auto* Mesh=It.Value().Get()) Mesh->DestroyComponent();
        Supports.Remove(Cell);
        for (auto It=Index.ByCell.CreateConstKeyIterator(Cell); It; ++It) Tops.Remove(It.Value());
        for (auto It=Lines.CreateIterator(); It; ++It)
            if (It.Key().Key==Cell || It.Key().Value==Cell)
            {
                if (auto* Mesh=It.Value().Get()) Mesh->DestroyComponent();
                It.RemoveCurrent();
            }
        return;
    }
    if (Supports.Contains(Cell) || !Index.ByCell.Contains(Cell)) return;
    UInstancedStaticMeshComponent* Types[3];
    // Mesh and height in cm per kind: electric, utility, street light.
    const TCHAR* Paths[] = {
        TEXT("/Game/Utility/wood_pole_01.wood_pole_01"),
        TEXT("/Game/Utility/wood_pole_02.wood_pole_02"),
        TEXT("/Game/Utility/wood_pole_03.wood_pole_03")};
    const double Heights[] = {1150,1000,800};
    UStaticMesh* Meshes[3];
    for (int32 I=0;I<3;++I)
    {
        Meshes[I] = LoadObject<UStaticMesh>(nullptr,Paths[I]);
        if (!Meshes[I]) { UE_LOG(LogTemp,Warning,TEXT("Pole meshes missing, skipping power lines.")); return; }
        auto* Type = NewObject<UInstancedStaticMeshComponent>(this);
        Type->SetupAttachment(RootComponent);
        Type->SetStaticMesh(Meshes[I]);
        Type->SetCollisionProfileName(TEXT("BlockAll"));
        Type->RegisterComponent();
        Types[I]=Type;
        Supports.Add(Cell,Type);
    }

    const auto& Along=Index.Along;
    for (auto It=Index.ByCell.CreateConstKeyIterator(Cell); It; ++It)
    {
        const int32 I=It.Value();
        FVector Base;
        if (!Terrain(GetWorld(),Poles[I].X,Poles[I].Y,Base))
        {
            UE_LOG(LogTemp,Warning,TEXT("No terrain for power pole %d"),I);
            continue;
        }
        const int32 K = Poles[I].Kind;
        const FBoxSphereBounds B = Meshes[K]->GetBounds();
        const double Scale = Heights[K]/FMath::Max(1.,B.BoxExtent.Z*2);
        // The crossarm lies along the mesh's local Y, so the mesh X follows the line.
        double Yaw = Along[I].IsNearlyZero() ? 0. : FMath::RadiansToDegrees(FMath::Atan2(Along[I].Y,Along[I].X));
        if (K == 2) Yaw += 90;
        const FQuat Rot = FRotator(0,Yaw,0).Quaternion();
        const FVector Pivot = FVector(B.Origin.X,B.Origin.Y,B.Origin.Z-B.BoxExtent.Z)*Scale;
        Types[K]->AddInstance(FTransform(Rot,Base - Rot.RotateVector(Pivot),FVector(Scale)));
        Base.Z+=Heights[K]*.96;
        Tops.Add(I,Base);
    }
    if (GetNetMode()==NM_DedicatedServer) return;

    // A seam mesh exists only while both of its endpoints are loaded.
    using FPair=TPair<FIntPoint,FIntPoint>;
    TMap<FPair,TArray<int32>> Groups;
    for (auto It=Index.Spans.CreateConstKeyIterator(Cell); It; ++It)
    {
        const auto& W=Wires_[It.Value()];
        if (Tops.Contains(W.A) && Tops.Contains(W.B))
            Groups.FindOrAdd(FPair(Poles[W.A].Tile(),Poles[W.B].Tile())).Add(It.Value());
    }
    for (const auto& Group : Groups)
    {
        auto* Wires=NewObject<UProceduralMeshComponent>(this);
        Lines.Add(Group.Key,Wires);
        Wires->SetupAttachment(RootComponent);
        Wires->RegisterComponent();
        TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> UV;
        const double Radius = 1.6;
        for (int32 Id : Group.Value)
        {
            const auto& W=Wires_[Id];
            const FVector A=Tops.FindChecked(W.A), B=Tops.FindChecked(W.B);
            const FVector Run = (B-A).GetSafeNormal2D();
            const FVector Side(-Run.Y,Run.X,0);
            const double Span = FVector::Dist2D(A,B);
            const int32 Steps = FMath::Clamp(FMath::CeilToInt(Span/300.),4,24);
            for (double Offset : {-80.,0.,80.})
            {
                const double Drop = Offset == 0 ? 0. : -25.;
                int32 First = V.Num();
                for (int32 S=0;S<=Steps;++S)
                {
                    const double U = double(S)/Steps;
                    FVector P = FMath::Lerp(A,B,U) + Side*Offset + FVector(0,0,Drop);
                    P.Z -= Span*.018*4.*U*(1.-U);   // catenary, about 1.8% sag
                    for (int32 R=0;R<4;++R)
                    {
                        const double Angle = R*HALF_PI;
                        const FVector Out = Side*FMath::Cos(Angle) + FVector(0,0,FMath::Sin(Angle));
                        V.Add(P + Out*Radius); N.Add(Out); UV.Add(FVector2D(U,R*.25));
                    }
                }
                for (int32 S=0;S<Steps;++S)
                    for (int32 R=0;R<4;++R)
                    {
                        const int32 A0 = First+S*4+R, A1 = First+S*4+(R+1)%4, B0 = A0+4, B1 = A1+4;
                        T.Append({A0,B0,A1, A1,B0,B1});
                    }
            }
        }
        Wires->CreateMeshSection(0,V,T,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
        Wires->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Wires->bCastDynamicShadow = false;
        if (auto* Paint = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
        {
            auto* M = UMaterialInstanceDynamic::Create(Paint,this);
            M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.015f,.015f,.017f));
            Wires->SetMaterial(0,M);
        }
    }
}

// ---------------------------------------------------------------------------------------
namespace
{
    constexpr double CorridorHalfWidth = 7000;   // cm; the strip is about 140 m wide
    const FVector2D CorridorLine[] = {
#include "Corridor.inc"
    };
}

bool GoffInPowerCorridor(double X,double Y)
{
    const FVector2D P(X,Y);
    for (int32 I=0;I+1<UE_ARRAY_COUNT(CorridorLine);++I)
        if (FMath::PointDistToSegment(FVector(P,0),FVector(CorridorLine[I],0),FVector(CorridorLine[I+1],0)) < CorridorHalfWidth) return true;
    return false;
}

ATransmissionLine::ATransmissionLine()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    bReplicates = true;
    bAlwaysRelevant = true;
}

namespace
{
    struct FTubes
    {
        TArray<FVector> V,N; TArray<int32> T; TArray<FVector2D> UV;
        // Four-sided bar between two points.
        void Bar(const FVector& A,const FVector& B,double R)
        {
            const FVector Axis = (B-A).GetSafeNormal();
            if (Axis.IsNearlyZero()) return;
            const FVector Ref = FMath::Abs(Axis.Z) > .9 ? FVector::XAxisVector : FVector::ZAxisVector;
            const FVector U = (Axis^Ref).GetSafeNormal(), W = Axis^U;
            const int32 First = V.Num();
            for (int32 End=0;End<2;++End)
                for (int32 K=0;K<4;++K)
                {
                    const double Angle = K*HALF_PI + PI/4;
                    const FVector Out = U*FMath::Cos(Angle) + W*FMath::Sin(Angle);
                    V.Add((End ? B : A) + Out*R); N.Add(Out); UV.Add(FVector2D(End,K*.25));
                }
            for (int32 K=0;K<4;++K)
            {
                const int32 A0 = First+K, A1 = First+(K+1)%4, B0 = A0+4, B1 = A1+4;
                T.Append({A0,B0,A1, A1,B0,B1});
            }
        }
    };
}

void ATransmissionLine::BeginPlay()
{
    Super::BeginPlay();
    bool South=false;
    for (TActorIterator<AMapBoundary> Map(GetWorld()); Map; ++Map)
        South=Map->LoadedCells().Contains(FIntPoint(0,1));
    BuildTowers(South);
}

void ATransmissionLine::BuildTowers(bool South)
{
    if (Steel) Steel->DestroyComponent();
    // Towers every 330 m along the corridor centerline.
    TArray<FVector2D> Spots; TArray<double> Yaws;
    {
        const double Spacing = 33000;
        double Next = 3000, Before = 0;   // distance along the line to the next tower
        for (int32 I=0;I+1<UE_ARRAY_COUNT(CorridorLine);++I)
        {
            const FVector2D A = CorridorLine[I], B = CorridorLine[I+1];
            const double Len = FVector2D::Distance(A,B);
            const FVector2D Dir = (B-A)/Len;
            for (;Next < Before+Len;Next += Spacing)
            {
                Spots.Add(A+Dir*(Next-Before));
                Yaws.Add(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y,Dir.X)));
            }
            Before += Len;
        }
    }

    FTubes Frame, Cable;
    struct FTower { bool bOk; FVector Origin; FQuat Rot; };
    TArray<FTower> Towers;
    const double Height = 3000, BeamTop = 3000, BeamLow = 2300, Arm = 1400, ColumnY = 700;
    for (int32 I=0;I<Spots.Num();++I)
    {
        FVector Ground;
        FTower Tower{false,FVector::ZeroVector,FQuat::Identity};
        if ((South || Spots[I].Y<AMapBoundary::TileSize/2) &&
            TownPower::Terrain(GetWorld(),Spots[I].X,Spots[I].Y,Ground))
        {
            Tower = FTower{true,Ground - FVector(0,0,60),FRotator(0,Yaws[I],0).Quaternion()};
            // Line direction is local X; the crossarms run along local Y.
            const FVector O = Tower.Origin; const FQuat Q = Tower.Rot;
            auto W = [&](double X,double Y,double Z) { return O + Q.RotateVector(FVector(X,Y,Z)); };
            for (double Side : {-1.,1.})
            {
                const double Y0 = Side*ColumnY;
                auto Half = [&](double Z) { return 260. - 140.*Z/Height; };
                const int32 Panels = 6;
                for (int32 P=0;P<=Panels;++P)
                {
                    const double Z = Height*P/Panels, H = Half(Z);
                    const FVector C[4] = {W(-H,Y0-H,Z),W(H,Y0-H,Z),W(H,Y0+H,Z),W(-H,Y0+H,Z)};
                    for (int32 K=0;K<4;++K) Frame.Bar(C[K],C[(K+1)%4],7);
                    if (P == Panels) break;
                    const double Z2 = Height*(P+1)/Panels, H2 = Half(Z2);
                    const FVector D[4] = {W(-H2,Y0-H2,Z2),W(H2,Y0-H2,Z2),W(H2,Y0+H2,Z2),W(-H2,Y0+H2,Z2)};
                    for (int32 K=0;K<4;++K)
                    {
                        Frame.Bar(C[K],D[K],14);                                 // corner leg
                        Frame.Bar(C[K],D[(K+1)%4],6);                            // face brace
                        Frame.Bar(C[(K+1)%4],D[K],6);
                    }
                }
                Frame.Bar(W(0,Y0,Height),W(0,Y0,Height+420),9);                  // shield wire mast
            }
            for (double Z : {BeamTop,BeamLow})
            {
                // Box truss across both columns, reaching past them to carry the outer phases.
                const int32 Cells = 8;
                for (int32 K=0;K<Cells;++K)
                {
                    const double Ya = -Arm + 2*Arm*K/Cells, Yb = -Arm + 2*Arm*(K+1)/Cells;
                    for (double Sx : {-110.,110.})
                        for (double Sz : {-110.,110.})
                            Frame.Bar(W(Sx,Ya,Z+Sz),W(Sx,Yb,Z+Sz),8);
                    for (double Sx : {-110.,110.}) { Frame.Bar(W(Sx,Ya,Z-110),W(Sx,Yb,Z+110),5); }
                    Frame.Bar(W(-110,Ya,Z+110),W(110,Ya,Z+110),5);
                }
                for (double Y : {-1250.,0.,1250.}) Frame.Bar(W(0,Y,Z-110),W(0,Y,Z-420),13);   // insulator string
            }
        }
        Towers.Add(Tower);

        if (Tower.bOk)
        {
            for (double Side : {-1.,1.})
            {
                auto* Foot = NewObject<UBoxComponent>(this);
                Foot->SetupAttachment(RootComponent);
                Foot->SetBoxExtent(FVector(300,300,1600));
                Foot->SetWorldTransform(FTransform(Tower.Rot,Tower.Origin + Tower.Rot.RotateVector(FVector(0,Side*ColumnY,1600))));
                Foot->SetCollisionProfileName(TEXT("BlockAll"));
                Foot->RegisterComponent();
            }
        }
    }

    // Conductors: where each wire hangs from, in tower-local coordinates.
    struct FHang { double Y,Z,R; };
    TArray<FHang> Hangs;
    for (double Z : {BeamTop,BeamLow}) for (double Y : {-1250.,0.,1250.}) Hangs.Add({Y,Z-420,4.5});
    for (double Side : {-1.,1.}) Hangs.Add({Side*ColumnY,Height+420,3.});
    for (int32 I=0;I+1<Towers.Num();++I)
    {
        if (!Towers[I].bOk || !Towers[I+1].bOk) continue;
        for (const FHang& H : Hangs)
        {
            const FVector A = Towers[I].Origin + Towers[I].Rot.RotateVector(FVector(0,H.Y,H.Z));
            const FVector B = Towers[I+1].Origin + Towers[I+1].Rot.RotateVector(FVector(0,H.Y,H.Z));
            const double Span = FVector::Dist(A,B);
            const int32 Steps = 16;
            FVector Prev = A;
            for (int32 S=1;S<=Steps;++S)
            {
                const double U = double(S)/Steps;
                FVector P = FMath::Lerp(A,B,U);
                P.Z -= Span*.022*4.*U*(1.-U);
                Cable.Bar(Prev,P,H.R); Prev = P;
            }
        }
    }

    Steel = NewObject<UProceduralMeshComponent>(this);
    Steel->SetupAttachment(RootComponent);
    Steel->RegisterComponent();
    Steel->CreateMeshSection(0,Frame.V,Frame.T,Frame.N,Frame.UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
    Steel->CreateMeshSection(1,Cable.V,Cable.T,Cable.N,Cable.UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
    Steel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (auto* Paint = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
    {
        auto* Gray = UMaterialInstanceDynamic::Create(Paint,this);
        Gray->SetVectorParameterValue(TEXT("Color"),FLinearColor(.32f,.34f,.36f));
        Steel->SetMaterial(0,Gray);
        auto* Wire = UMaterialInstanceDynamic::Create(Paint,this);
        Wire->SetVectorParameterValue(TEXT("Color"),FLinearColor(.05f,.05f,.055f));
        Steel->SetMaterial(1,Wire);
    }
}

#if WITH_EDITOR
static FAutoConsoleCommandWithWorld PowerCheck(TEXT("GoffTestPower"),
    TEXT("Verify streamed poles and wire groups in a standalone game."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone) return;
    for (TActorIterator<AMapBoundary> It(World); It; ++It) It->CheckPower();
}));

void AMapBoundary::CheckPower()
{
    using namespace TownPower;
    TActorIterator<APowerLines> Power(GetWorld());
    auto* PC=GetWorld()->GetFirstPlayerController();
    APawn* Pawn=PC ? PC->GetPawn() : nullptr;
    if (!Power || !Pawn) return;
    const FVector Start=Pawn->GetActorLocation();
    int32 Failures=0;
    TSet<int32> Seen,Linked;
    TArray<FIntPoint> Cells;
    Streams.GetKeys(Cells);
    Cells.Add(FIntPoint::ZeroValue);
    // Visit cell centers and seam midpoints, then unload back to the pilot.
    TArray<FVector> Stops;
    for (auto Cell : Cells) Stops.Emplace(Cell.X*TileSize,Cell.Y*TileSize,15000);
    for (const auto& W : Wires_)
        if (Poles[W.A].Tile()!=Poles[W.B].Tile())
            Stops.AddUnique(FVector((Poles[W.A].X+Poles[W.B].X)/2,(Poles[W.A].Y+Poles[W.B].Y)/2,15000));
    Stops.Add(Start);
    for (const FVector& Stop : Stops)
    {
        Pawn->SetActorLocation(Stop,false,nullptr,ETeleportType::TeleportPhysics);
        UpdateStreaming();
        GetWorld()->FlushLevelStreaming(EFlushLevelStreamingType::Full);
        UpdateStreaming();
        auto Loaded=[&](FIntPoint Cell){return Cell==FIntPoint::ZeroValue || VisibleTiles.Contains(Cell);};
        int32 Count=0;
        for (int32 I=0; I<UE_ARRAY_COUNT(Poles); ++I)
            if (Loaded(Poles[I].Tile()))
            {
                ++Count;
                if (Power->Tops.Contains(I)) Seen.Add(I);
                else ++Failures;
            }
        int32 Instances=0;
        for (const auto& Item : Power->Supports)
            if (Item.Value.IsValid()) Instances+=Item.Value->GetInstanceCount();
        if (Count!=Instances || Count!=Power->Tops.Num()) ++Failures;
        for (int32 I=0; I<UE_ARRAY_COUNT(Wires_); ++I)
        {
            const auto& W=Wires_[I];
            const auto A=Poles[W.A].Tile(), B=Poles[W.B].Tile();
            auto* Mesh=Power->Lines.FindRef(TPair<FIntPoint,FIntPoint>(A,B)).Get();
            if (Loaded(A) && Loaded(B))
            {
                if (Mesh && Mesh->GetNumSections()) Linked.Add(I);
                else ++Failures;
            }
            else if (Mesh) ++Failures;
        }
    }
    if (Seen.Num()!=UE_ARRAY_COUNT(Poles) || Linked.Num()!=UE_ARRAY_COUNT(Wires_)) ++Failures;
    UE_LOG(LogTemp,Display,TEXT("Power check supports=%d spans=%d failures=%d"),Seen.Num(),Linked.Num(),Failures);
}

static FAutoConsoleCommandWithWorld MailboxCheck(TEXT("GoffTestMailboxes"),
    TEXT("Check streamed mailbox placement in a disposable standalone game."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone) return;
    for (TActorIterator<AMapBoundary> It(World); It; ++It) It->CheckMailboxes();
}));

void AMapBoundary::CheckMailboxes()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    APawn* Pawn=PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return;
    const FTransform Start=Pawn->GetActorTransform();
    int32 Passed=0,Failures=0;
    TArray<FIntPoint> Cells;
    Streams.GetKeys(Cells);
    Cells.Add(FIntPoint::ZeroValue);
    for (FIntPoint Cell : Cells)
    {
        const FVector Center(Cell.X*TileSize,Cell.Y*TileSize,15000);
        Pawn->SetActorLocation(Center,false,nullptr,ETeleportType::TeleportPhysics);
        UpdateStreaming();
        GetWorld()->FlushLevelStreaming(EFlushLevelStreamingType::Full);
        UpdateStreaming();
        TArray<FVector> Sources;
        TArray<int32> Ids;
        for (int32 I=0; I<UE_ARRAY_COUNT(TownPosts); ++I)
        {
            const auto& Post=TownPosts[I];
            if (FMath::Abs(Post.X-Center.X)>=TileSize/2 || FMath::Abs(Post.Y-Center.Y)>=TileSize/2) continue;
            Sources.Emplace(Post.X,Post.Y,Post.Z);
            Ids.Add(I);
        }
        UpdateMailboxes(Sources);
        for (int32 Id : Ids)
        {
            auto* Box=NearbyMail.FindRef(Id).Get();
            if (!Box) { ++Failures; continue; }
            const FVector P=Box->GetActorLocation();
            TArray<FHitResult> Hits;
            GetWorld()->LineTraceMultiByObjectType(Hits,P+FVector(0,0,200),P-FVector(0,0,200),
                FCollisionObjectQueryParams::AllObjects,FCollisionQueryParams(TEXT("MailCheck"),true,Box));
            const bool Grounded=Hits.ContainsByPredicate([&](const FHitResult& Hit)
            {
                return Hit.GetActor() && Hit.GetActor()->GetClass()->GetName().Contains(TEXT("Landscape"))
                    && FMath::Abs(Hit.ImpactPoint.Z-P.Z)<10;
            });
            if (Grounded) ++Passed;
            else
            {
                ++Failures;
                UE_LOG(LogTemp,Display,TEXT("Mailbox off ground %d %s"),Id,*P.ToString());
            }
        }
        UpdateMailboxes({});
        if (NearbyMail.Num()) ++Failures;
    }
    Pawn->SetActorTransform(Start,false,nullptr,ETeleportType::TeleportPhysics);
    UE_LOG(LogTemp,Display,TEXT("Mailbox check grounded=%d expected=%d failures=%d"),Passed,int32(UE_ARRAY_COUNT(TownPosts)),Failures);
}
#endif
