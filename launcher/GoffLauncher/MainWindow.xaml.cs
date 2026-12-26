using System.Diagnostics;
using System.Windows;
using Velopack;
using Velopack.Sources;

namespace GoffLauncher;

public partial class MainWindow : Window
{
    readonly LauncherSettings _settings = LauncherSettings.Load();
    Updater _updater;
    ReleaseInfo? _latest;
    readonly CancellationTokenSource _cts = new();
    bool _busy;

    public MainWindow()
    {
        InitializeComponent();
        _updater = new Updater(_settings.InstallDir);
        Loaded += async (_, _) => await StartAsync();
        Closed += (_, _) => _cts.Cancel();
    }

    void SetBusy(bool busy)
    {
        _busy = busy;
        PlayButton.IsEnabled = !busy && _updater.InstalledRun != null;
        ServerButton.IsEnabled = PlayButton.IsEnabled;
        RepairButton.IsEnabled = !busy;
    }

    void Status(string text) => StatusText.Text = text;

    async Task StartAsync()
    {
        SetBusy(true);
        await UpdateLauncherAsync();
        await CheckGameAsync(forceVerify: false);
    }

    // The launcher updates itself (Velopack, from this repository's releases) when it was installed by the setup program.
    async Task UpdateLauncherAsync()
    {
        try
        {
            var mgr = new UpdateManager(new GithubSource($"https://github.com/{Updater.Repo}", null, _settings.IncludePrerelease));
            if (!mgr.IsInstalled) return;
            Status("Checking for a launcher update...");
            var update = await mgr.CheckForUpdatesAsync();
            if (update == null) return;
            Status($"Updating the launcher to {update.TargetFullRelease.Version}...");
            await mgr.DownloadUpdatesAsync(update, p => Dispatcher.Invoke(() => Bar.Value = p / 100.0));
            mgr.ApplyUpdatesAndRestart(update);
        }
        catch (Exception e) { Debug.WriteLine(e); }   // offline or no launcher release yet: carry on
    }

    async Task CheckGameAsync(bool forceVerify)
    {
        SetBusy(true);
        Bar.Value = 0;
        try
        {
            Status("Checking for a new version...");
            _latest = await Updater.LatestAsync(_settings.IncludePrerelease, _cts.Token);
        }
        catch (Exception e) when (e is not OperationCanceledException)
        {
            _latest = null;
            Status(_updater.InstalledRun != null ? "Could not reach GitHub. You can still play the installed version." : "Could not reach GitHub, and nothing is installed yet.");
        }
        var have = _updater.InstalledVersion;
        VersionText.Text = _latest == null ? $"Installed: {have ?? "none"}"
            : $"Installed: {have ?? "none"}    Latest: {_latest.Version}{(_latest.Prerelease ? " (pre-release)" : "")}";
        NotesText.Text = _latest == null ? "" : (string.IsNullOrWhiteSpace(_latest.Notes) ? $"Open Goffstown {_latest.Version}" : _latest.Notes);
        if (_latest != null && (forceVerify || have != _latest.Version))
        {
            try
            {
                var progress = new Progress<(double Fraction, string Text)>(p => { Bar.Value = p.Fraction; Status(p.Text); });
                await _updater.InstallAsync(_latest, progress, _cts.Token);
                VersionText.Text = $"Installed: {_latest.Version}    Latest: {_latest.Version}";
                Status("Up to date. Ready to play.");
            }
            catch (OperationCanceledException) { return; }
            catch (Exception e) { Status("Update failed: " + e.Message); }
        }
        else if (_latest != null) { Bar.Value = 1; Status("Up to date. Ready to play."); }
        SetBusy(false);
    }

    void Launch(bool server)
    {
        var run = _updater.InstalledRun;
        if (run == null) { Status("Nothing is installed yet."); return; }
        var exe = Path.Combine(_settings.InstallDir, run.Replace('/', Path.DirectorySeparatorChar));
        if (!File.Exists(exe)) { Status("The game files are missing. Use Verify files."); return; }
        var args = new List<string>();
        if (server)
            args.AddRange(new[] { "/Game/OpenGoffstown/LocalGIS/AleneTown?listen", "-nullrhi", "-nosound", "-log", "-goffserver", $"-ServerName=\"{_settings.ServerName}\"" });
        else if (!string.IsNullOrWhiteSpace(_settings.PlayerName)) args.Add($"-PlayerName={_settings.PlayerName.Replace(' ', '_')}");
        if (!string.IsNullOrWhiteSpace(_settings.ExtraArgs)) args.Add(_settings.ExtraArgs);
        Process.Start(new ProcessStartInfo(exe, string.Join(' ', args)) { WorkingDirectory = Path.GetDirectoryName(exe)!, UseShellExecute = true });
        Status(server ? "Server started in its own window." : "Game started.");
        if (!server) Close();
    }

    void Play(object s, RoutedEventArgs e) => Launch(false);
    void HostServer(object s, RoutedEventArgs e) => Launch(true);
    async void Repair(object s, RoutedEventArgs e) { if (!_busy) await CheckGameAsync(forceVerify: true); }

    void ToggleSettings(object s, RoutedEventArgs e)
    {
        bool show = SettingsPanel.Visibility != Visibility.Visible;
        SettingsPanel.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        NotesView.Visibility = show ? Visibility.Collapsed : Visibility.Visible;
        SettingsButton.Content = show ? "Back" : "Settings";
        InstallBox.Text = _settings.InstallDir; NameBox.Text = _settings.PlayerName;
        ServerBox.Text = _settings.ServerName; ArgsBox.Text = _settings.ExtraArgs; PreBox.IsChecked = _settings.IncludePrerelease;
    }

    async void SaveSettings(object s, RoutedEventArgs e)
    {
        bool moved = !string.Equals(_settings.InstallDir, InstallBox.Text.Trim(), StringComparison.OrdinalIgnoreCase);
        _settings.InstallDir = InstallBox.Text.Trim();
        _settings.PlayerName = NameBox.Text.Trim();
        _settings.ServerName = string.IsNullOrWhiteSpace(ServerBox.Text) ? "Open Goffstown" : ServerBox.Text.Trim();
        _settings.ExtraArgs = ArgsBox.Text.Trim();
        _settings.IncludePrerelease = PreBox.IsChecked == true;
        _settings.Save();
        _updater = new Updater(_settings.InstallDir);
        ToggleSettings(s, e);
        if (!_busy) await CheckGameAsync(forceVerify: moved);
    }
}
