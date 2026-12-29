#include "IconCreator/SCrimeFactoryItemIcons.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Engine/Texture2D.h"
#include "PropertyEditorModule.h"
#include "IDetailsView.h"
#include "IDetailCustomization.h"
#include "DetailLayoutBuilder.h"
#include "DetailCategoryBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailPropertyRow.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Input/STextComboBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"

#define LOCTEXT_NAMESPACE "CrimeFactoryIcons"

namespace CrimeFactoryIcons
{
    class FIconPoseDetails : public IDetailCustomization
    {
    public:
        FIconPoseDetails(TSharedRef<SWidget> InPicker, TAttribute<EVisibility> InVisibility)
            : Picker(InPicker), Visibility(InVisibility)
        {
        }

        void CustomizeDetails(IDetailLayoutBuilder& Builder) override
        {
            auto Bone = Builder.GetProperty(GET_MEMBER_NAME_CHECKED(UCrimeFactoryIconSettings, PoseBone));
            Builder.HideProperty(Bone);
            auto& Category = Builder.EditCategory("Pose");
            Category.AddCustomRow(Bone->GetPropertyDisplayName())
                .Visibility(Visibility)
                .NameContent()[Bone->CreatePropertyNameWidget()]
                .ValueContent()[Picker];
            Category.AddProperty(GET_MEMBER_NAME_CHECKED(UCrimeFactoryIconSettings, BoneRotation))
                .Visibility(Visibility);
        }

    private:
        TSharedRef<SWidget> Picker;
        TAttribute<EVisibility> Visibility;
    };

    void SCrimeFactoryItemIcons::Open(const TArray<FAssetData>& Assets, bool Generate)
    {
        if (!Assets.Num())
        {
            return;
        }
        Combo->SetSelectedItem(Categories[0]);
        Sync.ExecuteIfBound(Assets);
        External = Assets;
        if (Generate)
        {
            SaveIcons(Assets);
        }
        else
        {
            Select(Assets[0]);
        }
    }

    SCrimeFactoryItemIcons::~SCrimeFactoryItemIcons()
    {
        FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
        if (SettingsSaveTime)
        {
            Settings->SaveConfig();
        }
    }

    void SCrimeFactoryItemIcons::Construct(const FArguments&)
    {
        if (Settings->Directory.Path.IsEmpty())
        {
            Settings->Directory.Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ItemIcons"));
        }
        for (auto Name : {TEXT("All items"), TEXT("Ranged weapons"), TEXT("Primary"), TEXT("Secondary"),
                          TEXT("Overkill"), TEXT("Melee"), TEXT("Attachments"), TEXT("Gadgets"), TEXT("Masks"),
                          TEXT("Charms"), TEXT("Spray paints"), TEXT("Throwables"), TEXT("Deployables"), TEXT("Tools"),
                          TEXT("Armour"), TEXT("Heisters"), TEXT("Gloves"), TEXT("Suits")})
        {
            Categories.Add(MakeShared<FString>(Name));
        }
        FAssetPickerConfig Picker;
        Picker.Filter = Filter(*Categories[0]);
        Picker.OnShouldFilterAsset = FOnShouldFilterAsset::CreateSPLambda(this, [this](const FAssetData& Asset) {
            if (WeaponGroup.IsEmpty())
            {
                return false;
            }
            // Slot data lives on loadouts. Keep unclassified mod weapons in the broader ranged list.
            const FString Path = Asset.PackagePath.ToString() + TEXT("/");
            const bool Overkill = Asset.GetTagValueRef<bool>("bIsOverkill") || Path.Contains(TEXT("/Overkill/")) ||
                                  Path.Contains(TEXT("/OVK/")) || Asset.AssetName.ToString().Contains(TEXT("_OVK_"));
            if (WeaponGroup == TEXT("Overkill"))
            {
                return !Overkill;
            }
            if (Overkill)
            {
                return true;
            }
            if (WeaponGroup == TEXT("Secondary"))
            {
                return !Path.Contains(TEXT("/Pistol/")) && !Path.Contains(TEXT("/Revolver/")) &&
                       !Path.Contains(TEXT("/Secondary/"));
            }
            for (const auto* Group : {TEXT("/Primary/"), TEXT("/AssaultRifle/"), TEXT("/LMG/"), TEXT("/Marksman/"),
                                      TEXT("/Shotgun/"), TEXT("/SMG/")})
            {
                if (Path.Contains(Group))
                {
                    return false;
                }
            }
            return true;
        });
        Picker.InitialAssetViewType = EAssetViewType::List;
        Picker.SelectionMode = ESelectionMode::Multi;
        Picker.bAddFilterUI = true;
        Picker.bFocusSearchBoxWhenOpened = false;
        Picker.GetCurrentSelectionDelegates.Add(&Selection);
        Picker.RefreshAssetViewDelegates.Add(&Refresh);
        Picker.SetFilterDelegates.Add(&SetFilter);
        Picker.SyncToAssetsDelegates.Add(&Sync);
        Picker.OnAssetSelected = FOnAssetSelected::CreateSP(this, &SCrimeFactoryItemIcons::Picked);
        auto Browser =
            FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get().CreateAssetPicker(Picker);
        FDetailsViewArgs Args;
        Args.bAllowSearch = true;
        Args.bHideSelectionTip = true;
        Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
        auto Details =
            FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
        Details->RegisterInstancedCustomPropertyLayout(
            UCrimeFactoryIconSettings::StaticClass(), FOnGetDetailCustomizationInstance::CreateLambda([this]() {
                return StaticCastSharedRef<IDetailCustomization>(MakeShared<FIconPoseDetails>(
                    BuildBonePicker(),
                    TAttribute<EVisibility>::CreateSP(this, &SCrimeFactoryItemIcons::PoseVisibility)));
            }));
        Details->SetObject(Settings);
        FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(this, &SCrimeFactoryItemIcons::SettingsChanged);
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Status = TEXT("Select an item to preview. Search by name or Path=/Game/...");
        auto ChangeCategory = [this](TSharedPtr<FString> Item, ESelectInfo::Type) {
            if (Item)
            {
                External.Reset();
                SetFilter.ExecuteIfBound(Filter(*Item));
                Refresh.ExecuteIfBound(true);
            }
        };

        auto GetPreviewMode = [this] {
            return Settings->View;
        };

        auto ChangePreviewMode = [this](ECrimeIconView Mode) {
            Settings->View = Mode;
            RequestPreviewUpdate();
        };

        auto PoseControlsVisibility = [this] {
            return CanPose() && Tool == EIconTool::Pose && Settings->View == ECrimeIconView::Interactive
                       ? EVisibility::Visible
                       : EVisibility::Collapsed;
        };

        auto AllBonesState = [this] {
            return Gizmo.bShowAllBones ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
        };

        auto ToggleAllBones = [this](ECheckBoxState State) {
            Gizmo.bShowAllBones = State == ECheckBoxState::Checked;
            Invalidate(EInvalidateWidgetReason::Paint);
        };

        auto ResetBone = [this] {
            Settings->BoneRotation = FRotator::ZeroRotator;
            RequestPreviewUpdate();
            return FReply::Handled();
        };

        auto ResetPose = [this] {
            Settings->ResetPose();
            RequestPreviewUpdate();
            return FReply::Handled();
        };

        auto SelectionStatus = [this] {
            return FText::FromString(
                FString::Printf(TEXT("%d selected    |    %s"), Selection.IsBound() ? Selected().Num() : 0, *Status));
        };

        // clang-format off
            ChildSlot
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [Toolbar()]
                + SVerticalBox::Slot().Padding(0,2)
                [
                    SNew(SSplitter)
                    + SSplitter::Slot().Value(.25f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()[BuildPanelHeader("ContentBrowser.TabIcon", LOCTEXT("Browser","Asset Browser"))]
                        + SVerticalBox::Slot().AutoHeight().Padding(4)
                        [
                            SAssignNew(Combo,STextComboBox).OptionsSource(&Categories).InitiallySelectedItem(Categories[0])
                            .OnSelectionChanged_Lambda(ChangeCategory)
                        ]
                        + SVerticalBox::Slot()[Browser]
                    ]
                    + SSplitter::Slot().Value(.47f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot()[BuildPanelHeader("Icons.Visibility", LOCTEXT("Preview","Preview"))]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4,0)
                            [
                                SNew(SSegmentedControl<ECrimeIconView>)
                                .Value_Lambda(GetPreviewMode)
                                .OnValueChanged_Lambda(ChangePreviewMode)
                                + SSegmentedControl<ECrimeIconView>::Slot(ECrimeIconView::Interactive).Text(LOCTEXT("Interactive","Interactive"))
                                + SSegmentedControl<ECrimeIconView>::Slot(ECrimeIconView::Final).Text(LOCTEXT("Final","Final"))
                                + SSegmentedControl<ECrimeIconView>::Slot(ECrimeIconView::Alpha).Text(LOCTEXT("Alpha","Alpha"))
                            ]
                        ]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(2,4)
                        [BuildToolStrip()]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                        [
                            SNew(SHorizontalBox).Visibility_Lambda(PoseControlsVisibility)
                            + SHorizontalBox::Slot().AutoWidth().Padding(3,1)
                            [
                                SNew(SBox).WidthOverride(130)[BuildBonePicker()]
                            ]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5,1)
                            [
                                SNew(SCheckBox).IsChecked_Lambda(AllBonesState)
                                .OnCheckStateChanged_Lambda(ToggleAllBones)
                                [SNew(STextBlock).Text(LOCTEXT("AllBones","All Bones"))]
                            ]
                            + SHorizontalBox::Slot().AutoWidth().Padding(3,1)
                            [SNew(SButton).Text(LOCTEXT("ResetJoint","Reset Bone")).OnClicked_Lambda(ResetBone)]
                            + SHorizontalBox::Slot().AutoWidth().Padding(3,1)
                            [SNew(SButton).Text(LOCTEXT("ResetPose","Reset Pose")).OnClicked_Lambda(ResetPose)]
                        ]
                        + SVerticalBox::Slot()
                        [
                            SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Recessed")).Padding(12)
                            [
                                SNew(SVerticalBox)
                                + SVerticalBox::Slot()
                                [
                                    SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                                    [SAssignNew(Image,SImage).Image(&Brush).Visibility(EVisibility::Collapsed)]
                                ]
                                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,8)
                                [SNew(STextBlock).Justification(ETextJustify::Center).Text(this,&SCrimeFactoryItemIcons::ToolHint)]
                            ]
                        ]
                    ]
                    + SSplitter::Slot().Value(.28f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()[BuildPanelHeader("Icons.Details", LOCTEXT("Details","Details"))]
                        + SVerticalBox::Slot()[Details]
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(8,4)
                [SNew(STextBlock).AutoWrapText(true).Text_Lambda(SelectionStatus)]
            ];
        // clang-format on
    }

    void SCrimeFactoryItemIcons::Picked(const FAssetData& Asset)
    {
        External.Reset();
        Select(Asset);
    }

    void SCrimeFactoryItemIcons::Preset(const FPreset& View)
    {
        Settings->HorizontalFOV = 22;
        if (&View == &HeisterView)
        {
            Settings->ApplyHeisterPreset();
        }
        else if (&View == &SprayView)
        {
            Settings->ApplySprayPreset();
        }
        else
        {
            Settings->Width = 256;
            Settings->Height = 128;
            Settings->ResetPose();
            Settings->Orbit = View.Orbit;
            Settings->ItemRotation = View.ItemRotation;
        }
        Settings->bOrthographic = false;
        Focus();
    }

    void SCrimeFactoryItemIcons::Focus()
    {
        Settings->Zoom = 1;
        Settings->TargetOffset = FVector::ZeroVector;
        Settings->bAutoFit = true;
        RequestPreviewUpdate();
    }

    void SCrimeFactoryItemIcons::Tick(const FGeometry&, double, float)
    {
        if (bPreviewDirty && bAssetLoaded)
        {
            bPreviewDirty = false;
            Render();
        }
        if (SettingsSaveTime && FPlatformTime::Seconds() >= SettingsSaveTime)
        {
            Settings->SaveConfig();
            SettingsSaveTime = 0;
        }
    }

    bool SCrimeFactoryItemIcons::SupportsKeyboardFocus() const
    {
        return true;
    }

    FReply SCrimeFactoryItemIcons::OnKeyDown(const FGeometry&, const FKeyEvent& InputEvent)
    {
        if (InputEvent.GetKey() != EKeys::F)
        {
            return FReply::Unhandled();
        }
        Focus();
        return FReply::Handled();
    }

    FReply SCrimeFactoryItemIcons::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& InputEvent)
    {
        const bool Left = InputEvent.GetEffectingButton() == EKeys::LeftMouseButton;
        if ((!Left && InputEvent.GetEffectingButton() != EKeys::RightMouseButton) || !bAssetLoaded ||
            Settings->View != ECrimeIconView::Interactive ||
            !Image->GetCachedGeometry().IsUnderLocation(InputEvent.GetScreenSpacePosition()))
        {
            return FReply::Unhandled();
        }
        DragHandle = {};
        DragTool = Left ? Tool : EIconTool::Pan;
        if (InputEvent.IsShiftDown())
        {
            DragTool = Left ? EIconTool::Rotate : EIconTool::Offset;
        }
        else if (Left)
        {
            DragHandle = Gizmo.Pick(Geometry.AbsoluteToLocal(InputEvent.GetScreenSpacePosition()));
            if (Tool == EIconTool::Pose && DragHandle.Axis < 0)
            {
                if (!DragHandle.Bone.IsNone())
                {
                    ChooseBone(DragHandle.Bone);
                    return FReply::Handled().SetUserFocus(AsShared());
                }
                DragTool = EIconTool::Orbit;
            }
        }
        bDragging = true;
        return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared());
    }

    void SCrimeFactoryItemIcons::OnMouseCaptureLost(const FCaptureLostEvent& Event)
    {
        bDragging = false;
        SCompoundWidget::OnMouseCaptureLost(Event);
    }

    FReply SCrimeFactoryItemIcons::OnMouseButtonUp(const FGeometry&, const FPointerEvent&)
    {
        bDragging = false;
        return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
    }

    FReply SCrimeFactoryItemIcons::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& InputEvent)
    {
        if (!HasMouseCapture())
        {
            if (bAssetLoaded && Settings->View == ECrimeIconView::Interactive && !Gizmo.Strokes.IsEmpty())
            {
                Gizmo.Hover = Gizmo.Pick(Geometry.AbsoluteToLocal(InputEvent.GetScreenSpacePosition()));
                Invalidate(EInvalidateWidgetReason::Paint);
            }
            return FReply::Unhandled();
        }
        if (bDragging)
        {
            DragActiveTool(InputEvent.GetCursorDelta());
        }
        return FReply::Handled();
    }

    void SCrimeFactoryItemIcons::DragPreview(FVector2D DragDelta, bool Left, bool Shift)
    {
        if (Left)
        {
            FRotator& Rotation = Shift ? Settings->ItemRotation : Settings->Orbit;
            Rotation += FRotator(-DragDelta.Y * .35, DragDelta.X * .35, 0);
        }
        else
        {
            const double PixelSize = Scene.WorldWidth / FMath::Max(1.f, Image->GetCachedGeometry().GetAbsoluteSize().X);
            Settings->TargetOffset += FVector(0, -DragDelta.X, DragDelta.Y) * (PixelSize * (Shift ? .25 : 1.0));
        }
        RequestPreviewUpdate();
    }

    FReply SCrimeFactoryItemIcons::OnMouseWheel(const FGeometry&, const FPointerEvent& InputEvent)
    {
        if (!bAssetLoaded || Settings->View != ECrimeIconView::Interactive ||
            !Image->GetCachedGeometry().IsUnderLocation(InputEvent.GetScreenSpacePosition()))
        {
            return FReply::Unhandled();
        }
        Settings->Zoom = FMath::Clamp(Settings->Zoom * FMath::Pow(1.1f, InputEvent.GetWheelDelta()), .05f, 20.f);
        RequestPreviewUpdate();
        return FReply::Handled();
    }

    void SCrimeFactoryItemIcons::SetTool(EIconTool NewTool)
    {
        Tool = NewTool;
        Gizmo.Hover = {};
        Gizmo.Strokes.Reset();
        if (Settings->View != ECrimeIconView::Interactive)
        {
            Settings->View = ECrimeIconView::Interactive;
            RequestPreviewUpdate();
        }
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    bool SCrimeFactoryItemIcons::CanPose() const
    {
        return bAssetLoaded && !Scene.Joints.IsEmpty();
    }

    EVisibility SCrimeFactoryItemIcons::PoseVisibility() const
    {
        return CanPose() ? EVisibility::Visible : EVisibility::Collapsed;
    }

    TSharedRef<SWidget> SCrimeFactoryItemIcons::BuildToolStrip()
    {
        auto Bar = SNew(SHorizontalBox);
        auto Add = [&](EIconTool Mode, FText Label) {
            Bar->AddSlot().AutoWidth().Padding(
                1, 0)[SNew(SCheckBox)
                          .Style(FAppStyle::Get(), "ToggleButtonCheckbox")
                          .Visibility_Lambda([this, Mode] {
                              return Mode == EIconTool::Pose ? PoseVisibility() : EVisibility::Visible;
                          })
                          .IsChecked_Lambda([this, Mode] {
                              return Tool == Mode && Settings->View == ECrimeIconView::Interactive
                                         ? ECheckBoxState::Checked
                                         : ECheckBoxState::Unchecked;
                          })
                          .OnCheckStateChanged_Lambda([this, Mode](ECheckBoxState State) {
                              SetTool(State == ECheckBoxState::Checked ? Mode : EIconTool::Orbit);
                          })[SNew(STextBlock).Text(Label).Margin(FMargin(8, 2))]];
        };
        Add(EIconTool::Rotate, LOCTEXT("RotTool", "Rotate"));
        Add(EIconTool::Offset, LOCTEXT("OffsetTool", "Target Offset"));
        Add(EIconTool::Light, LOCTEXT("KeyTool", "Key Light"));
        Add(EIconTool::Pose, LOCTEXT("PoseTool", "Pose"));
        return Bar;
    }

    TSharedRef<SWidget> SCrimeFactoryItemIcons::BuildBonePicker()
    {
        return SNew(SComboButton)
            .OnGetMenuContent(this, &SCrimeFactoryItemIcons::BuildBoneMenu)
            .ToolTipText(LOCTEXT("PickBone", "Select any bone, including overlapping joints"))
            .ButtonContent()[SNew(STextBlock).Text_Lambda([this] { return FText::FromName(Settings->PoseBone); })];
    }

    void SCrimeFactoryItemIcons::ChooseBone(FName Name)
    {
        Settings->SelectBone(Name);
        Gizmo.Hover = {};
        RequestPreviewUpdate();
    }

    TSharedRef<SWidget> SCrimeFactoryItemIcons::BuildBoneMenu()
    {
        FMenuBuilder Menu(true, nullptr);
        for (const auto& Joint : Scene.Joints)
        {
            Menu.AddMenuEntry(
                FText::FromName(Joint.Name), FText::GetEmpty(), FSlateIcon(),
                FUIAction(FExecuteAction::CreateSP(this, &SCrimeFactoryItemIcons::ChooseBone, Joint.Name)));
        }
        return Menu.MakeWidget();
    }

    FText SCrimeFactoryItemIcons::ToolHint() const
    {
        if (Tool == EIconTool::Pose)
        {
            if (!bAssetLoaded || Scene.Joints.IsEmpty())
            {
                return LOCTEXT("NoBones", "Select a heister or a standalone skeletal mesh to pose.");
            }
            return FText::Format(LOCTEXT("PoseHint", "{0}    •    Click a joint or bone, then drag a rotation ring"),
                                 FText::FromName(Gizmo.Hover.Bone.IsNone() ? Settings->PoseBone : Gizmo.Hover.Bone));
        }
        return LOCTEXT("Hint", "LMB orbit or active tool    •    RMB pan    •    Wheel zoom    •    F "
                               "focus\\nShift + LMB rotate item    •    Shift + RMB fine target offset");
    }

    int32 SCrimeFactoryItemIcons::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
                                          FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style,
                                          bool Enabled) const
    {
        const int32 TopLayer = SCompoundWidget::OnPaint(Args, Geometry, Clip, Out, Layer, Style, Enabled);
        if (!bAssetLoaded || Settings->View != ECrimeIconView::Interactive || !Image->GetVisibility().IsVisible())
        {
            return TopLayer;
        }
        const auto& Frame = Image->GetPaintSpaceGeometry();
        const auto Start = Geometry.AbsoluteToLocal(Frame.LocalToAbsolute(FVector2D::ZeroVector));
        const auto Size = Geometry.AbsoluteToLocal(Frame.LocalToAbsolute(Frame.GetLocalSize())) - Start;
        if (Size.X <= 0 || Size.Y <= 0)
        {
            return TopLayer;
        }
        Gizmo.Build(Tool, *Settings, Scene, Start, Size);
        if (Gizmo.Strokes.IsEmpty())
        {
            return TopLayer;
        }
        Out.PushClip(FSlateClippingZone(Frame));
        Gizmo.Paint(Geometry, Out, TopLayer + 1, bDragging ? DragHandle.Axis : -1);
        Out.PopClip();
        return TopLayer + 2;
    }

    void SCrimeFactoryItemIcons::DragActiveTool(FVector2D DragDelta)
    {
        const auto Axis = DragHandle.Axis;
        if (DragTool == EIconTool::Pan || DragTool == EIconTool::Orbit)
        {
            DragPreview(DragDelta, DragTool == EIconTool::Orbit, false);
            return;
        }
        if (DragTool == EIconTool::Offset)
        {
            if (Axis < 0)
            {
                DragPreview(DragDelta, false, true);
                return;
            }
            const FVector2D Direction = Axis == 0   ? FVector2D(-.707, .707)
                                        : Axis == 1 ? FVector2D(1, 0)
                                                    : FVector2D(0, -1);
            Settings->TargetOffset[Axis] += (DragDelta | Direction) * Scene.WorldWidth /
                                            FMath::Max(1.f, Image->GetCachedGeometry().GetAbsoluteSize().X);
        }
        else
        {
            FRotator& Value = DragTool == EIconTool::Pose    ? Settings->BoneRotation
                              : DragTool == EIconTool::Light ? Settings->KeyDirection
                                                             : Settings->ItemRotation;
            if (Axis >= 0)
            {
                const double Radians = (DragDelta | DragHandle.Tangent) / Gizmo.Radius;
                Value = (FQuat(FIconGizmo::AxisVector(Axis), Radians) * Value.Quaternion()).Rotator();
            }
            else
            {
                Value += FRotator(-DragDelta.Y * .35, DragDelta.X * .35, 0);
            }
        }
        RequestPreviewUpdate();
    }

    FARFilter SCrimeFactoryItemIcons::Filter(const FString& Category)
    {
        FARFilter Result;
        Result.bRecursiveClasses = true;
        WeaponGroup.Reset();
        if (Category == TEXT("Primary") || Category == TEXT("Secondary") || Category == TEXT("Overkill"))
        {
            WeaponGroup = Category;
            Result.ClassPaths.Add(FTopLevelAssetPath(TEXT("/Script/Starbreeze.SBZRangedWeaponData")));
            return Result;
        }
        auto Add = [&](const TCHAR* Group, const TCHAR* Path) {
            if (Category == TEXT("All items") || Category == Group)
            {
                Result.ClassPaths.Add(FTopLevelAssetPath(Path));
            }
        };
        Add(TEXT("Static meshes"), TEXT("/Script/Engine.StaticMesh"));
        Add(TEXT("Skeletal meshes"), TEXT("/Script/Engine.SkeletalMesh"));
        Add(TEXT("Blueprints"), TEXT("/Script/Engine.Blueprint"));
        Add(TEXT("Blueprints"), TEXT("/Script/Engine.BlueprintGeneratedClass"));
        Add(TEXT("Inventory"), TEXT("/Script/Starbreeze.SBZInventoryBaseData"));
        Add(TEXT("Ranged weapons"), TEXT("/Script/Starbreeze.SBZRangedWeaponData"));
        Add(TEXT("Melee"), TEXT("/Script/Starbreeze.SBZMeleeWeaponData"));
        Add(TEXT("Attachments"), TEXT("/Script/Starbreeze.SBZWeaponPartDataAsset"));
        Add(TEXT("Masks"), TEXT("/Script/Starbreeze.SBZMaskData"));
        Add(TEXT("Spray paints"), TEXT("/Script/Starbreeze.SBZSprayCanData"));
        Add(TEXT("Charms"), TEXT("/Script/Starbreeze.SBZWeaponCharmData"));
        Add(TEXT("Throwables"), TEXT("/Script/Starbreeze.SBZThrowableData"));
        Add(TEXT("Deployables"), TEXT("/Script/Starbreeze.SBZPlaceableData"));
        Add(TEXT("Tools"), TEXT("/Script/Starbreeze.SBZToolData"));
        Add(TEXT("Gadgets"), TEXT("/Script/Starbreeze.SBZEquippableGadgetData"));
        Add(TEXT("Animation props"), TEXT("/Script/Starbreeze.SBZAnimationSpawnedActorSettings"));
        Add(TEXT("Variation sets"), TEXT("/Script/Starbreeze.SBZVariationSetData"));
        Add(TEXT("Armour"), TEXT("/Script/Starbreeze.SBZArmorData"));
        Add(TEXT("Heisters"), TEXT("/Script/Starbreeze.SBZPlayerCharacterData"));
        Add(TEXT("Gloves"), TEXT("/Script/Starbreeze.SBZGloveData"));
        Add(TEXT("Suits"), TEXT("/Script/Starbreeze.SBZSuitBaseData"));
        Add(TEXT("Suits"), TEXT("/Script/Starbreeze.SBZSuitPresetData"));
        return Result;
    }

    void SCrimeFactoryItemIcons::RequestPreviewUpdate()
    {
        bPreviewDirty = true;
        SettingsSaveTime = FPlatformTime::Seconds() + 0.6;
    }

    void SCrimeFactoryItemIcons::Select(const FAssetData& Asset)
    {
        if (!Asset.IsValid())
        {
            return;
        }
        Current = Asset;
        bAssetLoaded = Scene.Load(Asset.GetAsset(), Status, Settings->bShowDefaultMask);
        Image->SetVisibility(EVisibility::Collapsed);
        bPreviewDirty = bAssetLoaded;
    }

    void SCrimeFactoryItemIcons::Render()
    {
        TArray<FColor> Pixels;
        if (!Scene.Capture(*Settings, Pixels, Status))
        {
            Image->SetVisibility(EVisibility::Collapsed);
            return;
        }
        if (!CanPose() && Tool == EIconTool::Pose)
        {
            Tool = EIconTool::Orbit;
        }
        const int32 W = Settings->Width, H = Settings->Height;
        const FVector Light = Settings->Orbit.UnrotateVector(-Settings->KeyDirection.Vector());
        for (int32 Y = 0; Y < H; ++Y)
        {
            for (int32 X = 0; X < W; ++X)
            {
                auto& P = Pixels[Y * W + X];
                if (Settings->View == ECrimeIconView::Alpha)
                {
                    P = FColor(P.A, P.A, P.A);
                    continue;
                }
                if (P.A < 255)
                {
                    const auto Background = Settings->bCheckerboard
                                                ? FLinearColor::FromSRGBColor(
                                                      ((X / 12 + Y / 12) % 2) ? FColor(53, 53, 53) : FColor(38, 38, 38))
                                                : Settings->Background;
                    P = FMath::Lerp(Background, FLinearColor::FromSRGBColor(P), P.A / 255.f).ToFColorSRGB();
                    P.A = 255;
                }
                if (Settings->View != ECrimeIconView::Interactive)
                {
                    continue;
                }
                if (Settings->bGrid && (X == W / 3 || X == 2 * W / 3 || Y == H / 3 || Y == 2 * H / 3))
                {
                    P = FColor(110, 110, 110);
                }
                if (Settings->bBounds)
                {
                    const FVector2D A = Scene.MinUV * FVector2D(W, H), B = Scene.MaxUV * FVector2D(W, H);
                    if (((FMath::Abs(X - A.X) < 0.6 || FMath::Abs(X - B.X) < 0.6) && Y >= A.Y && Y <= B.Y) ||
                        ((FMath::Abs(Y - A.Y) < 0.6 || FMath::Abs(Y - B.Y) < 0.6) && X >= A.X && X <= B.X))
                    {
                        P = FColor(70, 175, 245);
                    }
                }
                if (Settings->bLightGuide &&
                    FVector2D::Distance(FVector2D(X, Y), FVector2D(24 + 16 * Light.Y, 24 - 16 * Light.Z)) < 4)
                {
                    P = FColor::Yellow;
                }
            }
        }
        if (!Texture.IsValid() || Texture->GetSizeX() != W || Texture->GetSizeY() != H)
        {
            Texture.Reset(UTexture2D::CreateTransient(
                W, H, PF_B8G8R8A8, NAME_None,
                TConstArrayView64<uint8>(reinterpret_cast<uint8*>(Pixels.GetData()), Pixels.Num() * 4)));
            Texture->UpdateResource();
        }
        else
        {
            auto Buffer = MakeShared<TArray<FColor>, ESPMode::ThreadSafe>(MoveTemp(Pixels));
            auto Region = MakeShared<FUpdateTextureRegion2D, ESPMode::ThreadSafe>(0, 0, 0, 0, W, H);
            Texture->UpdateTextureRegions(0, 1, &Region.Get(), W * 4, 4, reinterpret_cast<uint8*>(Buffer->GetData()),
                                          [Buffer, Region](uint8*, const FUpdateTextureRegion2D*) {});
        }
        Brush.SetResourceObject(Texture.Get());
        Brush.ImageSize = FVector2D(W, H);
        Image->SetVisibility(EVisibility::Visible);
        Image->Invalidate(EInvalidateWidgetReason::Layout | EInvalidateWidgetReason::Paint);
        Status = FString::Printf(TEXT("%s    %d × %d"), *Current.AssetName.ToString(), W, H);
    }

    TArray<FAssetData> SCrimeFactoryItemIcons::Selected() const
    {
        return External.Num() ? External : Selection.Execute();
    }

    void SCrimeFactoryItemIcons::SaveIcons(const TArray<FAssetData>& Items)
    {
        if (!Items.Num())
        {
            Status = TEXT("Select one or more assets");
            return;
        }
        FString Report = Export(Scene, *Settings, Items);
        Select(Items[0]);
        if (bAssetLoaded)
        {
            Render();
        }
        bPreviewDirty = false;
        Status = Report;
    }

    TSharedRef<SWidget> SCrimeFactoryItemIcons::Toolbar()
    {
        FSlimHorizontalToolBarBuilder Bar(nullptr, FMultiBoxCustomization::None);
        Bar.SetStyle(&FAppStyle::Get(), "AssetEditorToolbar");
        Bar.SetLabelVisibility(EVisibility::Visible);
        auto Add = [&](FName Icon, FText Label, FText Tip, auto Execute, FCanExecuteAction Enabled = {}) {
            Bar.AddToolBarButton(FUIAction(FExecuteAction::CreateSPLambda(this, Execute), Enabled), NAME_None, Label,
                                 Tip, FSlateIcon(FAppStyle::GetAppStyleSetName(), Icon));
        };
        Add("Icons.Refresh", LOCTEXT("Refresh", "Refresh"),
            LOCTEXT("Reload", "Refresh the browser and reload the preview"), [this] {
                Refresh.ExecuteIfBound(true);
                Select(Current);
            });
        Bar.AddSeparator();
        Add(
            "Icons.Save", LOCTEXT("PNG", "Export PNG"),
            LOCTEXT("SaveIcon", "Save the current item as a transparent PNG"), [this] { SaveIcons({Current}); },
            FCanExecuteAction::CreateSPLambda(this, [this] { return bAssetLoaded; }));
        Add(
            "Icons.SaveModified", LOCTEXT("Batch", "Export Selected"),
            LOCTEXT("SaveSelection", "Export all selected items with the current settings"),
            [this] { SaveIcons(Selected()); },
            FCanExecuteAction::CreateSPLambda(this, [this] { return Selection.IsBound() && Selected().Num() > 0; }));
        Bar.AddSeparator();
        Add("Icons.SelectInViewport", LOCTEXT("Focus", "Focus"), LOCTEXT("Fit", "Fit the item to the frame (F)"),
            [this] { Focus(); });
        Add("StaticMeshEditor.ResetCamera", LOCTEXT("Reset", "Reset Camera"),
            LOCTEXT("ResetTip", "Restore the default camera and item orientation"), [this] {
                Settings->Orbit = GunView.Orbit;
                Settings->ItemRotation = FRotator::ZeroRotator;
                Settings->HorizontalFOV = 22;
                Settings->bOrthographic = false;
                Focus();
            });
        Bar.AddSeparator();
        Add("ClassIcon.SkeletalMesh", LOCTEXT("Weapon", "Weapon"),
            LOCTEXT("GunTip", "Apply the weapon angle and a 256 × 128 frame"), [this] { Preset(GunView); });
        Add("Icons.Star", LOCTEXT("Charm", "Charm"), LOCTEXT("CharmTip", "Apply the charm angle and a 256 × 128 frame"),
            [this] { Preset(CharmView); });
        Add("ClassIcon.StaticMesh", LOCTEXT("Mask", "Mask"),
            LOCTEXT("MaskTip", "Apply the mask angle and a 256 × 128 frame"), [this] { Preset(MaskView); });
        Add("ClassIcon.Character", LOCTEXT("Heister", "Heister"),
            LOCTEXT("HeisterTip", "Apply the 512 × 256 heister portrait, pose and lighting"),
            [this] { Preset(HeisterView); });
        Add("ClassIcon.SkeletalMesh", LOCTEXT("Suit", "Suit"),
            LOCTEXT("SuitTip", "Apply the suit angle and a 256 × 128 frame"), [this] { Preset(SuitView); });
        Add("ClassIcon.SkeletalMesh", LOCTEXT("Gloves", "Gloves"),
            LOCTEXT("GlovesTip", "Apply the gloves angle and a 256 × 128 frame"), [this] { Preset(GlovesView); });
        Add("ClassIcon.StaticMesh", LOCTEXT("Spray", "Spray"),
            LOCTEXT("SprayTip", "Frame a tilted spray can at 256 × 128"), [this] { Preset(SprayView); });
        Add("Icons.Layout", LOCTEXT("Square", "Square"), LOCTEXT("SquareTip", "Fit to a 512 × 512 frame"), [this] {
            Settings->Width = Settings->Height = 512;
            Focus();
        });
        return Bar.MakeWidget();
    }

    TSharedRef<SWidget> SCrimeFactoryItemIcons::BuildPanelHeader(FName Icon, FText Label)
    {
        return SNew(SBorder)
            .BorderImage(FAppStyle::GetBrush("Brushes.Panel"))
            .Padding(8, 5)
                [SNew(SHorizontalBox) +
                 SHorizontalBox::Slot().AutoWidth().VAlign(
                     VAlign_Center)[SNew(SImage).Image(FAppStyle::GetBrush(Icon)).DesiredSizeOverride(FVector2D(16))] +
                 SHorizontalBox::Slot()
                     .VAlign(VAlign_Center)
                     .Padding(6, 0)[SNew(STextBlock).Text(Label).Font(FAppStyle::GetFontStyle("NormalFontBold"))]];
    }

    void SCrimeFactoryItemIcons::SettingsChanged(UObject* Object, FPropertyChangedEvent& Event)
    {
        // Includes interactive child-property edits such as Orbit.Yaw. Tick coalesces
        // multiple changes into a single capture outside the property editor callback.
        if (Object != Settings)
        {
            return;
        }
        RequestPreviewUpdate();
        if (Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UCrimeFactoryIconSettings, bShowDefaultMask) &&
            Current.IsValid() && IsHeister(Current.GetAsset()))
        {
            Select(Current);
        }
    }
}
#undef LOCTEXT_NAMESPACE
