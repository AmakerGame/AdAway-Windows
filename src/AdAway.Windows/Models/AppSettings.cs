namespace AdAway.Windows.Models;

public sealed class AppSettings
{
    public List<HostSource> Sources { get; set; } = [new() { Name = "AdAway hosts", Url = "https://adaway.org/hosts.txt" }];
    public List<string> Allowlist { get; set; } = [];
    public List<string> CustomBlocklist { get; set; } = [];
    public List<string> UpdatedSourceUrls { get; set; } = [];
}
