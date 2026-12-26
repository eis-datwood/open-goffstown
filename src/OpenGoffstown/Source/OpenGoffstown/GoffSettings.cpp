#include "GoffSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"

namespace GoffSettings
{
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
                {TEXT("InvertLook"),TEXT("Flip mouse Y"),EKeys::Y}, {TEXT("Skin"),TEXT("Change outfit"),EKeys::K},
                {TEXT("Leave"),TEXT("Leave car"),EKeys::F},        {TEXT("Lights"),TEXT("Car lights"),EKeys::H},
                {TEXT("Flip"),TEXT("Flip car upright"),EKeys::R},  {TEXT("Home"),TEXT("Return car home"),EKeys::T}};
            return Table[(int32)A];
        }
        TArray<FKey>& Keys()
        {
            static TArray<FKey> Value;
            if (Value.Num() == 0) for (int32 I=0;I<(int32)EBind::Count;++I) Value.Add(Entry((EBind)I).Default);
            return Value;
        }
        FString File() { return FPaths::ProjectSavedDir() / TEXT("Goff/settings.ini"); }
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
        Config.Read(File());
        Config.GetBool(TEXT("Controls"),TEXT("InvertLook"),bInvertLook);
        Config.GetBool(TEXT("Controls"),TEXT("AlwaysRun"),bAlwaysRun);
        for (int32 I=0;I<(int32)EBind::Count;++I)
        {
            FString Name;
            if (Config.GetString(TEXT("Keys"),Entry((EBind)I).Id,Name) && FKey(*Name).IsValid()) Keys()[I] = FKey(*Name);
        }
    }

    void Save()
    {
        FConfigFile Config;
        Config.SetString(TEXT("Controls"),TEXT("InvertLook"),bInvertLook ? TEXT("True") : TEXT("False"));
        Config.SetString(TEXT("Controls"),TEXT("AlwaysRun"),bAlwaysRun ? TEXT("True") : TEXT("False"));
        for (int32 I=0;I<(int32)EBind::Count;++I) Config.SetString(TEXT("Keys"),Entry((EBind)I).Id,*Keys()[I].ToString());
        Config.Write(File());
    }
}
