using System.Diagnostics;

namespace VoiceStick.Settings;

internal sealed record LocalAgentInfo(string Id, string Name, string Path);

internal static class LocalAgentDetector
{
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
                if (lower.Contains("windowsapps") && lower.EndsWith("claude.exe"))
                    Add("claude_desktop", "Claude Desktop", path);
                else if (lower.Contains("claude-code"))
                    Add("claude_code", "Claude Code", path);
                else if (lower.Contains("deepseek harness.exe"))
                    Add("dsh", "DeepSeek Harness", path);
            }
            catch { /* access denied / exited process */ }
            finally { process.Dispose(); }
        }

        const string dshPath = @"D:\DSH\DeepSeek Harness.exe";
        if (File.Exists(dshPath)) Add("dsh", "DeepSeek Harness", dshPath);
        return result;
    }
}
