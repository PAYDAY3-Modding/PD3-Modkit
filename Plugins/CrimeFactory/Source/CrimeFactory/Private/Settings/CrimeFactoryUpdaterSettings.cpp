// Copyright (c) 2026 PhantomWire Games. All Rights Reserved.

#include "Settings/CrimeFactoryUpdaterSettings.h"

#define LOCTEXT_NAMESPACE "CrimeFactoryUpdaterSettings"

UCrimeFactoryUpdaterSettings::UCrimeFactoryUpdaterSettings()
{
    // Joins the existing CrimeFactory category in Project Settings.
    CategoryName = TEXT("CrimeFactory");
    SectionName = TEXT("Updater");
}

#if WITH_EDITOR
FText UCrimeFactoryUpdaterSettings::GetSectionText() const
{
    return LOCTEXT("SectionText", "Updater");
}

FText UCrimeFactoryUpdaterSettings::GetSectionDescription() const
{
    return LOCTEXT("SectionDescription", "PD3 Modkit updater options, including where safety backups are saved.");
}
#endif

#undef LOCTEXT_NAMESPACE
