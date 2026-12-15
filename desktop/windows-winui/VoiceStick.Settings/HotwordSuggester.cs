using System.Text;

namespace VoiceStick.Settings;

/// <summary>Port of the Win32 settings dialog's new hotword extractor.
/// CJK 2-4 character n-grams are scored by count*length and overlapping
/// candidates are suppressed (longer candidate wins).</summary>
internal static class HotwordSuggester
{
    private static readonly HashSet<string> Stop = new(StringComparer.Ordinal)
    {
        "the","and","for","you","that","with","this","are","was","have","not",
        "but","they","his","her","its","our","your","all","can","get","use",
        "etc","has","had","will","would","there","from","what","when","which",
        "how","about","com","www","http","https",
        "这个","那个","然后","就是","因为","所以","可以","没有","一个","什么",
        "怎么","这样","那样","时候","不是","还是","或者","如果","但是","现在",
        "今天","明天","关于","进行","需要","可能","真的","其实","当然","已经",
        "比较","我们","你们","他们","她们","它们","自己","大家","这里","那里",
        "这些","哪些"
    };

    private sealed class Candidate
    {
        public string Text = "";
        public string Key = "";
        public int Count;
        public int Length;
    }

    public static List<string> ParseHotwords(string text) => text
        .Split(new[] { ',', '，', '\n', '\r', '\t', ' ' }, StringSplitOptions.RemoveEmptyEntries)
        .Select(x => x.Trim()).Where(x => x.Length > 0).Distinct(StringComparer.OrdinalIgnoreCase).ToList();

    public static string JoinHotwords(IEnumerable<string> hotwords) => string.Join(", ", hotwords);

    public static string Suggest(string currentText, string historyPath)
    {
        var existing = ParseHotwords(currentText);
        var existingLower = new HashSet<string>(existing.Select(x => x.ToLowerInvariant()), StringComparer.Ordinal);
        var counts = new Dictionary<string, Candidate>(StringComparer.Ordinal);

        void Add(string text)
        {
            var key = text.ToLowerInvariant();
            if (!counts.TryGetValue(key, out var c)) { c = new Candidate { Key = key }; counts[key] = c; }
            if (c.Text.Length == 0) c.Text = text;
            c.Count++;
            c.Length = text.Length;
        }

        if (!File.Exists(historyPath)) return currentText;

        foreach (var line in File.ReadLines(historyPath, Encoding.UTF8))
        {
            var p1 = line.IndexOf('\t');
            var p2 = p1 >= 0 ? line.IndexOf('\t', p1 + 1) : -1;
            if (p2 < 0) continue;
            var text = line[(p2 + 1)..];
            var run = new StringBuilder();
            void Flush()
            {
                var s = run.ToString();
                for (var n = 2; n <= 4; n++)
                    for (var i = 0; i + n <= s.Length; i++) Add(s.Substring(i, n));
                run.Clear();
            }
            for (var i = 0; i < text.Length; i++)
            {
                var c = text[i];
                if (c >= 0x4E00 && c <= 0x9FFF) { run.Append(c); continue; }
                Flush();
                if (char.IsAsciiLetter(c))
                {
                    var j = i;
                    while (j < text.Length && (char.IsAsciiLetterOrDigit(text[j]) || " _+#-.".Contains(text[j]))) j++;
                    var token = text[i..j];
                    if (token.Length >= 3) Add(token);
                    i = j - 1;
                }
            }
            Flush();
        }

        var ranked = counts.Values
            .Where(c => c.Count >= 3 && !Stop.Contains(c.Key))
            .Where(c => !existingLower.Any(ex => ex.Contains(c.Key) || c.Key.Contains(ex)))
            .OrderByDescending(c => (long)c.Count * c.Length)
            .ThenByDescending(c => c.Count).ThenByDescending(c => c.Length).ThenBy(c => c.Text, StringComparer.Ordinal)
            .ToList();

        var chosen = new List<Candidate>();
        foreach (var c in ranked)
        {
            if (chosen.Any(s => s.Key.Contains(c.Key) || c.Key.Contains(s.Key))) continue;
            chosen.Add(c);
            if (chosen.Count >= 20) break;
        }
        return chosen.Count == 0 ? currentText : JoinHotwords(existing.Concat(chosen.Select(c => c.Text)));
    }
}
