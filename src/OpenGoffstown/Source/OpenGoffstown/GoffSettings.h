#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

// Player preferences, saved to Saved/Goff/settings.ini.
namespace GoffSettings
{
    extern bool bInvertLook;   // true: moving the mouse up looks down
    extern bool bAlwaysRun;    // true: run by default, Shift walks

    // Actions whose key the player can change.
    enum class EBind : uint8 { Forward, Back, Left, Right, Run, Crouch, Jump, Primary, Use, View, InvertLook, Skin, Leave, Lights, Flip, Home, Count };
    FKey Key(EBind Action);
    FText Label(EBind Action);
    // Binds a key. If another action already has it, the two swap keys.
    void SetKey(EBind Action,FKey NewKey);
    void ResetKeys();
    void Load();
    void Save();
}
