using Velopack;

namespace GoffLauncher;

public static class Program
{
    [STAThread]
    public static int Main(string[] args)
    {
        // Velopack handles install, update and uninstall hooks before any window opens.
        VelopackApp.Build().Run();
        // Without a window (for servers and tests):  GoffLauncher.exe --update-only [--dir <folder>] [--log <file>]
        if (args.Contains("--update-only")) return UpdateOnly(args).GetAwaiter().GetResult();
        var app = new App();
        app.InitializeComponent();
        return app.Run();
    }

    static string? Arg(string[] a, string name) { int i = Array.IndexOf(a, name); return i >= 0 && i + 1 < a.Length ? a[i + 1] : null; }

    static async Task<int> UpdateOnly(string[] args)
    {
        var settings = LauncherSettings.Load();
        var dir = Arg(args, "--dir") ?? settings.InstallDir;
        using var log = new StreamWriter(Arg(args, "--log") ?? Path.Combine(dir, "..", "launcher.log"), false) { AutoFlush = true };
        try
        {
            var release = await Updater.LatestAsync(settings.IncludePrerelease, CancellationToken.None);
            if (release == null) { log.WriteLine("No release found."); return 2; }
            var updater = new Updater(dir);
            log.WriteLine($"Installed {updater.InstalledVersion ?? "none"}, latest {release.Version}");
            double last = -1;
            var progress = new Progress<(double Fraction, string Text)>(p => { if (p.Fraction - last >= .1 || p.Fraction == 1) { last = p.Fraction; log.WriteLine($"{p.Fraction:P0} {p.Text}"); } });
            long got = await updater.InstallAsync(release, progress, CancellationToken.None);
            await Task.Delay(300);
            log.WriteLine($"Done. Downloaded {got / 1e6:F1} MB.");
            return 0;
        }
        catch (Exception e) { log.WriteLine("FAILED: " + e.Message); return 1; }
    }
}
