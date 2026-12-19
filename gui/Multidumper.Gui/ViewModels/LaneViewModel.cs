using CommunityToolkit.Mvvm.ComponentModel;

namespace Multidumper.Gui.ViewModels;

/// <summary>One output file: a voice, or a sample.</summary>
public sealed partial class LaneViewModel(int index, string name) : ObservableObject
{
    public int Index { get; } = index;
    public string Number { get; } = (index + 1).ToString();
    public string Name { get; } = name;

    /// <summary>0 to 100.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(PercentText))]
    public partial double Progress { get; set; }

    [ObservableProperty]
    public partial bool IsDone { get; set; }

    public string PercentText => Progress <= 0 ? "" : $"{Progress:0}%";
}
