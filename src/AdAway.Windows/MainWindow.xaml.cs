using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Windows;
using System.Windows.Controls;
using AdAway.Windows.Models;
using AdAway.Windows.Services;

namespace AdAway.Windows;

public partial class MainWindow : Window
{
    private readonly SettingsStore _store = new();
    private readonly BlocklistService _blocklists = new();
    private HostsFileService _hosts = null!;
    private AppSettings _settings = new();
    private readonly ObservableCollection<HostSource> _sources = [];
    private bool _loaded;

    public MainWindow()
    {
        InitializeComponent();
        SourcesList.ItemsSource = _sources;
        _hosts = new HostsFileService(_store.BackupPath);
        VersionLabel.Text = typeof(MainWindow).Assembly.GetName().Version?.ToString(3) ?? "1.0.0";
    }

    private async void Window_Loaded(object sender, RoutedEventArgs e)
    {
        try
        {
            _settings = await _store.LoadAsync();
            _settings.Sources ??= [];
            _settings.Allowlist ??= [];
            _settings.CustomBlocklist ??= [];
            _settings.UpdatedSourceUrls ??= [];
            foreach (var source in _settings.Sources) _sources.Add(source);
            AllowlistInput.Text = string.Join(Environment.NewLine, _settings.Allowlist);
            CustomBlockInput.Text = string.Join(Environment.NewLine, _settings.CustomBlocklist);
            _loaded = true;
            UpdateOverview();
        }
        catch (Exception ex) { ShowError("Could not load settings", ex); }
    }

    private void Navigate_Click(object sender, RoutedEventArgs e)
    {
        var destination = ((Button)sender).Tag?.ToString();
        SetPage(destination);
    }

    private void SetPage(string? destination)
    {
        OverviewPage.Visibility = destination == "Overview" ? Visibility.Visible : Visibility.Collapsed;
        SourcesPage.Visibility = destination == "Sources" ? Visibility.Visible : Visibility.Collapsed;
        RulesPage.Visibility = destination == "Rules" ? Visibility.Visible : Visibility.Collapsed;
        PreferencesPage.Visibility = destination == "Preferences" ? Visibility.Visible : Visibility.Collapsed;
        NavigationDrawer.Visibility = Visibility.Collapsed;
    }

    private void Back_Click(object sender, RoutedEventArgs e) => SetPage("Overview");

    private void Menu_Click(object sender, RoutedEventArgs e)
    {
        if (OverviewPage.Visibility != Visibility.Visible) SetPage("Overview");
        NavigationDrawer.Visibility = NavigationDrawer.Visibility == Visibility.Visible ? Visibility.Collapsed : Visibility.Visible;
    }

    private void Preferences_Click(object sender, RoutedEventArgs e) => SetPage("Preferences");

    private async void AddSource_Click(object sender, RoutedEventArgs e)
    {
        if (!Uri.TryCreate(SourceUrlInput.Text.Trim(), UriKind.Absolute, out var uri) || uri.Scheme != Uri.UriSchemeHttps)
        {
            MessageBox.Show(this, "Enter a valid HTTPS URL.", "Invalid source", MessageBoxButton.OK, MessageBoxImage.Information);
            return;
        }
        if (_sources.Any(source => string.Equals(source.Url, uri.AbsoluteUri, StringComparison.OrdinalIgnoreCase))) return;
        _sources.Add(new HostSource { Name = uri.Host, Url = uri.AbsoluteUri });
        SourceUrlInput.Clear();
        await PersistSourcesAsync();
    }

    private async void RemoveSource_Click(object sender, RoutedEventArgs e)
    {
        if (((Button)sender).Tag is HostSource source) _sources.Remove(source);
        await PersistSourcesAsync();
    }

    private async Task PersistSourcesAsync()
    {
        if (!_loaded) return;
        _settings.Sources = _sources.ToList();
        await _store.SaveAsync(_settings);
        UpdateOverview();
    }

    private async void SaveRules_Click(object sender, RoutedEventArgs e)
    {
        _settings.Allowlist = ParseDomainLines(AllowlistInput.Text);
        _settings.CustomBlocklist = ParseDomainLines(CustomBlockInput.Text);
        await _store.SaveAsync(_settings);
        AllowlistInput.Text = string.Join(Environment.NewLine, _settings.Allowlist);
        CustomBlockInput.Text = string.Join(Environment.NewLine, _settings.CustomBlocklist);
        UpdateOverview();
        StatusLine.Text = "Custom rules saved.";
    }

    private async void Apply_Click(object sender, RoutedEventArgs e) => await ApplyBlocklistAsync();

    private async Task ApplyBlocklistAsync()
    {
        var enabled = _sources.Where(source => source.Enabled).ToArray();
        if (enabled.Length == 0 && _settings.CustomBlocklist.Count == 0)
        {
            MessageBox.Show(this, "Enable a blocklist source or add custom blocked domains first.", "No blocklist sources", MessageBoxButton.OK, MessageBoxImage.Information);
            return;
        }

        ApplyButton.IsEnabled = false;
        StatusLine.Text = "Downloading hosts sources…";
        try
        {
            _settings.Sources = _sources.ToList();
            await _store.SaveAsync(_settings);
            var domains = enabled.Length == 0
                ? new HashSet<string>(StringComparer.OrdinalIgnoreCase)
                : await _blocklists.DownloadAsync(enabled.Select(source => new Uri(source.Url)));
            foreach (var custom in _settings.CustomBlocklist)
                foreach (var domain in BlocklistService.ParseLine(custom)) domains.Add(domain);
            domains.RemoveWhere(domain => BlocklistService.IsAllowed(domain, _settings.Allowlist));
            _hosts = new HostsFileService(_store.BackupPath);
            await _hosts.ApplyAsync(domains);
            _settings.UpdatedSourceUrls = enabled.Select(source => source.Url).ToList();
            await _store.SaveAsync(_settings);
            StatusLine.Text = $"{domains.Count:N0} blocked hosts";
            UpdateOverview();
        }
        catch (Exception ex) { StatusLine.Text = "Source update failed."; ShowError("Could not refresh or update hosts", ex); }
        finally { ApplyButton.IsEnabled = true; }
    }

    private async void ToggleProtection_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            if (_hosts.IsActive)
            {
                var answer = MessageBox.Show(this, "Pause ad blocking and restore the hosts file saved before AdAway was first applied?", "Pause AdAway", MessageBoxButton.YesNo, MessageBoxImage.Question);
                if (answer != MessageBoxResult.Yes) return;
                await _hosts.RestoreAsync();
                StatusLine.Text = "Ad blocking paused.";
                UpdateOverview();
            }
            else await ApplyBlocklistAsync();
        }
        catch (Exception ex) { ShowError("Could not change ad blocking", ex); }
    }

    private async void Restore_Click(object sender, RoutedEventArgs e) => await RestoreHostsAsync();

    private async Task RestoreHostsAsync()
    {
        if (!_hosts.IsActive && !_hosts.HasBackup)
        {
            MessageBox.Show(this, "There is no AdAway-managed hosts section or saved backup to restore.", "Nothing to restore", MessageBoxButton.OK, MessageBoxImage.Information);
            return;
        }
        var answer = MessageBox.Show(this, "Restore the hosts file saved before AdAway was first applied? This replaces the current hosts file with that backup.", "Restore hosts file", MessageBoxButton.YesNo, MessageBoxImage.Warning);
        if (answer != MessageBoxResult.Yes) return;
        try
        {
            await _hosts.RestoreAsync();
            StatusLine.Text = "Original hosts file restored.";
            UpdateOverview();
        }
        catch (Exception ex) { ShowError("Could not restore the hosts file", ex); }
    }

    private void OpenHosts_Click(object sender, RoutedEventArgs e)
    {
        try { Process.Start(new ProcessStartInfo("notepad.exe", $"\"{_hosts.HostsPath}\"") { UseShellExecute = true }); }
        catch (Exception ex) { ShowError("Could not open the Windows hosts file", ex); }
    }

    private void Help_Click(object sender, RoutedEventArgs e) => OpenLink("https://github.com/AdAway/AdAway/wiki");
    private void GitHub_Click(object sender, RoutedEventArgs e) => OpenLink("https://github.com/AdAway/AdAway");
    private void Support_Click(object sender, RoutedEventArgs e) => OpenLink("https://github.com/sponsors/PerfectSlayer");

    private void OpenLink(string url)
    {
        try { Process.Start(new ProcessStartInfo(url) { UseShellExecute = true }); }
        catch (Exception ex) { ShowError("Could not open the link", ex); }
    }

    private static List<string> ParseDomainLines(string text) => text.Split(["\r\n", "\n"], StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
        .SelectMany(BlocklistService.ParseLine).Distinct(StringComparer.OrdinalIgnoreCase).ToList();

    private void UpdateOverview()
    {
        if (!_loaded) return;
        var activeSources = _sources.Where(source => source.Enabled).Select(source => source.Url).ToHashSet(StringComparer.OrdinalIgnoreCase);
        var upToDate = activeSources.Intersect(_settings.UpdatedSourceUrls, StringComparer.OrdinalIgnoreCase).Count();
        BlockedCount.Text = _hosts.ManagedDomainCount.ToString("N0");
        AllowCount.Text = _settings.Allowlist.Count.ToString("N0");
        RedirectedCount.Text = "0";
        SourceCount.Text = $"{upToDate:N0} up-to-date sources";
        OutdatedCount.Text = $"{Math.Max(0, activeSources.Count - upToDate):N0} outdated sources";
        PauseIcon.Text = _hosts.IsActive ? "Ⅱ" : "▶";
        PauseButton.ToolTip = _hosts.IsActive ? "Pause ad blocking" : "Resume ad blocking";
        BackupStatus.Text = _hosts.HasBackup ? "Original hosts file backed up" : "No hosts backup";
        EmptySources.Visibility = _sources.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    private void ShowError(string title, Exception ex)
    {
        var details = ex is HttpRequestException ? "Check your internet connection and source URL." : ex.Message;
        MessageBox.Show(this, details, title, MessageBoxButton.OK, MessageBoxImage.Error);
    }
}
