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
    void ShowMenu(bool bPause,bool bOpenCharacter = false);
    void HideMenu();
    void OpenAtlas();
    // Full-screen town map: pan with the mouse, zoom with the wheel.
    bool bAtlas = false;
    FVector2D AtlasCenter = FVector2D::ZeroVector;
    double AtlasScale = .005;
    bool bAtlasDrag = false;
    FVector2D AtlasGrab = FVector2D::ZeroVector;
    bool bMovingMap = false;
    FVector2D MapPreview = FVector2D(1,0);
    bool IsMenuOpen() const { return Menu.IsValid() || bAtlas; }
private:
    TSharedPtr<class SWidget> Menu;
    TSharedPtr<class SVerticalBox> LanList;
    FTSTicker::FDelegateHandle LanTick;
    void FillLan();
    FString Address = TEXT("127.0.0.1:7777");
    bool bEvents = false;
    FName SelectedEvent;
    FString EventNotice;
    bool bCredits = false;
    bool bGraphics = false;
    bool bSettings = false;
    bool bKeys = false;
    bool bCharacter = false;
    int32 OutfitPreview = 0;
    UPROPERTY(Transient) TArray<TObjectPtr<class UTextureRenderTarget2D>> OutfitTargets;
    UPROPERTY(Transient) TArray<TObjectPtr<class UTexture2D>> OutfitComposites;
    TArray<TSharedPtr<struct FSlateBrush>> OutfitBrushes;
    TSharedRef<SWidget> CharacterPanel(bool bPause);
    const FSlateBrush* OutfitImage(int32 Outfit,bool bPortrait);
    // The large character view: a live model you can turn with the mouse and zoom with the wheel.
    TWeakObjectPtr<class ASkeletalMeshActor> LiveModel;
    TWeakObjectPtr<class ASceneCapture2D> LiveCamera;
    UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> LiveTarget;
    UPROPERTY(Transient) TObjectPtr<class UTexture2D> LiveImage;
    TSharedPtr<struct FSlateBrush> LiveBrush;
    int32 LiveOutfit = -1;
    FTSTicker::FDelegateHandle LiveTick;
    TWeakObjectPtr<class AStaticMeshActor> LiveBack;
    float LiveBaseYaw = 0.f;
    FLinearColor LiveBackdrop = FLinearColor(.003f,.030f,.060f,1.f);
    float LiveYaw = -20.f, LiveDistance = 285.f, LiveExposure = 0.f;
    const FSlateBrush* LivePreview(int32 Outfit);
    void LiveRender();
    void LiveTurn(float Degrees);
    void LiveZoom(float Wheel);
    void LiveClear();
    void ClearOutfitImages();
    void EquipOutfit();
    void Rebuild(bool bPause);
    void Play();
    void Host();
    void Join();
    void Leave();
    APlayerController* LocalPC() const;
};
