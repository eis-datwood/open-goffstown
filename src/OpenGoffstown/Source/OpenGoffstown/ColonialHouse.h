#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ColonialHouse.generated.h"

// Exterior of a neighborhood colonial: main block, side wing over the garage, gable roofs,
// shutters, front door and optional porch or dormers. Sized from the real building
// footprint and colored from photos (see gis/house-looks.csv, gis/colonials.py). It
// replaces the plain municipal shell for that address and is not enterable.
UCLASS()
class AColonialHouse : public AActor
{
    GENERATED_BODY()
public:
    AColonialHouse();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    // Server. Places every house listed in Colonials.inc.
    static void SpawnAll(UWorld* World);
    // Every machine. Places or removes the houses of one streamed tile as it opens or closes.
    static void SpawnTile(UWorld* World,FIntPoint Cell,bool bOpen);
    // Where a colonial stands: centre, yaw, width and depth. False if the address is not built.
    static bool Frame(const TCHAR* Address,FVector2D& Center,double& Yaw,double& Width,double& Depth);
private:
    UPROPERTY(Replicated) int32 Index = -1;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UMaterialInterface> Surface;
    UPROPERTY() TObjectPtr<UMaterialInterface> Glass;
    void Build();
};
