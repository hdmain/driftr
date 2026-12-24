using UnrealBuildTool;
public class Driftr : ModuleRules
{
	public Driftr(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore",
			"ProceduralMeshComponent", "AudioMixer", "SignalProcessing",
			"MeshDescription", "StaticMeshDescription", "RenderCore", "RHI", "PhysicsCore", "ApplicationCore"
		});
		if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.AddRange(new string[] { "winmm.lib", "ws2_32.lib", "dinput8.lib", "dxguid.lib" });
	}
}
