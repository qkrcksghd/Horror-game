// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Horror_Game : ModuleRules
{
	public Horror_Game(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			// FSlateDrawElement, used to draw the analyzer's waveform
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			// AnimationCore::SolveTwoBoneIK, which bends the NPCs' legs onto a lengthened stride
			"AnimationCore",
			// AInstancedFoliageActor: the car clears the grass from under its drive
			"Foliage"
		});

		PublicIncludePaths.AddRange(new string[] {
			"Horror_Game",
			"Horror_Game/Variant_Platforming",
			"Horror_Game/Variant_Platforming/Animation",
			"Horror_Game/Variant_Combat",
			"Horror_Game/Variant_Combat/AI",
			"Horror_Game/Variant_Combat/Animation",
			"Horror_Game/Variant_Combat/Gameplay",
			"Horror_Game/Variant_Combat/Interfaces",
			"Horror_Game/Variant_Combat/UI",
			"Horror_Game/Variant_SideScrolling",
			"Horror_Game/Variant_SideScrolling/AI",
			"Horror_Game/Variant_SideScrolling/Gameplay",
			"Horror_Game/Variant_SideScrolling/Interfaces",
			"Horror_Game/Variant_SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
