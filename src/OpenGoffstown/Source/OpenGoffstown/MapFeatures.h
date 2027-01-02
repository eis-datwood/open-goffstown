#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MapFeatures.generated.h"

// Street-side mailbox carrying a house number.
UCLASS()
class AMailbox : public AActor
{
    GENERATED_BODY()
public:
    AMailbox();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void SetNumber(const FString& Value);
    // Server. Flattened by a vehicle: it bursts into debris on every machine.
    void Smash(const FVector& Direction, float Power);
    bool IsSmashed() const { return bSmashed; }
    UFUNCTION(NetMulticast,Reliable) void MulticastSmash(FVector_NetQuantizeNormal Direction, float Power);
private:
    bool bSmashed = false;
    UPROPERTY(ReplicatedUsing=ApplyNumber) FString Number;
    UPROPERTY() TArray<TObjectPtr<class UTextRenderComponent>> Faces;
    UFUNCTION() void ApplyNumber();
};

// Glowing wall around the unlocked map tiles. Each tile is one square of the
// shared town grid, centered on the permanent origin. Unlocking a tile
// removes the wall between it and its neighbors.
UCLASS()
class AMapBoundary : public AActor
{
    GENERATED_BODY()
public:
    AMapBoundary();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    // Server only. Tile (0,0) is the Alene Lane pilot. X grows east, Y south.
    UFUNCTION(BlueprintCallable) void Unlock(FIntPoint Tile);
    // One tile edge in centimeters. Matches the 1008 m pilot landscape.
#if WITH_EDITOR
    void CheckSchoolRoute();
    void CheckMailboxes();
    void CheckPower();
    void LoadSchoolForPhoto();
#endif
    const TArray<FIntPoint>& LoadedCells() const { return VisibleTiles; }
    bool TravelReady(FVector At) const;
    static constexpr double TileSize = 100800.;
private:
    void UpdateStreaming();
    void UpdateMailboxes(const TArray<FVector>& Sources);
    TMap<int32,TWeakObjectPtr<AMailbox>> NearbyMail;
    TSet<int32> BrokenMail;
    TMap<FIntPoint,TWeakObjectPtr<class ULevelStreamingDynamic>> Streams;
    TArray<FIntPoint> VisibleTiles;
    double NextStreamCheck = 0;
    UPROPERTY(ReplicatedUsing=Rebuild) TArray<FIntPoint> Unlocked;
    UPROPERTY() TArray<TObjectPtr<class UInstancedStaticMeshComponent>> Curtains;
    UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> Shimmer;
    UPROPERTY() TArray<TObjectPtr<class UBoxComponent>> Walls;
    UFUNCTION() void Rebuild();
};

// Real tree meshes planted at the town's mapped tree points and woodland.
// Every machine plants the same fixed table in BeginPlay, so nothing about
// the trees needs to replicate except that the actor exists.
UCLASS()
class AForest : public AActor
{
    GENERATED_BODY()
public:
    AForest();
    void SetTreeCollision(bool Enabled);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(ReplicatedUsing=ApplyTreeCollision) bool bTreeCollision = true;
    UFUNCTION() void ApplyTreeCollision();
public:
    void RefreshDrawDistance();
    void StreamTrees(FIntPoint Cell, bool Visible);
    void AddWoodland(FIntPoint Cell);
    virtual void BeginPlay() override;
    // Add one tree by hand (species 0 pine, 1 aspen, 2 oak). It joins the same instanced stands as the
    // woodland, so thousands of trees stay a handful of draw calls. NearZ says where the ground should be.
    void Plant(int32 Species,double X,double Y,double NearZ,double Height,double Yaw);
    // One tree for a modeled house's grounds. It belongs to Cell's stands, so it goes when that tile unloads.
    void PlantSite(FIntPoint Cell,int32 Species,double X,double Y,double Height,double Yaw);
private:
    UPROPERTY() TArray<TObjectPtr<class UInstancedStaticMeshComponent>> Stands;
    TMultiMap<FIntPoint,TWeakObjectPtr<UInstancedStaticMeshComponent>> TileStands;
};

// Utility poles from the town's mapped pole points, strung with sagging wires.
// Each machine builds poles for its visible terrain and spans between loaded cells.
UCLASS()
class APowerLines : public AActor
{
    GENERATED_BODY()
public:
    APowerLines();
    virtual void BeginPlay() override;
    void StreamPower(FIntPoint Cell,bool Open);
#if WITH_EDITOR
    friend class AMapBoundary;
#endif
private:
    TMultiMap<FIntPoint,TWeakObjectPtr<class UInstancedStaticMeshComponent>> Supports;
    TMap<TPair<FIntPoint,FIntPoint>,TWeakObjectPtr<class UProceduralMeshComponent>> Lines;
    TMap<int32,FVector> Tops;
};

// True inside the cleared transmission corridor (no trees grow there).
bool GoffInPowerCorridor(double X,double Y);

// The big lattice transmission line that follows the cleared corridor west of Alene Lane:
// double-circuit steel H-frame towers, three phase wires per circuit and two shield wires.
UCLASS()
class ATransmissionLine : public AActor
{
    GENERATED_BODY()
public:
    ATransmissionLine();
    void BuildTowers(bool South);
    virtual void BeginPlay() override;
private:
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Steel;
};
