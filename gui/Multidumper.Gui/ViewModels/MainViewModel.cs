using System.Collections.ObjectModel;
using Avalonia.Threading;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Multidumper.Gui.Services;
using Multidumper.Native;

namespace Multidumper.Gui.ViewModels;

public sealed partial class MainViewModel : ObservableObject, IDisposable
{
    private readonly IDialogs _dialogs;
    private readonly DispatcherTimer _progressTimer;

    private Song? _song;
    private CancellationTokenSource? _cancellation;
    private Task? _dump;

    // Written by the library's worker threads, read by _progressTimer on the
    // UI thread: plain doubles, so a torn read can't happen.
    private double[] _laneFractions = [];

    public MainViewModel(IDialogs dialogs)
    {
        _dialogs = dialogs;
        _progressTimer = new DispatcherTimer(TimeSpan.FromMilliseconds(100), DispatcherPriority.Background,
            (_, _) => ApplyProgress());
    }

    public static string Version => $"multidumper {Song.LibraryVersion}";

    // --- Song ------------------------------------------------------------

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(HasSong), nameof(FileName))]
    [NotifyCanExecuteChangedFor(nameof(DumpCommand))]
    public partial string? FilePath { get; private set; }

    public bool HasSong => FilePath is not null;
    public string FileName => FilePath is null ? "" : Path.GetFileName(FilePath);

    [ObservableProperty]
    public partial string Game { get; private set; } = "";

    [ObservableProperty]
    public partial string SystemName { get; private set; } = "";

    [ObservableProperty]
    public partial string DumperName { get; private set; } = "";

    [ObservableProperty]
    public partial string Copyright { get; private set; } = "";

    [ObservableProperty]
    [NotifyCanExecuteChangedFor(nameof(OpenCommand))]
    public partial bool IsLoading { get; private set; }

    public ObservableCollection<TrackViewModel> Tracks { get; } = [];

    [ObservableProperty]
    [NotifyCanExecuteChangedFor(nameof(DumpCommand))]
    public partial TrackViewModel? SelectedTrack { get; set; }

    // --- Output options --------------------------------------------------

    [ObservableProperty]
    public partial bool CanSplitSamples { get; private set; }

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(SplitByVoice), nameof(LanesTitle), nameof(ShowLanesPlaceholder))]
    public partial bool SplitBySample { get; set; }

    public bool SplitByVoice
    {
        get => !SplitBySample;
        set => SplitBySample = !value;
    }

    partial void OnSplitBySampleChanged(bool value) => ShowPlannedLanes();

    /// <summary>Echo only exists on SPC and SFM, the same files that split by sample.</summary>
    [ObservableProperty]
    public partial bool NoFx { get; set; }

    /// <summary>Null: next to the song.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(OutputFolderText), nameof(HasCustomOutputFolder))]
    public partial string? OutputFolder { get; private set; }

    public string OutputFolderText => OutputFolder ?? "Next to the song";
    public bool HasCustomOutputFolder => OutputFolder is not null;

    // --- Lanes and progress ----------------------------------------------

    public ObservableCollection<LaneViewModel> Lanes { get; } = [];

    public string LanesTitle => SplitBySample ? "SAMPLES" : "VOICES";

    /// <summary>Samples are only known once the dump has scanned the track.</summary>
    public bool ShowLanesPlaceholder => SplitBySample && Lanes.Count == 0 && HasSong;

    [ObservableProperty]
    [NotifyCanExecuteChangedFor(nameof(DumpCommand), nameof(CancelCommand), nameof(OpenCommand),
        nameof(ChooseOutputFolderCommand), nameof(UseSongFolderCommand))]
    [NotifyPropertyChangedFor(nameof(IsIdle))]
    public partial bool IsDumping { get; private set; }

    public bool IsIdle => !IsDumping;

    /// <summary>0 to 100.</summary>
    [ObservableProperty]
    public partial double OverallProgress { get; private set; }

    [ObservableProperty]
    public partial string Status { get; private set; } = "Open a song, or drop one on this window.";

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(HasError))]
    public partial string? ErrorMessage { get; private set; }

    public bool HasError => ErrorMessage is not null;

    /// <summary>A file from the last finished dump, to show in the file manager.</summary>
    [ObservableProperty]
    [NotifyCanExecuteChangedFor(nameof(ShowFilesCommand))]
    public partial string? LastOutputFile { get; private set; }

    // --- Commands ----------------------------------------------------------

    private bool CanOpen() => !IsDumping && !IsLoading;

    [RelayCommand(CanExecute = nameof(CanOpen))]
    private async Task OpenAsync()
    {
        if (await _dialogs.PickSongAsync() is { } path) await LoadAsync(path);
    }

    /// <summary>Opens a song from a picker, a drop or the command line.</summary>
    public async Task LoadAsync(string path)
    {
        if (!CanOpen()) return;

        IsLoading = true;
        ErrorMessage = null;
        Status = $"Opening {Path.GetFileName(path)}…";
        try
        {
            var song = await Task.Run(() => Song.Open(path));
            _song?.Dispose();
            _song = song;
            ShowSong(song);
        }
        catch (MultidumperException e)
        {
            ErrorMessage = $"Couldn't open {Path.GetFileName(path)}: {e.Message}";
            Status = _song is null ? "Open a song, or drop one on this window." : "";
        }
        finally
        {
            IsLoading = false;
        }
    }

    private void ShowSong(Song song)
    {
        var info = song.Info;
        FilePath = song.Path;
        Game = Fallback(info.Container.Game, Path.GetFileNameWithoutExtension(song.Path));
        SystemName = Fallback(info.Container.System, "Unknown system");
        DumperName = info.Container.Dumper;
        Copyright = info.Container.Copyright;

        Tracks.Clear();
        for (var i = 0; i < info.Tracks.Count; i++) Tracks.Add(new TrackViewModel(i, info.Tracks[i]));
        SelectedTrack = Tracks.FirstOrDefault();

        CanSplitSamples = info.CanSplitSamples;
        if (!CanSplitSamples)
        {
            SplitBySample = false;
            NoFx = false;
        }
        LastOutputFile = null;
        OverallProgress = 0;
        ShowPlannedLanes();
        Status = $"{info.Tracks.Count} {(info.Tracks.Count == 1 ? "track" : "tracks")}, {info.Voices.Count} voices.";
    }

    private static string Fallback(string value, string fallback) =>
        string.IsNullOrWhiteSpace(value) ? fallback : value;

    // Before a dump: the voices, or nothing yet for samples.
    private void ShowPlannedLanes()
    {
        if (IsDumping) return;
        Lanes.Clear();
        if (_song is not null && !SplitBySample)
            for (var i = 0; i < _song.Info.Voices.Count; i++)
                Lanes.Add(new LaneViewModel(i, _song.Info.Voices[i]));
        OnPropertyChanged(nameof(ShowLanesPlaceholder));
    }

    private bool CanChangeOutputFolder() => !IsDumping;

    [RelayCommand(CanExecute = nameof(CanChangeOutputFolder))]
    private async Task ChooseOutputFolderAsync()
    {
        if (await _dialogs.PickFolderAsync() is { } folder) OutputFolder = folder;
    }

    [RelayCommand(CanExecute = nameof(CanChangeOutputFolder))]
    private void UseSongFolder() => OutputFolder = null;

    private bool CanDump() => HasSong && SelectedTrack is not null && !IsDumping;

    [RelayCommand(CanExecute = nameof(CanDump))]
    private async Task DumpAsync()
    {
        if (_song is null || SelectedTrack is null) return;

        var options = new DumpOptions
        {
            Track = SelectedTrack.Index,
            Split = SplitBySample ? SplitMode.Samples : SplitMode.Voices,
            OutputDirectory = OutputFolder,
            NoFx = NoFx && CanSplitSamples,
        };

        ErrorMessage = null;
        LastOutputFile = null;
        OverallProgress = 0;
        foreach (var lane in Lanes) lane.Progress = 0;
        IsDumping = true;
        Status = SplitBySample ? "Finding the samples this track uses…" : "Dumping…";
        _cancellation = new CancellationTokenSource();
        _progressTimer.Start();

        var dump = Dumper.DumpAsync(_song, options, OnStart, OnProgress, _cancellation.Token);
        _dump = dump;
        try
        {
            var files = await dump;
            ApplyProgress();
            OverallProgress = 100;
            LastOutputFile = files.FirstOrDefault(f => f is not null);
            var folder = LastOutputFile is null ? "" : Path.GetDirectoryName(LastOutputFile);
            Status = $"Wrote {files.Count} files to {folder}.";
        }
        catch (OperationCanceledException)
        {
            ResetProgress();
            Status = "Cancelled. Files that weren't finished were removed.";
        }
        catch (MultidumperException e)
        {
            ResetProgress();
            ErrorMessage = e.Message;
            Status = "The dump failed. Files that weren't finished were removed.";
        }
        finally
        {
            _progressTimer.Stop();
            _cancellation.Dispose();
            _cancellation = null;
            IsDumping = false;
            if (SplitBySample && LastOutputFile is null) ShowPlannedLanes();
        }
    }

    // On the dump's thread, before rendering: the lanes are now known.
    private void OnStart(IReadOnlyList<string> lanes)
    {
        _laneFractions = new double[lanes.Count];
        Dispatcher.UIThread.Post(() =>
        {
            if (Lanes.Count != lanes.Count || Lanes.Select(l => l.Name).Where((n, i) => n != lanes[i]).Any())
            {
                Lanes.Clear();
                for (var i = 0; i < lanes.Count; i++) Lanes.Add(new LaneViewModel(i, lanes[i]));
            }
            OnPropertyChanged(nameof(ShowLanesPlaceholder));
            Status = $"Dumping {lanes.Count} {(SplitBySample ? "samples" : "voices")}…";
        });
    }

    // On worker threads; the timer picks the values up.
    private void OnProgress(LaneProgress p)
    {
        var fractions = _laneFractions;
        if ((uint)p.Lane >= (uint)fractions.Length) return;
        fractions[p.Lane] = p.Finished || p.Total <= TimeSpan.Zero ? 1 : Math.Min(1, p.Position / p.Total);
    }

    private void ApplyProgress()
    {
        var fractions = _laneFractions;
        if (fractions.Length == 0 || fractions.Length != Lanes.Count) return;
        double sum = 0;
        for (var i = 0; i < fractions.Length; i++)
        {
            var f = Volatile.Read(ref fractions[i]);
            sum += f;
            Lanes[i].Progress = f * 100;
            Lanes[i].IsDone = f >= 1;
        }
        OverallProgress = sum / fractions.Length * 100;
    }

    private void ResetProgress()
    {
        _laneFractions = [];
        OverallProgress = 0;
        foreach (var lane in Lanes)
        {
            lane.Progress = 0;
            lane.IsDone = false;
        }
    }

    private bool CanCancel() => IsDumping;

    [RelayCommand(CanExecute = nameof(CanCancel))]
    private async Task CancelAsync()
    {
        if (await _dialogs.ConfirmAsync("Stop dumping?", "Files that aren't finished yet will be removed.",
                "Stop", "Keep going"))
            RequestCancel();
    }

    private void RequestCancel()
    {
        if (_cancellation is null) return;
        Status = "Stopping…";
        _cancellation.Cancel();
    }

    private bool CanShowFiles() => LastOutputFile is not null;

    [RelayCommand(CanExecute = nameof(CanShowFiles))]
    private void ShowFiles()
    {
        if (LastOutputFile is not null) FileReveal.Reveal(LastOutputFile);
    }

    /// <summary>
    /// For closing the window mid-dump: asks, then cancels and waits for the
    /// dump to clean up. False means stay open.
    /// </summary>
    public async Task<bool> ConfirmCloseAsync()
    {
        if (!IsDumping) return true;
        if (!await _dialogs.ConfirmAsync("Quit while dumping?", "Files that aren't finished yet will be removed.",
                "Quit", "Keep dumping"))
            return false;
        RequestCancel();
        if (_dump is not null)
        {
            try
            {
                await _dump;
            }
            catch (Exception e) when (e is OperationCanceledException or MultidumperException)
            {
            }
        }
        return true;
    }

    public void Dispose()
    {
        _progressTimer.Stop();
        _cancellation?.Cancel();
        _song?.Dispose();
    }
}
