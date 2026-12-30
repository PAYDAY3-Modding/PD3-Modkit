#include "IconCreator/IconScene.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopedSlowTask.h"
#include "AssetRegistry/AssetData.h"

namespace CrimeFactoryIcons
{
    FString Export(FIconScene& Scene, const UCrimeFactoryIconSettings& Settings, const TArray<FAssetData>& Assets)
    {
        FString Directory = Settings.Directory.Path;
        if (Directory.IsEmpty())
        {
            Directory = FPaths::ProjectSavedDir() / TEXT("ItemIcons");
        }
        Directory = FPaths::ConvertRelativePathToFull(Directory);
        if (!IFileManager::Get().MakeDirectory(*Directory, true))
        {
            return TEXT("Cannot create ") + Directory;
        }
        FScopedSlowTask Progress(Assets.Num(), FText::FromString(TEXT("Rendering item icons")));
        Progress.MakeDialog(true);
        TSet<FString> Used;
        FString LastError;
        int32 Saved = 0;
        for (const auto& Asset : Assets)
        {
            if (Progress.ShouldCancel())
            {
                LastError = TEXT("Cancelled");
                break;
            }
            Progress.EnterProgressFrame(1, FText::FromName(Asset.AssetName));
            FString File = Directory / (FPaths::MakeValidFileName(Asset.AssetName.ToString()) + TEXT(".png"));
            FString Error;
            TArray<FColor> Pixels;
            if (Used.Contains(File.ToLower()))
            {
                Error = TEXT("Duplicate output name");
            }
            else if (!Settings.bOverwrite && FPaths::FileExists(File))
            {
                Error = TEXT("File exists");
            }
            else if (Scene.Load(Asset.GetAsset(), Error, Settings.bShowDefaultMask) &&
                     Scene.Capture(Settings, Pixels, Error))
            {
                TArray64<uint8> PNG;
                FImageUtils::PNGCompressImageArray(Settings.Width, Settings.Height, Pixels, PNG);
                if (PNG.Num() &&
                    FFileHelper::SaveArrayToFile(PNG, *File, &IFileManager::Get(),
                                                 Settings.bOverwrite ? FILEWRITE_None : FILEWRITE_NoReplaceExisting))
                {
                    Used.Add(File.ToLower());
                    ++Saved;
                    continue;
                }
                Error = TEXT("Failed to write PNG");
            }
            LastError = Asset.AssetName.ToString() + TEXT(" - ") + Error;
            UE_LOG(LogTemp, Warning, TEXT("CrimeFactory icon: %s"), *LastError);
        }
        return FString::Printf(TEXT("Saved %d/%d to %s   %s"), Saved, Assets.Num(), *Directory, *LastError);
    }
}
