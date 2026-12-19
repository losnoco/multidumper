using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace Multidumper.Native;

// Mirrors include/multidumper/multidumper.h. Keep the two in step, and bump
// ExpectedApiVersion with MD_API_VERSION.
internal static unsafe partial class NativeMethods
{
    private const string Library = "multidumper-native";
    internal const int ExpectedApiVersion = 1;

    internal enum Status
    {
        Ok = 0,
        Error = 1,
        Cancelled = 2,
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct DumpOptions
    {
        public int Track;
        public int Split;
        public byte* OutputDir;
        public byte* FilePrefix;
        public uint Threads;
        public int NoFx;
        public delegate* unmanaged[Cdecl]<void*, nuint, byte**, void> OnStart;
        public delegate* unmanaged[Cdecl]<void*, nuint, ulong, ulong, int, byte*, void> OnProgress;
        public void* User;
        public void* Cancel;
    }

    [LibraryImport(Library, EntryPoint = "md_api_version")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial int ApiVersion();

    [LibraryImport(Library, EntryPoint = "md_version")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial byte* Version();

    [LibraryImport(Library, EntryPoint = "md_free")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial void Free(void* p);

    [LibraryImport(Library, EntryPoint = "md_song_open", StringMarshalling = StringMarshalling.Utf8)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial Status SongOpen(string path, out SongHandle song, out byte* error);

    [LibraryImport(Library, EntryPoint = "md_song_free")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial void SongFree(nint song);

    [LibraryImport(Library, EntryPoint = "md_song_info_json")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial byte* SongInfoJson(SongHandle song);

    [LibraryImport(Library, EntryPoint = "md_cancel_new")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial void* CancelNew();

    [LibraryImport(Library, EntryPoint = "md_cancel_request")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial void CancelRequest(void* cancel);

    [LibraryImport(Library, EntryPoint = "md_cancel_free")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial void CancelFree(void* cancel);

    [LibraryImport(Library, EntryPoint = "md_dump")]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial Status Dump(SongHandle song, DumpOptions* options, out byte* error);

    // Takes ownership of a string the library returned.
    internal static string? TakeString(byte* s)
    {
        if (s == null) return null;
        try
        {
            return Marshal.PtrToStringUTF8((nint)s);
        }
        finally
        {
            Free(s);
        }
    }
}

internal sealed class SongHandle : SafeHandle
{
    public SongHandle() : base(0, ownsHandle: true) { }

    public override bool IsInvalid => handle == 0;

    protected override bool ReleaseHandle()
    {
        NativeMethods.SongFree(handle);
        return true;
    }
}
