using System.Diagnostics;
using System.Runtime.InteropServices;

namespace Multidumper.Gui.Services;

/// <summary>
/// Whether the system asks for reduced motion. Avalonia doesn't expose it,
/// so this reads each platform's own setting; anything unreadable counts as
/// "animations on".
/// </summary>
public static partial class MotionPreference
{
    public static bool AnimationsEnabled()
    {
        try
        {
            if (OperatingSystem.IsWindows()) return WindowsAnimationsEnabled();
            if (OperatingSystem.IsMacOS()) return Read("defaults", "read", "com.apple.universalaccess", "reduceMotion") != "1";
            if (OperatingSystem.IsLinux())
                return Read("gsettings", "get", "org.gnome.desktop.interface", "enable-animations") != "false";
        }
        catch (Exception e) when (e is System.ComponentModel.Win32Exception or InvalidOperationException)
        {
        }
        return true;
    }

    private static string? Read(string program, params string[] arguments)
    {
        var info = new ProcessStartInfo(program)
        {
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
        };
        foreach (var argument in arguments) info.ArgumentList.Add(argument);
        using var process = Process.Start(info);
        if (process is null) return null;
        var output = process.StandardOutput.ReadToEnd().Trim();
        return process.WaitForExit(2000) && process.ExitCode == 0 ? output : null;
    }

    private const uint SpiGetClientAreaAnimation = 0x1042;

    [LibraryImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static partial bool SystemParametersInfo(uint action, uint param, [MarshalAs(UnmanagedType.Bool)] out bool value, uint winIni);

    private static bool WindowsAnimationsEnabled() =>
        !SystemParametersInfo(SpiGetClientAreaAnimation, 0, out var enabled, 0) || enabled;
}
