using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Platform.Storage;
using Multidumper.Gui.Services;
using Multidumper.Gui.ViewModels;

namespace Multidumper.Gui.Views;

public partial class MainWindow : Window, IDialogs
{
    private bool _closeConfirmed;

    public MainWindow()
    {
        InitializeComponent();
        DragDrop.AddDragOverHandler(this, OnDragOver);
        DragDrop.AddDropHandler(this, OnDrop);
    }

    private MainViewModel? ViewModel => DataContext as MainViewModel;

    // --- Drag and drop --------------------------------------------------------

    private static string? DroppedSong(DragEventArgs e) =>
        e.DataTransfer.TryGetFiles() is { } files
            ? files.Select(f => f.TryGetLocalPath()).FirstOrDefault(p => p is not null && SongFiles.IsSong(p))
            : null;

    private void OnDragOver(object? sender, DragEventArgs e)
    {
        e.DragEffects = ViewModel is { IsIdle: true } && DroppedSong(e) is not null
            ? DragDropEffects.Copy
            : DragDropEffects.None;
    }

    private async void OnDrop(object? sender, DragEventArgs e)
    {
        if (ViewModel is { } vm && DroppedSong(e) is { } path) await vm.LoadAsync(path);
    }

    // --- Closing while dumping --------------------------------------------------

    protected override async void OnClosing(WindowClosingEventArgs e)
    {
        base.OnClosing(e);
        if (_closeConfirmed || ViewModel is not { IsDumping: true } vm) return;

        e.Cancel = true;
        if (!await vm.ConfirmCloseAsync()) return;
        _closeConfirmed = true;
        Close();
    }

    // --- IDialogs ---------------------------------------------------------------

    public async Task<string?> PickSongAsync()
    {
        var patterns = SongFiles.Extensions.SelectMany(x => new[] { $"*.{x}", $"*.{x}.gz" }).ToList();
        var files = await StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions
        {
            Title = "Open a song",
            AllowMultiple = false,
            FileTypeFilter =
            [
                new FilePickerFileType("Songs") { Patterns = patterns },
                new FilePickerFileType("All files") { Patterns = ["*"] },
            ],
        });
        return files.Count > 0 ? files[0].TryGetLocalPath() : null;
    }

    public async Task<string?> PickFolderAsync()
    {
        var folders = await StorageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions
        {
            Title = "Save the WAV files to",
            AllowMultiple = false,
        });
        return folders.Count > 0 ? folders[0].TryGetLocalPath() : null;
    }

    public Task<bool> ConfirmAsync(string title, string message, string confirm, string cancel) =>
        new ConfirmDialog(title, message, confirm, cancel).ShowDialog<bool>(this);
}
