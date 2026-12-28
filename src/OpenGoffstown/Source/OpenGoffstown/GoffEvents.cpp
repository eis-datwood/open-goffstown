#include "GoffEvents.h"
#include "Exploration.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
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
    OnEventChanged();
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
        FCollisionObjectQueryParams(ECC_Pawn),Query))
    {
        if (!Wall.bBlockingHit) return;
        Hit = Wall;
    }
    AActor* Surface = Hit.GetActor();
    const bool Moving = Surface && Surface->GetIsReplicated() && Surface->GetRootComponent() &&
        Surface->GetRootComponent()->Mobility == EComponentMobility::Movable;
    PaintImpact(Moving ? Surface : nullptr,Hit.ImpactPoint,Hit.ImpactNormal,Shooter->EventTeam);
    auto* Target = Cast<AWalker>(Hit.GetActor());
    if (!Target || !Target->EventTeam || Target->EventTeam == Shooter->EventTeam) return;
    int32& Score = Shooter->EventTeam == 1 ? Red : Blue;
    if (++Score >= Goal)
        Finish(FString::Printf(TEXT("%s wins!    Red %d   Blue %d"), Shooter->EventTeam==1 ? TEXT("Red") : TEXT("Blue"),Red,Blue));
    else ForceNetUpdate();
}

int32 AGoffEvents::LiveMarks() const
{
    int32 Count = 0;
    for (const auto& Mark : Marks) if (Mark.IsValid()) ++Count;
    return Count;
}

void AGoffEvents::OnEventChanged()
{
    for (auto& Mark : Marks) if (Mark.IsValid()) Mark->DestroyComponent();
    Marks.Reset();
}

void AGoffEvents::PaintImpact_Implementation(AActor* MovingTarget,FVector_NetQuantize Point,
    FVector_NetQuantizeNormal Normal,uint8 Team)
{
    if (!Active() || GetNetMode()==NM_DedicatedServer) return;
    if (!PaintMaterial)
        PaintMaterial = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenGoffstown/Environment/M_PaintSplatter.M_PaintSplatter"));
    if (!PaintMaterial) return;

    Marks.RemoveAll([](const auto& Mark){ return !Mark.IsValid(); });
    if (Marks.Num() >= 128)
    {
        Marks[0]->DestroyComponent();
        Marks.RemoveAt(0);
    }
    // Project from the capsule into the character mesh. Keep scenery projection shallow.
    const bool PlayerHit = MovingTarget && MovingTarget->IsA<AWalker>();
    const FVector Size(PlayerHit ? 30.f : 4.f,16.f,16.f);
    const FVector Center = PlayerHit ? FVector(Point)-FVector(Normal)*15.f : FVector(Point);
    FRotator Rotation = (-FVector(Normal)).Rotation();
    Rotation.Roll = FMath::Fmod(Point.X*13.0+Point.Y*7.0+Point.Z,360.0);
    UDecalComponent* Mark = MovingTarget && MovingTarget->GetRootComponent()
        ? UGameplayStatics::SpawnDecalAttached(PaintMaterial,Size,MovingTarget->GetRootComponent(),
            NAME_None,Center,Rotation,EAttachLocation::KeepWorldPosition)
        : UGameplayStatics::SpawnDecalAtLocation(this,PaintMaterial,Size,Center,Rotation);
    if (!Mark) return;
    if (auto* Tint = Mark->CreateDynamicMaterialInstance())
        Tint->SetVectorParameterValue(TEXT("TeamColor"),Team==1 ? FLinearColor(1,.015f,.005f) : FLinearColor(.005f,.18f,1));
    Mark->SetFadeScreenSize(.001f);
    Mark->SetFadeOut(4.f,2.f,false);
    Marks.Add(Mark);
}
