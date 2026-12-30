#include "GoffEvents.h"
#include "Exploration.h"
#include "Inventory.h"
#include "Bear.h"
#include "GoffHUD.h"
#include "LandscapeProxy.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Components/LineBatchComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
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
    DOREPLIFETIME(AGoffEvents,ClockHours);
    DOREPLIFETIME(AGoffEvents,Destination);
    DOREPLIFETIME(AGoffEvents,Catches);
    DOREPLIFETIME(AGoffEvents,CountTitle);
    DOREPLIFETIME(AGoffEvents,CountStart);
}

namespace
{
    // Town-local cm, centered on the mapped driveway polygons at 62 and 54 Alene.
    bool BaseSpot(AWalker* Player,uint8 Team,const TArray<FVector>& Reserved,FVector& Spot)
    {
        const FVector Center(5900,Team==1 ? 4315 : 16470,0);
        UWorld* World=Player->GetWorld();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PaintBase),false,Player);
        const auto* Capsule=Player->GetCapsuleComponent();
        const FCollisionShape Shape=FCollisionShape::MakeCapsule(34.f,88.f);
        for (int32 Row : {0,-1,1})
            for (int32 Col : {0,-1,1,-2,2,-3,3,-4,4,-5,5})
            {
                const FVector At=Center+FVector(Col*104,Row*104,0);
                TArray<FHitResult> Hits;
                World->LineTraceMultiByObjectType(Hits,At+FVector(0,0,3800),At+FVector(0,0,2100),
                    FCollisionObjectQueryParams(ECC_WorldStatic),Query);
                const auto* Floor=Hits.FindByPredicate([](const FHitResult& H){
                    auto* Surface=H.GetActor();
                    return H.ImpactNormal.Z>.85 && Surface &&
                        (Surface->IsA<ALandscapeProxy>() || Surface->ActorHasTag(TEXT("GroundPatch62")));
                });
                if (!Floor) continue;
                Spot=Floor->ImpactPoint+FVector(0,0,94);
                if (Reserved.ContainsByPredicate([&](FVector P){return FVector::Dist2D(P,Spot)<96;})) continue;
                if (!World->OverlapBlockingTestByChannel(Spot,FQuat::Identity,Capsule->GetCollisionObjectType(),Shape,Query))
                    return true;
            }
        return false;
    }

    void ReturnToBase(AWalker* Player,FVector Spot)
    {
        const FRotator Facing(0,Player->EventTeam==1 ? 110 : -110,0);
        Player->GetCharacterMovement()->StopMovementImmediately();
        Player->SetActorLocationAndRotation(Spot,Facing,false,nullptr,ETeleportType::TeleportPhysics);
        if (auto* PC=Cast<APlayerController>(Player->GetController()))
        {
            PC->SetControlRotation(Facing);
            PC->ClientSetRotation(Facing,true);
        }
        Player->ForceNetUpdate();
    }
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
    TArray<FVector> Spots;
    for (int32 I=0; I<Players.Num(); ++I)
    {
        FVector Spot;
        if (!BaseSpot(Players[I],1+I%2,Spots,Spot)) return TEXT("A team driveway is blocked.");
        Spots.Add(Spot);
    }
    EventId = TEXT("Paintball");
    Goal = FMath::Clamp(PaintballGoal,1,100);
    Red = Blue = 0;
    Result.Reset();
    for (int32 I=0; I<Players.Num(); ++I)
    {
        Players[I]->SetEventTeam(1+I%2);
        ReturnToBase(Players[I],Spots[I]);
    }
    ForceNetUpdate();
    return {};
}

FString AGoffEvents::Countdown(APlayerController* Host,const FString& Title,FString (AGoffEvents::*Start)(APlayerController*))
{
    if (!HasAuthority() || !Host || !Host->IsLocalController() || Active() || !CountTitle.IsEmpty()) return TEXT("Unavailable");
    CountTitle = Title;
    CountStart = GetServerWorldTimeSeconds();
    ForceNetUpdate();
    GetWorldTimerManager().SetTimer(CountTimer,FTimerDelegate::CreateWeakLambda(this,[this,Host=TWeakObjectPtr<APlayerController>(Host),Start]
    {
        CountTitle.Reset();
        ForceNetUpdate();
        const FString Error = Host.IsValid() ? (this->*Start)(Host.Get()) : FString(TEXT("Host left"));
        if (!Error.IsEmpty())
            for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
                if (auto* Target=Cast<AGoffController>(It->Get())) Target->Say(TEXT("Event not started: ") + Error);
    }),CountSeconds,false);
    return {};
}

FString AGoffEvents::StartMidnight(APlayerController* Host)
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
    if (Players.IsEmpty()) return TEXT("No players.");
    TArray<FVector> Spots;
    for (AWalker* Player : Players)
    {
        FVector Spot;
        if (!BaseSpot(Player,1,Spots,Spot)) return TEXT("The driveway at 62 Alene Lane is blocked.");
        Spots.Add(Spot);
    }
    EventId = TEXT("Midnight");
    Result.Reset();
    Catches = 0;
    Origins.Reset(); GaveTorch.Reset();
    ClockBefore = ClockHours;
    SetClock(0.f);
    StartAt = Spots[0];
    // The destination sits on the ground at the configured spot.
    {
        FHitResult Ground;
        const FVector Top(MountainviewSpot.X,MountainviewSpot.Y,6000);
        Destination = GetWorld()->LineTraceSingleByChannel(Ground,Top,Top-FVector(0,0,6000),ECC_Visibility) ? Ground.ImpactPoint : MountainviewSpot;
    }
    for (int32 I=0; I<Players.Num(); ++I)
    {
        Origins.Add(Players[I],Players[I]->GetActorTransform());
        if (auto* Bag = Players[I]->GetInventory())
            if (!Bag->GetItems().ContainsByPredicate([](const FItemStack& S){return S.Id==TEXT("flashlight");})) { Bag->Add(TEXT("flashlight")); GaveTorch.Add(Players[I]); }
        ReturnToBase(Players[I],Spots[I]);
    }
    SpawnBears();
    SetActorTickEnabled(true);
    ForceNetUpdate();
    return {};
}

void AGoffEvents::SpawnBears()
{
    // Scatter the bears between the driveway and the destination, away from every player.
    const FVector Mid = (StartAt + Destination)*.5f;
    const double Span = FMath::Max(3000.0,FVector::Dist2D(StartAt,Destination)*.5);
    int32 Made = 0;
    for (int32 Try=0; Try<400 && Made<BearCount; ++Try)
    {
        const double Angle = FMath::FRandRange(0,2*PI), Dist = FMath::Sqrt(FMath::FRand())*Span;
        const FVector At = Mid + FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*Dist;
        FHitResult Ground;
        if (!GetWorld()->LineTraceSingleByChannel(Ground,FVector(At.X,At.Y,6000),FVector(At.X,At.Y,0),ECC_Visibility)) continue;
        if (Ground.ImpactNormal.Z < .9) continue;
        const FVector Spot = Ground.ImpactPoint + FVector(0,0,140);
        bool Near = FVector::Dist2D(Spot,Destination) < 1500;
        for (auto It=GetWorld()->GetPlayerControllerIterator(); It && !Near; ++It)
            if (APawn* Pawn = It->Get()->GetPawn()) Near = FVector::Dist2D(Pawn->GetActorLocation(),Spot) < 3500;
        for (auto& Other : Bears) if (Other.IsValid() && FVector::Dist2D(Other->GetActorLocation(),Spot) < 1200) Near = true;
        if (Near) continue;
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        if (auto* Bear = GetWorld()->SpawnActor<AGoffBear>(Spot,FRotator(0,FMath::FRandRange(0.f,360.f),0),Params))
        {
            Bears.Add(Bear); ++Made;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Midnight Mission: %d bears, destination %s"),Made,*Destination.ToString());
}

void AGoffEvents::Caught(AWalker* Walker,AGoffBear* Bear)
{
    if (!HasAuthority() || EventId != TEXT("Midnight") || !Walker) return;
    // Back to the driveway, and the bear loses interest for a while.
    ++Catches;
    if (Bear) Bear->CatchCooldownUntil = GetWorld()->GetTimeSeconds() + 6;
    FVector Spot;
    if (BaseSpot(Walker,1,TArray<FVector>(),Spot)) ReturnToBase(Walker,Spot);
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (auto* Target=Cast<AGoffController>(It->Get()))
            Target->Say(TEXT("A bear caught a player. Back to the driveway."));
}

void AGoffEvents::Cancel(APlayerController* Host)
{
    if (HasAuthority() && Host && Host->IsLocalController() && Active()) Finish(TEXT("Event cancelled"));
}

void AGoffEvents::Leaving(AWalker* Walker)
{
    if (HasAuthority() && EventId == TEXT("Midnight") && Walker)
    {
        Origins.Remove(Walker);
        for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
            if (*It != Walker && It->GetController()) return;
        Finish(TEXT("Everyone left"));
        return;
    }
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
    const float Speed=FMath::Clamp(SpeedMeters,20.f,200.f);
    Launch(Shooter,Shooter->GetPawnViewLocation(),Shooter->GetBaseAimRotation().Vector()*Speed*100,
        FMath::Clamp(RangeMeters,1.f,200.f)/Speed,Shooter->EventTeam);
}

AGoffEvents::AGoffEvents()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
}

void AGoffEvents::Launch_Implementation(AWalker* Shooter,FVector_NetQuantize Start,
    FVector_NetQuantize10 Velocity,float Duration,uint8 Team)
{
    if (!Active() || !Shooter) return;
    FBall& Ball=Balls.AddDefaulted_GetRef();
    // Bring the visible shot from the barrel onto the sight line over the first 12 m.
    // Keep collision on the same authoritative path in both camera modes.
    const FVector Offset=Shooter->ScopePower()>1 ? FVector::ZeroVector :
        Velocity.Rotation().RotateVector(FVector(0,10,-15));
    Ball={Shooter,Start,Velocity,Offset,0.f,Duration,GFrameCounter,Team,nullptr};
    if (GetNetMode()!=NM_DedicatedServer)
    {
        UMaterialInstanceDynamic* Tint=nullptr;
        auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        auto* Visual=Cast<UStaticMeshComponent>(MakeItemPart(this,{2,Start,{4,4,4},Team==1 ? TEXT("FF2510") : TEXT("148AFF")},Paint,Tint));
        if (Visual)
        {
            Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Visual->SetCastShadow(false);
            Visual->RegisterComponent();
            Ball.Visual=Visual;
        }
    }
    SetActorTickEnabled(true);
}

void AGoffEvents::Tick(float Delta)
{
    Super::Tick(Delta);
    if (HasAuthority() && EventId == TEXT("Midnight"))
    {
        for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
            if (It->GetController() && !It->Ride.IsValid() && FVector::Dist2D(It->GetActorLocation(),Destination) < 450 &&
                FMath::Abs(It->GetActorLocation().Z - Destination.Z) < 400)
            {
                Finish(TEXT("Made it to Mountainview!"));
                break;
            }
    }
    for (int32 I=Balls.Num()-1; I>=0; --I)
    {
        FBall& Ball=Balls[I];
        if (Ball.LaunchFrame==GFrameCounter) continue;
        const auto Position=[&](float Time){
            return Ball.Start+Ball.Velocity*Time+FVector(0,0,-490.*.32*Time*Time);
        };
        const FVector Start=Position(Ball.Age);
        Ball.Age=FMath::Min(Ball.Duration,Ball.Age+Delta);
        const FVector End=Position(Ball.Age);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(Paintball),true,Ball.Shooter.Get());
        FHitResult Hit;
        GetWorld()->LineTraceSingleByChannel(Hit,Start,End,ECC_Visibility,Query);
        // Resolve pawn capsules separately since they may ignore Visibility.
        Query.bTraceComplex=false;
        FHitResult Pawn;
        if (GetWorld()->LineTraceSingleByObjectType(Pawn,Start,Hit.bBlockingHit ? Hit.ImpactPoint : End,
            FCollisionObjectQueryParams(ECC_Pawn),Query)) Hit=Pawn;
        if (!Hit.bBlockingHit && Ball.Age<Ball.Duration && Ball.Shooter.IsValid())
        {
            if (Ball.Visual.IsValid())
            {
                const auto VisualPosition=[&](float Time){
                    return Position(Time)+Ball.VisualOffset*FMath::Max(0.,1.-Ball.Velocity.Size()*Time/1200.);
                };
                const FVector Tip=VisualPosition(Ball.Age);
                Ball.Visual->SetWorldLocation(Tip);
                // A short, depth-tested wake. Render only the last 8 ms of actual flight.
                if (auto* Lines=GetWorld()->GetLineBatcher(UWorld::ELineBatcherType::World))
                {
                    const FLinearColor Color=Ball.Team==1 ? FLinearColor(1,.12f,.06f) : FLinearColor(.08f,.48f,1);
                    FVector Head=Tip;
                    for (int32 Segment=1; Segment<=4; ++Segment)
                    {
                        const FVector Tail=VisualPosition(FMath::Max(0.f,Ball.Age-.002f*Segment));
                        const float Fade=(5-Segment)*.2f;
                        Lines->DrawLine(Tail,Head,Color*Fade,SDPG_World,.5f+Fade,0.f);
                        Head=Tail;
                    }
                }
            }
            continue;
        }
        if (Ball.Visual.IsValid()) Ball.Visual->DestroyComponent();
        const uint8 Team=Ball.Team;
        const bool Score=HasAuthority() && Hit.bBlockingHit && Ball.Shooter.IsValid();
        Balls.RemoveAtSwap(I);
        if (Score) ResolveImpact(Hit,Team);
        if (!Active()) break;
    }
    if (Balls.IsEmpty()) SetActorTickEnabled(false);
}

void AGoffEvents::ResolveImpact(const FHitResult& Hit,uint8 Team)
{
    auto* Target = Cast<AWalker>(Hit.GetActor());
    const double Now=GetServerWorldTimeSeconds();
    if (Target && Target->ProtectedUntil>Now) return;
    AActor* Surface = Hit.GetActor();
    const bool Moving = Surface && Surface->GetIsReplicated() && Surface->GetRootComponent() &&
        Surface->GetRootComponent()->Mobility == EComponentMobility::Movable;
    PaintImpact(Moving ? Surface : nullptr,Hit.ImpactPoint,Hit.ImpactNormal,Team);
    if (!Target || !Target->EventTeam || Target->EventTeam == Team) return;
    FVector Spot;
    if (!BaseSpot(Target,Target->EventTeam,{},Spot))
    {
        Finish(TEXT("Round ended - team driveway blocked"));
        return;
    }
    Target->ProtectedUntil=Now+5.;
    ReturnToBase(Target,Spot);
    int32& Score = Team == 1 ? Red : Blue;
    if (++Score >= Goal)
        Finish(FString::Printf(TEXT("%s wins!    Red %d   Blue %d"), Team==1 ? TEXT("Red") : TEXT("Blue"),Red,Blue));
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
    for (auto& Ball : Balls) if (Ball.Visual.IsValid()) Ball.Visual->DestroyComponent();
    Balls.Reset();
    SetActorTickEnabled(false);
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

// Moves the map's sun for the town clock and adds a dim blue moon for the night hours. Runs on every
// machine that draws the world. The sun is 90 degrees up at noon and on the horizon at 06:00 and 18:00.
void AGoffEvents::ApplyClock()
{
    if (ClockHours < 0 || GetNetMode() == NM_DedicatedServer) return;
    UWorld* World = GetWorld();
    ADirectionalLight* Sun = nullptr;
    for (TActorIterator<ADirectionalLight> It(World);It;++It) if (*It != Moon) { Sun = *It; break; }
    if (!Sun) return;
    UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
    if (SunBase < 0) { SunBase = SunLight->Intensity; SunYaw = Sun->GetActorRotation().Yaw; }
    const double H = ClockHours;
    const double Elevation = 90 - 15*FMath::Abs(H - 12);
    const double MoonHour = H < 12 ? H + 12 : H - 12;
    const double MoonElevation = 90 - 15*FMath::Abs(MoonHour - 12);
    auto Ramp = [](double Value,double From,double To) { return FMath::SmoothStep(0.,1.,FMath::Clamp((Value-From)/(To-From),0.,1.)); };
    Sun->SetActorRotation(FRotator(-Elevation,SunYaw + (H < 12 ? 0 : 180),0));
    SunLight->SetIntensity(SunBase*Ramp(Elevation,-1,7));
    if (!Moon)
    {
        FActorSpawnParameters Params;
        Params.bDeferConstruction = true;
        Moon = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector,FRotator::ZeroRotator,Params);
        if (Moon)
        {
            Moon->GetRootComponent()->SetMobility(EComponentMobility::Movable);
            auto* Light = Cast<UDirectionalLightComponent>(Moon->GetLightComponent());
            Light->SetAtmosphereSunLight(false);   // lights the ground only: the sky stays dark
            Light->SetLightColor(FLinearColor(.55f,.68f,1.f));
            Moon->FinishSpawning(FTransform::Identity);
        }
    }
    if (Moon)
    {
        Moon->SetActorRotation(FRotator(-MoonElevation,SunYaw + (MoonHour < 12 ? 0 : 180),0));
        Moon->GetLightComponent()->SetIntensity(SunBase*.045*Ramp(MoonElevation,0,10)*Ramp(-Elevation,-4,6));
    }
    const double Night = 1 - Ramp(Elevation,-6,6);
    for (TActorIterator<ASkyLight> It(World);It;++It)
    {
        if (SkyBase < 0) SkyBase = It->GetLightComponent()->Intensity;
        It->GetLightComponent()->SetIntensity(SkyBase*(.1 + .9*(1 - Night)));
        It->GetLightComponent()->RecaptureSky();
        break;
    }
    // Eye adaptation would otherwise lift the dark back up to daylight.
    if (!NightGrade)
    {
        NightGrade = World->SpawnActor<APostProcessVolume>();
        if (NightGrade) { NightGrade->bUnbound = true; NightGrade->Settings.bOverride_AutoExposureBias = true; }
    }
    if (NightGrade) NightGrade->Settings.AutoExposureBias = -2.5f*Night;
}
