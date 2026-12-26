#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Landscaping.generated.h"

// Yard pieces you can drop into the map from Place Actors (search "Mulch", "Shrub",
// "Boulder", "Tree Spot") and tune in Details. Each one rebuilds itself when you move
// it or change a setting, and settles onto the terrain.

// Bark-mulch bed: an irregular patch that follows the ground.
UCLASS()
class AMulchBed : public AActor
{
    GENERATED_BODY()
public:
    AMulchBed();
    virtual void OnConstruction(const FTransform& Transform) override;
    UPROPERTY(EditAnywhere,Category="Mulch") float RadiusX = 400.f;
    UPROPERTY(EditAnywhere,Category="Mulch") float RadiusY = 250.f;
    // 0 is a clean ellipse, 1 a ragged organic edge.
    UPROPERTY(EditAnywhere,Category="Mulch",meta=(ClampMin=0,ClampMax=1)) float Wobble = .25f;
    UPROPERTY(EditAnywhere,Category="Mulch") int32 Seed = 1;
    UPROPERTY(EditAnywhere,Category="Mulch") FLinearColor Color = FLinearColor(.012f,.006f,.003f);
private:
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Bed;
};

UENUM(BlueprintType)
enum class EShrubKind : uint8 { Rhododendron, Hydrangea, Boxwood, BurningBush, Wild };

// A rounded bush built from overlapping leaf clumps.
UCLASS()
class AShrub : public AActor
{
    GENERATED_BODY()
public:
    AShrub();
    virtual void OnConstruction(const FTransform& Transform) override;
    UPROPERTY(EditAnywhere,Category="Shrub") EShrubKind Kind = EShrubKind::Rhododendron;
    // Overall radius in cm.
    UPROPERTY(EditAnywhere,Category="Shrub") float Size = 90.f;
    UPROPERTY(EditAnywhere,Category="Shrub") int32 Seed = 1;
    // For Wild: which Greenleaf shrub, 0 to 8 (A to I).
    UPROPERTY(EditAnywhere,Category="Shrub",meta=(ClampMin=0,ClampMax=8)) int32 Variety = 0;
private:
    UPROPERTY() TArray<TObjectPtr<class UInstancedStaticMeshComponent>> Clumps;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Plant;
};

// A glacial boulder: a lumpy, flattened rock sunk a little into the ground.
UCLASS()
class ABoulder : public AActor
{
    GENERATED_BODY()
public:
    ABoulder();
    virtual void OnConstruction(const FTransform& Transform) override;
    // Half-length in cm.
    UPROPERTY(EditAnywhere,Category="Boulder") float Size = 110.f;
    UPROPERTY(EditAnywhere,Category="Boulder") int32 Seed = 1;
    UPROPERTY(EditAnywhere,Category="Boulder") FLinearColor Color = FLinearColor(.17f,.165f,.15f);
private:
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Rock;
};

UENUM(BlueprintType)
enum class ETreeKind : uint8 { Pine, Aspen, Oak };

// A single tree of the town's tree pack, standing on the ground.
UCLASS()
class ATreeSpot : public AActor
{
    GENERATED_BODY()
public:
    ATreeSpot();
    virtual void OnConstruction(const FTransform& Transform) override;
    UPROPERTY(EditAnywhere,Category="Tree") ETreeKind Kind = ETreeKind::Pine;
    // Height in cm.
    UPROPERTY(EditAnywhere,Category="Tree") float Height = 1800.f;
private:
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Trunk;
};

// Plants the yard of 62 Alene Lane. Replicated only so every machine runs BeginPlay and
// plants the same fixed set locally, like the forest.
UCLASS()
class AYardPlanting : public AActor
{
    GENERATED_BODY()
public:
    AYardPlanting();
    virtual void BeginPlay() override;
private:
    void PlantAcross(UWorld* World);
};
