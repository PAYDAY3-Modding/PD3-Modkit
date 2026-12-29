#include "IconCreator/CrimeFactoryIconSettings.h"

void UCrimeFactoryIconSettings::SelectBone(FName Name)
{
    if (Name == PoseBone)
    {
        return;
    }
    if (!PoseBone.IsNone() && !BoneRotation.IsNearlyZero())
    {
        OtherRotations.Add(PoseBone, BoneRotation);
    }
    BoneRotation = OtherRotations.FindRef(Name);
    OtherRotations.Remove(Name);
    PoseBone = Name;
}

void UCrimeFactoryIconSettings::ResetPose()
{
    OtherRotations.Reset();
    BoneRotation = FRotator::ZeroRotator;
}

void UCrimeFactoryIconSettings::ApplySprayPreset()
{
    Width = 256;
    Height = 128;
    // Preserve the square preview's vertical field of view in a 2:1 atlas cell.
    HorizontalFOV = 42.5f;
    Orbit = CrimeFactoryIcons::SprayView.Orbit;
    ItemRotation = CrimeFactoryIcons::SprayView.ItemRotation;
    Padding = .095f;
    bOrthographic = false;
    KeyDirection = FRotator(-12, 46, 0);
    Key = 6.f;
    Fill = 1.7f;
    Rim = 1.35f;
    ExposureEV = .15f;
    ResetPose();
}

void UCrimeFactoryIconSettings::ApplyHeisterPreset()
{
    Width = 512;
    Height = 256;
    bHeisterPortrait = true;
    Orbit = CrimeFactoryIcons::HeisterView.Orbit;
    ItemRotation = CrimeFactoryIcons::HeisterView.ItemRotation;
    Padding = .06f;
    ResetPose();
    BoneRotation = FRotator(-5, 23, 0);
    PoseBone = "Head";
    KeyDirection = FRotator(-49, 6, 0);
    Key = 7.f;
    Fill = .32f;
    Rim = 7.4f;
    ExposureEV = -.35f;
}
