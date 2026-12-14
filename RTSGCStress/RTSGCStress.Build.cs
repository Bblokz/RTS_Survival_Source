using UnrealBuildTool;

public class RTSGCStress : ModuleRules
{
    public RTSGCStress(ReadOnlyTargetRules Target) : base(Target)
    {
        if (Target.Name != "RTS_SurvivalShippingGCStress")
        {
            throw new BuildException("RTSGCStress is exclusive to the GC stress target");
        }
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "RTS_Survival",
            "Niagara", "AsyncTickPhysics", "Slate", "SlateCore", "ProtoAnimatedText",
            "EnhancedInput", "ProceduralMeshComponent"
        });
    }
}
