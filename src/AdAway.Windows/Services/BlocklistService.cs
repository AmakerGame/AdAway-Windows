using System.Globalization;
using System.Net;
using System.Net.Http;
using System.Text.RegularExpressions;

namespace AdAway.Windows.Services;

public sealed partial class BlocklistService
{
    private static readonly HttpClient Client = new(new SocketsHttpHandler { AllowAutoRedirect = true, AutomaticDecompression = DecompressionMethods.All }) { Timeout = TimeSpan.FromSeconds(35) };
    private const int MaxSourceBytes = 32 * 1024 * 1024;

    public async Task<HashSet<string>> DownloadAsync(IEnumerable<Uri> sources, CancellationToken cancellationToken = default)
    {
        var domains = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var source in sources)
        {
            using var response = await Client.GetAsync(source, HttpCompletionOption.ResponseHeadersRead, cancellationToken);
            response.EnsureSuccessStatusCode();
            if (response.Content.Headers.ContentLength is > MaxSourceBytes) throw new InvalidDataException($"Source is larger than 32 MB: {source.Host}");
            await using var stream = await response.Content.ReadAsStreamAsync(cancellationToken);
            using var reader = new StreamReader(stream);
            var total = 0;
            while (await reader.ReadLineAsync(cancellationToken) is { } line)
            {
                total += line.Length;
                if (total > MaxSourceBytes) throw new InvalidDataException($"Source is larger than 32 MB: {source.Host}");
                foreach (var domain in ParseLine(line)) domains.Add(domain);
            }
        }
        return domains;
    }

    public static IEnumerable<string> ParseLine(string line)
    {
        var value = line.Split('#', 2)[0].Trim();
        if (value.Length == 0 || value.StartsWith('!') || value.StartsWith('[')) yield break;
        if (value.Contains("||", StringComparison.Ordinal) || value.Contains("0.0.0.0", StringComparison.Ordinal) || value.Contains("127.0.0.1", StringComparison.Ordinal) || value.Contains("::", StringComparison.Ordinal))
        {
            foreach (Match match in DomainRegex().Matches(value))
                if (TryNormalizeDomain(match.Value, out var domain)) yield return domain;
            yield break;
        }

        var fields = value.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
        if (fields.Length > 1 && IPAddress.TryParse(fields[0], out _))
        {
            foreach (var field in fields.Skip(1)) if (TryNormalizeDomain(field, out var domain)) yield return domain;
        }
        else if (TryNormalizeDomain(fields[0], out var single)) yield return single;
    }

    public static bool TryNormalizeDomain(string input, out string domain)
    {
        domain = "";
        var value = input.Trim().TrimEnd('.').TrimStart('.');
        if (value.StartsWith("*.", StringComparison.Ordinal)) value = value[2..];
        value = value.TrimEnd('^', '/', '*');
        if (value.Length is 0 or > 253 || value.Contains('/') || value.Contains(':') || value.Contains('@')) return false;
        try { value = new IdnMapping().GetAscii(value).ToLowerInvariant(); }
        catch (ArgumentException) { return false; }
        var labels = value.Split('.');
        if (labels.Length < 2 || labels.Any(label => label.Length is 0 or > 63 || label[0] == '-' || label[^1] == '-' || !LabelRegex().IsMatch(label))) return false;
        if (IPAddress.TryParse(value, out _) || value.Equals("localhost", StringComparison.OrdinalIgnoreCase)) return false;
        domain = value;
        return true;
    }

    public static bool IsAllowed(string domain, IEnumerable<string> allowlist) => allowlist.Any(item => TryNormalizeDomain(item, out var allowed) && (domain.Equals(allowed, StringComparison.OrdinalIgnoreCase) || domain.EndsWith("." + allowed, StringComparison.OrdinalIgnoreCase)));

    [GeneratedRegex(@"(?:\|\|)?([a-zA-Z0-9\p{L}-]+(?:\.[a-zA-Z0-9\p{L}-]+)+)(?=[\^/*|\s]|$)", RegexOptions.CultureInvariant)]
    private static partial Regex DomainRegex();
    [GeneratedRegex(@"^[a-z0-9-]+$", RegexOptions.CultureInvariant)]
    private static partial Regex LabelRegex();
}
