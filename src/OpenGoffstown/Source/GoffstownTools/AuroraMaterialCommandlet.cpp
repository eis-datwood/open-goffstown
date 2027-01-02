#include "AuroraMaterialCommandlet.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionLandscapeGrassOutput.h"
#include "Materials/MaterialExpressionMax.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "LandscapeGrassType.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "MaterialEditingLibrary.h"
#include "Misc/PackageName.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "AssetToolsModule.h"
#include "GoffCookList.h"
#include "FileHelpers.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "IAssetTools.h"
#include "AssetImportTask.h"
#include "Materials/MaterialExpressionTextureSample.h"

#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionDecalLifetimeOpacity.h"

#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionScalarParameter.h"

static bool BuildPaintShield()
{
    const FString Path=TEXT("/Game/OpenGoffstown/Environment/M_PaintShield");
    const FString File=FPackageName::LongPackageNameToFilename(Path,TEXT(".uasset"));
    UPackage* Package=CreatePackage(*Path);
    UMaterial* Mat=FPaths::FileExists(File) ? LoadObject<UMaterial>(nullptr,*(Path+TEXT(".M_PaintShield"))) : nullptr;
    if (Mat) UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
    else Mat=NewObject<UMaterial>(Package,TEXT("M_PaintShield"),RF_Public|RF_Standalone);
    Mat->BlendMode=BLEND_Translucent;
    Mat->SetShadingModel(MSM_Unlit);
    Mat->bUsedWithSkeletalMesh=true;
    auto Node=[&]<class T>(int X,int Y){
        return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),X,Y));
    };
    auto* Tint=Node.operator()<UMaterialExpressionVectorParameter>(-620,0);
    Tint->ParameterName=TEXT("Glow");
    Tint->DefaultValue=FLinearColor::Blue;
    auto* Light=Node.operator()<UMaterialExpressionEyeAdaptationInverse>(-300,0);
    Light->LightValueInput.Connect(0,Tint);
    auto* Pulse=Node.operator()<UMaterialExpressionScalarParameter>(-300,240);
    Pulse->ParameterName=TEXT("Pulse");
    Pulse->DefaultValue=.5f;
    UMaterialEditingLibrary::ConnectMaterialProperty(Light,TEXT(""),MP_EmissiveColor);
    UMaterialEditingLibrary::ConnectMaterialProperty(Pulse,TEXT(""),MP_Opacity);
    Mat->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags=RF_Public | RF_Standalone;
    return UPackage::SavePackage(Package,Mat,*File,Args);
}

static bool BuildPaintSplatter()
{
    const FString Path = TEXT("/Game/OpenGoffstown/Environment/M_PaintSplatter");
    const FString File = FPackageName::LongPackageNameToFilename(Path,TEXT(".uasset"));
    UPackage* Package = CreatePackage(*Path);
    auto* Mat = LoadObject<UMaterial>(nullptr,*(Path + TEXT(".M_PaintSplatter")));
    if (Mat) UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
    else Mat = NewObject<UMaterial>(Package,TEXT("M_PaintSplatter"),RF_Public|RF_Standalone);
    Mat->MaterialDomain = MD_DeferredDecal;
    Mat->BlendMode = BLEND_Translucent;
    auto Node = [&]<class T>(int32 X,int32 Y) {
        return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),X,Y));
    };
    auto* Tint = Node.operator()<UMaterialExpressionVectorParameter>(-340,-220);
    Tint->ParameterName = TEXT("TeamColor");
    Tint->DefaultValue = FLinearColor::Red;
    auto* UV = Node.operator()<UMaterialExpressionTextureCoordinate>(-900,100);
    auto* Mask = Node.operator()<UMaterialExpressionCustom>(-620,100);
    Mask->OutputType = CMOT_Float1;
    Mask->Inputs.SetNum(1);
    Mask->Inputs[0].InputName = TEXT("PaintUV");
    Mask->Inputs[0].Input.Connect(0,UV);
    Mask->Code = TEXT(R"(
        float2 p = PaintUV.xy * 2 - 1;
        float a = atan2(p.y,p.x + 0.00001);
        float lobes = sin(7*a) + 0.6*sin(13*a+1) + 0.35*sin(19*a);
        float d = length(p) - 0.43 - 0.09*lobes - 0.12*pow(saturate(lobes),4.0);
        d = min(d,length(p-float2(.67,.31))-.078);
        d = min(d,length(p-float2(.78,.42))-.032);
        d = min(d,length(p-float2(-.38,.72))-.056);
        d = min(d,length(p-float2(-.82,-.12))-.044);
        d = min(d,length(p-float2(.22,-.78))-.064);
        return saturate(.5-d/max(fwidth(d),.008));
    )");
    auto* Opacity = Node.operator()<UMaterialExpressionMultiply>(-250,140);
    Opacity->A.Connect(0,Mask);
    Opacity->B.Connect(0,Node.operator()<UMaterialExpressionDecalLifetimeOpacity>(-620,350));
    UMaterialEditingLibrary::ConnectMaterialProperty(Tint,TEXT(""),MP_BaseColor);
    UMaterialEditingLibrary::ConnectMaterialProperty(Opacity,TEXT(""),MP_Opacity);
    Mat->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Package,Mat,*File,Args);
}

// Rebuilds the material in place, so it also works while the editor is open.
static bool BuildAurora()
{
    const FString Path = TEXT("/Game/OpenGoffstown/Environment/M_Aurora");
    const FString File = FPackageName::LongPackageNameToFilename(Path,TEXT(".uasset"));
    UPackage* Package = CreatePackage(*Path);
    auto* Mat = FindObject<UMaterial>(Package,TEXT("M_Aurora"));
    if (!Mat) Mat = LoadObject<UMaterial>(nullptr,*(Path + TEXT(".M_Aurora")));
    if (Mat) UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
    else Mat = NewObject<UMaterial>(Package,TEXT("M_Aurora"),RF_Public|RF_Standalone|RF_Transactional);
    Mat->BlendMode = BLEND_Additive;
    Mat->SetShadingModel(MSM_Unlit);
    Mat->TwoSided = true;
    Mat->bUsedWithInstancedStaticMeshes = true;

    int32 Row = 0;
    auto Node = [&]<class T>() { return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),-1200 + (Row%6)*200,(Row++/6)*160)); };
    auto Scale = [&](UMaterialExpression* In,float K) { auto* N = Node.operator()<UMaterialExpressionMultiply>(); N->A.Connect(0,In); N->ConstB = K; return N; };
    auto Shift = [&](UMaterialExpression* In,float K) { auto* N = Node.operator()<UMaterialExpressionAdd>(); N->A.Connect(0,In); N->ConstB = K; return N; };
    auto Sum = [&](UMaterialExpression* A,UMaterialExpression* B) { auto* N = Node.operator()<UMaterialExpressionAdd>(); N->A.Connect(0,A); N->B.Connect(0,B); return N; };
    auto Times = [&](UMaterialExpression* A,UMaterialExpression* B) { auto* N = Node.operator()<UMaterialExpressionMultiply>(); N->A.Connect(0,A); N->B.Connect(0,B); return N; };
    auto Clamp01 = [&](UMaterialExpression* In) { auto* N = Node.operator()<UMaterialExpressionSaturate>(); N->Input.Connect(0,In); return N; };
    auto Wave = [&](UMaterialExpression* In) { auto* N = Node.operator()<UMaterialExpressionSine>(); N->Input.Connect(0,In); N->Period = 1.f; return N; };
    auto Channel = [&](UMaterialExpression* In,bool R,bool G,bool B) {
        auto* N = Node.operator()<UMaterialExpressionComponentMask>(); N->R = R; N->G = G; N->B = B; N->A = false; N->Input.Connect(0,In); return N; };

    auto* Position = Node.operator()<UMaterialExpressionWorldPosition>();
    auto* Clock = Node.operator()<UMaterialExpressionTime>();
    // Distance along the wall: the walls run along X or Y, so X+Y works for both.
    auto* Along = Sum(Channel(Position,true,false,false),Channel(Position,false,true,false));
    auto* Height = Channel(Position,false,false,true);

    // Swirling curtains from warped noise. Height varies slowly (x.08) so the rays stay
    // roughly vertical, and a slow noise field bends them sideways as time passes.
    auto Const3 = [&](float X,float Y,float Z) { auto* N = Node.operator()<UMaterialExpressionConstant3Vector>(); N->Constant = FLinearColor(X,Y,Z); return N; };
    auto Perlin = [&](UMaterialExpression* At,float Freq,int32 Levels,float Lo,float Hi) {
        auto* N = Node.operator()<UMaterialExpressionNoise>();
        N->NoiseFunction = NOISEFUNCTION_GradientALU;   // computed, so it never tiles
        N->Position.Connect(0,At); N->Scale = Freq; N->Levels = Levels; N->OutputMin = Lo; N->OutputMax = Hi; return N; };
    auto* Flat = Times(Position,Const3(1.f,1.f,.08f));
    auto* Bend = Perlin(Sum(Flat,Times(Const3(18.f,-11.f,5.f),Clock)),.0005f,3,-1.f,1.f);
    auto* BigBend = Perlin(Sum(Flat,Const3(41000.f,-27000.f,0.f)),.00009f,2,-1.f,1.f);
    auto* Bent = Sum(Sum(Flat,Times(Bend,Const3(1900.f,1900.f,700.f))),Times(BigBend,Const3(9000.f,9000.f,0.f)));
    auto* RayNoise = Perlin(Sum(Bent,Times(Const3(-9.f,7.f,0.f),Clock)),.0032f,2,0.f,1.f);
    auto* Rays = Node.operator()<UMaterialExpressionPower>();
    Rays->Base.Connect(0,RayNoise);
    Rays->ConstExponent = 1.7f;
    // Big slow patches so some stretches are bright, some nearly dark.
    auto* Patch = Perlin(Sum(Flat,Times(Const3(-6.f,8.f,2.f),Clock)),.00028f,2,0.f,1.f);
    auto* Gate = Clamp01(Shift(Scale(Patch,2.f),-.35f));
    auto* Streaks = Times(Rays,Gate);

    // Fades out toward the ground and the top of the curtain.
    auto* FadeIn = Clamp01(Scale(Shift(Height,-2500.f),1.f/2500.f));
    auto* FadeOut = Clamp01(Shift(Scale(Height,-1.f/7000.f),12000.f/7000.f));
    auto* Fade = Times(FadeIn,Times(FadeOut,FadeOut));
    auto* Glow = Times(Fade,Streaks);

    // Green low, violet high.
    auto* Green = Node.operator()<UMaterialExpressionConstant3Vector>(); Green->Constant = FLinearColor(.1f,1.f,.35f);
    auto* Violet = Node.operator()<UMaterialExpressionConstant3Vector>(); Violet->Constant = FLinearColor(.55f,.2f,1.f);
    auto* Mix = Node.operator()<UMaterialExpressionLinearInterpolate>();
    Mix->A.Connect(0,Green); Mix->B.Connect(0,Violet);
    Mix->Alpha.Connect(0,Clamp01(Sum(Scale(Shift(Height,-6000.f),1.f/6000.f),Scale(Bend,.35f))));
    auto* Color = Scale(Mix,3.f);

    UMaterialEditingLibrary::ConnectMaterialProperty(Color,TEXT(""),MP_EmissiveColor);
    UMaterialEditingLibrary::ConnectMaterialProperty(Scale(Glow,.9f),TEXT(""),MP_Opacity);
    Mat->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const bool bSaved = UPackage::SavePackage(Package,Mat,*File,Args);
    UE_LOG(LogTemp,Display,TEXT("M_Aurora %s"),bSaved ? TEXT("saved") : TEXT("FAILED"));
    return bSaved;
}

// In the editor, type Goff.BuildAurora in the console (or the Cmd box), then play again.
static FAutoConsoleCommand BuildAuroraCommand(TEXT("Goff.BuildAurora"),
    TEXT("Rebuild the northern-lights material for the map boundary."),
    FConsoleCommandDelegate::CreateStatic([]{ BuildAurora(); }));

// The Fab pole pack embeds its textures, which the importer drops. After importing the
// extracted PNGs to /Game/Utility/Textures, this builds one textured master material and
// points each imported wood_pole_N material instance at it with that pole's texture set.
static bool BuildPoleMaterials()
{
    const FString MasterPath = TEXT("/Game/Utility/M_WoodPole");
    UPackage* Package = CreatePackage(*MasterPath);
    auto* Master = FindObject<UMaterial>(Package,TEXT("M_WoodPole"));
    if (!Master) Master = LoadObject<UMaterial>(nullptr,*(MasterPath + TEXT(".M_WoodPole")));
    if (Master) UMaterialEditingLibrary::DeleteAllMaterialExpressions(Master);
    else Master = NewObject<UMaterial>(Package,TEXT("M_WoodPole"),RF_Public|RF_Standalone|RF_Transactional);
    Master->SetShadingModel(MSM_DefaultLit);
    Master->bUsedWithInstancedStaticMeshes = true;
    Master->bUsedWithNanite = true;
    auto Param = [&](const TCHAR* Name,int32 Row,const TCHAR* Output,EMaterialProperty Property)
    {
        auto* S = CastChecked<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Master,UMaterialExpressionTextureSampleParameter2D::StaticClass(),-500,Row*220));
        // The cook compiles the parent before any instance overrides are applied.
        S->ParameterName = Name;
        S->Texture = LoadObject<UTexture>(nullptr,*FString::Printf(TEXT("/Game/Utility/Textures/T_Pole1_%s.T_Pole1_%s"),Name,Name));
        if (!S->Texture) { UE_LOG(LogTemp,Error,TEXT("Missing pole default %s"),Name); return false; }
        S->AutoSetSampleType();
        return UMaterialEditingLibrary::ConnectMaterialProperty(S,Output,Property);
    };
    if (!Param(TEXT("BaseColor"),0,TEXT("RGB"),MP_BaseColor) ||
        !Param(TEXT("Normal"),1,TEXT("RGB"),MP_Normal) ||
        !Param(TEXT("Roughness"),2,TEXT("R"),MP_Roughness) ||
        !Param(TEXT("Metallic"),3,TEXT("R"),MP_Metallic)) return false;
    Master->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    bool bAll = UPackage::SavePackage(Package,Master,*FPackageName::LongPackageNameToFilename(MasterPath,TEXT(".uasset")),Args);
    UE_LOG(LogTemp,Display,TEXT("M_WoodPole %s"),bAll ? TEXT("saved") : TEXT("FAILED"));

    for (int32 N=1;N<=5;++N)
    {
        const FString Path = FString::Printf(TEXT("/Game/Utility/wood_pole_%d"),N);
        auto* Inst = LoadObject<UMaterialInstanceConstant>(nullptr,*FString::Printf(TEXT("%s.wood_pole_%d"),*Path,N));
        if (!Inst) { UE_LOG(LogTemp,Warning,TEXT("Missing material %s"),*Path); bAll = false; continue; }
        UMaterialEditingLibrary::SetMaterialInstanceParent(Inst,Master);
        for (const TCHAR* Kind : {TEXT("BaseColor"),TEXT("Normal"),TEXT("Roughness"),TEXT("Metallic")})
        {
            auto* Tex = LoadObject<UTexture>(nullptr,*FString::Printf(TEXT("/Game/Utility/Textures/T_Pole%d_%s.T_Pole%d_%s"),N,Kind,N,Kind));
            if (!Tex) { UE_LOG(LogTemp,Warning,TEXT("Missing texture pole %d %s"),N,Kind); bAll = false; continue; }
            UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Inst,Kind,Tex);
        }
        UMaterialEditingLibrary::UpdateMaterialInstance(Inst);
        Inst->MarkPackageDirty();
        const bool bSaved = UPackage::SavePackage(Inst->GetPackage(),Inst,*FPackageName::LongPackageNameToFilename(Path,TEXT(".uasset")),Args);
        UE_LOG(LogTemp,Display,TEXT("wood_pole_%d %s"),N,bSaved ? TEXT("saved") : TEXT("FAILED"));
        bAll &= bSaved;
    }
    return bAll;
}

// In the editor: Goff.BuildPoles
static FAutoConsoleCommand BuildPolesCommand(TEXT("Goff.BuildPoles"),
    TEXT("Connect the pole textures to the imported wood_pole materials."),
    FConsoleCommandDelegate::CreateStatic([]{ BuildPoleMaterials(); }));

// Lawn that reads as grass up close: the aerial color, tinted greener, with blade-scale
// speckle, tufts and larger patches layered over it. Rebuilds both ground materials in place.
// Imports the exported 025_Grass textures (kept outside git in assets-private) once.
static void ImportTurf()
{
    const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../../assets-private/grass025"));
    TArray<UAssetImportTask*> Tasks;
    for (const TCHAR* Kind : {TEXT("basecolor"),TEXT("normal")})
    {
        if (LoadObject<UTexture2D>(nullptr,*FString::Printf(TEXT("/Game/Utility/Turf/T_Turf_%s.T_Turf_%s"),Kind,Kind))) continue;
        auto* T = NewObject<UAssetImportTask>();
        T->Filename = Dir / FString::Printf(TEXT("025_%s_1k.png"),Kind);
        T->DestinationPath = TEXT("/Game/Utility/Turf");
        T->DestinationName = FString::Printf(TEXT("T_Turf_%s"),Kind);
        T->bAutomated = true; T->bReplaceExisting = true; T->bSave = true;
        Tasks.Add(T);
    }
    if (Tasks.Num()) FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get().ImportAssetTasks(Tasks);
    if (auto* N = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Utility/Turf/T_Turf_normal.T_Turf_normal")))
    { N->CompressionSettings = TC_Normalmap; N->SRGB = false; N->PostEditChange(); N->MarkPackageDirty();
      UPackage::SavePackage(N->GetPackage(),N,*FPackageName::LongPackageNameToFilename(N->GetPackage()->GetName(),TEXT(".uasset")),FSavePackageArgs()); }
}

static bool BuildGrass()
{
    bool bAll = true;
    ImportTurf();
    auto* TurfColor = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Utility/Turf/T_Turf_basecolor.T_Turf_basecolor"));
    auto* TurfNormal = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Utility/Turf/T_Turf_normal.T_Turf_normal"));
    // The lawn: short tufts from the Project Nature grass library, grown by the landscape
    // wherever the ground reads as green. Close to the camera only.
    const FString GrassPath = TEXT("/Game/OpenGoffstown/Environment/Terrain/LG_Lawn");
    UPackage* GrassPackage = CreatePackage(*GrassPath);
    auto* Lawn = FindObject<ULandscapeGrassType>(GrassPackage,TEXT("LG_Lawn"));
    if (!Lawn) Lawn = LoadObject<ULandscapeGrassType>(nullptr,*(GrassPath + TEXT(".LG_Lawn")));
    if (!Lawn) Lawn = NewObject<ULandscapeGrassType>(GrassPackage,TEXT("LG_Lawn"),RF_Public|RF_Standalone|RF_Transactional);
    Lawn->GrassVarieties.Reset();
    for (const TCHAR* Name : {TEXT("lowGrass_01_01_SM"),TEXT("lowGrass_02_01_SM"),TEXT("lowGrass_03_01_SM")})
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/PN_GrassLibrary/Meshes/grassMesh/%s.%s"),Name,Name));
        if (!Mesh) { UE_LOG(LogTemp,Warning,TEXT("Grass mesh missing: %s"),Name); bAll = false; continue; }
        FGrassVariety& V = Lawn->GrassVarieties.AddDefaulted_GetRef();
        V.GrassMesh = Mesh;
        V.GrassDensity.Default = 1000;
        V.StartCullDistance.Default = 1400;
        V.EndCullDistance.Default = 2600;
        V.PlacementJitter = 1.f;
        V.Scaling = EGrassScaling::Uniform;
        V.ScaleX = FFloatInterval(.13f,.2f);   // mown lawn: about 10 to 15 cm
        V.RandomRotation = true;
        V.AlignToSurface = true;
    }
    {
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        Lawn->MarkPackageDirty();
        const bool bSaved = UPackage::SavePackage(GrassPackage,Lawn,*FPackageName::LongPackageNameToFilename(GrassPath,TEXT(".uasset")),Args);
        UE_LOG(LogTemp,Display,TEXT("LG_Lawn %s with %d varieties"),bSaved ? TEXT("saved") : TEXT("FAILED"),Lawn->GrassVarieties.Num());
        bAll &= bSaved;
    }
    for (const TCHAR* Folder : {TEXT("/Game/OpenGoffstown/LocalGIS"),TEXT("/Game/OpenGoffstown/Environment/Terrain")})
    {
        const FString Path = FString(Folder) + TEXT("/GroundCover");
        auto* Mat = LoadObject<UMaterial>(nullptr,*(Path + TEXT(".GroundCover")));
        auto* Tex = LoadObject<UTexture2D>(nullptr,*(FString(Folder) + TEXT("/GroundColor.GroundColor")));
        if (!Mat || !Tex) { UE_LOG(LogTemp,Warning,TEXT("Grass: %s missing"),Folder); bAll = false; continue; }
        UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
        int32 Row = 0;
        auto Node = [&]<class T>() { return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),-1400 + (Row%7)*200,(Row++/7)*170)); };
        auto Times = [&](UMaterialExpression* A,UMaterialExpression* B) { auto* N = Node.operator()<UMaterialExpressionMultiply>(); N->A.Connect(0,A); N->B.Connect(0,B); return N; };
        auto Sum = [&](UMaterialExpression* A,UMaterialExpression* B) { auto* N = Node.operator()<UMaterialExpressionAdd>(); N->A.Connect(0,A); N->B.Connect(0,B); return N; };
        auto Const3 = [&](float X,float Y,float Z) { auto* N = Node.operator()<UMaterialExpressionConstant3Vector>(); N->Constant = FLinearColor(X,Y,Z); return N; };
        auto Perlin = [&](UMaterialExpression* At,float Freq,int32 Levels,float Lo,float Hi) {
            auto* N = Node.operator()<UMaterialExpressionNoise>();
            N->NoiseFunction = NOISEFUNCTION_GradientALU;
            N->Position.Connect(0,At); N->Scale = Freq; N->Levels = Levels; N->OutputMin = Lo; N->OutputMax = Hi; return N; };
        auto* Position = Node.operator()<UMaterialExpressionWorldPosition>();
        auto* Planar = Node.operator()<UMaterialExpressionComponentMask>(); Planar->R = Planar->G = true; Planar->B = Planar->A = false; Planar->Input.Connect(0,Position);
        auto* Scaled = Node.operator()<UMaterialExpressionMultiply>(); Scaled->A.Connect(0,Planar); Scaled->ConstB = 1.f/100850.f;
        auto* UV = Node.operator()<UMaterialExpressionAdd>(); UV->A.Connect(0,Scaled); UV->ConstB = .5f;
        auto* Aerial = Node.operator()<UMaterialExpressionTextureSample>(); Aerial->Texture = Tex; Aerial->Coordinates.Connect(0,UV);
        // Aerial photos are muddy under trees. Push toward a lush lawn green, keeping its light and dark.
        auto* Lush = Times(Aerial,Const3(.92f,1.22f,.7f));
        auto* Patches = Perlin(Position,.0035f,3,.7f,1.3f);          // meter-scale dry and lush areas
        auto* Tufts   = Perlin(Position,.085f,3,.62f,1.4f);          // clump scale
        auto* Blades  = Perlin(Position,.55f,2,.78f,1.22f);          // blade-scale speckle
        UMaterialExpression* Color = Times(Times(Lush,Patches),Times(Tufts,Blades));
        if (TurfColor)
        {   // Real mown-turf texture, tiled every 1.5 m, tinted by the aerial color and patches.
            auto* TUV = Node.operator()<UMaterialExpressionMultiply>(); TUV->A.Connect(0,Planar); TUV->ConstB = 1.f/150.f;
            auto* Turf = Node.operator()<UMaterialExpressionTextureSample>(); Turf->Texture = TurfColor; Turf->Coordinates.Connect(0,TUV);
            Color = Times(Times(Turf,Times(Lush,Const3(1.5f,1.5f,1.5f))),Patches);
            if (TurfNormal)
            {
                auto* Nrm = Node.operator()<UMaterialExpressionTextureSample>(); Nrm->Texture = TurfNormal;
                Nrm->SamplerType = SAMPLERTYPE_Normal; Nrm->Coordinates.Connect(0,TUV);
                UMaterialEditingLibrary::ConnectMaterialProperty(Nrm,TEXT(""),MP_Normal);
            }
        }
        auto* Rough = Node.operator()<UMaterialExpressionConstant>(); Rough->R = .96f;
        UMaterialEditingLibrary::ConnectMaterialProperty(Color,TEXT(""),MP_BaseColor);
        UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness);
        // Grass grows where the aerial photo is green (not on pavement, roofs or bare ground).
        auto Channel = [&](UMaterialExpression* In,bool R,bool G,bool B) {
            auto* N = Node.operator()<UMaterialExpressionComponentMask>(); N->R = R; N->G = G; N->B = B; N->A = false; N->Input.Connect(0,In); return N; };
        auto* Greenness = Node.operator()<UMaterialExpressionSubtract>();
        auto* Other = Node.operator()<UMaterialExpressionMax>();
        Other->A.Connect(0,Channel(Aerial,true,false,false));
        Other->B.Connect(0,Channel(Aerial,false,false,true));
        Greenness->A.Connect(0,Channel(Aerial,false,true,false));
        Greenness->B.Connect(0,Other);
        auto* Boost = Node.operator()<UMaterialExpressionMultiply>(); Boost->A.Connect(0,Greenness); Boost->ConstB = 28.f;
        auto* Weight = Node.operator()<UMaterialExpressionSaturate>(); Weight->Input.Connect(0,Boost);
        auto* Output = CastChecked<UMaterialExpressionLandscapeGrassOutput>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,UMaterialExpressionLandscapeGrassOutput::StaticClass(),400,300));
        Output->GrassTypes.Reset();
        FGrassInput& Slot = Output->GrassTypes.AddDefaulted_GetRef();
        Slot.Name = TEXT("Lawn"); Slot.GrassType = Lawn; Slot.Input.Connect(0,Weight);
        Mat->PostEditChange();
        Mat->MarkPackageDirty();
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        const bool bSaved = UPackage::SavePackage(Mat->GetPackage(),Mat,*FPackageName::LongPackageNameToFilename(Path,TEXT(".uasset")),Args);
        UE_LOG(LogTemp,Display,TEXT("GroundCover %s %s"),Folder,bSaved ? TEXT("saved") : TEXT("FAILED"));
        bAll &= bSaved;
    }
    return bAll;
}

// Forest Mulch (Quixel Megascans via Fab) becomes the surface of the mulch beds.
static bool BuildMulch()
{
    const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../../assets-private/mulch"));
    TArray<UAssetImportTask*> Tasks;
    for (const TCHAR* Kind : {TEXT("BaseColor"),TEXT("Normal")})
    {
        if (LoadObject<UTexture2D>(nullptr,*FString::Printf(TEXT("/Game/Utility/Mulch/T_Mulch_%s.T_Mulch_%s"),Kind,Kind))) continue;
        auto* T = NewObject<UAssetImportTask>();
        T->Filename = Dir / FString::Printf(TEXT("mulch_%s.jpg"),Kind);
        T->DestinationPath = TEXT("/Game/Utility/Mulch");
        T->DestinationName = FString::Printf(TEXT("T_Mulch_%s"),Kind);
        T->bAutomated = true; T->bReplaceExisting = true; T->bSave = true;
        Tasks.Add(T);
    }
    if (Tasks.Num()) FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get().ImportAssetTasks(Tasks);
    auto* Color = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Utility/Mulch/T_Mulch_BaseColor.T_Mulch_BaseColor"));
    auto* Normal = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Utility/Mulch/T_Mulch_Normal.T_Mulch_Normal"));
    if (!Color || !Normal) { UE_LOG(LogTemp,Warning,TEXT("Mulch textures missing")); return false; }
    Normal->CompressionSettings = TC_Normalmap; Normal->SRGB = false; Normal->PostEditChange(); Normal->MarkPackageDirty();
    UPackage::SavePackage(Normal->GetPackage(),Normal,*FPackageName::LongPackageNameToFilename(Normal->GetPackage()->GetName(),TEXT(".uasset")),FSavePackageArgs());

    const FString Path = TEXT("/Game/Utility/Mulch/M_Mulch");
    UPackage* Package = CreatePackage(*Path);
    auto* Mat = FindObject<UMaterial>(Package,TEXT("M_Mulch"));
    if (!Mat) Mat = LoadObject<UMaterial>(nullptr,*(Path + TEXT(".M_Mulch")));
    if (Mat) UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
    else Mat = NewObject<UMaterial>(Package,TEXT("M_Mulch"),RF_Public|RF_Standalone|RF_Transactional);
    int32 Row = 0;
    auto Node = [&]<class T>() { return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat,T::StaticClass(),-1000 + (Row%5)*200,(Row++/5)*170)); };
    // The mesh maps one UV to 2 m. The scan is 1 m square, so tile it twice, and blend a
    // second, larger tiling over it so the repeat is not visible.
    auto Tiled = [&](UTexture2D* Tex,float K,bool bNormal) {
        auto* UV = Node.operator()<UMaterialExpressionTextureCoordinate>(); UV->UTiling = K; UV->VTiling = K;
        auto* S = Node.operator()<UMaterialExpressionTextureSample>(); S->Texture = Tex; S->Coordinates.Connect(0,UV);
        if (bNormal) S->SamplerType = SAMPLERTYPE_Normal;
        return S; };
    auto* A = Tiled(Color,2.f,false);
    auto* B = Tiled(Color,.47f,false);
    auto* Mix = Node.operator()<UMaterialExpressionLinearInterpolate>(); Mix->A.Connect(0,A); Mix->B.Connect(0,B); Mix->ConstAlpha = .5f;
    auto* Rough = Node.operator()<UMaterialExpressionConstant>(); Rough->R = .95f;
    UMaterialEditingLibrary::ConnectMaterialProperty(Mix,TEXT(""),MP_BaseColor);
    UMaterialEditingLibrary::ConnectMaterialProperty(Tiled(Normal,2.f,true),TEXT(""),MP_Normal);
    UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness);
    Mat->PostEditChange(); Mat->MarkPackageDirty();
    FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
    const bool bSaved = UPackage::SavePackage(Package,Mat,*FPackageName::LongPackageNameToFilename(Path,TEXT(".uasset")),Args);
    UE_LOG(LogTemp,Display,TEXT("M_Mulch %s"),bSaved ? TEXT("saved") : TEXT("FAILED"));
    return bSaved;
}

// Lists the shrub meshes the game spawns, so a packaged build includes just those.
static bool BuildCookList()
{
    const FString Path = TEXT("/Game/OpenGoffstown/CookList");
    UPackage* Package = CreatePackage(*Path);
    auto* List = FindObject<UGoffCookList>(Package,TEXT("CookList"));
    if (!List) List = LoadObject<UGoffCookList>(nullptr,*(Path + TEXT(".CookList")));
    if (!List) List = NewObject<UGoffCookList>(Package,TEXT("CookList"),RF_Public|RF_Standalone|RF_Transactional);
    List->Assets.Reset();
    for (const TCHAR* Entry : {TEXT("Shrub_A/GV_Vol7_Shrub_A_full_type1"),TEXT("Shrub_B/GV_Vol7_Shrub_B_full_type1"),
        TEXT("Shrub_C/GV_Vol7_Shrub_C_full_type1"),TEXT("Shrub_D/GV_Vol7_Shrub_D_full_type1"),
        TEXT("Shrub_E/GV_Vol7_Shrub_E_full_type1_A"),TEXT("Shrub_F/GV_Vol7_Shrub_F_full_type1_B"),
        TEXT("Shrub_G/GV_Vol7_Shrub_G_full_type1_C"),TEXT("Shrub_H/GV_Vol7_Shrub_H_full_type1_D"),
        TEXT("Shrub_I/GV_Vol7_Shrub_I_full_type1")})
    {
        const FString Name = FPaths::GetCleanFilename(Entry);
        List->Assets.Add(TSoftObjectPtr<UObject>(FSoftObjectPath(FString::Printf(TEXT("/Game/GV_FreeShrubsPack/Meshes/Shrubs/Wind/%s.%s"),Entry,*Name))));
    }
    for (const TCHAR* Variant : {TEXT("Forest_01"),TEXT("Sapling_01"),TEXT("Sapling_02")})
    {
        const FString Mesh = FString::Printf(TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_%s.SM_EuropeanBeech_%s"),Variant,Variant);
        List->Assets.Add(TSoftObjectPtr<UObject>(FSoftObjectPath(Mesh)));
    }
    List->MarkPackageDirty();
    FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
    const bool bSaved = UPackage::SavePackage(Package,List,*FPackageName::LongPackageNameToFilename(Path,TEXT(".uasset")),Args);
    UE_LOG(LogTemp,Display,TEXT("CookList %s with %d assets"),bSaved ? TEXT("saved") : TEXT("FAILED"),List->Assets.Num());
    return bSaved;
}

// Packaged builds have no editor labels, so mark the old placeholder trees with a tag the game can see.
static bool TagPlaceholderTrees()
{
    UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(TEXT("/Game/OpenGoffstown/LocalGIS/AleneTown"));
    if (!World) { UE_LOG(LogTemp,Warning,TEXT("AleneTown would not load")); return false; }
    int32 Tagged = 0, Seen = 0;
    TMap<FString,int32> Labels;
    for (TActorIterator<AActor> It(World);It;++It)
    {
        const FString Label = It->GetActorLabel();
        Labels.FindOrAdd(Label.Left(14)) += 1; ++Seen;
        if (Label.StartsWith(TEXT("Town trees ")) || Label.StartsWith(TEXT("Woodland ")))
        {
            if (!It->Tags.Contains(TEXT("PlaceholderTrees"))) { It->Tags.Add(TEXT("PlaceholderTrees")); It->MarkPackageDirty(); }
            ++Tagged;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Placeholder trees tagged: %d of %d actors"),Tagged,Seen);
    for (const auto& L : Labels) if (L.Value > 1 || L.Key.Contains(TEXT("ree"))) UE_LOG(LogTemp,Display,TEXT("  label %s x%d"),*L.Key,L.Value);
    return Tagged > 0 ? UEditorLoadingAndSavingUtils::SaveMap(World,TEXT("/Game/OpenGoffstown/LocalGIS/AleneTown")) : true;
}

// Reports how the tree meshes are set up for rendering many of them.
static void ReportTrees()
{
    for (const TCHAR* Path : {TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Pine/SM_Pine_1"),TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Aspen/SM_Columnar_Aspen_1"),TEXT("/Game/DZ_Assets/DZ_Trees/Meshes/Cork_Oak/SM_Cork_Oak_1")})
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr,*(FString(Path) + TEXT(".") + FPaths::GetBaseFilename(Path)));
        if (!Mesh) { UE_LOG(LogTemp,Display,TEXT("TREEREPORT missing %s"),Path); continue; }
        int32 Tris0 = Mesh->GetNumTriangles(0);
        UE_LOG(LogTemp,Display,TEXT("TREEREPORT %s nanite=%d lods=%d tris0=%d materials=%d collision=%d"),*Mesh->GetName(),
            Mesh->IsNaniteEnabled() ? 1 : 0,Mesh->GetNumLODs(),Tris0,Mesh->GetStaticMaterials().Num(),
            Mesh->GetBodySetup() ? Mesh->GetBodySetup()->AggGeom.GetElementCount() : -1);
    }
}

// In the editor: Goff.BuildGrass
static FAutoConsoleCommand BuildGrassCommand(TEXT("Goff.BuildGrass"),
    TEXT("Rebuild the lawn material with blade-scale detail."),
    FConsoleCommandDelegate::CreateStatic([]{ BuildGrass(); }));

int32 UAuroraMaterialCommandlet::Main(const FString& Params)
{
    if (FParse::Param(*Params,TEXT("CookListOnly"))) return BuildCookList() ? 0 : 1;
    if (FParse::Param(*Params,TEXT("ShieldOnly"))) return BuildPaintShield() ? 0 : 1;
    if (FParse::Param(*Params,TEXT("PaintOnly"))) return BuildPaintSplatter() ? 0 : 1;
    if (FParse::Param(*Params,TEXT("PolesOnly"))) return BuildPoleMaterials() ? 0 : 1;
    ReportTrees();
    const bool bAurora = BuildAurora();
    const bool bPoles = BuildPoleMaterials();
    const bool bGrass = BuildGrass() && BuildMulch();
    const bool bList = BuildCookList() && TagPlaceholderTrees();
    return bAurora && bPoles && bGrass && bList ? 0 : 1;
}
