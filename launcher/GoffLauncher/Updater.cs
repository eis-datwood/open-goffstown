using System.Diagnostics;
using System.IO.Compression;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace GoffLauncher;

// The manifest written by tools/goff_release.py: files are cut into chunks named by SHA-256,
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
    [JsonPropertyName("layout")] public string? Layout { get; set; }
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

    // Mirrors file_chunks in goff_release.py. Keep one MiB of lookahead.
    static Dictionary<string, long> IndexArchive(Stream input, CancellationToken ct)
    {
        var index = new Dictionary<string, long>();
        var buffer = new byte[4 << 20];
        int count = 0;
        long offset = 0;
        while (true)
        {
            count += input.ReadAtLeast(buffer.AsSpan(count), buffer.Length - count, false);
            if (count == 0) return index;
            int start = 0;
            while (start < count && (count < buffer.Length || count - start >= 1 << 20))
            {
                ct.ThrowIfCancellationRequested();
                int end = Math.Min(count, start + (1 << 20));
                int pos = start + 65536;
                while (pos + 2 < end)
                {
                    int next = buffer.AsSpan(pos, end - pos - 2).IndexOf((byte)0xab);
                    if (next < 0) break;
                    pos += next;
                    if (buffer[pos + 1] == 0xcd && buffer[pos + 2] < 64)
                    {
                        end = pos + 3;
                        break;
                    }
                    pos++;
                }
                index.TryAdd(Hex(buffer.AsSpan(start, end - start)), offset + start);
                start = end;
            }
            offset += start;
            count -= start;
            Buffer.BlockCopy(buffer, start, buffer, 0, count);
        }
    }

    static long[] Matching(string path, ManifestFile fe, CancellationToken ct)
    {
        var offsets = Enumerable.Repeat(-1L, fe.Chunks.Count).ToArray();
        if (!File.Exists(path)) return offsets;
        using var f = File.OpenRead(path);
        var buffer = new byte[fe.Chunks.Count == 0 ? 0 : fe.Chunks.Max(c => c.Size)];
        bool shifted = false;
        for (int i = 0; i < offsets.Length; i++)
        {
            ct.ThrowIfCancellationRequested();
            var c = fe.Chunks[i];
            var data = buffer.AsSpan(0, c.Size);
            long at = f.Position;
            if (f.ReadAtLeast(data, c.Size, false) == c.Size && Hex(data) == c.Hash)
                offsets[i] = at;
            else if (fe.Layout == "archive-v1") { shifted = true; break; }
        }
        if (shifted)
        {
            f.Position = 0;
            var index = IndexArchive(f, ct);
            for (int i = 0; i < offsets.Length; i++)
                if (offsets[i] < 0) offsets[i] = index.GetValueOrDefault(fe.Chunks[i].Hash, -1L);
        }
        return offsets;
    }

    // Brings the install folder to the release. Returns bytes downloaded.
    public async Task<long> InstallAsync(ReleaseInfo release, IProgress<(double Fraction, string Text)> progress, CancellationToken ct)
    {
        var man = release.Manifest;
        Directory.CreateDirectory(_dest);
        progress.Report((0, "Checking installed files..."));
        var plan = new List<(ManifestFile File, long[] Have)>();
        long total = 0;
        int done = 0;
        foreach (var fe in man.Files)
        {
            ct.ThrowIfCancellationRequested();
            var path = Path.Combine(_dest, fe.Path.Replace('/', Path.DirectorySeparatorChar));
            var have = await Task.Run(() => Matching(path, fe, ct), ct).ConfigureAwait(false);
            var info = new FileInfo(path);
            bool whole = info.Exists && info.Length == fe.Size;
            long expected = 0;
            for (int i = 0; whole && i < have.Length; i++)
            {
                whole = have[i] == expected;
                expected += fe.Chunks[i].Size;
            }
            if (!whole)
            {
                plan.Add((fe, have));
                for (int i = 0; i < have.Length; ++i) if (have[i] < 0) total += fe.Chunks[i].Loc.Len;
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
                for (int start = 0; start < fe.Chunks.Count;)
                {
                    ct.ThrowIfCancellationRequested();
                    var ranges = new List<Task<byte[]>>();
                    int end = start;
                    // Bound both outstanding requests and the amount of local data queued.
                    while (end < have.Length && ranges.Count < 6 && end - start < 64)
                    {
                        if (have[end] >= 0) { end++; continue; }
                        var first = fe.Chunks[end++].Loc;
                        int length = first.Len;
                        while (end < have.Length && have[end] < 0)
                        {
                            var next = fe.Chunks[end].Loc;
                            if (next.Tag != first.Tag || next.Asset != first.Asset ||
                                next.Off != first.Off + length || length + next.Len > 4 << 20) break;
                            length += next.Len;
                            end++;
                        }
                        ranges.Add(FetchAsync(first, length, ct));
                    }
                    var blobs = await Task.WhenAll(ranges);
                    int range = 0, cursor = 0;
                    for (int i = start; i < end; i++)
                    {
                        var c = fe.Chunks[i];
                        byte[] data;
                        if (have[i] >= 0)
                            data = ReadOld(old!, have[i], c.Size);
                        else
                        {
                            data = Decode(blobs[range], cursor, c);
                            cursor += c.Loc.Len;
                            if (cursor == blobs[range].Length) { range++; cursor = 0; }
                            got += c.Loc.Len;
                        }
                        if (Hex(data) != c.Hash) throw new InvalidDataException($"Invalid data for {fe.Path}. Try again.");
                        await output.WriteAsync(data, ct);
                    }
                    start = end;
                    progress.Report((total == 0 ? 1 : (double)got / total, $"{Path.GetFileName(fe.Path)}   {got / 1e6:F0} of {total / 1e6:F0} MB"));
                }
            }
            ct.ThrowIfCancellationRequested();
            if (new FileInfo(part).Length != fe.Size) throw new InvalidDataException(fe.Path);
            File.Move(part, path, true);
        }
        // Only retire game files recorded by a previous successful installation.
        var inventory = Path.Combine(_dest, ".installed-files");
        var keep = man.Files.Select(f => f.Path).ToHashSet(StringComparer.OrdinalIgnoreCase);
        if (File.Exists(inventory))
        {
            foreach (var name in File.ReadLines(inventory))
            {
                if (keep.Contains(name) || !name.StartsWith("Windows/", StringComparison.OrdinalIgnoreCase)
                    || name.Contains("..") || name.Contains('\\') || name.Contains(':')
                    || name.Contains("/Saved/", StringComparison.OrdinalIgnoreCase)) continue;
                try { File.Delete(Path.Combine(_dest, name)); } catch (IOException) { }
            }
        }
        File.WriteAllLines(inventory, keep);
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

    static byte[] Decode(byte[] blob, int offset, Chunk c)
    {
        if (c.Loc.Z == 0) return blob.AsSpan(offset, c.Loc.Len).ToArray();
        using var z = new ZLibStream(new MemoryStream(blob, offset, c.Loc.Len), CompressionMode.Decompress);
        var data = new byte[c.Size];
        z.ReadExactly(data);
        return data;
    }

    static async Task<byte[]> FetchAsync(ChunkLoc loc, int length, CancellationToken ct)
    {
        var url = $"{Environment.GetEnvironmentVariable("GOFF_TEST_BASE") ?? $"https://github.com/{Repo}/releases/download"}/{loc.Tag}/{loc.Asset}";
        Exception? last = null;
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            try
            {
                using var req = new HttpRequestMessage(HttpMethod.Get, url);
                req.Headers.Range = new System.Net.Http.Headers.RangeHeaderValue(loc.Off, loc.Off + length - 1);
                using var resp = await Http.SendAsync(req, HttpCompletionOption.ResponseHeadersRead, ct);
                resp.EnsureSuccessStatusCode();
                var blob = await resp.Content.ReadAsByteArrayAsync(ct);
                if (blob.Length != length) throw new IOException("Short read");
                return blob;
            }
            catch (Exception e) when (e is not OperationCanceledException) { last = e; await Task.Delay(500 * (attempt + 1), ct); }
        }
        throw new IOException("Download failed: " + last?.Message, last);
    }
}
