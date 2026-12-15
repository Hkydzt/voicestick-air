using System.Globalization;
using System.Text;

namespace VoiceStick.Settings;

/// <summary>Small TOML reader/writer for VoiceStick's settings.
/// It replaces only the named top-level keys and named-table keys; unknown
/// keys, device tables and formatting stay untouched.</summary>
internal sealed class ConfigStore
{
    private readonly string _path;
    private readonly List<string> _lines = new();
    private readonly Dictionary<string, string> _overrides = new(StringComparer.Ordinal);
    private readonly Dictionary<string, string> _tableOverrides = new(StringComparer.Ordinal);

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
        _tableOverrides.Clear();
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

    public void SetStringArray(string key, IEnumerable<string> values)
    {
        _overrides[key] = "[" + string.Join(", ", values.Select(Quote)) + "]";
    }

    public List<string> GetStringArray(string key)
    {
        var raw = (Lookup(key) ?? "").Trim();
        var result = new List<string>();
        for (var i = 0; i < raw.Length; i++)
        {
            if (raw[i] != '"') continue;
            var sb = new StringBuilder();
            i++;
            for (; i < raw.Length; i++)
            {
                var c = raw[i];
                if (c == '\\' && i + 1 < raw.Length)
                {
                    var n = raw[++i];
                    sb.Append(n switch { 'n' => '\n', 'r' => '\r', 't' => '\t', '"' => '"', '\\' => '\\', _ => n });
                }
                else if (c == '"') break;
                else sb.Append(c);
            }
            result.Add(sb.ToString());
        }
        return result;
    }

    private static string TableKey(string section, string key) => section + "\u001f" + key;

    private (int Start, int End) FindTable(string section)
    {
        for (var i = 0; i < _lines.Count; i++)
        {
            var t = _lines[i].Trim();
            if (!t.StartsWith('[') || !t.EndsWith(']')) continue;
            if (t[1..^1].Trim() != section) continue;
            var j = i + 1;
            while (j < _lines.Count && !_lines[j].TrimStart().StartsWith("[")) j++;
            return (i + 1, j);
        }
        return (-1, -1);
    }

    public string GetTableString(string section, string key, string fallback = "")
    {
        if (_tableOverrides.TryGetValue(TableKey(section, key), out var changed)) return Unquote(changed);
        var (start, end) = FindTable(section);
        for (var i = start; start >= 0 && i < end; i++)
            if (TrySplit(_lines[i], out var k, out var v) && k == key) return Unquote(v);
        return fallback;
    }

    public bool GetTableBool(string section, string key, bool fallback)
    {
        var text = GetTableString(section, key, "");
        return text.Length == 0 ? fallback : text.Equals("true", StringComparison.OrdinalIgnoreCase);
    }

    public void SetTableString(string section, string key, string value) =>
        _tableOverrides[TableKey(section, key)] = Quote(value);

    public void SetTableBool(string section, string key, bool value) =>
        _tableOverrides[TableKey(section, key)] = value ? "true" : "false";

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
            else output.Add(line);
        }
        foreach (var pair in _overrides)
            if (!written.Contains(pair.Key)) output.Add(pair.Key + " = " + pair.Value);
        for (; i < _lines.Count; i++) output.Add(_lines[i]);

        if (_tableOverrides.Count > 0)
        {
            string? section = null;
            for (var n = 0; n < output.Count; n++)
            {
                var t = output[n].Trim();
                if (t.StartsWith('[') && t.EndsWith(']'))
                {
                    section = t[1..^1].Trim();
                    continue;
                }
                if (section == null) continue;
                if (TrySplit(output[n], out var key, out _) &&
                    _tableOverrides.TryGetValue(TableKey(section, key), out var raw))
                {
                    output[n] = key + " = " + raw;
                }
            }
        }

        File.WriteAllLines(_path, output, new UTF8Encoding(false));
        _lines.Clear();
        _lines.AddRange(output);
        _overrides.Clear();
        _tableOverrides.Clear();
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
