#pragma once

#include "CoreMinimal.h"
#include "CrimeFactoryIconSettings.generated.h"

UENUM()
enum class ECrimeIconView : uint8
{
    Interactive,
    Final,
    Alpha
};

namespace CrimeFactoryIcons
{
    struct FPreset
    {
        FRotator Orbit;
        FRotator ItemRotation;
    };

    // The authored mask and charm face up, with opposite local up axes.
    inline const FPreset GunView{{-9, 63, 0}, FRotator::ZeroRotator};
    inline const FPreset MaskView{{-4, 60, 0}, {180, -5, -90}};
    inline const FPreset SuitView{GunView.Orbit, {0, -90, 0}};
    inline const FPreset GlovesView{{0, 100, 0}, GunView.ItemRotation};
    inline const FPreset HeisterView{{2, 73, 0}, FRotator::ZeroRotator};
    inline const FPreset SprayView{{-9, -27, 30}, FRotator::ZeroRotator};
    inline const FPreset CharmView{{-4, 135, 0}, {0, 0, -90}};
}

/** Per-user capture settings shared by the preview and batch exporter. */
UCLASS(Config = EditorPerProjectUserSettings)
class UCrimeFactoryIconSettings : public UObject
{
    GENERATED_BODY()
public:
    /** Keep edits on other bones when switching the active rotation in Details. */
    void SelectBone(FName Name);
    void ResetPose();
    void ApplySprayPreset();
    void ApplyHeisterPreset();

    UPROPERTY(EditAnywhere, Config, Category = "Preview")
    ECrimeIconView View = ECrimeIconView::Interactive;
    UPROPERTY(EditAnywhere, Config, Category = "Preview")
    bool bCheckerboard = true;
    UPROPERTY(EditAnywhere, Config, Category = "Preview")
    FLinearColor Background = FLinearColor(0.025f, 0.025f, 0.025f);
    UPROPERTY(EditAnywhere, Config, Category = "Preview")
    bool bGrid = false;
    UPROPERTY(EditAnywhere, Config, Category = "Preview")
    bool bBounds = false;
    UPROPERTY(EditAnywhere, Config, Category = "Preview")
    bool bLightGuide = false;

    UPROPERTY(EditAnywhere, Config, Category = "Heisters", meta = (DisplayName = "Show Default Mask"))
    bool bShowDefaultMask = false;
    UPROPERTY(EditAnywhere, Config, Category = "Heisters", meta = (DisplayName = "Portrait Framing"))
    bool bHeisterPortrait = true;
    UPROPERTY(
        EditAnywhere, Config, Category = "Heisters",
        meta =
            (ClampMin = "0", ClampMax = "1",
             ToolTip = "Baseline skin roughness. Higher values soften highlights while preserving texture variation."))
    float SkinRoughness = 0.62f;

    UPROPERTY(VisibleAnywhere, Config, Category = "Pose", meta = (ToolTip = "Select a joint in Pose mode."))
    FName PoseBone = "Head";
    UPROPERTY(EditAnywhere, Config, Category = "Pose",
              meta = (ToolTip = "Rotation from the reference pose in mesh space. Set all angles to zero to reset."))
    FRotator BoneRotation = FRotator::ZeroRotator;

    UPROPERTY(Config)
    TMap<FName, FRotator> OtherRotations;

    UPROPERTY(EditAnywhere, Config, Category = "Camera")
    bool bAutoFit = true;
    UPROPERTY(EditAnywhere, Config, Category = "Camera")
    bool bOrthographic = false;
    UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "2", ClampMax = "150"))
    float HorizontalFOV = 22;
    UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "0.01", ClampMax = "1000000"))
    float Distance = 200;
    UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "0.01", ClampMax = "1000000"))
    float OrthoWidth = 120;
    UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "0", ClampMax = "0.45"))
    float Padding = 0.06f;
    UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "0.05", ClampMax = "20"))
    float Zoom = 1;
    UPROPERTY(EditAnywhere, Config, Category = "Camera")
    FRotator Orbit = CrimeFactoryIcons::GunView.Orbit;
    UPROPERTY(EditAnywhere, Config, Category = "Camera")
    FRotator ItemRotation = FRotator::ZeroRotator;
    UPROPERTY(EditAnywhere, Config, Category = "Camera")
    FVector TargetOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Config, Category = "Lighting")
    FRotator KeyDirection = FRotator(-48, 35, 0);
    UPROPERTY(EditAnywhere, Config, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "50"))
    float Key = 5;
    UPROPERTY(EditAnywhere, Config, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "50"))
    float Fill = 1.5f;
    UPROPERTY(EditAnywhere, Config, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "50"))
    float Rim = 4;
    UPROPERTY(EditAnywhere, Config, Category = "Lighting", meta = (ClampMin = "-8", ClampMax = "8"))
    float ExposureEV = 0;

    UPROPERTY(EditAnywhere, Config, Category = "Output", meta = (ClampMin = "16", ClampMax = "2048"))
    int32 Width = 512;
    UPROPERTY(EditAnywhere, Config, Category = "Output", meta = (ClampMin = "16", ClampMax = "2048"))
    int32 Height = 256;
    UPROPERTY(EditAnywhere, Config, Category = "Output")
    bool bSupersample = true;
    UPROPERTY(EditAnywhere, Config, Category = "Output")
    FDirectoryPath Directory;
    UPROPERTY(EditAnywhere, Config, Category = "Output")
    bool bOverwrite = false;
};
