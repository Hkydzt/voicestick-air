using System.Diagnostics;

namespace VoiceStick.Settings;

internal sealed record LocalAgentInfo(string Id, string Name, string Path);

/// <summary>Detects mainstream coding agents installed on this Windows machine.</summary>
internal static class LocalAgentDetector
{
    private sealed record Probe(string Id, string Name, string[] ProcessTokens, string[] Commands, string[] PathTemplates);

    private static readonly Probe[] Probes =
    {
        new("claude_desktop", "Claude Desktop", new[] { "claude.exe" }, Array.Empty<string>(),
            new[] { "%APPDATA%\\Claude" }),
        new("claude_code", "Claude Code", new[] { "claude-code" }, new[] { "claude" },
            new[] { "%USERPROFILE%\\.claude" }),
        new("dsh", "DeepSeek Harness", new[] { "deepseek harness.exe" }, Array.Empty<string>(),
            new[] { "D:\\DSH\\DeepSeek Harness.exe" }),
        new("umacode", "UMACode", new[] { "umacode.exe" }, Array.Empty<string>(),
            new[] { @"%APPDATA%\Microsoft\Windows\Start Menu\Programs\UMACode.lnk", @"%USERPROFILE%\.uma\sessions" }),
        new("chatgpt", "ChatGPT（含 Codex）", new[] { "chatgpt.exe" }, Array.Empty<string>(),
            new[] { @"%USERPROFILE%\.codex\sessions" }),
        new("codex_cli", "OpenAI Codex CLI", new[] { "codex.exe" }, new[] { "codex" },
            new[] { "%USERPROFILE%\\.codex", "%APPDATA%\\Codex" }),
        new("gemini_cli", "Gemini CLI", new[] { "gemini.exe" }, new[] { "gemini" },
            new[] { "%USERPROFILE%\\.gemini" }),
        new("github_copilot", "GitHub Copilot CLI", new[] { "copilot.exe" }, new[] { "copilot" },
            new[] { "%USERPROFILE%\\.copilot" }),
        new("cursor", "Cursor", new[] { "cursor.exe", "cursor-agent.exe" }, new[] { "cursor", "cursor-agent" },
            new[] { "%USERPROFILE%\\.cursor" }),
        new("windsurf", "Windsurf", new[] { "windsurf.exe" }, new[] { "windsurf" },
            new[] { "%USERPROFILE%\\.windsurf", "%APPDATA%\\Windsurf" }),
        new("opencode", "OpenCode", new[] { "opencode.exe" }, new[] { "opencode" },
            new[] { "%USERPROFILE%\\.opencode", "%APPDATA%\\opencode" }),
        new("aider", "Aider", new[] { "aider.exe" }, new[] { "aider" },
            new[] { "%USERPROFILE%\\.aider.conf.yml" }),
        new("qwen_code", "Qwen Code", new[] { "qwen.exe" }, new[] { "qwen" },
            new[] { "%USERPROFILE%\\.qwen" }),
        new("cline", "Cline", new[] { "cline.exe" }, Array.Empty<string>(),
            new[] { "%USERPROFILE%\\.vscode\\extensions\\saoudrizwan.claude-dev-*" }),
        new("roo_code", "Roo Code", new[] { "roo.exe" }, Array.Empty<string>(),
            new[] { "%USERPROFILE%\\.vscode\\extensions\\rooveterinaryinc.roo-cline-*" }),
        new("kilo_code", "Kilo Code", new[] { "kilo.exe" }, Array.Empty<string>(),
            new[] { "%USERPROFILE%\\.vscode\\extensions\\kilocode.kilo-code-*" }),
        new("continue", "Continue", new[] { "continue.exe" }, new[] { "continue" },
            new[] { "%USERPROFILE%\\.vscode\\extensions\\continue.continue-*" }),
        new("trae", "Trae", new[] { "trae.exe" }, new[] { "trae" },
            new[] { "%LOCALAPPDATA%\\Programs\\Trae", "%APPDATA%\\Trae" }),
    };

    public static string NameForId(string id) =>
        Probes.FirstOrDefault(p => string.Equals(p.Id, id, StringComparison.Ordinal))?.Name ?? id;

    public static List<LocalAgentInfo> Detect()
    {
        var result = new List<LocalAgentInfo>();
        void Add(string id, string name, string path)
        {
            if (result.Any(x => x.Id == id)) return;
            result.Add(new LocalAgentInfo(id, name, path));
        }

        foreach (var process in Process.GetProcesses())
        {
            try
            {
                var path = process.MainModule?.FileName ?? "";
                if (path.Length == 0) continue;
                var lower = path.ToLowerInvariant();
                foreach (var probe in Probes)
                    if (probe.ProcessTokens.Any(t => lower.Contains(t, StringComparison.Ordinal)))
                        Add(probe.Id, probe.Name, path);
            }
            catch { /* access denied / exited process */ }
            finally { process.Dispose(); }
        }

        foreach (var probe in Probes)
        {
            foreach (var command in probe.Commands)
            {
                var path = FindOnPath(command);
                if (path != null) Add(probe.Id, probe.Name, path);
            }
            foreach (var template in probe.PathTemplates)
            {
                var path = FirstExistingPath(template);
                if (path != null) Add(probe.Id, probe.Name, path);
            }
        }
        return result;
    }

    private static string? FindOnPath(string command)
    {
        var pathEnv = Environment.GetEnvironmentVariable("PATH") ?? "";
        var exts = new[] { ".exe", ".cmd", ".bat", ".ps1" };
        foreach (var dir in pathEnv.Split(';', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            try
            {
                foreach (var ext in exts)
                {
                    var candidate = Path.Combine(dir, command + ext);
                    if (File.Exists(candidate)) return candidate;
                }
                var bare = Path.Combine(dir, command);
                if (File.Exists(bare)) return bare;
            }
            catch { }
        }
        return null;
    }

    private static string? FirstExistingPath(string template)
    {
        try
        {
            var expanded = Environment.ExpandEnvironmentVariables(template);
            if (expanded.Contains('*'))
            {
                var parent = Path.GetDirectoryName(expanded) ?? "";
                var pattern = Path.GetFileName(expanded);
                if (Directory.Exists(parent))
                    return Directory.GetDirectories(parent, pattern).FirstOrDefault();
                return null;
            }
            if (File.Exists(expanded) || Directory.Exists(expanded)) return expanded;
        }
        catch { }
        return null;
    }
}
