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
#if WITH_EDITOR
    void CheckTravel(int32 Step=0);
    void TestGoTo(const FString& Where) { ServerChat(TEXT("/tp ")+Where); }   // performance checks
    void CheckSupplies();
#endif
    TOptional<FVector> TravelSource;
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
    TArray<FString> CommandChoices;
    int32 Choice = -1;
    void TravelHints(const FString& Query,TArray<FString>& Choices);
    FString ChoiceCommand,ChoiceUsage;
    void ShowChoices();
    void SupplyCommand(const FString& Command,const FString& Query,bool Execute);
    void RequestTravel(const FString& Query);
    void PollTravel();
    FTimerHandle TravelTimer;
    double TravelDeadline = 0;
    int32 TravelId = 0;
    bool bTravelReady = false;
    TWeakObjectPtr<AGoffController> RequestedBy;
    TWeakObjectPtr<class AWalker> Traveler;
    FString TravelName;
    double TravelYaw = 0;
    UFUNCTION(Client,Reliable) void ClientLoadTravel(FVector At,int32 Id);
    UFUNCTION(Server,Reliable) void ServerTravelReady(int32 Id);
    UFUNCTION(Client,Reliable) void ClientEndTravel();
    FText ChatHint;
    void UpdateHint(const FText& Text);
    double NextChat = 0;
    UFUNCTION(Server,Reliable) void ServerChat(const FString& Body);
    UFUNCTION(Client,Reliable) void ClientChat(const FString& Line);
    UFUNCTION(Client,Reliable) void ClientCopy(const FString& Text);   // puts text on this machine's clipboard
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
    bool DrawAtlas();
    void DrawSheets(FVector2D Screen,FVector2D Size,FVector2D Origin,double Scale);
    void DrawPlayerList();
    UPROPERTY(Transient) TMap<FIntPoint,TObjectPtr<UTexture2D>> TownSheets;
    int32 SheetRes = 504;
};
