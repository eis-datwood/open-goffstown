#include "GoffHUD.h"
#include "TownPosts.h"
#include "CommandTarget.h"
#include "MapFeatures.h"
#include "Exploration.h"
#include "GoffEvents.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "TimerManager.h"

namespace TownTravel
{
    struct FStop
    {
        FString Name;
        FVector At;
        double Yaw;
    };

    const TArray<FStop>& Directory()
    {
        static const auto Stops=[]{
            TArray<FStop> Result;
            auto Add=[&](FString Name,double X,double Y,double Yaw)
            {
                // Stand two metres down the verge, facing away from the road.
                Result.Add(FStop{Name,FVector(X,Y,0)+FRotator(0,Yaw+90,0).Vector()*200,Yaw+180});
            };
            struct FPilot { const TCHAR* Number; double X,Y,Yaw; };
            constexpr FPilot Pilot[]={
#include "Mailboxes.inc"
            };
            for (const auto& P : Pilot) Add(FString(P.Number)+TEXT(" Alene Lane"),P.X,P.Y,P.Yaw);
            for (const auto& P : TownPosts) Add(FString(P.Number)+TEXT(" ")+P.Street,P.X,P.Y,P.Yaw);
            Result.Sort([](const FStop& A,const FStop& B){
                const int32 L=FCString::Atoi(*A.Name), R=FCString::Atoi(*B.Name);
                return L==R ? A.Name<B.Name : L<R;
            });
            // Three metres outside the main doors on the entrance court.
            Result.Add(FStop{TEXT("Mountain View Middle School"),FVector(143600,150820,0),-25});
            return Result;
        }();
        return Stops;
    }

    struct FSearch : FGoffCommandTarget
    {
        TArray<const FStop*> Matches;

        FSearch(UWorld* World,const FString& Query) : FGoffCommandTarget(World,Query)
        {
            if (Key.IsEmpty() || Duplicate) return;
            if (FString(TEXT("mms")).StartsWith(Key)) Key=TEXT("Mountain View Middle School");
            for (const auto& Stop : Directory())
            {
                if (Stop.Name.Equals(Key,ESearchCase::IgnoreCase))
                {
                    Matches.Reset();
                    Matches.Add(&Stop);
                    break;
                }
                if (Matches.Num()<5 && Stop.Name.StartsWith(Key)) Matches.Add(&Stop);
            }
        }
    };

    bool CanMove(AWalker* Walker)
    {
        if (!Walker || Walker->IsClimbing() || Walker->GetAttachParentActor() ||
            !Walker->GetCapsuleComponent()->IsCollisionEnabled()) return false;
        for (TActorIterator<AGoffEvents> It(Walker->GetWorld()); It; ++It)
            if (It->Active()) return false;
        return true;
    }

    bool Landing(AWalker* Walker,FVector Center,FVector& Spot)
    {
        auto* World=Walker->GetWorld();
        const auto* Capsule=Walker->GetCapsuleComponent();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(TravelFloor),false,Walker);
        for (int32 X : {0,110,-110,220,-220})
            for (int32 Y : {0,110,-110,220,-220})
            {
                const FVector At=Center+FVector(X,Y,0);
                TArray<FHitResult> Hits;
                World->LineTraceMultiByObjectType(Hits,At+FVector(0,0,50000),At-FVector(0,0,50000),
                    FCollisionObjectQueryParams(ECC_WorldStatic),Query);
                for (const auto& Hit : Hits)
                {
                    const auto* Floor=Hit.GetActor();
                    if (!Floor || Hit.ImpactNormal.Z<.8 ||
                        !(Floor->IsA<ALandscapeProxy>() || Floor->ActorHasTag(TEXT("GroundPatch62")))) continue;
                    Spot=Hit.ImpactPoint+FVector(0,0,Capsule->GetScaledCapsuleHalfHeight()+12);
                    if (!World->OverlapBlockingTestByChannel(Spot,FQuat::Identity,ECC_Pawn,Capsule->GetCollisionShape(),Query))
                        return true;
                }
            }
        return false;
    }
}

void AGoffController::TravelHints(const FString& Query,TArray<FString>& Choices)
{
    const TownTravel::FSearch Search(GetWorld(),Query);
    FString Prefix=TEXT("/tp ");
    if (Search.Target) Prefix+=Search.Target->GetPlayerName()+TEXT(" ");
    for (const auto* Stop : Search.Matches) Choices.Add(Prefix+Stop->Name);
}

void AGoffController::RequestTravel(const FString& Query)
{
    const TownTravel::FSearch Search(GetWorld(),Query);
    if (Search.Duplicate) { Say(TEXT("Multiple players have that name.")); return; }
    if (Search.Matches.Num()!=1)
    {
        Say(Search.Matches.IsEmpty() ? TEXT("Use /tp [player] address or mms. Check the player and address.") :
            TEXT("Several addresses match. Select one with Up/Down or type more."));
        return;
    }
    auto* PC=Search.Target ? Cast<AGoffController>(Search.Target->GetPlayerController()) : this;
    if (!PC) { Say(TEXT("Player unavailable.")); return; }
    if (PC!=this && !IsLocalController()) { Say(TEXT("Only the host can move another player.")); return; }
    if (PC->TravelSource.IsSet()) { Say(TEXT("Already loading a destination.")); return; }
    auto* Walker=Cast<AWalker>(PC->GetPawn());
    if (!TownTravel::CanMove(Walker)) { Say(TEXT("Teleport on foot outside events. Leave vehicles and ladders first.")); return; }
    const auto& Stop=*Search.Matches[0];
    PC->RequestedBy=this;
    PC->Traveler=Walker;
    PC->TravelName=Stop.Name;
    PC->TravelYaw=Stop.Yaw;
    PC->TravelSource=Stop.At;
    PC->TravelDeadline=GetWorld()->GetTimeSeconds()+30;
    PC->bTravelReady=PC->IsLocalController();
    ++PC->TravelId;
    if (!PC->bTravelReady) PC->ClientLoadTravel(Stop.At,PC->TravelId);
    PC->GetWorldTimerManager().SetTimer(PC->TravelTimer,PC,&AGoffController::PollTravel,.1f,true);
    PC->Say(TEXT("Loading ")+Stop.Name);
}

void AGoffController::ClientLoadTravel_Implementation(FVector At,int32 Id)
{
    TravelSource=At;
    TravelId=Id;
    TravelDeadline=GetWorld()->GetTimeSeconds()+35;
    GetWorldTimerManager().SetTimer(TravelTimer,this,&AGoffController::PollTravel,.1f,true);
}

void AGoffController::ServerTravelReady_Implementation(int32 Id)
{
    if (Id==TravelId && TravelSource.IsSet()) bTravelReady=true;
}

void AGoffController::ClientEndTravel_Implementation()
{
    TravelSource.Reset();
    GetWorldTimerManager().ClearTimer(TravelTimer);
}

void AGoffController::PollTravel()
{
    const FVector At=TravelSource.GetValue();
    TActorIterator<AMapBoundary> Map(GetWorld());
    const bool Ready=Map && Map->TravelReady(At);
    const bool Timeout=GetWorld()->GetTimeSeconds()>TravelDeadline;
    if (!HasAuthority())
    {
        if (Ready)
        {
            ServerTravelReady(TravelId);
            GetWorldTimerManager().ClearTimer(TravelTimer);
        }
        else if (Timeout) ClientEndTravel_Implementation();
        return;
    }
    if (!Timeout && (!Ready || !bTravelReady)) return;
    GetWorldTimerManager().ClearTimer(TravelTimer);
    TravelSource.Reset();
    auto* Walker=Traveler.Get();
    FVector Spot;
    FString Result;
    if (Timeout) Result=TEXT("Destination took too long to load.");
    else if (!Walker || Walker!=GetPawn() || !TownTravel::CanMove(Walker)) Result=TEXT("Teleport cancelled. Stay on foot.");
    else if (!TownTravel::Landing(Walker,At,Spot)) Result=TEXT("No clear ground at ")+TravelName;
    else
    {
        const FRotator Facing(0,TravelYaw,0);
        Walker->GetCharacterMovement()->StopMovementImmediately();
        Walker->SetActorLocationAndRotation(Spot,Facing,false,nullptr,ETeleportType::TeleportPhysics);
        SetControlRotation(Facing);
        Walker->ClientResumeWalking(Spot,Facing);
        Walker->ForceNetUpdate();
        Result=TEXT("Teleported to ")+TravelName;
    }
    if (!IsLocalController()) ClientEndTravel();
    UE_LOG(LogTemp,Verbose,TEXT("Travel result %s"),*Result);
    Say(Result);
    if (RequestedBy.IsValid() && RequestedBy.Get()!=this) RequestedBy->Say(Result);
}

#if WITH_EDITOR
static FAutoConsoleCommandWithWorld TravelCheck(TEXT("GoffTestTravel"),
    TEXT("Exercise address search and cross-tile travel in a disposable standalone game."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone) return;
    if (auto* PC=Cast<AGoffController>(World->GetFirstPlayerController())) PC->CheckTravel();
}));

// Performance checks: send this machine's player to an address, for example GoffTestGoTo 45 Main St.
static FAutoConsoleCommandWithWorldAndArgs GoToCheck(TEXT("GoffTestGoTo"),
    TEXT("Send the local player to an address, as /tp does."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
{
    if (!World || !World->IsGameWorld() || Args.IsEmpty()) return;
    if (auto* PC=Cast<AGoffController>(World->GetFirstPlayerController())) PC->TestGoTo(FString::Join(Args,TEXT(" ")));
}));

void AGoffController::CheckTravel(int32 Step)
{
    const FString Commands[]={TEXT("/tp 1 ti"),TEXT("/tp MmS"),TEXT("/tp ")+PlayerState->GetPlayerName()+TEXT(" 62 alene")};
    const FVector Expected[]={FVector(113498,191895,0),FVector(143600,150820,0),FVector(5115,4880,0)};
    if (Step==0)
    {
        UpdateHint(FText::FromString(TEXT("/tp 1")));
        if (CommandChoices.Num()!=5 || TownTravel::Directory().Num()!=410) return;
        UpdateHint(FText::FromString(Commands[0]));
        if (Completion!=TEXT("/tp 1 Tibbetts Hill Rd") || CommandChoices.Num()!=2 || Choice!=0) return;
    }
    if (!TravelSource.IsSet())
    {
        if (Step>0)
        {
            auto* Walker=Cast<AWalker>(GetPawn());
            if (!Walker || FVector::Dist2D(Walker->GetActorLocation(),Expected[Step-1])>550 ||
                !Walker->GetCharacterMovement()->IsMovingOnGround()) return;
            UE_LOG(LogTemp,Display,TEXT("Travel check landed %d at %s"),Step,*Walker->GetActorLocation().ToString());
            if (Step==3) return;
        }
        NextChat=0;
        UpdateHint(FText::FromString(Commands[Step]));
        UE_LOG(LogTemp,Display,TEXT("Travel check sending %s"),*Completion);
        ServerChat(Choice>=0 ? Completion : Commands[Step]);
        ++Step;
    }
    FTimerHandle Handle;
    GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(this,[this,Step]{CheckTravel(Step);}),1.f,false);
}
#endif
