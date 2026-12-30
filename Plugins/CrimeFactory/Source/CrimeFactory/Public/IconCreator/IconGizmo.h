#pragma once

#include "IconCreator/IconScene.h"
#include "Rendering/DrawElements.h"

namespace CrimeFactoryIcons
{
    enum class EIconTool
    {
        Orbit,
        Pan,
        Rotate,
        Offset,
        Light,
        Pose
    };

    // All points are in the panel's local Slate units. Hit testing and drawing
    // share the same projected segments, independent of PNG resolution and DPI.
    struct FIconGizmo
    {
        struct FStroke
        {
            TArray<FVector2f> Points;
            FLinearColor Color;
            float Width;
            FName Bone;
            int32 Axis;
        };
        struct FHit
        {
            FName Bone;
            int32 Axis = INDEX_NONE;
            FVector2D Tangent = FVector2D::ZeroVector;
        };
        TArray<FStroke> Strokes;
        FHit Hover;
        bool bShowAllBones = false;
        FVector2D Pivot;
        double Radius = 58;

        static FVector AxisVector(int32 I);
        FHit Pick(FVector2D P) const;
        void Build(EIconTool Tool, const UCrimeFactoryIconSettings& Settings, const FIconScene& Scene, FVector2D Top,
                   FVector2D Size);
        void Paint(const FGeometry& G, FSlateWindowElementList& Out, int32 Layer, int32 Active) const;
    };
}
