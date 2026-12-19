using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;

namespace Multidumper.Native;

public enum SplitMode
{
    /// <summary>One file per sound channel.</summary>
    Voices = 0,
    /// <summary>One file per SPC/SFM sample; see <see cref="SongInfo.CanSplitSamples"/>.</summary>
    Samples = 1,
}

public sealed record DumpOptions
{
    public int Track { get; init; }
    public SplitMode Split { get; init; } = SplitMode.Voices;
    /// <summary>Null means the song's own folder.</summary>
    public string? OutputDirectory { get; init; }
    /// <summary>Null means "&lt;song name&gt; - ".</summary>
    public string? FilePrefix { get; init; }
    /// <summary>0 means one per CPU core.</summary>
    public int Threads { get; init; }
    public bool NoFx { get; init; }
}

/// <param name="Lane">Index into the names passed to the start callback.</param>
/// <param name="File">Set when <paramref name="Finished"/>.</param>
public readonly record struct LaneProgress(int Lane, TimeSpan Position, TimeSpan Total, bool Finished, string? File);

public static unsafe class Dumper
{
    /// <summary>
    /// Renders one WAV file per lane (voice or sample) on a background thread.
    /// <paramref name="onStart"/> gets the lane names once rendering begins;
    /// <paramref name="onProgress"/> runs on worker threads, one call at a time.
    /// Neither should block for long.
    /// </summary>
    /// <returns>The files written, in lane order.</returns>
    /// <exception cref="OperationCanceledException">Cancelled; unfinished files were deleted.</exception>
    /// <exception cref="MultidumperException">Rendering failed; unfinished files were deleted.</exception>
    public static Task<IReadOnlyList<string>> DumpAsync(
        Song song,
        DumpOptions options,
        Action<IReadOnlyList<string>>? onStart = null,
        Action<LaneProgress>? onProgress = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(song);
        ArgumentNullException.ThrowIfNull(options);
        return Task.Factory.StartNew(
            () => Dump(song, options, onStart, onProgress, cancellationToken),
            cancellationToken,
            TaskCreationOptions.LongRunning,
            TaskScheduler.Default);
    }

    private sealed class Context(Action<IReadOnlyList<string>>? onStart, Action<LaneProgress>? onProgress)
    {
        public readonly Action<IReadOnlyList<string>>? OnStart = onStart;
        public readonly Action<LaneProgress>? OnProgress = onProgress;
        public string[] Files = [];
        public Exception? CallbackError;
    }

    private static IReadOnlyList<string> Dump(Song song, DumpOptions options,
        Action<IReadOnlyList<string>>? onStart, Action<LaneProgress>? onProgress, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();

        var context = new Context(onStart, onProgress);
        var contextHandle = GCHandle.Alloc(context);
        var cancel = NativeMethods.CancelNew();
        if (cancel == null) throw new OutOfMemoryException();

        var outputDir = Utf8(options.OutputDirectory);
        var filePrefix = Utf8(options.FilePrefix);
        try
        {
            NativeMethods.Status status;
            byte* error;
            // Disposing the registration waits for a running callback, so the
            // native flag is never used after it's freed.
            using (token.Register(static c => NativeMethods.CancelRequest((void*)(nint)c!), (nint)cancel))
            fixed (byte* outputDirPtr = outputDir)
            fixed (byte* filePrefixPtr = filePrefix)
            {
                var native = new NativeMethods.DumpOptions
                {
                    Track = options.Track,
                    Split = (int)options.Split,
                    OutputDir = outputDir is null ? null : outputDirPtr,
                    FilePrefix = filePrefix is null ? null : filePrefixPtr,
                    Threads = (uint)Math.Max(0, options.Threads),
                    NoFx = options.NoFx ? 1 : 0,
                    OnStart = &OnStart,
                    OnProgress = &OnProgress,
                    User = (void*)GCHandle.ToIntPtr(contextHandle),
                    Cancel = cancel,
                };
                status = NativeMethods.Dump(song.Handle, &native, out error);
            }

            var message = NativeMethods.TakeString(error);
            if (context.CallbackError is { } callbackError)
                throw new MultidumperException($"A progress callback failed: {callbackError.Message}");
            return status switch
            {
                NativeMethods.Status.Ok => context.Files,
                NativeMethods.Status.Cancelled => throw new OperationCanceledException(token),
                _ => throw new MultidumperException(message ?? "Dumping failed."),
            };
        }
        finally
        {
            NativeMethods.CancelFree(cancel);
            contextHandle.Free();
        }
    }

    // Null stays null; otherwise NUL-terminated UTF-8.
    private static byte[]? Utf8(string? s) =>
        string.IsNullOrEmpty(s) ? null : Encoding.UTF8.GetBytes(s + '\0');

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    private static void OnStart(void* user, nuint count, byte** names)
    {
        var context = (Context)GCHandle.FromIntPtr((nint)user).Target!;
        try
        {
            var lanes = new string[(int)count];
            for (var i = 0; i < lanes.Length; i++) lanes[i] = Marshal.PtrToStringUTF8((nint)names[i]) ?? "";
            context.Files = new string[lanes.Length];
            context.OnStart?.Invoke(lanes);
        }
        catch (Exception e)
        {
            context.CallbackError ??= e;
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    private static void OnProgress(void* user, nuint lane, ulong positionMs, ulong totalMs, int finished, byte* file)
    {
        var context = (Context)GCHandle.FromIntPtr((nint)user).Target!;
        try
        {
            var path = finished != 0 ? Marshal.PtrToStringUTF8((nint)file) : null;
            if (path is not null && (int)lane < context.Files.Length) context.Files[(int)lane] = path;
            context.OnProgress?.Invoke(new LaneProgress((int)lane, TimeSpan.FromMilliseconds(positionMs),
                TimeSpan.FromMilliseconds(totalMs), finished != 0, path));
        }
        catch (Exception e)
        {
            context.CallbackError ??= e;
        }
    }
}
