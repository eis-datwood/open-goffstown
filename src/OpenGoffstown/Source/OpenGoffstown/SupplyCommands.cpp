#include "GoffHUD.h"
#include "CommandTarget.h"
#include "Exploration.h"
#include "Inventory.h"
#include "GoffCar.h"
#include "GoffEvents.h"
#include "EngineUtils.h"

namespace GoffSupply
{
    struct FOption
    {
        FString Id,Label;
        UClass* Vehicle=nullptr;
        FVector Extent=FVector(60,45,30);
        double Lift=0;
    };

    TArray<FOption> Options(bool Spawn)
    {
        TArray<FOption> List;
        if (Spawn)
        {
            List.Add(FOption{TEXT("q5"),TEXT("Audi Q5"),AGoffQ5::StaticClass(),FVector(265,125,115),90});
            List.Add(FOption{TEXT("buggy"),TEXT("Offroad"),AGoffCar::StaticClass(),FVector(260,140,145),120});
            List.Add(FOption{TEXT("bike"),TEXT("Sport bike"),AGoffSportBike::StaticClass(),FVector(140,65,95),70});
        }
        for (const auto& Item : GoffItemCatalog())
        {
            if (FCString::Stricmp(Item.Id,TEXT("fists"))==0) continue;
            FOption Entry{Item.Id,Item.Label};
            if (Entry.Id==TEXT("ladder")) Entry.Extent=FVector(175,55,30);
            List.Add(Entry);
        }
        return List;
    }

    // Check the whole parking space, including the four corners on uneven terrain.
    bool Place(AWalker* Walker,const FOption& Option)
    {
        UWorld* World=Walker->GetWorld();
        const FVector Origin=Walker->GetActorLocation();
        const FRotator Facing(0,Walker->GetControlRotation().Yaw,0);
        const FVector Forward=Facing.Vector(),Right=Facing.RotateVector(FVector::RightVector);
        const FVector Size=Option.Extent;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(SupplySpot),false);
        auto Floor=[&](FVector At,double& Z)
        {
            FHitResult Hit;
            if (!World->LineTraceSingleByChannel(Hit,At+FVector(0,0,70),At-FVector(0,0,260),ECC_Visibility,Query)
                || Hit.ImpactNormal.Z<.94 || !Hit.GetComponent() || Hit.GetComponent()->GetCollisionObjectType()!=ECC_WorldStatic
                || FMath::Abs(Hit.ImpactPoint.Z-Origin.Z+90)>85) return false;
            Z=Hit.ImpactPoint.Z;
            return true;
        };
        for (double Extra : {0.,180.,360.})
            for (FVector Offset : {Right,-Right,Forward,-Forward,Forward+Right,Forward-Right,-Forward+Right,-Forward-Right})
            {
                const double Radius=Option.Vehicle ? 400 : (Option.Id==TEXT("ladder") ? 240 : 125);
                FVector Center=Origin+Offset.GetSafeNormal()*(Radius+Extra);
                double Ground=0;
                if (!Floor(Center,Ground)) continue;
                bool Clear=true;
                double High=Ground;
                for (double X : {-Size.X,Size.X})
                    for (double Y : {-Size.Y,Size.Y})
                    {
                        double Z=0;
                        if (!Floor(Center+Forward*X+Right*Y,Z) || FMath::Abs(Z-Ground)>35) Clear=false;
                        High=FMath::Max(High,Z);
                    }
                if (!Clear) continue;
                Center.Z=High+Size.Z+5;
                if (World->OverlapBlockingTestByChannel(Center,Facing.Quaternion(),ECC_Vehicle,
                    FCollisionShape::MakeBox(Size),Query)) continue;
                Center.Z=Ground+Option.Lift;
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
                if (Option.Vehicle)
                {
                    if (World->SpawnActor<AGoffCar>(Option.Vehicle,Center,Facing,Params)) return true;
                }
                else if (auto* Pickup=World->SpawnActor<APickup>(Center,FRotator(0,Facing.Yaw+90,0),Params))
                {
                    Pickup->Init(FName(*Option.Id),true);
                    return true;
                }
            }
        return false;
    }
}

void AGoffController::SupplyCommand(const FString& Command,const FString& Query,bool Execute)
{
    if (Execute && (!HasAuthority() || !IsLocalController()))
    {
        Say(TEXT("Only the host can give items or spawn vehicles and pickups."));
        return;
    }
    const bool Spawn=Command==TEXT("/spawn");
    FGoffCommandTarget Args(GetWorld(),Query);
    if (Args.Duplicate)
    {
        if (Execute) Say(TEXT("Multiple players have that name."));
        return;
    }
    if (Args.Key==TEXT("motorcycle")) Args.Key=TEXT("bike");
    if (Args.Key==TEXT("car") || Args.Key==TEXT("off-road")) Args.Key=TEXT("buggy");
    const auto Options=GoffSupply::Options(Spawn);
    FString Prefix=Command+TEXT(" ");
    if (Args.Target) Prefix+=Args.Target->GetPlayerName()+TEXT(" ");
    const GoffSupply::FOption* Selected=nullptr;
    for (const auto& Option : Options)
    {
        const bool Exact=Option.Id.Equals(Args.Key,ESearchCase::IgnoreCase) || Option.Label.Equals(Args.Key,ESearchCase::IgnoreCase);
        if (Exact) Selected=&Option;
        if (!Execute && (Args.Key.IsEmpty() || Option.Id.StartsWith(Args.Key) || Option.Label.StartsWith(Args.Key)))
        {
            if (Exact) CommandChoices.Reset();
            if (CommandChoices.Num()<5) CommandChoices.Add(Prefix+Option.Id);
            if (Exact) break;
        }
    }
    if (!Execute)
    {
        if (!Args.Key.IsEmpty() && !CommandChoices.IsEmpty()) Choice=0;
        return;
    }
    if (!Selected)
    {
        Say(Spawn ? TEXT("Use /spawn [player] q5, buggy, bike or an item.") :
            TEXT("Use /give [player] hammer, bat, flashlight, ladder or blower."));
        return;
    }
    auto* PC=Args.Target ? Cast<AGoffController>(Args.Target->GetPlayerController()) : this;
    auto* Walker=PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
    if (!Walker || Walker->IsDowned() || Walker->IsClimbing() || Walker->GetAttachParentActor() || PC->TravelSource.IsSet())
    {
        Say(TEXT("The player must be on foot and ready."));
        return;
    }
    if (auto* Events=GetWorld()->GetGameState<AGoffEvents>(); Events && Events->Active())
    {
        Say(TEXT("Wait until the event ends."));
        return;
    }
    if (Spawn)
    {
        if (!GoffSupply::Place(Walker,*Selected))
        {
            Say(TEXT("No clear space nearby. Try flatter, open ground."));
            return;
        }
    }
    else Walker->GetInventory()->Add(FName(*Selected->Id));
    const FString Result=(Spawn ? TEXT("Spawned ") : TEXT("Gave "))+Selected->Label;
    Say(Result+(Spawn ? TEXT(" near ") : TEXT(" to "))+PC->PlayerState->GetPlayerName());
    if (PC!=this) PC->Say(Result+(Spawn ? TEXT(" nearby.") : TEXT(" to you.")));
}

#if WITH_EDITOR
static FAutoConsoleCommandWithWorld SupplyCheck(TEXT("GoffTestSupplies"),
    TEXT("Check item grants, pickups and vehicle spawns in a standalone game."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone) return;
    if (auto* PC=Cast<AGoffController>(World->GetFirstPlayerController())) PC->CheckSupplies();
}));

void AGoffController::CheckSupplies()
{
    auto* Walker=Cast<AWalker>(GetPawn());
    if (!Walker) return;
    const FString Name=PlayerState->GetPlayerName();
    auto Run=[&](FString Line)
    {
        NextChat=0;
        ServerChat(Line);
    };
    auto Count=[&](UClass* Type)
    {
        int32 N=0;
        for (TActorIterator<AActor> It(GetWorld(),Type); It; ++It)
            if (It->GetClass()==Type) ++N;
        return N;
    };
    int32 Failures=0;
    UpdateHint(FText::FromString(TEXT("/give")));
    if (CommandChoices.Num()!=5 || Choice!=-1) ++Failures;
    UE_LOG(LogTemp,Display,TEXT("Supply check give choices=%d"),CommandChoices.Num());
    UpdateHint(FText::FromString(TEXT("/spawn")));
    if (CommandChoices.Num()!=5 || Choice!=-1) ++Failures;
    UpdateHint(FText::FromString(TEXT("/spawn ")+Name+TEXT(" q")));
    if (Completion!=TEXT("/spawn ")+Name+TEXT(" q5")) ++Failures;
    UE_LOG(LogTemp,Display,TEXT("Supply check hints failures=%d"),Failures);
    Run(TEXT("/give fists"));
    Run(TEXT("/give UnknownPlayer hammer"));
    if (!Walker->GetInventory()->GetItems().IsEmpty()) ++Failures;
    for (const auto& Option : GoffSupply::Options(false))
    {
        Run(TEXT("/give ")+Option.Id);
        Run(TEXT("/GIVE ")+Name+TEXT(" ")+Option.Label);
        if (!Walker->GetInventory()->GetItems().ContainsByPredicate([&](const FItemStack& Stack)
            {return Stack.Id==FName(*Option.Id) && Stack.Count==2;})) ++Failures;
    }
    UE_LOG(LogTemp,Display,TEXT("Supply check inventory failures=%d"),Failures);
    const int32 Before=Count(APickup::StaticClass());
    Run(TEXT("/spawn hammer"));
    if (Count(APickup::StaticClass())!=Before+1) ++Failures;
    TMap<AGoffCar*,FVector> Original;
    for (TActorIterator<AGoffCar> It(GetWorld()); It; ++It) Original.Add(*It,It->GetActorLocation());
    for (const auto& Option : GoffSupply::Options(true))
    {
        if (!Option.Vehicle) continue;
        const int32 Old=Count(Option.Vehicle);
        Run(TEXT("/spawn ")+Name+TEXT(" ")+Option.Id);
        const int32 Added=Count(Option.Vehicle)-Old;
        UE_LOG(LogTemp,Display,TEXT("Supply check %s added=%d"),*Option.Id,Added);
        if (Added!=1) ++Failures;
    }
    for (const auto& Pair : Original)
        if (!IsValid(Pair.Key) || Pair.Key->GetActorLocation()!=Pair.Value) ++Failures;
    UE_LOG(LogTemp,Display,TEXT("Supply check items=%d pickups=%d failures=%d"),
        Walker->GetInventory()->GetItems().Num(),Count(APickup::StaticClass())-Before,Failures);
}
#endif
