#include "IconCreator/IconScene.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Components/SkyLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"

namespace CrimeFactoryIcons
{
    FIconScene::FIconScene() : FPreviewScene(ConstructionValues().SetEditor(true).SetCreatePhysicsScene(false))
    {
        Camera = NewObject<USceneCaptureComponent2D>();
        Camera->bCaptureEveryFrame = Camera->bCaptureOnMovement = false;
        Camera->CaptureSource = SCS_SceneColorHDR;
        Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        Camera->ShowFlags.SetAtmosphere(false);
        Camera->ShowFlags.SetFog(false);
        Camera->ShowFlags.SetMotionBlur(false);
        Camera->ShowFlags.SetAntiAliasing(false);
        Camera->ShowFlags.SetTemporalAA(false);
        Camera->bOverride_CustomNearClippingPlane = true;
        Camera->CustomNearClippingPlane = 0.01f;
        AddComponent(Camera, FTransform::Identity);
        PortraitKey = NewObject<USpotLightComponent>();
        PortraitKey->SetMobility(EComponentMobility::Movable);
        PortraitKey->SetIntensityUnits(ELightUnits::Candelas);
        PortraitKey->SetAttenuationRadius(500.f);
        PortraitKey->SetOuterConeAngle(13.f);
        PortraitKey->SetInnerConeAngle(6.f);
        PortraitKey->SetLightColor(FLinearColor::FromSRGBColor(FColor(255, 242, 233)));
        PortraitKey->SetIntensity(0);
        AddComponent(PortraitKey, FTransform::Identity);
        Fill = NewObject<UDirectionalLightComponent>();
        Rim = NewObject<UDirectionalLightComponent>();
        Edge = NewObject<UDirectionalLightComponent>();
        for (auto* Light : {Fill, Rim, Edge})
        {
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetCastShadows(false);
            AddComponent(Light, FTransform::Identity);
        }
    }

    bool FIconScene::Load(UObject* Source, FString& Error, bool Masked)
    {
        Camera->ClearShowOnlyComponents();
        for (auto* Part : Parts)
        {
            RemoveComponent(Part);
            Part->DestroyComponent();
        }
        Parts.Reset();
        Rest.Reset();
        TArray<FCrimeFactoryThumbnailMesh> Meshes;
        Head.Reset();
        AppliedPose.Reset();
        Joints.Reset();
        HeadDelta = FTransform::Identity;
        PoseFrame = MAX_uint64;
        if (!Resolve(Source, Meshes, Error, Masked) || Meshes.IsEmpty())
        {
            return false;
        }
        // Mirror finishes need an environment to reflect even with a transparent background.
        Spray = IsSprayCan(Source);
        if (Spray)
        {
            if (!SkyLight->Cubemap)
            {
                auto* Environment = LoadObject<UTextureCube>(
                    nullptr,
                    TEXT("/Engine/EditorMaterials/AssetViewer/EpicQuadPanorama_CC+EV1.EpicQuadPanorama_CC+EV1"));
                if (Environment)
                {
                    SkyLight->SourceType = SLS_SpecifiedCubemap;
                    SetSkyCubemap(Environment);
                    USkyLightComponent::UpdateSkyCaptureContents(GetWorld());
                }
            }
            SetSkyBrightness(.055f);
        }
        else if (SkyLight->Cubemap)
        {
            SetSkyBrightness(0.f);
        }
        if (IsHeister(Source))
        {
            auto* Body = Meshes[0].SkeletalMesh.Get();
            const auto& Ref = Body->GetRefSkeleton();
            int32 Index = Ref.FindBoneIndex("Head");
            FTransform Pose = FTransform::Identity;
            if (Index == INDEX_NONE)
            {
                const auto Box = Body->GetImportedBounds().GetBox();
                Head = FVector(0, 0, Box.Max.Z - 15);
            }
            else
            {
                for (; Index != INDEX_NONE; Index = Ref.GetParentIndex(Index))
                {
                    Pose *= Ref.GetRefBonePose()[Index];
                }
                Head = Pose.GetLocation();
            }
        }
        for (auto& Mesh : Meshes)
        {
            if ((!Mesh.StaticMesh || !Mesh.StaticMesh->GetRenderData()) &&
                (!Mesh.SkeletalMesh || !Mesh.SkeletalMesh->GetResourceForRendering()))
            {
                Error = TEXT("Mesh render data unavailable");
                return false;
            }
        }
        for (auto& Mesh : Meshes)
        {
            UMeshComponent* Part;
            if (Mesh.StaticMesh)
            {
                auto* SM = NewObject<UStaticMeshComponent>();
                SM->SetStaticMesh(Mesh.StaticMesh);
                Part = SM;
            }
            else if ((Head.IsSet() && Parts.Num() < 2) || Meshes.Num() == 1)
            {
                auto* Poseable = NewObject<UPoseableMeshComponent>();
                Poseable->SetSkinnedAssetAndUpdate(Mesh.SkeletalMesh);
                Part = Poseable;
            }
            else
            {
                auto* SK = NewObject<USkeletalMeshComponent>();
                SK->SetSkeletalMesh(Mesh.SkeletalMesh);
                SK->SetForceRefPose(true);
                Part = SK;
            }
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetMobility(EComponentMobility::Movable);
            for (int32 I = 0; I < Mesh.Materials.Num(); ++I)
            {
                if (Mesh.Materials[I])
                {
                    Part->SetMaterial(I, Mesh.Materials[I]);
                }
            }
            AddComponent(Part, Mesh.Transform);
            if (!Mesh.PrimitiveData.IsEmpty())
            {
                Part->SetCustomPrimitiveData(Mesh.PrimitiveData);
            }
            Camera->ShowOnlyComponent(Part);
            if (Head.IsSet())
            {
                Part->PrestreamTextures(10.f, true);
                TArray<UTexture*> Textures;
                Part->GetUsedTextures(Textures, EMaterialQualityLevel::Num);
                for (auto* T : Textures)
                {
                    if (T)
                    {
                        T->WaitForStreaming();
                    }
                }
            }
            Parts.Add(Part);
            Rest.Add(Mesh.Transform);
        }
        return true;
    }

    void FIconScene::UpdatePose(const UCrimeFactoryIconSettings& Settings)
    {
        if (!Cast<UPoseableMeshComponent>(Parts[0]))
        {
            return;
        }
        TMap<FName, FRotator> Pose = Settings.OtherRotations;
        if (!Settings.PoseBone.IsNone() && !Settings.BoneRotation.IsNearlyZero())
        {
            Pose.Add(Settings.PoseBone, Settings.BoneRotation);
        }
        if (AppliedPose.OrderIndependentCompareEqual(Pose))
        {
            return;
        }
        AppliedPose = MoveTemp(Pose);
        HeadDelta = FTransform::Identity;
        for (auto* Part : Parts)
        {
            auto* Mesh = Cast<UPoseableMeshComponent>(Part);
            if (!Mesh)
            {
                continue;
            }
            const auto& Ref = Mesh->GetSkinnedAsset()->GetRefSkeleton();
            // Start from reference every time so edits never accumulate drift.
            // Conjugate mesh-space rotations into the posed parent's local space.
            auto& Local = Mesh->BoneSpaceTransforms;
            Local = Ref.GetRefBonePose();
            TArray<FTransform> Posed;
            Posed.Reserve(Local.Num());
            for (int32 I = 0; I < Local.Num(); ++I)
            {
                const int32 Parent = Ref.GetParentIndex(I);
                const FTransform ParentPose = Parent == INDEX_NONE ? FTransform::Identity : Posed[Parent];
                if (auto* Rotation = AppliedPose.Find(Ref.GetBoneName(I)))
                {
                    const auto Q = ParentPose.GetRotation();
                    Local[I].SetRotation(
                        (Q.Inverse() * Rotation->Quaternion() * Q * Local[I].GetRotation()).GetNormalized());
                }
                Posed.Add(Local[I] * ParentPose);
            }
            if (Head.IsSet() && Mesh == Parts[0])
            {
                const int32 Index = Ref.FindBoneIndex("Head");
                if (Index != INDEX_NONE)
                {
                    FTransform Base = FTransform::Identity;
                    for (int32 I = Index; I != INDEX_NONE; I = Ref.GetParentIndex(I))
                    {
                        Base *= Ref.GetRefBonePose()[I];
                    }
                    HeadDelta = Base.Inverse() * Posed[Index];
                }
            }
            Mesh->MarkRefreshTransformDirty();
            Mesh->RefreshBoneTransforms();
            if (PoseFrame == GFrameCounter)
            {
                Mesh->MarkRenderStateDirty();
            }
        }
        PoseFrame = GFrameCounter;
    }

    void FIconScene::ProjectSkeleton(double Aspect, double Distance, FVector2D Origin)
    {
        Joints.Reset();
        auto* Mesh = Cast<UPoseableMeshComponent>(Parts[0]);
        if (!Mesh)
        {
            return;
        }
        const auto& Ref = Mesh->GetSkinnedAsset()->GetRefSkeleton();
        const auto& Bones = Mesh->GetComponentSpaceTransforms();
        MeshRotation = Mesh->GetComponentQuat();
        const auto ToView = Mesh->GetComponentTransform().GetRelativeTransform(Camera->GetComponentTransform());
        for (int32 I = 0; I < FMath::Min(Ref.GetNum(), Bones.Num()); ++I)
        {
            const FVector P = ToView.TransformPosition(Bones[I].GetLocation());
            const bool Ortho = Camera->ProjectionType == ECameraProjectionMode::Orthographic;
            const double Span = WorldWidth * (Ortho ? 1.0 : FMath::Max(.01, P.X) / Distance);
            Joints.Add({Ref.GetBoneName(I), Ref.GetParentIndex(I), Origin + FVector2D(P.Y, -P.Z * Aspect) / Span,
                        Ortho || P.X > .01});
        }
    }

    bool FIconScene::Capture(const UCrimeFactoryIconSettings& Settings, TArray<FColor>& Pixels, FString& Error)
    {
        Error = TEXT("Invalid dimensions or empty scene");
        if (Parts.IsEmpty() || Settings.Width < 16 || Settings.Height < 16 || Settings.Width > 2048 ||
            Settings.Height > 2048)
        {
            return false;
        }
        const int32 Scale = Settings.bSupersample ? 2 : 1;
        const int32 W = Settings.Width * Scale, H = Settings.Height * Scale;
        const double Aspect = double(W) / H;
        const FQuat View = Settings.Orbit.Quaternion();
        UpdatePose(Settings);
        TArray<FVector> Points;
        FBox Box(ForceInit);
        for (int32 I = 0; I < Parts.Num(); ++I)
        {
            // The resolver emits the head, suit, then head-mounted mask parts.
            FTransform Pose = Rest[I];
            if (Head.IsSet() && I >= 2)
            {
                Pose = Pose.GetRelativeTransform(Rest[0]) * HeadDelta * Rest[0];
            }
            Pose *= FTransform(Settings.ItemRotation);
            Parts[I]->SetWorldTransform(Pose);
            const auto* Skinned = Cast<USkinnedMeshComponent>(Parts[I]);
            const auto Bounds = Skinned ? CastChecked<USkeletalMesh>(Skinned->GetSkinnedAsset())->GetImportedBounds()
                                        : Parts[I]->CalcBounds(FTransform::Identity);
            for (int32 J = 0; J < 8; ++J)
            {
                FVector Corner(J & 1 ? 1 : -1, J & 2 ? 1 : -1, J & 4 ? 1 : -1);
                FVector P = View.UnrotateVector(Pose.TransformPosition(Bounds.Origin + Bounds.BoxExtent * Corner));
                Points.Add(P);
                Box += P;
            }
        }
        const bool Portrait = Head.IsSet() && Settings.bHeisterPortrait && Settings.bAutoFit;
        if (Portrait)
        {
            // Frame the face and shoulders in camera space, independent of arm span.
            const FVector Aim =
                View.UnrotateVector(Parts[0]->GetComponentTransform().TransformPosition(Head.GetValue())) -
                FVector(0, .55, .35);
            const double HalfHeight = FMath::Max(18.6, 16.0 / Aspect);
            Points = {Aim - FVector(0, 0, HalfHeight), Aim + FVector(0, 0, HalfHeight)};
            Box = FBox(Points);
        }
        const FVector Center = Box.GetCenter();
        const double Tan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Settings.HorizontalFOV, 2.f, 150.f) * 0.5));
        const double Margin = 1.0 - 2.0 * FMath::Clamp(Settings.Padding, 0.f, 0.45f);
        double Fit = 0, Half = 0;
        for (FVector& P : Points)
        {
            P -= Center;
            const double Radius = FMath::Max(FMath::Abs(P.Y), Aspect * FMath::Abs(P.Z)) / Margin;
            Half = FMath::Max(Half, Radius);
            Fit = FMath::Max(Fit, FMath::Max(0.1, Radius / Tan) - P.X);
        }
        if (Half <= 0)
        {
            return false;
        }
        const double Zoom = FMath::Max(0.05f, Settings.Zoom);
        const double Distance = Settings.bAutoFit ? (Settings.bOrthographic ? Box.GetExtent().X + Half * 2 : Fit)
                                                  : Settings.Distance / Zoom;
        const double Width = Settings.bAutoFit ? Half * 2 : Settings.OrthoWidth / Zoom;
        WorldWidth = Settings.bOrthographic ? Width : Distance * Tan * 2;
        Camera->ProjectionType =
            Settings.bOrthographic ? ECameraProjectionMode::Orthographic : ECameraProjectionMode::Perspective;
        Camera->OrthoWidth = Width;
        Camera->FOVAngle = FMath::Clamp(Settings.HorizontalFOV, 2.f, 150.f);
        Camera->SetWorldLocationAndRotation(
            View.RotateVector(Center +
                              (Settings.bAutoFit ? FVector(Settings.TargetOffset.X, 0, 0) : Settings.TargetOffset) -
                              FVector(Distance, 0, 0)),
            View);
        FVector2D Origin(.5, .5);
        MinUV = FVector2D(FLT_MAX);
        MaxUV = FVector2D(-FLT_MAX);
        for (FVector P : Points)
        {
            if (!Settings.bAutoFit)
            {
                P -= Settings.TargetOffset;
            }
            double Span = Settings.bOrthographic ? Width : 2 * Tan * FMath::Max(0.01, Distance + P.X);
            FVector2D UV(0.5 + P.Y / Span, 0.5 - Aspect * P.Z / Span);
            MinUV = FVector2D(FMath::Min(MinUV.X, UV.X), FMath::Min(MinUV.Y, UV.Y));
            MaxUV = FVector2D(FMath::Max(MaxUV.X, UV.X), FMath::Max(MaxUV.Y, UV.Y));
        }
        if (Head.IsSet())
        {
            for (auto* Material : Parts[0]->GetMaterials())
            {
                auto* Skin = Cast<UMaterialInstanceDynamic>(Material);
                float Current;
                if (Skin && Skin->GetScalarParameterValue(FMaterialParameterInfo("SkinRoughness"), Current) &&
                    Current != Settings.SkinRoughness)
                {
                    Skin->SetScalarParameterValue("SkinRoughness", Settings.SkinRoughness);
                }
            }
        }
        SetLightDirection(Settings.KeyDirection);
        // Keep a broad key for full items. For portraits aim a one-metre
        // studio spot just above the head joint, with feathering at the collar.
        SetLightBrightness(Portrait ? 0.f : Settings.Key);
        PortraitKey->SetIntensity(Portrait ? Settings.Key : 0.f);
        if (Portrait)
        {
            const FVector Face =
                Parts[0]->GetComponentTransform().TransformPosition(Head.GetValue() + FVector(5, 0, 5));
            PortraitKey->SetWorldLocationAndRotation(Face - Settings.KeyDirection.Vector() * 100.,
                                                     Settings.KeyDirection);
        }
        Edge->SetIntensity(Head.IsSet() ? Settings.Rim * .8f : 0.f);
        Edge->SetWorldRotation(View * FRotator(-19, -152, 0).Quaternion());
        Fill->SetIntensity(Settings.Fill);
        Rim->SetIntensity(Settings.Rim);
        // Keep the studio lights aligned with the can when the camera rolls.
        DirectionalLight->SetLightSourceSoftAngle(Spray ? 18.f : 0.f);
        Rim->SetLightSourceSoftAngle(Spray ? 5.f : 0.f);
        if (Spray)
        {
            Fill->SetWorldRotation(FRotator(-52, Settings.Orbit.Yaw - 18, 0));
            Rim->SetWorldRotation(FRotator(-Settings.Orbit.Pitch, Settings.Orbit.Yaw - 116, 0));
        }
        else
        {
            Fill->SetWorldRotation(View * FRotator(15, 45, 0).Quaternion());
            Rim->SetWorldRotation(View * (Head.IsSet() ? FRotator(-19, 155, 0) : FRotator(-35, 155, 0)).Quaternion());
        }
        if (!Camera->TextureTarget)
        {
            Camera->TextureTarget = NewObject<UTextureRenderTarget2D>(Camera);
            Camera->TextureTarget->ClearColor = FLinearColor(0, 0, 0, 1);
            Camera->TextureTarget->InitCustomFormat(W, H, PF_FloatRGBA, true);
        }
        auto* Target = Camera->TextureTarget.Get();
        if (Target->SizeX != W || Target->SizeY != H)
        {
            Target->ResizeTarget(W, H);
        }

        GetWorld()->SendAllEndOfFrameUpdates();
        Camera->CaptureScene();
        TArray<FFloat16Color> Raw;
        FReadSurfaceDataFlags Flags(RCM_MinMax);
        // ResizeTarget queues its resource update. The default readback rectangle
        // queries the previous render-thread size before that update can execute.
        // Queue the exact new extent behind the resize and capture instead.
        const FIntRect ReadRect(0, 0, W, H);
        Error = TEXT("Capture readback failed");
        if (!Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Raw, Flags, ReadRect) ||
            Raw.Num() != W * H)
        {
            return false;
        }

        // Cooked bounds may include invisible rig geometry. Re-render the visible silhouette
        // at full resolution, keeping the perspective and manual pan/zoom intact.
        if (Settings.bAutoFit)
        {
            FIntRect Rect(W, H, 0, 0);
            for (int32 I = 0; I < Raw.Num(); ++I)
            {
                if (float(Raw[I].A) >= .98f)
                {
                    continue;
                }
                Rect.Min.X = FMath::Min(Rect.Min.X, I % W);
                Rect.Min.Y = FMath::Min(Rect.Min.Y, I / W);
                Rect.Max.X = FMath::Max(Rect.Max.X, I % W + 1);
                Rect.Max.Y = FMath::Max(Rect.Max.Y, I / W + 1);
            }
            const double Fraction = FMath::Max(double(Rect.Width()) / W, double(Rect.Height()) / H);
            const bool Refine = !Portrait && Fraction > 0 && Fraction < Margin * .96 && Rect.Min.X > 0 &&
                                Rect.Min.Y > 0 && Rect.Max.X < W && Rect.Max.Y < H;
            if (Fraction > 0 && (Refine || !Settings.TargetOffset.IsNearlyZero() || Zoom != 1))
            {
                const double Factor = Zoom * (Refine ? FMath::Min(16.0, Margin / Fraction) : 1.0);
                const double X =
                    (Refine ? (Rect.Min.X + Rect.Max.X) / double(W) - 1 : 0) + 2 * Settings.TargetOffset.Y / WorldWidth;
                const double Y = (Refine ? 1 - (Rect.Min.Y + Rect.Max.Y) / double(H) : 0) +
                                 2 * Settings.TargetOffset.Z * Aspect / WorldWidth;
                FMatrix Projection =
                    Settings.bOrthographic
                        ? FMatrix(FReversedZOrthoMatrix(Width / 2, Width / (2 * Aspect), 1.0 / WORLD_MAX, 0))
                        : FMatrix(FReversedZPerspectiveMatrix(FMath::Atan(Tan), W, H, 0.01));
                const int32 Offset = Settings.bOrthographic ? 3 : 2;
                Projection.M[0][0] *= Factor;
                Projection.M[1][1] *= Factor;
                Projection.M[Offset][0] = -X * Factor;
                Projection.M[Offset][1] = -Y * Factor;
                Camera->CustomProjectionMatrix = Projection;
                Camera->bUseCustomProjectionMatrix = true;
                Camera->CaptureScene();
                Camera->bUseCustomProjectionMatrix = false;
                if (!Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Raw, Flags, ReadRect) ||
                    Raw.Num() != W * H)
                {
                    return false;
                }
                MinUV = FVector2D(.5 - .5 * Factor * Rect.Width() / W, .5 - .5 * Factor * Rect.Height() / H);
                MaxUV = FVector2D(1, 1) - MinUV;
                Origin += FVector2D(-X, Y) * (.5 * Factor);
                WorldWidth /= Factor;
            }
        }

        ProjectSkeleton(Aspect, Distance, Origin);
        // Average premultiplied samples before converting to straight sRGB.
        Pixels.SetNumUninitialized(Settings.Width * Settings.Height);
        const float Gain = FMath::Exp2(Settings.ExposureEV);
        bool Visible = false;
        for (int32 Y = 0; Y < Settings.Height; ++Y)
        {
            for (int32 X = 0; X < Settings.Width; ++X)
            {
                FLinearColor C(0, 0, 0, 0);
                for (int32 V = 0; V < Scale; ++V)
                {
                    for (int32 U = 0; U < Scale; ++U)
                    {
                        const auto& Sample = Raw[(Y * Scale + V) * W + X * Scale + U];
                        C += FLinearColor(Sample.R, Sample.G, Sample.B, 1.f - float(Sample.A));
                    }
                }
                auto& Result = Pixels[Y * Settings.Width + X];
                Result = FColor::Transparent;
                if (C.A > 0.001f)
                {
                    float Alpha = C.A / (Scale * Scale);
                    C *= Gain / C.A;
                    C.A = Alpha;
                    Result = C.ToFColorSRGB();
                    Visible |= Result.A > 0;
                }
            }
        }
        Error = Visible ? FString() : TEXT("Empty capture. Check framing and mesh visibility.");
        return Visible;
    }
}
