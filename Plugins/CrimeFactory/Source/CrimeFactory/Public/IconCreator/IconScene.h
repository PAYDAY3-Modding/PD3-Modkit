#pragma once

#include "PreviewScene.h"
#include "IconCreator/CrimeFactoryIconSettings.h"
#include "AssetPalette/CrimeFactoryActorThumbnail.h"

class USpotLightComponent;

namespace CrimeFactoryIcons
{
    bool IsSprayCan(const UObject* Source);
    bool IsHeister(const UObject* Source);
    /** Assemble PD3 mesh parts, material overrides and custom primitive data. */
    bool Resolve(UObject* Source, TArray<FCrimeFactoryThumbnailMesh>& Out, FString& Error, bool Masked = false);

    FString Export(class FIconScene& Scene, const UCrimeFactoryIconSettings& Settings,
                   const TArray<FAssetData>& Assets);

    /** Reuses one preview world for interactive rendering and sequential PNG captures. */
    class FIconScene : public FPreviewScene
    {
    public:
        FIconScene();
        bool Load(UObject* Source, FString& Error, bool Masked = false);
        bool Capture(const UCrimeFactoryIconSettings& Settings, TArray<FColor>& Pixels, FString& Error);

        /** Projected bone used by both the pose overlay and hit testing. */
        struct FJoint
        {
            FName Name;
            int32 Parent;
            FVector2D UV;
            bool Visible;
        };
        TArray<FJoint> Joints;
        FQuat MeshRotation = FQuat::Identity;
        FVector2D MinUV, MaxUV;
        double WorldWidth = 1;

    private:
        USceneCaptureComponent2D* Camera;
        USpotLightComponent* PortraitKey;
        UDirectionalLightComponent *Fill, *Rim, *Edge;
        TArray<UMeshComponent*> Parts;
        TArray<FTransform> Rest;
        bool Spray = false;
        TOptional<FVector> Head;
        TMap<FName, FRotator> AppliedPose;
        void ProjectSkeleton(double Aspect, double Distance, FVector2D Origin);
        uint64 PoseFrame = MAX_uint64;
        FTransform HeadDelta = FTransform::Identity;
        void UpdatePose(const UCrimeFactoryIconSettings& Settings);
    };
}
