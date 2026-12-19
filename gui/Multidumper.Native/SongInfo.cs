using System.Text.Json.Serialization;

namespace Multidumper.Native;

public enum SongFormat
{
    Gme,
    Spu,
}

public sealed record ContainerInfo(
    [property: JsonPropertyName("system")] string System,
    [property: JsonPropertyName("game")] string Game,
    [property: JsonPropertyName("dumper")] string Dumper,
    [property: JsonPropertyName("copyright")] string Copyright);

public sealed record TrackInfo(
    [property: JsonPropertyName("name")] string Name,
    [property: JsonPropertyName("author")] string Author,
    [property: JsonPropertyName("comment")] string Comment);

public sealed record SongInfo(
    [property: JsonPropertyName("format")] string FormatName,
    [property: JsonPropertyName("sampleRate")] int SampleRate,
    [property: JsonPropertyName("canSplitSamples")] bool CanSplitSamples,
    [property: JsonPropertyName("containerinfo")] ContainerInfo Container,
    [property: JsonPropertyName("songs")] IReadOnlyList<TrackInfo> Tracks,
    [property: JsonPropertyName("channels")] IReadOnlyList<string> Voices)
{
    [JsonIgnore]
    public SongFormat Format => FormatName == "spu" ? SongFormat.Spu : SongFormat.Gme;
}

[JsonSerializable(typeof(SongInfo))]
internal sealed partial class SongInfoJsonContext : JsonSerializerContext;
