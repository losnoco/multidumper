using Avalonia;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Markup.Xaml;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Platform.Storage;
using Multidumper.Gui.Services;
using Multidumper.Gui.ViewModels;
using Multidumper.Gui.Views;

namespace Multidumper.Gui;

public partial class App : Application
{
    public override void Initialize()
    {
        AvaloniaXamlLoader.Load(this);
        if (MotionPreference.AnimationsEnabled())
            Styles.Add(new StyleInclude(new Uri("avares://Multidumper/"))
            {
                Source = new Uri("avares://Multidumper/Theme/Motion.axaml"),
            });
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop)
        {
            var window = new MainWindow();
            var viewModel = new MainViewModel(window);
            window.DataContext = viewModel;
            desktop.MainWindow = window;
            desktop.ShutdownRequested += (_, _) => viewModel.Dispose();

            // `Multidumper song.spc` opens it straight away.
            if (desktop.Args is [var path, ..] && File.Exists(path))
                window.Opened += async (_, _) => await viewModel.LoadAsync(Path.GetFullPath(path));

            // Files opened from Finder (Open With, or dropped on the Dock
            // icon). Subscribed before any await so the launch file isn't missed.
            if (this.TryGetFeature<IActivatableLifetime>() is { } activatable)
                activatable.Activated += async (_, e) =>
                {
                    if (e is FileActivatedEventArgs { Kind: ActivationKind.File } files &&
                        files.Files.Select(f => f.TryGetLocalPath()).FirstOrDefault(p => p is not null) is { } file)
                        await viewModel.LoadAsync(file);
                };
        }
        base.OnFrameworkInitializationCompleted();
    }
}
