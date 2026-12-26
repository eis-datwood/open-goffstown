using System.Text.Json;

namespace GoffLauncher;

public sealed class LauncherSettings
{
    public string InstallDir { get; set; } = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OpenGoffstown", "game");
    public bool IncludePrerelease { get; set; } = true;   // until there is a stable release
    public string PlayerName { get; set; } = "";          // empty: the game picks PlayerNNNN
    public string ExtraArgs { get; set; } = "";
    public string ServerName { get; set; } = "Open Goffstown";

    static string FilePath => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OpenGoffstown", "launcher.json");

    public static LauncherSettings Load()
    {
        try { if (File.Exists(FilePath)) return JsonSerializer.Deserialize<LauncherSettings>(File.ReadAllText(FilePath)) ?? new(); }
        catch (Exception) { }
        return new();
    }
    public void Save()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(FilePath)!);
        File.WriteAllText(FilePath, JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true }));
    }
}
