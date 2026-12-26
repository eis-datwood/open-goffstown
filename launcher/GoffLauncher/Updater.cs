using System.Diagnostics;
using System.IO.Compression;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace GoffLauncher;

// The manifest written by tools/goff_release.py: every file is cut into 4 MiB chunks named by SHA-256,
// and each chunk says where it sits inside a release asset ("pack"), so it can be fetched with a range request.
public sealed class ChunkLoc
{
    [JsonPropertyName("tag")] public string Tag { get; set; } = "";
    [JsonPropertyName("asset")] public string Asset { get; set; } = "";
    [JsonPropertyName("off")] public long Off { get; set; }
    [JsonPropertyName("len")] public int Len { get; set; }
    [JsonPropertyName("z")] public int Z { get; set; }
}
public sealed class Chunk
{
    [JsonPropertyName("h")] public string Hash { get; set; } = "";
    [JsonPropertyName("n")] public int Size { get; set; }
    [JsonPropertyName("loc")] public ChunkLoc Loc { get; set; } = new();
}
public sealed class ManifestFile
{
    [JsonPropertyName("path")] public string Path { get; set; } = "";
    [JsonPropertyName("size")] public long Size { get; set; }
    [JsonPropertyName("chunks")] public List<Chunk> Chunks { get; set; } = new();
}
public sealed class Manifest
{
    [JsonPropertyName("version")] public string Version { get; set; } = "";
    [JsonPropertyName("run")] public string Run { get; set; } = "";
    [JsonPropertyName("files")] public List<ManifestFile> Files { get; set; } = new();
}

public sealed record ReleaseInfo(string Tag, string Version, bool Prerelease, string Notes, Manifest Manifest);

public sealed class Updater
{
    public const string Repo = "eis-datwood/open-goffstown";
    static readonly HttpClient Http = MakeClient();
    readonly string _dest;

    public Updater(string installDir) => _dest = installDir;

    static HttpClient MakeClient()
    {
        var c = new HttpClient(new SocketsHttpHandler { AllowAutoRedirect = true, PooledConnectionLifetime = TimeSpan.FromMinutes(5) })
        { Timeout = TimeSpan.FromMinutes(2) };
        c.DefaultRequestHeaders.UserAgent.ParseAdd("open-goffstown-launcher");
        return c;
    }

    public string? InstalledVersion
    {
        get { var f = Path.Combine(_dest, ".version"); return File.Exists(f) ? File.ReadAllText(f).Trim() : null; }
    }
    public string? InstalledRun
    {
        get { var f = Path.Combine(_dest, ".run"); return File.Exists(f) ? File.ReadAllText(f).Trim() : null; }
    }

    // The newest release that carries a client manifest. Pre-releases count only when asked for.
    public static async Task<ReleaseInfo?> LatestAsync(bool includePrerelease, CancellationToken ct)
    {
        // Tests point the launcher at a local manifest and pack server instead of GitHub.
        var local = Environment.GetEnvironmentVariable("GOFF_TEST_MANIFEST");
        if (local != null)
        {
            var m = JsonSerializer.Deserialize<Manifest>(await File.ReadAllTextAsync(local, ct))!;
            return new ReleaseInfo("v" + m.Version, m.Version, false, "Test release", m);
        }
        using var doc = JsonDocument.Parse(await Http.GetStringAsync($"https://api.github.com/repos/{Repo}/releases?per_page=20", ct));
        foreach (var rel in doc.RootElement.EnumerateArray())
        {
            if (rel.GetProperty("draft").GetBoolean()) continue;
            bool pre = rel.GetProperty("prerelease").GetBoolean();
            if (pre && !includePrerelease) continue;
            foreach (var a in rel.GetProperty("assets").EnumerateArray())
            {
                if (a.GetProperty("name").GetString() != "manifest-client.json") continue;
                var url = a.GetProperty("browser_download_url").GetString()!;
                var man = JsonSerializer.Deserialize<Manifest>(await Http.GetStringAsync(url, ct))!;
                return new ReleaseInfo(rel.GetProperty("tag_name").GetString()!, man.Version, pre, rel.GetProperty("body").GetString() ?? "", man);
            }
        }
        return null;
    }

    static string Hex(ReadOnlySpan<byte> data) => Convert.ToHexString(SHA256.HashData(data)).ToLowerInvariant();

    // What a file already holds, chunk by chunk, so unchanged parts are kept.
    static bool[] Matching(string path, ManifestFile fe)
    {
        var ok = new bool[fe.Chunks.Count];
        if (!File.Exists(path)) return ok;
        try
        {
            using var f = File.OpenRead(path);
            var buf = new byte[4 * 1024 * 1024];
            for (int i = 0; i < fe.Chunks.Count; ++i)
            {
                int n = fe.Chunks[i].Size;
                if (buf.Length < n) buf = new byte[n];
                int got = 0;
                while (got < n) { int r = f.Read(buf, got, n - got); if (r <= 0) break; got += r; }
                ok[i] = got == n && Hex(buf.AsSpan(0, n)) == fe.Chunks[i].Hash;
                if (got < n) break;
            }
        }
        catch (IOException) { }
        return ok;
    }

    // Brings the install folder to the release. Returns bytes downloaded.
    public async Task<long> InstallAsync(ReleaseInfo release, IProgress<(double Fraction, string Text)> progress, CancellationToken ct)
    {
        var man = release.Manifest;
        Directory.CreateDirectory(_dest);
        progress.Report((0, "Checking installed files..."));
        var plan = new List<(ManifestFile File, bool[] Have)>();
        long total = 0;
        int done = 0;
        foreach (var fe in man.Files)
        {
            ct.ThrowIfCancellationRequested();
            var path = Path.Combine(_dest, fe.Path.Replace('/', Path.DirectorySeparatorChar));
            var have = await Task.Run(() => Matching(path, fe), ct);
            var info = new FileInfo(path);
            bool whole = have.All(x => x) && info.Exists && info.Length == fe.Size;
            if (!whole)
            {
                plan.Add((fe, have));
                for (int i = 0; i < have.Length; ++i) if (!have[i]) total += fe.Chunks[i].Loc.Len;
            }
            progress.Report((0, $"Checking installed files... {++done}/{man.Files.Count}"));
        }
        long got = 0;
        foreach (var (fe, have) in plan)
        {
            var path = Path.Combine(_dest, fe.Path.Replace('/', Path.DirectorySeparatorChar));
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            var part = path + ".part";
            using (var old = File.Exists(path) ? new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read) : null)
            using (var output = new FileStream(part, FileMode.Create, FileAccess.Write, FileShare.None, 1 << 20))
            {
                long offset = 0;
                const int Window = 6;   // chunks in flight at a time
                for (int start = 0; start < fe.Chunks.Count; start += Window)
                {
                    int end = Math.Min(fe.Chunks.Count, start + Window);
                    var tasks = new Task<byte[]>[end - start];
                    for (int i = start; i < end; ++i)
                    {
                        int idx = i; long at = offset + fe.Chunks.Skip(start).Take(i - start).Sum(c => (long)c.Size);
                        tasks[i - start] = have[idx] ? Task.Run(() => ReadOld(old!, at, fe.Chunks[idx].Size), ct) : FetchAsync(fe.Chunks[idx], ct);
                    }
                    var blobs = await Task.WhenAll(tasks);
                    for (int i = start; i < end; ++i)
                    {
                        var data = blobs[i - start];
                        if (Hex(data) != fe.Chunks[i].Hash) throw new InvalidDataException($"A download of {fe.Path} was corrupt. Try again.");
                        await output.WriteAsync(data, ct);
                        offset += data.Length;
                        if (!have[i]) got += fe.Chunks[i].Loc.Len;
                    }
                    progress.Report((total == 0 ? 1 : (double)got / total, $"{Path.GetFileName(fe.Path)}   {got / 1e6:F0} of {total / 1e6:F0} MB"));
                }
            }
            File.Move(part, path, true);
        }
        // Remove what the release no longer has.
        var keep = man.Files.Select(f => Path.GetFullPath(Path.Combine(_dest, f.Path))).ToHashSet(StringComparer.OrdinalIgnoreCase);
        foreach (var p in Directory.EnumerateFiles(_dest, "*", SearchOption.AllDirectories))
        {
            var n = Path.GetFileName(p);
            if (n is ".version" or ".run" || keep.Contains(Path.GetFullPath(p))) continue;
            try { File.Delete(p); } catch (IOException) { }
        }
        File.WriteAllText(Path.Combine(_dest, ".run"), man.Run);
        File.WriteAllText(Path.Combine(_dest, ".version"), man.Version);
        progress.Report((1, "Up to date"));
        return got;
    }

    static byte[] ReadOld(FileStream old, long offset, int n)
    {
        var buf = new byte[n];
        lock (old) { old.Seek(offset, SeekOrigin.Begin); old.ReadExactly(buf); }
        return buf;
    }

    static async Task<byte[]> FetchAsync(Chunk c, CancellationToken ct)
    {
        var url = $"{Environment.GetEnvironmentVariable("GOFF_TEST_BASE") ?? $"https://github.com/{Repo}/releases/download"}/{c.Loc.Tag}/{c.Loc.Asset}";
        Exception? last = null;
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            try
            {
                using var req = new HttpRequestMessage(HttpMethod.Get, url);
                req.Headers.Range = new System.Net.Http.Headers.RangeHeaderValue(c.Loc.Off, c.Loc.Off + c.Loc.Len - 1);
                using var resp = await Http.SendAsync(req, HttpCompletionOption.ResponseHeadersRead, ct);
                resp.EnsureSuccessStatusCode();
                var blob = await resp.Content.ReadAsByteArrayAsync(ct);
                if (blob.Length != c.Loc.Len) throw new IOException("Short read");
                if (c.Loc.Z == 0) return blob;
                using var z = new ZLibStream(new MemoryStream(blob), CompressionMode.Decompress);
                var data = new byte[c.Size];
                z.ReadExactly(data);
                return data;
            }
            catch (Exception e) when (e is not OperationCanceledException) { last = e; await Task.Delay(500 * (attempt + 1), ct); }
        }
        throw new IOException("Download failed: " + last?.Message, last);
    }
}
