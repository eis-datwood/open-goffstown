#if WITH_EDITOR
#include "Exploration.h"
#include "GoffCar.h"
#include "GoffMenu.h"
#include "GoffHUD.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "TimerManager.h"
#include "Camera/CameraActor.h"

static FAutoConsoleCommandWithWorld DrivewayCheck(TEXT("GoffTestDriveway"),TEXT("Check both bikes and chat at 62"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || World->GetNetMode()!=NM_Standalone) return;
    auto* PC=Cast<AGoffController>(World->GetFirstPlayerController());
    if (!PC) return;
    CastChecked<UGoffGameInstance>(World->GetGameInstance())->HideMenu();
    if (APawn* Pawn=PC->GetPawn()) Pawn->SetActorHiddenInGame(true);
    const FVector Eye(6530,4050,3560);
    PC->SetViewTarget(World->SpawnActor<ACameraActor>(Eye,(FVector(7240,4540,3210)-Eye).Rotation()));
    PC->Messages.Emplace(FPlatformTime::Seconds(),TEXT("Player01  >  Both bikes are in the driveway."));
    FTimerHandle Timer;
    World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(PC,[PC]{
        for (TActorIterator<AGoffCar> It(PC->GetWorld()); It; ++It)
            UE_LOG(LogTemp,Display,TEXT("DrivewayCheck %s %s up %.2f speed %.2f"),*It->GetName(),*It->GetActorLocation().ToString(),It->GetActorUpVector().Z,It->SpeedKmh());
        PC->ConsoleCommand(TEXT("Shot"));
    }),4.f,false);
}));

// An elevated test strip removes terrain, traffic and grade from speed measurements.
static FAutoConsoleCommandWithWorld BikeRun(TEXT("GoffTestBike"),TEXT("Flat full throttle run and rollover"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || World->GetNetMode()!=NM_Standalone) return;
    auto* PC=World->GetFirstPlayerController();
    auto* Rider=PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
    if (!Rider) return;
    CastChecked<UGoffGameInstance>(World->GetGameInstance())->HideMenu();
    const bool Bike=!FParse::Param(FCommandLine::Get(),TEXT("BuggyBaseline"));
    for (TActorIterator<AGoffCar> It(World); It; ++It)
    {
        AGoffCar* Car=*It;
        if (Bike!=Car->IsA<AGoffSportBike>() || Car->IsA<AGoffQ5>()) continue;
        auto* Track=World->SpawnActor<AActor>();
        auto* Box=NewObject<UBoxComponent>(Track);
        Track->SetRootComponent(Box);
        Box->InitBoxExtent(FVector(500000,500000,100));
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetWorldLocation(FVector(0,0,19900));
        Box->RegisterComponent();
        Car->SetActorLocationAndRotation(FVector(-300000,0,20100),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
        Rider->SetActorLocation(Car->GetActorLocation()-FVector(0,200,0));
        Car->Enter(Rider);
        if (FParse::Param(FCommandLine::Get(),TEXT("BikePhoto")))
        {
            const FVector At=Car->GetActorLocation()+FVector(0,0,-18);
            const FVector Eye=At+FVector(158,-220,50);
            PC->SetViewTarget(World->SpawnActor<ACameraActor>(Eye,(At-Eye).Rotation()));
            FTimerHandle Photo;
            World->GetTimerManager().SetTimer(Photo,FTimerDelegate::CreateWeakLambda(PC,[PC]{PC->ConsoleCommand(TEXT("Shot"));}),2.f,false);
            return;
        }
        FTimerHandle Timer;
        World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(Car,[Car,Rider,N=0]() mutable
        {
            ++N;
            if (N==2)
            {
                for (const TCHAR* Bone:{TEXT("PhysWheel_FL"),TEXT("PhysWheel_BL")})
                    UE_LOG(LogTemp,Display,TEXT("BikeRun %s %s"),Bone,*Car->GetActorTransform().InverseTransformPositionNoScale(Car->GetMesh()->GetSocketLocation(Bone)).ToString());
                Car->NetDrive(1,0,0,false);
            }
            UE_LOG(LogTemp,Display,TEXT("BikeRun %d speed %.2f %s up %.2f seated %d"),N,Car->SpeedKmh(),*Car->GetActorLocation().ToString(),Car->GetActorUpVector().Z,Rider->Ride.IsValid());
            if (N>=38) UE_LOG(LogTemp,Display,TEXT("BikeRider %d z %.1f hidden %d"),N,Rider->GetActorLocation().Z,Rider->IsHidden());
            if (N==38 && Car->IsA<AGoffSportBike>()) Car->SetActorRotation(FRotator(0,0,145),ETeleportType::TeleportPhysics);
        }),1,true);
        return;
    }
}));
#endif
