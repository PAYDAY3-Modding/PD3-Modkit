#include "IconCreator/IconGizmo.h"
namespace CrimeFactoryIcons
{
    FVector FIconGizmo::AxisVector(int32 I)
    {
        return I == 0 ? FVector::ForwardVector : I == 1 ? FVector::RightVector : FVector::UpVector;
    }

    FIconGizmo::FHit FIconGizmo::Pick(FVector2D P) const
    {
        FHit Result;
        double Best = 7;
        for (const auto& Stroke : Strokes)
        {
            if (Stroke.Axis == INDEX_NONE && Stroke.Bone.IsNone())
            {
                continue;
            }
            for (int32 I = 1; I < Stroke.Points.Num(); ++I)
            {
                const FVector2D A(Stroke.Points[I - 1]), Segment = FVector2D(Stroke.Points[I]) - A;
                const double Length = Segment.SizeSquared();
                if (Length < .001)
                {
                    continue;
                }
                const auto Closest = A + Segment * FMath::Clamp(((P - A) | Segment) / Length, 0., 1.);
                const bool Joint = !Stroke.Bone.IsNone() && Stroke.Points.Num() == 2;
                const double Distance = (P - Closest).Size() + (Joint ? -2. : Stroke.Axis == INDEX_NONE ? 1.5 : 0.);
                if (Distance < Best)
                {
                    Result = {Stroke.Bone, Stroke.Axis, Segment.GetSafeNormal()};
                    Best = Distance;
                }
            }
        }
        return Result;
    }

    void FIconGizmo::Build(EIconTool Tool, const UCrimeFactoryIconSettings& Settings, const FIconScene& Scene,
                           FVector2D Top, FVector2D Size)
    {
        Strokes.Reset();
        Pivot = Top + Size * .5;
        Radius = FMath::Clamp(FMath::Min(Size.X, Size.Y) * .17, 24., 76.);
        const FLinearColor Axes[] = {{1, .09f, .06f}, {.12f, .9f, .18f}, {.08f, .43f, 1}};
        const FLinearColor Gold(1, .6f, .055f);
        auto Line = [&](FVector2D A, FVector2D B, FLinearColor C, float W, FName Bone = NAME_None,
                        int32 Axis = INDEX_NONE) {
            Strokes.Add(FStroke{{FVector2f(A), FVector2f(B)}, C, W, Bone, Axis});
        };
        if (Tool == EIconTool::Pose)
        {
            bool Found = false;
            for (const auto& Joint : Scene.Joints)
            {
                if (!Joint.Visible)
                {
                    continue;
                }
                // Face rigs often fan out from a single pivot. Keep the head
                // handle clear until the user opts in to those controls.
                if (!bShowAllBones && Joint.Name != Settings.PoseBone && Joint.Name != "HeadEnd")
                {
                    int32 Ancestor = Joint.Parent;
                    while (Ancestor != INDEX_NONE && Scene.Joints[Ancestor].Name != "Head")
                    {
                        Ancestor = Scene.Joints[Ancestor].Parent;
                    }
                    if (Ancestor != INDEX_NONE)
                    {
                        continue;
                    }
                }
                const bool Selected = Joint.Name == Settings.PoseBone;
                const auto A = Top + Joint.UV * Size;
                if (Selected)
                {
                    Pivot = A;
                    Found = true;
                }
                const auto Color = Selected ? Gold : FLinearColor(.38f, .81f, 1, .86f);
                if (Scene.Joints.IsValidIndex(Joint.Parent))
                {
                    const auto& Parent = Scene.Joints[Joint.Parent];
                    const auto B = Top + Parent.UV * Size;
                    const auto Segment = A - B;
                    if (Parent.Visible && Segment.Size() > 5 && Segment.Size() < Size.Size() * 4)
                    {
                        // A bone's shaft belongs to the joint at its base.
                        const auto Side =
                            FVector2D(-Segment.Y, Segment.X).GetSafeNormal() * FMath::Min(5., Segment.Size() * .12);
                        const auto Neck = B + Segment * .22;
                        const auto Tint = Parent.Name == Settings.PoseBone ? Gold : FLinearColor(.25f, .73f, 1, .68f);
                        Strokes.Add(FStroke{
                            {FVector2f(B), FVector2f(Neck + Side), FVector2f(A), FVector2f(Neck - Side), FVector2f(B)},
                            Tint,
                            1.4f,
                            Parent.Name,
                            -1});
                    }
                }
                Line(A - FVector2D(1.5, 0), A + FVector2D(1.5, 0), Color, Selected ? 7 : 4, Joint.Name);
            }
            if (!Found || Pivot.X < Top.X || Pivot.X > Top.X + Size.X || Pivot.Y < Top.Y || Pivot.Y > Top.Y + Size.Y)
            {
                return;
            }
        }
        if (Tool == EIconTool::Offset)
        {
            for (int32 I = 0; I < 3; ++I)
            {
                const FVector2D Segment = I == 0 ? FVector2D(-.707, .707) : I == 1 ? FVector2D(1, 0) : FVector2D(0, -1);
                const auto End = Pivot + Segment * Radius;
                Line(Pivot, End, Axes[I], 3, NAME_None, I);
                for (double Sign : {-1., 1.})
                {
                    Line(End - Segment * 10 + FVector2D(-Segment.Y, Segment.X) * Sign * 5, End, Axes[I], 3, NAME_None,
                         I);
                }
            }
            return;
        }
        if (Tool != EIconTool::Rotate && Tool != EIconTool::Light && Tool != EIconTool::Pose)
        {
            return;
        }
        auto Project = [&](FVector V) {
            const auto Segment = Settings.Orbit.UnrotateVector(V);
            return Pivot + FVector2D(Segment.Y, -Segment.Z) * Radius;
        };
        if (Tool == EIconTool::Light)
        {
            Line(Pivot, Project(-Settings.KeyDirection.Vector()), Gold, 5);
        }
        for (int32 I = 0; I < 3; ++I)
        {
            FStroke Ring{{}, Axes[I], 2.4f, NAME_None, I};
            const auto U = AxisVector((I + 1) % 3), V = AxisVector((I + 2) % 3);
            for (int32 Step = 0; Step <= 64; ++Step)
            {
                const double T = UE_TWO_PI * Step / 64;
                auto Point = U * FMath::Cos(T) + V * FMath::Sin(T);
                if (Tool == EIconTool::Pose)
                {
                    Point = Scene.MeshRotation.RotateVector(Point);
                }
                Ring.Points.Add(FVector2f(Project(Point)));
            }
            Strokes.Add(MoveTemp(Ring));
        }
    }

    void FIconGizmo::Paint(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, int32 Active) const
    {
        for (const auto& Line : Strokes)
        {
            const bool Highlight = (Line.Axis >= 0 && Line.Axis == (Active >= 0 ? Active : Hover.Axis)) ||
                                   (!Line.Bone.IsNone() && Line.Bone == Hover.Bone);
            FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Line.Points, ESlateDrawEffect::None,
                                         FLinearColor(0, 0, 0, .72f), true, Line.Width + 2);
            FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), Line.Points,
                                         ESlateDrawEffect::None, Highlight ? FLinearColor(1, .85f, .17f) : Line.Color,
                                         true, Line.Width + (Highlight ? 1 : 0));
        }
    }
}
