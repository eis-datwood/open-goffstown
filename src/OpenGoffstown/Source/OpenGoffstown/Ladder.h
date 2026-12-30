#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Ladder.generated.h"

// A ladder a player has leaned against something. The server picks the foot, top and facing when it is
// placed (AWalker::PlaceLadder); everyone builds the same stack of mesh segments from those three vectors.
// The mesh has no collision: climbing is done by AWalker along the line from Foot to Top.
UCLASS()
class AGoffLadder : public AActor
{
    GENERATED_BODY()
public:
    AGoffLadder();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    // The real mesh is 258 cm long. Placed ladders extend by stacking segments up to this length.
    static constexpr double SegmentLength = 258.;
    static constexpr double Lean = 75.;   // degrees above the ground
    void Init(FVector InFoot,FVector InTop,FVector InOut);
    FVector Foot() const { return FootAt; }
    FVector Top() const { return TopAt; }
    FVector Out() const { return OutDir; }     // horizontal, away from the wall: the climber's side
    double Length() const { return (TopAt-FootAt).Size(); }
    FVector Up() const { return (TopAt-FootAt).GetSafeNormal(); }
    // Where a climber's capsule centre sits at distance S along the ladder.
    // The capsule hangs on the front of the ladder with its feet near rung S, so its centre sits a half height up.
    FVector Hang() const { return OutDir*46. + FVector(0,0,92); }
    FVector ClimbPoint(double S) const { return FootAt + Up()*S + Hang(); }
    double Along(FVector Centre) const { return FVector::DotProduct(Centre - Hang() - FootAt,Up()); }
private:
    UPROPERTY(ReplicatedUsing=Build) FVector_NetQuantize FootAt;
    UPROPERTY(ReplicatedUsing=Build) FVector_NetQuantize TopAt;
    UPROPERTY(ReplicatedUsing=Build) FVector_NetQuantizeNormal OutDir;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Segments;
    UFUNCTION() void Build();
};
