using Multidumper.Native;

namespace Multidumper.Gui.ViewModels;

public sealed class TrackViewModel(int index, TrackInfo info)
{
    public int Index { get; } = index;
    public string Number { get; } = (index + 1).ToString();
    public string Title { get; } = string.IsNullOrWhiteSpace(info.Name) ? $"Track {index + 1}" : info.Name;
    public string Author { get; } = info.Author;
    public bool HasAuthor => !string.IsNullOrWhiteSpace(Author);
}
