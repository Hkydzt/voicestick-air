using System.Globalization;
using System.Text;

namespace VoiceStick.Settings;

/// <summary>Small TOML reader/writer for VoiceStick's top-level settings keys.
/// It only replaces top-level key lines and leaves every table (output,
/// button_gestures, tilt_gestures, device.*) untouched.</summary>
internal sealed class ConfigStore
{
    private readonly string _path;
    private readonly List<string> _lines = new();
    private readonly Dictionary<string, string> _overrides = new(StringComparer.Ordinal);

    public static string ConfigDirectory =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "VoiceStick");

    public static string DefaultPath => Path.Combine(ConfigDirectory, "config.toml");
    public string FilePath => _path;

    public ConfigStore(string path)
    {
        _path = path;
        Load();
    }

    public void Load()
    {
        _lines.Clear();
        if (File.Exists(_path))
            _lines.AddRange(File.ReadAllLines(_path, Encoding.UTF8));
        _overrides.Clear();
    }

    private static bool TrySplit(string line, out string key, out string value)
    {
        key = "";
        value = "";
        var trimmed = line.TrimStart();
        if (trimmed.Length == 0 || trimmed.StartsWith('#') || trimmed.StartsWith('['))
            return false;
        var idx = line.IndexOf('=');
        if (idx <= 0) return false;
        key = line[..idx].Trim();
        value = line[(idx + 1)..].Trim();
        return key.Length > 0;
    }

    private string? Lookup(string key)
    {
        if (_overrides.TryGetValue(key, out var changed))
            return Unquote(changed);
        foreach (var line in _lines)
        {
            if (line.TrimStart().StartsWith("[")) break;
            if (TrySplit(line, out var k, out var v) && k == key) return Unquote(v);
        }
        return null;
    }

    public string GetString(string key, string fallback = "") => Lookup(key) ?? fallback;

    public int GetInt(string key, int fallback)
    {
        var text = Lookup(key);
        return text != null && int.TryParse(text, NumberStyles.Integer, CultureInfo.InvariantCulture, out var v)
            ? v : fallback;
    }

    public bool GetBool(string key, bool fallback)
    {
        var text = Lookup(key);
        if (text == null) return fallback;
        return text.Equals("true", StringComparison.OrdinalIgnoreCase);
    }

    public void SetString(string key, string value) => _overrides[key] = Quote(value);
    public void SetInt(string key, int value) => _overrides[key] = value.ToString(CultureInfo.InvariantCulture);
    public void SetBool(string key, bool value) => _overrides[key] = value ? "true" : "false";

    public void Save()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(_path)!);
        var output = new List<string>();
        var written = new HashSet<string>(StringComparer.Ordinal);
        var i = 0;
        for (; i < _lines.Count; i++)
        {
            var line = _lines[i];
            if (line.TrimStart().StartsWith("[")) break;
            if (TrySplit(line, out var key, out _) && _overrides.ContainsKey(key))
            {
                output.Add(key + " = " + _overrides[key]);
                written.Add(key);
            }
            else
            {
                output.Add(line);
            }
        }
        foreach (var pair in _overrides)
        {
            if (!written.Contains(pair.Key)) output.Add(pair.Key + " = " + pair.Value);
        }
        for (; i < _lines.Count; i++) output.Add(_lines[i]);
        File.WriteAllLines(_path, output, new UTF8Encoding(false));
        _lines.Clear();
        _lines.AddRange(output);
        _overrides.Clear();
    }

    private static string Quote(string value)
    {
        var sb = new StringBuilder(value.Length + 2);
        sb.Append('"');
        foreach (var c in value)
        {
            switch (c)
            {
                case '\\': sb.Append("\\\\"); break;
                case '"': sb.Append("\\\""); break;
                case '\n': sb.Append("\\n"); break;
                case '\r': sb.Append("\\r"); break;
                case '\t': sb.Append("\\t"); break;
                default: sb.Append(c); break;
            }
        }
        sb.Append('"');
        return sb.ToString();
    }

    private static string Unquote(string raw)
    {
        raw = raw.Trim();
        if (raw.Length < 2 || raw[0] != '"' || raw[^1] != '"') return raw;
        var inner = raw[1..^1];
        var sb = new StringBuilder(inner.Length);
        for (var i = 0; i < inner.Length; i++)
        {
            var c = inner[i];
            if (c != '\\' || i + 1 >= inner.Length) { sb.Append(c); continue; }
            var n = inner[++i];
            sb.Append(n switch { 'n' => '\n', 'r' => '\r', 't' => '\t', '"' => '"', '\\' => '\\', _ => n });
        }
        return sb.ToString();
    }
}
