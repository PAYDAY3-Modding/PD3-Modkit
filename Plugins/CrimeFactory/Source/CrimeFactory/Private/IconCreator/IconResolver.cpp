#include "IconCreator/IconScene.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/Blueprint.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "GameplayTagContainer.h"
#include "UObject/UnrealType.h"

namespace CrimeFactoryIcons
{
    // Suzie builds the Starbreeze reflection types at runtime.
    struct FFields
    {
        UStruct* Type;
        void* Data;
        explicit FFields(UObject* Object) : Type(Object->GetClass()), Data(Object)
        {
        }
        FFields(UStruct* InType, void* InData) : Type(InType), Data(InData)
        {
        }

        template <class T> T* Find(FName Name) const
        {
            return FindFProperty<T>(Type, Name);
        }
        UObject* Object(FName Name) const
        {
            if (auto* Soft = Find<FSoftObjectProperty>(Name))
            {
                return Soft->GetPropertyValue_InContainer(Data).LoadSynchronous();
            }
            if (auto* Hard = Find<FObjectPropertyBase>(Name))
            {
                return Hard->GetObjectPropertyValue_InContainer(Data);
            }
            return nullptr;
        }
        template <class T> T Value(FName Name) const
        {
            if (auto* P = Find<FStructProperty>(Name); P && P->Struct == TBaseStructure<T>::Get())
            {
                return *P->ContainerPtrToValuePtr<T>(Data);
            }
            return T();
        }
    };

    static void WriteChannel(TArray<float>& Values, int32 Index, float Value)
    {
        if (Index < 0 || Index >= FCustomPrimitiveData::NumCustomPrimitiveDataFloats || !FMath::IsFinite(Value))
        {
            return;
        }
        if (Values.Num() <= Index)
        {
            Values.SetNumZeroed(Index + 1);
        }
        Values[Index] = Value;
    }

    // Numbered channels are on the inventory asset, not necessarily on its size variant.
    // Keep explicit zeros and the original numeric range (including byte selectors).
    static void ApplyChannels(FFields Fields, TArray<float>& Values)
    {
        for (TFieldIterator<FNumericProperty> It(Fields.Type); It; ++It)
        {
            const FString Name = It->GetName();
            if (Name.Len() != 5 || !Name.StartsWith(TEXT("CPD")) || !FChar::IsDigit(Name[3]) ||
                !FChar::IsDigit(Name[4]))
            {
                continue;
            }
            const int32 Index = FCString::Atoi(*Name + 3);
            const void* Address = It->ContainerPtrToValuePtr<void>(Fields.Data);
            const float Value = It->IsFloatingPoint() ? float(It->GetFloatingPointPropertyValue(Address))
                                                      : float(It->GetSignedIntPropertyValue(Address));
            WriteChannel(Values, Index, Value);
        }

        // Animation prop settings use explicit index/value pairs instead.
        auto* Array = Fields.Find<FArrayProperty>("CPDs");
        auto* Entry = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
        if (!Entry)
        {
            return;
        }
        auto* Index = FindFProperty<FIntProperty>(Entry->Struct, "CPDIndex");
        auto* Value = FindFProperty<FFloatProperty>(Entry->Struct, "CPDValue");
        if (!Index || !Value)
        {
            return;
        }
        FScriptArrayHelper Rows(Array, Array->ContainerPtrToValuePtr<void>(Fields.Data));
        for (int32 I = 0; I < Rows.Num(); ++I)
        {
            auto* Row = Rows.GetRawPtr(I);
            WriteChannel(Values, Index->GetPropertyValue_InContainer(Row), Value->GetPropertyValue_InContainer(Row));
        }
    }

    // Variation sets store already-packed floats in a reflected C array. Without
    // a gameplay selection, use the first authored variation for the inventory view.
    static void ApplyVariation(FFields Fields, TArray<float>& Values)
    {
        auto* Array = Fields.Find<FArrayProperty>("Variations");
        auto* Entry = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
        if (!Entry || Entry->Struct->GetFName() != "SBZCustomPrimitiveData")
        {
            return;
        }
        FScriptArrayHelper Rows(Array, Array->ContainerPtrToValuePtr<void>(Fields.Data));
        auto* Data = FindFProperty<FFloatProperty>(Entry->Struct, "Data");
        if (!Rows.Num() || !Data || Data->ArrayDim > FCustomPrimitiveData::NumCustomPrimitiveDataFloats)
        {
            return;
        }
        for (int32 I = 0; I < Data->ArrayDim; ++I)
        {
            WriteChannel(Values, I, Data->GetPropertyValue_InContainer(Rows.GetRawPtr(0), I));
        }
    }

    static TArray<uint32> MaterialIndices(FFields Fields, FName Name)
    {
        auto* Prop = Fields.Find<FArrayProperty>(Name);
        if (!Prop || !Prop->Inner->IsA<FUInt32Property>())
        {
            return {};
        }
        return *Prop->ContainerPtrToValuePtr<TArray<uint32>>(Fields.Data);
    }

    static void ApplySuitMaterials(FFields Suit, FFields Variant, bool Female, FCrimeFactoryThumbnailMesh& Mesh)
    {
        if (!Mesh.SkeletalMesh)
        {
            return;
        }
        const int32 NumSlots = Mesh.SkeletalMesh->GetMaterials().Num();
        auto Assign = [&](uint32 Index, UMaterialInterface* Material) {
            if (!Material || Index >= uint32(NumSlots))
            {
                return;
            }
            if (Mesh.Materials.Num() <= int32(Index))
            {
                Mesh.Materials.SetNum(Index + 1);
            }
            Mesh.Materials[Index] = Material;
        };
        // Earlier assets use separate references for each garment section.
        for (const TCHAR* Section : {TEXT("UpperPart"), TEXT("LowerPart"), TEXT("AccessoriesPart")})
        {
            const FString Prefix = FString(Section) + TEXT("MaterialSlot");
            const auto Indices = MaterialIndices(Variant, FName(*(Prefix + TEXT("Index"))));
            if (Indices.IsEmpty())
            {
                continue;
            }
            auto* Material =
                Cast<UMaterialInterface>(Suit.Object(FName(*(Prefix + (Female ? TEXT("Female") : TEXT("Male"))))));
            for (uint32 Index : Indices)
            {
                Assign(Index, Material);
            }
        }
        auto* Array = Suit.Find<FArrayProperty>(Female ? "FemaleMaterialSlotArray" : "MaleMaterialSlotArray");
        auto* Inner = Array ? CastField<FSoftObjectProperty>(Array->Inner) : nullptr;
        if (!Inner)
        {
            return;
        }
        FScriptArrayHelper Slots(Array, Array->ContainerPtrToValuePtr<void>(Suit.Data));
        auto Order = MaterialIndices(Variant, "OverrideMaterialOrderArray");
        if (Order.IsEmpty())
        {
            Order = MaterialIndices(Suit, Female ? "FemaleMaterialOrderArray" : "MaleMaterialOrderArray");
        }
        for (int32 I = 0; I < Slots.Num(); ++I)
        {
            auto Ref = Inner->GetPropertyValue(Slots.GetRawPtr(I));
            Assign(Order.IsValidIndex(I) ? Order[I] : uint32(I), Cast<UMaterialInterface>(Ref.LoadSynchronous()));
        }
    }

    static bool AddVisual(UObject* Asset, TArray<FCrimeFactoryThumbnailMesh>& Out)
    {
        if (!Asset)
        {
            return false;
        }
        FCrimeFactoryThumbnailMesh Mesh;
        Mesh.Transform = FTransform::Identity;
        Mesh.StaticMesh = Cast<UStaticMesh>(Asset);
        Mesh.SkeletalMesh = Cast<USkeletalMesh>(Asset);
        if (Mesh.StaticMesh || Mesh.SkeletalMesh)
        {
            Out.Add(MoveTemp(Mesh));
            return true;
        }
        auto* Proxy = NewObject<UCrimeFactoryActorThumbnail>();
        Proxy->SourcePath = FSoftObjectPath(Asset);
        if (!Proxy->Prepare())
        {
            return false;
        }
        Out.Append(Proxy->Meshes);
        return true;
    }

    static FTransform BonePose(const FReferenceSkeleton& Ref, int32 Index)
    {
        FTransform Pose = FTransform::Identity;
        while (Index != INDEX_NONE)
        {
            Pose *= Ref.GetRefBonePose()[Index];
            Index = Ref.GetParentIndex(Index);
        }
        return Pose;
    }

    struct FAttachment
    {
        FName Bone;
        int32 SourceIndex;
        bool bModifiesRig;
    };

    // Read child anchors from the installed parts before placing dependent meshes.
    // The base skeleton can describe a different barrel length or an optional adapter.
    static void PlaceAttachments(const FReferenceSkeleton& Rig, const TArray<FAttachment>& Bindings,
                                 TArray<FCrimeFactoryThumbnailMesh>& Out)
    {
        TMap<FName, FTransform> Anchors;
        const int32 AdapterIndex = Rig.FindBoneIndex("StockAdapter");
        if (AdapterIndex != INDEX_NONE)
        {
            Anchors.Add("StockAdapter", BonePose(Rig, AdapterIndex));
        }
        auto Publish = [&](int32 I, FName Name) {
            const auto& Ref = Out[I].SkeletalMesh->GetRefSkeleton();
            const int32 Index = Ref.FindBoneIndex(Name);
            if (Index != INDEX_NONE)
            {
                Anchors.Add(Name, BonePose(Ref, Index) * Out[I].Transform);
            }
        };
        auto Place = [&](int32 I, FName Target) {
            if (const FTransform* Parent = Anchors.Find(Target))
            {
                const auto& Ref = Out[I].SkeletalMesh->GetRefSkeleton();
                Out[I].Transform = BonePose(Ref, Bindings[I].SourceIndex).Inverse() * *Parent;
            }
        };
        for (int32 I = 0; I < Bindings.Num(); ++I)
        {
            const auto& B = Bindings[I];
            if (!B.bModifiesRig)
            {
                continue;
            }
            if (B.Bone == "Barrel")
            {
                Publish(I, "BarrelExtension");
                Publish(I, "FrontSight");
            }
            else if (B.Bone == "Body")
            {
                Publish(I, "ChargingHandle");
            }
            else if (B.Bone == "StockMount")
            {
                Publish(I, "StockAdapter");
            }
        }
        const bool Adapter = Bindings.ContainsByPredicate([](const auto& B) { return B.Bone == "StockAdapter"; });
        for (int32 I = 0; I < Bindings.Num(); ++I)
        {
            const auto& B = Bindings[I];
            if (B.Bone == "Stock" && !Adapter)
            {
                const auto& Ref = Out[I].SkeletalMesh->GetRefSkeleton();
                const int32 Socket = Ref.FindBoneIndex("StockAdapter");
                if (Socket != INDEX_NONE &&
                    BonePose(Ref, Socket).GetLocation().Equals(BonePose(Ref, B.SourceIndex).GetLocation(), 0.001))
                {
                    Place(I, "StockAdapter");
                }
            }
            else
            {
                Place(I, B.Bone);
            }
        }
    }

    static bool AddPart(FFields Part, USkeletalMesh* Rig, const FGameplayTagContainer& Tags,
                        TArray<FCrimeFactoryThumbnailMesh>& Out, FString& Error,
                        TArray<FAttachment>* Bindings = nullptr)
    {
        auto* Array = Part.Find<FArrayProperty>("ModularMeshes");
        auto* Inner = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
        if (!Inner)
        {
            return false;
        }
        FScriptArrayHelper Rows(Array, Array->ContainerPtrToValuePtr<void>(Part.Data));
        for (int32 I = 0; I < Rows.Num(); ++I)
        {
            FFields Row(Inner->Struct, Rows.GetRawPtr(I));
            if (!Tags.HasAll(Row.Value<FGameplayTagContainer>("SpawnOnlyIfAllTagsArePresent")) ||
                Tags.HasAny(Row.Value<FGameplayTagContainer>("DontSpawnIfTagIsPresent")))
            {
                continue;
            }

            // An inventory icon has no active gameplay visibility tags. Skip the
            // positive variants (ADS optics, speedloaders) before loading their meshes.
            if (auto* State = Row.Find<FBoolProperty>("bVisibilityTagState");
                State && State->GetPropertyValue_InContainer(Row.Data) &&
                Row.Value<FGameplayTag>("VisibilityTag").IsValid())
            {
                continue;
            }
            auto* Mesh = Cast<USkeletalMesh>(Row.Object("SkeletalMesh"));
            if (!Mesh)
            {
                Error = TEXT("Missing modular skeletal mesh");
                return false;
            }
            AddVisual(Mesh, Out);
            ApplyChannels(Part, Out.Last().PrimitiveData);
            ApplyChannels(Row, Out.Last().PrimitiveData);
            if (!Rig)
            {
                continue;
            }
            auto* Slot = Row.Object("SpawnSlot");
            FString SlotName = GetNameSafe(Slot);
            SlotName.RemoveFromStart(TEXT("SLOT_"));
            // Speedloader meshes represent the spare magazine during the reload animation.
            if (SlotName.Equals(TEXT("SpeedLoader"), ESearchCase::IgnoreCase))
            {
                continue;
            }
            FName Anchor(*SlotName);
            const auto& PartRef = Mesh->GetRefSkeleton();
            const auto& RigRef = Rig->GetRefSkeleton();
            if (auto* Bone = Row.Find<FNameProperty>("AttachBoneParentOverride"))
            {
                FName Override = Bone->GetPropertyValue_InContainer(Row.Data);
                // Some data requests an animation parent absent from the display rig.
                // In the reference pose the matching slot bones still define placement.
                if (!Override.IsNone() && RigRef.FindBoneIndex(Override) != INDEX_NONE)
                {
                    Anchor = Override;
                }
            }
            if (auto* Map = Row.Find<FMapProperty>("MapPartBoneToRigBone");
                Map && CastField<FNameProperty>(Map->KeyProp) && CastField<FNameProperty>(Map->ValueProp))
            {
                FScriptMapHelper Names(Map, Map->ContainerPtrToValuePtr<void>(Row.Data));
                if (const auto* Value = Names.FindValueFromHash(&Anchor))
                {
                    FName Mapped = *reinterpret_cast<const FName*>(Value);
                    if (RigRef.FindBoneIndex(Mapped) != INDEX_NONE)
                    {
                        Anchor = Mapped;
                    }
                }
            }
            int32 RigIndex = RigRef.FindBoneIndex(Anchor);
            int32 PartIndex = PartRef.FindBoneIndex(*SlotName);
            if (PartIndex == INDEX_NONE)
            {
                PartIndex = PartRef.FindBoneIndex(Anchor);
            }
            // HET5's foregrip is authored on Body and supplies the sight sockets.
            const bool BodyRail = Anchor == "ForeGrip" && RigIndex == INDEX_NONE &&
                                  PartRef.FindBoneIndex("Sight") != INDEX_NONE &&
                                  PartRef.FindBoneIndex("SightLarge") != INDEX_NONE;
            if (PartIndex == INDEX_NONE && (BodyRail || Anchor == "UpperReceiver" || Anchor == "LowerReceiver" ||
                                            Anchor == "Receiver" || PartRef.GetNum() == 2))
            {
                PartIndex = PartRef.FindBoneIndex("Body");
                RigIndex = RigRef.FindBoneIndex("Body");
            }
            if (SlotName == TEXT("Sight") && PartIndex == INDEX_NONE)
            {
                PartIndex = PartRef.FindBoneIndex("RearSight");
                if (PartIndex != INDEX_NONE)
                {
                    RigIndex = RigRef.FindBoneIndex("RearSight");
                }
            }
            if (PartIndex == INDEX_NONE && Anchor == "Bolt")
            {
                PartIndex = PartRef.FindBoneIndex("BoltRelease");
            }
            // The PD5 uses the VerticalGrip inventory slot for a ForeGrip attachment.
            if (Anchor == "VerticalGrip" && RigIndex == INDEX_NONE)
            {
                RigIndex = RigRef.FindBoneIndex("ForeGrip");
                if (PartIndex == INDEX_NONE)
                {
                    PartIndex = PartRef.FindBoneIndex("ForeGrip");
                }
            }
            // Some slot names describe an inventory category. Accept a unique shared
            // attachment bone below Body, never an arbitrary root or ambiguous match.
            if (RigIndex == INDEX_NONE || PartIndex == INDEX_NONE)
            {
                int32 Shared = INDEX_NONE;
                const int32 Body = PartRef.FindBoneIndex("Body");
                if (Body != INDEX_NONE)
                {
                    for (int32 J = 0; J < PartRef.GetNum(); ++J)
                    {
                        if (PartRef.GetParentIndex(J) != Body ||
                            RigRef.FindBoneIndex(PartRef.GetBoneName(J)) == INDEX_NONE)
                        {
                            continue;
                        }
                        if (Shared != INDEX_NONE)
                        {
                            Shared = INDEX_NONE;
                            break;
                        }
                        Shared = J;
                    }
                }
                if (Shared != INDEX_NONE)
                {
                    PartIndex = Shared;
                    RigIndex = RigRef.FindBoneIndex(PartRef.GetBoneName(Shared));
                }
            }
            if (RigIndex == INDEX_NONE || PartIndex == INDEX_NONE)
            {
                Error = TEXT("Missing rig anchor ") + Anchor.ToString();
                return false;
            }
            auto* Modifies = Row.Find<FBoolProperty>("bModifiesBaseMesh");
            Bindings->Add({RigRef.GetBoneName(RigIndex), PartIndex,
                           Modifies && Modifies->GetPropertyValue_InContainer(Row.Data)});
            Out.Last().Transform = BonePose(PartRef, PartIndex).Inverse() * BonePose(RigRef, RigIndex);
        }
        // Ammo and stat-only defaults can have no visual rows.
        return true;
    }

    static bool Weapon(FFields WeaponData, bool Melee, TArray<FCrimeFactoryThumbnailMesh>& Out, FString& Error)
    {
        Error = TEXT("No renderable default weapon configuration");
        auto* Map = WeaponData.Find<FMapProperty>("ModularConfiguration");
        auto* Value = Map ? CastField<FStructProperty>(Map->ValueProp) : nullptr;
        if (!Value)
        {
            return false;
        }
        FScriptMapHelper Slots(Map, Map->ContainerPtrToValuePtr<void>(WeaponData.Data));
        TArray<UObject*> Defaults;
        auto Tags = WeaponData.Value<FGameplayTagContainer>("WeaponPartsTags");
        TArray<FCrimeFactoryThumbnailMesh> Templates;
        if (!Melee)
        {
            AddVisual(WeaponData.Object("EquippableClass"), Templates);
        }
        auto* Rig = Templates.FindByPredicate([](const auto& T) { return T.SkeletalMesh != nullptr; });

        for (int32 I = 0; I < Slots.GetMaxIndex(); ++I)
        {
            if (!Slots.IsValidIndex(I))
            {
                continue;
            }
            FFields Slot(Value->Struct, Slots.GetValuePtr(I));
            if (!Slot.Find<FObjectPropertyBase>("DefaultPart"))
            {
                return false;
            }
            if (auto* Part = Slot.Object("DefaultPart"))
            {
                Defaults.AddUnique(Part);
                Tags.AppendTags(FFields(Part).Value<FGameplayTagContainer>("AddTagToWeapon"));
                if (auto* Key = CastField<FObjectPropertyBase>(Map->KeyProp))
                {
                    if (auto* SlotData = Key->GetObjectPropertyValue(Slots.GetKeyPtr(I)))
                    {
                        Tags.AddTag(FFields(SlotData).Value<FGameplayTag>("SlotWhenEquippedTag"));
                    }
                }
            }
        }
        if (!Melee && Defaults.IsEmpty() && !Templates.IsEmpty())
        {
            // Non-modular AI and turret classes already contain the complete visual.
            Out = MoveTemp(Templates);
            return true;
        }
        if (!Rig && !Melee)
        {
            Error = TEXT("Missing equippable rig");
            return false;
        }
        TArray<FAttachment> Bindings;
        for (auto* Part : Defaults)
        {
            Error = TEXT("No matching modular mesh");
            if (!AddPart(FFields(Part), Melee ? nullptr : Rig->SkeletalMesh.Get(), Tags, Out, Error, &Bindings))
            {
                Error += TEXT(" in ") + Part->GetName();
                return false;
            }
        }
        if (!Melee)
        {
            PlaceAttachments(Rig->SkeletalMesh->GetRefSkeleton(), Bindings, Out);
        }
        if (Out.IsEmpty())
        {
            Error = TEXT("No visible default weapon parts");
        }
        return !Out.IsEmpty();
    }

    static bool HasDataClass(const UObject* Source, FName Name)
    {
        for (auto* Type = Source ? Source->GetClass() : nullptr; Type; Type = Type->GetSuperClass())
        {
            if (Type->GetFName() == Name)
            {
                return true;
            }
        }
        return false;
    }

    bool IsHeister(const UObject* Source)
    {
        return HasDataClass(Source, "SBZPlayerCharacterData");
    }
    bool IsSprayCan(const UObject* Source)
    {
        return HasDataClass(Source, "SBZSprayCanData");
    }

    static bool AddSuit(FFields Data, const FFields* Character, TArray<FCrimeFactoryThumbnailMesh>& Out)
    {
        if (auto* Map = Data.Find<FMapProperty>("SuitBaseVariants"))
        {
            auto* Size = Character ? Character->Find<FProperty>("SizeCategory") : nullptr;
            auto* Owner = Character ? Character->Data : Data.Data;
            auto* Value = CastField<FStructProperty>(Map->ValueProp);
            if (!Value)
            {
                return false;
            }
            FScriptMapHelper Variants(Map, Map->ContainerPtrToValuePtr<void>(Data.Data));
            auto FindSize = [&]() -> uint8* {
                if (!Size || !Map->KeyProp->SameType(Size))
                {
                    return nullptr;
                }
                return Variants.FindValueFromHash(Size->ContainerPtrToValuePtr<void>(Owner));
            };
            auto* Row = FindSize();
            if (!Row)
            {
                Size = Data.Find<FProperty>("DefaultSizeCategory");
                Owner = Data.Data;
                Row = FindSize();
            }
            if (!Row)
            {
                return false;
            }
            const auto* Enum = CastField<FEnumProperty>(Size);
            const auto* Byte = CastField<FByteProperty>(Size);
            UEnum* Names = Enum ? Enum->GetEnum() : (Byte ? Byte->Enum.Get() : nullptr);
            const FNumericProperty* Number = Enum ? Enum->GetUnderlyingProperty() : Byte;
            const bool Female = Names && Number &&
                                Names->GetNameStringByValue(Number->GetUnsignedIntPropertyValue(
                                    Size->ContainerPtrToValuePtr<void>(Owner))) == TEXT("Female");
            FFields Variant(Value->Struct, Row);
            if (!AddVisual(Variant.Object("SkeletalMesh3P"), Out))
            {
                return false;
            }
            ApplySuitMaterials(Data, Variant, Female, Out.Last());
            ApplyChannels(Variant, Out.Last().PrimitiveData);
            if (Character)
            {
                ApplyChannels(Data, Out.Last().PrimitiveData);
            }
            return true;
        }

        return false;
    }

    static UMaterialInterface* PreviewCharacterMaterial(UMaterialInterface* Skin)
    {
        // The gameplay visibility switch hides the hair cards in a preview scene.
        // Use the standard hair shader with the original instance's maps and colours.
        if (auto* Hair = Cast<UMaterialInstance>(Skin))
        {
            if (Hair->Parent && Hair->Parent->GetFName() == "MM_HeisterHair_HideAndShow")
            {
                if (auto* Base = LoadObject<UMaterialInterface>(
                        nullptr, TEXT("/Game/MasterMaterial/Character/MM_HeisterHair.MM_HeisterHair")))
                {
                    auto* Visible = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
                    Visible->CopyParameterOverrides(Hair);
                    Visible->EnsureIsComplete();
                    return Visible;
                }
            }
        }
        UTexture* Albedo = nullptr;
        if (!Skin || !Skin->GetTextureParameterValue(FMaterialParameterInfo("Head Albedo Texture"), Albedo) || !Albedo)
        {
            return Skin;
        }

        // The cooked skin shader depends on gameplay state. Share a transient lit
        // graph across portraits, with per-character texture overrides.
        UTexture* Packed = nullptr;
        Skin->GetTextureParameterValue(FMaterialParameterInfo("Head R(DetailMask)G(AO)B(SS)"), Packed);
        const auto Sampler =
            Packed ? UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Packed) : SAMPLERTYPE_Color;
        static TMap<int32, TWeakObjectPtr<UMaterial>> Graphs;
        auto& Cached = Graphs.FindOrAdd(Packed ? int32(Sampler) : -1);
        UMaterial* Parent = Cached.Get();
        if (!Parent)
        {
            Parent = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
            Parent->bUsedWithSkeletalMesh = true;
            auto AddMap = [&](FName Name, UTexture* Texture, EMaterialSamplerType Type) {
                auto* Node = NewObject<UMaterialExpressionTextureSampleParameter2D>(Parent);
                Node->ParameterName = Name;
                Node->Texture = Texture;
                Node->SamplerType = Type;
                Parent->GetExpressionCollection().AddExpression(Node);
                return Node;
            };
            auto* Flat = LoadObject<UTexture>(
                nullptr, TEXT("/Engine/EngineMaterials/BaseFlattenNormalMap.BaseFlattenNormalMap"));
            // PD3 stores the skin region in horizontal eighths of UV1. The
            // textures themselves use UV0, even on a single shared material slot.
            auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Parent);
            UV->CoordinateIndex = 1;
            auto* Region = NewObject<UMaterialExpressionComponentMask>(Parent);
            Region->Input.Connect(0, UV);
            Region->R = true;
            Region->G = Region->B = Region->A = false;
            Parent->GetExpressionCollection().AddExpression(UV);
            Parent->GetExpressionCollection().AddExpression(Region);
            auto Select = [&](float Split, UMaterialExpression* Low, UMaterialExpression* High, int32 LowOutput,
                              int32 HighOutput) {
                auto* Branch = NewObject<UMaterialExpressionIf>(Parent);
                Branch->A.Connect(0, Region);
                Branch->ConstB = Split;
                Branch->ALessThanB.Connect(LowOutput, Low);
                Branch->AGreaterThanB.Connect(HighOutput, High);
                Branch->AEqualsB.Connect(HighOutput, High);
                Parent->GetExpressionCollection().AddExpression(Branch);
                return Branch;
            };
            auto Regions = [&](UMaterialExpression* Head, UMaterialExpression* Body, UMaterialExpression* Extra,
                               int32 Output = 0) {
                return Select(.125f, Head, Select(.25f, Body, Extra, Output, Output), Output, 0);
            };
            auto* H = AddMap("HeadColor", Albedo, SAMPLERTYPE_Color);
            auto* B = AddMap("BodyColor", Albedo, SAMPLERTYPE_Color);
            auto* E = AddMap("ExtraColor", Albedo, SAMPLERTYPE_Color);
            auto* Color = Regions(H, B, E);
            auto* Data = Parent->GetEditorOnlyData();
            Data->BaseColor.Connect(0, Color);
            if (Flat)
            {
                Data->Normal.Connect(0, Regions(AddMap("HeadNormal", Flat, SAMPLERTYPE_Normal),
                                                AddMap("BodyNormal", Flat, SAMPLERTYPE_Normal),
                                                AddMap("ExtraNormal", Flat, SAMPLERTYPE_Normal)));
            }

            auto Parameter = [&](FName Name) {
                auto* Node = NewObject<UMaterialExpressionVectorParameter>(Parent);
                Node->ParameterName = Name;
                Parent->GetExpressionCollection().AddExpression(Node);
                return Node;
            };
            auto* Roughness = NewObject<UMaterialExpressionScalarParameter>(Parent);
            Roughness->ParameterName = "SkinRoughness";
            Roughness->DefaultValue = .62f;
            Parent->GetExpressionCollection().AddExpression(Roughness);

            auto* Response = NewObject<UMaterialExpressionCustom>(Parent);
            Response->OutputType = CMOT_Float3;
            Response->Inputs.Reset();
            auto Input = [&](FName Name, UMaterialExpression* Node) {
                auto& Pin = Response->Inputs.AddDefaulted_GetRef();
                Pin.InputName = Name;
                Pin.Input.Connect(0, Node);
            };
            Input("Baseline", Roughness);
            Input("PackedRoughness", Regions(H, B, E, 4));
            Input("Limits", Regions(Parameter("HeadLimits"), Parameter("BodyLimits"), Parameter("ExtraLimits")));
            Input("Scatter", Regions(Parameter("HeadScatter"), Parameter("BodyScatter"), Parameter("ExtraScatter")));
            auto Channel = [&](UMaterialExpression* Source, int32 Index) {
                auto* Node = NewObject<UMaterialExpressionComponentMask>(Parent);
                Node->Input.Connect(0, Source);
                Node->R = Index == 0;
                Node->G = Index == 1;
                Node->B = Index == 2;
                Node->A = false;
                Parent->GetExpressionCollection().AddExpression(Node);
                return Node;
            };
            if (Packed)
            {
                auto* Mask = Regions(AddMap("HeadMask", Packed, Sampler), AddMap("BodyMask", Packed, Sampler),
                                     AddMap("ExtraMask", Packed, Sampler));
                Input("SkinMask", Mask);
                Data->AmbientOcclusion.Connect(0, Channel(Mask, 1));
                Parent->SetShadingModel(MSM_Subsurface);
                auto* Tint = NewObject<UMaterialExpressionMultiply>(Parent);
                Tint->A.Connect(0, Color);
                Tint->B.Connect(0, Channel(Response, 2));
                Parent->GetExpressionCollection().AddExpression(Tint);
                Data->SubsurfaceColor.Connect(0, Tint);
            }
            // BCR alpha carries roughness. SAS green and blue encode AO and scattering.
            Response->Code = Packed ? TEXT("") : TEXT("float3 SkinMask = float3(0,1,0);\n");
            Response->Code += TEXT("float rough = lerp(Limits.x,Limits.y,PackedRoughness);\n")
                TEXT("float amount = lerp(Scatter.x,Scatter.y,SkinMask.b);\n")
                    TEXT("return float3(clamp(Baseline + (rough - 0.5)*0.6,0.1,1.0), Limits.z, amount * "
                         "lerp(1.0,SkinMask.g,Scatter.z));");
            Parent->GetExpressionCollection().AddExpression(Response);
            Data->Roughness.Connect(0, Channel(Response, 0));
            Data->Specular.Connect(0, Channel(Response, 1));
            Parent->PreEditChange(nullptr);
            Parent->PostEditChange();
            Parent->EnsureIsComplete();
            Cached = Parent;
        }
        auto* Preview = UMaterialInstanceDynamic::Create(Parent, GetTransientPackage());
        auto Bind = [&](FName Parameter, FName Source, UTexture* Fallback = nullptr) {
            UTexture* Map = nullptr;
            if (!Skin->GetTextureParameterValue(FMaterialParameterInfo(Source), Map) || !Map)
            {
                Map = Fallback;
            }
            if (Map)
            {
                Preview->SetTextureParameterValue(Parameter, Map);
            }
            return Map;
        };
        auto Scalar = [&](FName Name, float Default) {
            float Value;
            return Skin->GetScalarParameterValue(FMaterialParameterInfo(Name), Value) && FMath::IsFinite(Value)
                       ? Value
                       : Default;
        };
        UTexture* Body = Albedo;
        UTexture* Normal = nullptr;
        UTexture* Mask = Packed;
        auto BindRegion = [&](FString Prefix, FString Source) {
            auto* Map = Bind(*(Prefix + TEXT("Color")), *(Source + TEXT(" Albedo Texture")), Body);
            auto* N = Bind(*(Prefix + TEXT("Normal")), *(Source + TEXT(" Normal")), Normal);
            auto* M =
                Packed ? Bind(*(Prefix + TEXT("Mask")), *(Source + TEXT(" R(DetailMask)G(AO)B(SS)")), Mask) : nullptr;
            if (Prefix == TEXT("Body"))
            {
                Body = Map;
                Normal = N;
                Mask = M;
            }
            // Only BCR assets declare a roughness channel. For BC use a neutral range.
            const bool HasRoughness = Map->GetName().EndsWith(TEXT("_BCR"));
            const float Min = HasRoughness ? Scalar(*(Source + TEXT(" RoughnesMin")), 0.f) : .5f;
            const float Max = HasRoughness ? Scalar(*(Source + TEXT(" RoughnesMax")), 1.f) : .5f;
            const float Reflect = Scalar(*(Source + TEXT(" Base Reflect Fraction")), .05f);
            Preview->SetVectorParameterValue(*(Prefix + TEXT("Limits")),
                                             FLinearColor(Min, Max, FMath::Clamp(Reflect / .08f * .45f, 0.f, .4f)));
            Preview->SetVectorParameterValue(*(Prefix + TEXT("Scatter")),
                                             FLinearColor(Scalar(*(Source + TEXT(" ScatteringMin")), 0.f),
                                                          Scalar(*(Source + TEXT(" ScatteringMax")), 1.f),
                                                          Scalar("AO intensity", .3f)));
        };
        BindRegion(TEXT("Head"), TEXT("Head"));
        BindRegion(TEXT("Body"), TEXT("Body"));
        BindRegion(TEXT("Extra"), TEXT("Extra slot"));
        Preview->EnsureIsComplete();
        return Preview;
    }

    static void ApplyMaskPaint(FCrimeFactoryThumbnailMesh& Mesh)
    {
        if (!Mesh.SkeletalMesh || Mesh.SkeletalMesh->GetMaterials().IsEmpty())
        {
            return;
        }
        UMaterialInterface* Base = Mesh.Materials.IsEmpty()
                                       ? Mesh.SkeletalMesh->GetMaterials()[0].MaterialInterface.Get()
                                       : Mesh.Materials[0].Get();
        if (!Base || !Base->GetName().Contains(TEXT("mold")))
        {
            return;
        }
        // Retail defaults pair a blank mould with a painted mask in the same folder.
        TArray<FAssetData> Assets;
        auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
        Registry.GetAssetsByPath(FName(*FPackageName::GetLongPackagePath(Base->GetPackage()->GetName())), Assets);
        const FAssetData* Paint = nullptr;
        for (const auto& Asset : Assets)
        {
            FString Name = Asset.AssetName.ToString();
            if (Asset.AssetClassPath.GetAssetName() != "MaterialInstanceConstant" || !Name.Contains(TEXT("_mask")) ||
                Name.Contains(TEXT("mold")))
            {
                continue;
            }
            if (Paint)
            {
                return;
            }
            Paint = &Asset;
        }
        if (Paint)
        {
            if (auto* Material = Cast<UMaterialInterface>(Paint->GetAsset()))
            {
                if (Mesh.Materials.IsEmpty())
                {
                    Mesh.Materials.Add(Material);
                }
                else
                {
                    Mesh.Materials[0] = Material;
                }
            }
        }
    }

    static bool Heister(FFields Character, bool Masked, TArray<FCrimeFactoryThumbnailMesh>& Out, FString& Error)
    {
        auto* Body = Cast<USkeletalMesh>(Character.Object("SkeletalMesh"));
        if (!Body)
        {
            Error = TEXT("Missing heister skeletal mesh");
            return false;
        }
        AddVisual(Body, Out);
        for (const auto& Slot : Body->GetMaterials())
        {
            Out[0].Materials.Add(PreviewCharacterMaterial(Slot.MaterialInterface));
        }
        auto* Suit = Character.Object("DefaultSuitBaseData");
        if (!Suit || !AddSuit(FFields(Suit), &Character, Out))
        {
            Error = TEXT("Missing default suit or size variant");
            return false;
        }
        if (Masked)
        {
            auto* Asset = Character.Object("DefaultMaskData");
            if (!Asset)
            {
                Error = TEXT("No default mask assigned");
                return false;
            }
            FFields Mask(Asset);
            auto* Name = Mask.Find<FNameProperty>("AttachSocket3P");
            const FName Attach = Name ? Name->GetPropertyValue_InContainer(Asset) : NAME_None;
            auto* Socket = Body->FindSocket(Attach);
            const auto& Ref = Body->GetRefSkeleton();
            const int32 Index = Ref.FindBoneIndex(Socket ? Socket->BoneName : Attach);
            if (Index == INDEX_NONE)
            {
                Error = TEXT("Missing mask socket ") + Attach.ToString();
                return false;
            }
            FTransform Mount = BonePose(Ref, Index);
            if (Socket)
            {
                Mount = Socket->GetSocketLocalTransform() * Mount;
            }
            const int32 Start = Out.Num();
            // Default mask actors carry the finished paint, while the mould is a blank.
            if (!AddVisual(Mask.Object("MaskClass"), Out))
            {
                UObject* Mould = Mask.Object("Mould");
                FFields Geometry(Mould ? Mould : Asset);
                if (!AddVisual(Geometry.Object("SkeletalMesh"), Out))
                {
                    Error = TEXT("Missing default mask mesh");
                    return false;
                }
                AddVisual(Geometry.Object("StrapMesh"), Out);
            }
            for (int32 I = Start; I < Out.Num(); ++I)
            {
                ApplyMaskPaint(Out[I]);
                Out[I].Transform *= Mount;
                ApplyChannels(Mask, Out[I].PrimitiveData);
            }
        }
        // Orient the entire assembly together for the standard inventory camera.
        for (auto& Part : Out)
        {
            Part.Transform *= FTransform(FRotator(0, 230, 0));
        }
        return true;
    }

    static bool SprayCan(FFields Data, TArray<FCrimeFactoryThumbnailMesh>& Out, FString& Error)
    {
        auto* Can = LoadObject<UStaticMesh>(
            nullptr, TEXT("/Game/Environment/_Common/Prop/Misc/SprayCan_01/SprayCan_01.SprayCan_01"));
        if (!Can)
        {
            Error = TEXT("SprayCan_01 mesh unavailable");
            return false;
        }
        auto* Parent = Can->GetMaterial(0);
        if (!Parent)
        {
            Error = TEXT("Spray can material unavailable");
            return false;
        }
        auto* Paint = UMaterialInstanceDynamic::Create(Parent, GetTransientPackage());
        auto Scalar = [&](FName Name) {
            auto* Field = Data.Find<FFloatProperty>(Name);
            return Field ? Field->GetPropertyValue_InContainer(Data.Data) : 0.f;
        };
        // MI_SprayCan_01 has a paintable body and preserves the original cap
        // and nozzle. Its first paint layer uses SPCT with four palette colours.
        auto* Pattern = Cast<UTexture>(Data.Object("SPCT"));
        Paint->SetScalarParameterValue("UseSPC00", 1.f);
        Paint->SetScalarParameterValue("UseSPCT00", Pattern ? 1.f : 0.f);
        Paint->SetScalarParameterValue("MetallicSPC00", Scalar("SprayCanMetallic"));
        Paint->SetScalarParameterValue("RoughnessSPC00", Scalar("SprayCanRoughness"));
        Paint->SetVectorParameterValue("BaseColorSPC00", Data.Value<FLinearColor>("SprayCanColor"));
        if (Pattern)
        {
            Paint->SetTextureParameterValue("SPCT", Pattern);
            Paint->SetScalarParameterValue("SPCT00Size", Scalar("SPCTSize"));
            Paint->SetScalarParameterValue("SPCT00Rotation", Scalar("SPCTRotation"));
            for (int32 I = 0; I < 4; ++I)
            {
                Paint->SetVectorParameterValue(*FString::Printf(TEXT("SPCT00Color%02d"), I),
                                               Data.Value<FLinearColor>(*FString::Printf(TEXT("SPCT%02dColor"), I)));
            }
        }
        Paint->EnsureIsComplete();
        AddVisual(Can, Out);
        Out.Last().Materials.Add(Paint);
        return true;
    }

    static bool ResolveVisual(UObject* Source, TArray<FCrimeFactoryThumbnailMesh>& Out, FString& Error)
    {
        Error = TEXT("Asset failed to load");
        if (!Source)
        {
            return false;
        }
        Error = TEXT("No supported display mesh or actor template for ") + Source->GetName();
        if (Source->IsA<UBlueprint>() || Source->IsA<UClass>() || Source->IsA<UStaticMesh>() ||
            Source->IsA<USkeletalMesh>())
        {
            return AddVisual(Source, Out);
        }
        FFields Data(Source);
        bool Melee = false;
        for (auto* Class = Source->GetClass(); Class; Class = Class->GetSuperClass())
        {
            Melee |= Class->GetFName() == "SBZMeleeWeaponData";
            if (Class->GetFName() == "SBZBaseWeaponData")
            {
                if (!Melee)
                {
                    return Weapon(Data, false, Out, Error);
                }
                // Single-body melee items store the visible mesh in their default part.
                if (Weapon(Data, true, Out, Error))
                {
                    return true;
                }
                if (Out.Num())
                {
                    return false;
                }
                break;
            }
        }
        if (Data.Find<FArrayProperty>("ModularMeshes"))
        {
            if (AddPart(Data, nullptr, {}, Out, Error) && Out.Num())
            {
                return true;
            }
            if (Out.Num())
            {
                return false;
            }
        }
        if (auto* Nested = Data.Object("MeshData"))
        {
            Data = FFields(Nested);
        }
        if (Data.Find<FMapProperty>("SuitBaseVariants"))
        {
            return AddSuit(Data, nullptr, Out);
        }
        for (FName Field : {FName("SkeletalMesh"), FName("SkeletalMesh3P"), FName("StaticMesh"), FName("Mesh"),
                            FName("WeaponCharmClass"), FName("MaskClass"), FName("ThrowableClass"),
                            FName("PrimaryToolClass"), FName("GadgetClass"), FName("ActorToSpawn"),
                            FName("PreviewEquippableClass"), FName("EquippableClass"), FName("SkeletalMesh1P")})
        {
            if (!AddVisual(Data.Object(Field), Out))
            {
                continue;
            }
            ApplyVariation(Data, Out[0].PrimitiveData);
            if (Data.Data != Source)
            {
                ApplyChannels(Data, Out[0].PrimitiveData);
            }
            if (auto* Material = Cast<UMaterialInterface>(Data.Object("OverrideMaterial")))
            {
                Out[0].Materials.Add(Material);
            }
            if (auto* Array = Data.Find<FArrayProperty>("OverrideMaterials"))
            {
                if (auto* Inner = CastField<FObjectProperty>(Array->Inner))
                {
                    FScriptArrayHelper Slots(Array, Array->ContainerPtrToValuePtr<void>(Data.Data));
                    for (int32 I = 0; I < Slots.Num(); ++I)
                    {
                        Out[0].Materials.Add(
                            Cast<UMaterialInterface>(Inner->GetObjectPropertyValue(Slots.GetRawPtr(I))));
                    }
                }
            }
            return true;
        }
        return false;
    }

    bool Resolve(UObject* Source, TArray<FCrimeFactoryThumbnailMesh>& Out, FString& Error, bool Masked)
    {
        if (IsSprayCan(Source))
        {
            return SprayCan(FFields(Source), Out, Error);
        }
        if (IsHeister(Source))
        {
            return Heister(FFields(Source), Masked, Out, Error);
        }
        if (!ResolveVisual(Source, Out, Error))
        {
            return false;
        }
        if (auto* BP = Cast<UBlueprint>(Source))
        {
            Source = BP->GeneratedClass;
        }
        if (auto* Class = Cast<UClass>(Source))
        {
            Source = Class->GetDefaultObject();
        }
        if (Source)
        {
            for (auto& Mesh : Out)
            {
                ApplyChannels(FFields(Source), Mesh.PrimitiveData);
            }
        }
        return true;
    }
}
