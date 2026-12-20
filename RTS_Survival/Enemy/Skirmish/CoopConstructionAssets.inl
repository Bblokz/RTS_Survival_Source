// Co-op hosts load every class the planner can build before the match starts. These native class strings
// are invisible to the manifest's property scan and would otherwise load during battle.
void GatherCoopConstructionAssets(TSet<FSoftObjectPath>& Paths)
{
	for (const FRecipe& Recipe : Recipes)
	{
		Paths.Add(FSoftObjectPath(GetRecipeClassPath(Recipe)));
	}
	Paths.Add(FSoftObjectPath(GetRecipeClassPath(OutpostRecipe)));
	Paths.Add(FSoftObjectPath(ExpansionTruckClass));
}
