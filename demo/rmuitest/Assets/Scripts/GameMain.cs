using Lemon;

public static class GameMain
{
    public static void Configure()
    {
        Lemon.Behaviours.Register<InputMoverBehaviour>();
        Lemon.Behaviours.Register<SpawnerBehaviour>();
        Lemon.Behaviours.Register<UiKitMenu>();
        Lemon.Behaviours.Register<UiKitPause>();
        Lemon.Behaviours.Register<UiKitHud>();
        Lemon.Behaviours.Register<UiKitDialog>();
        Lemon.Behaviours.Register<UiKitItems>();
        Lemon.Behaviours.Register<SkillTreeController>();
    }
}
