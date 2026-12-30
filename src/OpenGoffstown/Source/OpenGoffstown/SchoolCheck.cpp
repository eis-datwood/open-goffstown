#if WITH_EDITOR
#include "MapFeatures.h"
#include "GoffMenu.h"
#include "Camera/CameraActor.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"

void AMapBoundary::LoadSchoolForPhoto()
{
    UpdateStreaming();
    GetWorld()->FlushLevelStreaming(EFlushLevelStreamingType::Full);
    UpdateStreaming();
}

static FAutoConsoleCommandWithWorld SchoolPhoto(TEXT("GoffSchoolPhoto"),
    TEXT("Check the school facade from the south end of the parking lot."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone) return;
    auto* PC=World->GetFirstPlayerController();
    if (!PC || !PC->GetPawn()) return;
    CastChecked<UGoffGameInstance>(World->GetGameInstance())->HideMenu();
    PC->GetPawn()->SetActorLocation(FVector(139000,157000,1450));
    PC->GetPawn()->SetActorHiddenInGame(true);
    for (TActorIterator<AMapBoundary> It(World); It; ++It) It->LoadSchoolForPhoto();
    PC->ConsoleCommand(TEXT("ShowHUD"));
    auto View=[PC,World](float Time,FVector Eye,FRotator Rotation)
    {
        FTimerHandle Timer,Shot;
        World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(PC,[PC,Eye,Rotation]
        {
            PC->SetViewTarget(PC->GetWorld()->SpawnActor<ACameraActor>(Eye,Rotation));
        }),Time,false);
        World->GetTimerManager().SetTimer(Shot,FTimerDelegate::CreateWeakLambda(PC,[PC]
        {
            PC->ConsoleCommand(TEXT("Shot"));
        }),Time+2,false);
    };
    View(17,FVector(147200,145100,1620),FRotator(3,117,0));
    View(21,FVector(140400,161400,1410),FRotator(4,-49,0));
    View(13,FVector(144600,139800,1460),FRotator(6,99,0));
    View(9,FVector(141600,153200,1420),FRotator(6,-58,0));
}));

static FAutoConsoleCommandWithWorld SchoolCheck(TEXT("GoffTestSchool"),
    TEXT("Probe the GIS route from Alene Lane to Mountain View in a disposable standalone game."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone) return;
    for (TActorIterator<AMapBoundary> It(World); It; ++It)
    {
        It->CheckSchoolRoute();
        break;
    }
}));

void AMapBoundary::CheckSchoolRoute()
{
    auto* World=GetWorld();
    auto* PC=World->GetFirstPlayerController();
    APawn* Pawn=PC ? PC->GetPawn() : nullptr;
    TArray<FString> Lines;
    if (!Pawn || !FFileHelper::LoadFileToStringArray(Lines,
        *(FPaths::ProjectDir()/TEXT("../../gis/processed/school-route.csv"))) || Lines.IsEmpty()) return;
    int32 Missing=0,Blocked=0;
    const FTransform Start=Pawn->GetActorTransform();
    for (int32 I=0; I<Lines.Num(); ++I)
    {
        FString X,Y;
        if (!Lines[I].Split(TEXT(","),&X,&Y)) return;
        const FVector P(FCString::Atoi(*X),FCString::Atoi(*Y),0);
        if (I%100==0)
        {
            Pawn->SetActorLocation(P+FVector(0,0,15000),false,nullptr,ETeleportType::TeleportPhysics);
            UpdateStreaming();
            World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
            UpdateStreaming();
        }
        TArray<FHitResult> Hits;
        World->LineTraceMultiByObjectType(Hits,P+FVector(0,0,20000),P-FVector(0,0,20000),
            FCollisionObjectQueryParams::AllObjects,FCollisionQueryParams(TEXT("School"),true,Pawn));
        bool Road=false;
        for (const auto& Hit : Hits)
        {
            if (Hit.GetActor()==this) ++Blocked;
            if (!Hit.GetActor()) continue;
            const FString Label=Hit.GetActor()->GetActorLabel();
            Road |= Label.StartsWith(TEXT("Road ")) || Label.StartsWith(TEXT("Driveway ")) ||
                    Label.StartsWith(TEXT("Parking "));
        }
        if (!Road && ++Missing<=5) UE_LOG(LogTemp,Display,TEXT("School missing pavement %s"),*P.ToString());
    }
    Pawn->SetActorTransform(Start,false,nullptr,ETeleportType::TeleportPhysics);
    UE_LOG(LogTemp,Display,TEXT("School route samples=%d missing=%d blocked=%d"),Lines.Num(),Missing,Blocked);
}
#endif
