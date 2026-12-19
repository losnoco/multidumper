namespace Multidumper.Gui.Services;

/// <summary>What the view model needs from the window: pickers and confirmations.</summary>
public interface IDialogs
{
    Task<string?> PickSongAsync();
    Task<string?> PickFolderAsync();
    Task<bool> ConfirmAsync(string title, string message, string confirm, string cancel);
}
