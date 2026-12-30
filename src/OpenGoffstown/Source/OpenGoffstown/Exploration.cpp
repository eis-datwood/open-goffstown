#include "Exploration.h"
#include "GoffEvents.h"
#include "GoffNet.h"
#include "GoffLan.h"
#include "GoffMenu.h"
#include "GoffSettings.h"
#include "GameFramework/PlayerState.h"
#include "MapFeatures.h"
#include "ColonialHouse.h"
#include "Landscaping.h"
#include "Inventory.h"
#include "Ladder.h"
#include "Bear.h"
#include "GoffHUD.h"
#include "GoffCar.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/Engine.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputMappingContext.h"

AExplorationMode::AExplorationMode()
{
    GameStateClass = AGoffEvents::StaticClass();
    DefaultPawnClass = AWalker::StaticClass();
    PlayerControllerClass = AGoffController::StaticClass();
    HUDClass = AGoffHUD::StaticClass();
}

void AExplorationMode::ChangeName(AController* Other,const FString& Name,bool bRename)
{
    if (!bRename || GoffNet::CanRename(Name)) Super::ChangeName(Other,Name,bRename);
}

void AExplorationMode::PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage)
{
    Super::PreLogin(Options,Address,UniqueId,ErrorMessage);
    if (ErrorMessage.IsEmpty()) ErrorMessage = GoffNet::CheckJoin(Options,Address);
}

void AExplorationMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    if (NewPlayer->IsLocalController() && NewPlayer->PlayerState)
    {
        // The host is named like any joiner, never after the computer. A headless server's own
        // stand-in player is hidden and out of the way.
        const bool bHeadless = GoffNet::IsHeadlessHost();
        NewPlayer->PlayerState->SetPlayerName(bHeadless ? TEXT("[Server]") : GoffNet::LocalPlayerName());
        if (bHeadless && NewPlayer->GetPawn())
        {
            NewPlayer->GetPawn()->SetActorHiddenInGame(true);
            NewPlayer->GetPawn()->SetActorEnableCollision(false);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Joined: %s"),NewPlayer->PlayerState ? *NewPlayer->PlayerState->GetPlayerName() : TEXT("?"));
}

void AExplorationMode::StartPlay()
{
    Super::StartPlay();
    if (GetNetMode() != NM_Client) { GoffNet::StartAdmin(); GoffLan::StartAnnouncing(); }
    const FString Map = GetWorld()->GetMapName();
    if (Map.Contains(TEXT("Alene")))
        GetWorld()->SpawnActor<AMapBoundary>(FVector::ZeroVector,FRotator::ZeroRotator);
    if (Map.EndsWith(TEXT("AleneTown")))
    {
        // The facade faces Alene Lane to the west. Origin is the front door threshold.
        GetWorld()->SpawnActor<APilotHome>(FVector(6781,6109,3362),FRotator(0,-102.5,0));
        AColonialHouse::SpawnAll(GetWorld());
        GetWorld()->SpawnActor<AForest>(FVector::ZeroVector,FRotator::ZeroRotator);   // before the yard, which plants into it
        GetWorld()->SpawnActor<AYardPlanting>(FVector::ZeroVector,FRotator::ZeroRotator);
        GetWorld()->SpawnActor<APowerLines>(FVector::ZeroVector,FRotator::ZeroRotator);
        GetWorld()->SpawnActor<ATransmissionLine>(FVector::ZeroVector,FRotator::ZeroRotator);
        // The silver Q5 sits at the foot of the driveway of 62 Alene Lane beside the garage, nose toward the road.
        {
            // Measured in the game by standing at the car's nose and typing GoffPos.
            const FVector Spot(7412,4290,3199);
            const FTransform Frame(FRotator::ZeroRotator,Spot);
            // Stand on the pavement, not on a tree crown or a roof: take the lowest upward-facing
            // surface within a few meters of the house floor.
            TArray<FHitResult> Hits;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(CarSpot),false);
            GetWorld()->LineTraceMultiByChannel(Hits,FVector(Spot.X,Spot.Y,Frame.GetLocation().Z+600),FVector(Spot.X,Spot.Y,Frame.GetLocation().Z-1500),ECC_WorldStatic,Query);
            double Low = TNumericLimits<double>::Max();
            for (const FHitResult& H : Hits) if (H.ImpactNormal.Z > .6 && !Cast<ATreeSpot>(H.GetActor())) Low = FMath::Min(Low,H.ImpactPoint.Z);
            if (Low < TNumericLimits<double>::Max())
            {
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
                GetWorld()->SpawnActor<AGoffQ5>(FVector(Spot.X,Spot.Y,Low + 90),FRotator(0,181.5,0),Params);
            }
            else UE_LOG(LogTemp,Warning,TEXT("Q5 spot has no ground"));
        }
        // The off-road car waits on Alene Lane beside the 62 mailbox, facing along the road.
        {
            const FVector Box(5245,6022,0);
            const double Toward = FMath::DegreesToRadians(174.4);
            const FVector2D Road(FMath::Cos(Toward),FMath::Sin(Toward));
            const FVector At(Box.X + Road.X*620 - Road.Y*500, Box.Y + Road.Y*620 + Road.X*500, 12000);
            FHitResult Ground;
            if (GetWorld()->LineTraceSingleByChannel(Ground,At,At-FVector(0,0,20000),ECC_WorldStatic))
            {
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
                GetWorld()->SpawnActor<AGoffCar>(Ground.ImpactPoint + FVector(0,0,120),
                    FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(Road.X,-Road.Y)),0),Params);
            }
        }
        // Two bikes beside the Q5, facing out along the driveway. Trace below
        // the garage roof and sample each spot independently on the slope.
        for (const FVector& Top : {FVector(6980,4570,3320),FVector(7250,4730,3320)})
        {
            FHitResult Ground;
            if (GetWorld()->LineTraceSingleByChannel(Ground,Top,Top-FVector(0,0,600),ECC_WorldStatic))
                GetWorld()->SpawnActor<AGoffSportBike>(Ground.ImpactPoint+FVector(0,0,70),FRotator(0,181.5,0));
        }
        // One of each tool lies about the ground floor. Local coordinates run along
        // the facade (X, wing on +X) and back from the front wall (Y).
        const FTransform HomeFrame(FRotator(0,-102.5,0),FVector(6781,6109,3362));
        struct FSpot { const TCHAR* Item; double X,Y; };
        for (const FSpot& Spot : {FSpot{TEXT("bat"),-330,240},FSpot{TEXT("hammer"),330,420},FSpot{TEXT("flashlight"),-300,560}})
        {
            const FVector Top = HomeFrame.TransformPosition(FVector(Spot.X,Spot.Y,200));
            FHitResult Floor;
            FVector Place = HomeFrame.TransformPosition(FVector(Spot.X,Spot.Y,4));
            if (GetWorld()->LineTraceSingleByChannel(Floor,Top,Top-FVector(0,0,320),ECC_Visibility))
                Place = Floor.ImpactPoint;
            if (auto* Item = GetWorld()->SpawnActor<APickup>(Place,FRotator(0,FMath::FRand()*360,0)))
                Item->Init(Spot.Item);
        }
        // A ladder stands against the garage's back wall (frame Y 711 is the wall's inner face, the slab is at -232).
        {
            const FVector Above = HomeFrame.TransformPosition(FVector(700,690,-100));
            FHitResult Floor;
            FVector Place = HomeFrame.TransformPosition(FVector(700,705,-232));
            if (GetWorld()->LineTraceSingleByChannel(Floor,Above,Above-FVector(0,0,300),ECC_Visibility)) Place = FVector(Place.X,Place.Y,Floor.ImpactPoint.Z);
            UE_LOG(LogTemp,Log,TEXT("Garage ladder at %s (floor hit %d)"),*Place.ToString(),(int32)Floor.bBlockingHit);
            if (auto* Item = GetWorld()->SpawnActor<APickup>(Place,FRotator(0,HomeFrame.Rotator().Yaw - 90,0)))
                Item->Init(TEXT("ladder"));
        }
        // A leaf blower hangs on the same wall, a couple of meters along from the ladder.
        {
            const FVector Above = HomeFrame.TransformPosition(FVector(480,690,-100));
            FHitResult Floor;
            FVector Place = HomeFrame.TransformPosition(FVector(480,705,-232));
            if (GetWorld()->LineTraceSingleByChannel(Floor,Above,Above-FVector(0,0,300),ECC_Visibility)) Place = FVector(Place.X,Place.Y,Floor.ImpactPoint.Z);
            UE_LOG(LogTemp,Log,TEXT("Garage leaf blower at %s (floor hit %d)"),*Place.ToString(),(int32)Floor.bBlockingHit);
            if (auto* Item = GetWorld()->SpawnActor<APickup>(Place,FRotator(0,HomeFrame.Rotator().Yaw - 90,0)))
                Item->Init(TEXT("blower"));
        }
        // House number, roadside position in town-local centimeters and yaw
        // toward the pavement. Generated from the town parcel layer by gis/mailboxes.py.
        struct FPost { const TCHAR* Number; double X,Y,Yaw; };
        const FPost Posts[] = {
#include "Mailboxes.inc"
        };
        for (const FPost& Post : Posts)
        {
            // Find the ground itself: step past anything else above it (tree crowns, roofs).
            double Z = 3300;
            FCollisionQueryParams Query(TEXT("MailboxGround"),false);
            const FVector Top(Post.X,Post.Y,12000);
            for (int32 Try=0;Try<12;++Try)
            {
                FHitResult Ground;
                if (!GetWorld()->LineTraceSingleByChannel(Ground,Top,Top-FVector(0,0,20000),ECC_WorldStatic,Query)) break;
                const AActor* Hit = Ground.GetActor();
                if (Hit && (Hit->GetClass()->GetName().Contains(TEXT("Landscape")) || Hit->ActorHasTag(TEXT("GroundPatch62"))))
                { Z = Ground.ImpactPoint.Z; break; }
                if (Ground.GetComponent()) Query.AddIgnoredComponent(Ground.GetComponent()); else break;
            }
            if (auto* Box = GetWorld()->SpawnActor<AMailbox>(FVector(Post.X,Post.Y,Z),FRotator(0,Post.Yaw,0)))
                Box->SetNumber(Post.Number);
        }
    }
}

namespace
{
    constexpr const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
    constexpr const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
    constexpr const TCHAR* PaintPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

    // Skins are a mesh plus a material instance. Adding a skin means adding a row.
    struct FSkin { const TCHAR* Mesh; const TCHAR* Paint; };
    const FSkin Skins[] = {
        {TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"),
         TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_01_New.MI_Manny_01_New")},
        {TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"),
         TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_02_New.MI_Manny_02_New")},
        {TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"),
         TEXT("/Game/Characters/Mannequins/Materials/Quinn/MI_Quinn_01.MI_Quinn_01")},
        {TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"),
         TEXT("/Game/Characters/Mannequins/Materials/Quinn/MI_Quinn_02.MI_Quinn_02")},
        {TEXT("/Game/OpenGoffstown/Characters/Workshop/Player_Workshop.Player_Workshop"), nullptr},
        {TEXT("/Game/OpenGoffstown/Characters/Peels/Player_Peels.Player_Peels"), nullptr},
    };
    constexpr uint8 WorkshopSkin = 4, PeelsSkin = 5;
    bool UsesWorkshopRig(int32 Outfit) { return Outfit == WorkshopSkin || Outfit == PeelsSkin; }
    constexpr const TCHAR* OutfitNames[] = {TEXT("Manny Classic"),TEXT("Manny Field"),TEXT("Quinn Classic"),TEXT("Quinn Field"),TEXT("Workshop"),TEXT("Peels")};
    constexpr const TCHAR* OutfitIds[] = {TEXT("manny-classic"),TEXT("manny-field"),TEXT("quinn-classic"),TEXT("quinn-field"),TEXT("workshop"),TEXT("peels")};
    static_assert(UE_ARRAY_COUNT(Skins) == UE_ARRAY_COUNT(OutfitNames) && UE_ARRAY_COUNT(Skins) == UE_ARRAY_COUNT(OutfitIds));
    constexpr auto MannequinAnim = TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C");

    UAnimSequenceBase* WorkshopMotion(const TCHAR* Clip)
    {
        return LoadObject<UAnimSequenceBase>(nullptr,*FString::Printf(
            TEXT("/Game/OpenGoffstown/Characters/Workshop/Motions/%s.%s"),Clip,Clip));
    }

    void PlayWorkshopClip(USkeletalMeshComponent* Mesh,UAnimSequenceBase* Clip,bool bLoop)
    {
        // PlayAnimation only initializes its graph when AnimationMode changes.
        if (!Mesh->GetSingleNodeInstance())
            Mesh->SetAnimationMode(EAnimationMode::AnimationCustomMode);
        Mesh->PlayAnimation(Clip,bLoop);
    }

    float WorkshopYaw(const USkeletalMesh* Mesh)
    {
        const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
        const int32 Toe = Ref.FindBoneIndex(TEXT("ball_l"));
        const int32 Foot = Ref.FindBoneIndex(TEXT("foot_l"));
        if (Toe == INDEX_NONE || Foot == INDEX_NONE) return 0.f;
        auto Position = [&Ref](int32 Bone)
        {
            FTransform Pose = Ref.GetRefBonePose()[Bone];
            while ((Bone = Ref.GetParentIndex(Bone)) != INDEX_NONE)
                Pose *= Ref.GetRefBonePose()[Bone];
            return Pose.GetLocation();
        };
        return -(Position(Toe) - Position(Foot)).Rotation().Yaw;
    }

    // Sounds are synthesized so the game needs no audio files yet. Replace with
    // recorded cues per material when sound design starts.
    enum class ESound { Thud, Whoosh, Crash, Glass };
    void PlaySynth(UWorld* World,ESound Kind,const FVector& Where,float Size = 1.f)
    {
        if (!World || World->GetNetMode() == NM_DedicatedServer) return;
        constexpr int32 Rate = 22050;
        const float Length = Kind == ESound::Glass ? .9f : Kind == ESound::Crash ? 1.1f : Kind == ESound::Whoosh ? .32f : .34f;
        const int32 Count = int32(Rate*Length);
        TArray<int16> Samples;
        Samples.SetNumUninitialized(Count);
        FRandomStream Dice(FMath::Rand());
        float Lowpass = 0;
        TArray<float> Clicks;
        for (int32 I=0;I<(Kind == ESound::Glass ? 40 : 9);++I) Clicks.Add(.02f + Dice.FRand()*(Kind == ESound::Glass ? .7f : .8f));
        for (int32 I=0;I<Count;++I)
        {
            const float T = float(I)/Rate, Noise = Dice.FRand()*2-1;
            float Value = 0;
            switch (Kind)
            {
                case ESound::Thud:
                {
                    // Low body thump plus a short dull slap. Bigger things sound lower.
                    const float Pitch = FMath::Lerp(130.f,55.f,FMath::Clamp(Size,0.f,1.f));
                    Lowpass += (Noise-Lowpass)*.25f;
                    Value = FMath::Sin(2*PI*Pitch*T*(1-.5f*T))*FMath::Exp(-14*T)*.8f + Lowpass*FMath::Exp(-55*T)*.7f;
                    break;
                }
                case ESound::Whoosh:
                {
                    Lowpass += (Noise-Lowpass)*(.06f+.5f*T);
                    const float Envelope = FMath::Square(FMath::Sin(PI*T/Length));
                    Value = Lowpass*Envelope*.9f;
                    break;
                }
                case ESound::Glass:
                {
                    // Bright burst followed by falling shards.
                    Lowpass += (Noise-Lowpass)*.85f;
                    Value = (Noise-Lowpass)*FMath::Exp(-6*T)*.8f;
                    for (float Click : Clicks)
                        if (T > Click) Value += Noise*FMath::Exp(-220*(T-Click))*.25f;
                    break;
                }
                case ESound::Crash:
                {
                    Lowpass += (Noise-Lowpass)*.5f;
                    Value = Lowpass*FMath::Exp(-7*T)*.7f + FMath::Sin(2*PI*70*T)*FMath::Exp(-9*T)*.5f;
                    for (float Click : Clicks)
                        if (T > Click) Value += Noise*FMath::Exp(-90*(T-Click))*.4f;
                    break;
                }
            }
            Samples[I] = int16(FMath::Clamp(Value,-1.f,1.f)*30000);
        }
        auto* Wave = NewObject<USoundWaveProcedural>();
        Wave->SetSampleRate(Rate);
        Wave->NumChannels = 1;
        Wave->Duration = Length;
        Wave->bLooping = false;
        Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Count*sizeof(int16));
        static TStrongObjectPtr<USoundAttenuation> Falloff;
        if (!Falloff)
        {
            Falloff.Reset(NewObject<USoundAttenuation>(GetTransientPackage()));
            Falloff->Attenuation.bAttenuate = true;
            Falloff->Attenuation.bSpatialize = true;
            Falloff->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
            Falloff->Attenuation.AttenuationShapeExtents = FVector(250,0,0);
            Falloff->Attenuation.FalloffDistance = 3500;
        }
        UGameplayStatics::PlaySoundAtLocation(World,Wave,Where,1.f,.9f+.2f*FMath::FRand(),0,Falloff.Get());
    }

    // Health pool for each thing that can be struck. Server only.
    TMap<TTuple<TWeakObjectPtr<UObject>,int32>,float> Wear;

    void ScatterDebris(UWorld* World,const FBox& Box,UMaterialInterface* Paint,const FVector& Point,const FVector& Direction,float Power = 1.f)
    {
        if (!World || !Box.IsValid) return;
        auto* Cube = LoadObject<UStaticMesh>(nullptr,CubePath);
        const FVector Size = Box.GetSize();
        const int32 Count = FMath::Clamp(int32(Size.X*Size.Y*Size.Z/4.0e5)+4,4,14);
        for (int32 I=0;I<Count;++I)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Chunk = World->SpawnActor<AStaticMeshActor>(FMath::RandPointInBox(Box),FRotator(FMath::FRand()*360,FMath::FRand()*360,FMath::FRand()*360),Params);
            if (!Chunk) continue;
            auto* Part = Chunk->GetStaticMeshComponent();
            Part->SetMobility(EComponentMobility::Movable);
            Part->SetStaticMesh(Cube);
            if (Paint) Part->SetMaterial(0,Paint);
            const FVector Scale = FVector(FMath::Clamp(Size.X/3,8.,60.),FMath::Clamp(Size.Y/3,8.,60.),FMath::Clamp(Size.Z/3,8.,60.))*FMath::FRandRange(.4f,1.f)/100;
            Part->SetWorldScale3D(Scale);
            Part->SetCollisionProfileName(TEXT("PhysicsActor"));
            Part->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
            Part->SetSimulatePhysics(true);
            Part->AddImpulse((Direction*FMath::FRandRange(250.f,650.f)*Power+FMath::VRand()*220*Power+FVector(0,0,160*Power))*Part->GetMass()*.5);
            Chunk->Tags.Add(TEXT("Debris"));
            Chunk->SetLifeSpan(9 + FMath::FRand()*4);
        }
    }
}

// A vehicle smashing into something small. Used by the mailbox.
void GoffSmashEffect(UWorld* World,const FBox& Box,UMaterialInterface* Paint,const FVector& Point,const FVector& Direction,float Power)
{
    PlaySynth(World,ESound::Crash,Point);
    ScatterDebris(World,Box,Paint,Point,Direction,Power);
}

AWalker::AWalker(const FObjectInitializer& Init)
    : Super(Init.SetDefaultSubobjectClass<UWalkerMesh>(ACharacter::MeshComponentName))
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(32,84);
    BaseEyeHeight = 70;
    // The camera rides a boom that is zero length in first person.
    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
    Boom->SetupAttachment(GetCapsuleComponent());
    Boom->SetRelativeLocation(FVector(0,0,BaseEyeHeight));
    Boom->TargetArmLength = 0;
    Boom->bUsePawnControlRotation = true;
    Boom->bDoCollisionTest = true;
    Boom->ProbeSize = 12;
    Eyes = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eyes->SetupAttachment(Boom,USpringArmComponent::SocketName);

    Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PaintMarker"));
    Marker->SetupAttachment(GetRootComponent());
    Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Marker->SetCastShadow(false);
    Marker->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Rifle(TEXT("/Game/OpenGoffstown/PrivateM4/SM_ClassicM4.SM_ClassicM4"));
    if (Rifle.Succeeded()) Marker->SetStaticMesh(Rifle.Object);

    Inventory = CreateDefaultSubobject<UInventoryComponent>(TEXT("Inventory"));

    // Flashlight beam follows the view direction.
    Beam = CreateDefaultSubobject<USpotLightComponent>(TEXT("Beam"));
    Beam->SetupAttachment(Boom); // At the head, so third person lights from the character, not the camera.
    Beam->SetRelativeLocation(FVector(22,14,-8));
    Beam->SetIntensityUnits(ELightUnits::Candelas);
    Beam->SetIntensity(2200);
    Beam->SetInnerConeAngle(6);
    Beam->SetOuterConeAngle(20);
    Beam->SetAttenuationRadius(4000);
    Beam->SetVisibility(false);

    // Held items exist twice: a viewmodel for the owner's first-person view that
    // swings procedurally, and a copy in the character's right hand for everyone else.
    ViewRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ViewRoot"));
    ViewRoot->SetupAttachment(Eyes);
    ViewRoot->SetRelativeLocation(FVector(58,26,-32));
    HandRoot = CreateDefaultSubobject<USceneComponent>(TEXT("HandRoot"));
    HandRoot->SetupAttachment(GetMesh(),TEXT("hand_r"));

    // Skinned character. Locomotion comes from the Animation Blueprint copied
    // from the engine's Third Person template.
    GetMesh()->SetRelativeLocation(FVector(0,0,-84));
    GetMesh()->SetRelativeScale3D(FVector(.86));
    GetMesh()->SetRelativeRotation(FRotator(0,-90,0));
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FClassFinder<UAnimInstance> Locomotion(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
    if (Locomotion.Succeeded()) GetMesh()->SetAnimInstanceClass(Locomotion.Class);
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> Attack(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
    if (Attack.Succeeded()) SwingAnim = Attack.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> Chop(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"));
    if (Chop.Succeeded()) ToolAnim = Chop.Object;

    auto* Movement = GetCharacterMovement();
    Movement->MaxWalkSpeed = 170;
    Movement->MaxStepHeight = 32;
    Movement->JumpZVelocity = 360;
    Movement->AirControl = .2f;
    Movement->NavAgentProps.bCanCrouch = true;
    Movement->SetCrouchedHalfHeight(52);
    Movement->MaxWalkSpeedCrouched = 90;
}

void AWalker::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWalker,Skin);
    DOREPLIFETIME(AWalker,Climbing);
    DOREPLIFETIME(AWalker,bTorch);
    DOREPLIFETIME(AWalker,bDowned);
    DOREPLIFETIME(AWalker,bBikeCrash);
    DOREPLIFETIME(AWalker,EventTeam);
    DOREPLIFETIME(AWalker,ProtectedUntil);
    DOREPLIFETIME(AWalker,bSeated);
}

void AWalker::BeginPlay()
{
    Super::BeginPlay();
    if (IsLocallyControlled())
    {
        GoffSettings::Load(); ApplyRunSetting();
        // The default near plane (10 cm) clips walls when the eye is close to them; the house walls are 20 cm thick.
        if (IConsoleVariable* Near = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SetNearClipPlane"))) Near->Set(2.f);
    }
    // First thing a player sees in a built game is the main menu (not in the editor).
    if (IsLocallyControlled() && GetNetMode() != NM_DedicatedServer && !GetWorld()->IsPlayInEditor())
        if (auto* GI = Cast<UGoffGameInstance>(GetGameInstance()); GI && !GI->bStarted)
            GI->ShowMenu(false);
    Inventory->Changed.AddUObject(this,&AWalker::ApplyHeld);
    if (IsLocallyControlled()) ApplyPreferredOutfit();
#if !UE_BUILD_SHIPPING
    if (IsLocallyControlled() && HasAuthority() && FParse::Param(FCommandLine::Get(),TEXT("WorkshopSeatCheck")))
        Skin = WorkshopSkin;
    if (IsLocallyControlled() && HasAuthority() && FParse::Param(FCommandLine::Get(),TEXT("WorkshopPreview")))
    {
        Skin = WorkshopSkin;
        if (!bThirdPerson) TogglePerspective();
        FTimerHandle CaptureTimer;
        GetWorldTimerManager().SetTimer(CaptureTimer,FTimerDelegate::CreateWeakLambda(this,[this]
        {
            if (FParse::Param(FCommandLine::Get(),TEXT("WorkshopRunCheck")))
            {
                auto* Run = WorkshopMotion(TEXT("Workshop_MF_Unarmed_Jog_Fwd"));
                if (!Run) return;
                GetMesh()->PlayAnimation(Run,true);
                SwingStart = GetWorld()->GetTimeSeconds();
                SwingLength = Run->GetPlayLength() + 1.f;
                FTimerHandle RunTimer;
                GetWorldTimerManager().SetTimer(RunTimer,FTimerDelegate::CreateWeakLambda(this,[this]
                {
                    const float RootDrift = FVector::Distance(
                        GetMesh()->GetSocketLocation(TEXT("root")),GetMesh()->GetComponentLocation());
                    const float PelvisOffset = FVector::Distance(
                        GetMesh()->GetSocketLocation(TEXT("pelvis")),GetActorLocation());
                    UE_LOG(LogTemp,Display,TEXT("Workshop run %s: visual root drift %.2f cm, pelvis offset %.2f cm"),
                        RootDrift < 5.f && PelvisOffset < 45.f ? TEXT("PASS") : TEXT("FAIL"),RootDrift,PelvisOffset);
                    if (auto* PC = Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("Shot"));
                }),Run->GetPlayLength()*.8f,false);
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("Workshop bounds %s extent %s at %s"),
                *GetMesh()->Bounds.Origin.ToString(),*GetMesh()->Bounds.BoxExtent.ToString(),*GetActorLocation().ToString());
            if (auto* PC = Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("Shot"));
        }),3.f,false);
    }
#endif
    ApplySkin();
    RefreshHeld();
    ApplyView();
}

void AWalker::ApplySkin()
{
    const FSkin& Choice = Skins[Skin % UE_ARRAY_COUNT(Skins)];
    const bool bWorkshop = UsesWorkshopRig(Skin);
    auto* Body = LoadObject<USkeletalMesh>(nullptr,Choice.Mesh);
    auto* AnimClass = bWorkshop ? nullptr : LoadClass<UAnimInstance>(nullptr,MannequinAnim);
    auto* Idle = bWorkshop ? WorkshopMotion(TEXT("Workshop_MM_Idle")) : nullptr;
    if (!Body || (bWorkshop ? !Idle : !AnimClass))
    {
        UE_LOG(LogTemp,Warning,TEXT("Could not apply character outfit %u"),Skin);
        return;
    }
    GetMesh()->SetAnimInstanceClass(nullptr);
    GetMesh()->EmptyOverrideMaterials();
    GetMesh()->SetSkeletalMesh(Body);
    // The mannequin Control Rig expects a different hierarchy. Evaluate the
    // retargeted sequences directly until Workshop has a native locomotion graph.
    if (bWorkshop) PlayWorkshopClip(GetMesh(),Idle,true);
    else GetMesh()->SetAnimInstanceClass(AnimClass);
    // Fit the 180 cm Workshop export to the 168 cm gameplay capsule.
    GetMesh()->SetRelativeScale3D(FVector(Skin == PeelsSkin ? .89 : bWorkshop ? .94 : .86));
    ApplyDowned();
    if (auto* Paint = Choice.Paint ? LoadObject<UMaterialInterface>(nullptr,Choice.Paint) : nullptr)
        for (int32 I=0;I<GetMesh()->GetNumMaterials();++I) GetMesh()->SetMaterial(I,Paint);
    RefreshSeatAppearance();
    ApplyView();
    if (bWorkshop)
        UE_LOG(LogTemp,Display,TEXT("%s outfit applied: %s, idle %s, third person %d"),
            OutfitName(Skin),*Body->GetName(),*Idle->GetName(),bThirdPerson);
}

void AWalker::OpenCharacterMenu()
{
    if (IsLocallyControlled())
        if (auto* Menu = Cast<UGoffGameInstance>(GetGameInstance())) Menu->ShowMenu(true,true);
}

int32 AWalker::OutfitCount() { return UE_ARRAY_COUNT(Skins); }
const TCHAR* AWalker::OutfitName(int32 Index) { return OutfitNames[Index]; }
const TCHAR* AWalker::OutfitId(int32 Index) { return OutfitIds[Index]; }
int32 AWalker::PreferredOutfit()
{
    return OutfitIndex(GoffSettings::OutfitId);
}

int32 AWalker::OutfitIndex(const FString& Id)
{
    for (int32 I=0; I<OutfitCount(); ++I)
        if (Id == OutfitId(I)) return I;
    return 0;
}

bool AWalker::SetupOutfitPreview(USkeletalMeshComponent* Mesh,int32 Index)
{
    if (!Mesh || Index < 0 || Index >= OutfitCount()) return false;
    const auto& Choice = Skins[Index];
    auto* Body = LoadObject<USkeletalMesh>(nullptr,Choice.Mesh);
    if (!Body) return false;
    Mesh->SetSkeletalMesh(Body);
    Mesh->SetRelativeRotation(FRotator(0,UsesWorkshopRig(Index) ? WorkshopYaw(Body) : -90.f,0));
    Mesh->SetRelativeScale3D(FVector(Index == PeelsSkin ? .89 : UsesWorkshopRig(Index) ? .94 : .86));
    if (auto* Paint = Choice.Paint ? LoadObject<UMaterialInterface>(nullptr,Choice.Paint) : nullptr)
        for (int32 I=0;I<Mesh->GetNumMaterials();++I) Mesh->SetMaterial(I,Paint);
    auto* Idle = UsesWorkshopRig(Index) ? WorkshopMotion(TEXT("Workshop_MM_Idle"))
        : LoadObject<UAnimSequenceBase>(nullptr,TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
    if (Idle)
    {
        Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Mesh->PlayAnimation(Idle,true);
    }
    return true;
}

void AWalker::ApplyPreferredOutfit()
{
    const auto* Car = Cast<AGoffCar>(GetAttachParentActor());
    const bool bLocalCarDriver = GetNetMode() == NM_Standalone && Car
        && Car->IsLocallyControlled() && Car->IsDriver(this);
    if ((IsLocallyControlled() || bLocalCarDriver) && Skin != PreferredOutfit())
        ServerSetSkin(static_cast<uint8>(PreferredOutfit()));
}

void AWalker::ServerSetSkin_Implementation(uint8 Value)
{
    if (Value >= UE_ARRAY_COUNT(Skins)) return;
    Skin = Value;
    ApplySkin();
}

void AWalker::ApplyHeld()
{
    if (!EventTeam)
    {
        ReleaseScope();
        ZoomIndex=0;
    }
    RefreshHeld();
    ApplyView();
}

void AWalker::RefreshHeld()
{
    for (auto& Part : HeldParts) if (Part) Part->DestroyComponent();
    for (auto& Part : ViewParts) if (Part) Part->DestroyComponent();
    HeldParts.Reset(); ViewParts.Reset(); Lenses.Reset();
    const FName Id = Inventory->GetHeldId();
    TArray<FItemPart> Parts;
    if (Marker) Marker->SetVisibility(EventTeam != 0);
    if (EventTeam)
    {
        Beam->SetVisibility(false);
        return;
    }
    ItemParts(Id,Parts);
    auto* Paint = LoadObject<UMaterialInterface>(nullptr,PaintPath);
    for (int32 Copy=0;Copy<2;++Copy)
        for (int32 I=0;I<Parts.Num();++I)
        {
            UMaterialInstanceDynamic* Material = nullptr;
            UPrimitiveComponent* C = MakeItemPart(this,Parts[I],Paint,Material);
            C->SetupAttachment(Copy ? ViewRoot.Get() : HandRoot.Get());
            C->SetCastShadow(false);
            C->RegisterComponent();
            (Copy ? ViewParts : HeldParts).Add(C);
            if (I == Parts.Num()-1 && Id == TEXT("flashlight")) Lenses.Add(Material);
        }
    for (UMaterialInstanceDynamic* Lens : Lenses)
        if (Lens) Lens->SetVectorParameterValue(TEXT("Color"),bTorch ? FLinearColor(1,.95,.6) : FLinearColor(.12,.12,.1));
    Beam->SetVisibility(!EventTeam && bTorch && Id == TEXT("flashlight"));
}

void AWalker::ApplyView()
{
    // First person shows the real body (so punches have real arms) minus the head.
    // Other players are always seen whole. Only your own first-person body loses its head.
    const bool bShowAll = bBikeCrash || bSeated || bThirdPerson || !IsLocallyControlled();
    for (const TCHAR* Bone : {TEXT("head"),TEXT("thigh_l"),TEXT("thigh_r")})
    {
        if (bShowAll) GetMesh()->UnHideBoneByName(Bone);
        else GetMesh()->HideBoneByName(Bone,PBO_None);
    }
    for (auto& Part : HeldParts) if (Part)
    {
        Part->SetOwnerNoSee(!bThirdPerson);
        Part->SetVisibility(!bSeated);
    }
    for (auto& Part : ViewParts) if (Part)
    {
        Part->SetOnlyOwnerSee(true);
        Part->SetVisibility(!bSeated && !bThirdPerson);
    }
}

void AWalker::SetupPlayerInputComponent(UInputComponent* Input)
{
    ReleaseScope();
    Super::SetupPlayerInputComponent(Input);
    auto* Player = CastChecked<APlayerController>(Controller)->GetLocalPlayer();
    auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player);
    auto* Bindings = CastChecked<UEnhancedInputComponent>(Input);
    if (!Subsystem) return;
    if (Controls) Subsystem->RemoveMappingContext(Controls);
    Bindings->ClearBindingsForObject(this);   // so the menu can rebuild after a key change
    Controls = NewObject<UInputMappingContext>(this);
    auto Action = [&](FKey Key)
    {
        auto* A = NewObject<UInputAction>(Controls);
        A->ValueType = EInputActionValueType::Axis1D;
        Controls->MapKey(A,Key);
        return A;
    };
    int32 Direction = 0;
    using GoffSettings::EBind;
    for (FKey Key : {GoffSettings::Key(EBind::Forward),GoffSettings::Key(EBind::Back),GoffSettings::Key(EBind::Left),GoffSettings::Key(EBind::Right),EKeys::MouseX,EKeys::MouseY})
        Bindings->BindAction(Action(Key),ETriggerEvent::Triggered,this,&AWalker::Axis,Direction++);
    auto* Sprint = Action(GoffSettings::Key(EBind::Run));
    Bindings->BindAction(Sprint,ETriggerEvent::Started,this,&AWalker::Run,true);
    Bindings->BindAction(Sprint,ETriggerEvent::Completed,this,&AWalker::Run,false);
    // Hold Ctrl or C to crouch.
    for (FKey Key : {GoffSettings::Key(EBind::Crouch),EKeys::C})
    {
        auto* Duck = Action(Key);
        Bindings->BindAction(Duck,ETriggerEvent::Started,this,&AWalker::Stoop,true);
        Bindings->BindAction(Duck,ETriggerEvent::Completed,this,&AWalker::Stoop,false);
    }
    auto* Leap = Action(GoffSettings::Key(EBind::Jump));
    Bindings->BindAction(Leap,ETriggerEvent::Started,this,&AWalker::Jump);
    Bindings->BindAction(Leap,ETriggerEvent::Completed,this,&AWalker::StopJumping);
    // Left click uses the held item, right click interacts (doors, switches).
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Primary)),ETriggerEvent::Started,this,&AWalker::ServerPrimary);
    auto* Use = Action(GoffSettings::Key(EBind::Use));
    Bindings->BindAction(Use,ETriggerEvent::Started,this,&AWalker::UseOrScope);
    Bindings->BindAction(Use,ETriggerEvent::Completed,this,&AWalker::ReleaseScope);
    Bindings->BindAction(Use,ETriggerEvent::Canceled,this,&AWalker::ReleaseScope);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::View)),ETriggerEvent::Started,this,&AWalker::TogglePerspective);
    // Y flips the vertical mouse look, in case the sign is wrong for your mouse or settings.
    Bindings->BindAction(Action(EKeys::Escape),ETriggerEvent::Started,this,&AWalker::OpenMenu);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::InvertLook)),ETriggerEvent::Started,this,&AWalker::FlipLook);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Flip)),ETriggerEvent::Started,this,&AWalker::CarCommand,0);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Home)),ETriggerEvent::Started,this,&AWalker::CarCommand,1);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Lights)),ETriggerEvent::Started,this,&AWalker::CarCommand,2);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Skin)),ETriggerEvent::Started,this,&AWalker::OpenCharacterMenu);
    int32 Slot = 0;
    for (FKey Key : {EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six})
        Bindings->BindAction(Action(Key),ETriggerEvent::Started,this,&AWalker::Choose,Slot++);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::Drop)),ETriggerEvent::Started,this,&AWalker::ServerDrop);
    Bindings->BindAction(Action(GoffSettings::Key(EBind::DropPad)),ETriggerEvent::Started,this,&AWalker::ServerDrop);
    Bindings->BindAction(Action(EKeys::MouseScrollUp),ETriggerEvent::Started,this,&AWalker::ScrollWheel,-1);
    Bindings->BindAction(Action(EKeys::MouseScrollDown),ETriggerEvent::Started,this,&AWalker::ScrollWheel,1);
    Bindings->BindAction(Action(EKeys::PageUp),ETriggerEvent::Started,this,&AWalker::ZoomFollow,-1);
    Bindings->BindAction(Action(EKeys::PageDown),ETriggerEvent::Started,this,&AWalker::ZoomFollow,1);

    // Controller. Left stick move, right stick look, A jump, B crouch, X interact, Y view,
    // RT use item, LT aim, L3 run, bumpers change item, D-pad car shortcuts, Start menu.
    Bindings->BindAction(Action(EKeys::Gamepad_LeftY),ETriggerEvent::Triggered,this,&AWalker::Axis,0);
    Bindings->BindAction(Action(EKeys::Gamepad_LeftX),ETriggerEvent::Triggered,this,&AWalker::Axis,3);
    Bindings->BindAction(Action(EKeys::Gamepad_RightX),ETriggerEvent::Triggered,this,&AWalker::Look,4);
    Bindings->BindAction(Action(EKeys::Gamepad_RightY),ETriggerEvent::Triggered,this,&AWalker::Look,5);
    auto* PadRun = Action(EKeys::Gamepad_LeftThumbstick);
    Bindings->BindAction(PadRun,ETriggerEvent::Started,this,&AWalker::Run,true);
    Bindings->BindAction(PadRun,ETriggerEvent::Completed,this,&AWalker::Run,false);
    auto* PadDuck = Action(EKeys::Gamepad_FaceButton_Right);
    Bindings->BindAction(PadDuck,ETriggerEvent::Started,this,&AWalker::Stoop,true);
    Bindings->BindAction(PadDuck,ETriggerEvent::Completed,this,&AWalker::Stoop,false);
    auto* PadJump = Action(EKeys::Gamepad_FaceButton_Bottom);
    Bindings->BindAction(PadJump,ETriggerEvent::Started,this,&AWalker::Jump);
    Bindings->BindAction(PadJump,ETriggerEvent::Completed,this,&AWalker::StopJumping);
    Bindings->BindAction(Action(EKeys::Gamepad_RightTriggerAxis),ETriggerEvent::Started,this,&AWalker::ServerPrimary);
    for (FKey Key : {EKeys::Gamepad_FaceButton_Left,EKeys::Gamepad_LeftTriggerAxis})
    {
        auto* PadUse = Action(Key);
        Bindings->BindAction(PadUse,ETriggerEvent::Started,this,&AWalker::UseOrScope);
        Bindings->BindAction(PadUse,ETriggerEvent::Completed,this,&AWalker::ReleaseScope);
        Bindings->BindAction(PadUse,ETriggerEvent::Canceled,this,&AWalker::ReleaseScope);
    }
    Bindings->BindAction(Action(EKeys::Gamepad_FaceButton_Top),ETriggerEvent::Started,this,&AWalker::TogglePerspective);
    Bindings->BindAction(Action(EKeys::Gamepad_Special_Right),ETriggerEvent::Started,this,&AWalker::OpenMenu);
    Bindings->BindAction(Action(EKeys::Gamepad_LeftShoulder),ETriggerEvent::Started,this,&AWalker::ScrollWheel,-1);
    Bindings->BindAction(Action(EKeys::Gamepad_RightShoulder),ETriggerEvent::Started,this,&AWalker::ScrollWheel,1);
    Bindings->BindAction(Action(EKeys::Gamepad_DPad_Up),ETriggerEvent::Started,this,&AWalker::CarCommand,0);
    Bindings->BindAction(Action(EKeys::Gamepad_DPad_Down),ETriggerEvent::Started,this,&AWalker::CarCommand,1);
    Bindings->BindAction(Action(EKeys::Gamepad_DPad_Left),ETriggerEvent::Started,this,&AWalker::CarCommand,2);
    Bindings->BindAction(Action(EKeys::Gamepad_DPad_Right),ETriggerEvent::Started,this,&AWalker::OpenCharacterMenu);
    Subsystem->AddMappingContext(Controls,0);
}

// A stick reports a held position, a mouse reports movement, so scale by frame time.
void AWalker::Look(const FInputActionValue& Value,int32 Direction)
{
    constexpr float StickLookRate = 50.f;
    Axis(FInputActionValue(Value.Get<float>()*StickLookRate*GetWorld()->GetDeltaSeconds()),Direction);
}

void AWalker::UnPossessed()
{
    ReleaseScope();
    if (auto* PC = Cast<APlayerController>(Controller))
        if (auto* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
            if (Controls) Sub->RemoveMappingContext(Controls);
    if (EventTeam && HasAuthority())
    {
        if (auto* Events = GetWorld()->GetGameState<AGoffEvents>()) Events->Leaving(this);
        SetEventTeam(0);
    }
    Super::UnPossessed();
}


void AWalker::Axis(const FInputActionValue& Value,int32 Direction)
{
    float Amount = Value.Get<float>();
    if (Direction>=4) Amount /= ScopePower();
    if (bDowned && Direction < 4) return;
    switch (Direction)
    {
        case 0: case 1:
            // On a ladder forward and back run along it.
            AddMovementInput(Climbing ? Climbing->Up() : GetActorForwardVector(),Direction==0 ? Amount : -Amount);
            break;
        case 2: case 3: if (!Climbing) AddMovementInput(GetActorRightVector(),Direction==2 ? -Amount : Amount); break;
        case 4: AddControllerYawInput(Amount); break;
        // Mouse away from you looks up (verified in PIE). The upcoming "Invert mouse Y"
        // setting should flip this sign.
        case 5: AddControllerPitchInput(GoffSettings::bInvertLook ? Amount : -Amount); break;
    }
}

void AWalker::OpenMenu()
{
    ReleaseScope();
    if (auto* GI = Cast<UGoffGameInstance>(GetGameInstance())) GI->ShowMenu(true);
}

void AWalker::FlipLook()
{
    GoffSettings::bInvertLook = !GoffSettings::bInvertLook;
    GoffSettings::Save();
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1,2.f,FColor::Yellow,GoffSettings::bInvertLook ? TEXT("Mouse look: inverted") : TEXT("Mouse look: normal"));
}

void AWalker::TogglePerspective()
{
    if (bScoped) return;
    bThirdPerson = !bThirdPerson;
    if (bCarCam || bTumbling)
    {
        if (bCarCam && Controller) Controller->SetControlRotation(FRotator(bThirdPerson ? -16 : -3,0,0));
        ApplyView();
        return;
    }
    Boom->TargetArmLength = bThirdPerson ? WalkFollowDistance : 0;
    Boom->SocketOffset = bThirdPerson ? FVector(0,40,25) : FVector(26,0,0);
    ApplyView();
}

void AWalker::ZoomFollow(int32 Step)
{
    if (!bThirdPerson || bTumbling) return;
    float& Distance = bSeated ? RideFollowDistance : WalkFollowDistance;
    Distance = GoffSettings::StepFollowZoom(Distance,Step,bSeated);
    Boom->TargetArmLength = Distance;
}

void AWalker::UseOrScope()
{
    if (!EventTeam) { ServerUse(); return; }
    if (!IsLocallyControlled() || bSeated || bDowned || bBikeCrash) return;
    bScoped=true;
    GetMesh()->SetOwnerNoSee(true);
    Marker->SetOwnerNoSee(true);
}

void AWalker::ReleaseScope()
{
    if (!bScoped) return;
    bScoped=false;
    GetMesh()->SetOwnerNoSee(false);
    Marker->SetOwnerNoSee(false);
}

void AWalker::ScrollWheel(int32 Step)
{
    if (bScoped)
    {
        ZoomIndex=FMath::Clamp(ZoomIndex-Step,0,2);
        return;
    }
    if (EventTeam && !bThirdPerson) return;
    if (bThirdPerson) ZoomFollow(Step);
    else if (!bSeated) Cycle(Step);
}

void AWalker::Stoop(bool Down)
{
    if (Down) Crouch(); else UnCrouch();
}

// Shift is held: running normally, walking when "run by default" is on.
void AWalker::Run(bool ShiftHeld)
{
    const bool bRun = GoffSettings::bAlwaysRun ? !ShiftHeld : ShiftHeld;
    GetCharacterMovement()->MaxWalkSpeed = bRun ? 480 : 170;
    if (!HasAuthority()) ServerRun(bRun);
}
void AWalker::ApplyRunSetting() { Run(false); }
void AWalker::ServerRun_Implementation(bool Running) { GetCharacterMovement()->MaxWalkSpeed = Running ? 480 : 170; }

void AWalker::ApplySeated()
{
    // Never turn the attached capsule with world-space look input during a flip.
    bUseControllerRotationYaw = !bSeated;
    GetCapsuleComponent()->SetCollisionEnabled(bSeated ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
    // Seated, the walker is carried by the car. Its own movement must not run at all: on the
    // joined machine it keeps sending moves the server disagrees with, and the corrections
    // snap the player around inside the car (the stutter).
    GetCharacterMovement()->SetComponentTickEnabled(!bSeated);
    RefreshSeatAppearance();
    if (bSeated)
    {
        SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
        GetCharacterMovement()->DisableMovement();
    }
    else
    {
        SetActorHiddenInGame(false);
        GetCharacterMovement()->StopMovementImmediately();
        SetActorRotation(FRotator(0,GetActorRotation().Yaw,0));
        if (UsesWorkshopRig(Skin)) GetMesh()->SetRelativeLocation(FVector(0,0,-84));
    }
    ApplyView();
}

void AWalker::RefreshSeatAppearance()
{
    const bool bShowSeatedBody = bSeated && HasSeatedPreview();
    if (bSeated) SetActorHiddenInGame(!bShowSeatedBody);
    GetMesh()->VisibilityBasedAnimTickOption = bShowSeatedBody
        ? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
        : EVisibilityBasedAnimTickOption::AlwaysTickPose;
    if (bShowSeatedBody) GetMesh()->bOnlyAllowAutonomousTickPose = false;
    else UpdateMeshAllowAutonomousTickPose();
}

bool AWalker::HasSeatedPreview() const
{
    return UsesWorkshopRig(Skin) && WorkshopMotion(TEXT("Workshop_Seated")) != nullptr;
}

void AWalker::ClientResumeWalking_Implementation(FVector ExitLocation, FRotator Facing)
{
    // Autonomous proxies need the actual exit transform even when attachment
    // replication arrives later. Preserve the movement timestamp across rides.
    if (!HasAuthority())
    {
        DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        SetActorScale3D(FVector::OneVector);
        SetActorLocationAndRotation(ExitLocation,Facing,false,nullptr,ETeleportType::TeleportPhysics);
        auto* Prediction = GetCharacterMovement()->GetPredictionData_Client_Character();
        Prediction->SavedMoves.Reset();
        Prediction->PendingMove.Reset();
        Prediction->LastAckedMove.Reset();
        Prediction->bUpdatePosition = false;
        bSeated = false;
        ApplySeated();
        HoldUse(.8f);
    }
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    if (auto* PC = Cast<APlayerController>(Controller)) PC->SetControlRotation(Facing);
    ApplyView();
    ApplyPreferredOutfit();
}

void AWalker::PossessedBy(AController* NewController) { Super::PossessedBy(NewController); ApplyView(); }
void AWalker::PawnClientRestart() { Super::PawnClientRestart(); ApplyPreferredOutfit(); ApplyView(); }

void AWalker::ServerUse_Implementation()
{
    if (auto* Events = GetWorld()->GetGameState<AGoffEvents>(); Events && Events->Locked()) return;
    // One click is one use: a held or repeated press must not get in and straight back out.
    const double Now = GetWorld()->GetTimeSeconds();
    if (bDowned || Now < NextUse) return;
    NextUse = Now + .5;
    // A passenger's right click gets them out.
    if (Ride.IsValid()) { Ride->Exit(this); return; }
    // Right click lets go of a ladder.
    if (Climbing) { StopClimb(GetActorLocation() + Climbing->Out()*30); return; }
    // Items on the ground take priority.
    APickup* Best = FocusedPickup();
    if (Best)
    {
        Inventory->Add(Best->GetItemId());
        Best->Destroy();
        return;
    }
    if (AGoffLadder* Ladder = FocusedLadder()) { StartClimb(Ladder); return; }
    // The farthest safe exit is 420 cm horizontally, plus a height difference.
    AGoffCar* Nearest = nullptr;
    double BestDistance = 440;
    for (TActorIterator<AGoffCar> Car(GetWorld()); Car; ++Car)
    {
        const FVector Offset = Car->GetActorLocation() - GetActorLocation();
        const double Distance = Offset.Size2D();
        if (Car->HasFreeSeat() && FMath::Abs(Offset.Z) < 200 && Distance < Car->BoardingReach() && Distance < BestDistance)
        {
            Nearest = *Car;
            BestDistance = Distance;
        }
    }
    if (Nearest) { Nearest->Enter(this); return; }
    for (TActorIterator<APilotHome> Home(GetWorld());Home;++Home) Home->Use(this);
}

// ---------------------------------------------------------------- inventory

void AWalker::Choose(int32 Slot) { ServerSelect(Slot); }

void AWalker::Cycle(int32 Step)
{
    const int32 Count = Inventory->GetItems().Num();
    if (!Count) return;
    // Put-away counts as one extra stop at the end of the ring.
    const int32 Ring = Count + 1;
    ServerSelect(((Inventory->GetSelected() + 1 + Step) % Ring + Ring) % Ring - 1);
}

void AWalker::ServerSelect_Implementation(int32 Slot)
{
    if (EventTeam) return;
    const FName Before = Inventory->GetHeldId();
    Inventory->Select(Slot);
    // The blower shares the flashlight's on switch, so it starts off whenever it is picked up or put away.
    if (Before != Inventory->GetHeldId() && (Before == TEXT("blower") || Inventory->GetHeldId() == TEXT("blower"))) bTorch = false;
}

// Puts one of the held item on the ground just ahead, where anyone can pick it up.
void AWalker::ServerDrop_Implementation()
{
    if (EventTeam || bSeated || bDowned || Climbing) return;
    const FName Id = Inventory->GetHeldId();
    if (Id.IsNone() || !FindItem(Id)) return;
    const FVector Ahead = GetActorLocation() + GetActorForwardVector()*90;
    FHitResult Ground;
    FCollisionQueryParams Query(TEXT("DropItem"),false,this);
    const FVector Start = Ahead + FVector(0,0,60);
    const FVector Place = GetWorld()->LineTraceSingleByChannel(Ground,Start,Start - FVector(0,0,400),ECC_Visibility,Query)
        ? FVector(Ground.ImpactPoint) : Ahead - FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if (auto* Item = GetWorld()->SpawnActor<APickup>(Place,FRotator(0,GetActorRotation().Yaw + 90,0)))
    {
        if (Id == TEXT("blower")) bTorch = false;
        Item->Init(Id,true);
        Inventory->Remove(Id);
    }
}

void AWalker::ServerPrimary_Implementation()
{
    if (auto* Events = GetWorld()->GetGameState<AGoffEvents>(); Events && Events->Locked())
    {
        if (!bDowned && !bSeated) Events->Fire(this);
        return;
    }
    const FItemDef* Item = Inventory->Held();
    const double Now = GetWorld()->GetTimeSeconds();
    if (!Item || Now < NextSwing || Climbing || bSeated || bDowned) return;
    NextSwing = Now + Item->Cooldown;
    const FName Held = Inventory->GetHeldId();
    if (Held == TEXT("ladder") || Held.IsNone())
    {
        // Left click on a placed ladder takes it back (empty hands or a ladder in hand). With a ladder
        // in hand, anywhere else leans it where you aim.
        if (AGoffLadder* Placed = FocusedLadder())
        {
            for (TActorIterator<AWalker> Other(GetWorld());Other;++Other) if (Other->Climbing == Placed) return;
            Inventory->Add(TEXT("ladder"));
            Placed->Destroy();
            return;
        }
        if (Held == TEXT("ladder")) { PlaceLadder(); return; }
    }
    if (Item->bLight)
    {
        bTorch = !bTorch;
        ApplyHeld();
        return;
    }
    MulticastSwing(Item->Cooldown,Inventory->GetItems().Num() > 0 && !Inventory->GetHeldId().IsNone());
    GetWorldTimerManager().SetTimer(StrikeTimer,this,&AWalker::ResolveStrike,Item->Cooldown*.55f);
}

void AWalker::MulticastSwing_Implementation(float Length,bool bTool)
{
    PlaySynth(GetWorld(),ESound::Whoosh,GetActorLocation() + GetActorForwardVector()*60);
    SwingStart = GetWorld()->GetTimeSeconds();
    SwingLength = Length;
    UAnimSequenceBase* Move = bTool && ToolAnim ? ToolAnim.Get() : SwingAnim.Get();
    if (UsesWorkshopRig(Skin))
    {
        Move = WorkshopMotion(bTool ? TEXT("Workshop_MM_Attack_02") : TEXT("Workshop_MM_Attack_01"));
        if (Move) PlayWorkshopClip(GetMesh(),Move,false);
        return;
    }
    if (auto* Anim = GetMesh()->GetAnimInstance(); Anim && Move)
    {
        // The attack animations lunge forward. Keep the capsule where it is.
        Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
        if (auto* Montage = Cast<UAnimMontage>(Move)) Anim->Montage_Play(Montage);
        else Anim->PlaySlotAnimationAsDynamicMontage(Move,TEXT("DefaultSlot"),.1f,.2f,1.6f);
    }
}

// A player who disconnects must not keep their seat.
void AWalker::EndPlay(const EEndPlayReason::Type Reason)
{
    if (HasAuthority() && Ride.IsValid()) Ride->Release(this);
    Super::EndPlay(Reason);
}

// While driving in multiplayer the pedals and wheel are read here and sent to the server.
void AWalker::SendDrive()
{
    auto* Car = Cast<AGoffCar>(GetAttachParentActor());
    auto* PC = Cast<APlayerController>(Controller);
    if (!Car || !PC || !IsLocallyControlled()) return;
    // Like the solo chase camera: after a moment without mouse movement, swing back to face forward.
    if (bCarCam)
    {
        float Dx = 0, Dy = 0;
        PC->GetInputMouseDelta(Dx,Dy);
        const double Time = GetWorld()->GetTimeSeconds();
        if (FMath::Abs(Dx) + FMath::Abs(Dy) > .01f) LastLookAt = Time;
        if (Time - LastLookAt > 1.2 && Car->SpeedKmh() > 2)
            PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),FRotator(bThirdPerson ? -16 : -3,0,0),GetWorld()->GetDeltaSeconds(),2.5f));   // car-relative
    }
    if (!Car->IsDriver(this)) return;   // passengers only look around
    using GoffSettings::EBind;
    const auto* GI = Cast<UGoffGameInstance>(GetGameInstance());
    const bool InMenu = GI && GI->IsMenuOpen();
    auto Down = [&](EBind A,FKey Alt) { return !InMenu && (PC->IsInputKeyDown(GoffSettings::Key(A)) || PC->IsInputKeyDown(Alt)); };
    // Controller values are rounded to tenths so a held stick does not send a message every frame.
    auto Pad = [&](FKey Axis) { return InMenu ? 0.f : FMath::RoundToFloat(PC->GetInputAnalogKeyState(Axis)*10.f)/10.f; };
    const float Gas = FMath::Max(Down(EBind::Forward,EKeys::Up) ? 1.f : 0.f,Pad(EKeys::Gamepad_RightTriggerAxis));
    const float Brake = FMath::Max(Down(EBind::Back,EKeys::Down) ? 1.f : 0.f,Pad(EKeys::Gamepad_LeftTriggerAxis));
    const float Steer = FMath::Clamp((Down(EBind::Right,EKeys::Right) ? 1.f : 0.f) - (Down(EBind::Left,EKeys::Left) ? 1.f : 0.f)
        + Pad(EKeys::Gamepad_LeftX),-1.f,1.f);
    const bool bHand = InMenu || PC->IsInputKeyDown(GoffSettings::Key(EBind::Jump)) || PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
    const double Now = GetWorld()->GetTimeSeconds();
    if (Gas != SentGas || Brake != SentBrake || Steer != SentSteer || bHand != bSentHand || Now - SentAt > .5)
    {
        SentGas = Gas; SentBrake = Brake; SentSteer = Steer; bSentHand = bHand; SentAt = Now;
        ServerDriveState(Gas,Brake,Steer,bHand);
    }
}

void AWalker::ServerCarCommand_Implementation(int32 Which)
{
    if (auto* Car = Cast<AGoffCar>(GetAttachParentActor()); Car && (Car->IsDriver(this) || Car->IsPassenger(this))) Car->NetCommand(Which);
}

void AWalker::ServerDriveState_Implementation(float Gas,float Brake,float Steer,bool Hand)
{
    if (auto* Car = Cast<AGoffCar>(GetAttachParentActor()); Car && Car->IsDriver(this)) Car->NetDrive(Gas,Brake,Steer,Hand);
}

void AWalker::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime,OutResult);
    if (bScoped && Controller)
    {
        // Use the server shot origin and sight line, even when aiming from chase view.
        OutResult.Location=GetPawnViewLocation();
        OutResult.Rotation=Controller->GetControlRotation();
        const float HalfAngle=FMath::DegreesToRadians(OutResult.FOV*.5f);
        OutResult.FOV=FMath::RadiansToDegrees(2.f*FMath::Atan(FMath::Tan(HalfAngle)/ScopePower()));
        return;
    }
    if (bBikeCrash && Controller)
    {
        const FVector Center=GetActorLocation();
        const FRotator Look(-18,Controller->GetControlRotation().Yaw,0);
        FHitResult Hit;
        const FVector Behind=Center-Look.Vector()*460;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(BikeCrashCamera),false,this);
        OutResult.Location=GetWorld()->SweepSingleByChannel(Hit,Center,Behind,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(10),Query) ? Hit.Location : Behind;
        OutResult.Rotation=Look;
        return;
    }
    if (!bSeated || !bCarCam || bThirdPerson || !Controller) return;
    if (const auto* Car = Cast<AGoffCar>(GetAttachParentActor()))
    {
        // Resolve the seat after physics. A capsule rotated during recovery
        // can otherwise put its local eye offset below the dashboard.
        OutResult.Location = Car->SeatEye(this);
        OutResult.Rotation = (Car->GetActorQuat() * Controller->GetControlRotation().Quaternion()).Rotator();
    }
}

void AWalker::Tick(float Delta)
{
    Super::Tick(Delta);
    TickBlower(Delta);
    if (bWasClimbing && !Climbing) { if (HasAuthority() && !bSeated) StopClimb(GetActorLocation()); else ApplyClimb(); }   // the ladder was taken away
    if (Climbing && (HasAuthority() || IsLocallyControlled()))
    {
        // Stay on the rails: slide along the ladder and nothing else.
        const double Reach = Climbing->Length();
        const double S = Climbing->Along(GetActorLocation());
        if (HasAuthority() && S <= 8) { StopClimb(Climbing->Foot() + Climbing->Out()*70 + FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4)); return; }
        if (HasAuthority() && S >= Reach - 12)
        {
            // Over the top: step onto whatever lies just past the ladder end (a roof or a ledge), if anything does.
            const FVector Beyond = Climbing->Top() - Climbing->Out()*90 + FVector(0,0,150);
            FHitResult Landing;
            FCollisionQueryParams Query(TEXT("LadderTop"),false,this);
            if (GetWorld()->LineTraceSingleByChannel(Landing,Beyond,Beyond - FVector(0,0,400),ECC_Visibility,Query)
                && Landing.ImpactPoint.Z > Climbing->Top().Z - 130)
            {
                StopClimb(Landing.ImpactPoint + FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4));
                return;
            }
        }
        SetActorLocation(Climbing->ClimbPoint(FMath::Clamp(S,0.,Reach - 12)),false,nullptr,ETeleportType::TeleportPhysics);
    }
    const auto* State=EventTeam && ProtectedUntil>0 ? GetWorld()->GetGameState<AGoffEvents>() : nullptr;
    const double Remaining=State ? ProtectedUntil-State->GetServerWorldTimeSeconds() : 0.;
    if (Remaining>0 && GetNetMode()!=NM_DedicatedServer)
    {
        if (!ShieldGlow)
        {
            static const TCHAR* Path=TEXT("/Game/OpenGoffstown/Environment/M_PaintShield.M_PaintShield");
            if (auto* Base=LoadObject<UMaterialInterface>(nullptr,Path))
            {
                PriorOverlay=GetMesh()->GetOverlayMaterial();
                ShieldGlow=UMaterialInstanceDynamic::Create(Base,this);
                GetMesh()->SetOverlayMaterial(ShieldGlow);
            }
        }
        if (ShieldGlow)
        {
            const float Pulse=.5f+.5f*FMath::Cos(Remaining*3*PI);
            const FLinearColor Tint=EventTeam==1 ? FLinearColor(1,.008f,.002f) : FLinearColor(.002f,.085f,1);
            ShieldGlow->SetVectorParameterValue(TEXT("Glow"),Tint*(.7f+1.85f*Pulse));
            ShieldGlow->SetScalarParameterValue(TEXT("Pulse"),.50f+.44f*Pulse);
        }
    }
    else if (ShieldGlow)
    {
        GetMesh()->SetOverlayMaterial(PriorOverlay);
        PriorOverlay=nullptr;
        ShieldGlow=nullptr;
    }
    if (bSeated && Cast<AGoffSportBike>(GetAttachParentActor()) && !IsHidden()) SetActorHiddenInGame(true);
    if (bBikeCrash && bDowned)
    {
        const double Age=GetWorld()->GetTimeSeconds()-CrashTime;
        const double Angle=FMath::Min(Age*490.,448.);
        const float Yaw=UsesWorkshopRig(Skin) ? WorkshopYaw(GetMesh()->GetSkeletalMeshAsset()) : -90.f;
        const FQuat Spin=FRotator(-Angle,0,32*FMath::Sin(Angle*PI/448.)).Quaternion();
        GetMesh()->SetRelativeRotation(Spin*FRotator(0,Yaw,0).Quaternion());
        GetMesh()->SetRelativeLocation(Spin.RotateVector(FVector(0,0,-78))+FVector(0,0,-6-48*FMath::Clamp(Age-1.,0.,1.)));
    }
    if (UsesWorkshopRig(Skin) && bSeated)
        if (const auto* Car = Cast<AGoffCar>(GetAttachParentActor()))
        {
            // This moves the body only. The attached walker remains at the camera anchor.
            const bool bQ5 = Car->IsA<AGoffQ5>();
            const double Inboard = GetRootComponent()->GetRelativeLocation().Y < 0 ? 1.0 : -1.0;
            GetMesh()->SetRelativeLocation(FVector(bQ5 ? -8 : -15,Inboard*(bQ5 ? 7 : 3),(bQ5 ? -106 : -119)));
        }
    if (UsesWorkshopRig(Skin) && GetWorld()->GetTimeSeconds() >= SwingStart + SwingLength)
    {
        const float Speed = GetVelocity().Size2D();
        const TCHAR* Clip = TEXT("Workshop_MM_Idle");
        if (bSeated)
        {
            // The low open buggy seat needs the legs stretched forward, not hanging through the floor.
            const auto* SeatCar = Cast<AGoffCar>(GetAttachParentActor());
            Clip = SeatCar && !SeatCar->IsA<AGoffQ5>() && WorkshopMotion(TEXT("Workshop_SeatedBuggy")) ? TEXT("Workshop_SeatedBuggy") : TEXT("Workshop_Seated");
        }
        else if (GetCharacterMovement()->IsFalling()) Clip = TEXT("Workshop_MM_Fall_Loop");
        else if (bIsCrouched) Clip = Speed > 10.f ? TEXT("Workshop_CrouchWalk") : TEXT("Workshop_CrouchIdle");
        else if (Speed > 220.f) Clip = TEXT("Workshop_MF_Unarmed_Jog_Fwd");
        else if (Speed > 10.f) Clip = TEXT("Workshop_MF_Unarmed_Walk_Fwd");
        auto* Player = GetMesh()->GetSingleNodeInstance();
        const auto* Current = Player ? Player->GetCurrentAsset() : nullptr;
        // Possessing the car can clear the walker's animation instance.
        if (!Current || Current->GetFName() != FName(Clip))
            if (auto* Move = WorkshopMotion(Clip)) PlayWorkshopClip(GetMesh(),Move,true);
    }
    {
        auto* Car = Cast<AGoffCar>(GetAttachParentActor());
        auto* PC = Cast<APlayerController>(Controller);
        const bool bSeatedHere = Car && bSeated && PC && IsLocallyControlled();
        // On its side or roof the cabin view is useless, so watch from outside until it is upright.
        const bool bWasTumbling = bTumbling;
        bTumbling = bSeatedHere && Car->NeedsOutsideView(bTumbling);
        const bool bWant = bSeatedHere && !bTumbling;
        // Riders keep their own camera. Start the chase probe above the roof
        // so it cannot retract against the vehicle enclosing the player.
        if (bSeatedHere)
        {
            const bool bOutside = bTumbling || bThirdPerson;
            Boom->SetUsingAbsoluteLocation(bOutside);
            Boom->TargetArmLength = bTumbling ? 650 : bThirdPerson ? RideFollowDistance : 0;
            Boom->SocketOffset = FVector::ZeroVector;
            Boom->bDoCollisionTest = !bTumbling;
            if (bOutside) Boom->SetWorldLocation(Car->ChasePivot());
            else Boom->SetRelativeLocation(FVector(0,0,70)); // inverse of AGoffCar::Enter seat offset
        }
        else if (bCarCam || bWasTumbling)
        {
            Boom->SetUsingAbsoluteLocation(false);
            Boom->SetRelativeLocation(FVector(0,0,BaseEyeHeight));
            Boom->TargetArmLength = bThirdPerson ? WalkFollowDistance : 0;
            Boom->SocketOffset = bThirdPerson ? FVector(0,40,25) : FVector(26,0,0);
            Boom->bDoCollisionTest = true;
        }
        if (bWant != bCarCam)
        {
            bCarCam = bWant;
            Boom->bUsePawnControlRotation = !bWant;
            Boom->SetUsingAbsoluteRotation(bWant);
            // Read the car's pose only after the car has updated this frame (no one-frame lag).
            if (bWant) AddTickPrerequisiteActor(Car);
            else if (LastCar.IsValid()) RemoveTickPrerequisiteActor(LastCar.Get());
            LastCar = bWant ? Car : nullptr;
            if (PC) PC->SetControlRotation(bWant ? FRotator(bThirdPerson ? -16 : -3,0,0) : FRotator(-12,Car ? Car->GetActorRotation().Yaw : GetActorRotation().Yaw,0));
        }
        if (bCarCam)
        {
            // Chase follows heading only. Keep suspension pitch and banking in the cabin.
            const FQuat Frame = bThirdPerson ? FRotator(0,Car->ChaseYaw(),0).Quaternion() : Car->GetActorQuat();
            Boom->SetWorldRotation(Frame * PC->GetControlRotation().Quaternion());
        }
    }
    // A walker is always upright. After stepping out of a rolled car it can keep the car's tilt.
    if (!bSeated && !GetAttachParentActor())
    {
        const FRotator Now = GetActorRotation();
        if (FMath::Abs(Now.Pitch) > .5 || FMath::Abs(Now.Roll) > .5) SetActorRotation(FRotator(0,Now.Yaw,0));
    }
    SendDrive();
    // Swing arc of the first-person item. Pitch is about the viewer's right axis:
    // negative leans the head forward, positive winds it back over the shoulder.
    double Pitch = -30;
    const double T = (GetWorld()->GetTimeSeconds() - SwingStart) / FMath::Max(SwingLength,.1);
    if (T >= 0 && T < 1)
    {
        constexpr double Key[][2] = {{0,-30},{.22,75},{.55,-105},{1,-30}};
        for (int32 I=1;I<4;++I)
            if (T <= Key[I][0])
            {
                const double Alpha = FMath::SmoothStep(0.,1.,(T-Key[I-1][0])/(Key[I][0]-Key[I-1][0]));
                Pitch = FMath::Lerp(Key[I-1][1],Key[I][1],Alpha);
                break;
            }
    }
    if (!EventTeam)
    {
        ViewRoot->SetRelativeRotation(FRotator(Pitch,0,0));
        // Sway with walking, drop when airborne, so the held item is not nailed to the screen.
        {
            const double Speed = GetVelocity().Size2D()/480.;
            BobPhase += Delta*(5. + 9.*Speed);
            const double Air = GetCharacterMovement()->IsFalling() ? FMath::Clamp(GetVelocity().Z/-400.,-1.,1.)*4 - 2.5 : 0;
            ViewRoot->SetRelativeLocation(FVector(58,26 + 2.2*Speed*FMath::Sin(BobPhase),
                                                  -32 - 2.8*Speed*FMath::Abs(FMath::Cos(BobPhase)) + Air));
        }
        // Third person: the same overhead arc applied at the hand, about the wrist.
        HandRoot->SetRelativeRotation(FRotator(Pitch+22,0,0));
    }
    // The capsule shrinks from 90 to 55 half height, so the eye drops to match.
    FVector Eye = Boom->GetRelativeLocation();
    Eye.Z = FMath::FInterpTo(Eye.Z,bIsCrouched ? 47.f : BaseEyeHeight,Delta,12.f);
    if (!bTumbling && !bCarCam) Boom->SetRelativeLocation(Eye);

    if (IsLocallyControlled())
    {
        APickup* Now = EventTeam ? nullptr : FocusedPickup();
        if (Now != Focus.Get())
        {
            if (Focus.IsValid()) Focus->SetFocused(false);
            if (Now) Now->SetFocused(true);
            Focus = Now;
        }
    }
}

APickup* AWalker::FocusedPickup() const
{
    const FVector Eye = GetPawnViewLocation();
    const FVector Aim = GetBaseAimRotation().Vector();
    APickup* Best = nullptr;
    double Closest = 280;
    for (TActorIterator<APickup> It(GetWorld());It;++It)
    {
        const FVector To = It->GetActorLocation() + FVector(0,0,It->FocusHeight()) - Eye;
        if (To.Size() < Closest && FVector::DotProduct(To.GetSafeNormal(),Aim) > .93)
        { Closest = To.Size(); Best = *It; }
    }
    return Best;
}

// ------------------------------------------------------------------ ladders

AGoffLadder* AWalker::FocusedLadder() const
{
    const FVector Eye = GetPawnViewLocation();
    const FVector End = Eye + GetBaseAimRotation().Vector()*320;
    AGoffLadder* Best = nullptr;
    double Closest = 40;
    for (TActorIterator<AGoffLadder> It(GetWorld());It;++It)
    {
        FVector OnAim, OnLadder;
        FMath::SegmentDistToSegment(Eye,End,It->Foot(),It->Top(),OnAim,OnLadder);
        const double Gap = (OnAim-OnLadder).Size();
        if (Gap < Closest) { Closest = Gap; Best = *It; }
    }
    return Best;
}

// Leans the held ladder against the surface under the crosshair. The ladder stretches (in whole segments)
// so its top clears the top edge of the wall by about 70 cm, up to thirteen metres.
void AWalker::PlaceLadder()
{
    const FVector Eye = GetPawnViewLocation();
    FCollisionQueryParams Query(TEXT("PlaceLadder"),false,this);
    FHitResult Wall;
    if (!GetWorld()->LineTraceSingleByChannel(Wall,Eye,Eye + GetBaseAimRotation().Vector()*600,ECC_Visibility,Query)) return;
    const FVector Out = FVector(Wall.ImpactNormal.X,Wall.ImpactNormal.Y,0).GetSafeNormal();
    if (Out.IsNearlyZero() || FMath::Abs(Wall.ImpactNormal.Z) > .75) return;
    const double Sin = FMath::Sin(FMath::DegreesToRadians(AGoffLadder::Lean)), Cos = FMath::Cos(FMath::DegreesToRadians(AGoffLadder::Lean));
    const double FeetZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    // Extension ladder: climb the wall in steps to find where it ends (an eave or parapet), and reach just past it.
    // A gap of up to 1.5 m (a window with no collision) does not count as the end.
    double EdgeZ = Wall.ImpactPoint.Z;
    {
        int32 Misses = 0;
        for (double Z = Wall.ImpactPoint.Z + 40; Z < Wall.ImpactPoint.Z + 1100 && Misses < 3; Z += 50)
        {
            const FVector Near = FVector(Wall.ImpactPoint.X,Wall.ImpactPoint.Y,Z) + Out*40;
            FHitResult Step;
            if (GetWorld()->LineTraceSingleByChannel(Step,Near,Near - Out*90,ECC_Visibility,Query)) { Misses = 0; EdgeZ = Z; }
            else ++Misses;
        }
    }
    double Length = AGoffLadder::SegmentLength, GroundZ = FeetZ;
    FVector Foot = Wall.ImpactPoint;
    for (int32 Pass=0;Pass<3;++Pass)
    {
        Foot = Wall.ImpactPoint + Out*Length*Cos;
        FHitResult Ground;
        const FVector Start(Foot.X,Foot.Y,FeetZ + 150);
        if (!GetWorld()->LineTraceSingleByChannel(Ground,Start,Start - FVector(0,0,500),ECC_Visibility,Query)) return;
        GroundZ = Ground.ImpactPoint.Z;
        Length = FMath::Clamp((EdgeZ + 70 - GroundZ)/Sin,AGoffLadder::SegmentLength,1300.);
    }
    Foot = FVector(Wall.ImpactPoint.X,Wall.ImpactPoint.Y,0) + Out*Length*Cos;
    Foot.Z = GroundZ;
    const FVector Top = Foot + (-Out*Cos + FVector::UpVector*Sin)*Length;
    if (auto* Ladder = GetWorld()->SpawnActor<AGoffLadder>(Foot,FRotator::ZeroRotator))
    {
        Ladder->Init(Foot,Top,Out);
        Inventory->Remove(TEXT("ladder"));
    }
}

void AWalker::StartClimb(AGoffLadder* Ladder)
{
    const FVector Here = GetActorLocation();
    if (FVector::DistSquared(Here,FMath::ClosestPointOnSegment(Here,Ladder->Foot(),Ladder->Top())) > FMath::Square(260.)) return;
    for (TActorIterator<AWalker> Other(GetWorld());Other;++Other) if (*Other != this && Other->Climbing == Ladder) return;
    const double S = FMath::Clamp(Ladder->Along(Here),30.,Ladder->Length() - 40);
    Climbing = Ladder;
    SetActorLocation(Ladder->ClimbPoint(S),false,nullptr,ETeleportType::TeleportPhysics);
    ApplyClimb();
}

void AWalker::StopClimb(FVector Where)
{
    Climbing = nullptr;
    ApplyClimb();
    SetActorLocation(Where,false,nullptr,ETeleportType::TeleportPhysics);
    ClientResumeWalking(Where,FRotator(0,GetControlRotation().Yaw,0));
}

void AWalker::ApplyClimb()
{
    auto* Move = GetCharacterMovement();
    if (Climbing)
    {
        bWasClimbing = true;
        Move->MaxFlySpeed = 170;
        Move->BrakingDecelerationFlying = 3000;
        Move->StopMovementImmediately();
        Move->SetMovementMode(MOVE_Flying);
        if (IsLocallyControlled() && Controller) Controller->SetControlRotation(FRotator(-8,(-Climbing->Out()).Rotation().Yaw,0));
    }
    else if (bWasClimbing)
    {
        bWasClimbing = false;
        Move->MaxFlySpeed = 600;
        Move->BrakingDecelerationFlying = 0;
        if (Move->MovementMode == MOVE_Flying) Move->SetMovementMode(MOVE_Falling);
    }
}

// -------------------------------------------------------------- destruction

void AWalker::OnBikeCrash()
{
    CrashTime=GetWorld()->GetTimeSeconds();
    if (bBikeCrash) SetActorHiddenInGame(false);
    ApplyView();
}

void AWalker::ClientBikeLaunch_Implementation(FVector Velocity)
{
    LaunchCharacter(Velocity,true,true);
}

void AWalker::EjectBike(FVector Velocity)
{
    if (!HasAuthority()) return;
    bBikeCrash=bDowned=true;
    OnBikeCrash();
    ApplyDowned();
    const FVector Launch=Velocity.GetClampedToMaxSize(2400)+FVector(0,0,620);
    LaunchCharacter(Launch,true,true);
    if (!IsLocallyControlled()) ClientBikeLaunch(Launch);
    ForceNetUpdate();
    GetWorldTimerManager().SetTimer(GetUpTimer,FTimerDelegate::CreateWeakLambda(this,[this]{
        bBikeCrash=bDowned=false;
        ApplyDowned();
        OnBikeCrash();
        ForceNetUpdate();
    }),2.5f,false);
}

void AWalker::Knock(const FVector& Direction,float Damage)
{
    if (bDowned || Ride.IsValid()) return;
    bDowned = true;
    ApplyDowned();
    FVector Push = Direction.GetSafeNormal2D()*(450.f + 45.f*Damage) + FVector(0,0,240);
    LaunchCharacter(Push,true,true);
    GetWorldTimerManager().SetTimer(GetUpTimer,FTimerDelegate::CreateWeakLambda(this,[this]{ bDowned = false; ApplyDowned(); }),2.2f,false);
}

void AWalker::ApplyDowned()
{
    // Lie back on the ground. Mouse and movement are ignored until the player gets up.
    const float Yaw = UsesWorkshopRig(Skin) && GetMesh()->GetSkeletalMeshAsset()
        ? WorkshopYaw(GetMesh()->GetSkeletalMeshAsset()) : -90.f;
    const FQuat Upright = FQuat(FRotator(0,Yaw,0));
    GetMesh()->SetRelativeRotation(bDowned ? FQuat(FRotator(-88,0,0))*Upright : Upright);
    GetMesh()->SetRelativeLocation(bDowned ? FVector(0,0,-40) : FVector(0,0,-84));
    if (bDowned) PlaySynth(GetWorld(),ESound::Thud,GetActorLocation(),1.f);
}

// The leaf blower: while it is on, everyone sees leaves streaming from the nozzle, and the server shoves
// players, bears and loose props that stand in the stream.
void AWalker::TickBlower(float Delta)
{
    const bool bOn = bTorch && Inventory && Inventory->GetHeldId() == TEXT("blower") && !bSeated && !bDowned && !EventTeam;
    constexpr int32 LeafCount = 36;
    constexpr double Throw = 520.;   // how far the stream reaches, in centimeters
    if (!bOn && Leaves.IsEmpty()) return;
    UPrimitiveComponent* Source = IsLocallyControlled() && !bThirdPerson ? (ViewParts.Num() ? ViewParts[0].Get() : nullptr)
                                                                       : (HeldParts.Num() ? HeldParts[0].Get() : nullptr);
    const FVector Aim = GetBaseAimRotation().Vector();
    const FVector Mouth = Source ? Source->GetComponentTransform().TransformPosition(FVector(72,0,-8)) : GetPawnViewLocation() + Aim*100;
    if (bOn && Leaves.IsEmpty())
    {
        auto* Paint = LoadObject<UMaterialInterface>(nullptr,PaintPath);
        const TCHAR* Colors[] = {TEXT("B5651D"),TEXT("C8A02A"),TEXT("6B8E23"),TEXT("8B3A1A")};
        for (int32 I=0;I<LeafCount;++I)
        {
            auto* Leaf = NewObject<UStaticMeshComponent>(this);
            Leaf->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,CubePath));
            auto* Tint = UMaterialInstanceDynamic::Create(Paint,this);
            Tint->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor::FromHex(Colors[I%4])));
            Leaf->SetMaterial(0,Tint);
            Leaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Leaf->SetCastShadow(false);
            Leaf->SetRelativeScale3D(FVector(.06,.04,.004));
            Leaf->SetVisibility(false);
            Leaf->RegisterComponent();
            Leaves.Add(Leaf);
        }
        LeafVelocity.Init(FVector::ZeroVector,LeafCount);
        LeafAge.Init(10.f,LeafCount);
        LeafLife.Init(1.f,LeafCount);
    }
    bool bAny = false;
    for (int32 I=0;I<Leaves.Num();++I)
    {
        LeafAge[I] += Delta;
        if (LeafAge[I] >= LeafLife[I])
        {
            if (!bOn || FMath::FRand() > .5f) { Leaves[I]->SetVisibility(false); continue; }
            LeafAge[I] = 0;
            LeafLife[I] = FMath::FRandRange(.45f,.9f);
            const FVector Spread(FMath::FRandRange(-1.f,1.f),FMath::FRandRange(-1.f,1.f),FMath::FRandRange(-1.f,1.f));
            LeafVelocity[I] = Aim*FMath::FRandRange(900.f,1400.f) + Spread*160.;
            Leaves[I]->SetWorldLocation(Mouth + Spread*4);
            Leaves[I]->SetWorldRotation(FRotator(FMath::FRand()*360,FMath::FRand()*360,FMath::FRand()*360));
            Leaves[I]->SetVisibility(true);
        }
        bAny = true;
        LeafVelocity[I] = LeafVelocity[I]*FMath::Max(0.,1-1.6*Delta) + FVector(0,0,-260)*Delta;
        Leaves[I]->AddWorldOffset(LeafVelocity[I]*Delta);
        Leaves[I]->AddWorldRotation(FRotator(540*Delta,310*Delta,420*Delta));
    }
    if (!bOn && !bAny) { for (auto& Leaf : Leaves) if (Leaf) Leaf->DestroyComponent(); Leaves.Reset(); }
    if (!bOn) return;
    if (const double Now = GetWorld()->GetTimeSeconds(); Now >= NextBlowSound)
    {
        NextBlowSound = Now + .4;
        PlaySynth(GetWorld(),ESound::Whoosh,Mouth,.6f);
    }
    if (!HasAuthority()) return;
    TArray<FOverlapResult> Overlaps;
    const FVector Centre = Mouth + Aim*Throw*.55;
    GetWorld()->OverlapMultiByObjectType(Overlaps,Centre,FQuat::Identity,FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects),FCollisionShape::MakeSphere(Throw*.55));
    TSet<AActor*> Pushed;
    for (const FOverlapResult& Found : Overlaps)
    {
        AActor* Target = Found.GetActor();
        UPrimitiveComponent* Part = Found.GetComponent();
        if (!Target || !Part || Target == this || Target->IsA<AGoffCar>()) continue;
        const FVector Offset = Target->GetActorLocation() - Mouth;
        const double Reach = Offset.Size();
        if (Reach > Throw || (Reach > 60 && FVector::DotProduct(Offset/Reach,Aim) < .85)) continue;
        const double Strength = 1. - Reach/Throw*.7;
        if (auto* Body = Cast<ACharacter>(Target))
        {
            if (Pushed.Contains(Target)) continue;
            Pushed.Add(Target);
            if (Cast<AWalker>(Target) && Cast<AWalker>(Target)->bDowned) continue;
            Body->GetCharacterMovement()->AddImpulse(Aim.GetSafeNormal2D()*1700.*Strength*Delta,true);
        }
        else if (Part->IsSimulatingPhysics())
            Part->AddImpulse(Aim*Part->GetMass()*500.*Strength*Delta,NAME_None,false);
    }
}

void AWalker::ResolveStrike()
{
    if (auto* Events = GetWorld()->GetGameState<AGoffEvents>(); Events && Events->Locked()) return;
    const FItemDef* Item = Inventory->Held();
    if (!Item || Item->bLight) return;
    const FVector Start = GetPawnViewLocation();
    const FVector Direction = GetBaseAimRotation().Vector();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WalkerStrike),true,this); // Complex, so trees and meshes without simple collision still register.
    FHitResult Hit;
    if (GetWorld()->SweepSingleByChannel(Hit,Start,Start+Direction*Item->Reach,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(22),Query))
        Strike(Hit,Item->Damage,Direction);
}

void AWalker::Strike(const FHitResult& Hit,float Damage,const FVector& Direction)
{
    UPrimitiveComponent* Part = Hit.GetComponent();
    AActor* Target = Hit.GetActor();
    if (auto* Other = Cast<AWalker>(Target); Other && Other != this && HasAuthority())
    {
        Other->Knock(Direction,Damage);   // players are knocked down, never killed
        return;
    }
    if (!Part || !Target || Cast<APawn>(Target) || Cast<AMapBoundary>(Target) ||
        Target->ActorHasTag(TEXT("Debris")) || Target->GetClass()->GetName().Contains(TEXT("Landscape")) ||
        !Part->IsA<UStaticMeshComponent>())
        return;

    // The modeled house is one solid piece (and enterable): a blow only thuds, nothing crumbles.
    if (Target->IsA<APilotHome>()) { if (HasAuthority()) MulticastDent(Target,Part->GetFName(),INDEX_NONE,false,0.f,Hit.ImpactPoint,Direction); return; }

    // Small props go in one piece. Everything else breaks one component at a
    // time, and instanced meshes (trees, fences) one instance at a time.
    auto* Batch = Cast<UInstancedStaticMeshComponent>(Part);
    const int32 Instance = Batch && Hit.Item >= 0 ? Hit.Item : INDEX_NONE;
    const bool bWhole = !Batch && !Target->IsA<APilotHome>() &&
                        Target->GetComponentsBoundingBox().GetExtent().GetMax() < 150;
    double Size = Part->Bounds.SphereRadius;
    if (bWhole) Size = Target->GetComponentsBoundingBox().GetExtent().Size();
    else if (Batch && Batch->GetStaticMesh())
    {
        FTransform Place;
        Batch->GetInstanceTransform(Instance,Place,true);
        Size = Batch->GetStaticMesh()->GetBounds().SphereRadius * Place.GetScale3D().GetMax();
    }
    UObject* Key = bWhole ? static_cast<UObject*>(Target) : static_cast<UObject*>(Part);
    // Window glass gives way to anything, a punch included.
    const UMaterialInterface* Surface = Part->GetMaterial(0);
    const bool bGlass = Surface && Surface->GetName().Contains(TEXT("Glass"));
    const float Total = bGlass ? 6.f : 40.f + .25f*Size;
    float& Left = Wear.FindOrAdd(TTuple<TWeakObjectPtr<UObject>,int32>(Key,Instance),Total);
    Left -= Damage;
    if (Left > 0)
    {
        MulticastDent(Target,Part->GetFName(),Instance,bWhole,Damage/Total,Hit.ImpactPoint,Direction);
        return;
    }
    Wear.Remove(TTuple<TWeakObjectPtr<UObject>,int32>(Key,Instance));
    MulticastBreak(Target,Part->GetFName(),Instance,bWhole,Hit.ImpactPoint,Direction);
}

void AWalker::MulticastDent_Implementation(AActor* Target,FName Component,int32 Instance,bool bWholeActor,
                                           float Amount,FVector_NetQuantize Point,FVector_NetQuantizeNormal Direction)
{
    if (!Target) return;
    PlaySynth(GetWorld(),ESound::Thud,Point,FMath::Clamp(Target->GetComponentsBoundingBox().GetExtent().GetMax()/600,0.,1.));
    // Instanced meshes cannot be dented individually. They only sound and then fall.
    if (Instance >= 0) return;
    // Lean away from the blow, a little more with every hit. Props tip over on
    // their base. Pieces of a building shift in place and shrink slightly.
    const FVector Flat = FVector(Direction.X,Direction.Y,0).GetSafeNormal();
    const FVector Axis = FVector::CrossProduct(FVector::UpVector,Flat).GetSafeNormal();
    if (Axis.IsNearlyZero()) return;
    if (bWholeActor)
    {
        if (auto* Root = Target->GetRootComponent()) Root->SetMobility(EComponentMobility::Movable);
        Target->AddActorWorldRotation(FQuat(Axis,FMath::DegreesToRadians(FMath::Min(Amount,.5f)*45)));
        return;
    }
    TArray<UStaticMeshComponent*> Parts;
    Target->GetComponents<UStaticMeshComponent>(Parts);
    for (auto* Part : Parts)
        if (Part->GetFName() == Component)
        {
            Part->SetMobility(EComponentMobility::Movable);
            Part->AddWorldRotation(FQuat(Axis,FMath::DegreesToRadians(FMath::Min(Amount,.5f)*8)));
            Part->SetWorldScale3D(Part->GetComponentScale()*(1.f-FMath::Min(Amount,.5f)*.12f));
            break;
        }
}

void AWalker::MulticastBreak_Implementation(AActor* Target,FName Component,int32 Instance,bool bWholeActor,
                                            FVector_NetQuantize Point,FVector_NetQuantizeNormal Direction)
{
    if (!Target) return;
    {
        const UMaterialInterface* Surface = nullptr;
        TArray<UStaticMeshComponent*> Candidates;
        Target->GetComponents<UStaticMeshComponent>(Candidates);
        for (auto* Candidate : Candidates) if (Candidate->GetFName() == Component) Surface = Candidate->GetMaterial(0);
        PlaySynth(GetWorld(),Surface && Surface->GetName().Contains(TEXT("Glass")) ? ESound::Glass : ESound::Crash,Point);
    }
    UStaticMeshComponent* Part = nullptr;
    TArray<UStaticMeshComponent*> Parts;
    Target->GetComponents<UStaticMeshComponent>(Parts);
    for (auto* Candidate : Parts)
        if (Candidate->GetFName() == Component) { Part = Candidate; break; }
    if (!Part) return;

    FBox Area = bWholeActor ? Target->GetComponentsBoundingBox() : Part->Bounds.GetBox();
    if (auto* Batch = Cast<UInstancedStaticMeshComponent>(Part); Batch && Instance >= 0 && Batch->GetStaticMesh())
    {
        FTransform Place;
        if (Batch->GetInstanceTransform(Instance,Place,true))
            Area = Batch->GetStaticMesh()->GetBounds().GetBox().TransformBy(Place);
        ScatterDebris(GetWorld(),Area,Part->GetMaterial(0),Point,Direction);
        Batch->RemoveInstance(Instance);
        return;
    }
    ScatterDebris(GetWorld(),Area,Part->GetMaterial(0),Point,Direction);
    if (bWholeActor)
    {
        if (Target->HasAuthority() && Target->GetIsReplicated()) Target->Destroy();
        else { Target->SetActorHiddenInGame(true); Target->SetActorEnableCollision(false); }
    }
    else
    {
        Part->SetVisibility(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        // Cladding and trim are batched, non-colliding instances. Remove those that
        // sat on the broken piece so no ghost wall is left behind.
        if (Target->IsA<APilotHome>())
        {
            const FTransform Frame = Part->GetComponentTransform();
            const FVector Reach = Part->GetComponentScale()*50 + FVector(14,14,2);
            TArray<UInstancedStaticMeshComponent*> Batches;
            Target->GetComponents<UInstancedStaticMeshComponent>(Batches);
            for (auto* Batch : Batches)
                for (int32 I = Batch->GetInstanceCount()-1; I >= 0; --I)
                {
                    FTransform Place;
                    if (!Batch->GetInstanceTransform(I,Place,true)) continue;
                    const FVector Local = Frame.InverseTransformPositionNoScale(Place.GetLocation());
                    if (FMath::Abs(Local.X) <= Reach.X && FMath::Abs(Local.Y) <= Reach.Y && FMath::Abs(Local.Z) <= Reach.Z)
                        Batch->RemoveInstance(I);
                }
        }
    }
}

// Stand where something should go, press ~ and type GoffPos: prints the spot in world and
// 62 Alene Lane house-frame coordinates, and the way you face, so it can be placed exactly.
static FAutoConsoleCommandWithWorld GoffPosCommand(TEXT("GoffPos"),TEXT("Print where you stand and face, for placing things"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return;
    const FTransform Frame(FRotator(0,-102.5,0),FVector(6781,6109,3362));
    const FVector L = Frame.InverseTransformPosition(Pawn->GetActorLocation());
    const FVector P = Pawn->GetActorLocation();
    const double Yaw = PC->GetControlRotation().Yaw;
    const FString Text = FString::Printf(TEXT("World X=%.0f Y=%.0f Z=%.0f | house frame X=%.0f Y=%.0f | facing yaw %.1f"),P.X,P.Y,P.Z,L.X,L.Y,Yaw);
    UE_LOG(LogTemp,Display,TEXT("%s"),*Text);
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1,30.f,FColor::Yellow,Text);
}));
