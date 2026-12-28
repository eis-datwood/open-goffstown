#include "Exploration.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/SkeletalMesh.h"

// Layer the grip over the evaluated locomotion pose before the render buffer flips.
// All IK calculations use mesh space, including on scaled outfits.
void UWalkerMesh::FinalizeBoneTransform()
{
    auto* Player = Cast<AWalker>(GetOwner());
    if (bNeedToFlipSpaceBaseBuffers && Player && Player->EventTeam && Player->Marker && GetSkeletalMeshAsset())
    {
        auto& Bones = GetEditableComponentSpaceTransforms();
        const auto& Ref = GetSkeletalMeshAsset()->GetRefSkeleton();
        const int32 R = GetBoneIndex(TEXT("upperarm_r")), L = GetBoneIndex(TEXT("upperarm_l"));
        if (Bones.IsValidIndex(R) && Bones.IsValidIndex(L))
        {
            const FTransform& MeshWorld = GetComponentTransform();
            const FVector Shoulders = MeshWorld.TransformPosition((Bones[R].GetLocation()+Bones[L].GetLocation())*.5);
            const double Pitch = FMath::Clamp(FRotator::NormalizeAxis(Player->GetBaseAimRotation().Pitch),-55.,55.);
            const FQuat Aim = FRotator(Pitch,Player->GetActorRotation().Yaw,0).Quaternion();
            const bool View = Player->IsLocallyControlled() && !Player->IsChasing();
            const FVector Origin = View
                ? Player->Eyes->GetComponentLocation()+Aim.RotateVector(FVector(28,10,-15))
                : Shoulders+Aim.RotateVector(FVector(32,13,1));
            // Imported barrel points along +Y. Carrier origin is above and ahead of the grip.
            Player->Marker->SetWorldLocationAndRotation(Origin,Aim*FRotator(0,-90,0).Quaternion());
            auto Arm = [&](int32 Upper,FName Elbow,FName Wrist,FVector Grip,double Side)
            {
                const int32 Lower=GetBoneIndex(Elbow), Hand=GetBoneIndex(Wrist);
                if (!Bones.IsValidIndex(Lower) || !Bones.IsValidIndex(Hand)) return;
                const FVector A=Bones[Upper].GetLocation(), B=Bones[Lower].GetLocation(), C=Bones[Hand].GetLocation();
                const double U=(B-A).Size(), V=(C-B).Size();
                if (U<1 || V<1) return;
                const FVector Desired=MeshWorld.InverseTransformPosition(Origin+Aim.RotateVector(Grip));
                const FVector Axis=(Desired-A).GetSafeNormal();
                const double D=FMath::Clamp((Desired-A).Size(),FMath::Abs(U-V)+.1,U+V-.1);
                const double Along=(U*U+D*D-V*V)/(2*D);
                const FVector Pole=MeshWorld.InverseTransformVectorNoScale(Aim.RotateVector(FVector(-.3,Side*.65,-1)));
                const FVector Bend=FVector::VectorPlaneProject(Pole,Axis).GetSafeNormal();
                const FVector Joint=A+Axis*Along+Bend*FMath::Sqrt(FMath::Max(0.,U*U-Along*Along));
                const FVector End=A+Axis*D;
                const FQuat Up=FQuat::FindBetweenVectors(B-A,Joint-A);
                const FQuat Fore=FQuat::FindBetweenVectors(C-B,End-Joint);
                const FVector Palm=MeshWorld.InverseTransformVectorNoScale(Aim.RotateVector(FVector(1,-Side*.35,.18)));
                const FQuat PalmRotation=FQuat::FindBetweenVectors(C-B,Palm);
                for (int32 I=Upper; I<Bones.Num(); ++I)
                {
                    int32 Parent=I;
                    while (Parent>Upper && Parent!=Hand && Parent!=Lower) Parent=Ref.GetParentIndex(Parent);
                    if (Parent!=Upper && Parent!=Lower && Parent!=Hand) continue;
                    const auto& Turn=Parent==Hand ? PalmRotation : Parent==Lower ? Fore : Up;
                    const FVector From=Parent==Hand ? C : Parent==Lower ? B : A;
                    const FVector To=Parent==Hand ? End : Parent==Lower ? Joint : A;
                    Bones[I].SetLocation(To+Turn.RotateVector(Bones[I].GetLocation()-From));
                    Bones[I].SetRotation((Turn*Bones[I].GetRotation()).GetNormalized());
                }
            };
            Arm(R,TEXT("lowerarm_r"),TEXT("hand_r"),FVector(-14,2,-8),1);
            Arm(L,TEXT("lowerarm_l"),TEXT("hand_l"),FVector(9,-3,-4),-1);
        }
    }
    Super::FinalizeBoneTransform();
}
