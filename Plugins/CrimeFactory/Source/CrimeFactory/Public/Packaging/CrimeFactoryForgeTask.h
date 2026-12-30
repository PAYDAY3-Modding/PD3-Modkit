#pragma once

#include "CoreMinimal.h"

struct FSlateDynamicImageBrush;

void StartCrimeFactoryForge(const FString& CommandLine, const FString& PluginName,
    TSharedPtr<FSlateDynamicImageBrush> Icon, int32 ModIndex, int32 ModCount,
    TFunction<void(FString, double)> OnFinished);
