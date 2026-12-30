#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "CrimeFactoryLocalization.generated.h"

class IPlugin;

namespace CrimeFactoryLocalization
{
    void ShowDialog(TSharedRef<IPlugin> Plugin);
    bool PrepareForge(IPlugin& Plugin, FString& OutCultures, FText& Error);
}

/** Headless equivalent of Localize String Tables for mod build scripts. */
UCLASS()
class UCrimeFactoryLocalizationCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
