using System.Net.Http;
using System.Text;
using System.Text.Json;

namespace VoiceStick.Settings;

internal sealed record TrialApiResult(string ApiKey, string Url, string Error);

internal static class TrialApiClient
{
    public static async Task<TrialApiResult> ApplyAsync(string cloudWebsocketUrl, string deviceId)
    {
        Uri uri;
        try { uri = new Uri(cloudWebsocketUrl.Trim()); }
        catch { return new TrialApiResult("", "", "VoiceStick Cloud 服务地址无效。"); }
        if (uri.Scheme is not ("wss" or "ws" or "https" or "http"))
            return new TrialApiResult("", "", "VoiceStick Cloud 服务地址无效。");

        var scheme = uri.Scheme is "wss" or "https" ? "https" : "http";
        var authority = uri.IsDefaultPort ? uri.Host : uri.Host + ":" + uri.Port;
        var applyUrl = scheme + "://" + authority + "/voicestick/api-key/apply";
        var payload = string.IsNullOrEmpty(deviceId) ? "{}" :
            JsonSerializer.Serialize(new Dictionary<string, string> { ["device_id"] = deviceId });

        try
        {
            using var client = new HttpClient { Timeout = TimeSpan.FromSeconds(15) };
            using var content = new StringContent(payload, Encoding.UTF8, "application/json");
            using var response = await client.PostAsync(applyUrl, content);
            var body = await response.Content.ReadAsStringAsync();
            try
            {
                using var json = JsonDocument.Parse(body);
                var root = json.RootElement;
                var apiKey = root.TryGetProperty("api_key", out var keyEl) ? keyEl.GetString() ?? "" : "";
                var url = root.TryGetProperty("url", out var urlEl) ? urlEl.GetString() ?? "" : "";
                var message = root.TryGetProperty("message", out var msgEl) ? msgEl.GetString() ?? "" : "";
                var error = root.TryGetProperty("error", out var errEl) ? errEl.GetString() ?? "" : "";
                if (apiKey.Length > 0 || url.Length > 0) return new TrialApiResult(apiKey, url, "");
                if (message.Length > 0) return new TrialApiResult("", "", message);
                if (error.Length > 0) return new TrialApiResult("", "", error);
            }
            catch (JsonException) { }
            return new TrialApiResult("", "", (int)response.StatusCode >= 400
                ? "VoiceStick Cloud 请求失败：HTTP " + (int)response.StatusCode
                : "VoiceStick Cloud 返回了无效响应。");
        }
        catch (Exception ex)
        {
            return new TrialApiResult("", "", "VoiceStick Cloud 请求失败：" + ex.Message);
        }
    }
}
