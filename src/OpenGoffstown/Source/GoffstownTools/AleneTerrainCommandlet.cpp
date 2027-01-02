#include "AleneTerrainCommandlet.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "GameFramework/PlayerStart.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Landscape.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Components/SplineComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNoise.h"
#include "MaterialEditingLibrary.h"
#include "Engine/Texture2D.h"
#include "UObject/SavePackage.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionSubstrate.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, GoffstownTools)

template<class T>
static T* NewSurfaceAsset(const TCHAR* Name, bool Town=false)
{
    FString Path = FString(Town ? TEXT("/Game/OpenGoffstown/LocalGIS/") : TEXT("/Game/OpenGoffstown/Environment/Terrain/")) + Name;
    return NewObject<T>(CreatePackage(*Path),Name,RF_Public|RF_Standalone|RF_Transactional);
}

static bool SaveSurfaceAsset(UObject* Asset,bool Refresh=false)
{
    auto* Package = Asset->GetOutermost();
    FString File = FPackageName::LongPackageNameToFilename(Package->GetName(),TEXT(".uasset"));
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    if (Refresh) Package->FullyLoad();
    return (Refresh || !FPaths::FileExists(File)) && UPackage::SavePackage(Package,Asset,*File,Args);
}

static bool MakeGround(ALandscape* Land, const FString& Folder, bool Town, const FString& Suffix, FIntPoint Tile)
{
    constexpr int32 Size = 2048;
    TArray<uint8> Data;
    if (!FFileHelper::LoadFileToArray(Data, *(Folder / (Town ? TEXT("TownGround.bgra") : TEXT("Ground.bgra")))) ||
        Data.Num() != Size*Size*4) return false;
    auto* Texture = NewSurfaceAsset<UTexture2D>(*(FString(TEXT("GroundColor"))+Suffix),Town);
    Texture->Source.Init(Size,Size,1,1,TSF_BGRA8,Data.GetData());
    Texture->SRGB = true;
    Texture->AddressX = Texture->AddressY = TA_Clamp;
    Texture->PostEditChange();
    if (!SaveSurfaceAsset(Texture)) return false;
    auto* Mat = NewSurfaceAsset<UMaterial>(*(FString(TEXT("GroundCover"))+Suffix),Town);
    auto Node = [Mat]<class T>(int32 X,int32 Y) {
        return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),X,Y));
    };
    auto* Position = Node.operator()<UMaterialExpressionWorldPosition>(-1400,0);
    auto* XY = Node.operator()<UMaterialExpressionComponentMask>(-1180,0);
    XY->R = XY->G = true;
    XY->B = XY->A = false;
    XY->Input.Connect(0,Position);
    auto* Scale = Node.operator()<UMaterialExpressionMultiply>(-960,0);
    Scale->A.Connect(0,XY);
    // 2017 half-meter samples including the outer half-pixel margins.
    Scale->ConstB = 1.f / 100850.f;
    auto* Offset = Node.operator()<UMaterialExpressionAdd>(-760,0);
    Offset->A.Connect(0,Scale);
    auto* UV = Node.operator()<UMaterialExpressionConstant2Vector>(-960,200);
    UV->R = .5f - Tile.X * (100800.f / 100850.f);
    UV->G = .5f - Tile.Y * (100800.f / 100850.f);
    Offset->B.Connect(0,UV);
    auto* Sample = Node.operator()<UMaterialExpressionTextureSample>(-560,0);
    Sample->Texture = Texture;
    Sample->Coordinates.Connect(0,Offset);
    auto* Detail = Node.operator()<UMaterialExpressionNoise>(-560,400);
    Detail->Scale = .095f;
    Detail->Levels = 3;
    Detail->OutputMin = .55f;
    Detail->OutputMax = 1.45f;
    auto* Color = Node.operator()<UMaterialExpressionMultiply>(-240,0);
    Color->A.Connect(0,Sample);
    Color->B.Connect(0,Detail);
    auto* Rough = Node.operator()<UMaterialExpressionConstant>(-240,240);
    Rough->R = .93f;
    if (!UMaterialEditingLibrary::ConnectMaterialProperty(Color,TEXT(""),MP_BaseColor) ||
        !UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness)) return false;
    Mat->PostEditChange();
    if (!SaveSurfaceAsset(Mat)) return false;
    Land->LandscapeMaterial = Mat;
    return true;
}

static bool MakeHouses(UWorld* World, const FString& Folder, UMaterial* Mat)
{
    TArray<FString> Lots;
    if (!FFileHelper::LoadFileToStringArray(Lots,*(Folder / TEXT("houses.csv")))) return false;
    const FColor Siding[] = {{124,121,103},{85,105,118},{153,140,113},{112,126,118}};
    int32 Index = 0;
    for (const auto& Row : Lots)
    {
        TArray<FString> Fields;
        if (Row.ParseIntoArray(Fields,TEXT(",")) != 7) return false;
        auto Read = [&](int32 I){return FCString::Atoi(*Fields[I]);};
        auto* House = World->SpawnActor<AActor>();
        House->SetActorLabel(FString::Printf(TEXT("House shell %02d"),Index+1));
        House->Tags.Add(TEXT("PilotHouse"));
        auto* Mesh = NewObject<UProceduralMeshComponent>(House,TEXT("Shell"));
        House->AddInstanceComponent(Mesh);
        House->SetRootComponent(Mesh);
        Mesh->RegisterComponent();
        House->SetActorLocationAndRotation(FVector(Read(0),Read(1),Read(2)),FRotator(0,Read(5),0));
        const double X=Read(3)*0.5, Y=Read(4)*0.5, Base=Read(6)-Read(2);
        const double H=360, Peak=H+Y*.55;
        const FVector P[] = {{-X,-Y,Base},{X,-Y,Base},{X,Y,Base},{-X,Y,Base},
                             {-X,-Y,H},{X,-Y,H},{X,Y,H},{-X,Y,H},{-X,0,Peak},{X,0,Peak}};
        TArray<FVector> V,N;
        TArray<int32> Tri;
        TArray<FColor> Colors;
        auto Face = [&](std::initializer_list<int32> Ids,FColor Tint)
        {
            const int32 Start=V.Num();
            const int32* I=Ids.begin();
            const FVector Normal=FVector::CrossProduct(P[I[1]]-P[I[0]],P[I[2]]-P[I[0]]).GetSafeNormal();
            for (int32 Id : Ids)
            {
                int32 End=V.Add(P[Id]);
                N.Add(Normal);
                Colors.Add(Tint);
                if (End>=Start+2) Tri.Append({Start,End,End-1});
            }
        };
        const FColor Wall=Siding[Index++ % 4], Roof(19,21,24);
        Face({0,1,5,4},Wall); Face({1,2,6,9,5},Wall);
        Face({2,3,7,6},Wall); Face({3,0,4,8,7},Wall);
        Face({4,5,9,8},Roof); Face({8,9,6,7},Roof); Face({3,2,1,0},Wall);
        Mesh->CreateMeshSection(0,V,Tri,N,{},Colors,{},true);
        Mesh->SetMaterial(0,Mat);
    }
    return Index > 0;
}

static bool MakeRoad(UWorld* World, const FString& Folder)
{
    TArray<FString> Lines, Rows;
    if (!FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("splines.csv"))) ||
        !FFileHelper::LoadFileToStringArray(Rows, *(Folder / TEXT("pavement.csv"))) ||
        Lines.IsEmpty() || Rows.IsEmpty()) return false;
    AActor* Actor = World->SpawnActor<AActor>();
    Actor->SetActorLabel(TEXT("Alene Lane pavement"));
    auto* Mesh = NewObject<UProceduralMeshComponent>(Actor, TEXT("Pavement"));
    Actor->AddInstanceComponent(Mesh);
    Actor->SetRootComponent(Mesh);
    Mesh->RegisterComponent();
    TMap<FString,USplineComponent*> Paths;
    for (const FString& Line : Lines)
    {
        TArray<FString> Fields;
        if (Line.ParseIntoArray(Fields,TEXT(",")) != 4) return false;
        auto*& Spline = Paths.FindOrAdd(Fields[0]);
        if (!Spline)
        {
            Spline = NewObject<USplineComponent>(Actor,FName(*Fields[0]));
            Actor->AddInstanceComponent(Spline);
            Spline->SetupAttachment(Mesh);
            Spline->RegisterComponent();
            Spline->ClearSplinePoints();
        }
        Spline->AddSplinePoint(FVector(FCString::Atoi(*Fields[1]),FCString::Atoi(*Fields[2]),
            FCString::Atoi(*Fields[3])),ESplineCoordinateSpace::Local);
        Spline->SetSplinePointType(Spline->GetNumberOfSplinePoints()-1,ESplinePointType::Linear);
    }
    TArray<FVector> V, Normals;
    TArray<FColor> Colors;
    TArray<int32> Tri;
    for (const FString& Row : Rows)
    {
        TArray<FString> Fields;
        if (Row.ParseIntoArray(Fields,TEXT(",")) != 6) return false;
        auto Read = [&](int32 I){ return FCString::Atoi(*Fields[I]); };
        V.Emplace(FCString::Atod(*Fields[0]),FCString::Atod(*Fields[1]),Read(2)+5);
        Colors.Emplace(Read(3),Read(4),Read(5));
    }
    Normals.Init(FVector::ZeroVector,V.Num());
    if (!FFileHelper::LoadFileToStringArray(Rows, *(Folder / TEXT("faces.csv")))) return false;
    for (const FString& Row : Rows)
    {
        TArray<FString> Fields;
        if (Row.ParseIntoArray(Fields,TEXT(",")) != 3) return false;
        const int32 A = FCString::Atoi(*Fields[0]), B = FCString::Atoi(*Fields[1]), C = FCString::Atoi(*Fields[2]);
        if (!V.IsValidIndex(A) || !V.IsValidIndex(B) || !V.IsValidIndex(C)) return false;
        const FVector N = FVector::CrossProduct(V[C]-V[A],V[B]-V[A]);
        if (N.Z <= 0) return false;
        Tri.Append({A,B,C});
        for (int32 I : {A,B,C}) Normals[I] += N;
    }
    for (auto& N : Normals) N = N.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
    auto* Mat = NewSurfaceAsset<UMaterial>(TEXT("RoadSurface"));
    auto* Color = UMaterialEditingLibrary::CreateMaterialExpression(Mat,UMaterialExpressionVertexColor::StaticClass());
    auto* Grain = CastChecked<UMaterialExpressionNoise>(UMaterialEditingLibrary::CreateMaterialExpression(
        Mat,UMaterialExpressionNoise::StaticClass(),-600,200));
    Grain->Scale = 0.24f;
    Grain->Levels = 2;
    Grain->OutputMin = 0.55f;
    Grain->OutputMax = 1.35f;
    auto* Tint = UMaterialEditingLibrary::CreateMaterialExpression(Mat,UMaterialExpressionMultiply::StaticClass());
    auto* Rough = CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(
        Mat,UMaterialExpressionConstant::StaticClass(),-300,450));
    Rough->R = 0.89f;
    if (!Color || !UMaterialEditingLibrary::ConnectMaterialExpressions(Color,TEXT(""),Tint,TEXT("A"))
        || !UMaterialEditingLibrary::ConnectMaterialExpressions(Grain,TEXT(""),Tint,TEXT("B"))
        || !UMaterialEditingLibrary::ConnectMaterialProperty(Tint,TEXT(""),MP_BaseColor)
        || !UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness)) return false;
    Mat->PostEditChange();
    Mesh->CreateMeshSection(0,V,Tri,Normals,{},Colors,{},true);
    Mesh->SetMaterial(0,Mat);
    return !Tri.IsEmpty() && SaveSurfaceAsset(Mat) && MakeHouses(World,Folder,Mat);
}

// One repeatable running-bond texture shared by both halves of the school.
static UMaterial* SchoolBrick(const FString& Folder, bool Verify)
{
    const TCHAR* Path=TEXT("/Game/OpenGoffstown/LocalGIS/M_SchoolBrick");
    if (FPackageName::DoesPackageExist(Path))
        return LoadObject<UMaterial>(nullptr,TEXT("/Game/OpenGoffstown/LocalGIS/M_SchoolBrick.M_SchoolBrick"));
    TArray<uint8> Pixels;
    if (Verify || !FFileHelper::LoadFileToArray(Pixels,*(Folder/TEXT("SchoolBrick.bgra"))) ||
        Pixels.Num()!=1024*1024*4) return nullptr;
    auto* Texture=NewSurfaceAsset<UTexture2D>(TEXT("T_SchoolBrick"),true);
    Texture->Source.Init(1024,1024,1,1,TSF_BGRA8,Pixels.GetData());
    Texture->SRGB=true;
    Texture->PostEditChange();
    if (!SaveSurfaceAsset(Texture)) return nullptr;
    auto* Mat=NewSurfaceAsset<UMaterial>(TEXT("M_SchoolBrick"),true);
    auto* Sample=CastChecked<UMaterialExpressionTextureSample>(UMaterialEditingLibrary::CreateMaterialExpression(
        Mat,UMaterialExpressionTextureSample::StaticClass(),-400,0));
    Sample->Texture=Texture;
    auto* Rough=CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(
        Mat,UMaterialExpressionConstant::StaticClass(),-400,300));
    Rough->R=.87f;
    if (!UMaterialEditingLibrary::ConnectMaterialProperty(Sample,TEXT(""),MP_BaseColor) ||
        !UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness)) return nullptr;
    Mat->PostEditChange();
    return SaveSurfaceAsset(Mat) ? Mat : nullptr;
}

// One translucent water material shared by every lake, pond, river and stream.
static UMaterial* WaterMaterial(bool Verify)
{
    const TCHAR* Path=TEXT("/Game/OpenGoffstown/LocalGIS/M_Water");
    if (FPackageName::DoesPackageExist(Path))
        return LoadObject<UMaterial>(nullptr,TEXT("/Game/OpenGoffstown/LocalGIS/M_Water.M_Water"));
    if (Verify) return nullptr;
    auto* Mat=NewSurfaceAsset<UMaterial>(TEXT("M_Water"),true);
    Mat->BlendMode=BLEND_Translucent;
    Mat->TwoSided=true;
    auto Node=[Mat]<class T>(int32 X,int32 Y) {
        return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),X,Y));
    };
    auto* Tint=Node.operator()<UMaterialExpressionConstant3Vector>(-500,0);
    Tint->Constant=FLinearColor(.012f,.05f,.055f);
    auto* Rough=Node.operator()<UMaterialExpressionConstant>(-500,200);
    Rough->R=.04f;
    auto* Spec=Node.operator()<UMaterialExpressionConstant>(-500,320);
    Spec->R=.7f;
    auto* Alpha=Node.operator()<UMaterialExpressionConstant>(-500,440);
    Alpha->R=.82f;
    if (!UMaterialEditingLibrary::ConnectMaterialProperty(Tint,TEXT(""),MP_BaseColor) ||
        !UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness) ||
        !UMaterialEditingLibrary::ConnectMaterialProperty(Spec,TEXT(""),MP_Specular) ||
        !UMaterialEditingLibrary::ConnectMaterialProperty(Alpha,TEXT(""),MP_Opacity)) return nullptr;
    Mat->PostEditChange();
    return SaveSurfaceAsset(Mat) ? Mat : nullptr;
}

// municipal.py writes little-endian batches with a label, count, collision flag
// and flat-shaded triangles. Verify the same batches after reloading the map.
static bool TownMeshes(UWorld* World,const FString& Folder,bool Verify)
{
    auto* Material = LoadObject<UMaterial>(nullptr,TEXT("/Game/OpenGoffstown/Environment/Terrain/RoadSurface.RoadSurface"));
    TArray<uint8> Bytes;
    if (!Material || !FFileHelper::LoadFileToArray(Bytes,*(Folder / TEXT("municipal.bin")))) return false;
    TMap<FString,UProceduralMeshComponent*> Existing;
    if (Verify)
        for (TActorIterator<AActor> It(World);It;++It)
            if (auto* Mesh=It->FindComponentByClass<UProceduralMeshComponent>())
                Existing.Add(It->GetActorLabel(),Mesh);
    UMaterial* Brick=nullptr;
    int32 Offset=0, Batches=0, Total=0;
    while (Offset<Bytes.Num())
    {
        if (Bytes.Num()-Offset<40 || Bytes[Offset+31]!=0) return false;
        const FString Label(UTF8_TO_TCHAR(reinterpret_cast<const char*>(Bytes.GetData()+Offset)));
        uint32 Count,Collision;
        FMemory::Memcpy(&Count,Bytes.GetData()+Offset+32,4);
        FMemory::Memcpy(&Collision,Bytes.GetData()+Offset+36,4);
        Offset+=40;
        if (!Count || Count>uint32((Bytes.Num()-Offset)/40) || Collision>1) return false;
        ++Batches;
        Total+=Count;
        const bool Masonry=Label==TEXT("Mountain View brick");
        if (Masonry && !Brick) Brick=SchoolBrick(Folder,Verify);
        const bool Water=Label.StartsWith(TEXT("Water "));
        UMaterial* Surface=Masonry ? Brick : Water ? WaterMaterial(Verify) : Material;
        if (!Surface) return false;
        if (Verify)
        {
            auto* Mesh=Existing.FindRef(Label);
            auto* Section=Mesh ? Mesh->GetProcMeshSection(0) : nullptr;
            if (!Section || Section->ProcIndexBuffer.Num()!=int32(Count*3) ||
                Section->bEnableCollision!=bool(Collision) || Mesh->GetMaterial(0)!=Surface)
            {
                UE_LOG(LogTemp,Error,TEXT("Municipal mismatch at %s: section %d indices %d of %d collision %d of %d"),*Label,
                    Section!=nullptr,Section ? Section->ProcIndexBuffer.Num() : 0,int32(Count*3),Section ? int32(Section->bEnableCollision) : -1,int32(Collision));
                return false;
            }
            Offset+=Count*40;
            continue;
        }
        TArray<FVector> V,N;
        TArray<FVector2D> UV;
        TArray<int32> Indices;
        TArray<FColor> Colors;
        FVector Origin;
        for (uint32 I=0;I<Count;++I,Offset+=40)
        {
            FVector3f P[3];
            static_assert(sizeof(P)==36);
            FMemory::Memcpy(P,Bytes.GetData()+Offset,36);
            if (!I) Origin=FVector(P[0]);
            const FVector Normal=FVector::CrossProduct(FVector(P[2]-P[0]),FVector(P[1]-P[0])).GetSafeNormal();
            for (const auto& Point : P)
            {
                if (Point.ContainsNaN()) return false;
                Indices.Add(V.Add(FVector(Point)-Origin));
                if (Masonry)
                {
                    const FVector Along(-Normal.Y,Normal.X,0);
                    UV.Emplace(FVector::DotProduct(Along,FVector(Point))/320.,-Point.Z/240.);
                }
                N.Add(Normal);
                Colors.Emplace(Bytes[Offset+36],Bytes[Offset+37],Bytes[Offset+38]);
            }
        }
        auto* Actor=World->SpawnActor<AActor>();
        Actor->SetActorLabel(Label);
        if (Label==TEXT("Building 6040") || Label==TEXT("62 Alene Lane")) Actor->Tags.Add(TEXT("Building6040"));
        if (Label.StartsWith(TEXT("Town trees ")) || Label.StartsWith(TEXT("Woodland "))) Actor->Tags.Add(TEXT("PlaceholderTrees"));
        auto* Mesh=NewObject<UProceduralMeshComponent>(Actor,TEXT("MunicipalMesh"));
        if (Label.StartsWith(TEXT("Road ")) || Label.StartsWith(TEXT("Driveway ")) ||
            Label.StartsWith(TEXT("Unpaved ")) || Label.StartsWith(TEXT("Parking ")) ||
            Label.StartsWith(TEXT("GravelParking ")) || Label.StartsWith(TEXT("Sidewalk ")) ||
            Label.StartsWith(TEXT("Walkway ")) || Label.StartsWith(TEXT("Island edge ")) ||
            Label.StartsWith(TEXT("Stall paint ")) || Label.StartsWith(TEXT("Access paint ")) || Water)
            Mesh->SetCastShadow(false);
        Actor->AddInstanceComponent(Mesh);
        Actor->SetRootComponent(Mesh);
        Mesh->RegisterComponent();
        Actor->SetActorLocation(Origin);
        Mesh->CreateMeshSection(0,V,Indices,N,UV,Colors,{},Collision!=0);
        Mesh->SetMaterial(0,Surface);
    }
    UE_LOG(LogTemp,Display,TEXT("Municipal batches %d, triangles %d"),Batches,Total);
    // Open land can have no mapped features: an empty file is a valid tile.
    return (Batches>0 || Bytes.Num()==0) && (!Verify || Existing.Num()==Batches);
}

// Update just the ground materials. Keep the landscape, water geometry and existing turf graph.
static bool ForestFloors(bool Verify)
{
    const FString Root=FPaths::ProjectDir()/TEXT("../../gis");
    const FString Assets=TEXT("/Game/OpenGoffstown/LocalGIS/");
    TArray<FString> Cells;
    if (!FFileHelper::LoadFileToStringArray(Cells,*(Root/TEXT("tiles.csv")))) return false;
    Cells.Add(TEXT("0,0"));
    int32 Count=0;
    for (const FString& Cell : Cells)
    {
        FString X,Y;
        if (!Cell.Split(TEXT(","),&X,&Y)) return false;
        const FString Id=X+TEXT("_")+Y;
        const bool Center=Id==TEXT("0_0");
        const FString Folder=Root/TEXT("processed")/(Center ? FString(TEXT("alene-lane")) : TEXT("Tile_")+Id);
        const FString Name=TEXT("ForestMask_")+Id;
        const FString Ground=Assets+TEXT("GroundCover")+(Center ? FString() : TEXT("_")+Id);
        auto* Mat=LoadObject<UMaterial>(nullptr,*Ground);
        auto* Mulch=LoadObject<UTexture2D>(nullptr,TEXT("/Game/Utility/Mulch/T_Mulch_BaseColor"));
        TArray<uint8> Pixels;
        if (!Mat || !Mulch || !FFileHelper::LoadFileToArray(Pixels,*(Folder/TEXT("Woodland.mask"))) || Pixels.Num()!=2048*2048)
        {
            UE_LOG(LogTemp,Error,TEXT("Forest floor inputs missing for %s"),*Id);
            return false;
        }
        auto* Mask=FPackageName::DoesPackageExist(Assets+Name) ? LoadObject<UTexture2D>(nullptr,*(Assets+Name)) : nullptr;
        FExpressionInput* Input=&Mat->GetEditorOnlyData()->BaseColor;
        if (!Input->Expression)
            for (UMaterialExpression* Expr : Mat->GetExpressions())
                if (auto* Converted=Cast<UMaterialExpressionSubstrateShadingModels>(Expr))
                    Input=&Converted->BaseColor;
        auto& Base=*Input;
        if (!Base.Expression)
        {
            UE_LOG(LogTemp,Error,TEXT("No base color on %s, front %s"),*Ground,*GetNameSafe(Mat->GetEditorOnlyData()->FrontMaterial.Expression));
            return false;
        }
        auto* Existing=Cast<UMaterialExpressionLinearInterpolate>(Base.Expression);
        const bool Installed=Existing && Existing->Desc==TEXT("Woodland floor");
        if (Verify)
        {
            if (!Installed || !Mask) return false;
            auto* Sample=Cast<UMaterialExpressionTextureSample>(Existing->Alpha.Expression);
            TArray64<uint8> Bytes;
            if (!Sample || Sample->Texture!=Mask || !Mask->Source.GetMipData(Bytes,0) ||
                Bytes.Num()!=Pixels.Num() || FMemory::Memcmp(Bytes.GetData(),Pixels.GetData(),Pixels.Num())) return false;
        }
        else
        {
            if (!Mask) Mask=NewSurfaceAsset<UTexture2D>(*Name,true);
            Mask->Source.Init(2048,2048,1,1,TSF_G8,Pixels.GetData());
            Mask->SRGB=false;
            Mask->CompressionSettings=TC_Grayscale;
            Mask->AddressX=Mask->AddressY=TA_Clamp;
            Mask->PostEditChange();
            if (!SaveSurfaceAsset(Mask,true)) { UE_LOG(LogTemp,Error,TEXT("Mask save failed %s"),*Id); return false; }
            if (!Installed)
            {
                auto Node=[Mat]<class T>(int32 U,int32 V) {
                    return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),U,V));
                };
                auto* Pos=Node.operator()<UMaterialExpressionWorldPosition>(-1600,1100);
                auto* XY=Node.operator()<UMaterialExpressionComponentMask>(-1400,1100);
                XY->R=XY->G=true; XY->B=XY->A=false; XY->Input.Connect(0,Pos);
                auto* Scale=Node.operator()<UMaterialExpressionMultiply>(-1200,1100);
                Scale->A.Connect(0,XY); Scale->ConstB=1.f/100850.f;
                auto* Origin=Node.operator()<UMaterialExpressionConstant2Vector>(-1200,1300);
                Origin->R=.5f-FCString::Atoi(*X)*(100800.f/100850.f);
                Origin->G=.5f-FCString::Atoi(*Y)*(100800.f/100850.f);
                auto* UV=Node.operator()<UMaterialExpressionAdd>(-1000,1100);
                UV->A.Connect(0,Scale); UV->B.Connect(0,Origin);
                auto* Weight=Node.operator()<UMaterialExpressionTextureSample>(-700,1100);
                Weight->Texture=Mask; Weight->SamplerType=SAMPLERTYPE_LinearGrayscale;
                Weight->Coordinates.Connect(0,UV);
                auto* Repeat=Node.operator()<UMaterialExpressionMultiply>(-1200,800);
                Repeat->A.Connect(0,XY); Repeat->ConstB=1.f/300.f;
                auto* Leaves=Node.operator()<UMaterialExpressionTextureSample>(-950,800);
                Leaves->Texture=Mulch; Leaves->Coordinates.Connect(0,Repeat);
                auto* Blend=Node.operator()<UMaterialExpressionLinearInterpolate>(-300,800);
                Blend->Desc=TEXT("Woodland floor");
                Blend->A.Connect(Base.OutputIndex,Base.Expression);
                Blend->B.Connect(0,Leaves); Blend->Alpha.Connect(1,Weight);
                Base.Connect(0,Blend);
                Mat->PostEditChange();
                if (!SaveSurfaceAsset(Mat,true)) { UE_LOG(LogTemp,Error,TEXT("Material save failed %s"),*Id); return false; }
            }
        }
        if (++Count%12==0) CollectGarbage(RF_NoFlags);
    }
    UE_LOG(LogTemp,Display,TEXT("Forest floors %s: %d"),Verify ? TEXT("verified") : TEXT("saved"),Cells.Num());
    return true;
}

int32 UAleneTerrainCommandlet::Main(const FString& Params)
{
    if (FParse::Param(*Params,TEXT("ForestFloors"))) return ForestFloors(FParse::Param(*Params,TEXT("Verify"))) ? 0 : 25;
    constexpr int32 Side = 1009;
    constexpr int32 Center = Side / 2;
    const bool Roads = FParse::Param(*Params,TEXT("Roads"));
    const bool Town = FParse::Param(*Params,TEXT("Town"));
    if (Town && Roads) return 14;
    FIntPoint Tile(0,0);
    const bool HasX = FParse::Value(*Params,TEXT("TileX="),Tile.X);
    const bool HasY = FParse::Value(*Params,TEXT("TileY="),Tile.Y);
    if (HasX != HasY || (HasX && (!Town || Tile == FIntPoint::ZeroValue))) return 17;
    const FString Suffix = HasX ? FString::Printf(TEXT("_%d_%d"),Tile.X,Tile.Y) : FString();
    const FString Map = HasX ? FString(TEXT("/Game/OpenGoffstown/LocalGIS/Tile"))+Suffix : Town ? TEXT("/Game/OpenGoffstown/LocalGIS/AleneTown") :
        Roads ? TEXT("/Game/OpenGoffstown/Maps/AleneHomes") : TEXT("/Game/OpenGoffstown/Maps/AleneLane");
    const FString Path = FPaths::ProjectDir() / TEXT("../../gis/processed") / (HasX ? FString(TEXT("Tile"))+Suffix : FString(TEXT("alene-lane"))) / TEXT("AleneLane.png");
    auto Png = FModuleManager::LoadModuleChecked<IImageWrapperModule>("ImageWrapper").CreateImageWrapper(EImageFormat::PNG);
    TArray64<uint8> Bytes, Pixels;
    if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !Png->SetCompressed(Bytes.GetData(), Bytes.Num())
        || Png->GetWidth() != Side || Png->GetHeight() != Side || Png->GetBitDepth() != 16
        || Png->GetFormat() != ERGBFormat::Gray || !Png->GetRaw(ERGBFormat::Gray, 16, Pixels)
        || Pixels.Num() != Side * Side * 2)
    {
        UE_LOG(LogTemp, Error, TEXT("Invalid heightmap: %s"), *Path);
        return 1;
    }
    // Tiles with high hills store heights around their own base elevation (metres) in base.txt.
    double BaseOffset = 0;
    {
        FString BaseText;
        if (FFileHelper::LoadFileToString(BaseText, *(FPaths::GetPath(Path) / TEXT("base.txt"))))
            BaseOffset = (FCString::Atod(*BaseText) - 100.0) * 100.0;
    }
    TMap<FGuid, TArray<uint16>> Heights;
    auto& Samples = Heights.Add(FGuid());
    Samples.Append(reinterpret_cast<const uint16*>(Pixels.GetData()), Side * Side);
    auto Z = [&Samples, &BaseOffset](int32 X, int32 Y) {
        return (Samples[(Y + Center) * Side + X + Center] - 32768) * 100.0 / 128 + BaseOffset;
    };
    if (FParse::Param(*Params, TEXT("Verify")))
    {
        UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(FPackageName::LongPackageNameToFilename(Map, TEXT(".umap")));
        if (!World) return 2;
        if (Town && !TownMeshes(World,FPaths::GetPath(Path),true)) return 15;
        if (Roads)
        {
            bool Found = false;
            int32 Houses = 0;
            for (TActorIterator<AActor> Actor(World); Actor; ++Actor)
            {
                auto* Mesh = Actor->FindComponentByClass<UProceduralMeshComponent>();
                if (!Mesh) continue;
                auto* Section = Mesh->GetProcMeshSection(0);
                if (Actor->ActorHasTag(TEXT("PilotHouse")))
                {
                    if (!Section || !Section->bEnableCollision || !Mesh->GetMaterial(0) ||
                        Section->ProcIndexBuffer.Num()!=48 || Actor->GetActorLocation().IsNearlyZero()) return 13;
                    ++Houses;
                    continue;
                }
                if (!Section || !Section->bEnableCollision || !Mesh->GetMaterial(0) ||
                    TInlineComponentArray<USplineComponent*>(*Actor).Num() != 3) return 8;
                UE_LOG(LogTemp,Display,TEXT("Road triangles %d"),Section->ProcIndexBuffer.Num()/3);
                Found = Section->ProcIndexBuffer.Num() > 0;
            }
            UE_LOG(LogTemp,Display,TEXT("Verified %d house shells"),Houses);
            if (!Found || Houses!=15) return 9;
        }
        for (TActorIterator<ALandscape> It(World); It; ++It)
        {
            if ((Roads || Town) && (!It->LandscapeMaterial || It->LandscapeMaterial->GetName() != FString(TEXT("GroundCover"))+Suffix
                || !LoadObject<UTexture2D>(nullptr,Town ? *FString::Printf(TEXT("/Game/OpenGoffstown/LocalGIS/GroundColor%s.GroundColor%s"),*Suffix,*Suffix) :
                   TEXT("/Game/OpenGoffstown/Environment/Terrain/GroundColor.GroundColor")))) return 11;
            int32 Checks = 0;
            for (int32 Y = -500; Y <= 500; Y += 25)
            for (int32 X = -500; X <= 500; X += 25)
            {
                auto Height = It->GetHeightAtLocation(FVector(X*100,Y*100,0));
                if (!Height || FMath::Abs(Height.GetValue() - Z(X,Y)) > 1)
                {
                    UE_LOG(LogTemp, Error, TEXT("Height mismatch %d,%d: %f expected %f"), X,Y,Height.Get(-1.f),Z(X,Y));
                    return 3;
                }
                ++Checks;
            }
            UE_LOG(LogTemp, Display, TEXT("Verified %d landscape heights"), Checks);
            return 0;
        }
        return 4;
    }
    if (FPackageName::DoesPackageExist(Map))
    {
        UE_LOG(LogTemp, Error, TEXT("Refusing to overwrite %s"), *Map);
        return 5;
    }
    UWorld* World = HasX ? UEditorLoadingAndSavingUtils::NewBlankMap(false) : UEditorLoadingAndSavingUtils::NewMapFromTemplate(TEXT("/Engine/Maps/Templates/Template_Default"), false);
    if (!World) return 6;
    for (TActorIterator<AStaticMeshActor> It(World); It; ++It) World->DestroyActor(*It);
    for (TActorIterator<APlayerStart> It(World); It; ++It) World->DestroyActor(*It);
    ALandscape* Land = World->SpawnActor<ALandscape>();
    Land->SetActorLocation(FVector(-Center*100,-Center*100,BaseOffset));
    Land->SetActorScale3D(FVector(100));
    TMap<FGuid,TArray<FLandscapeImportLayerInfo>> Layers;
    Layers.Add(FGuid());
    if ((Roads || Town) && !MakeGround(Land,FPaths::GetPath(Path),Town,Suffix,Tile)) return 12;
    Land->Import(FGuid::NewGuid(),0,0,Side-1,Side-1,2,63,Heights,nullptr,Layers,ELandscapeImportAlphamapType::Additive,{});
    Land->PostEditChange();
    // Building 6040 driveway, looking toward Alene Lane.
    const FVector Start = Town ? FVector(7100,4500,Z(71,45)+150) : FVector(-4400,-27400,Z(-44,-274)+150);
    if (!HasX) World->SpawnActor<APlayerStart>(Start,FRotator(0,Town ? -175 : 75,0));
    if (Roads && !MakeRoad(World,FPaths::GetPath(Path))) return 10;
    if (Town && !TownMeshes(World,FPaths::GetPath(Path),false)) return 16;
    return UEditorLoadingAndSavingUtils::SaveMap(World,Map) ? 0 : 7;
}
