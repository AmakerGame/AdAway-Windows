using System.Diagnostics;
using System.Text;

namespace AdAway.Windows.Services;

public sealed class HostsFileService(string backupPath)
{
    public const string BeginMarker = "# BEGIN AdAway-Windows managed entries";
    public const string EndMarker = "# END AdAway-Windows managed entries";
    public string HostsPath { get; } = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "drivers", "etc", "hosts");
    public bool IsActive => File.Exists(HostsPath) && File.ReadAllText(HostsPath).Contains(BeginMarker, StringComparison.Ordinal);
    public bool HasBackup => File.Exists(backupPath);
    public int ManagedDomainCount
    {
        get
        {
            if (!File.Exists(HostsPath)) return 0;
            var content = File.ReadAllText(HostsPath);
            var start = content.IndexOf(BeginMarker, StringComparison.Ordinal);
            var end = content.IndexOf(EndMarker, start < 0 ? 0 : start, StringComparison.Ordinal);
            if (start < 0 || end < 0) return 0;
            return content[start..end].Split(['\r', '\n'], StringSplitOptions.RemoveEmptyEntries).Count(line => !line.StartsWith('#'));
        }
    }

    public async Task ApplyAsync(IEnumerable<string> domains, CancellationToken cancellationToken = default)
    {
        var current = File.Exists(HostsPath) ? await File.ReadAllTextAsync(HostsPath, cancellationToken) : "";
        var active = current.Contains(BeginMarker, StringComparison.Ordinal);
        if (!active && !File.Exists(backupPath))
        {
            Directory.CreateDirectory(Path.GetDirectoryName(backupPath)!);
            if (File.Exists(HostsPath)) File.Copy(HostsPath, backupPath);
            else await File.WriteAllTextAsync(backupPath, "", new UTF8Encoding(false), cancellationToken);
        }
        var preserved = RemoveManagedBlock(current).TrimEnd();
        var entries = string.Join(Environment.NewLine, domains.Order(StringComparer.OrdinalIgnoreCase).Select(domain => $"0.0.0.0 {domain}"));
        var output = string.Join(Environment.NewLine, new[] { preserved, BeginMarker, entries, EndMarker }.Where(part => part.Length > 0)) + Environment.NewLine;
        await AtomicWriteAsync(output, cancellationToken);
        await FlushDnsAsync(cancellationToken);
    }

    public async Task RestoreAsync(CancellationToken cancellationToken = default)
    {
        if (File.Exists(backupPath))
        {
            var original = await File.ReadAllTextAsync(backupPath, cancellationToken);
            await AtomicWriteAsync(original, cancellationToken);
            File.Delete(backupPath);
        }
        else if (File.Exists(HostsPath) && IsActive)
        {
            await AtomicWriteAsync(RemoveManagedBlock(await File.ReadAllTextAsync(HostsPath, cancellationToken)), cancellationToken);
        }
        await FlushDnsAsync(cancellationToken);
    }

    private async Task AtomicWriteAsync(string content, CancellationToken cancellationToken)
    {
        var temp = HostsPath + ".adaway.tmp";
        await File.WriteAllTextAsync(temp, content, new UTF8Encoding(false), cancellationToken);
        if (File.Exists(HostsPath)) File.Replace(temp, HostsPath, null, true);
        else File.Move(temp, HostsPath);
    }

    private static string RemoveManagedBlock(string content)
    {
        var start = content.IndexOf(BeginMarker, StringComparison.Ordinal);
        if (start < 0) return content;
        var end = content.IndexOf(EndMarker, start, StringComparison.Ordinal);
        if (end < 0) throw new InvalidDataException("The managed hosts section is incomplete. Restore the backup before applying changes.");
        end += EndMarker.Length;
        if (end < content.Length && content[end] == '\r') end++;
        if (end < content.Length && content[end] == '\n') end++;
        return content.Remove(start, end - start);
    }

    private static async Task FlushDnsAsync(CancellationToken cancellationToken)
    {
        using var process = Process.Start(new ProcessStartInfo("ipconfig.exe", "/flushdns") { CreateNoWindow = true, UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true });
        if (process is null) return;
        await process.WaitForExitAsync(cancellationToken);
    }
}
