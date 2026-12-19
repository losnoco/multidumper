namespace Multidumper.Gui.Services;

public static class SongFiles
{
    /// <summary>Extensions libmultidumper reads, without the dot. Any may also end in ".gz".</summary>
    public static readonly IReadOnlyList<string> Extensions =
        ["ay", "gbs", "gym", "hes", "kss", "nsf", "nsfe", "sap", "spc", "sfm", "vgm", "vgz", "spu"];

    public static bool IsSong(string path)
    {
        var name = path.EndsWith(".gz", StringComparison.OrdinalIgnoreCase) ? path[..^3] : path;
        var extension = Path.GetExtension(name).TrimStart('.');
        return Extensions.Contains(extension, StringComparer.OrdinalIgnoreCase);
    }
}
