using System.Collections.ObjectModel;
using System.Net;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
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
    }

    private async void Window_Loaded(object sender, RoutedEventArgs e)
    {
        try
        {
            _settings = await _store.LoadAsync();
            _settings.Sources ??= [];
            _settings.Allowlist ??= [];
            _settings.CustomBlocklist ??= [];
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
        OverviewPage.Visibility = destination == "Overview" ? Visibility.Visible : Visibility.Collapsed;
        SourcesPage.Visibility = destination == "Sources" ? Visibility.Visible : Visibility.Collapsed;
        RulesPage.Visibility = destination == "Rules" ? Visibility.Visible : Visibility.Collapsed;
    }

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

    private async void Apply_Click(object sender, RoutedEventArgs e)
    {
        var enabled = _sources.Where(source => source.Enabled).ToArray();
        if (enabled.Length == 0)
        {
            MessageBox.Show(this, "Enable at least one blocklist source first.", "No active sources", MessageBoxButton.OK, MessageBoxImage.Information);
            return;
        }

        ApplyButton.IsEnabled = false;
        StatusLine.Text = "Downloading blocklists…";
        try
        {
            _settings.Sources = _sources.ToList();
            await _store.SaveAsync(_settings);
            var uris = enabled.Select(source => new Uri(source.Url)).ToList();
            var domains = await _blocklists.DownloadAsync(uris);
            foreach (var custom in _settings.CustomBlocklist)
                foreach (var domain in BlocklistService.ParseLine(custom)) domains.Add(domain);
            domains.RemoveWhere(domain => BlocklistService.IsAllowed(domain, _settings.Allowlist));
            _hosts = new HostsFileService(_store.BackupPath);
            await _hosts.ApplyAsync(domains);
            BlockedCount.Text = domains.Count.ToString("N0");
            StatusLine.Text = $"Updated {DateTime.Now:t} · {domains.Count:N0} domains blocked";
            UpdateOverview();
        }
        catch (Exception ex) { StatusLine.Text = "Update failed."; ShowError("Could not refresh or update the hosts file", ex); }
        finally { ApplyButton.IsEnabled = true; }
    }

    private async void Restore_Click(object sender, RoutedEventArgs e)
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
            BlockedCount.Text = "0";
            StatusLine.Text = $"Restored {DateTime.Now:t}";
            UpdateOverview();
        }
        catch (Exception ex) { ShowError("Could not restore the hosts file", ex); }
    }

    private static List<string> ParseDomainLines(string text) => text.Split(["\r\n", "\n"], StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
        .SelectMany(BlocklistService.ParseLine).Distinct(StringComparer.OrdinalIgnoreCase).ToList();

    private void UpdateOverview()
    {
        if (!_loaded) return;
        var active = _hosts.IsActive;
        BlockedCount.Text = _hosts.ManagedDomainCount.ToString("N0");
        StatusDot.Fill = active ? new SolidColorBrush(Color.FromRgb(46, 184, 114)) : new SolidColorBrush(Color.FromRgb(245, 159, 0));
        StatusTitle.Text = active ? "Protection is on" : "Protection is off";
        StatusDescription.Text = active ? "The AdAway-managed hosts rules are active on this PC." : "Refresh your sources and apply the blocklist to Windows.";
        SourceCount.Text = _sources.Count(source => source.Enabled).ToString();
        AllowCount.Text = _settings.Allowlist.Count.ToString();
        BackupStatus.Text = _hosts.HasBackup ? "Original hosts file backed up" : "No backup saved";
        EmptySources.Visibility = _sources.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    private void ShowError(string title, Exception ex)
    {
        var details = ex is HttpRequestException ? "Check your internet connection and source URL." : ex.Message;
        MessageBox.Show(this, details, title, MessageBoxButton.OK, MessageBoxImage.Error);
    }
}
