#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

// Player preferences, stored outside the game installation.
namespace GoffSettings
{
    extern bool bInvertLook;   // true: moving the mouse up looks down
    extern bool bAlwaysRun;    // true: run by default, Shift walks
    extern FString OutfitId;
    extern FVector2D MapPosition;
    inline float MapSize(float Height) { return FMath::Clamp(Height*.22f,136.f,260.f); }
    inline float StepFollowZoom(float Distance,int32 Step,bool bVehicle)
    {
        return bVehicle ? FMath::Clamp(Distance + 75.f*Step,450.f,950.f)
            : FMath::Clamp(Distance + 35.f*Step,180.f,460.f);
    }

    // Actions whose key the player can change.
    enum class EBind : uint8 { Forward, Back, Left, Right, Run, Crouch, Jump, Primary, Use, View, InvertLook, Skin, Leave, Lights, Flip, Home, Players, PlayersPad, Drop, DropPad, Map, Count };
    FKey Key(EBind Action);
    FText Label(EBind Action);
    // Binds a key. If another action already has it, the two swap keys.
    void SetKey(EBind Action,FKey NewKey);
    void ResetKeys();
    struct FGraphics
    {
        int32 Distance = 3, Detail = 3, Shadows = 3, Textures = 3, Foliage = 3;
        int32 Effects = 3, Lighting = 3, AntiAliasing = 3;
        int32 Scale = 100, FrameLimit = 0, VSync = 0;
        int32 DrawDistance = 0;   // metres, 0 = unlimited
        bool operator==(const FGraphics&) const = default;
    };
    FGraphics Preset(int32 Level);
    const FGraphics& Graphics();
    const FGraphics& CustomGraphics();
    int32 PresetIndex(const FGraphics& Values);
    int32 TreeDistance();
    // Draw distance slider: 100 m to 1500 m in 50 m steps, then Unlimited.
    constexpr int32 DrawSteps = 29;
    inline int32 DrawStepToMeters(int32 Step) { return Step >= DrawSteps ? 0 : 100 + 50*FMath::Max(Step,0); }
    inline int32 DrawMetersToStep(int32 Meters) { return Meters <= 0 ? DrawSteps : FMath::Clamp((Meters-100)/50,0,DrawSteps-1); }
    // Cull houses and props in a streamed tile beyond the draw distance.
    void ApplyDrawDistance(ULevel* Level);
    void ApplyGraphics(UWorld* World, const FGraphics& Options);
    void Load();
    bool Save();
    extern FString PreferredName;
}
