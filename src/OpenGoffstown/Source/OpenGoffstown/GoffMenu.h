#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GoffMenu.generated.h"

// Owns the main and pause menus (Slate), which survive level changes.
UCLASS()
class UGoffGameInstance : public UGameInstance
{
    GENERATED_BODY()
public:
    // True once the player picked Play, Host or Join, so later levels skip the main menu.
    virtual void Init() override;
    bool bStarted = false;
    void ShowMenu(bool bPause);
    void HideMenu();
    bool IsMenuOpen() const { return Menu.IsValid(); }
private:
    TSharedPtr<class SWidget> Menu;
    TSharedPtr<class SVerticalBox> LanList;
    FTSTicker::FDelegateHandle LanTick;
    void FillLan();
    FString Address = TEXT("127.0.0.1:7777");
    bool bCredits = false;
    bool bGraphics = false;
    bool bSettings = false;
    bool bKeys = false;
    void Rebuild(bool bPause);
    void Play();
    void Host();
    void Join();
    void Leave();
    APlayerController* LocalPC() const;
};
