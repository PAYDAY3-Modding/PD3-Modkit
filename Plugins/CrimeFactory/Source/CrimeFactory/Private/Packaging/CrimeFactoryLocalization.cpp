#include "Packaging/CrimeFactoryLocalization.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor/CrimeFactory.h"
#include "Framework/Application/SlateApplication.h"
#include "Interfaces/IPluginManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/TextLocalizationResource.h"
#include "LocTextHelper.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "PortableObjectPipeline.h"
#include "TextLocalizationResourceGenerator.h"
#include "Widgets/Input/STextEntryPopup.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "CrimeFactoryLocalization"

namespace CrimeFactoryLocalization
{
    static FString TargetDir(const IPlugin& Plugin)
    {
        return Plugin.GetContentDir() / TEXT("Localization") / Plugin.GetName();
    }

    // Keep the opt-in separate from the descriptor. Other tools may manage a
    // target with the same name and gather text from assets besides tables.
    static FString SettingsPath(const IPlugin& Plugin)
    {
        return Plugin.GetBaseDir() / TEXT("Config/CrimeFactoryLocalization.txt");
    }

    static bool EnsureTarget(IPlugin& Plugin, FText& Error)
    {
        FPluginDescriptor Descriptor = Plugin.GetDescriptor();
        auto* Target = Descriptor.LocalizationTargets.FindByPredicate([&](const FLocalizationTargetDescriptor& Entry)
        {
            return Entry.Name.Equals(Plugin.GetName(), ESearchCase::IgnoreCase);
        });
        if (!Target)
        {
            Descriptor.LocalizationTargets.Emplace(Plugin.GetName(), ELocalizationTargetDescriptorLoadingPolicy::Game);
        }
        else if (Target->LoadingPolicy == ELocalizationTargetDescriptorLoadingPolicy::Never)
        {
            Target->LoadingPolicy = ELocalizationTargetDescriptorLoadingPolicy::Game;
        }
        else return true;
        return Plugin.UpdateDescriptor(Descriptor, Error);
    }

    static bool Gather(IPlugin& Plugin, FLocTextHelper& Helper, FText& Error)
    {
        FARFilter Filter;
        FString Mount = Plugin.GetMountedAssetPath();
        Mount.RemoveFromEnd(TEXT("/"));
        Filter.PackagePaths.Add(FName(*Mount));
        Filter.ClassPaths.Add(UStringTable::StaticClass()->GetClassPathName());
        Filter.bRecursivePaths = true;
        TArray<FAssetData> Assets;
        FAssetRegistryModule::GetRegistry().GetAssets(Filter, Assets);
        int32 Count = 0;
        for (const FAssetData& Asset : Assets)
        {
            const UStringTable* Table = Cast<UStringTable>(Asset.GetAsset());
            if (!Table || Table->GetOutermost()->IsDirty())
            {
                Error = FText::Format(LOCTEXT("Save", "Could not read a saved string table. Save {0} and retry."), FText::FromName(Asset.PackageName));
                return false;
            }
            const FString Namespace = Table->GetStringTable()->GetNamespace();
            bool bConflict = false;
            Table->GetStringTable()->EnumerateSourceStrings([&](const FString& Key, const FString& Source)
            {
                if (Source.IsEmpty()) return true;
                FManifestContext Context;
                Context.Key = Key;
                Context.SourceLocation = Table->GetPathName();
                const FLocItem Text(Source);
                if (!Helper.AddSourceText(Namespace, Text, Context)
                    || !Helper.AddTranslation(TEXT("en"), Namespace, Key, nullptr, Text, Text, false))
                {
                    Error = FText::Format(LOCTEXT("Conflict", "Check duplicate namespace and key {0}, {1} in {2}."),
                        FText::FromString(Namespace), FText::FromString(Key), FText::FromName(Asset.PackageName));
                    bConflict = true;
                    return false;
                }
                ++Count;
                return true;
            });
            if (bConflict) return false;
        }
        if (Count == 0) Error = LOCTEXT("NoTables", "No saved string table entries found in this mod.");
        return Count > 0;
    }

    static bool ValidateCultures(const FString& Input, TArray<FString>& Cultures, FText& Error)
    {
        TArray<FString> Codes;
        Input.ParseIntoArray(Codes, TEXT(","), true);
        if (Codes.IsEmpty())
        {
            Error = LOCTEXT("NoCultures", "Enter at least one language code.");
            return false;
        }
        Cultures.Add(TEXT("en"));
        for (FString Code : Codes)
        {
            Code.TrimStartAndEndInline();
            if (Code.IsEmpty())
            {
                Error = LOCTEXT("Empty", "Enter comma-separated culture codes such as en,de,fr.");
                return false;
            }
            for (TCHAR C : Code)
            {
                if (!FChar::IsAlnum(C) && C != TEXT('-'))
                {
                    Error = LOCTEXT("BadCode", "Culture codes may only contain letters, numbers and hyphens.");
                    return false;
                }
            }
            const auto Culture = FInternationalization::Get().GetCulture(Code);
            if (!Culture || Culture->GetName() != Code)
            {
                Error = FText::Format(LOCTEXT("Invalid", "Unknown culture code {0}. Use codes such as de, fr or pt-BR."), FText::FromString(Code));
                return false;
            }
            Cultures.AddUnique(Culture->GetName());
        }
        return true;
    }

    static bool ProcessTables(IPlugin& Plugin, const TArray<FString>& Cultures, bool bExport, FText& Error)
    {
        const FString Name = Plugin.GetName();
        const FString Root = TargetDir(Plugin);
        const FString Scratch = FPaths::ProjectSavedDir() / TEXT("CrimeFactory/Localization") / Name;
        FLocTextHelper Helper(Scratch, Name + TEXT(".manifest"), Name + TEXT(".archive"), TEXT("en"), Cultures, nullptr);
        if (!Helper.LoadAll(ELocTextHelperLoadFlags::Create, &Error) || !Gather(Plugin, Helper, Error)) return false;

        constexpr auto Collapse = ELocalizedTextCollapseMode::IdenticalTextIdAndSource;
        constexpr auto Format = EPortableObjectFormat::Unreal;
        const FString PO = Name + TEXT(".po");
        const FString Backup = Scratch / TEXT("Backups") / FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S-%s"));
        for (const FString& Culture : Cultures)
        {
            const FString File = Root / Culture / PO;
            if (!FPaths::FileExists(File))
            {
                if (bExport) continue;
                Error = FText::Format(LOCTEXT("Missing", "Missing {0}. Run Localize String Tables to generate it."), FText::FromString(File));
                return false;
            }
            // English is authoritative in the asset. Rebuild archives from
            // scratch so clearing a translation really does remove it.
            if (Culture != TEXT("en") && !PortableObjectPipeline::Import(Helper, Culture, File, Collapse, Format))
            {
                Error = FText::Format(LOCTEXT("Import", "Could not import {0}."), FText::FromString(File));
                return false;
            }
            if (bExport && IFileManager::Get().Copy(*(Backup / Culture / PO), *File) != COPY_OK)
            {
                Error = LOCTEXT("Backup", "Could not back up the existing translation files. Check Saved/CrimeFactory/Localization.");
                return false;
            }
        }

        if (bExport)
        {
            if (!PortableObjectPipeline::ExportAll(Helper, Root, PO, Collapse, Format, true, true))
            {
                Error = FText::Format(LOCTEXT("Export", "Failed to export translation files. Previous files were backed up in {0}."), FText::FromString(Backup));
                return false;
            }
            if (!FFileHelper::SaveStringToFile(FString::Join(Cultures, TEXT(",")), *SettingsPath(Plugin)))
            {
                Error = LOCTEXT("Settings", "Could not write Config/CrimeFactoryLocalization.txt.");
                return false;
            }
        }

        const FString Filename = Name + TEXT(".locres");
        FTextLocalizationMetaDataResource Meta;
        if (!FTextLocalizationResourceGenerator::GenerateLocMeta(Helper, Filename, Meta)
            || !Meta.SaveToFile(Root / (Name + TEXT(".locmeta"))))
        {
            Error = LOCTEXT("Meta", "Could not generate localization metadata.");
            return false;
        }
        for (const FString& Culture : Cultures)
        {
            const FString Path = Root / Culture / Filename;
            FTextLocalizationResource Resource;
            TMap<FName, TSharedRef<FTextLocalizationResource>> Platforms;
            if (!FTextLocalizationResourceGenerator::GenerateLocRes(Helper, Culture, EGenerateLocResFlags::None, Path, Resource, Platforms)
                || !Resource.SaveToFile(Path))
            {
                Error = FText::Format(LOCTEXT("Compile", "Could not compile {0}."), FText::FromString(Path));
                return false;
            }
        }
        return EnsureTarget(Plugin, Error);
    }

    static bool Generate(IPlugin& Plugin, const FString& Input, FText& Error)
    {
        TArray<FString> Cultures;
        return ValidateCultures(Input, Cultures, Error) && ProcessTables(Plugin, Cultures, true, Error);
    }

    bool PrepareForge(IPlugin& Plugin, FString& OutCultures, FText& Error)
    {
        TArray<FString> Cultures;
        FString Input;
        if (FPaths::FileExists(SettingsPath(Plugin)))
        {
            if (!FFileHelper::LoadFileToString(Input, *SettingsPath(Plugin)))
            {
                Error = LOCTEXT("Read", "Could not read Config/CrimeFactoryLocalization.txt.");
                return false;
            }
            if (!ValidateCultures(Input, Cultures, Error) || !ProcessTables(Plugin, Cultures, false, Error)) return false;
        }
        else
        {
            // Also support manually compiled, mod-named targets without taking ownership of their PO files.
            const FString Root = TargetDir(Plugin);
            TArray<FString> Directories;
            IFileManager::Get().FindFiles(Directories, *(Root / TEXT("*")), false, true);
            for (const FString& Dir : Directories)
            {
                if (FPaths::FileExists(Root / Dir / (Plugin.GetName() + TEXT(".locres"))))
                    Cultures.Add(Dir);
            }
            if (Cultures.IsEmpty()) return true;
            Input = FString::Join(Cultures, TEXT(","));
            Cultures.Reset();
            if (!ValidateCultures(Input, Cultures, Error) || !EnsureTarget(Plugin, Error)) return false;
        }
        OutCultures = FString::Join(Cultures, TEXT(","));
        UE_LOG(LogCrimeFactory, Display, TEXT("Localization for %s: %s"), *Plugin.GetName(), *OutCultures);
        return true;
    }

    void ShowDialog(TSharedRef<IPlugin> Plugin)
    {
        FString Input;
        if (!FFileHelper::LoadFileToString(Input, *SettingsPath(*Plugin))) Input = TEXT("en");
        auto Window = SNew(SWindow)
            .Title(FText::Format(LOCTEXT("Title", "Localize String Tables — {0}"), FText::FromString(Plugin->GetName())))
            .SizingRule(ESizingRule::Autosized).SupportsMaximize(false).SupportsMinimize(false);
        Window->SetContent(SNew(STextEntryPopup)
            .Label(LOCTEXT("Label", "Language codes separated by commas (English source)\nPress Enter to refresh PO files and open their folder."))
            .DefaultText(FText::FromString(Input)).AutoFocus(true)
            .OnTextCommitted_Lambda([Plugin, Weak = TWeakPtr<SWindow>(Window)](const FText& Text, ETextCommit::Type Commit)
            {
                if (Commit != ETextCommit::OnEnter) return;
                FText Error;
                if (!Generate(*Plugin, Text.ToString(), Error))
                {
                    FMessageDialog::Open(EAppMsgType::Ok, Error);
                    return;
                }
                if (auto Pinned = Weak.Pin()) Pinned->RequestDestroyWindow();
                FPlatformProcess::ExploreFolder(*FPaths::ConvertRelativePathToFull(TargetDir(*Plugin)));
            }));
        FSlateApplication::Get().AddModalWindow(Window, nullptr);
    }
}

int32 UCrimeFactoryLocalizationCommandlet::Main(const FString& Params)
{
    FString Name, Input;
    FParse::Value(*Params, TEXT("PluginName="), Name);
    auto Plugin = IPluginManager::Get().FindPlugin(Name);
    if (!Plugin || Plugin->GetType() != EPluginType::Mod)
    {
        UE_LOG(LogCrimeFactory, Error, TEXT("Supply -PluginName=<mod>"));
        return 1;
    }
    FAssetRegistryModule::GetRegistry().SearchAllAssets(true);
    FText Error;
    FString Cultures;
    if (FParse::Value(*Params, TEXT("Cultures="), Input, false)
        && !CrimeFactoryLocalization::Generate(*Plugin, Input, Error))
    {
        UE_LOG(LogCrimeFactory, Error, TEXT("%s"), *Error.ToString());
        return 1;
    }
    if (!CrimeFactoryLocalization::PrepareForge(*Plugin, Cultures, Error) || Cultures.IsEmpty())
    {
        UE_LOG(LogCrimeFactory, Error, TEXT("No localization prepared. %s"), *Error.ToString());
        return 1;
    }
    return 0;
}

#undef LOCTEXT_NAMESPACE

