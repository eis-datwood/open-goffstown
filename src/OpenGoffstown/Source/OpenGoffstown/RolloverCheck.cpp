#if WITH_EDITOR
#include "GoffCar.h"
#include "GoffMenu.h"
#include "Exploration.h"
#include "GoffSettings.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "InputKeyEventArgs.h"
#include "TimerManager.h"

// Run in a fresh AleneTown -game session. Exercise the real View binding and
// recovery path, measuring the final camera rather than the spring arm pivot.
static FAutoConsoleCommandWithWorld RolloverCheck(TEXT("GoffTestRollover"),
    TEXT("Check Q5 camera recovery (optional -TestPassenger)."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()==NM_Client) return;
    APlayerController* PC = World->GetFirstPlayerController();
    AWalker* Walker = PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
    TActorIterator<AGoffQ5> Cars(World);
    if (!Walker || !Cars) return;
    AGoffQ5* Car = *Cars;
    const bool Passenger = FParse::Param(FCommandLine::Get(),TEXT("TestPassenger"));
    const bool Solo = World->GetNetMode()==NM_Standalone && !Passenger;
    auto After = [World,Car](float Time, auto Callback)
    {
        FTimerHandle Handle;
        World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Car,Callback),Time,false);
    };
    auto* Menu = CastChecked<UGoffGameInstance>(World->GetGameInstance());
    After(1,[=]{
        Menu->HideMenu();
        Walker->SetActorLocation(Car->GetActorLocation()+Car->GetActorRightVector()*(Passenger ? 150 : -150));
        Car->Enter(Walker);
    });
    auto Tap = [=](float Time,FKey Key)
    {
        for (bool Down : {true,false})
            After(Time+(Down ? 0.f : .1f),[=]{
                PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),
                    Key, Down ? IE_Pressed : IE_Released,
                    Down ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
            });
    };
    auto Toggle = [=](float Time){ Tap(Time,GoffSettings::Key(GoffSettings::EBind::View)); };
    if (Solo) Toggle(1.5f);
    Tap(16.5f,EKeys::Escape);
    After(17.f,[=]{
        UE_LOG(LogTemp,Display,TEXT("Q5Roll Escape %s"),Menu->IsMenuOpen() ? TEXT("PASS") : TEXT("FAIL"));
        Menu->HideMenu();
    });
    auto Roll = [=]{
        Car->SetActorLocationAndRotation(Car->GetActorLocation()+FVector(0,0,150),
            FRotator(0,Car->GetActorRotation().Yaw,180),false,nullptr,ETeleportType::TeleportPhysics);
    };
    After(2.5f,Roll);
    After(3.2f,[=]{ Car->NetCommand(0); }); // same recovery used by R
    After(8.f,Roll); // leave the second rollover to automatic righting
    Toggle(5.5f);
    Toggle(6.5f);
    Toggle(12.5f);
    Toggle(13.5f);
    // Apply a sharp 30 cm rise and bank after the last recovery. Sample the
    // actual view before gravity brings the chassis back down.
    Toggle(15.f);
    After(16.f,[=]{
        const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
        const FVector Start = Car->GetActorLocation();
        Car->SetActorLocationAndRotation(Start+FVector(0,0,30),
            FRotator(4,Car->GetActorRotation().Yaw,8),false,nullptr,ETeleportType::TeleportPhysics);
        After(.08f,[=]{
            const double Rise = Car->GetActorLocation().Z - Start.Z;
            const double Bounce = FMath::Abs(PC->PlayerCameraManager->GetCameraLocation().Z - Eye.Z);
            const double Roll = FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Roll);
            const bool Stable = Rise > 15 && Bounce < Rise * .6 && FMath::Abs(Roll) < .5;
            UE_LOG(LogTemp,Display,TEXT("Q5Roll bump chassis %.1f camera %.1f roll %.2f %s"),
                Rise,Bounce,Roll,Stable ? TEXT("PASS") : TEXT("FAIL"));
        });
    });
    for (float Time : {2.f,3.f,5.f,6.f,7.5f,8.5f,12.f,13.f,14.5f})
        After(Time,[=]{
            const FVector Eye = Car->GetActorTransform().InverseTransformPosition(PC->PlayerCameraManager->GetCameraLocation());
            const bool Inverted = Time==3 || Time==8.5f;
            const bool Outside = Inverted || Time==6 || Time==13;
            const bool Correct = Outside ? Eye.Size()>350 : Eye.Equals(FVector(22,Passenger ? 37 : -37,136),2);
            const double Up = Car->GetActorUpVector().Z;
            const bool PoseOK = Inverted ? Up < -.5 : Up > .9;
            UE_LOG(LogTemp,Display,TEXT("Q5Roll %.1f %s up %.2f %s"),Time,*Eye.ToString(),
                Up,Correct && PoseOK ? TEXT("PASS") : TEXT("FAIL"));
        });
}));
#endif
