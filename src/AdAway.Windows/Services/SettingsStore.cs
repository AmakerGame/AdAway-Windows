using System.Text.Json;
using AdAway.Windows.Models;

namespace AdAway.Windows.Services;

public sealed class SettingsStore
{
    private static readonly JsonSerializerOptions JsonOptions = new() { WriteIndented = true };
    public string DataDirectory { get; } = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "AdAway-Windows");
    public string SettingsPath => Path.Combine(DataDirectory, "settings.json");
    public string BackupPath => Path.Combine(DataDirectory, "hosts.original.bak");

    public async Task<AppSettings> LoadAsync()
    {
        Directory.CreateDirectory(DataDirectory);
        if (!File.Exists(SettingsPath)) return new AppSettings();
        try
        {
            await using var stream = File.OpenRead(SettingsPath);
            return await JsonSerializer.DeserializeAsync<AppSettings>(stream) ?? new AppSettings();
        }
        catch (JsonException) { return new AppSettings(); }
    }

    public async Task SaveAsync(AppSettings settings)
    {
        Directory.CreateDirectory(DataDirectory);
        var temp = SettingsPath + ".tmp";
        await using (var stream = File.Create(temp)) await JsonSerializer.SerializeAsync(stream, settings, JsonOptions);
        File.Move(temp, SettingsPath, true);
    }
}
