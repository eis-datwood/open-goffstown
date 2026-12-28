#include "GoffEvents.h"
#include "Exploration.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

void AGoffEvents::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AGoffEvents,EventId);
    DOREPLIFETIME(AGoffEvents,Red);
    DOREPLIFETIME(AGoffEvents,Blue);
    DOREPLIFETIME(AGoffEvents,Goal);
    DOREPLIFETIME(AGoffEvents,Result);
    DOREPLIFETIME(AGoffEvents,ResultUntil);
}

FString AGoffEvents::StartPaintball(APlayerController* Host)
{
    if (!HasAuthority() || !Host || !Host->IsLocalController() || Active()) return TEXT("Unavailable");
    TArray<AWalker*> Players;
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* PC = It->Get();
        auto* Walker = PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
        if (!Walker || Walker->GetAttachParentActor() || Walker->Ride.IsValid())
            return TEXT("Everyone must be on foot.");
        Players.Add(Walker);
    }
    if (Players.Num()<2) return TEXT("Waiting for at least two players.");
    EventId = TEXT("Paintball");
    Goal = FMath::Clamp(PaintballGoal,1,100);
    Red = Blue = 0;
    Result.Reset();
    for (int32 I=0; I<Players.Num(); ++I) Players[I]->SetEventTeam(1+I%2);
    ForceNetUpdate();
    return {};
}

void AGoffEvents::Cancel(APlayerController* Host)
{
    if (HasAuthority() && Host && Host->IsLocalController() && Active()) Finish(TEXT("Event cancelled"));
}

void AGoffEvents::Leaving(AWalker* Walker)
{
    if (!HasAuthority() || !Active() || !Walker || !Walker->EventTeam) return;
    for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
        if (*It != Walker && It->EventTeam == Walker->EventTeam && It->GetController()) return;
    Finish(TEXT("Round ended - team empty"));
}

void AGoffEvents::Finish(const FString& Message)
{
    EventId = NAME_None;
    NextShot.Reset();
    for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
        if (It->EventTeam) It->SetEventTeam(0);
    Result = Message;
    ResultUntil = GetServerWorldTimeSeconds()+6;
    ForceNetUpdate();
}

void AGoffEvents::Fire(AWalker* Shooter)
{
    if (!HasAuthority() || EventId != TEXT("Paintball") || !Shooter->EventTeam) return;
    const double Now = GetWorld()->GetTimeSeconds();
    double& Next = NextShot.FindOrAdd(Shooter);
    if (Now < Next) return;
    Next = Now + FMath::Clamp(ShotInterval,.1f,5.f);
    const FVector Start = Shooter->GetPawnViewLocation();
    const FVector End = Start + Shooter->GetBaseAimRotation().Vector()*FMath::Clamp(RangeMeters,1.f,200.f)*100;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(Paintball),true,Shooter);
    FHitResult Hit;
    // Pawn capsules can ignore Visibility. Stop the capsule query at the first obstruction.
    FHitResult Wall;
    GetWorld()->LineTraceSingleByChannel(Wall,Start,End,ECC_Visibility,Query);
    Query.bTraceComplex = false;
    if (!GetWorld()->LineTraceSingleByObjectType(Hit,Start,Wall.bBlockingHit ? Wall.ImpactPoint : End,
        FCollisionObjectQueryParams(ECC_Pawn),Query)) return;
    auto* Target = Cast<AWalker>(Hit.GetActor());
    if (!Target || !Target->EventTeam || Target->EventTeam == Shooter->EventTeam) return;
    int32& Score = Shooter->EventTeam == 1 ? Red : Blue;
    if (++Score >= Goal)
        Finish(FString::Printf(TEXT("%s wins!    Red %d   Blue %d"), Shooter->EventTeam==1 ? TEXT("Red") : TEXT("Blue"),Red,Blue));
    else ForceNetUpdate();
}
