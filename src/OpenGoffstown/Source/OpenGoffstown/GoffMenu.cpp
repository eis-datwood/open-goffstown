#include "GoffMenu.h"
#include "GoffEvents.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GoffNet.h"
#include "GoffSettings.h"
#include "GoffLan.h"
#include "Containers/Ticker.h"
#include "Exploration.h"
#include "GoffCar.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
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
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Animation/SkeletalMeshActor.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "Components/SceneCaptureComponent2D.h"

class SGoffMenuSurface : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SGoffMenuSurface) {}
        SLATE_DEFAULT_SLOT(FArguments, Content)
        SLATE_EVENT(FSimpleDelegate, OnDismiss)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Dismiss = Args._OnDismiss;
        ChildSlot[Args._Content.Widget];
    }
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override
    {
        // Escape, or Start / B on a controller. D-pad and A move and press the focused button.
        const FKey Key = Event.GetKey();
        if (Key != EKeys::Escape && Key != EKeys::Gamepad_Special_Right && Key != EKeys::Gamepad_FaceButton_Right) return FReply::Unhandled();
        if (!Event.IsRepeat()) Dismiss.ExecuteIfBound();
        return FReply::Handled();
    }
private:
    FSimpleDelegate Dismiss;
};

static const TCHAR* TownMap = TEXT("/Game/OpenGoffstown/LocalGIS/AleneTown");

static const TCHAR* CreditsText = TEXT(
    "Open Goffstown\n\n"
    "Map data: Town of Goffstown GIS and NH GIS.\n\n"
    "Motorcycle (Face Layers Blender Add-on 3d Model) by Split Studios (Fab, CC BY). Split into body and wheels. creativecommons.org/licenses/by/4.0/\n"
    "False Bear by Cherryvania (Fab, CC BY). Walk animation added. creativecommons.org/licenses/by/4.0/\n"
    "Metal Ladder by Quixel Megascans (Fab).\n"
    "Classic M4 by SpatialNeglect (Fab, CC BY). Combined mesh and adapted materials. creativecommons.org/licenses/by/4.0/\n"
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

void UGoffGameInstance::Init()
{
    Super::Init();
    if (!IsRunningDedicatedServer() && !GoffNet::IsHeadlessHost() && !IsRunningCommandlet())
    {
        GoffSettings::Load();
        GoffSettings::ApplyGraphics(nullptr,GoffSettings::Graphics());
    }
}

void UGoffGameInstance::ShowMenu(bool bPause,bool bOpenCharacter)
{
    bEvents = false;
    EventNotice.Reset();
    bCredits = false;
    bGraphics = false;
    bSettings = false;
    bKeys = false;
    bCharacter = bOpenCharacter;
    GoffSettings::Load();
    OutfitPreview = AWalker::PreferredOutfit();
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(),TEXT("CharacterPreviewCheck")))
    {
        bGraphics = FParse::Param(FCommandLine::Get(),TEXT("GraphicsEscapeCheck"));
        bCharacter = !bGraphics;
        FString TestFile;
        if (FParse::Value(FCommandLine::Get(),TEXT("GoffPreferences="),TestFile) && !FPaths::IsRelative(TestFile)
            && (FParse::Param(FCommandLine::Get(),TEXT("EquipWorkshop")) || FParse::Param(FCommandLine::Get(),TEXT("EquipPeels"))))
        {
            OutfitPreview = AWalker::OutfitIndex(FParse::Param(FCommandLine::Get(),TEXT("EquipPeels")) ? TEXT("peels") : TEXT("workshop"));
            EquipOutfit();
        }
        if (auto* PC = LocalPC())
        {
            FTimerHandle Capture;
            GetWorld()->GetTimerManager().SetTimer(Capture,FTimerDelegate::CreateWeakLambda(PC,[PC]{ PC->ConsoleCommand(TEXT("Shot ShowUI")); }),3.f,false);
            if (FParse::Param(FCommandLine::Get(),TEXT("VerifyEscape")))
            {
                FTimerHandle Escape;
                GetWorld()->GetTimerManager().SetTimer(Escape,FTimerDelegate::CreateWeakLambda(this,[this]
                {
                    FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::Escape,FModifierKeysState(),0,false,0,0));
                    UE_LOG(LogTemp,Display,TEXT("%s Escape %s"),bGraphics ? TEXT("Graphics") : TEXT("Character"),
                        IsMenuOpen() ? TEXT("FAIL") : TEXT("PASS"));
                }),4.f,false);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Character preference: %s"),*GoffSettings::OutfitId);
    }
#endif
    Rebuild(bPause);
}

void UGoffGameInstance::HideMenu()
{
    bMovingMap = false;
    FTSTicker::GetCoreTicker().RemoveTicker(LanTick);
    LanTick.Reset();
    LanList.Reset();
    GoffLan::StopListening();
    if (Menu.IsValid() && GetGameViewportClient()) GetGameViewportClient()->RemoveViewportWidgetContent(Menu.ToSharedRef());
    bAtlas = false;
    bAtlasDrag = false;
    Menu.Reset();
    ClearOutfitImages();
    if (APlayerController* PC = LocalPC())
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
}

void UGoffGameInstance::OpenAtlas()
{
    if (Menu.IsValid() || bAtlas || !GetWorld() || !GetWorld()->GetMapName().Contains(TEXT("AleneTown"))) return;
    APlayerController* PC = LocalPC();
    if (!PC || !PC->GetPawn()) return;
    const AActor* Anchor = PC->GetPawn()->GetAttachParentActor() ? PC->GetPawn()->GetAttachParentActor() : PC->GetPawn();
    AtlasCenter = FVector2D(Anchor->GetActorLocation());
    AtlasScale = .005;   // cm to pixels: about 1.2 km across at 1080p
    bAtlas = true;
    bAtlasDrag = false;
    FInputModeGameAndUI Input;
    Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    Input.SetHideCursorDuringCapture(false);
    PC->SetInputMode(Input);
    PC->bShowMouseCursor = true;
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
    if (bCharacter)
    {
        Box->AddSlot().AutoHeight()[ CharacterPanel(bPause) ];
    }
    else if (bGraphics)
    {
        using namespace GoffSettings;
        // Keep edits local until Apply. Back discards the pending values.
        auto Pending = MakeShared<FGraphics>(Graphics());
        auto Custom = MakeShared<FGraphics>(CustomGraphics());
        auto Selected = MakeShared<int32>(PresetIndex(*Pending));
        auto Rows = SNew(SVerticalBox);
        static const TCHAR* Presets[] = {TEXT("Low"),TEXT("Medium"),TEXT("High"),TEXT("Full"),TEXT("Custom")};
        auto Buttons = SNew(SHorizontalBox);
        for (int32 I=0; I<5; ++I)
            Buttons->AddSlot().FillWidth(1).Padding(2)
                [ Button(Presets[I],[Pending,Selected,Custom,I]{
                    if (*Selected==4) *Custom=*Pending;
                    *Pending=I==4 ? *Custom : Preset(I);
                    *Selected=I;
                }) ];
        Box->AddSlot().AutoHeight()[Buttons];
        Box->AddSlot().AutoHeight().Padding(2,6)[SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).Text_Lambda([Selected]{
            return FText::FromString(FString(TEXT("Graphics preset: "))+Presets[*Selected]);
        })];
        auto Row = [Rows,Pending,Button,Selected](const TCHAR* Name, int32 FGraphics::* Field,
                                         TArray<int32> Values, TArray<FString> Names)
        {
            auto Step = [Pending,Field,Values,Selected](int32 Direction){
                *Selected=4;
                int32& Value = (*Pending).*Field;
                int32 Index = Values.IndexOfByKey(Value);
                Value = Values[(Index+Direction+Values.Num())%Values.Num()];
            };
            Rows->AddSlot().AutoHeight().Padding(2,2)
            [ SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                    [ SNew(STextBlock).Text(FText::FromString(Name)).Font(FCoreStyle::GetDefaultFontStyle("Regular",15)) ]
                + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("<"),[Step]{ Step(-1); })]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [ SNew(SBox).WidthOverride(142).HAlign(HAlign_Center)
                        [ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).Text_Lambda([Pending,Field,Values,Names]{
                            const int32 Value = (*Pending).*Field;
                            const int32 Index = Values.IndexOfByKey(Value);
                            return Index==INDEX_NONE ? FText::AsNumber(Value) : FText::FromString(Names[Index]);
                        }) ] ]
                + SHorizontalBox::Slot().AutoWidth()[Button(TEXT(">"),[Step]{ Step(1); })] ];
        };
        const TArray<int32> Levels = {0,1,2,3};
        const TArray<FString> Names = {TEXT("Low"),TEXT("Medium"),TEXT("High"),TEXT("Full")};
        Row(TEXT("Render scale"),&FGraphics::Scale,{50,60,67,75,85,90,100},
            {TEXT("50%"),TEXT("60%"),TEXT("67%"),TEXT("75%"),TEXT("85%"),TEXT("90%"),TEXT("100%")});
        Rows->AddSlot().AutoHeight().Padding(2,2)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                [ SNew(STextBlock).Text(FText::FromString(TEXT("Draw distance"))).Font(FCoreStyle::GetDefaultFontStyle("Regular",15)) ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ SNew(SBox).WidthOverride(200)
                    [ SNew(SSlider).MinValue(0.f).MaxValue(float(DrawSteps)).StepSize(1.f)
                        .Value_Lambda([Pending]{ return float(DrawMetersToStep(Pending->DrawDistance)); })
                        .OnValueChanged_Lambda([Pending,Selected](float Step){
                            *Selected=4; Pending->DrawDistance=DrawStepToMeters(FMath::RoundToInt(Step));
                        }) ] ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ SNew(SBox).WidthOverride(110).HAlign(HAlign_Center)
                    [ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).Text_Lambda([Pending]{
                        return Pending->DrawDistance<=0 ? FText::FromString(TEXT("Unlimited"))
                            : FText::FromString(FString::Printf(TEXT("%d m"),Pending->DrawDistance));
                    }) ] ] ];
        Row(TEXT("Terrain and shading"),&FGraphics::Detail,Levels,Names);
        Row(TEXT("Shadows"),&FGraphics::Shadows,Levels,Names);
        Row(TEXT("Textures"),&FGraphics::Textures,Levels,Names);
        Row(TEXT("Foliage"),&FGraphics::Foliage,Levels,Names);
        Row(TEXT("Lighting and reflections"),&FGraphics::Lighting,Levels,Names);
        Row(TEXT("Effects and post processing"),&FGraphics::Effects,Levels,Names);
        Row(TEXT("Anti-aliasing"),&FGraphics::AntiAliasing,Levels,Names);
        Row(TEXT("Frame limit"),&FGraphics::FrameLimit,{30,45,60,90,120,144,0},
            {TEXT("30 FPS"),TEXT("45 FPS"),TEXT("60 FPS"),TEXT("90 FPS"),TEXT("120 FPS"),TEXT("144 FPS"),TEXT("Unlimited")});
        Row(TEXT("VSync"),&FGraphics::VSync,{0,1},{TEXT("Off"),TEXT("On")});
        Box->AddSlot().AutoHeight()[ SNew(SBox).MaxDesiredHeight(530)
            [ SNew(SScrollBox) + SScrollBox::Slot()[Rows] ] ];
        Box->AddSlot().AutoHeight().Padding(0,8,0,0)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).Padding(2)[Button(TEXT("Cancel"),[this,bPause]{
                bGraphics=false; Rebuild(bPause);
            })]
            + SHorizontalBox::Slot().FillWidth(1).Padding(2)[Button(TEXT("Apply and save"),[this,bPause,Pending]{
                GoffSettings::ApplyGraphics(GetWorld(),*Pending);
                GoffSettings::Save();
                bGraphics=false;
                Rebuild(bPause);
            })] ];
    }
    else if (bKeys)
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
        Box->AddSlot().AutoHeight().Padding(0,2)[ SNew(STextBlock).Text(FText::FromString(TEXT("Click a key, then press the new key or controller button. Esc cancels. Esc opens the menu; 1-6 pick items; the wheel cycles."))).AutoWrapText(true) ];
        Box->AddSlot().AutoHeight().Padding(0,6)[ Button(TEXT("Reset to defaults"),[this,bPause]{ GoffSettings::ResetKeys(); GoffSettings::Save(); RefreshAllControls(LocalPC()); Rebuild(bPause); }) ];
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Back"),[this,bPause]{ bKeys = false; Rebuild(bPause); }) ];
    }
    else if (bSettings)
    {
        TSharedRef<SEditableTextBox> NameField = SNew(SEditableTextBox)
            .Text(FText::FromString(GoffNet::LocalPlayerName()))
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",16));
        TSharedRef<STextBlock> Feedback = SNew(STextBlock)
            .Text(FText::FromString(TEXT("1-20 characters (A-Z, 0-9, _, -). Spaces become _.")));
        Box->AddSlot().AutoHeight()[Label(TEXT("Player name"),16)];
        Box->AddSlot().AutoHeight().Padding(0,4)[SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[NameField]
            + SHorizontalBox::Slot().AutoWidth().Padding(6,0,0,0)[Button(TEXT("Save name"),[this,NameField,Feedback]{
                FString Message;
                const bool Saved = GoffNet::SavePlayerName(NameField->GetText().ToString(),Message,LocalPC());
                Feedback->SetText(FText::FromString(Message));
                if (Saved) NameField->SetText(FText::FromString(GoffNet::LocalPlayerName()));
            })]];
        Box->AddSlot().AutoHeight()[Feedback];
        Box->AddSlot().AutoHeight().Padding(0,6)[ Button(TEXT("Graphics..."),[this,bPause]{ bGraphics=true; Rebuild(bPause); }) ];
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
        if (bPause && GetWorld()->GetNetMode()==NM_ListenServer && GetWorld()->GetGameState<AGoffEvents>())
            Box->AddSlot().AutoHeight().Padding(0,3)[Button(TEXT("Server events"),[this]{ bEvents=true; SelectedEvent=NAME_None; EventNotice.Reset(); Rebuild(true); })];
        if (bPause && GetWorld()->GetMapName().Contains(TEXT("AleneTown")))
            Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Move minimap"),[this]{
                MapPreview=GoffSettings::MapPosition;
                bMovingMap=true;
                Rebuild(true);
            }) ];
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
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Character"),[this,bPause]{
            OutfitPreview = AWalker::PreferredOutfit();
            bCharacter = true;
            Rebuild(bPause);
        }) ];
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Credits"),[this,bPause]{ bCredits = true; Rebuild(bPause); }) ];
        if (bPause) Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Leave to main menu"),[this]{ Leave(); }) ];
        Box->AddSlot().AutoHeight().Padding(0,3)[ Button(TEXT("Quit"),[]{ FPlatformMisc::RequestExit(false); }) ];
    }

    auto Surface = SNew(SOverlay);
    if (bCharacter)
        Surface->AddSlot()
        [ SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FLinearColor(.008f,.025f,.041f,.96f)) ];
    Surface->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
    [ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(24)
        .BorderBackgroundColor(bCharacter ? FLinearColor(.018f,.047f,.072f,1.f) : FLinearColor(.012f,.02f,.031f,.96f))
        [ SNew(SBox).WidthOverride(bCharacter ? 800 : bGraphics ? 700 : 470)[ Box ] ] ];
    if (bEvents)
    {
        // Keep the pause menu behind a modal panel. Each entry supplies its own launch action.
        struct FEventChoice
        {
            FName Id;
            const TCHAR* Title;
            const TCHAR* Rules;
            FString (AGoffEvents::*Start)(APlayerController*);
        };
        static const FEventChoice Choices[] = {
            {TEXT("Paintball"),TEXT("Paintball"),TEXT("2+ players on foot. Red starts at 62 Alene Lane and Blue at 54. Each opposing hit scores one point. Tagged players return to base with 5 seconds of protection. Hold Interact (default right mouse) to aim. Scroll for 2x, 4x or 8x."),
             &AGoffEvents::StartPaintball},
            {TEXT("Midnight"),TEXT("Midnight Mission to Mountainview"),TEXT("Everyone on foot. Sets the town clock to midnight, gives every player a flashlight and moves them to the driveway at 62 Alene Lane. Cancel the round to restore the earlier time."),
             &AGoffEvents::StartMidnight}
        };
        Box->SetEnabled(false);
        Surface->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.002f,.006f,.012f,.72f))];
        auto Dialog = SNew(SVerticalBox);
        Dialog->AddSlot().AutoHeight()[Label(TEXT("Server events"),26)];
        Dialog->AddSlot().AutoHeight().Padding(0,6,0,14)[Label(TEXT("Choose an event to see its rules and controls."),14)];
        auto* State = GetWorld()->GetGameState<AGoffEvents>();
        auto List = SNew(SScrollBox);
        for (const FEventChoice& Choice : Choices)
        {
            const bool Running = State && State->EventId == Choice.Id;
            const FString Title = FString(Choice.Title) + (Running ? TEXT("   (in progress)") : TEXT(""));
            List->AddSlot().Padding(0,3)[Button(*Title,[this,Id=Choice.Id]{
                SelectedEvent=Id;
                EventNotice.Reset();
                Rebuild(true);
            })];
            if (SelectedEvent != Choice.Id) continue;
            List->AddSlot().Padding(6,10)[SNew(STextBlock).AutoWrapText(true)
                .Text(FText::FromString(Choice.Rules)).Font(FCoreStyle::GetDefaultFontStyle("Regular",15))];
            if (!EventNotice.IsEmpty()) List->AddSlot().Padding(6,4)[Label(*EventNotice,14)];
            if (Running)
                List->AddSlot()[Button(TEXT("Cancel round"),[this]{
                    if (auto* Current = GetWorld()->GetGameState<AGoffEvents>()) Current->Cancel(LocalPC());
                    Play();
                })];
            else if (State && !State->Active())
                List->AddSlot()[Button(*(FString(TEXT("Start ")) + Choice.Title),[this,Start=Choice.Start,Title=FString(Choice.Title)]{
                    if (auto* Current = GetWorld()->GetGameState<AGoffEvents>())
                    {
                        EventNotice = Current->Countdown(LocalPC(),Title,Start);
                        if (EventNotice.IsEmpty()) Play(); else Rebuild(true);
                    }
                })];
        }
        Dialog->AddSlot().MaxHeight(310)[List];
        Dialog->AddSlot().AutoHeight().Padding(0,18,0,0)[Button(TEXT("Close"),[this]{ bEvents=false; Rebuild(true); })];
        Surface->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(24)
            .BorderBackgroundColor(FLinearColor(.018f,.047f,.072f,1.f))
            [ SNew(SBox).WidthOverride(470)[Dialog] ] ];
    }
    if (bMovingMap)
    {
        Surface->ClearChildren();
        LanList.Reset();
        auto Place = [this](const FGeometry& Geometry,const FPointerEvent& Event)
        {
            FVector2D Screen;
            GetGameViewportClient()->GetViewportSize(Screen);
            const FVector2D Local=Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
            const FVector2D Bounds=Geometry.GetLocalSize();
            if (Bounds.X<=0 || Bounds.Y<=0) return;
            const double Margin=24.+GoffSettings::MapSize(Screen.Y)/2.;
            auto Fraction=[Margin](double Pixel,double Length)
            {
                return FMath::Clamp((Pixel-Margin)/FMath::Max(1.,Length-2*Margin),0.,1.);
            };
            MapPreview=FVector2D(Fraction(Local.X*Screen.X/Bounds.X,Screen.X),
                                 Fraction(Local.Y*Screen.Y/Bounds.Y,Screen.Y));
        };
        Surface->AddSlot()
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
            .OnMouseMove_Lambda([Place](const FGeometry& G,const FPointerEvent& E){
                Place(G,E);
                return FReply::Handled();
            })
            .OnMouseButtonDown_Lambda([this,Place](const FGeometry& G,const FPointerEvent& E){
                if (E.GetEffectingButton()==EKeys::LeftMouseButton)
                {
                    Place(G,E);
                    GoffSettings::MapPosition=MapPreview;
                    GoffSettings::Save();
                    HideMenu();
                }
                return FReply::Handled();
            })
        ];
        Surface->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,12)
        [
            SNew(SBorder).Visibility(EVisibility::HitTestInvisible)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.01f,.025f,.04f,.95f)).Padding(12)
            [ Label(TEXT("Move minimap     Click to place     Esc to cancel"),14) ]
        ];
    }
    Menu = SNew(SGoffMenuSurface).OnDismiss(FSimpleDelegate::CreateWeakLambda(this,[this]{
        if (bEvents) { bEvents=false; Rebuild(true); }
        else HideMenu();
    }))[Surface];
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
        FInputModeUIOnly Input;
        Input.SetWidgetToFocus(Menu);
        PC->SetInputMode(Input);
        PC->bShowMouseCursor = true;
    }
}

void UGoffGameInstance::ClearOutfitImages()
{
    LiveClear();
    OutfitBrushes.Reset();
    OutfitTargets.Reset();
    OutfitComposites.Reset();
}

void UGoffGameInstance::EquipOutfit()
{
    GoffSettings::OutfitId = AWalker::OutfitId(OutfitPreview);
    GoffSettings::Save();
    if (auto* PC = LocalPC())
    {
        if (auto* Walker = Cast<AWalker>(PC->GetPawn())) Walker->ApplyPreferredOutfit();
        else if (auto* Car = Cast<AGoffCar>(PC->GetPawn())) Car->ApplyDriverOutfitPreference();
    }
}

const FSlateBrush* UGoffGameInstance::OutfitImage(int32 Outfit,bool bPortrait)
{
    const int32 Index = Outfit * 2 + int32(bPortrait);
    if (OutfitBrushes.IsEmpty())
    {
        OutfitBrushes.SetNum(AWalker::OutfitCount()*2);
        OutfitTargets.SetNum(OutfitBrushes.Num());
        OutfitComposites.SetNum(OutfitBrushes.Num());
    }
    if (OutfitBrushes[Index]) return OutfitBrushes[Index].Get();
    UWorld* World = GetWorld();
    if (!World || !FApp::CanEverRender()) return FCoreStyle::Get().GetBrush("NoBrush");

    const FVector Origin = FVector(0,0,20000);
    auto* Model = World->SpawnActor<ASkeletalMeshActor>(Origin,FRotator::ZeroRotator);
    auto* Camera = World->SpawnActor<ASceneCapture2D>();
    if (!Model || !Camera || !AWalker::SetupOutfitPreview(Model->GetSkeletalMeshComponent(),Outfit))
    {
        if (Model) Model->Destroy();
        if (Camera) Camera->Destroy();
        return FCoreStyle::Get().GetBrush("NoBrush");
    }
    Model->SetActorEnableCollision(false);
    auto* Mesh = Model->GetSkeletalMeshComponent();
    Mesh->SetVisibleInSceneCaptureOnly(true);
    Mesh->UpdateBounds();
    const FBoxSphereBounds Bounds = Mesh->Bounds;
    const FVector Target = Bounds.Origin + FVector(0,0,bPortrait ? Bounds.BoxExtent.Z*.83 : 0);
    const FVector Position = Target + (bPortrait ? FVector(87,-14,4) : FVector(285,-62,12));
    Camera->SetActorLocationAndRotation(Position,(Target-Position).Rotation());
    auto* Capture = Camera->GetCaptureComponent2D();
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->ShowOnlyActorComponents(Model);
    Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
    Capture->ShowFlags.SetLighting(false);
    Capture->ShowFlags.SetAtmosphere(false);
    Capture->ShowFlags.SetFog(false);
    Capture->ShowFlags.SetPostProcessing(false);
    Capture->FOVAngle = bPortrait ? 31.f : 37.f;
    auto* TargetTexture = NewObject<UTextureRenderTarget2D>(this);
    TargetTexture->ClearColor = FLinearColor(.02f,.04f,.06f,1.f);
    TargetTexture->InitCustomFormat(bPortrait ? 192 : 480,bPortrait ? 192 : 600,PF_FloatRGBA,true);
    TargetTexture->UpdateResourceImmediate(true);
    OutfitTargets[Index] = TargetTexture;
    Capture->TextureTarget = TargetTexture;
    auto Brush = MakeShared<FSlateBrush>();
    Brush->DrawAs = ESlateBrushDrawType::Image;
    OutfitBrushes[Index] = Brush;
    FTimerHandle RenderTimer;
    World->GetTimerManager().SetTimer(RenderTimer,FTimerDelegate::CreateWeakLambda(Camera,[this,Camera,Model,Index,Brush,TargetTexture]
    {
        if (OutfitBrushes.IsValidIndex(Index) && OutfitBrushes[Index].Get() == &Brush.Get())
        {
            Camera->GetCaptureComponent2D()->CaptureScene();
            TArray<FFloat16Color> Pixels;
            if (TargetTexture->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Pixels))
            {
                const int32 Width = TargetTexture->SizeX, Height = TargetTexture->SizeY;
                TArray<FColor> Composite;
                Composite.SetNumUninitialized(Pixels.Num());
                for (int32 I=0; I<Pixels.Num(); ++I)
                {
                    const float X = (I % Width + .5f)/Width - .5f;
                    const float Y = (I / Width + .5f)/Height - .50f;
                    const float Glow = FMath::Clamp(1.f - 2.8f*(X*X + Y*Y),0.f,1.f);
                    const FLinearColor Background = FMath::Lerp(
                        FLinearColor(.009f,.028f,.054f),FLinearColor(.055f,.20f,.26f),Glow);
                    const FLinearColor Scene(Pixels[I]);
                    // SceneColorHDR carries inverse opacity and premultiplied scene color.
                    Composite[I] = (FLinearColor(Scene.R,Scene.G,Scene.B,0)
                        + Background*FMath::Clamp(Scene.A,0.f,1.f)).ToFColorSRGB();
                    Composite[I].A = 255;
                }
                auto* Image = UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8,NAME_None,
                    TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Composite.GetData()),int64(Composite.Num())*sizeof(FColor)));
                if (Image)
                {
                    Image->UpdateResource();
                    OutfitComposites[Index] = Image;
                    Brush->SetResourceObject(Image);
                    if (Menu.IsValid()) Menu->Invalidate(EInvalidateWidgetReason::Paint);
                }
            }
        }
        Model->Destroy();
        Camera->Destroy();
    }),.25f,false);
    return &Brush.Get();
}


void UGoffGameInstance::LiveClear()
{
    FTSTicker::GetCoreTicker().RemoveTicker(LiveTick);
    LiveTick.Reset();
    if (auto* Model = LiveModel.Get()) Model->Destroy();
    if (auto* Camera = LiveCamera.Get()) Camera->Destroy();
    if (auto* Back = LiveBack.Get()) Back->Destroy();
    LiveBack.Reset(); LiveModel.Reset(); LiveCamera.Reset();
    LiveTarget = nullptr; LiveImage = nullptr; LiveBrush.Reset(); LiveOutfit = -1;
}

void UGoffGameInstance::LiveRender()
{
    auto* Model = LiveModel.Get();
    auto* Camera = LiveCamera.Get();
    if (!Model || !Camera) return;
    auto* Mesh = Model->GetSkeletalMeshComponent();
    Mesh->SetRelativeRotation(FRotator(0,LiveBaseYaw + LiveYaw,0));
    Mesh->UpdateBounds();
    const FVector Target = Mesh->Bounds.Origin;
    const FVector Position = Target + FVector(LiveDistance,-LiveDistance*.22f,12);
    Camera->SetActorLocationAndRotation(Position,(Target-Position).Rotation());
    Camera->GetCaptureComponent2D()->CaptureScene();
}

void UGoffGameInstance::LiveTurn(float Degrees) { LiveYaw = FMath::Fmod(LiveYaw + Degrees,360.f); LiveRender(); }
void UGoffGameInstance::LiveZoom(float Wheel) { LiveDistance = FMath::Clamp(LiveDistance - Wheel*18.f,150.f,420.f); LiveRender(); }

const FSlateBrush* UGoffGameInstance::LivePreview(int32 Outfit)
{
    if (LiveOutfit == Outfit && LiveBrush.IsValid()) return LiveBrush.Get();
    LiveClear();
    UWorld* World = GetWorld();
    if (!World || !FApp::CanEverRender()) return FCoreStyle::Get().GetBrush("NoBrush");
    auto* Model = World->SpawnActor<ASkeletalMeshActor>(FVector(0,0,20000),FRotator::ZeroRotator);
    auto* Camera = World->SpawnActor<ASceneCapture2D>();
    if (!Model || !Camera || !AWalker::SetupOutfitPreview(Model->GetSkeletalMeshComponent(),Outfit))
    {
        if (Model) Model->Destroy();
        if (Camera) Camera->Destroy();
        return FCoreStyle::Get().GetBrush("NoBrush");
    }
    Model->SetActorEnableCollision(false);
    Model->GetSkeletalMeshComponent()->SetVisibleInSceneCaptureOnly(true);
    auto* Capture = Camera->GetCaptureComponent2D();
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->bAlwaysPersistRenderingState = true;
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->ShowOnlyActorComponents(Model);
    Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    Capture->ShowFlags.SetAtmosphere(false);
    Capture->ShowFlags.SetFog(false);
    Capture->ShowFlags.SetAntiAliasing(true);
    Capture->ShowFlags.SetLighting(false);
    Capture->FOVAngle = 37.f;
    // Keep the exposure fixed: the capture sees an empty sky and would otherwise brighten the model.
    Capture->PostProcessBlendWeight = 1.f;
    Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
    Capture->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
    Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
    Capture->PostProcessSettings.AutoExposureBias = LiveExposure;
    auto& Post = Capture->PostProcessSettings;
    Post.bOverride_BloomIntensity = true; Post.BloomIntensity = 0.f;
    Post.bOverride_VignetteIntensity = true; Post.VignetteIntensity = 0.f;
    Post.bOverride_FilmGrainIntensity = true; Post.FilmGrainIntensity = 0.f;
    Post.bOverride_AmbientOcclusionIntensity = true; Post.AmbientOcclusionIntensity = 0.f;
    Capture->ShowFlags.SetTonemapper(false);
    // A flat panel behind the model, painted in the window's own color.
    if (auto* Plane = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")))
        if (auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
            if (auto* Back = World->SpawnActor<AStaticMeshActor>(FVector(0,0,20000),FRotator::ZeroRotator))
            {
                Back->SetMobility(EComponentMobility::Movable);
                auto* Component = Back->GetStaticMeshComponent();
                Component->SetStaticMesh(Plane);
                auto* Paint = UMaterialInstanceDynamic::Create(Base,this);
                Paint->SetVectorParameterValue(TEXT("Color"),LiveBackdrop);
                Component->SetMaterial(0,Paint);
                Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Component->SetVisibleInSceneCaptureOnly(true);
                Back->SetActorScale3D(FVector(12,12,1));
                Back->SetActorRotation(FRotator(-90,0,0));
                Back->SetActorLocation(FVector(-420,0,20000+90));
                Capture->ShowOnlyActorComponents(Back);
                LiveBack = Back;
            }
    LiveTarget = NewObject<UTextureRenderTarget2D>(this);
    LiveTarget->ClearColor = FLinearColor(.018f,.047f,.072f,1.f);
    LiveTarget->InitCustomFormat(912,1140,PF_B8G8R8A8,true);
    LiveTarget->bAutoGenerateMips = false;
    LiveTarget->UpdateResourceImmediate(true);
    Capture->TextureTarget = LiveTarget;
    LiveBrush = MakeShared<FSlateBrush>();
    LiveBrush->DrawAs = ESlateBrushDrawType::Image;
    LiveBrush->SetResourceObject(LiveTarget);
    LiveBrush->ImageSize = FVector2D(912,1140);
    LiveBaseYaw = Model->GetSkeletalMeshComponent()->GetRelativeRotation().Yaw;
    LiveModel = Model; LiveCamera = Camera; LiveOutfit = Outfit;
    LiveYaw = -20.f; LiveDistance = 285.f;
    LiveRender();
    // Redraw on the GPU every frame, so the model stays smooth while it is turned.
    FTSTicker::GetCoreTicker().RemoveTicker(LiveTick);
    LiveTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this](float){ LiveRender(); return LiveModel.IsValid(); }),0.f);
    return LiveBrush.Get();
}

class SOrbitView : public SImage
{
public:
    DECLARE_DELEGATE_OneParam(FFloatDelegate,float)
    SLATE_BEGIN_ARGS(SOrbitView) : _Image(nullptr) {}
        SLATE_ATTRIBUTE(const FSlateBrush*,Image)
        SLATE_EVENT(FFloatDelegate,OnTurn)
        SLATE_EVENT(FFloatDelegate,OnZoom)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        SImage::Construct(SImage::FArguments().Image(Args._Image));
        Turn = Args._OnTurn; Zoom = Args._OnZoom;
    }
    virtual FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& Event) override
    {
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    virtual FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& Event) override
    {
        return Event.GetEffectingButton() == EKeys::LeftMouseButton ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
    }
    virtual FReply OnMouseMove(const FGeometry&,const FPointerEvent& Event) override
    {
        if (!HasMouseCapture() || Event.GetCursorDelta().X == 0) return FReply::Unhandled();
        Turn.ExecuteIfBound(Event.GetCursorDelta().X*.7f);
        return FReply::Handled();
    }
    virtual FReply OnMouseWheel(const FGeometry&,const FPointerEvent& Event) override
    {
        Zoom.ExecuteIfBound(Event.GetWheelDelta());
        return FReply::Handled();
    }
    virtual FCursorReply OnCursorQuery(const FGeometry&,const FPointerEvent&) const override
    {
        return FCursorReply::Cursor(EMouseCursor::GrabHand);
    }
private:
    FFloatDelegate Turn, Zoom;
};

TSharedRef<SWidget> UGoffGameInstance::CharacterPanel(bool bPause)
{
    auto Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(3));
    for (int32 I=0; I<AWalker::OutfitCount(); ++I)
    {
        Grid->AddSlot(I%3,I/3)
        [ SNew(SButton).ButtonColorAndOpacity(I == OutfitPreview ? FLinearColor(.28f,.55f,.62f) : FLinearColor(.13f,.19f,.25f))
            .OnClicked_Lambda([this,bPause,I]{
                OutfitPreview = I;
                EquipOutfit();
                Rebuild(bPause);
                return FReply::Handled();
            })
            [ SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [ SNew(SBox).WidthOverride(82).HeightOverride(82)[SNew(SImage).Image(OutfitImage(I,true))] ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,4)
                [ SNew(STextBlock).Text(FText::FromString(AWalker::OutfitName(I))).Font(FCoreStyle::GetDefaultFontStyle("Regular",11)) ] ] ];
    }
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().Padding(0,0,20,0)
        [ SNew(SBox).WidthOverride(304).HeightOverride(380)[SNew(SOrbitView).Image(LivePreview(OutfitPreview))
            .OnTurn(SOrbitView::FFloatDelegate::CreateUObject(this,&UGoffGameInstance::LiveTurn))
            .OnZoom(SOrbitView::FFloatDelegate::CreateUObject(this,&UGoffGameInstance::LiveZoom))] ]
        + SHorizontalBox::Slot().FillWidth(1)
        [ SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(3,0,0,6)
            [ SNew(STextBlock).Text(FText::FromString(TEXT("Character"))).Font(FCoreStyle::GetDefaultFontStyle("Bold",22)) ]
            + SVerticalBox::Slot().AutoHeight()[Grid]
            + SVerticalBox::Slot().AutoHeight().Padding(3,8)
            [ SNew(STextBlock).Text_Lambda([this]{
                return FText::FromString(FString::Printf(TEXT("Equipped: %s"),AWalker::OutfitName(AWalker::PreferredOutfit())));
            }) ]
            + SVerticalBox::Slot().AutoHeight().Padding(3,6)
            [ SNew(SButton).Text(FText::FromString(TEXT("Back"))).OnClicked_Lambda([this,bPause]{
                bCharacter = false;
                Rebuild(bPause);
                ClearOutfitImages();
                return FReply::Handled();
            }) ] ];
}
