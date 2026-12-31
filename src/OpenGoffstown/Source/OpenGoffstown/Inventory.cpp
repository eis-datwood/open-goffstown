#include "Inventory.h"
#include "Net/UnrealNetwork.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Math/RotationMatrix.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    constexpr const TCHAR* PaintPathPickup = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
    const FItemDef Catalog[] = {
        {TEXT("hammer"),    TEXT("Hammer"),       50, 190, .85f, false},
        {TEXT("bat"),       TEXT("Baseball bat"), 35, 240, .70f, false},
        {TEXT("flashlight"),TEXT("Flashlight"),    0,   0, .30f, true},
        {TEXT("ladder"),    TEXT("Ladder"),        8, 150, .60f, false},
        {TEXT("blower"),    TEXT("Leaf blower"),   0,   0, .30f, true},
        {TEXT("fists"),     TEXT("Fists"),         8, 150, .50f, false},
    };
}

TConstArrayView<FItemDef> GoffItemCatalog() { return MakeArrayView(Catalog); }

const FItemDef* FindItem(FName Id)
{
    if (Id.IsNone()) return nullptr;
    for (const FItemDef& Def : Catalog)
        if (Id == FName(Def.Id)) return &Def;
    return nullptr;
}

UInventoryComponent::UInventoryComponent()
{
    SetIsReplicatedByDefault(true);
}

void UInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(UInventoryComponent,Items,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UInventoryComponent,Selected,COND_OwnerOnly);
    DOREPLIFETIME(UInventoryComponent,HeldId);
}

void UInventoryComponent::Add(FName Id,int32 Count)
{
    if (!GetOwner() || !GetOwner()->HasAuthority() || !FindItem(Id) || Count < 1) return;
    if (FItemStack* Stack = Items.FindByPredicate([&](const FItemStack& S) { return S.Id == Id; }))
        Stack->Count += Count;
    else
        Items.Add({Id,Count});
    Changed.Broadcast();
}

void UInventoryComponent::Remove(FName Id)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    const int32 Index = Items.IndexOfByPredicate([&](const FItemStack& S) { return S.Id == Id; });
    if (Index == INDEX_NONE) return;
    if (--Items[Index].Count > 0) { Changed.Broadcast(); return; }
    Items.RemoveAt(Index);
    Selected = INDEX_NONE;
    HeldId = NAME_None;
    Changed.Broadcast();
}

void UInventoryComponent::Select(int32 Slot)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    Selected = (Slot == Selected || !Items.IsValidIndex(Slot)) ? INDEX_NONE : Slot;
    HeldId = Items.IsValidIndex(Selected) ? Items[Selected].Id : NAME_None;
    Changed.Broadcast();
}

double BatRadius(double Z)
{
    if (Z < -1.2 || Z > 93) return 0;
    if (Z < 1.5) return 2.6*FMath::Sqrt(FMath::Max(0.,1-FMath::Square((1.5-Z)/2.7)));
    if (Z < 4.5) return FMath::Lerp(2.6,1.5,(Z-1.5)/3.);
    if (Z < 30) return 1.5;
    if (Z < 76) { const double T = (Z-30)/46.; return FMath::Lerp(1.5,3.45,T*T*(3-2*T)); }
    if (Z < 86) return 3.45;
    return 3.45*FMath::Sqrt(FMath::Max(0.,1-FMath::Square((Z-86)/7.)));
}

UPrimitiveComponent* MakeItemPart(UObject* Owner,const FItemPart& P,UMaterialInterface* Paint,UMaterialInstanceDynamic*& Material)
{
    UPrimitiveComponent* Part;
    if (P.Shape == 4)
    {
        // The leaf blower: a modelled mesh with its own material, grip at the origin and nozzle toward +X.
        auto* Model = NewObject<UStaticMeshComponent>(Owner);
        Model->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/OpenGoffstown/PrivateBlower/SM_Blower.SM_Blower")));
        if (auto* Skin = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenGoffstown/PrivateBlower/M_Blower.M_Blower")))
            Model->SetMaterial(0,Skin);
        Model->SetRelativeLocation(P.Place);
        Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        return Model;
    }
    if (P.Shape == 3)
    {
        auto* Lathe = NewObject<UProceduralMeshComponent>(Owner);
        constexpr int32 Rings = 120, Sides = 22;
        TArray<FVector> Vertices, Normals;
        TArray<FVector2D> UV;
        TArray<int32> Triangles;
        for (int32 R=0;R<=Rings;++R)
        {
            const double Z = FMath::Lerp(-1.2,93.,double(R)/Rings);
            const double Slope = (BatRadius(Z+.4)-BatRadius(Z-.4))/.8;
            for (int32 S=0;S<=Sides;++S)
            {
                const double Angle = 2*PI*S/Sides, C = FMath::Cos(Angle), N = FMath::Sin(Angle);
                Vertices.Add(FVector(C*BatRadius(Z),N*BatRadius(Z),Z));
                Normals.Add(FVector(C,N,-Slope).GetSafeNormal());
                UV.Add(FVector2D(double(S)/Sides,double(R)/Rings));
            }
        }
        for (int32 R=0;R<Rings;++R)
            for (int32 S=0;S<Sides;++S)
            {
                const int32 A = R*(Sides+1)+S, B = A+Sides+1;
                Triangles.Append({A,A+1,B,A+1,B+1,B});
            }
        Lathe->CreateMeshSection(0,Vertices,Triangles,Normals,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
        Part = Lathe;
    }
    else
    {
        auto* Block = NewObject<UStaticMeshComponent>(Owner);
        Block->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,P.Shape == 2 ? TEXT("/Engine/BasicShapes/Sphere.Sphere")
                                                    : P.Shape == 1 ? TEXT("/Engine/BasicShapes/Cylinder.Cylinder")
                                                                   : TEXT("/Engine/BasicShapes/Cube.Cube")));
        Block->SetRelativeScale3D(P.Size/100);
        Part = Block;
    }
    Part->SetRelativeLocation(P.Place);
    Material = UMaterialInstanceDynamic::Create(Paint,Owner);
    Material->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(FColor::FromHex(P.Hex)));
    Part->SetMaterial(0,Material);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    return Part;
}

void ItemParts(FName Id,TArray<FItemPart>& Out)
{
    if (Id == TEXT("bat"))
        Out = {{3,{0,0,0},{7,7,94},TEXT("D9AE72")},
               {1,{0,0,17.5},{3.3,3.3,25},TEXT("26262A")}}; // Taped grip.
    else if (Id == TEXT("hammer"))
        Out = {{true,{0,0,19},{3.2,3.2,38},TEXT("A57955")},
               {false,{0,0,41},{16,5,6.5},TEXT("8A8F96")},
               {false,{-9.5,0,40},{4,2.5,6},TEXT("8A8F96")}};
    else if (Id == TEXT("ladder")) // A short stand-in for the hotbar icon and the carried item.
    {
        Out = {{true,{-9,0,40},{3,3,120},TEXT("8A8F96")},{true,{9,0,40},{3,3,120},TEXT("8A8F96")}};
        for (int32 I=0;I<6;++I) Out.Add({false,{0,0,-10.f+I*22.f},{18,2,2},TEXT("B8BCC2")});
    }
    else if (Id == TEXT("blower"))
        Out = {{4,{0,0,0},{85,16,24},TEXT("F2B700")}};   // Size and colour only feed the hotbar icon.
    else if (Id == TEXT("flashlight"))
        Out = {{true,{0,0,9},{4,4,18},TEXT("2B2F36")},
               {true,{0,0,21},{6.4,6.4,8},TEXT("6B7078")},
               {true,{0,0,25.4},{5.4,5.4,1},TEXT("55524A")}};
}

APickup::APickup()
{
    bReplicates = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    // A soft warm glow so loose items stand out.
    Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
    Glow->SetupAttachment(RootComponent);
    Glow->SetRelativeLocation(FVector(0,0,28));
    Glow->SetLightColor(FLinearColor(1.f,.8f,.4f));
    Glow->SetIntensity(120);
    Glow->SetAttenuationRadius(130);
    Glow->SetCastShadows(false);
}

void APickup::SetFocused(bool bOn)
{
    Glow->SetIntensity(bOn ? 700 : 120);
    Glow->SetAttenuationRadius(bOn ? 220 : 130);
}

void APickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(APickup,ItemId);
    DOREPLIFETIME(APickup,bFlat);
}

void APickup::Init(FName Id,bool bOnGround)
{
    bFlat = bOnGround;
    ItemId = Id;
    Build();
}

void APickup::Build()
{
    for (auto& Part : Parts) if (Part) Part->DestroyComponent();
    Parts.Reset();
    if (ItemId == TEXT("ladder"))
    {
        // The real ladder hangs upright with its flat face toward +X, so the back rests against the wall behind.
        auto* C = NewObject<UStaticMeshComponent>(this);
        C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/OpenGoffstown/PrivateLadder/SM_Ladder.SM_Ladder")));
        C->SetupAttachment(RootComponent);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        // Stored flat along the wall, rungs facing out, at shoulder height. Dropped, it lies on the ground.
        C->SetRelativeRotation(FRotationMatrix::MakeFromXZ(FVector(0,1,0),bFlat ? FVector(0,0,1) : FVector(1,0,0)).Rotator());
        C->SetRelativeLocation(bFlat ? FVector(0,0,8) : FVector(6,0,150));
        C->RegisterComponent();
        Parts.Add(C);
        return;
    }
    if (ItemId == TEXT("blower"))
    {
        // Hung on the wall by its handle, the nozzle running along the wall; dropped, it lies on its side.
        TArray<FItemPart> Model;
        ItemParts(ItemId,Model);
        auto* Paint = LoadObject<UMaterialInterface>(nullptr,PaintPathPickup);
        UMaterialInstanceDynamic* Unused = nullptr;
        auto* C = MakeItemPart(this,Model[0],Paint,Unused);
        C->SetupAttachment(RootComponent);
        C->SetRelativeRotation(bFlat ? FRotator(0,0,90) : FRotator(0,90,0));
        C->SetRelativeLocation(bFlat ? FVector(0,0,12) : FVector(8,-10,150));
        C->RegisterComponent();
        Parts.Add(C);
        if (!bFlat)
            for (const double Along : {-8.,32.})   // two pegs under the body
            {
                UMaterialInstanceDynamic* Peg = nullptr;
                UPrimitiveComponent* P = MakeItemPart(this,{1,{0,0,0},{2.2,2.2,12},TEXT("3A3D42")},Paint,Peg);
                P->SetupAttachment(RootComponent);
                P->SetRelativeRotation(FRotator(90,0,0));
                P->SetRelativeLocation(FVector(6,-10+Along,129));
                P->RegisterComponent();
                Parts.Add(P);
            }
        return;
    }
    TArray<FItemPart> Recipe;
    ItemParts(ItemId,Recipe);
    auto* Paint = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    // Lie flat: the handle axis runs sideways, resting a few centimeters up.
    for (const FItemPart& P : Recipe)
    {
        UMaterialInstanceDynamic* Material = nullptr;
        UPrimitiveComponent* C = MakeItemPart(this,P,Paint,Material);
        C->SetupAttachment(RootComponent);
        C->SetRelativeRotation(FRotator(0,0,90));
        C->SetRelativeLocation(FRotator(0,0,90).RotateVector(P.Place - FVector(0,0,30)) + FVector(0,0,4));
        C->RegisterComponent();
        Parts.Add(C);
    }
}
