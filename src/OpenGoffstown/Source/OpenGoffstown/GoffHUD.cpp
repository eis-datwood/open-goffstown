#include "GoffHUD.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Engine/UserInterfaceSettings.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "UnrealClient.h"
#include "GoffEvents.h"
#include "GoffSettings.h"
#include "MapFeatures.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Exploration.h"
#include "Inventory.h"
#include "GoffCar.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"

// Other players' names float above their heads, fading out with distance.
void AGoffHUD::DrawNameTags()
{
    if (!Canvas || !GetWorld()) return;
    const APawn* Me = GetOwningPawn();
    const FVector Eye = PlayerOwner && PlayerOwner->PlayerCameraManager ? PlayerOwner->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    UFont* Font = GEngine->GetLargeFont();
    for (TActorIterator<AWalker> It(GetWorld());It;++It)
    {
        const AWalker* Other = *It;
        if (Other == Me || Other->IsHidden() || !Other->GetPlayerState()) continue;
        const FVector Head = Other->GetActorLocation() + FVector(0,0,Other->GetSimpleCollisionHalfHeight() * .75 + 5);
        const double Distance = FVector::Dist(Eye,Head);
        if (Distance > 6000) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NameTag),false,Other);
        Query.AddIgnoredActor(Me);
        if (GetWorld()->LineTraceTestByChannel(Eye,Head,ECC_Visibility,Query)) continue;   // behind a wall or tree
        const FVector Screen = Project(Head);
        if (Screen.Z <= 0) continue;
        const FString Name = FString(Other->EventTeam==1 ? TEXT("[Red] ") : Other->EventTeam==2 ? TEXT("[Blue] ") : TEXT("")) + Other->GetPlayerState()->GetPlayerName();
        float TW, TH;
        const float Scale = 2.0f;
        GetTextSize(Name,TW,TH,Font,Scale);
        const float Alpha = FMath::GetMappedRangeValueClamped(FVector2D(3000,6000),FVector2D(1,0),Distance);
        DrawRect(FLinearColor(0,0,0,.5f*Alpha),Screen.X-TW/2-8,Screen.Y-TH-6,TW+16,TH+8);
        // Drawn over a dark outline so it stays readable on any background and reads bolder.
        for (const FVector2D& Off : {FVector2D(-1.5,0),FVector2D(1.5,0),FVector2D(0,-1.5),FVector2D(0,1.5)})
            DrawText(Name,FLinearColor(0,0,0,Alpha),Screen.X-TW/2+Off.X,Screen.Y-TH-2+Off.Y,Font,Scale);
        DrawText(Name,FLinearColor(1,1,.8f,Alpha),Screen.X-TW/2,Screen.Y-TH-2,Font,Scale);
        DrawText(Name,FLinearColor(1,1,.8f,Alpha),Screen.X-TW/2+.7f,Screen.Y-TH-2,Font,Scale);
    }
}

void AGoffHUD::DrawEventScoreboard()
{
    const auto* State = GetWorld()->GetGameState<AGoffEvents>();
    if (!Canvas || !State) return;
    const float Mid = Canvas->SizeX*.5f;
    UFont* Font = GEngine->GetMediumFont();
    auto Center = [&](const FString& Text,float X,float Y,float Scale)
    {
        float Width,Height;
        GetTextSize(Text,Width,Height,Font,Scale);
        DrawText(Text,FLinearColor::White,X-Width*.5f,Y-Height*.5f,Font,Scale);
    };
    const FLinearColor Panel(.012f,.018f,.032f,.94f);
    if (!State->CountTitle.IsEmpty())
    {
        // 3, 2, 1: each number fades in and back out over its second, under the name of the event.
        const double Elapsed = State->GetServerWorldTimeSeconds() - State->CountStart;
        const int32 Number = FMath::Clamp(FMath::CeilToInt(AGoffEvents::CountSeconds - Elapsed),1,3);
        const float Beat = FMath::Frac(AGoffEvents::CountSeconds - Elapsed);
        const float Fade = FMath::Sin(PI*(1.f - (Beat == 0.f ? 1.f : Beat)));
        const FString Name = State->CountTitle.ToUpper() + TEXT(" IS STARTING");
        const float Alpha = FMath::Clamp(FMath::Sqrt(FMath::Max(Fade,0.f)),0.f,1.f);
        DrawRect(FLinearColor(0,0,0,.5f),0,0,Canvas->SizeX,Canvas->SizeY);
        float W,H;
        GetTextSize(Name,W,H,Font,1.8f);
        DrawRect(FLinearColor(0,0,0,.92f),Mid-W*.5f-24,Canvas->SizeY*.25f-10,W+48,H+20);
        DrawText(Name,FLinearColor::White,Mid-W*.5f,Canvas->SizeY*.25f,Font,1.8f);
        const FString Digit = FString::FromInt(Number);
        GetTextSize(Digit,W,H,Font,10.f);
        const float X = Mid-W*.5f, Y = Canvas->SizeY*.5f-H*.5f;
        for (const FVector2D& Off : {FVector2D(-6,0),FVector2D(6,0),FVector2D(0,-6),FVector2D(0,6),FVector2D(6,6),FVector2D(-6,-6)})
            DrawText(Digit,FLinearColor(0,0,0,Alpha),X+Off.X,Y+Off.Y,Font,10.f);
        DrawText(Digit,FLinearColor(1,.9f,.45f,Alpha),X,Y,Font,10.f);
        return;
    }
    if (!State->Active())
    {
        if (!State->Result.IsEmpty() && State->GetServerWorldTimeSeconds()<State->ResultUntil)
        {
            DrawRect(Panel,Mid-200,16,400,46);
            Center(State->Result,Mid,39,1.2f);
        }
        return;
    }
    if (State->EventId==TEXT("Midnight"))
    {
        const APawn* Me = GetOwningPawn();
        DrawRect(Panel,Mid-210,14,420,58);
        Center(TEXT("MIDNIGHT MISSION TO MOUNTAINVIEW"),Mid,31,1.f);
        if (Me)
        {
            const FVector To = State->Destination - Me->GetActorLocation();
            // Bearing in the map's frame: +X is east, -Y is north.
            const float Bearing = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(To.X,-To.Y)) + 360.f,360.f);
            static const TCHAR* Points[] = {TEXT("N"),TEXT("NE"),TEXT("E"),TEXT("SE"),TEXT("S"),TEXT("SW"),TEXT("W"),TEXT("NW")};
            Center(FString::Printf(TEXT("Mountainview %d m %s     Caught %d"),FMath::RoundToInt(To.Size2D()/100.f),Points[FMath::RoundToInt(Bearing/45.f)%8],State->Catches),Mid,56,1.f);
        }
        return;
    }
    if (State->EventId!=TEXT("Paintball")) return;

    const auto* Walker = Cast<AWalker>(GetOwningPawn());
    const uint8 Team = Walker ? Walker->EventTeam : 0;
    DrawRect(Panel,Mid-206,14,412,66);
    const auto Side = [&](float X,const FLinearColor& Color,const TCHAR* Label,int32 Score,bool Mine)
    {
        DrawRect(Color,X-63,17,126,60);
        Center(Mine ? FString(Label)+TEXT("  (YOU)") : FString(Label),X,31,1.f);
        Center(FString::FromInt(Score),X,59,1.8f);
        if (Mine) DrawRect(FLinearColor::White,X-63,74,126,3);
    };
    Side(Mid-140,FLinearColor(.52f,.024f,.032f),TEXT("RED"),State->Red,Team==1);
    Side(Mid+140,FLinearColor(.012f,.13f,.56f),TEXT("BLUE"),State->Blue,Team==2);
    Center(TEXT("PAINTBALL"),Mid,34,1.1f);
    Center(FString::Printf(TEXT("First to %d"),State->Goal),Mid,59,1.f);
    if (Team && Walker->ProtectedUntil>State->GetServerWorldTimeSeconds())
    {
        const double Left=Walker->ProtectedUntil-State->GetServerWorldTimeSeconds();
        FLinearColor Glow=Team==1 ? FLinearColor(1,.05f,.02f) : FLinearColor(.04f,.4f,1);
        Glow.A=.65f+.3f*FMath::Cos(Left*3*PI);
        DrawRect(Panel,Mid-100,80,200,30);
        DrawRect(Glow,Mid-100,108,200*FMath::Clamp(Left/5.,0.,1.),3);
        Center(FString::Printf(TEXT("Protected   %d s"),FMath::CeilToInt(Left)),Mid,94,1.f);
    }
    if (!Team)
    {
        DrawRect(Panel,Mid-130,80,260,26);
        Center(TEXT("Waiting for next round"),Mid,93,1.f);
    }
}

void AGoffHUD::DrawScope(int32 Power)
{
    // Cache a circular aperture with a soft inner shadow and a narrow metal rim.
    if (!ScopeMask)
    {
        constexpr int32 N=512;
        ScopeMask=UTexture2D::CreateTransient(N,N,PF_B8G8R8A8);
        auto& Data=ScopeMask->GetPlatformData()->Mips[0].BulkData;
        auto* Pixels=static_cast<FColor*>(Data.Lock(LOCK_READ_WRITE));
        for (int32 Y=0;Y<N;++Y)
            for (int32 X=0;X<N;++X)
            {
                const float R=FVector2D(X+.5-N*.5,Y+.5-N*.5).Size()/(N*.5);
                const uint8 A=FMath::RoundToInt(200.f*FMath::SmoothStep(.78f,.94f,R));
                Pixels[Y*N+X]=R>.97f ? FColor::Black : R>.96f ? FColor(74,84,89) :
                    R>.94f ? FColor(16,19,21) : FColor(0,0,0,A);
            }
        Data.Unlock();
        ScopeMask->UpdateResource();
    }
    const float X=Canvas->SizeX*.5f,Y=Canvas->SizeY*.5f,R=FMath::Min(X,Y);
    const FLinearColor Black=FLinearColor::Black;
    if (X>R)
    {
        DrawRect(Black,0,0,X-R,2*Y);
        DrawRect(Black,X+R,0,X-R,2*Y);
    }
    if (Y>R)
    {
        DrawRect(Black,0,0,2*X,Y-R);
        DrawRect(Black,0,Y+R,2*X,Y-R);
    }
    DrawTexture(ScopeMask,X-R,Y-R,2*R,2*R,0,0,1,1);
    for (float Sign : {-1.f,1.f})
    {
        DrawLine(X+Sign*5,Y,X+Sign*R*.94f,Y,Black,1.5f);
        DrawLine(X,Y+Sign*5,X,Y+Sign*R*.94f,Black,1.5f);
        DrawLine(X+Sign*R*.54f,Y,X+Sign*R*.94f,Y,Black,5);
        for (int32 I=1;I<=5;++I)
        {
            const float D=Sign*I*R*.085f;
            const float L=I%2 ? 4.f : 7.f;
            DrawLine(X+D,Y-L,X+D,Y+L,Black,1.5f);
            DrawLine(X-L,Y+D,X+L,Y+D,Black,1.5f);
        }
    }
    DrawRect(Black,X-2.5f,Y-2.5f,5,5);
    DrawRect(FLinearColor(1,.035f,.01f),X-1.5f,Y-1.5f,3,3);
    DrawRect(Black,X+R*.21f,Y+R*.58f,54,28);
    DrawText(FString::Printf(TEXT("%dx"),Power),FLinearColor::White,X+R*.21f+13,Y+R*.58f+3,GEngine->GetMediumFont(),1.2f);
}

void AGoffHUD::DrawHUD()
{
    Super::DrawHUD();
    if (Canvas && DrawAtlas()) return;
    if (auto* Player=Cast<AWalker>(GetOwningPawn()); Canvas && Player && Player->ScopePower()>1)
    {
        DrawScope(Player->ScopePower());
        DrawMapAndChat();
        DrawEventScoreboard();
        DrawPlayerList();
        return;
    }
    DrawMapAndChat();
    DrawNameTags();
    DrawEventScoreboard();
    DrawPlayerList();
    if (auto* Car = Cast<AGoffCar>(GetOwningPawn()); Car && Canvas)
    {
        if (Car->IsA<AGoffSportBike>())
        {
            const FString Label=FString::Printf(TEXT("%d km/h    Sport bike    V view    F exit    T return"),FMath::RoundToInt(Car->SpeedKmh()));
            DrawText(Label,FLinearColor::White,Canvas->SizeX/2-160,Canvas->SizeY-60,GEngine->GetMediumFont());
            return;
        }
        const FString Speed = FString::Printf(TEXT("%d km/h     WASD drive   Space handbrake   H lights   V view   R unstick   T return to parking spot   F exit (passenger: right click)"),FMath::RoundToInt(Car->SpeedKmh()));
        DrawText(Speed,FLinearColor::White,Canvas->SizeX/2-190,Canvas->SizeY-60,GEngine->GetMediumFont());
        return;
    }
    auto* Walker = Cast<AWalker>(GetOwningPawn());
    if (!Walker || !Canvas) return;
    UFont* Font = GEngine->GetMediumFont();
    const float W = Canvas->SizeX, H = Canvas->SizeY;

    if (auto* Events = GetWorld()->GetGameState<AGoffEvents>())
    {
        if (Events->Locked())
        {
            if (Walker->EventTeam) DrawRect(FLinearColor::White,W/2-2,H/2-2,4,4);
            return;
        }
    }
    // Crosshair and focus label.
    DrawRect(FLinearColor(1,1,1,.8f),W/2-2,H/2-2,4,4);
    if (APickup* Target = Walker->FocusedPickup())
    {
        const FString Text = FString::Printf(TEXT("Right click: pick up %s"),*Target->Label());
        float TW, TH;
        GetTextSize(Text,TW,TH,Font);
        DrawRect(FLinearColor(0,0,0,.55f),W/2-TW/2-8,H/2+22,TW+16,TH+8);
        DrawText(Text,FLinearColor(1,.9,.55f),W/2-TW/2,H/2+26,Font);
    }

    {
        const bool bHoldingLadder = Walker->GetInventory()->GetHeldId() == TEXT("ladder");
        FString Hint;
        if (Walker->IsClimbing()) Hint = TEXT("W / S: climb   Right click: let go");
        else if (Walker->FocusedLadder()) Hint = bHoldingLadder || Walker->GetInventory()->GetHeldId().IsNone() ? TEXT("Right click: climb   Left click: pick up ladder") : TEXT("Right click: climb ladder");
        else if (Walker->GetInventory()->GetHeldId() == TEXT("blower")) Hint = TEXT("Left click: blower on / off   E: drop");
        else if (bHoldingLadder) Hint = TEXT("Left click: lean the ladder where you aim   E: drop");
        if (!Hint.IsEmpty())
        {
            float TW, TH;
            GetTextSize(Hint,TW,TH,Font);
            DrawRect(FLinearColor(0,0,0,.55f),W/2-TW/2-8,H/2+54,TW+16,TH+8);
            DrawText(Hint,FLinearColor(1,.9,.55f),W/2-TW/2,H/2+58,Font);
        }
    }

    // Hotbar.
    const UInventoryComponent* Bag = Walker->GetInventory();
    constexpr int32 Slots = 6;
    constexpr float Size = 64, Gap = 6;
    const float X0 = (W - (Slots*Size + (Slots-1)*Gap))/2, Y = H - Size - 22;
    for (int32 I=0;I<Slots;++I)
    {
        const float X = X0 + I*(Size+Gap);
        const bool bSelected = I == Bag->GetSelected();
        DrawRect(bSelected ? FLinearColor(1,1,1,.5f) : FLinearColor(0,0,0,.45f),X,Y,Size,Size);
        const FLinearColor Edge = bSelected ? FLinearColor(1,.9,.4f) : FLinearColor(1,1,1,.35f);
        const float Weight = bSelected ? 3.f : 1.f;
        DrawLine(X,Y,X+Size,Y,Edge,Weight); DrawLine(X,Y+Size,X+Size,Y+Size,Edge,Weight);
        DrawLine(X,Y,X,Y+Size,Edge,Weight); DrawLine(X+Size,Y,X+Size,Y+Size,Edge,Weight);
        DrawText(FString::FromInt(I+1),FLinearColor(1,1,1,.8f),X+5,Y+3,GEngine->GetSmallFont());
        if (!Bag->GetItems().IsValidIndex(I)) continue;
        const FItemStack& Stack = Bag->GetItems()[I];
        // Icon drawn from the same primitives as the held item, standing upright.
        TArray<FItemPart> Parts;
        ItemParts(Stack.Id,Parts);
        double Top = 1;
        for (const FItemPart& P : Parts) if (P.Shape != 4) Top = FMath::Max(Top,P.Place.Z + P.Size.Z/2);
        const float Scale = 46.f/Top;
        for (const FItemPart& P : Parts)
        {
            if (P.Shape == 4)   // leaf blower: a black nozzle, a yellow motor and a handle
            {
                const float Mid = Y + Size/2;
                DrawRect(FLinearColor(.06f,.06f,.07f,1),X+4,Mid-4,24,9);
                DrawRect(FLinearColor(.95f,.7f,0,1),X+27,Mid-8,15,17);
                DrawRect(FLinearColor(.06f,.06f,.07f,1),X+31,Mid-13,10,5);
                continue;
            }
            const float Wd = FMath::Max(2.f,P.Size.X*Scale), Ht = FMath::Max(2.f,P.Size.Z*Scale);
            DrawRect(FLinearColor::FromSRGBColor(FColor::FromHex(P.Hex)),X+Size/2-Wd/2,Y+Size-8-(P.Place.Z*Scale+Ht/2),Wd,Ht);
        }
        if (Stack.Count > 1)
            DrawText(FString::FromInt(Stack.Count),FLinearColor::White,X+Size-16,Y+Size-18,GEngine->GetSmallFont());
        if (bSelected)
            if (const FItemDef* Def = FindItem(Stack.Id))
            {
                float TW, TH;
                GetTextSize(Def->Label,TW,TH,Font);
                DrawText(Def->Label,FLinearColor::White,W/2-TW/2,Y-TH-8,Font);
            }
    }
}

#include "GoffMenu.h"
#include "TownPosts.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "HAL/PlatformTime.h"

void AGoffController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::Enter,IE_Pressed,this,&AGoffController::BeginChat);
    InputComponent->BindKey(EKeys::Slash,IE_Pressed,this,&AGoffController::BeginSlash);
}

namespace
{
    const FString TreeCommand = TEXT("/treecollision");
    const FString TreeAlias = TEXT("/treecollison");
    const FString Usage = TEXT("/treecollision on | off");
    const FString TimeUsage = TEXT("Usage   /timeset 2100  (24 hour time: 0000 to 2359)");
}

void AGoffController::ShowChoices()
{
    FString Hint=ChoiceUsage;
    Completion=ChoiceCommand+TEXT(" ");
    if (!CommandChoices.IsEmpty())
    {
        Hint=TEXT("Up/Down to select    Tab to complete    Enter to run");
        for (int32 I=0; I<CommandChoices.Num(); ++I)
            Hint+=(I==Choice ? TEXT("\n> ") : TEXT("\n   "))+CommandChoices[I];
        Completion=CommandChoices[FMath::Max(0,Choice)];
    }
    else if (auto Input=ChatInput.Pin(); Input && Input->GetText().ToString().TrimStartAndEnd().Len()>ChoiceCommand.Len())
    {
        Hint+=TEXT("    No match");
        Completion.Reset();
    }
    ChatHint=FText::FromString(Hint);
}

void AGoffController::UpdateHint(const FText& Text)
{
    const FString Typed = Text.ToString().TrimStart().ToLower();
    Completion.Reset();
    CommandChoices.Reset();
    Choice=-1;
    FString Hint = TEXT("SESSION     Enter to send     / commands     Esc to close");
    if (Typed.StartsWith(TEXT("/")))
    {
        Hint = TEXT("/give    /spawn    /tp    /pos    ") + Usage + TEXT("    /timeset 2100");
        for (const FString Cmd : {FString(TEXT("/give")),FString(TEXT("/spawn"))})
        {
            if (Typed.Len()>1 && Cmd.StartsWith(Typed) && Cmd!=Typed)
            {
                Completion=Cmd+TEXT(" ");
                ChatHint=FText::FromString(Cmd+TEXT("    Tab to complete"));
                return;
            }
            if (Typed==Cmd || Typed.StartsWith(Cmd+TEXT(" ")))
            {
                ChoiceCommand=Cmd;
                ChoiceUsage=Cmd==TEXT("/give") ? TEXT("/give [player] item") : TEXT("/spawn [player] vehicle or item");
                SupplyCommand(Cmd,Typed.Mid(Cmd.Len()),false);
                ShowChoices();
                return;
            }
        }
        if (Typed==TEXT("/tp") || Typed.StartsWith(TEXT("/tp ")))
        {
            ChoiceCommand=TEXT("/tp");
            ChoiceUsage=TEXT("/tp [player] address or mms");
            TravelHints(Typed.Mid(3),CommandChoices);
            if (!CommandChoices.IsEmpty()) Choice=0;
            ShowChoices();
            return;
        }
        if (Typed.StartsWith(TEXT("/time"))) { Completion = TEXT("/timeset "); Hint = TEXT("/timeset 2100  (24 hour time)    Tab to complete"); }
        else
        if (TreeCommand.StartsWith(Typed) || TreeAlias.StartsWith(Typed))
        {
            Completion = TreeCommand + TEXT(" ");
            Hint = Usage + TEXT("    Tab to complete");
        }
        else if (Typed.StartsWith(TreeCommand + TEXT(" ")) || Typed.StartsWith(TreeAlias + TEXT(" ")))
        {
            FString Cmd, Arg;
            Typed.Split(TEXT(" "),&Cmd,&Arg);
            Arg.TrimStartAndEndInline();
            Hint = Usage;
            for (const FString Option : {FString(TEXT("on")),FString(TEXT("off"))})
                if (Option.StartsWith(Arg))
                {
                    Completion = TreeCommand + TEXT(" ") + Option;
                    Hint += TEXT("    Tab: ") + Option;
                    break;
                }
        }
    }
    ChatHint = FText::FromString(Hint);
}

void AGoffController::BeginSlash()
{
    if (IsTyping()) return;
    BeginChat();
    if (!IsTyping()) return;
    // The key press may also arrive as a typed character: only add the slash if the box is still empty.
    GetWorldTimerManager().SetTimerForNextTick([Weak=TWeakObjectPtr<AGoffController>(this)]
    {
        if (!Weak.IsValid()) return;
        if (auto Input=Weak->ChatInput.Pin(); Input && Input->GetText().IsEmpty())
        {
            Input->SetText(FText::FromString(TEXT("/")));
            Input->GoTo(ETextLocation::EndOfDocument);
        }
    });
}

void AGoffController::BeginChat()
{
    auto* GI = Cast<UGoffGameInstance>(GetGameInstance());
    auto* View = GetWorld()->GetGameViewport();
    if (!View || !GI || GI->IsMenuOpen() || IsTyping() || !IsLocalController()) return;
    if (auto* Walker=Cast<AWalker>(GetPawn())) Walker->ReleaseScope();
    UpdateHint(FText::GetEmpty());
    HistoryAt = ChatHistory.Num();
    HistoryDraft.Reset();
    TSharedPtr<SEditableTextBox> Edit;
    ChatBox = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(24,96)
    [
        SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(.012f,.035f,.06f,.96f)).Padding(12)
        [
            SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
            [
                SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",14)).ColorAndOpacity(FLinearColor(.29f,.88f,.82f))
                .Text_Lambda([this]{ return ChatHint; })
            ]
            +SVerticalBox::Slot().AutoHeight()
            [
            SAssignNew(Edit,SEditableTextBox)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",18))
            .MinDesiredWidth(440)
            .HintText(FText::FromString(TEXT("Message everyone...")))
            .OnTextChanged_UObject(this,&AGoffController::UpdateHint)
            .OnKeyDownHandler(FOnKeyDown::CreateWeakLambda(this,[this](const FGeometry&,const FKeyEvent& Key)
            {
                if (Key.GetKey()==EKeys::Tab)
                {
                    if (auto Input=ChatInput.Pin(); Input && !Completion.IsEmpty())
                    {
                        Input->SetText(FText::FromString(Completion));
                        Input->GoTo(ETextLocation::EndOfDocument);
                    }
                    return FReply::Handled();
                }
                if (Key.GetKey()==EKeys::Up || Key.GetKey()==EKeys::Down)
                {
                    if (CommandChoices.Num()>1)
                    {
                        const int32 Count=CommandChoices.Num();
                        Choice=(Choice<0 ? (Key.GetKey()==EKeys::Up ? Count-1 : 0) :
                            (Choice+Count+(Key.GetKey()==EKeys::Up ? -1 : 1))%Count);
                        ShowChoices();
                        return FReply::Handled();
                    }
                    // Up and down walk through what was sent before. Down past the newest returns the unsent text.
                    auto Input=ChatInput.Pin();
                    if (!Input || ChatHistory.IsEmpty()) return FReply::Handled();
                    if (HistoryAt==ChatHistory.Num()) HistoryDraft=Input->GetText().ToString();
                    HistoryAt=FMath::Clamp(HistoryAt+(Key.GetKey()==EKeys::Up ? -1 : 1),0,ChatHistory.Num());
                    Input->SetText(FText::FromString(HistoryAt==ChatHistory.Num() ? HistoryDraft : ChatHistory[HistoryAt]));
                    Input->GoTo(ETextLocation::EndOfDocument);
                    return FReply::Handled();
                }
                if (Key.GetKey()!=EKeys::Escape) return FReply::Unhandled();
                CloseChat();
                return FReply::Handled();
            }))
            .OnTextCommitted_Lambda([Weak=TWeakObjectPtr<AGoffController>(this)](const FText& Text,ETextCommit::Type Reason)
            {
                if (!Weak.IsValid() || !Weak->IsTyping()) return;
                if (Reason==ETextCommit::OnEnter)
                {
                    const FString Sent=(Weak->Choice>=0 ? Weak->Completion : Text.ToString()).Left(160);
                    if (!Sent.TrimStartAndEnd().IsEmpty() && (Weak->ChatHistory.IsEmpty() || Weak->ChatHistory.Last()!=Sent))
                    {
                        Weak->ChatHistory.Add(Sent);
                        if (Weak->ChatHistory.Num()>50) Weak->ChatHistory.RemoveAt(0);
                    }
                    Weak->ServerChat(Sent);
                }
                Weak->CloseChat();
            })
        ]
        ]
    ];
    ChatInput=Edit;
    View->AddViewportWidgetContent(ChatBox.ToSharedRef(),50);
    FlushPressedKeys();
    SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Edit));
}

void AGoffController::CloseChat()
{
    if (!ChatBox) return;
    auto Box = MoveTemp(ChatBox);
    if (auto* View = GetWorld()->GetGameViewport()) View->RemoveViewportWidgetContent(Box.ToSharedRef());
    SetInputMode(FInputModeGameOnly());
}

// Two local game windows compete for the same GPU. Reduce the inactive window's
// render work without sleeping the listen server or touching saved preferences.
void AGoffController::BackgroundBudget(bool Enable)
{
    if (Enable==bBackgroundBudget) return;
    bBackgroundBudget=Enable;
    static const FName Tag(TEXT("GoffBackground"));
    auto Limit = [Enable](const TCHAR* Name,float Ceiling)
    {
        if (auto* Var=IConsoleManager::Get().FindConsoleVariable(Name))
        {
            if (!Enable) Var->Unset(ECVF_SetByCode,Tag);
            else if (Var->GetFloat()<=0 || Var->GetFloat()>Ceiling)
                Var->Set(Ceiling,ECVF_SetByCode,Tag);
        }
    };
    Limit(TEXT("r.ScreenPercentage"),60.f);
    Limit(TEXT("t.MaxFPS"),45.f);
    UE_LOG(LogTemp,Display,TEXT("Multiplayer background rendering %s"),Enable ? TEXT("on") : TEXT("off"));
}

void AGoffController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (IsLocalController() && !IsTyping())
        if (auto* GI=Cast<UGoffGameInstance>(GetGameInstance()))
        {
            if (WasInputKeyJustPressed(GoffSettings::Key(GoffSettings::EBind::Map)))
            {
                if (GI->bAtlas) GI->HideMenu(); else GI->OpenAtlas();
            }
            else if (GI->bAtlas)
            {
                if (WasInputKeyJustPressed(EKeys::Escape)) GI->HideMenu();
                else
                {
                    float X,Y;
                    if (GetMousePosition(X,Y))
                    {
                        const FVector2D Mouse(X,Y);
                        const bool Down=IsInputKeyDown(EKeys::LeftMouseButton);
                        if (Down && !GI->bAtlasDrag) GI->AtlasGrab=Mouse;
                        if (Down) GI->AtlasCenter-=(Mouse-GI->AtlasGrab)/GI->AtlasScale;
                        GI->bAtlasDrag=Down;
                        GI->AtlasGrab=Mouse;
                        int32 W,H;
                        GetViewportSize(W,H);
                        const double Wheel=(WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1 : 0)-(WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1 : 0);
                        if (Wheel!=0)
                        {
                            // Zoom about the cursor.
                            const FVector2D Half(W*.5,H*.5);
                            const FVector2D Under=GI->AtlasCenter+(Mouse-Half)/GI->AtlasScale;
                            GI->AtlasScale=FMath::Clamp(GI->AtlasScale*FMath::Pow(1.25,Wheel),.0004,.05);
                            GI->AtlasCenter=Under-(Mouse-Half)/GI->AtlasScale;
                        }
                    }
                    if (WasInputKeyJustPressed(EKeys::Home) || WasInputKeyJustPressed(EKeys::SpaceBar))
                        if (const APawn* P=GetPawn())
                        {
                            const AActor* A=P->GetAttachParentActor() ? P->GetAttachParentActor() : P;
                            GI->AtlasCenter=FVector2D(A->GetActorLocation());
                        }
                }
            }
        }
    // Held keys come from the configurable bindings (keyboard and controller).
    bShowPlayers = IsLocalController() && !IsTyping() &&
        (IsInputKeyDown(GoffSettings::Key(GoffSettings::EBind::Players)) || IsInputKeyDown(GoffSettings::Key(GoffSettings::EBind::PlayersPad)));
    if (IsLocalController() && !GetWorld()->IsPlayInEditor())
        BackgroundBudget(GetNetMode()!=NM_Standalone && !FApp::HasFocus());
}

void AGoffController::EndPlay(const EEndPlayReason::Type Reason)
{
    BackgroundBudget(false);
    if (IsLocalController())
        if (auto* GI=Cast<UGoffGameInstance>(GetGameInstance()); GI && GI->bAtlas) GI->HideMenu();
    CloseChat();
    Super::EndPlay(Reason);
}

void AGoffController::ServerChat_Implementation(const FString& Body)
{
    const double Now = FPlatformTime::Seconds();
    if (!PlayerState || Body.Len()>160) return;
    if (Now < NextChat) { ClientChat(TEXT("Please wait a moment before sending again.")); return; }
    auto Clean = [](FString S)
    {
        for (TCHAR& C : S) if (C < 32 || C==0x2028 || C==0x2029) C=' ';
        return S.TrimStartAndEnd();
    };
    const FString Message = Clean(Body);
    if (Message.IsEmpty()) return;
    NextChat = Now + .75;
    if (Message.StartsWith(TEXT("/")))
    {
        TArray<FString> Words;
        Message.ToLower().ParseIntoArrayWS(Words);
        if (Words.Num() && (Words[0]==TEXT("/give") || Words[0]==TEXT("/spawn")))
        {
            SupplyCommand(Words[0],Message.Mid(Words[0].Len()),true);
            return;
        }
        if (Words.Num() && Words[0]==TEXT("/tp"))
        {
            RequestTravel(Message.Mid(3));
            return;
        }
        if (Words.Num() && Words[0] == TEXT("/pos"))
        {
            // World position in centimeters, as the map data and the placement tables use it.
            if (APawn* Body = GetPawn())
            {
                const FVector At = Body->GetActorLocation();
                const FIntPoint Tile(FMath::FloorToInt(At.X/100800. + .5),FMath::FloorToInt(At.Y/100800. + .5));
                const FString Line = FString::Printf(TEXT("X=%.0f Y=%.0f Z=%.0f yaw=%.0f tile %d,%d"),At.X,At.Y,At.Z,Body->GetActorRotation().Yaw,Tile.X,Tile.Y);
                ClientCopy(Line);
                ClientChat(TEXT("pos  ") + Line + TEXT("   (copied to the clipboard)"));
            }
            else ClientChat(TEXT("No position: you have no body right now."));
            return;
        }
        if (Words.Num() && Words[0] == TEXT("/timeset"))
        {
            if (!IsLocalController()) { ClientChat(TEXT("Only the host can set the time.")); return; }
            FString Digits;
            if (Words.Num() == 2) for (TCHAR C : Words[1]) if (FChar::IsDigit(C)) Digits.AppendChar(C); else if (C != ':') { Digits.Reset(); break; }
            const int32 Number = Digits.IsEmpty() || Digits.Len() > 4 ? -1 : FCString::Atoi(*Digits);
            const int32 Hour = Digits.Len() <= 2 ? Number : Number/100, Minute = Digits.Len() <= 2 ? 0 : Number%100;
            auto* Clock = GetWorld()->GetGameState<AGoffEvents>();
            if (Number < 0 || Hour > 23 || Minute > 59 || !Clock) { ClientChat(TimeUsage); return; }
            Clock->SetClock(Hour + Minute/60.f);
            for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
                if (auto* Target=Cast<AGoffController>(It->Get())) Target->ClientChat(FString::Printf(TEXT("The time is %02d:%02d"),Hour,Minute));
            return;
        }
        if (Words.Num()!=2 || (Words[0]!=TreeCommand && Words[0]!=TreeAlias) ||
            (Words[1]!=TEXT("on") && Words[1]!=TEXT("off")))
        {
            ClientChat(TEXT("Usage   ") + Usage);
            return;
        }
        if (!IsLocalController())
        {
            ClientChat(TEXT("Only the host can change tree collision."));
            return;
        }
        TActorIterator<AForest> Forest(GetWorld());
        if (!Forest) { ClientChat(TEXT("No forest on this map.")); return; }
        Forest->SetTreeCollision(Words[1]==TEXT("on"));
        for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
            if (auto* Target=Cast<AGoffController>(It->Get())) Target->ClientChat(TEXT("Tree collision is ") + Words[1]);
        return;
    }
    const FString Line = Clean(PlayerState->GetPlayerName().Left(24)) + TEXT("  >  ") + Message;
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (auto* Target=Cast<AGoffController>(It->Get())) Target->ClientChat(Line);
}

void AGoffController::ClientCopy_Implementation(const FString& Text)
{
    FPlatformApplicationMisc::ClipboardCopy(*Text);
}

void AGoffController::ClientChat_Implementation(const FString& Line)
{
    if (Messages.Num()>=6) Messages.RemoveAt(0);
    Messages.Emplace(FPlatformTime::Seconds(),Line);
}

// Hold Tab to list everyone connected to the session.
void AGoffHUD::DrawPlayerList()
{
    auto* PC = Cast<AGoffController>(PlayerOwner);
    auto* GS = GetWorld()->GetGameState<AGameStateBase>();
    if (!PC || !Canvas || !GS || !PC->ShowingPlayers()) return;
    TArray<FString> Names;
    for (const APlayerState* State : GS->PlayerArray)
        if (State) Names.Add(State->GetPlayerName().Left(24));
    Names.Sort();
    UFont* Font = GEngine->GetMediumFont();
    constexpr float Scale = 1.3f;
    float SW, SH;
    GetTextSize(TEXT("Ag"),SW,SH,Font,Scale);
    const float Row = FMath::CeilToFloat(SH) + 6.f;
    const float PanelW = 360.f, PanelH = Row*(Names.Num()+1) + 24.f;
    const float X = Canvas->SizeX/2 - PanelW/2, Y = Canvas->SizeY*.18f;
    DrawRect(FLinearColor(.01,.02,.04,.85f),X,Y,PanelW,PanelH);
    DrawText(FString::Printf(TEXT("Players  (%d)"),Names.Num()),FLinearColor(.29f,.88f,.82f),X+14,Y+10,Font,Scale);
    for (int32 I=0; I<Names.Num(); ++I)
        DrawText(Names[I],FLinearColor::White,X+14,Y+10+Row*(I+1),Font,Scale);
}

void AGoffHUD::DrawSheets(FVector2D Screen,FVector2D Size,FVector2D Origin,double Scale)
{
    constexpr double Edge=AMapBoundary::TileSize;
    // Sharp sheets when zoomed in, light overview sheets for the corner map and wide views.
    const bool Detail=Scale>=.006;
    const int32 Res=Detail ? 2016 : 504;
    if (Res!=SheetRes) { TownSheets.Empty(); SheetRes=Res; }
    const FVector2D End=Origin+Size/Scale;
    const FIntPoint First(FMath::FloorToInt(Origin.X/Edge+.5),FMath::FloorToInt(Origin.Y/Edge+.5));
    const FIntPoint Last(FMath::FloorToInt(End.X/Edge+.5),FMath::FloorToInt(End.Y/Edge+.5));
    for (auto It=TownSheets.CreateIterator(); It; ++It)
        if (It.Key().X<First.X || It.Key().X>Last.X || It.Key().Y<First.Y || It.Key().Y>Last.Y)
            It.RemoveCurrent();
    for (int32 I=First.X; I<=Last.X; ++I)
    for (int32 J=First.Y; J<=Last.Y; ++J)
    {
        const FIntPoint Cell(I,J);
        if (!TownSheets.Contains(Cell))
        {
            auto& Sheet=TownSheets.Add(Cell,nullptr);
            TArray<uint8> Rgb;
            const FString File=FPaths::ProjectContentDir()/TEXT("OpenGoffstown/LocalGIS/Atlas")/
                FString::Printf(TEXT("Tile_%d_%d%s.bin"),I,J,Detail ? TEXT("") : TEXT("_lo"));
            if (!FFileHelper::LoadFileToArray(Rgb,*File) || Rgb.Num()!=Res*Res*3) continue;
            TArray<FColor> Pixels;
            Pixels.SetNumUninitialized(Res*Res);
            for (int32 K=0; K<Pixels.Num(); ++K) Pixels[K]=FColor(Rgb[K*3],Rgb[K*3+1],Rgb[K*3+2],255);
            Sheet=UTexture2D::CreateTransient(Res,Res,PF_B8G8R8A8);
            Sheet->Filter=TF_Bilinear;
            Sheet->AddressX=TA_Clamp;
            Sheet->AddressY=TA_Clamp;
            auto& Data=Sheet->GetPlatformData()->Mips[0].BulkData;
            FMemory::Memcpy(Data.Lock(LOCK_READ_WRITE),Pixels.GetData(),Pixels.Num()*sizeof(FColor));
            Data.Unlock();
            Sheet->UpdateResource();
        }
        if (auto* Sheet=TownSheets.FindRef(Cell).Get())
        {
            const FVector2D Corner((I-.5)*Edge,(J-.5)*Edge);
            const FVector2D A=Corner.ComponentMax(Origin);
            const FVector2D B=(Corner+FVector2D(Edge,Edge)).ComponentMin(End);
            const FVector2D UV=(A-Corner)/Edge, Extent=B-A;
            if (Extent.X<=0 || Extent.Y<=0) continue;
            const FVector2D Pos=Screen+(A-Origin)*Scale;
            DrawTexture(Sheet,Pos.X,Pos.Y,Scale*Extent.X,Scale*Extent.Y,UV.X,UV.Y,Extent.X/Edge,Extent.Y/Edge);
        }
    }
}

namespace
{
    struct FAddress { FString Text; FVector2D At; };
    struct FStreet { FString Name; FVector2D At; };

    // Every mailbox in the town, as "number street", plus one label spot per street.
    const TArray<FAddress>& Addresses()
    {
        static const TArray<FAddress> Table=[]{
            TArray<FAddress> Result;
            struct FPilot { const TCHAR* Number; double X,Y,Yaw; };
            constexpr FPilot Pilot[]={
#include "Mailboxes.inc"
            };
            for (const auto& P : Pilot) Result.Add({FString(P.Number)+TEXT(" Alene Lane"),FVector2D(P.X,P.Y)});
            for (const auto& P : TownPosts) Result.Add({FString(P.Number)+TEXT(" ")+P.Street,FVector2D(P.X,P.Y)});
            return Result;
        }();
        return Table;
    }

    const TArray<FStreet>& Streets()
    {
        static const TArray<FStreet> Table=[]{
            TMap<FString,TArray<FVector2D>> Groups;
            for (const auto& A : Addresses())
            {
                FString Number,Name;
                A.Text.Split(TEXT(" "),&Number,&Name);
                Groups.FindOrAdd(Name).Add(A.At);
            }
            TArray<FStreet> Result;
            for (const auto& Group : Groups)
            {
                FVector2D Mean=FVector2D::ZeroVector;
                for (const auto& P : Group.Value) Mean+=P;
                Mean/=Group.Value.Num();
                // The mean can fall off a curved street: label the mailbox nearest to it.
                FVector2D Best=Group.Value[0];
                for (const auto& P : Group.Value) if (FVector2D::DistSquared(P,Mean)<FVector2D::DistSquared(Best,Mean)) Best=P;
                Result.Add({Group.Key,Best});
            }
            return Result;
        }();
        return Table;
    }
}

bool AGoffHUD::DrawAtlas()
{
    auto* GI=Cast<UGoffGameInstance>(GetGameInstance());
    APawn* Pawn=GetOwningPawn();
    if (!GI || !GI->bAtlas || !Canvas || !Pawn) return false;
    const float W=Canvas->SizeX, H=Canvas->SizeY;
    UFont* Font=GEngine->GetMediumFont();
    const double Scale=GI->AtlasScale;
    const FVector2D Origin=GI->AtlasCenter-FVector2D(W,H)*.5/Scale;
    DrawRect(FLinearColor(.01,.02,.04,1),0,0,W,H);
    DrawSheets(FVector2D::ZeroVector,FVector2D(W,H),Origin,Scale);
    auto Point=[&](FVector P){return (FVector2D(P.X,P.Y)-Origin)*Scale;};
    auto OnScreen=[&](FVector2D P){return P.X>0 && P.Y>0 && P.X<W && P.Y<H;};
    const AActor* Anchor=Pawn->GetAttachParentActor() ? Pawn->GetAttachParentActor() : Pawn;
    for (TActorIterator<AWalker> It(GetWorld());It;++It)
    {
        if (*It==Pawn || !It->GetPlayerState() || It->GetAttachParentActor()==Anchor) continue;
        const auto Dot=Point(It->GetActorLocation());
        if (!OnScreen(Dot)) continue;
        DrawRect(FLinearColor(.1,.8,1),Dot.X-5,Dot.Y-5,10,10);
        DrawText(It->GetPlayerState()->GetPlayerName(),FLinearColor::White,Dot.X+8,Dot.Y-8,Font,1.f);
    }
    auto Label=[&](const FString& Text,FVector2D At,FLinearColor Color,float TextScale)
    {
        float TW,TH;
        GetTextSize(Text,TW,TH,Font,TextScale);
        At.X-=TW*.5f;
        At.Y-=TH*.5f;
        DrawText(Text,FLinearColor::Black,At.X+1.5f,At.Y+1.5f,Font,TextScale);
        DrawText(Text,FLinearColor::Black,At.X-1.5f,At.Y-1.5f,Font,TextScale);
        DrawText(Text,Color,At.X,At.Y,Font,TextScale);
    };
    if (Scale>=.0012)
        for (const auto& S : Streets())
        {
            const auto At=Point(FVector(S.At.X,S.At.Y,0));
            if (At.X>-200 && At.Y>-50 && At.X<W+200 && At.Y<H+50)
                Label(S.Name,At+FVector2D(0,-16),FLinearColor(1,.95,.7),Scale>=.004 ? 1.3f : 1.f);
        }
    // Mailboxes: dots once zoomed in, numbers closer still, and a tooltip under the cursor.
    const FAddress* Hover=nullptr;
    float X,Y;
    const bool HaveMouse=PlayerOwner && PlayerOwner->GetMousePosition(X,Y);
    const FVector2D Mouse(X,Y);
    double Nearest=24*24;
    if (Scale>=.003)
        for (const auto& A : Addresses())
        {
            const auto Dot=Point(FVector(A.At.X,A.At.Y,0));
            if (!OnScreen(Dot)) continue;
            DrawRect(FLinearColor::Black,Dot.X-4,Dot.Y-4,8,8);
            DrawRect(FLinearColor(.95,.35,.3),Dot.X-3,Dot.Y-3,6,6);
            if (Scale>=.012)
            {
                FString Number,Name;
                A.Text.Split(TEXT(" "),&Number,&Name);
                Label(Number,Dot+FVector2D(0,14),FLinearColor::White,1.f);
            }
            const double Gap=FVector2D::DistSquared(Dot,Mouse);
            if (HaveMouse && Gap<Nearest) { Nearest=Gap; Hover=&A; }
        }
    if (Hover)
    {
        const auto Dot=Point(FVector(Hover->At.X,Hover->At.Y,0));
        DrawRect(FLinearColor::White,Dot.X-6,Dot.Y-6,12,12);
        DrawRect(FLinearColor(1,.35,.3),Dot.X-4,Dot.Y-4,8,8);
        float TW,TH;
        GetTextSize(Hover->Text,TW,TH,Font,1.5f);
        const float BX=FMath::Clamp(Mouse.X+18,0.f,W-TW-24), BY=FMath::Clamp(Mouse.Y+18,0.f,H-TH-16);
        DrawRect(FLinearColor(.01,.02,.04,.95f),BX,BY,TW+24,TH+14);
        DrawText(Hover->Text,FLinearColor::White,BX+12,BY+7,Font,1.5f);
    }
    // Mountain View Middle School (the school corridor ends there).
    const auto School=Point(FVector(143600,150820,0));
    if (OnScreen(School))
    {
        DrawRect(FLinearColor::Black,School.X-7,School.Y-7,14,14);
        DrawRect(FLinearColor(.95,.8,.1),School.X-5,School.Y-5,10,10);
        DrawText(TEXT("Mountain View Middle School"),FLinearColor::White,School.X+12,School.Y-10,Font,1.2f);
    }
    const auto P=Point(Anchor->GetActorLocation());
    const FVector2D D=FVector2D(Anchor->GetActorForwardVector()).GetSafeNormal();
    for (double Sign:{-1.,1.})
    {
        const auto A=P+D*16., B=P-D*9.+FVector2D(-D.Y,D.X)*Sign*11.;
        DrawLine(A.X,A.Y,B.X,B.Y,FLinearColor::Black,8);
        DrawLine(A.X,A.Y,B.X,B.Y,FLinearColor(1,.65,.04),4);
    }
    DrawText(TEXT("N"),FLinearColor::White,W-40,20,Font,1.6f);
    DrawText(FString::Printf(TEXT("TOWN MAP     Drag to pan     Wheel to zoom     Space to find yourself     [%s] or Esc to close"),
        *GoffSettings::Key(GoffSettings::EBind::Map).GetDisplayName().ToString()),FLinearColor::White,24,H-48,Font,1.3f);
    return true;
}

void AGoffHUD::DrawMapAndChat()
{
    auto* PC = Cast<AGoffController>(PlayerOwner);
    auto* GI = Cast<UGoffGameInstance>(GetGameInstance());
    APawn* Pawn = GetOwningPawn();
    if (!PC || !Canvas || !Pawn || !GI || (GI->IsMenuOpen() && !GI->bMovingMap)) return;
    const float W=Canvas->SizeX, H=Canvas->SizeY;
    UFont* Font=GEngine->GetMediumFont();
    constexpr float ChatScale=1.45f;
    float SampleWidth,SampleHeight;
    GetTextSize(TEXT("Ag"),SampleWidth,SampleHeight,Font,ChatScale);
    const float Row=FMath::CeilToFloat(SampleHeight)+6.f;
    // While typing, stay clear of the chat box (24 px padding, 96 px from the bottom, about 130 px tall at 1080p).
    // The chat box is a Slate widget, so its size and bottom margin follow the viewport's DPI scale.
    const float Dpi=GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(Canvas->SizeX,Canvas->SizeY));
    float Y=H-(PC->IsTyping() ? 225*FMath::Max(Dpi,1.f) : 122)-Row;
    for (int32 I=PC->Messages.Num()-1; I>=0; --I)
    {
        const auto& Entry=PC->Messages[I];
        if (!PC->IsTyping() && FPlatformTime::Seconds()-Entry.Key>12) break;
        FString Rest=Entry.Value;
        TArray<FString> Lines;
        while (!Rest.IsEmpty())
        {
            int32 Count=Rest.Len();
            float Width, Height;
            GetTextSize(Rest,Width,Height,Font,ChatScale);
            while (Width>W*.41f && Count>1)
            {
                Count=FMath::Max(1,Count*3/4);
                GetTextSize(Rest.Left(Count),Width,Height,Font,ChatScale);
            }
            Lines.Add(Rest.Left(Count));
            Rest.RightChopInline(Count);
        }
        for (int32 J=Lines.Num()-1; J>=0; --J)
        {
            if (Y<12) break;
            DrawRect(FLinearColor(.01,.02,.04,.80),20,Y,W*.42f+12,Row);
            DrawText(Lines[J],FLinearColor::White,26,Y+3,Font,ChatScale);
            Y-=Row;
        }
        if (Y<100) break;
    }
    if (!PC->IsTyping()) DrawText(FString::Printf(TEXT("[Enter]  Chat     [%s]  Map"),*GoffSettings::Key(GoffSettings::EBind::Map).GetDisplayName().ToString()),FLinearColor::White,24,H-110,Font,ChatScale);
    if (!GetWorld()->GetMapName().Contains(TEXT("AleneTown"))) return;
    const FVector2D Position=GI->bMovingMap ? GI->MapPreview : GoffSettings::MapPosition;
    const float Size=GoffSettings::MapSize(H);
    const float X=24+Position.X*(W-Size-48), Top=24+Position.Y*(H-Size-48);
    const AActor* Anchor=Pawn->GetAttachParentActor() ? Pawn->GetAttachParentActor() : Pawn;
    const FVector Location=Anchor->GetActorLocation();
    constexpr double Span=42000;
    const FVector2D Origin(Location.X-Span/2,Location.Y-Span/2);
    DrawRect(FLinearColor(.01,.02,.04,.92),X-4,Top-4,Size+8,Size+8);
    auto Point=[&](FVector P){return FVector2D(X+Size*(P.X-Origin.X)/Span,Top+Size*(P.Y-Origin.Y)/Span);};
    DrawSheets(FVector2D(X,Top),FVector2D(Size,Size),Origin,Size/Span);
    for (TActorIterator<AWalker> It(GetWorld());It;++It)
    {
        if (*It==Pawn || !It->GetPlayerState() || It->GetAttachParentActor()==Anchor) continue;
        const auto Dot=Point(It->GetActorLocation());
        if (Dot.X>X && Dot.Y>Top && Dot.X<X+Size && Dot.Y<Top+Size)
            DrawRect(FLinearColor(.1,.8,1),Dot.X-3,Dot.Y-3,6,6);
    }
    DrawText(TEXT("N"),FLinearColor::White,X+6,Top+4,Font);
    const auto P=Point(Location);
    const FVector2D D=FVector2D(Anchor->GetActorForwardVector()).GetSafeNormal();
    for (double Sign:{-1.,1.})
    {
        const auto A=P+D*9., B=P-D*5.+FVector2D(-D.Y,D.X)*Sign*6.;
        DrawLine(A.X,A.Y,B.X,B.Y,FLinearColor::Black,6);
        DrawLine(A.X,A.Y,B.X,B.Y,FLinearColor(1,.65,.04),3);
    }
}

void AGoffController::BeginPlay()
{
    Super::BeginPlay();
#if WITH_EDITOR
    if (IsLocalController() && FParse::Param(FCommandLine::Get(),TEXT("CheckPaintball")))
    {
        FTimerHandle Check;
        GetWorldTimerManager().SetTimer(Check,FTimerDelegate::CreateWeakLambda(this,[this,Started=false,Delay=0]() mutable
        {
            auto* State = GetWorld()->GetGameState<AGoffEvents>();
            auto* Me = Cast<AWalker>(GetPawn());
            if (!State || !Me) return;
            if (auto* GI=Cast<UGoffGameInstance>(GetGameInstance()); GI && GI->IsMenuOpen()) GI->HideMenu();
            if (HasAuthority() && !Started)
            {
                if (!State->StartPaintball(this).IsEmpty()) return;
                // Start at the real bases, then bring the shooter into range for the test.
                for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
                    if (*It != Me && It->EventTeam)
                    {
                        UE_LOG(LogTemp,Display,TEXT("PaintBases Red=%s Blue=%s"),*Me->GetActorLocation().ToString(),*It->GetActorLocation().ToString());
                        if (FVector::Dist2D(Me->GetActorLocation(),FVector(5900,4315,0))>550 ||
                            Me->GetActorLocation().Z>3800 || FVector::Dist2D(It->GetActorLocation(),FVector(5900,16470,0))>550)
                            UE_LOG(LogTemp,Error,TEXT("Incorrect team base"));
                        Me->TeleportTo(It->GetActorLocation()+FVector(-650,0,30),FRotator::ZeroRotator);
                        if (!It->TeleportTo(It->GetActorLocation()+FVector(250,0,60),It->GetActorRotation()))
                            UE_LOG(LogTemp,Error,TEXT("Could not leave base"));
                    }
                Started = true;
                return;
            }
            if (State->Active() && State->Red+State->Blue==1 && ++Delay<=11)
            {
                if (Delay==2 && HasAuthority()) State->Fire(Me);
                if (Delay==5)
                {
                    if (!HasAuthority()) Me->TogglePerspective();
                    Me->UseOrScope();
                    bool OK=Me->ScopePower()==2;
                    Me->ScrollWheel(-1);
                    OK &= Me->ScopePower()==4;
                    Me->ScrollWheel(-1);
                    Me->ScrollWheel(-1);
                    OK &= Me->ScopePower()==8;
                    Me->ScrollWheel(1);
                    FMinimalViewInfo POV;
                    Me->CalcCamera(0,POV);
                    OK &= Me->ScopePower()==4 && POV.Location.Equals(Me->GetPawnViewLocation(),.1) &&
                        POV.Rotation.Equals(GetControlRotation(),.1) && FMath::IsNearlyEqual(POV.FOV,28.0725f,.1f);
                    UE_LOG(LogTemp,Display,TEXT("PaintScope zoom=%d fov=%.2f"),OK,POV.FOV);
                }
                if (Delay==8)
                {
                    Me->ReleaseScope();
                    FMinimalViewInfo POV;
                    Me->CalcCamera(0,POV);
                    const bool OK=Me->ScopePower()==1 && Me->IsChasing()==!HasAuthority() && POV.FOV>80;
                    UE_LOG(LogTemp,Display,TEXT("PaintScope restore=%d"),OK);
                    if (!HasAuthority()) Me->TogglePerspective();
                }
                if (Delay==4 || Delay==10)
                    for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
                        if (It->EventTeam==2)
                            UE_LOG(LogTemp,Display,TEXT("PaintProtection step=%d active=%d base=%d"),Delay,
                                It->ProtectedUntil>State->GetServerWorldTimeSeconds(),FVector::Dist2D(It->GetActorLocation(),FVector(5900,16470,0))<100);
                FString Capture;
                if (Delay==4 && FParse::Value(FCommandLine::Get(),TEXT("PaintCapture="),Capture))
                    FScreenshotRequest::RequestScreenshot(Capture,false,false);
                if (Delay==6 && FParse::Value(FCommandLine::Get(),TEXT("PaintCapture="),Capture))
                    FScreenshotRequest::RequestScreenshot(Capture.Replace(TEXT(".png"),TEXT("-scope.png")),false,false);
                UE_LOG(LogTemp,Display,TEXT("PaintWear step=%d marks=%d"),Delay,State->LiveMarks());
                return;
            }
            if (HasAuthority() && State->Active())
                for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
                    if (It->EventTeam && *It != Me)
                    {
                        SetControlRotation((It->GetActorLocation()-Me->GetPawnViewLocation()).Rotation());
                        const int32 Before=State->Red+State->Blue;
                        State->Fire(Me);
                        if (State->Red+State->Blue!=Before) UE_LOG(LogTemp,Error,TEXT("Instant paintball hit"));
                        break;
                    }
            if (!State->Active() && State->LiveMarks()) UE_LOG(LogTemp,Error,TEXT("Paint cleanup failed"));
            UE_LOG(LogTemp,Display,TEXT("PaintCheck team=%d live=%d score=%d result=%s"),
                Me->EventTeam,State->Active(),State->Red+State->Blue,*State->Result);
        }),.65f,true);
        return;
    }
    if (!IsLocalController() || !FParse::Param(FCommandLine::Get(),TEXT("CheckRideNet"))) return;
    FTimerHandle Timer;
    GetWorldTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(this,
        [this,Step=0,Car=TWeakObjectPtr<AGoffCar>(),Guest=TWeakObjectPtr<AWalker>(),Start=FVector::ZeroVector]() mutable
    {
        auto* Me=Cast<AWalker>(GetPawn());
        if (!Me || Step>100) return;
        if (auto* GI=Cast<UGoffGameInstance>(GetGameInstance()); GI && GI->IsMenuOpen()) GI->HideMenu();
        if (HasAuthority() && Step==60)
        {
            UpdateHint(FText::FromString(TEXT("/")));
            UE_LOG(LogTemp,Display,TEXT("RideNet completion %s"),*Completion);
            ServerChat(TEXT("/treecollison off"));
        }
        if (HasAuthority() && Step==78) ServerChat(TEXT("/treecollision on"));
        if (HasAuthority() ? (Step==70 || Step==88) : (Step==46 || Step==64))
            for (TActorIterator<AForest> Forest(GetWorld()); Forest; ++Forest)
                UE_LOG(LogTemp,Display,TEXT("RideNet trees %d"),Forest->GetActorEnableCollision());
        if (!HasAuthority())
        {
            if (!Step && !Me->GetAttachParentActor()) return;
            if (!Step) ServerChat(TEXT("ride check"));
            if (Step<2 && Me->GetAttachParentActor())
            {
                if (!Step) UE_LOG(LogTemp,Display,TEXT("RideNet moving damping %.2f"),CastChecked<AGoffCar>(Me->GetAttachParentActor())->GetMesh()->GetLinearDamping());
                Step=1;
                return;
            }
            if (++Step==6)
            {
                UE_LOG(LogTemp,Display,TEXT("RideNet guest %s chat=%d"),*Me->GetActorLocation().ToString(),Messages.Num());
            }
            if (Step==9) Me->ServerUse();
            if (Step==13)
            {
                UE_LOG(LogTemp,Display,TEXT("RideNet reboard %d"),Me->GetAttachParentActor()!=nullptr);
                if (Me->GetAttachParentActor()) Me->ServerUse();
            }
            if (Step==32 || Step==70)
                UE_LOG(LogTemp,Display,TEXT("RideNet interior guest %s %s"),*GetNameSafe(Me->GetMovementBaseObject()),*Me->GetActorLocation().ToString());
            return;
        }
        if (!Step)
        {
            for (TActorIterator<AWalker> It(GetWorld());It;++It)
                if (!It->IsLocallyControlled() && It->GetController()) Guest=*It;
            if (!Guest.IsValid() || !Guest->GetController()->IsPlayerController()) return;
            for (TActorIterator<AGoffCar> It(GetWorld());It;++It)
                if (It->IsA<AGoffQ5>()) { Car=*It; break; }
            if (!Car.IsValid()) return;
            Start=Car->GetActorLocation();
            Me->SetActorLocation(Start-Car->GetActorRightVector()*200);
            Guest->SetActorLocation(Start+Car->GetActorRightVector()*200);
            Car->Enter(Me);
            Car->Enter(Guest.Get());
        }
        if (!Car.IsValid() || !Guest.IsValid()) return;
        ++Step;
        if (Step==10) Car->GetMesh()->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*800);
        if (Step==25)
        {
            UE_LOG(LogTemp,Display,TEXT("RideNet distance %.1f"),FVector::Dist(Start,Car->GetActorLocation()));
            Car->Exit(Guest.Get());
        }
        if (Step==48 && !Guest->GetAttachParentActor())
        {
            for (TActorIterator<APilotHome> It(GetWorld()); It; ++It)
            {
                const FVector Foyer=It->GetActorTransform().TransformPosition(FVector(0,80,100));
                Guest->SetActorLocation(Foyer,false,nullptr,ETeleportType::TeleportPhysics);
                Guest->ClientResumeWalking(Foyer,FRotator::ZeroRotator);
                break;
            }
        }
        if (Step==56 || Step==94)
            UE_LOG(LogTemp,Display,TEXT("RideNet interior host %s %s"),*GetNameSafe(Guest->GetMovementBaseObject()),*Guest->GetActorLocation().ToString());
        if (Step==96)
        {
            Car->SetActorLocationAndRotation(FVector(4550,6300,3440),FRotator(0,90,0),false,nullptr,ETeleportType::TeleportPhysics);
            Guest->SetActorLocation(Car->GetActorLocation()+Car->GetActorRightVector()*200);
            Car->Enter(Guest.Get());
        }
        if (Step==100) Car->GetMesh()->SetPhysicsLinearVelocity(FVector(0,4000,-170));
        if (Step==30) UE_LOG(LogTemp,Display,TEXT("RideNet host %s chat=%d"),*Guest->GetActorLocation().ToString(),Messages.Num());
    }),.2f,true);
#endif
}
