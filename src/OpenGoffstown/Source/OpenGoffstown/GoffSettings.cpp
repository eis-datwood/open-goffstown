#include "GoffSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/IConsoleManager.h"
#include "Scalability.h"
#include "MapFeatures.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Components/MeshComponent.h"

namespace GoffSettings
{
    FVector2D MapPosition(1,0);
    FString PreferredName;
    FString OutfitId = TEXT("manny-classic");
    bool bInvertLook = false;
    bool bAlwaysRun = true;

    namespace
    {
        struct FEntry { const TCHAR* Id; const TCHAR* Label; FKey Default; };
        const FEntry& Entry(EBind A)
        {
            static const FEntry Table[] = {
                {TEXT("Forward"),TEXT("Move forward"),EKeys::W},   {TEXT("Back"),TEXT("Move back"),EKeys::S},
                {TEXT("Left"),TEXT("Move left"),EKeys::A},         {TEXT("Right"),TEXT("Move right"),EKeys::D},
                {TEXT("Run"),TEXT("Run / walk (Shift)"),EKeys::LeftShift}, {TEXT("Crouch"),TEXT("Crouch"),EKeys::LeftControl},
                {TEXT("Jump"),TEXT("Jump / handbrake"),EKeys::SpaceBar},  {TEXT("Primary"),TEXT("Use held item"),EKeys::LeftMouseButton},
                {TEXT("Use"),TEXT("Interact / get in car"),EKeys::RightMouseButton}, {TEXT("View"),TEXT("First / third person"),EKeys::V},
                {TEXT("InvertLook"),TEXT("Flip mouse Y"),EKeys::Y}, {TEXT("Skin"),TEXT("Character screen"),EKeys::K},
                {TEXT("Leave"),TEXT("Leave car"),EKeys::F},        {TEXT("Lights"),TEXT("Car lights"),EKeys::H},
                {TEXT("Flip"),TEXT("Flip car upright"),EKeys::R},  {TEXT("Home"),TEXT("Return car home"),EKeys::T},
                {TEXT("Players"),TEXT("Player list (hold)"),EKeys::Tab},
                {TEXT("PlayersPad"),TEXT("Player list, controller (hold)"),EKeys::Gamepad_Special_Left},
                {TEXT("Drop"),TEXT("Drop held item"),EKeys::E},
                {TEXT("DropPad"),TEXT("Drop held item, controller"),EKeys::Gamepad_RightThumbstick},
                {TEXT("Map"),TEXT("Town map"),EKeys::M}};
            return Table[(int32)A];
        }
        TArray<FKey>& Keys()
        {
            static TArray<FKey> Value;
            if (Value.Num() == 0) for (int32 I=0;I<(int32)EBind::Count;++I) Value.Add(Entry((EBind)I).Default);
            return Value;
        }
        FString File()
        {
#if !UE_BUILD_SHIPPING
            FString TestFile;
            if (FParse::Value(FCommandLine::Get(),TEXT("GoffPreferences="),TestFile)
                && !FPaths::IsRelative(TestFile)) return TestFile;
#endif
            return FPaths::Combine(FPlatformProcess::UserSettingsDir(),TEXT("OpenGoffstown/Preferences/settings.ini"));
        }

        FGraphics Current, Custom;
        bool bHaveCustom = false;
        struct FOption { const TCHAR* Name; int32 FGraphics::* Field; int32 Min, Max; };
        const FOption Options[] = {
            {TEXT("Distance"),&FGraphics::Distance,0,3}, {TEXT("Detail"),&FGraphics::Detail,0,3},
            {TEXT("Shadows"),&FGraphics::Shadows,0,3}, {TEXT("Textures"),&FGraphics::Textures,0,3},
            {TEXT("Foliage"),&FGraphics::Foliage,0,3}, {TEXT("Effects"),&FGraphics::Effects,0,3},
            {TEXT("Lighting"),&FGraphics::Lighting,0,3}, {TEXT("AntiAliasing"),&FGraphics::AntiAliasing,0,3},
            {TEXT("Scale"),&FGraphics::Scale,50,100}, {TEXT("FrameLimit"),&FGraphics::FrameLimit,0,240},
            {TEXT("VSync"),&FGraphics::VSync,0,1}, {TEXT("DrawDistance"),&FGraphics::DrawDistance,0,5000}
        };
    }

    FGraphics Preset(int32 Level)
    {
        const int32 Q = FMath::Clamp(Level,0,3);
        const int32 Scale[] = {60,75,90,100};
        const int32 Draw[] = {300,600,1200,0};
        return {Q,Q,Q,Q,Q,Q,Q,Q,Scale[Q],Q==0 ? 30 : 0,0,Draw[Q]};
    }

    const FGraphics& Graphics() { return Current; }

    const FGraphics& CustomGraphics() { return bHaveCustom ? Custom : Current; }

    int32 PresetIndex(const FGraphics& Values)
    {
        for (int32 I=0; I<4; ++I)
            if (Values==Preset(I)) return I;
        return 4;
    }

    int32 TreeDistance()
    {
        return Current.DrawDistance*100;
    }

    void ApplyDrawDistance(ULevel* Level)
    {
        if (!Level) return;
        const float Limit = float(TreeDistance());
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor || Actor->IsA<ALandscapeProxy>()) continue;
            TInlineComponentArray<UMeshComponent*> Meshes(Actor);
            for (UMeshComponent* Mesh : Meshes)
            {
                // Huge pieces such as the ground sheet must stay, or gaps show at the horizon.
                const bool bBig = Limit > 0 && Mesh->Bounds.SphereRadius*2.f > Limit*.5f;
                const float Value = bBig ? 0.f : Limit;
                if (Mesh->LDMaxDrawDistance == Value) continue;
                Mesh->LDMaxDrawDistance = Value;
                Mesh->CachedMaxDrawDistance = Value;
                Mesh->MarkRenderStateDirty();
            }
        }
    }

    void ApplyGraphics(UWorld* World, const FGraphics& Settings)
    {
        Current = Settings;
        for (const auto& O : Options)
            Current.*O.Field = FMath::Clamp(Current.*O.Field,O.Min,O.Max);
        if (PresetIndex(Current)==4) { Custom = Current; bHaveCustom=true; }
        auto Quality = Scalability::GetQualityLevels();
        const int32 Draw = Current.DrawDistance;
        Current.Distance = Draw==0 ? 3 : Draw<=300 ? 0 : Draw<=600 ? 1 : Draw<=1200 ? 2 : 3;
        Quality.ViewDistanceQuality = Current.Distance;
        Quality.LandscapeQuality = Quality.ShadingQuality = Current.Detail;
        Quality.ShadowQuality = Current.Shadows;
        Quality.TextureQuality = Current.Textures;
        Quality.FoliageQuality = Current.Foliage;
        Quality.PostProcessQuality = Quality.EffectsQuality = Current.Effects;
        Quality.GlobalIlluminationQuality = Quality.ReflectionQuality = Current.Lighting;
        Quality.AntiAliasingQuality = Current.AntiAliasing;
        Quality.ResolutionQuality = Current.Scale;
        Scalability::SetQualityLevels(Quality);
        auto& Console = IConsoleManager::Get();
        if (auto* Var = Console.FindConsoleVariable(TEXT("t.MaxFPS")))
            Var->Set(float(Current.FrameLimit),ECVF_SetByGameSetting);
        if (auto* Var = Console.FindConsoleVariable(TEXT("r.VSync")))
            Var->Set(Current.VSync,ECVF_SetByGameSetting);
        if (World)
        {
            for (TActorIterator<AForest> Forest(World);Forest;++Forest) Forest->RefreshDrawDistance();
            for (ULevel* Level : World->GetLevels())
                if (Level != World->PersistentLevel) ApplyDrawDistance(Level);
        }
        UE_LOG(LogTemp,Display,TEXT("Graphics applied: scale %d, draw %d cm, shadows %d, cap %d"),
            Current.Scale,TreeDistance(),Current.Shadows,Current.FrameLimit);
    }

    FKey Key(EBind A) { return Keys()[(int32)A]; }
    FText Label(EBind A) { return FText::FromString(Entry(A).Label); }

    void SetKey(EBind A,FKey NewKey)
    {
        for (int32 I=0;I<(int32)EBind::Count;++I)
            if (I != (int32)A && Keys()[I] == NewKey) { Keys()[I] = Keys()[(int32)A]; break; }
        Keys()[(int32)A] = NewKey;
    }

    void ResetKeys() { Keys().Reset(); Keys(); }

    void Load()
    {
        FConfigFile Config;
        const FString Legacy = FPaths::ProjectSavedDir() / TEXT("Goff/settings.ini");
        const bool Migrate = !IFileManager::Get().FileExists(*File()) && IFileManager::Get().FileExists(*Legacy);
        Config.Read(Migrate ? Legacy : File());
        for (const auto& O : Options)
        {
            int32 Value;
            if (Config.GetInt(TEXT("Graphics"),O.Name,Value))
                Current.*O.Field = FMath::Clamp(Value,O.Min,O.Max);
        }
        // Older files only have the four step distance. Map it to the matching metres.
        int32 Unused;
        if (!Config.GetInt(TEXT("Graphics"),TEXT("DrawDistance"),Unused))
        {
            const int32 Draw[] = {300,600,1200,0};
            Current.DrawDistance = Draw[FMath::Clamp(Current.Distance,0,3)];
        }
        for (const auto& O : Options)
        {
            int32 Value;
            if (Config.GetInt(TEXT("Custom"),O.Name,Value))
            {
                Custom.*O.Field = FMath::Clamp(Value,O.Min,O.Max);
                bHaveCustom = true;
            }
        }
        Config.GetBool(TEXT("Controls"),TEXT("InvertLook"),bInvertLook);
        Config.GetBool(TEXT("Controls"),TEXT("AlwaysRun"),bAlwaysRun);
        int32 X=10000, Y=0;
        Config.GetInt(TEXT("HUD"),TEXT("MapX"),X);
        Config.GetInt(TEXT("HUD"),TEXT("MapY"),Y);
        MapPosition=FVector2D(FMath::Clamp(X,0,10000),FMath::Clamp(Y,0,10000))/10000.;
        PreferredName.Reset();
        Config.GetString(TEXT("Player"),TEXT("PreferredName"),PreferredName);
        Config.GetString(TEXT("Character"),TEXT("Outfit"),OutfitId);
        for (int32 I=0;I<(int32)EBind::Count;++I)
        {
            FString Name;
            if (Config.GetString(TEXT("Keys"),Entry((EBind)I).Id,Name) && FKey(*Name).IsValid()) Keys()[I] = FKey(*Name);
        }
        if (Migrate) Save();
    }

    bool Save()
    {
        FConfigFile Config;
        Config.SetString(TEXT("HUD"),TEXT("MapX"),*FString::FromInt(FMath::RoundToInt(MapPosition.X*10000)));
        Config.SetString(TEXT("HUD"),TEXT("MapY"),*FString::FromInt(FMath::RoundToInt(MapPosition.Y*10000)));
        Config.SetString(TEXT("Player"),TEXT("PreferredName"),*PreferredName);
        Config.SetString(TEXT("Character"),TEXT("Outfit"),*OutfitId);
        Config.SetString(TEXT("Controls"),TEXT("InvertLook"),bInvertLook ? TEXT("True") : TEXT("False"));
        Config.SetString(TEXT("Controls"),TEXT("AlwaysRun"),bAlwaysRun ? TEXT("True") : TEXT("False"));
        for (int32 I=0;I<(int32)EBind::Count;++I) Config.SetString(TEXT("Keys"),Entry((EBind)I).Id,*Keys()[I].ToString());
        for (const auto& O : Options)
        {
            Config.SetString(TEXT("Graphics"),O.Name,*FString::FromInt(Current.*O.Field));
            if (bHaveCustom) Config.SetString(TEXT("Custom"),O.Name,*FString::FromInt(Custom.*O.Field));
        }
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(File()),true);
        if (Config.Write(File())) return true;
        UE_LOG(LogTemp,Warning,TEXT("Could not save player preferences"));
        return false;
    }
}
