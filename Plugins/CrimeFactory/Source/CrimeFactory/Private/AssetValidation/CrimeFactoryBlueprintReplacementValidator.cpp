#include "AssetValidation/CrimeFactoryBlueprintReplacementValidator.h"

#include "Animation/WidgetAnimation.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "EditorValidatorHelpers.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Internationalization/Regex.h"
#include "Misc/PackageName.h"
#include "Misc/PackagePath.h"
#include "Misc/PD3CookedEditor.h"
#include "Misc/WildcardString.h"
#include "UObject/EnumProperty.h"
#include "UObject/PD3CookedPackage.h"
#include "UObject/PropertyOptional.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(CrimeFactoryBlueprintReplacementValidator)

#define LOCTEXT_NAMESPACE "CrimeFactoryBlueprintReplacementValidator"

namespace
{
    // AsyncLoading2 reports the missing import before it attempts a retail template fallback.
    // Consume one warning per successful recovery, even when different packages share an import ID.
    void ReportUnrecoveredImports(const TArray<FString>& Warnings, const FWildcardString& MissingImport)
    {
        const FRegexPattern Fallback(TEXT(
            "^CreateExport: /Temp/PD3RetailDiff/\\S+ \\(0x[0-9A-Fa-f]+\\) (/.+) \\(0x[0-9A-Fa-f]+\\) - "
            "PD3 Cooked Editor: unresolved retail script template (0x[0-9A-Fa-f]+) for .+; using compatible fallback /.+$"));
        TMap<FString, int32> Recoveries;
        for (const FString& Warning : Warnings)
        {
            if (Warning.StartsWith(TEXT("CreateExport: /Temp/PD3RetailDiff/")))
            {
                FRegexMatcher Match(Fallback, Warning);
                if (Match.FindNext())
                {
                    const FString Key = FString::Printf(TEXT("Missing Dependency, missing script import %s for package %s"),
                        *Match.GetCaptureGroup(2), *Match.GetCaptureGroup(1));
                    ++Recoveries.FindOrAdd(Key);
                }
            }
        }

        for (const FString& Warning : Warnings)
        {
            if (MissingImport.IsMatch(*Warning))
            {
                int32* Remaining = Recoveries.Find(Warning);
                if (Remaining && *Remaining > 0)
                {
                    --*Remaining;
                    continue;
                }
                // Return unresolved imports to the outer gatherer, including warnings-as-errors builds.
                UE_LOG(LogStreaming, Warning, TEXT("%s"), *Warning);
            }
        }
    }

    // Retail reference packages have temporary names. Compare referenced types by their disk identity.
    FString ObjectPath(const UObject* Object)
    {
        if (!Object)
        {
            return {};
        }
        const UPackage* Package = Object->GetOutermost();
        const FName LoadedName = Package->GetLoadedPath().GetPackageFName();
        return (LoadedName.IsNone() ? Package->GetName() : LoadedName.ToString()) + TEXT(".") + Object->GetPathName(Package);
    }

    FString PropertyType(const FProperty& Property)
    {
        const FString Kind = Property.GetClass()->GetName();
        if (const FArrayProperty* Array = CastField<FArrayProperty>(&Property))
        {
            return Kind + TEXT("<") + PropertyType(*Array->Inner) + TEXT(">");
        }
        if (const FSetProperty* Set = CastField<FSetProperty>(&Property))
        {
            return Kind + TEXT("<") + PropertyType(*Set->ElementProp) + TEXT(">");
        }
        if (const FMapProperty* Map = CastField<FMapProperty>(&Property))
        {
            return Kind + TEXT("<") + PropertyType(*Map->KeyProp) + TEXT(", ") + PropertyType(*Map->ValueProp) + TEXT(">");
        }
        if (const FOptionalProperty* Optional = CastField<FOptionalProperty>(&Property))
        {
            return Kind + TEXT("<") + PropertyType(*Optional->GetValueProperty()) + TEXT(">");
        }
        if (const FEnumProperty* Enum = CastField<FEnumProperty>(&Property))
        {
            return Kind + TEXT("<") + ObjectPath(Enum->GetEnum()) + TEXT(", ") + PropertyType(*Enum->GetUnderlyingProperty()) + TEXT(">");
        }
        if (const FFieldPathProperty* Field = CastField<FFieldPathProperty>(&Property))
        {
            return Kind + TEXT("<") + (Field->PropertyClass ? Field->PropertyClass->GetName() : FString()) + TEXT(">");
        }

        const UObject* ReferencedType = nullptr;
        if (const FClassProperty* Class = CastField<FClassProperty>(&Property))
        {
            ReferencedType = Class->MetaClass;
        }
        else if (const FSoftClassProperty* SoftClass = CastField<FSoftClassProperty>(&Property))
        {
            ReferencedType = SoftClass->MetaClass;
        }
        else if (const FObjectPropertyBase* Object = CastField<FObjectPropertyBase>(&Property))
        {
            ReferencedType = Object->PropertyClass;
        }
        else if (const FStructProperty* Struct = CastField<FStructProperty>(&Property))
        {
            ReferencedType = Struct->Struct;
        }
        else if (const FByteProperty* Byte = CastField<FByteProperty>(&Property))
        {
            ReferencedType = Byte->Enum;
        }
        else if (const FInterfaceProperty* Interface = CastField<FInterfaceProperty>(&Property))
        {
            ReferencedType = Interface->InterfaceClass;
        }
        else if (const FDelegateProperty* Delegate = CastField<FDelegateProperty>(&Property))
        {
            ReferencedType = Delegate->SignatureFunction;
        }
        else if (const FMulticastDelegateProperty* Multicast = CastField<FMulticastDelegateProperty>(&Property))
        {
            ReferencedType = Multicast->SignatureFunction;
        }
        return ReferencedType ? Kind + TEXT("<") + ObjectPath(ReferencedType) + TEXT(">") : Kind;
    }

    bool IsHardWidgetReference(const FProperty& Property)
    {
        if (Property.GetClass() != FObjectProperty::StaticClass())
        {
            return false;
        }
        const FObjectProperty& Reference = static_cast<const FObjectProperty&>(Property);
        return Reference.PropertyClass && Reference.PropertyClass->IsChildOf(UWidget::StaticClass());
    }

    struct FClassFields
    {
        TArray<FName> Order;
        TMap<FName, const FProperty*> ByName;

        explicit FClassFields(const UClass& Class)
        {
            // The unversioned serializer walks PropertyLink in this order, omitting editor-only fields for a cook.
            for (const FProperty* Property = Class.PropertyLink; Property; Property = Property->PropertyLinkNext)
            {
                // The compiler can add or omit the event graph frame independently of persistent variables.
                if (Property->GetOwnerStruct() == &Class && !Property->IsEditorOnlyProperty()
                    && Property->GetFName() != UBlueprintGeneratedClass::GetUberGraphFrameName())
                {
                    Order.Add(Property->GetFName());
                    ByName.Add(Property->GetFName(), Property);
                }
            }
        }
    };

    void CompareClassFields(const UClass& Retail, const UClass& Replacement, const TSet<FName>* ReportedDesignerFields,
        TArray<FText>& Errors)
    {
        const FClassFields Expected(Retail);
        const FClassFields Actual(Replacement);
        const FText Owner = FText::FromString(ObjectPath(&Retail));
        bool bSameNames = Expected.Order.Num() == Actual.Order.Num();

        for (FName Name : Expected.Order)
        {
            const FProperty* const* ActualField = Actual.ByName.Find(Name);
            if (!ActualField)
            {
                bSameNames = false;
                if (!ReportedDesignerFields || !ReportedDesignerFields->Contains(Name))
                {
                    const FText Message = LOCTEXT("MissingVariable", "Missing variable '{0}' from {1}. Restore the vanilla variable");
                    Errors.Add(FText::Format(Message, FText::FromName(Name), Owner));
                }
                continue;
            }

            const FProperty& ExpectedField = *Expected.ByName.FindChecked(Name);
            const FProperty& ReplacementField = **ActualField;
            const FString ExpectedType = PropertyType(ExpectedField);
            const FString ActualType = PropertyType(ReplacementField);
            // A hard widget reference uses the same serialized object reference for any widget subclass.
            const bool bSameType = ExpectedType.Equals(ActualType, ESearchCase::IgnoreCase)
                || (IsHardWidgetReference(ExpectedField) && IsHardWidgetReference(ReplacementField));
            if (!bSameType || ExpectedField.ArrayDim != ReplacementField.ArrayDim)
            {
                Errors.Add(FText::Format(LOCTEXT("ChangedVariable", "Variable '{0}' in {1} has type {2} (array dimension {3}). Restore vanilla type {4} (array dimension {5})"),
                    FText::FromName(Name), Owner, FText::FromString(ActualType), FText::AsNumber(ReplacementField.ArrayDim),
                    FText::FromString(ExpectedType), FText::AsNumber(ExpectedField.ArrayDim)));
            }

            constexpr EPropertyFlags PersistentFlags = CPF_Transient | CPF_Deprecated | CPF_SkipSerialization;
            if ((ExpectedField.GetPropertyFlags() & PersistentFlags) != (ReplacementField.GetPropertyFlags() & PersistentFlags))
            {
                Errors.Add(FText::Format(LOCTEXT("ChangedFlags", "Variable '{0}' in {1} has different serialization flags. Match the vanilla Transient, Deprecated, and Skip Serialization settings"),
                    FText::FromName(Name), Owner));
            }
        }

        for (FName Name : Actual.Order)
        {
            if (!Expected.ByName.Contains(Name) && (!ReportedDesignerFields || !ReportedDesignerFields->Contains(Name)))
            {
                const FText Message = LOCTEXT("ExtraVariable", "Extra variable '{0}' in {1}. Remove this variable from the replacement");
                Errors.Add(FText::Format(Message, FText::FromName(Name), Owner));
            }
        }

        if (bSameNames && Expected.Order != Actual.Order)
        {
            for (int32 Slot = 0; Slot < Expected.Order.Num(); ++Slot)
            {
                if (Expected.Order[Slot] != Actual.Order[Slot])
                {
                    Errors.Add(FText::Format(LOCTEXT("ChangedOrder", "Variable order in {0} differs at field {1}. Vanilla expects '{2}' where the replacement has '{3}'. Restore the vanilla order"),
                        Owner, FText::AsNumber(Slot + 1), FText::FromName(Expected.Order[Slot]), FText::FromName(Actual.Order[Slot])));
                    break;
                }
            }
        }
    }

    void CompareBlueprintLayout(const UClass& Retail, const UClass& Replacement, const TSet<FName>& ReportedDesignerFields,
        TArray<FText>& Errors)
    {
        const UClass* Expected = &Retail;
        const UClass* Actual = &Replacement;
        // Native parents share the same reflected types. Blueprint parents may also be loose replacements.
        while (Expected != Actual)
        {
            const FString ExpectedPath = ObjectPath(Expected);
            const FString ActualPath = ObjectPath(Actual);
            if (!ExpectedPath.Equals(ActualPath, ESearchCase::IgnoreCase))
            {
                Errors.Add(FText::Format(LOCTEXT("ChangedClass", "Expected vanilla class '{0}' in the replacement's class hierarchy, found '{1}'"),
                    FText::FromString(ExpectedPath), FText::FromString(ActualPath)));
                break;
            }

            CompareClassFields(*Expected, *Actual, Expected == &Retail ? &ReportedDesignerFields : nullptr, Errors);
            Expected = Expected->GetSuperClass();
            Actual = Actual->GetSuperClass();
        }
    }

    void CollectWidgetVariables(const UWidgetTree* Tree, TSet<FName>& Names)
    {
        if (Tree)
        {
            Tree->ForEachWidget([&Names](const UWidget* Widget)
            {
                if (Widget->bIsVariable)
                {
                    Names.Add(Widget->GetFName());
                }
            });
        }
    }

    void CompareNamedItems(const TSet<FName>& Expected, const TSet<FName>& Actual,
        const FText& MissingMessage, const FText& ExtraMessage, TSet<FName>& ReportedDesignerFields, TArray<FText>& Errors)
    {
        TArray<FName> Missing = Expected.Difference(Actual).Array();
        TArray<FName> Extra = Actual.Difference(Expected).Array();
        Missing.Sort(FNameLexicalLess());
        Extra.Sort(FNameLexicalLess());
        for (FName Name : Missing)
        {
            ReportedDesignerFields.Add(Name);
            Errors.Add(FText::Format(MissingMessage, FText::FromName(Name)));
        }
        for (FName Name : Extra)
        {
            ReportedDesignerFields.Add(Name);
            Errors.Add(FText::Format(ExtraMessage, FText::FromName(Name)));
        }
    }

    void CompareWidgetDesigner(const UWidgetBlueprintGeneratedClass& Retail, const UWidgetBlueprint& Replacement,
        TSet<FName>& ReportedDesignerFields, TArray<FText>& Errors)
    {
        TSet<FName> Expected;
        TSet<FName> Actual;
        CollectWidgetVariables(Retail.GetWidgetTreeArchetype(), Expected);
        CollectWidgetVariables(Replacement.WidgetTree, Actual);
        CompareNamedItems(Expected, Actual,
            LOCTEXT("MissingWidgetVariable", "Missing widget variable '{0}'. Restore the widget and enable Is Variable"),
            LOCTEXT("ExtraWidgetVariable", "Extra widget variable '{0}'. Disable Is Variable or remove the widget"),
            ReportedDesignerFields, Errors);

        Expected.Reset();
        Actual.Reset();
        for (const UWidgetAnimation* Animation : Retail.Animations)
        {
            if (Animation)
            {
                // WidgetBlueprintCompiler appends _INST when it copies a Designer animation into the generated class.
                FString Name = Animation->GetName();
                Name.RemoveFromEnd(TEXT("_INST"));
                Expected.Add(FName(*Name));
            }
        }
        for (const UWidgetAnimation* Animation : Replacement.Animations)
        {
            if (Animation)
            {
                Actual.Add(Animation->GetFName());
            }
        }
        CompareNamedItems(Expected, Actual,
            LOCTEXT("MissingAnimation", "Missing widget animation '{0}'. Restore the vanilla animation"),
            LOCTEXT("ExtraAnimation", "Extra widget animation '{0}'. Remove it from the replacement"),
            ReportedDesignerFields, Errors);
    }
}

bool UCrimeFactoryBlueprintReplacementValidator::CanValidateAsset_Implementation(const FAssetData& AssetData,
    UObject* Asset, FDataValidationContext& Context) const
{
    if (!Cast<UBlueprint>(Asset) || !AssetData.PackageName.ToString().StartsWith(TEXT("/Game/")))
    {
        return false;
    }

    const UPackage* Package = Asset->GetOutermost();
    return Package->GetFName() == AssetData.PackageName
        && !Package->HasAnyPackageFlags(PKG_Cooked | PKG_FilterEditorOnly)
        && !UE::PD3CookedEditor::IsRetailPackage(Package)
        && UE::PD3CookedEditor::IsMountedRetailPackage(FPackageId::FromName(AssetData.PackageName));
}

EDataValidationResult UCrimeFactoryBlueprintReplacementValidator::ValidateLoadedAsset_Implementation(const FAssetData& AssetData,
    UObject* Asset, FDataValidationContext& Context)
{
    const UBlueprint* Replacement = CastChecked<UBlueprint>(Asset);
    UPackage* RetailPackage = nullptr;
    {
        // Suppress retail loader diagnostics and early Wwise requests only for this comparison.
        // The nested gatherer keeps the original import warnings for recovery matching.
        static const FWildcardString MissingImport(TEXT("Missing Dependency, missing script import 0x* for package /*"));
        static const FWildcardString RetailLoadMessages[] = {
            MissingImport,
            TEXT("PD3 Cooked Editor: About to serialize DataTable export DataTable /Temp/PD3RetailDiff/* (cooked serial size=*)."),
            TEXT("CreateExport: /Temp/PD3RetailDiff/* - PD3 Cooked Editor: unresolved retail script template 0x* for *; using compatible fallback /*"),
            TEXT("FWwiseInMemorySoundBankFileState::BankLoadCallback *: Failed to load SoundBank: 92 (*)*"),
            TEXT("FWwiseFileState::IncrementCountDone SoundBank *: Could not open file for asset loading.*"),
            TEXT("LoadEventResources: Could not load SoundBank * for Event *"),
            TEXT("LoadEventResources: Could not load * prerequisites for Event *. Unloading and failing."),
            TEXT("LoadEventAsync: Could not load Event * in language *"),
            TEXT("Output bus * not found. Make sure that the Init bank is loaded first. Name: *"),
            TEXT("Bank Load Failed Name: *")
        };
        TArray<FString> Warnings, Errors;
        {
            UE::DataValidation::FScopedIgnoreLogMessages IgnoreRetailMessages(RetailLoadMessages, {});
            UE::DataValidation::FScopedLogMessageGatherer LoadLog(
                UE::DataValidation::FScopedLogMessageGatherer::GetCurrentThreadGatherer() != nullptr);
            RetailPackage = UE::PD3CookedEditor::LoadRetailPackageForDiff(AssetData.PackageName);
            LoadLog.Stop(Warnings, Errors);
        }
        if (!Warnings.IsEmpty())
        {
            ReportUnrecoveredImports(Warnings, MissingImport);
        }
        for (const FString& Error : Errors)
        {
            if (MissingImport.IsMatch(Error))
            {
                UE_LOG(LogStreaming, Error, TEXT("%s"), *Error);
            }
        }
    }
    if (!RetailPackage)
    {
        AssetFails(Asset, FText::Format(LOCTEXT("RetailLoadFailed", "Could not load the mounted vanilla package '{0}' for serialization validation"),
            FText::FromName(AssetData.PackageName)));
        return EDataValidationResult::Invalid;
    }

    const FName GeneratedName(*(FPackageName::GetShortName(AssetData.PackageName) + TEXT("_C")));
    const UBlueprintGeneratedClass* Retail = FindObjectFast<UBlueprintGeneratedClass>(RetailPackage, GeneratedName);
    if (!Retail)
    {
        return EDataValidationResult::NotValidated;
    }

    TArray<FText> Errors;
    TSet<FName> ReportedDesignerFields;
    const UWidgetBlueprintGeneratedClass* RetailWidget = Cast<UWidgetBlueprintGeneratedClass>(Retail);
    const UWidgetBlueprint* ReplacementWidget = Cast<UWidgetBlueprint>(Replacement);
    if (RetailWidget && ReplacementWidget)
    {
        CompareWidgetDesigner(*RetailWidget, *ReplacementWidget, ReportedDesignerFields, Errors);
    }
    else if (RetailWidget || ReplacementWidget)
    {
        Errors.Add(LOCTEXT("ChangedBlueprintKind", "The replacement and vanilla asset must both be Widget Blueprints or both be regular Blueprints"));
    }

    const UClass* ReplacementClass = Replacement->GeneratedClass;
    if (ReplacementClass && Replacement->IsUpToDate())
    {
        CompareBlueprintLayout(*Retail, *ReplacementClass, ReportedDesignerFields, Errors);
    }
    else
    {
        Errors.Add(LOCTEXT("CompileReplacement", "Compile the replacement successfully before checking its vanilla serialization layout"));
    }

    for (const FText& Error : Errors)
    {
        AssetFails(Asset, Error);
    }
    if (!Errors.IsEmpty())
    {
        return EDataValidationResult::Invalid;
    }

    AssetPasses(Asset);
    return EDataValidationResult::Valid;
}

#undef LOCTEXT_NAMESPACE
