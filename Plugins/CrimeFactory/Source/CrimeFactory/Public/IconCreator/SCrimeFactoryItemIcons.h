#pragma once

#include "IconCreator/IconGizmo.h"
#include "IContentBrowserSingleton.h"
#include "Widgets/SCompoundWidget.h"

class SImage;
class STextComboBox;

namespace CrimeFactoryIcons
{
    /** Owns the asset picker, interactive preview and export controls for one icon editor tab. */
    class SCrimeFactoryItemIcons : public SCompoundWidget
    {
    public:
        SLATE_BEGIN_ARGS(SCrimeFactoryItemIcons)
        {
        }
        SLATE_END_ARGS()

        /** Preview the Content Browser selection and optionally export it immediately. */
        void Open(const TArray<FAssetData>& Assets, bool Generate);
        virtual ~SCrimeFactoryItemIcons() override;
        void Construct(const FArguments&);
        virtual void Tick(const FGeometry&, double, float) override;
        virtual bool SupportsKeyboardFocus() const override;
        virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& InputEvent) override;
        virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& InputEvent) override;
        virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
        virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override;
        virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& InputEvent) override;
        virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& InputEvent) override;

    private:
        void Picked(const FAssetData& Asset);
        void Preset(const FPreset& View);
        void Focus();
        void DragPreview(FVector2D DragDelta, bool Left, bool Shift);
        void SetTool(EIconTool NewTool);
        bool CanPose() const;
        EVisibility PoseVisibility() const;
        TSharedRef<SWidget> BuildToolStrip();
        TSharedRef<SWidget> BuildBonePicker();
        void ChooseBone(FName Name);
        TSharedRef<SWidget> BuildBoneMenu();
        FText ToolHint() const;
        virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
                              FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style,
                              bool Enabled) const override;
        void DragActiveTool(FVector2D DragDelta);
        FARFilter Filter(const FString& Category);
        /** Coalesce property edits into a single capture on the next Slate tick. */
        void RequestPreviewUpdate();
        void Select(const FAssetData& Asset);
        void Render();
        TArray<FAssetData> Selected() const;
        void SaveIcons(const TArray<FAssetData>& Items);
        TSharedRef<SWidget> Toolbar();
        TSharedRef<SWidget> BuildPanelHeader(FName Icon, FText Label);
        void SettingsChanged(UObject* Object, FPropertyChangedEvent& Event);

        FIconScene Scene;
        UCrimeFactoryIconSettings* Settings = GetMutableDefault<UCrimeFactoryIconSettings>();
        FSlateBrush Brush;
        TStrongObjectPtr<UTexture2D> Texture;
        FGetCurrentSelectionDelegate Selection;
        FRefreshAssetViewDelegate Refresh;
        FSetARFilterDelegate SetFilter;
        FSyncToAssetsDelegate Sync;
        TArray<TSharedPtr<FString>> Categories;
        TArray<FAssetData> External;
        TSharedPtr<SImage> Image;
        TSharedPtr<STextComboBox> Combo;
        FAssetData Current;
        FString Status;
        FString WeaponGroup;
        bool bPreviewDirty = false;
        bool bAssetLoaded = false;
        double SettingsSaveTime = 0;

        EIconTool Tool = EIconTool::Orbit;
        mutable FIconGizmo Gizmo;
        FIconGizmo::FHit DragHandle;
        EIconTool DragTool = EIconTool::Orbit;
        bool bDragging = false;
    };
}
