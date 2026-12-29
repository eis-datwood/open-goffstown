#include "Ladder.h"
#include "Net/UnrealNetwork.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Math/RotationMatrix.h"

AGoffLadder::AGoffLadder()
{
    bReplicates = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AGoffLadder::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AGoffLadder,FootAt);
    DOREPLIFETIME(AGoffLadder,TopAt);
    DOREPLIFETIME(AGoffLadder,OutDir);
}

void AGoffLadder::Init(FVector InFoot,FVector InTop,FVector InOut)
{
    FootAt = InFoot;
    TopAt = InTop;
    OutDir = InOut.GetSafeNormal();
    SetActorLocation(FootAt);
    Build();
}

void AGoffLadder::Build()
{
    for (auto& Piece : Segments) if (Piece) Piece->DestroyComponent();
    Segments.Reset();
    static UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/OpenGoffstown/PrivateLadder/SM_Ladder.SM_Ladder"));
    if (!Mesh || FootAt.Equals(TopAt)) return;
    const double Total = Length();
    const int32 Count = FMath::Max(1,FMath::CeilToInt(Total/SegmentLength));
    const double Step = Total/Count;
    // Mesh X runs along the ladder and Z is its flat face, which looks out from the wall.
    const FQuat Turn = FRotationMatrix::MakeFromXZ(Up(),OutDir).ToQuat();
    for (int32 I=0;I<Count;++I)
    {
        auto* Piece = NewObject<UStaticMeshComponent>(this);
        Piece->SetStaticMesh(Mesh);
        Piece->SetupAttachment(RootComponent);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetWorldLocationAndRotation(FootAt + Up()*(Step*(I+.5)) + OutDir*6.,Turn);
        Piece->SetRelativeScale3D(FVector(Step/SegmentLength,1,1));
        Piece->RegisterComponent();
        Segments.Add(Piece);
    }
}
