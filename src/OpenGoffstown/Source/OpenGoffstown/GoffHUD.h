#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GoffHUD.generated.h"

UCLASS()
class AGoffController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    TArray<TPair<double,FString>> Messages;
    bool IsTyping() const { return ChatBox.IsValid(); }
    bool ShowingPlayers() const { return bShowPlayers; }
private:
    bool bShowPlayers = false;
    bool bBackgroundBudget = false;
    void BackgroundBudget(bool Enable);
    void BeginChat();
    void BeginSlash();   // opens the chat box with a slash typed, ready for a command
    TArray<FString> ChatHistory;   // what this player has sent, oldest first
    int32 HistoryAt = 0;
    FString HistoryDraft;
    void CloseChat();
    TSharedPtr<class SWidget> ChatBox;
    TWeakPtr<class SEditableTextBox> ChatInput;
    FString Completion;
    FText ChatHint;
    void UpdateHint(const FText& Text);
    double NextChat = 0;
    UFUNCTION(Server,Reliable) void ServerChat(const FString& Body);
    UFUNCTION(Client,Reliable) void ClientChat(const FString& Line);
public:
    void Say(const FString& Line) { ClientChat(Line); }
};

// Hotbar, crosshair and the label for whatever the crosshair is on.
UCLASS()
class AGoffHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    void DrawScope(int32 Power);
    UPROPERTY(Transient) TObjectPtr<UTexture2D> ScopeMask;
    void DrawNameTags();
    void DrawEventScoreboard();
    void DrawMapAndChat();
    void DrawPlayerList();
    UPROPERTY(Transient) TMap<FIntPoint,TObjectPtr<UTexture2D>> TownSheets;
};
