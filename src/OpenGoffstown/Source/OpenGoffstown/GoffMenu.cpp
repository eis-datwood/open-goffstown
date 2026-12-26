#include "GoffMenu.h"
#include "GoffNet.h"
#include "GoffSettings.h"
#include "GoffLan.h"
#include "Containers/Ticker.h"
#include "Exploration.h"
#include "GoffCar.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SCompoundWidget.h"
#include "Framework/Application/SlateApplication.h"

static void RefreshAllControls(APlayerController* PC)
{
    if (!PC) return;
    if (auto* W = Cast<AWalker>(PC->GetPawn())) W->RefreshControls();
    else if (auto* C = Cast<AGoffCar>(PC->GetPawn())) C->RefreshControls();
}

// A button that shows a key; click it, then press the new key (Esc cancels).
class SKeyCapture : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKeyCapture) {}
        SLATE_ARGUMENT(GoffSettings::EBind,Action)
        SLATE_EVENT(FSimpleDelegate,OnChanged)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Action = Args._Action; Changed = Args._OnChanged;
        ChildSlot[ SNew(SBorder).Padding(FMargin(8,4)).BorderBackgroundColor(FLinearColor(.2f,.2f,.2f,1))
            [ SNew(STextBlock).Text_Lambda([this]{ return bWaiting ? FText::FromString(TEXT("press a key...")) : GoffSettings::Key(Action).GetDisplayName(); }) ] ];
    }
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnMouseButtonDown(const FGeometry& Geo,const FPointerEvent& Event) override
    {
        if (!bWaiting) { bWaiting = true; return FReply::Handled().SetUserFocus(AsShared(),EFocusCause::Mouse); }
        Bind(Event.GetEffectingButton());
        return FReply::Handled();
    }
    virtual FReply OnKeyDown(const FGeometry& Geo,const FKeyEvent& Event) override
    {
        if (!bWaiting) return FReply::Unhandled();
        if (Event.GetKey() != EKeys::Escape) Bind(Event.GetKey()); else bWaiting = false;
        return FReply::Handled();
    }
    virtual void OnFocusLost(const FFocusEvent& Event) override { bWaiting = false; }
private:
    void Bind(FKey Key) { bWaiting = false; GoffSettings::SetKey(Action,Key); GoffSettings::Save(); Changed.ExecuteIfBound(); }
    GoffSettings::EBind Action = GoffSettings::EBind::Forward;
    FSimpleDelegate Changed;
    bool bWaiting = false;
};
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

static const TCHAR* TownMap = TEXT("/Game/OpenGoffstown/LocalGIS/AleneTown");

static const TCHAR* CreditsText = TEXT(
    "Open Goffstown\n\n"
    "Map data: Town of Goffstown GIS and NH GIS.\n\n"
    "Wood Utility Poles by Eleanie (CC-BY 4.0).\n"
    "025_Grass turf texture by NoblesseOblige-No.1 (CC-BY 4.0).\n"
    "Free Shrubs Pack (Ultra Realistic Wind) by Greenleaf Vision.\n"
    "temperate Vegetation: optimized Grass Library (Project Nature).\n"
    "DZ Sample Trees by DZ Studios.\n"
    "Vehicles and characters: Epic Games sample content.\n");

APlayerController* UGoffGameInstance::LocalPC() const
{
    return GetFirstLocalPlayerController();
}

void UGoffGameInstance::ShowMenu(bool bPause)
{
    bCredits = false;
    bSettings = false;
    bKeys = false;
    GoffSettings::Load();
    Rebuild(bPause);
}

void UGoffGameInstance::HideMenu()
{
    FTSTicker::GetCoreTicker().RemoveTicker(LanTick);
    LanTick.Reset();
    LanList.Reset();
    GoffLan::StopListening();
    if (Menu.IsValid() && GetGameViewportClient()) GetGameViewportClient()->RemoveViewportWidgetContent(Menu.ToSharedRef());
    Menu.Reset();
    if (APlayerController* PC = LocalPC())
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
}

void UGoffGameInstance::Play() { bStarted = true; HideMenu(); }

void UGoffGameInstance::Host()
{
    bStarted = true;
    HideMenu();
    UGameplayStatics::OpenLevel(GetWorld(),FName(TownMap),true,TEXT("listen"));
}

void UGoffGameInstance::Join()
{
    bStarted = true;
    HideMenu();
    if (APlayerController* PC = LocalPC()) PC->ClientTravel(Address,TRAVEL_Absolute);
}

void UGoffGameInstance::Leave()
{
    bStarted = false;   // back to the main menu on the freshly loaded town
    HideMenu();
    UGameplayStatics::OpenLevel(GetWorld(),FName(TownMap));
}

void UGoffGameInstance::FillLan()
{
    if (!LanList.IsValid()) return;
    LanList->ClearChildren();
    const TArray<GoffLan::FServer> Found = GoffLan::Servers();
    if (Found.Num() == 0)
        LanList->AddSlot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(TEXT("Searching... (none found yet)"))) ];
    for (const GoffLan::FServer& S : Found)
    {
        const bool bSame = S.Version == GoffVersion();
        const FString Text = FString::Printf(TEXT("%s  (%d/%d)  %s"),*S.Name,S.Players,S.Max,bSame ? TEXT("") : *FString::Printf(TEXT("needs version %s"),*S.Version));
        const FString Target = FString::Printf(TEXT("%s:%d"),*S.Host,S.Port);
        LanList->AddSlot().AutoHeight().Padding(0,2)
            [ SNew(SButton).HAlign(HAlign_Left).IsEnabled(bSame).ContentPadding(FMargin(8,4))
                .OnClicked_Lambda([this,Target]{ Address = Target; Join(); return FReply::Handled(); })
                [ SNew(STextBlock).Text(FText::FromString(Text)) ] ];
    }
}

void UGoffGameInstance::Rebuild(bool bPause)
{
    if (!GetGameViewportClient()) return;
    if (Menu.IsValid()) GetGameViewportClient()->RemoveViewportWidgetContent(Menu.ToSharedRef());

    auto Label = [](const TCHAR* Text,int32 Size = 18) { return SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Bold",Size)); };
    auto Button = [this](const TCHAR* Text,TFunction<void()> Click)
    {
        return SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(10,6))
            .OnClicked_Lambda([Click]{ Click(); return FReply::Handled(); })
            [ SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular",18)) ];
    };

    TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
    Box->AddSlot().AutoHeight().Padding(0,0,0,4).HAlign(HAlign_Center)[ Label(TEXT("OPEN GOFFSTOWN"),34) ];
    Box->AddSlot().AutoHeight().Padding(0,0,0,18).HAlign(HAlign_Center)
        [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("version %s"),*GoffVersion()))) ];
    if (bKeys)
    {
        TSharedRef<SScrollBox> List = SNew(SScrollBox);
        for (int32 I=0;I<(int32)GoffSettings::EBind::Count;++I)
        {
            const auto Action = (GoffSettings::EBind)I;
            List->AddSlot().Padding(0,2)
                [ SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ SNew(STextBlock).Text(GoffSettings::Label(Action)) ]
                    + SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(150)[ SNew(SKeyCapture).Action(Action).OnChanged(FSimpleDelegate::CreateLambda([this]{
                        RefreshAllControls(LocalPC());
                    })) ] ] ];
        }
        Box->AddSlot().MaxHeight(340).Padding(0,0,0,8)[ List ];
        Box->AddSlot().AutoHeight().Padding(0,2)[ SNew(STextBlock).Text(FText::FromString(TEXT("Click a key, then press the new one. Esc cancels. Esc opens the menu; 1-6 pick items; the wheel cycles."))).AutoWrapText(true) ];
        Box->AddSlot().AutoHeight().Padding(0,6)[ Button(TEXT("Reset to defaults"),[this,bPause]{ GoffSettings::ResetKeys(); GoffSettings::Save(); RefreshAllControls(LocalPC()); Rebuild(bPause); }) ];
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Back"),[this,bPause]{ bKeys = false; Rebuild(bPause); }) ];
    }
    else if (bSettings)
    {
        auto Toggle = [this](const TCHAR* Text,bool& Value)
        {
            return SNew(SCheckBox).IsChecked_Lambda([&Value]{ return Value ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                .OnCheckStateChanged_Lambda([this,&Value](ECheckBoxState S)
                {
                    Value = S == ECheckBoxState::Checked;
                    GoffSettings::Save();
                    if (auto* Me = Cast<AWalker>(LocalPC() ? LocalPC()->GetPawn() : nullptr)) Me->ApplyRunSetting();
                })
                [ SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular",16)) ];
        };
        Box->AddSlot().AutoHeight().Padding(0,4)[ Toggle(TEXT("Invert mouse Y (moving up looks down)"),GoffSettings::bInvertLook) ];
        Box->AddSlot().AutoHeight().Padding(0,4)[ Toggle(TEXT("Run by default (hold Shift to walk)"),GoffSettings::bAlwaysRun) ];
        Box->AddSlot().AutoHeight().Padding(0,10,0,0)[ Button(TEXT("Change keys..."),[this,bPause]{ bKeys = true; Rebuild(bPause); }) ];
        Box->AddSlot().AutoHeight().Padding(0,10,0,0)[ Button(TEXT("Back"),[this,bPause]{ bSettings = false; Rebuild(bPause); }) ];
    }
    else if (bCredits)
    {
        Box->AddSlot().MaxHeight(320).Padding(0,0,0,12)[ SNew(SScrollBox) + SScrollBox::Slot()[ SNew(STextBlock).Text(FText::FromString(CreditsText)).AutoWrapText(true) ] ];
        Box->AddSlot().AutoHeight()[ Button(TEXT("Back"),[this,bPause]{ bCredits = false; Rebuild(bPause); }) ];
    }
    else
    {
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(bPause ? TEXT("Resume") : TEXT("Play (solo)"),[this]{ Play(); }) ];
        if (!bPause)
            Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Host a game (LAN)"),[this]{ Host(); }) ];
        Box->AddSlot().AutoHeight().Padding(0,10,0,2)[ Label(TEXT("Games on your network"),14) ];
        LanList = SNew(SVerticalBox);
        Box->AddSlot().AutoHeight().Padding(0,2)[ LanList.ToSharedRef() ];
        Box->AddSlot().AutoHeight().Padding(0,10,0,2)[ Label(TEXT("Or join by address (ip:port)"),14) ];
        Box->AddSlot().AutoHeight().Padding(0,2)
            [ SNew(SEditableTextBox).Text(FText::FromString(Address))
                .OnTextChanged_Lambda([this](const FText& T){ Address = T.ToString(); }) ];
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Join"),[this]{ Join(); }) ];
        Box->AddSlot().AutoHeight().Padding(0,10,0,3)[ Button(TEXT("Settings"),[this,bPause]{ bSettings = true; Rebuild(bPause); }) ];
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Credits"),[this,bPause]{ bCredits = true; Rebuild(bPause); }) ];
        if (bPause) Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Leave to main menu"),[this]{ Leave(); }) ];
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Quit"),[]{ FPlatformMisc::RequestExit(false); }) ];
    }

    Menu = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [ SNew(SBorder).Padding(30).BorderBackgroundColor(FLinearColor(0,0,0,.82f))
            [ SNew(SBox).WidthOverride(380)[ Box ] ] ];
    GetGameViewportClient()->AddViewportWidgetContent(Menu.ToSharedRef(),100);
    FTSTicker::GetCoreTicker().RemoveTicker(LanTick);
    LanTick.Reset();
    if (LanList.IsValid())
    {
        GoffLan::StartListening();
        FillLan();
        LanTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this](float){ FillLan(); return true; }),1.f);
    }
    if (APlayerController* PC = LocalPC())
    {
        PC->SetInputMode(FInputModeUIOnly());
        PC->bShowMouseCursor = true;
    }
}
