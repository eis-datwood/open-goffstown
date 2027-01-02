#if WITH_EDITOR
#include "GoffCar.h"
#include "GoffMenu.h"
#include "Exploration.h"
#include "GoffSettings.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "InputKeyEventArgs.h"
#include "TimerManager.h"
#include "Animation/AnimSingleNodeInstance.h"

static FAutoConsoleCommandWithWorld WorkshopSeatFit(TEXT("GoffTestSeatFit"),
    TEXT("Capture the Workshop driver in the Q5 or, with -TestBuggySeat, the buggy."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld()) return;
    auto* PC = World->GetFirstPlayerController();
    auto* Walker = PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
    if (!Walker || !Walker->HasSeatedPreview()) return;
    const bool bBuggy = FParse::Param(FCommandLine::Get(),TEXT("TestBuggySeat"));
    AGoffCar* Car = nullptr;
    for (TActorIterator<AGoffCar> It(World); It; ++It)
        if (It->IsA<AGoffQ5>() != bBuggy) { Car = *It; break; }
    if (!Car) return;
    if (auto* Menu = Cast<UGoffGameInstance>(World->GetGameInstance())) Menu->HideMenu();
    Walker->SetActorLocation(Car->GetActorLocation() - Car->GetActorRightVector()*150);
    Car->Enter(Walker);
    FTimerHandle CameraTimer;
    World->GetTimerManager().SetTimer(CameraTimer,FTimerDelegate::CreateWeakLambda(Car,[=]{
        const FTransform Frame = Car->GetActorTransform();
        const FVector Focus = Frame.TransformPosition(FVector(0,0,75));
        const FVector Eye = Frame.TransformPosition(FVector(325,-340,232));
        if (auto* Camera = World->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation())) PC->SetViewTarget(Camera);
        auto* Mesh = Walker->GetMesh();
        auto* Animation = Mesh->GetSingleNodeInstance();
        UE_LOG(LogTemp,Display,TEXT("Workshop seat clip %s time %.2f"),
            Animation ? *GetNameSafe(Animation->GetCurrentAsset()) : TEXT("none"),
            Animation ? Animation->GetCurrentTime() : 0.f);
        for (const TCHAR* Bone : {TEXT("head"),TEXT("hand_l"),TEXT("hand_r"),TEXT("pelvis")})
            UE_LOG(LogTemp,Display,TEXT("Workshop seat %s %s"),Bone,
                *Frame.InverseTransformPosition(Mesh->GetSocketLocation(Bone)).ToString());
    }),2.f,false);
    FTimerHandle ShotTimer;
    World->GetTimerManager().SetTimer(ShotTimer,FTimerDelegate::CreateWeakLambda(PC,[=]{ PC->ConsoleCommand(TEXT("Shot")); }),3.f,false);
}));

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
    if (FParse::Param(FCommandLine::Get(),TEXT("FollowZoomCheck")))
    {
        auto Tap = [=](float Time,FKey Key)
        {
            for (bool Down : {true,false})
                After(Time + (Down ? 0.f : .04f),[=]{
                    PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),
                        Key,Down ? IE_Pressed : IE_Released,Down ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
                });
        };
        auto Check = [=](float Time,const TCHAR* Label,float Expected)
        {
            After(Time,[=]{
                const auto* Boom = PC->GetPawn()->FindComponentByClass<USpringArmComponent>();
                const bool bPass = Boom && FMath::IsNearlyEqual(Boom->TargetArmLength,Expected);
                UE_LOG(LogTemp,Display,TEXT("FollowZoom %s %.1f %s"),Label,
                    Boom ? Boom->TargetArmLength : -1.f,bPass ? TEXT("PASS") : TEXT("FAIL"));
            });
        };
        const FKey View = GoffSettings::Key(GoffSettings::EBind::View);
        After(.1f,[=]{ Menu->HideMenu(); });
        Tap(.2f,EKeys::PageUp);
        Check(.3f,TEXT("walking first person"),0.f);
        Tap(.4f,View);
        Tap(.5f,EKeys::MouseScrollUp);
        Check(.6f,TEXT("walking wheel in"),225.f);
        Tap(.7f,EKeys::PageDown);
        Check(.8f,TEXT("walking page out"),260.f);
        After(1.f,[=]{
            Walker->SetActorLocation(Car->GetActorLocation()+Car->GetActorRightVector()*(Passenger ? 150 : -150));
            Car->Enter(Walker);
        });
        for (int32 I=0; I<8; ++I) Tap(1.2f + I*.1f,EKeys::PageUp);
        Check(2.05f,TEXT("vehicle minimum"),450.f);
        for (int32 I=0; I<9; ++I) Tap(2.2f + I*.1f,EKeys::MouseScrollDown);
        Check(3.15f,TEXT("vehicle maximum"),950.f);
        Tap(3.3f,View);
        Tap(3.5f,EKeys::PageUp);
        Check(3.65f,TEXT("vehicle first person"),0.f);
        Tap(3.8f,View);
        Check(4.f,TEXT("vehicle distance restored"),950.f);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("WorkshopSwapCheck")))
    {
        GoffSettings::OutfitId = AWalker::OutfitId(0);
        Walker->ApplyPreferredOutfit();
        auto Equip = [=](int32 Index)
        {
            GoffSettings::OutfitId = AWalker::OutfitId(Index);
            if (PC->GetPawn() == Car) Car->ApplyDriverOutfitPreference();
            else Walker->ApplyPreferredOutfit();
        };
        auto Check = [=](bool bWorkshop)
        {
            auto* Anim = Walker->GetMesh()->GetSingleNodeInstance();
            const bool bSeatedPose = Anim && Anim->GetCurrentAsset()
                && Anim->GetCurrentAsset()->GetFName() == FName(TEXT("Workshop_Seated"));
            const bool bPass = Walker->GetAttachParentActor() == Car
                && Walker->HasSeatedPreview() == bWorkshop && Walker->IsHidden() != bWorkshop
                && bSeatedPose == bWorkshop;
            UE_LOG(LogTemp,Display,TEXT("WorkshopSwap %s %s"),
                bWorkshop ? TEXT("workshop") : TEXT("mannequin"),bPass ? TEXT("PASS") : TEXT("FAIL"));
        };
        After(1.2f,[=]{ Check(false); Equip(AWalker::OutfitIndex(TEXT("workshop"))); });
        After(1.4f,[=]{ Check(true); Equip(0); });
        After(1.6f,[=]{ Check(false); Equip(AWalker::OutfitIndex(TEXT("workshop"))); });
        After(1.8f,[=]{ Check(true); });
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("WorkshopSeatCheck")))
    {
        auto CheckPose = [Walker](const TCHAR* Name, bool bAttached)
        {
            auto* Instance = Walker->GetMesh()->GetSingleNodeInstance();
            const auto* Clip = Instance ? Instance->GetCurrentAsset() : nullptr;
            const bool bPass = Clip && Clip->GetFName() == FName(Name) && !Walker->IsHidden()
                && (Walker->GetAttachParentActor() != nullptr) == bAttached;
            UE_LOG(LogTemp,Display,TEXT("WorkshopPose %s %s"),Name,bPass ? TEXT("PASS") : TEXT("FAIL"));
        };
        After(.2f,[=]{ Menu->HideMenu(); Walker->Crouch(); });
        After(.45f,[=]{ CheckPose(TEXT("Workshop_CrouchIdle"),false); });
        for (int32 Frame=30;Frame<54;++Frame)
            After(Frame/60.f,[=]{ Walker->AddMovementInput(Walker->GetActorForwardVector()); });
        After(.85f,[=]{ CheckPose(TEXT("Workshop_CrouchWalk"),false); });
        After(.92f,[=]{ Walker->UnCrouch(); });
        After(1.3f,[=]{ CheckPose(TEXT("Workshop_Seated"),true); });
    }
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
    // Timers run after physics but before UpdateCameraManager. Read the final
    // camera and the chassis from the same frame, including during recovery.
    auto AfterCamera = [=](float Time, auto Check)
    {
        After(Time,[=]{
            auto Handle = MakeShared<FDelegateHandle>();
            *Handle = FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(Car,
                [=](UWorld* TickedWorld,ELevelTick,float)
                {
                    if (TickedWorld != World) return;
                    FWorldDelegates::OnWorldPostActorTick.Remove(*Handle);
                    if (IsValid(PC) && PC->PlayerCameraManager) Check();
                });
        });
    };
    for (float Time : {2.f,3.f,5.f,6.f,7.5f,8.5f,12.f,13.f,14.5f})
        AfterCamera(Time,[=]{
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
