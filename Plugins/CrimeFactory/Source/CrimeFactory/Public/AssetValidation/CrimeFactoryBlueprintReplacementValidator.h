#pragma once

#include "EditorValidatorBase.h"
#include "CrimeFactoryBlueprintReplacementValidator.generated.h"

/** Checks the generated runtime fields of loose Blueprint replacements against the mounted game. */
UCLASS(NotBlueprintable)
class CRIMEFACTORY_API UCrimeFactoryBlueprintReplacementValidator final : public UEditorValidatorBase
{
    GENERATED_BODY()

public:
    virtual bool CanValidateAsset_Implementation(const FAssetData& AssetData, UObject* Asset,
        FDataValidationContext& Context) const override;
    virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& AssetData, UObject* Asset,
        FDataValidationContext& Context) override;
};
