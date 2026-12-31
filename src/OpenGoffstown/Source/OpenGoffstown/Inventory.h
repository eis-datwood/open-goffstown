#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Inventory.generated.h"

// Static item data. Move to a data asset once the item list outgrows this table.
struct FItemDef
{
    const TCHAR* Id;
    const TCHAR* Label;
    float Damage;   // Structural damage per hit.
    float Reach;    // Centimeters from the eye.
    float Cooldown; // Seconds per swing. The blow lands 55 percent through it.
    bool bLight;    // Left click toggles a light instead of swinging.
};
TConstArrayView<FItemDef> GoffItemCatalog();
const FItemDef* FindItem(FName Id);

// An item is a few primitives in a frame where +Z runs up the handle and the
// origin is the grip. Sizes are centimeters. The last part of a flashlight is its lens.
struct FItemPart { int32 Shape; FVector Place, Size; const TCHAR* Hex; }; // Shape: 0 cube, 1 cylinder, 2 sphere, 3 bat, 4 leaf blower model.
void ItemParts(FName Id,TArray<FItemPart>& Out);
// Shape 3 is a smooth baseball bat lathed from BatRadius. Z runs along the bat in centimeters.
double BatRadius(double Z);
// Builds one primitive for a part. The caller attaches and registers it.
class UPrimitiveComponent* MakeItemPart(UObject* Owner,const FItemPart& Part,class UMaterialInterface* Paint,class UMaterialInstanceDynamic*& Material);

USTRUCT()
struct FItemStack
{
    GENERATED_BODY()
    UPROPERTY() FName Id;
    UPROPERTY() int32 Count = 1;
};

// The server owns the list and the selection. Clients only send requests
// (see AWalker::ServerSelect) and render what replicates back. The owner
// receives the full list. Everyone else only learns which item is in hand.
UCLASS()
class UInventoryComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UInventoryComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // Authority only. Both are ignored on clients.
    void Add(FName Id,int32 Count = 1);
    void Remove(FName Id); // One of this item leaves the bag; hands are empty if it was the last held.
    void Select(int32 Slot); // Selecting the held slot again puts it away.

    // Empty hands fall back to punching.
    const FItemDef* Held() const { const FItemDef* Def = FindItem(HeldId); return Def ? Def : FindItem(TEXT("fists")); }
    FName GetHeldId() const { return HeldId; }
    const TArray<FItemStack>& GetItems() const { return Items; }
    int32 GetSelected() const { return Selected; }

    DECLARE_MULTICAST_DELEGATE(FChanged);
    FChanged Changed;

private:
    UPROPERTY(ReplicatedUsing=OnRep_Changed) TArray<FItemStack> Items;
    UPROPERTY(ReplicatedUsing=OnRep_Changed) int32 Selected = INDEX_NONE;
    UPROPERTY(ReplicatedUsing=OnRep_Changed) FName HeldId;
    UFUNCTION() void OnRep_Changed() { Changed.Broadcast(); }
};

// An item lying in the world. The server removes it when a player takes it.
UCLASS()
class APickup : public AActor
{
    GENERATED_BODY()
public:
    APickup();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void Init(FName Id,bool bOnGround = false);
    FName GetItemId() const { return ItemId; }
    // Height above the actor origin that the aim test uses: a ladder stands up, the rest lie on the ground.
    double FocusHeight() const { return ItemId == TEXT("ladder") ? (bFlat ? 15. : 150.) : ItemId == TEXT("blower") ? (bFlat ? 15. : 150.) : 6.; }
    FString Label() const { const FItemDef* Def = FindItem(ItemId); return Def ? Def->Label : TEXT("Item"); }
    // Local, cosmetic: brighten the glow while a player is aiming at it.
    void SetFocused(bool bOn);
private:
    UPROPERTY(ReplicatedUsing=Build) FName ItemId;
    UPROPERTY(Replicated) bool bFlat = false;   // a ladder lying on the ground rather than stored upright on a wall
    UPROPERTY() TArray<TObjectPtr<class UPrimitiveComponent>> Parts;
    UPROPERTY() TObjectPtr<class UPointLightComponent> Glow;
    UFUNCTION() void Build();
};
