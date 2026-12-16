using System.Text;

namespace VoiceStick.Settings;

internal sealed record InputHistoryEntry(string Timestamp, string Device, string Text)
{
    public string Display => $"{Timestamp}  [{Device}]  {Text}";
}

internal static class InputHistoryStore
{
    public const int MaxEntries = 10;

    public static List<InputHistoryEntry> LoadLatest(string path, int max = MaxEntries)
    {
        var result = new List<InputHistoryEntry>();
        try
        {
            if (!File.Exists(path)) return result;
            foreach (var line in File.ReadLines(path, Encoding.UTF8))
            {
                var p1 = line.IndexOf('\t');
                var p2 = p1 >= 0 ? line.IndexOf('\t', p1 + 1) : -1;
                if (p2 < 0) continue;
                result.Add(new InputHistoryEntry(line[..p1], line[(p1 + 1)..p2], line[(p2 + 1)..]));
            }
            if (result.Count > max) result = result.GetRange(result.Count - max, max);
        }
        catch { }
        return result;
    }
}
