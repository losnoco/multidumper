using System.Runtime.InteropServices;
using System.Text.Json;

namespace Multidumper.Native;

/// <summary>Every failure libmultidumper reports.</summary>
public sealed class MultidumperException(string message) : Exception(message);

/// <summary>A loaded, decompressed and identified song.</summary>
public sealed unsafe class Song : IDisposable
{
    internal SongHandle Handle { get; }

    public string Path { get; }
    public SongInfo Info { get; }

    private Song(SongHandle handle, string path, SongInfo info)
    {
        Handle = handle;
        Path = path;
        Info = info;
    }

    /// <summary>The library's version, e.g. "2.0.0".</summary>
    public static string LibraryVersion
    {
        get
        {
            EnsureCompatible();
            return Marshal.PtrToStringUTF8((nint)NativeMethods.Version()) ?? "";
        }
    }

    /// <summary>Opens a song. Blocks while reading and decompressing it.</summary>
    /// <exception cref="MultidumperException">The file can't be read or isn't a supported song.</exception>
    public static Song Open(string path)
    {
        EnsureCompatible();
        var status = NativeMethods.SongOpen(path, out var handle, out var error);
        var message = NativeMethods.TakeString(error);
        if (status != NativeMethods.Status.Ok)
        {
            handle.Dispose();
            throw new MultidumperException(message ?? "Unable to open the song.");
        }

        var json = NativeMethods.TakeString(NativeMethods.SongInfoJson(handle));
        var info = json is null ? null : JsonSerializer.Deserialize(json, SongInfoJsonContext.Default.SongInfo);
        if (info is null)
        {
            handle.Dispose();
            throw new MultidumperException("Unable to read the song's information.");
        }
        return new Song(handle, path, info);
    }

    public void Dispose() => Handle.Dispose();

    private static bool _checked;

    private static void EnsureCompatible()
    {
        if (_checked) return;
        var version = NativeMethods.ApiVersion();
        if (version != NativeMethods.ExpectedApiVersion)
            throw new MultidumperException(
                $"multidumper-native has API version {version}; these bindings need {NativeMethods.ExpectedApiVersion}.");
        _checked = true;
    }
}
