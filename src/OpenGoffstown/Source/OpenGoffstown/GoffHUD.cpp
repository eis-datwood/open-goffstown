#include "GoffHUD.h"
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
        const FString Name = Other->GetPlayerState()->GetPlayerName();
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

void AGoffHUD::DrawHUD()
{
    Super::DrawHUD();
    DrawNameTags();
    if (auto* Car = Cast<AGoffCar>(GetOwningPawn()); Car && Canvas)
    {
        const FString Speed = FString::Printf(TEXT("%d km/h     WASD drive   Space handbrake   H lights   V view   R unstick   T return to parking spot   F exit (passenger: right click)"),FMath::RoundToInt(Car->SpeedKmh()));
        DrawText(Speed,FLinearColor::White,Canvas->SizeX/2-190,Canvas->SizeY-60,GEngine->GetMediumFont());
        return;
    }
    auto* Walker = Cast<AWalker>(GetOwningPawn());
    if (!Walker || !Canvas) return;
    UFont* Font = GEngine->GetMediumFont();
    const float W = Canvas->SizeX, H = Canvas->SizeY;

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
        for (const FItemPart& P : Parts) Top = FMath::Max(Top,P.Place.Z + P.Size.Z/2);
        const float Scale = 46.f/Top;
        for (const FItemPart& P : Parts)
        {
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
