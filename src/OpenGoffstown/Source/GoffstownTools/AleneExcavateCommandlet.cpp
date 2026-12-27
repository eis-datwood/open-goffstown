#include "AleneExcavateCommandlet.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"

namespace
{
    // The house frame used by the game (Exploration.cpp, APilotHome): +X toward the wing, +Y into the house.
    const FTransform HouseFrame(FRotator(0,-102.5,0),FVector(6781,6109,3362));
    constexpr int32 Side = 1009, Center = Side / 2;   // the landscape grid, one vertex per metre
    // Outer wall faces of the Blender house in the frame, cm (house.blend: door at x=2.1336, front wall at y=-3.6576).
    constexpr double EastFace = -518.1, WestFace = 944.9, FrontFace = 0, RearFace = 731.5, Wall = 20;
    constexpr double Floor = -232;                    // the driveway meets the garage slab (its top is at -229)
    constexpr double PitY0 = 60, PitY1 = 680;         // the width of the opening in front of the doors
    constexpr double Grade = 0.10, Bank = 0.67;       // driveway rise per run, side bank rise per run
    constexpr double Run = 2000, Blend = 120;         // where the cut fades out, the shoulder at the doors
    constexpr double PatchX0 = -800, PatchX1 = 2400, PatchY0 = -600, PatchY1 = 1300;
    constexpr double RearGround = -35, FrontGround = 5;   // cm: ground height at the back deck and the front porch (frame Z)
    constexpr double Under = -2;                      // the patch sits this far ABOVE the landscape where they overlap, so it always wins

    double Smooth(double T) { T = FMath::Clamp(T,0.0,1.0); return T*T*(3-2*T); }
    double SMin(double A,double B,double K) { return FMath::Min(A,B) - K * FMath::Loge(1 + FMath::Exp(-FMath::Abs(A-B)/K)); }
    constexpr double ApronLen = 300;                 // paved strip in front of the garage doors
    constexpr double WingStartX = 518.4, WingFront = 61;   // the garage wing's front wall sits 2 ft behind the main front
    bool Footprint(double X,double Y)
    {
        const double Front = X > WingStartX ? WingFront : FrontFace;
        return X > EastFace + Wall && X < WestFace - Wall && Y > Front + Wall && Y < RearFace - Wall;
    }
    bool InPatch(double X,double Y,double Margin) { return X > PatchX0 + Margin && X < PatchX1 - Margin && Y > PatchY0 + Margin && Y < PatchY1 - Margin; }

    // The designed ground height (frame Z) given the natural height there.
    double Design(double X,double Y,double Natural)
    {
        // The real ground meets the porch and the back deck; the terrain data sits too low at both.
        auto Box = [](double X,double Y,double X0,double X1,double Y0,double Y1,double F)
        { return Smooth((X-(X0-F))/F) * (1 - Smooth((X-X1)/F)) * Smooth((Y-(Y0-F))/F) * (1 - Smooth((Y-Y1)/F)); };
        const double Rear  = Box(X,Y,-518,-152,732,1100,150) * FMath::Max(0.0,RearGround - Natural);
        // The lift stops at the front wall line: beside the house it would bury the basement windows.
        const double Front = Box(X,Y,-518,518,-152,0,150) * (1 - Smooth((Y + 20) / 40)) * (1 - Smooth((X - 518) / 60)) * FMath::Max(0.0,FrontGround - Natural);
        Natural += FMath::Max(Rear,Front);
        const double Along = X - WestFace;
        if (Along < -Blend || Along > Run) return Natural;
        const double Lateral = FMath::Max(FMath::Max(PitY0 - Y,Y - PitY1),0.0);
        const double Ramp = Floor + FMath::Max(Along,0.0) * Grade + Lateral * Bank;
        const double Cut = Natural - SMin(Natural,Ramp,20);
        const double Weight = Smooth((Along + Blend) / Blend) * (1 - Smooth((Along - (Run - 500)) / 500));
        return Natural - Cut * Weight;
    }
}

int32 UAleneExcavateCommandlet::Main(const FString& Params)
{
    const bool bVerify = FParse::Param(*Params,TEXT("Verify"));
    FString ObjPath; FParse::Value(*Params,TEXT("Obj="),ObjPath);
    UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(FPackageName::LongPackageNameToFilename(TEXT("/Game/OpenGoffstown/LocalGIS/AleneTown"),TEXT(".umap")));
    if (!World) return 2;
    ALandscape* Land = nullptr;
    for (TActorIterator<ALandscape> It(World); It; ++It) Land = *It;
    ULandscapeInfo* Info = Land ? Land->GetLandscapeInfo() : nullptr;
    if (!Info) return 4;
    if (FParse::Param(*Params,TEXT("Audit")))
    {
        // Walk a grid over the patch area and list what is collidable: anything but the landscape, the patch and the house
        // shows up here, and so does landscape that stands above the patch (an invisible lip a car hits).
        TMap<FString,int32> Counts; TMap<FString,FVector> Sample; double BorderUp = 0, BorderDown = 0; FVector BorderUpAt = FVector::ZeroVector, BorderDownAt = FVector::ZeroVector; int32 BorderBad = 0, BorderN = 0;
        auto Edge0 = [](double X,double Y) { return FMath::Min(FMath::Min(X-PatchX0,PatchX1-X),FMath::Min(Y-PatchY0,PatchY1-Y)); };
        TMap<FString,int32> Blocks; TMap<FString,FVector> BlockAt; TMap<FString,int32> LipCount; TMap<FString,double> LipWorst; TMap<FString,FVector> LipAt;
        for (double Y=PatchY0; Y<=PatchY1; Y+=50) for (double X=PatchX0; X<=PatchX1; X+=50)
        {
            const FVector Top = HouseFrame.TransformPosition(FVector(X,Y,3000)), Bottom = HouseFrame.TransformPosition(FVector(X,Y,-3000));
            FCollisionQueryParams Query(TEXT("Audit"),true);
            FHitResult First;
            if (!World->LineTraceSingleByChannel(First,Top,Bottom,ECC_WorldStatic,Query)) continue;
            const FString Name = First.GetActor() ? First.GetActor()->GetClass()->GetName() + TEXT(" / ") + First.GetActor()->GetActorLabel() : TEXT("?");
            Counts.FindOrAdd(Name)++; Sample.FindOrAdd(Name) = FVector(X,Y,HouseFrame.InverseTransformPosition(First.ImpactPoint).Z);
            // The border: how far the patch stands above or sits below the landscape where the two meet.
            if (Edge0(X,Y) <= 100 && First.GetActor())
            {
                UPrimitiveComponent* PatchComp = nullptr; UPrimitiveComponent* LandComp = nullptr;
                FCollisionQueryParams IgnoreLand(TEXT("AuditB"),true), IgnorePatch(TEXT("AuditC"),true);
                TArray<FHitResult> All; FCollisionQueryParams Multi(TEXT("AuditM"),true);
                World->LineTraceMultiByChannel(All,Top,Bottom,ECC_WorldStatic,Multi);
                double Zp = -1e9, Zl = -1e9;
                for (const FHitResult& H : All)
                {
                    const double Z = HouseFrame.InverseTransformPosition(H.ImpactPoint).Z;
                    if (H.GetActor() && H.GetActor()->ActorHasTag(TEXT("GroundPatch62"))) Zp = FMath::Max(Zp,Z);
                    else if (H.GetActor() && H.GetActor()->GetClass()->GetName().Contains(TEXT("Landscape"))) Zl = FMath::Max(Zl,Z);
                }
                if (Zp > -1e8 && Zl > -1e8) { const double Step = Zp - Zl; if (Step > BorderUp) { BorderUp = Step; BorderUpAt = FVector(X,Y,0); } if (-Step > BorderDown) { BorderDown = -Step; BorderDownAt = FVector(X,Y,0); } if (FMath::Abs(Step) > 3) ++BorderBad; ++BorderN; }
            }
            // What would stop a car body 40 cm above this ground: short sideways probes on the vehicle channels.
            {
                const FVector G = First.ImpactPoint + FVector(0,0,40);
                const ECollisionChannel Channels[] = {ECC_Vehicle,ECC_PhysicsBody,ECC_Pawn,ECC_WorldDynamic};
                const TCHAR* ChannelNames[] = {TEXT("Vehicle"),TEXT("PhysicsBody"),TEXT("Pawn"),TEXT("WorldDynamic")};
                for (int32 C=0;C<4;++C) for (int32 Dir=0;Dir<4;++Dir)
                {
                    const FVector Way = HouseFrame.TransformVector(FVector(Dir==0?1:Dir==1?-1:0,Dir==2?1:Dir==3?-1:0,0));
                    FHitResult SideHit; FCollisionQueryParams Probe(TEXT("AuditSide"),true);
                    if (World->LineTraceSingleByChannel(SideHit,G,G+Way*100,Channels[C],Probe) && SideHit.GetActor() && SideHit.ImpactNormal.Z < .5 && !SideHit.GetActor()->GetClass()->GetName().Contains(TEXT("Building")))
                    {
                        const FString Key = FString::Printf(TEXT("%s | %s | %s"),ChannelNames[C],*SideHit.GetActor()->GetClass()->GetName(),*SideHit.GetActor()->GetActorLabel());
                        Blocks.FindOrAdd(Key)++; BlockAt.FindOrAdd(Key) = FVector(X,Y,0);
                    }
                }
            }
            if (First.GetActor() && !First.GetActor()->ActorHasTag(TEXT("GroundPatch62")) && !Name.Contains(TEXT("Building")) && !Name.Contains(TEXT("Deck")))
            {
                // Is the patch below it here? Then this is a lip standing above the visible ground.
                FCollisionQueryParams NoThis(TEXT("Audit2"),true); NoThis.AddIgnoredComponent(First.GetComponent());
                FHitResult Second;
                if (World->LineTraceSingleByChannel(Second,Top,Bottom,ECC_WorldStatic,NoThis) && Second.GetActor() && Second.GetActor()->ActorHasTag(TEXT("GroundPatch62")))
                {
                    const double Lip = HouseFrame.InverseTransformPosition(First.ImpactPoint).Z - HouseFrame.InverseTransformPosition(Second.ImpactPoint).Z;
                    if (Lip > 1)
                    {
                        LipCount.FindOrAdd(Name)++;
                        double& Worst = LipWorst.FindOrAdd(Name); if (Lip > Worst) { Worst = Lip; LipAt.FindOrAdd(Name) = FVector(X,Y,0); }
                    }
                }
            }
        }
        for (const auto& P : Counts) UE_LOG(LogTemp,Display,TEXT("Audit: %5d x %s (e.g. frame %.0f,%.0f z %.0f)"),P.Value,*P.Key,Sample[P.Key].X,Sample[P.Key].Y,Sample[P.Key].Z);
        UE_LOG(LogTemp,Display,TEXT("Audit: border %d points, %d differ by more than 3 cm, patch above landscape up to %.1f cm at %.0f,%.0f, below up to %.1f cm at %.0f,%.0f"),BorderN,BorderBad,BorderUp,BorderUpAt.X,BorderUpAt.Y,BorderDown,BorderDownAt.X,BorderDownAt.Y);
        for (const auto& P : Blocks) UE_LOG(LogTemp,Display,TEXT("Audit: blocks %s x %d (e.g. frame %.0f,%.0f)"),*P.Key,P.Value,BlockAt[P.Key].X,BlockAt[P.Key].Y);
        for (const auto& P : LipCount) UE_LOG(LogTemp,Display,TEXT("Audit: lip %s at %d points, worst %.1f cm at frame %.0f,%.0f"),*P.Key,P.Value,LipWorst[P.Key],LipAt[P.Key].X,LipAt[P.Key].Y);
        return 0;
    }
    for (TActorIterator<AActor> It(World); It; ++It)
        if (It->ActorHasTag(TEXT("GroundPatch62"))) { UE_LOG(LogTemp,Error,TEXT("Already excavated: restore AleneTown first")); return 8; }
    const double Base = HouseFrame.GetLocation().Z;
    auto Natural = [&](double X,double Y) -> double
    {
        const auto H = Land->GetHeightAtLocation(HouseFrame.TransformPosition(FVector(X,Y,0)),EHeightfieldSource::Editor);
        return H ? H.GetValue() - Base : TNumericLimits<double>::Lowest();
    };

    // 1. The patch grid. Lines run through the walls so the footprint edge is exact.
    auto Lines = [](double A,double B,std::initializer_list<double> Extra)
    {
        TArray<double> V; for (double X=A;X<=B+.1;X+=50) V.Add(X);
        for (double E : Extra) V.Add(E);
        V.Sort(); TArray<double> Out;
        for (double X : V) if (Out.IsEmpty() || X - Out.Last() > 4) Out.Add(X);
        return Out;
    };
    const TArray<double> Xs = Lines(PatchX0,PatchX1,{EastFace,EastFace+Wall,WingStartX,WingStartX+Wall,WestFace,WestFace-Wall,WestFace+ApronLen});
    const TArray<double> Ys = Lines(PatchY0,PatchY1,{FrontFace,FrontFace+Wall,WingFront,WingFront+Wall,RearFace,RearFace-Wall,PitY0,PitY1});
    const int32 NX = Xs.Num(), NY = Ys.Num();
    TArray<double> Z; Z.SetNumUninitialized(NX*NY);
    double Deepest = 0;
    for (int32 J=0;J<NY;++J) for (int32 I=0;I<NX;++I)
    {
        const double Nat = Natural(Xs[I],Ys[J]);
        const double D = Design(Xs[I],Ys[J],Nat);
        Z[J*NX+I] = D;
        Deepest = FMath::Min(Deepest,D);
    }

    // 2. Procedural meshes lying on the ground near the doors (the driveway) follow the cut. Their
    // triangles are huge, so split the ones in the cut area to about a metre first.
    struct FVert { FVector P, N; FVector2D UV; FColor C; FProcMeshTangent T; };
    auto Lerp = [](const FVert& A,const FVert& B)
    {
        FVert M; M.P = (A.P + B.P) * .5; M.N = ((A.N + B.N) * .5).GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
        M.UV = (A.UV + B.UV) * .5;
        M.C = FColor((A.C.R + B.C.R) / 2,(A.C.G + B.C.G) / 2,(A.C.B + B.C.B) / 2,(A.C.A + B.C.A) / 2);
        M.T = A.T; return M;
    };
    auto Cuts = [&](const FVector& F) { return F.X > WestFace - Blend - 200 && F.X < WestFace + Run + 200 && F.Y > PitY0 - 700 && F.Y < PitY1 + 700; };
    int32 Moved = 0, Split = 0;
    double UVm[2][2] = {{1/400.,0},{0,1/400.}}; double UVo[2] = {0,0};
    UMaterialInterface* DriveMat = nullptr; FColor DriveColor = FColor::White;
    for (TActorIterator<AActor> It(World); It; ++It)
    for (UProceduralMeshComponent* Mesh : TInlineComponentArray<UProceduralMeshComponent*>(*It))
    for (int32 S=0;S<Mesh->GetNumSections();++S)
    {
        FProcMeshSection* Section = Mesh->GetProcMeshSection(S);
        if (!Section || Section->ProcIndexBuffer.Num() < 3) continue;
        const FTransform& To = Mesh->GetComponentTransform();
        auto Frame = [&](const FVert& V) { return HouseFrame.InverseTransformPosition(To.TransformPosition(V.P)); };
        auto Lying = [&](const FVector& F) { return FMath::Abs(F.Z - Natural(F.X,F.Y)) < 150; };
        TArray<FVert> Out; TArray<int32> Tris; bool bTouched = false;
        TFunction<void(FVert,FVert,FVert,int32)> Add = [&](FVert A,FVert B,FVert C,int32 Level)
        {
            const FVector FA = Frame(A), FB = Frame(B), FC = Frame(C);
            const double LAB = FVector::Dist(FA,FB), LBC = FVector::Dist(FB,FC), LCA = FVector::Dist(FC,FA), Longest = FMath::Max3(LAB,LBC,LCA);
            if ((Cuts(FA) || Cuts(FB) || Cuts(FC)) && Lying(FA) && Lying(FB) && Lying(FC) && Longest > 100 && Level < 16)
            {
                bTouched = true; ++Split;
                if (Longest == LAB) { const FVert M = Lerp(A,B); Add(A,M,C,Level+1); Add(M,B,C,Level+1); }
                else if (Longest == LBC) { const FVert M = Lerp(B,C); Add(A,B,M,Level+1); Add(A,M,C,Level+1); }
                else { const FVert M = Lerp(C,A); Add(A,B,M,Level+1); Add(M,B,C,Level+1); }
                return;
            }
            const int32 B0 = Out.Num(); Out.Add(A); Out.Add(B); Out.Add(C); Tris.Append({B0,B0+1,B0+2});
        };
        for (int32 T=0;T+2<Section->ProcIndexBuffer.Num();T+=3)
        {
            auto Get = [&](int32 K) { const FProcMeshVertex& V = Section->ProcVertexBuffer[Section->ProcIndexBuffer[T+K]]; return FVert{V.Position,V.Normal,V.UV0,V.Color,V.Tangent}; };
            Add(Get(0),Get(1),Get(2),0);
        }
        if (!bTouched) continue;
        if (!DriveMat) { DriveMat = Mesh->GetMaterial(S); DriveColor = Out[0].C; 
            // Use the driveway's own texture mapping so the apron and the road match.
            const FVector F0 = Frame(Out[0]); int32 K1 = -1, K2 = -1; double Best = 0;
            for (int32 K=1;K<Out.Num();++K) { const FVector Fk = Frame(Out[K]); if (FMath::Abs(Fk.X-F0.X) > 100 && K1<0) K1 = K; }
            if (K1 >= 0)
            {
                const FVector F1 = Frame(Out[K1]);
                for (int32 K=1;K<Out.Num();++K) { const FVector Fk = Frame(Out[K]); const double Cr = FMath::Abs((F1.X-F0.X)*(Fk.Y-F0.Y)-(F1.Y-F0.Y)*(Fk.X-F0.X)); if (Cr > Best) { Best = Cr; K2 = K; } }
            }
            if (K1 >= 0 && K2 >= 0 && Best > 1e4)
            {
                const FVector F1 = Frame(Out[K1]), F2 = Frame(Out[K2]);
                const double Det = (F1.X-F0.X)*(F2.Y-F0.Y)-(F1.Y-F0.Y)*(F2.X-F0.X);
                const FVector2D D1 = Out[K1].UV-Out[0].UV, D2 = Out[K2].UV-Out[0].UV;
                for (int32 Ax=0;Ax<2;++Ax)
                {
                    const double U1 = Ax?D1.Y:D1.X, U2 = Ax?D2.Y:D2.X;
                    UVm[Ax][0] = (U1*(F2.Y-F0.Y)-U2*(F1.Y-F0.Y))/Det;
                    UVm[Ax][1] = (U2*(F1.X-F0.X)-U1*(F2.X-F0.X))/Det;
                    UVo[Ax] = (Ax?Out[0].UV.Y:Out[0].UV.X) - UVm[Ax][0]*F0.X - UVm[Ax][1]*F0.Y;
                }
            }
        }
        for (FVert& V : Out)
        {
            const FVector F = Frame(V);
            if (!Cuts(F) || Footprint(F.X,F.Y)) continue;
            const double Nat = Natural(F.X,F.Y);
            if (FMath::Abs(F.Z - Nat) > 150) continue;
            const double D = Design(F.X,F.Y,Nat);
            // Inside the ground patch the pavement sits flush on it: it used to stand 5 cm proud of the
            // terrain, which became a curb the car's wheels met at every driveway edge.
            const bool bFlush = InPatch(F.X,F.Y,0);
            if (!bFlush && Nat - D < 3) continue;
            V.P = To.InverseTransformPosition(HouseFrame.TransformPosition(FVector(F.X,F.Y,D + (bFlush ? 4.0 : (F.Z - Nat)))));
            ++Moved;
        }
        if (bVerify) continue;
        TArray<FVector> P, N; TArray<FVector2D> UV; TArray<FColor> C; TArray<FProcMeshTangent> Tg;
        for (const FVert& V : Out) { P.Add(V.P); N.Add(V.N); UV.Add(V.UV); C.Add(V.C); Tg.Add(V.T); }
        Mesh->CreateMeshSection(S,P,Tris,N,UV,C,Tg,Section->bEnableCollision);
        Mesh->MarkPackageDirty();
    }
    UE_LOG(LogTemp,Display,TEXT("Excavate: %d driveway triangles split, %d vertices lowered"),Split,Moved);

    // 3. The patch mesh: every cell outside the walls.
    TArray<FVector> V, N; TArray<int32> Tri; TArray<FVector2D> UV; TArray<FColor> C; TArray<FProcMeshTangent> Tg;
    for (int32 J=0;J<NY;++J) for (int32 I=0;I<NX;++I)
        {
        // 2 cm above the landscape inside, easing to flush at the patch border so no lip shows.
        const double Edge = FMath::Min(FMath::Min(Xs[I]-PatchX0,PatchX1-Xs[I]),FMath::Min(Ys[J]-PatchY0,PatchY1-Ys[J]));
        const double Lift = 0.3 - Under * Smooth(Edge / 400);
        V.Add(HouseFrame.TransformPosition(FVector(Xs[I],Ys[J],Z[J*NX+I] + Lift)));
    }
    N.Init(FVector::ZeroVector,V.Num());
    TArray<int32> ApronTri; TArray<FVector2D> AUV;
    for (int32 J=0;J+1<NY;++J) for (int32 I=0;I+1<NX;++I)
    {
        const double CX = (Xs[I]+Xs[I+1])*.5, CY = (Ys[J]+Ys[J+1])*.5;
        if (Footprint(CX,CY)) continue;
        const bool bApron = DriveMat && CX > WestFace && CX < WestFace + ApronLen && CY > PitY0 && CY < PitY1;
        const int32 A = J*NX+I, B = A+1, D = A+NX, E = D+1;
        for (const TArray<int32>& T : {TArray<int32>{A,D,B},TArray<int32>{B,D,E}})
        {
            FVector Face = FVector::CrossProduct(V[T[2]]-V[T[0]],V[T[1]]-V[T[0]]);
            const bool bFlip = Face.Z < 0;
            if (bFlip) Face = -Face;
            (bApron ? ApronTri : Tri).Append(bFlip ? TArray<int32>{T[0],T[2],T[1]} : T);
            for (int32 K : T) N[K] += Face;
        }
    }
    for (FVector& Vector : N) Vector = Vector.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
    for (int32 J=0;J<NY;++J) for (int32 I=0;I<NX;++I) { UV.Add(FVector2D(Xs[I]/400,Ys[J]/400)); AUV.Add(FVector2D(UVm[0][0]*Xs[I]+UVm[0][1]*Ys[J]+UVo[0],UVm[1][0]*Xs[I]+UVm[1][1]*Ys[J]+UVo[1])); }
    C.Init(FColor::White,V.Num()); Tg.Init(FProcMeshTangent(),V.Num());
    UE_LOG(LogTemp,Display,TEXT("Excavate: patch %dx%d vertices, %d triangles, deepest %.0f"),NX,NY,Tri.Num()/3,Deepest);

    if (!ObjPath.IsEmpty())
    {
        // Blender house coordinates, metres, for a look at the shape beside house.blend.
        FString Text;
        for (int32 J=0;J<NY;++J) for (int32 I=0;I<NX;++I)
            Text += FString::Printf(TEXT("v %.3f %.3f %.3f\n"),2.1336 - Xs[I]/100,Ys[J]/100 - 3.6576,Z[J*NX+I]/100);
        for (int32 K=0;K+2<Tri.Num();K+=3) Text += FString::Printf(TEXT("f %d %d %d\n"),Tri[K]+1,Tri[K+2]+1,Tri[K+1]+1);
        FFileHelper::SaveStringToFile(Text,*ObjPath);
    }
    if (bVerify) return 0;

    auto* Actor = World->SpawnActor<AActor>();
    Actor->SetActorLabel(TEXT("Ground patch 62 Alene Lane"));
    Actor->Tags.Add(TEXT("GroundPatch62"));
    auto* Mesh = NewObject<UProceduralMeshComponent>(Actor,TEXT("GroundPatch"));
    Actor->AddInstanceComponent(Mesh);
    Actor->SetRootComponent(Mesh);
    Mesh->bUseComplexAsSimpleCollision = true;
    Mesh->RegisterComponent();
    Mesh->CreateMeshSection(0,V,Tri,N,UV,C,Tg,true);
    if (ApronTri.Num()) { { TArray<FColor> AC; AC.Init(DriveColor,V.Num()); Mesh->CreateMeshSection(1,V,ApronTri,N,AUV,AC,Tg,true); } Mesh->SetMaterial(1,DriveMat); }
    Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenGoffstown/LocalGIS/GroundCover.GroundCover")));
    Mesh->SetCastShadow(true);

    // 4. The landscape under the patch goes down out of sight (and out of the way of walking).
    int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = MIN_int32, Y1 = MIN_int32;
    auto ToFrame = [&](int32 I,int32 J) { return HouseFrame.InverseTransformPosition(FVector((I-Center)*100.0,(J-Center)*100.0,0)); };
    for (int32 J=0;J<Side;++J) for (int32 I=0;I<Side;++I)
    { const FVector F = ToFrame(I,J); if (InPatch(F.X,F.Y,150)) { X0 = FMath::Min(X0,I); Y0 = FMath::Min(Y0,J); X1 = FMath::Max(X1,I); Y1 = FMath::Max(Y1,J); } }
    const int32 W = X1 - X0 + 1;
    TArray<uint16> Data; Data.SetNumUninitialized(W * (Y1 - Y0 + 1));
    FLandscapeEditDataInterface Edit(Info);
    Edit.GetHeightData(X0,Y0,X1,Y1,Data.GetData(),0);
    int32 Sunk = 0;
    for (int32 J=Y0;J<=Y1;++J) for (int32 I=X0;I<=X1;++I)
    {
        const FVector F = ToFrame(I,J);
        // Every neighbour of a sunk vertex lies inside the patch (a rotated 1 m cell reaches 141 cm), so the
        // sloping landscape triangles stay hidden under it and never open a ditch outside its edge.
        if (!InPatch(F.X,F.Y,150)) continue;
        double Target = Design(F.X,F.Y,Natural(F.X,F.Y)) - 200;
        if (F.X > EastFace - 150 && F.X < WestFace + 150 && F.Y > FrontFace - 150 && F.Y < RearFace + 150) Target = FMath::Min(Target,-450.0);
        Data[(J-Y0)*W + (I-X0)] = (uint16)FMath::Clamp(FMath::RoundToInt((Target + Base) * 128 / 100 + 32768),0,65535);
        ++Sunk;
    }
    Edit.SetHeightData(X0,Y0,X1,Y1,Data.GetData(),0,true);
    Edit.Flush();
    Land->RecreateCollisionComponents();
    UE_LOG(LogTemp,Display,TEXT("Excavate: %d landscape vertices sunk"),Sunk);
    return UEditorLoadingAndSavingUtils::SaveMap(World,TEXT("/Game/OpenGoffstown/LocalGIS/AleneTown")) ? 0 : 7;
}
