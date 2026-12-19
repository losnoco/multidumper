using System.Diagnostics;

namespace Multidumper.Gui.Services;

/// <summary>Shows a file in the system's file manager.</summary>
public static class FileReveal
{
    public static void Reveal(string file)
    {
        try
        {
            if (OperatingSystem.IsMacOS())
                Start("open", "-R", file);
            else if (OperatingSystem.IsWindows())
                // explorer parses /select itself; one argument, quoted, is what it expects.
                Process.Start(new ProcessStartInfo("explorer.exe", $"/select,\"{file}\"") { UseShellExecute = false });
            else
                Start("xdg-open", Path.GetDirectoryName(file) ?? ".");
        }
        catch (Exception e) when (e is System.ComponentModel.Win32Exception or InvalidOperationException)
        {
            // No file manager to hand it to; nothing more to do.
        }
    }

    private static void Start(string program, params string[] arguments)
    {
        var info = new ProcessStartInfo(program) { UseShellExecute = false };
        foreach (var argument in arguments) info.ArgumentList.Add(argument);
        Process.Start(info)?.Dispose();
    }
}
