// Copyright 1998-2018 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class CrimeFactory : ModuleRules
{
	public CrimeFactory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bLegacyPublicIncludePaths = false;

		PublicDependencyModuleNames.AddRange(new[] {
			"Core",
			"CoreUObject",
			"Engine",
			"Projects",
			"Slate",
			"SlateCore",
			"UnrealEd",
			"ExternalImagePicker",
			"PropertyEditor",
			"PluginBrowser",
			"ContentBrowser",
			"ContentBrowserData",
			"DeveloperSettings",
			"DataValidation",
		});
		
		PrivateDependencyModuleNames.AddRange(new[] {
			"Json",
			"Localization",
			"InputCore",
			"LevelEditor",
			"EditorStyle",
			"EditorFramework",
			"RenderCore",
			"ImageCore",
			"ImageWrapper",
			"RHI",
			"OutputLog",
			"DesktopPlatform",
			"AssetRegistry",
            "CollectionManager",
			"AssetTools",
			"EditorScriptingUtilities",
			"ApplicationCore",
			"PluginUtils",
			"ToolMenus",
			"Settings",
			"GameplayTags",
			"GameplayTagsEditor",
			"UMG",
			"UMGEditor"
		});
	}
}
