// Copyright (c) 2026 PhantomWire Games. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CrimeFactoryUpdaterSettings.generated.h"

/**
 * Project Settings > CrimeFactory > Updater.
 * Stored in DefaultEditor.ini so the choice is shared with the project.
 */
UCLASS(config = Editor, defaultconfig)
class CRIMEFACTORY_API UCrimeFactoryUpdaterSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UCrimeFactoryUpdaterSettings();

    /**
     * Folder where the modkit updater saves its safety backups (Content copy, recovery
     * notes and local-file backups). Leave empty to use the default location in
     * LocalAppData. Must be outside the modkit repository. A relative path is resolved
     * against the project directory.
     */
    UPROPERTY(Config, EditAnywhere, Category = "Backups", meta = (DisplayName = "Backup Directory"))
    FDirectoryPath BackupDirectory;

#if WITH_EDITOR
    virtual FText GetSectionText() const override;
    virtual FText GetSectionDescription() const override;
#endif
};
