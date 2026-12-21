using System.Diagnostics;
using System.Globalization;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.Graphics;
using Windows.Storage.Pickers;

namespace VoiceStick.Settings;

public sealed partial class MainWindow : Window
{
    private readonly ConfigStore _store = new(ConfigStore.DefaultPath);
    private bool _loading;
    private int _currentProviderIndex;
    private string _voiceKey = "";
    private string _openAiKey = "";
    private GestureSettings _gestures = new();
    private List<string> _agentNotifyAgents = new();

    public MainWindow()
    {
        File.AppendAllText(Path.Combine(Path.GetTempPath(), "voicestick-settings-winui.log"), DateTime.Now.ToString("s") + " MainWindow ctor start\n");
        InitializeComponent();
        Title = "VoiceStick 设置";
        AppWindow.Resize(new SizeInt32(1120, 800));
        if (MicaController.IsSupported()) SystemBackdrop = new MicaBackdrop();
        Closed += (_, _) => Application.Current.Exit();
        Nav.SelectedItem = Nav.MenuItems[0];
        LoadData();
        ApiKeyBox.PasswordChanged += (_, _) => UpdateTrialVisibility();
        UpdateTrialVisibility();
        File.AppendAllText(Path.Combine(Path.GetTempPath(), "voicestick-settings-winui.log"), DateTime.Now.ToString("s") + " MainWindow ctor end\n");
    }

    private static void SelectByTag(ComboBox combo, string tag)
    {
        for (var i = 0; i < combo.Items.Count; i++)
        {
            if (combo.Items[i] is ComboBoxItem item && string.Equals(item.Tag?.ToString(), tag, StringComparison.Ordinal))
            {
                combo.SelectedIndex = i;
                return;
            }
        }
        combo.SelectedIndex = 0;
    }

    private static string TagOf(ComboBox combo) =>
        (combo.SelectedItem as ComboBoxItem)?.Tag?.ToString() ?? "";

    private void LoadData()
    {
        _loading = true;
        _store.Load();

        SelectByTag(ProviderCombo, _store.GetString("asr_provider", "voicestick_cloud"));
        _currentProviderIndex = Math.Max(0, ProviderCombo.SelectedIndex);
        _voiceKey = _store.GetString("voicestick_api_key");
        _openAiKey = _store.GetString("openai_api_key");
        ApiKeyBox.Password = _currentProviderIndex == 1 ? _openAiKey : _voiceKey;
        HotwordsBox.Text = _store.GetString("asr_hotwords");

        LlmBaseBox.Text = _store.GetString("llm_base_url", "https://api.openai.com/v1");
        UpdateSourceBox.Text = _store.GetString("update_source", "Hkydzt/voicestick-air");
        LlmModelBox.Text = _store.GetString("llm_model", "gpt-5.5");
        LlmKeyBox.Password = _store.GetString("llm_api_key");
        SelectByTag(RefineLangCombo, _store.GetString("refine_language", "auto"));
        SelectByTag(PolishLevelCombo, _store.GetString("polish_level", "standard"));
        SelectByTag(PolishModeCombo, _store.GetString("polish_mode", "auto"));

        SelectByTag(UiFontCombo, _store.GetString("ui_font_family", "Microsoft YaHei UI"));
        SelectByTag(UiFontScaleCombo, _store.GetInt("ui_font_scale_percent", 100).ToString(CultureInfo.InvariantCulture));
        SelectByTag(OverlaySizeCombo, _store.GetString("overlay_size", "standard"));

        SelectByTag(SensXCombo, _store.GetInt("mouse_sensitivity_x_percent", 150).ToString(CultureInfo.InvariantCulture));
        SelectByTag(SensYCombo, _store.GetInt("mouse_sensitivity_y_percent", 150).ToString(CultureInfo.InvariantCulture));
        SelectByTag(AudioVolumeCombo, _store.GetInt("audio_cue_volume_percent", 80).ToString(CultureInfo.InvariantCulture));

        AgentAlertsToggle.IsOn = _store.GetBool("agent_alerts_enabled", false);
        AgentPortBox.Value = _store.GetInt("agent_alerts_port", 17860);
        _agentNotifyAgents = _store.GetStringArray("agent_notify_agents");
        UpdateAgentListText();
        _gestures = GestureSettings.Load(_store);

        DebugAudioToggle.IsOn = _store.GetBool("debug_audio_cache", false);
        DebugDirBox.Text = _store.GetString("debug_audio_dir", Path.Combine(ConfigStore.ConfigDirectory, "DebugAudio"));

        StatusText.Text = "配置文件：" + _store.FilePath;
        _loading = false;
        UpdateTrialVisibility();
        RefreshInputHistoryView();
    }

    private void UpdateTrialVisibility()
    {
        ApplyTrialButton.Visibility = TagOf(ProviderCombo) == "voicestick_cloud" && ApiKeyBox.Password.Length == 0
            ? Visibility.Visible : Visibility.Collapsed;
    }

    private void UpdateAgentListText()
    {
        if (_agentNotifyAgents.Count == 0)
        {
            AgentListText.Text = "已选择：未设置（不筛选，全部接收）";
            return;
        }
        var names = _agentNotifyAgents.Select(LocalAgentDetector.NameForId).Distinct(StringComparer.Ordinal);
        AgentListText.Text = "已选择：" + string.Join("、", names);
    }

    private void RefreshInputHistoryView()
    {
        try
        {
            var path = Path.Combine(ConfigStore.ConfigDirectory, "history.tsv");
            var entries = InputHistoryStore.LoadLatest(path);
            HistoryList.Items.Clear();
            foreach (var entry in entries) HistoryList.Items.Add(entry.Display);
            HistorySummaryText.Text = entries.Count == 0
                ? "暂无输入历史"
                : "最近 " + entries.Count + " 条（最多保留 10 条）";
        }
        catch (Exception ex)
        {
            HistorySummaryText.Text = "读取输入历史失败：" + ex.Message;
        }
    }

    private void Nav_SelectionChanged(NavigationView sender, NavigationViewSelectionChangedEventArgs args)
    {
        var tag = (args.SelectedItemContainer as NavigationViewItem)?.Tag?.ToString() ?? "recognition";
        RecognitionPage.Visibility = tag == "recognition" ? Visibility.Visible : Visibility.Collapsed;
        PolishPage.Visibility = tag == "polish" ? Visibility.Visible : Visibility.Collapsed;
        DisplayPage.Visibility = tag == "display" ? Visibility.Visible : Visibility.Collapsed;
        InputPage.Visibility = tag == "input" ? Visibility.Visible : Visibility.Collapsed;
        AgentPage.Visibility = tag == "agent" ? Visibility.Visible : Visibility.Collapsed;
        DebugPage.Visibility = tag == "debug" ? Visibility.Visible : Visibility.Collapsed;
        HistoryPage.Visibility = tag == "history" ? Visibility.Visible : Visibility.Collapsed;
        if (tag == "history") RefreshInputHistoryView();
        ContentScroll.ChangeView(null, 0, null, true);
    }

    private void ProviderCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading || ProviderCombo.SelectedIndex < 0) return;
        var next = ProviderCombo.SelectedIndex;
        if (next == _currentProviderIndex) return;
        if (_currentProviderIndex == 1) _openAiKey = ApiKeyBox.Password;
        else _voiceKey = ApiKeyBox.Password;
        _currentProviderIndex = next;
        ApiKeyBox.Password = next == 1 ? _openAiKey : _voiceKey;
        UpdateTrialVisibility();
    }

    private async void Save_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            _store.Load();
            _store.SetString("asr_provider", TagOf(ProviderCombo));
            if (_currentProviderIndex == 1) _openAiKey = ApiKeyBox.Password;
            else _voiceKey = ApiKeyBox.Password;
            _store.SetString("voicestick_api_key", _voiceKey);
            _store.SetString("openai_api_key", _openAiKey);
            _store.SetString("asr_hotwords", HotwordSuggester.JoinHotwords(HotwordSuggester.ParseHotwords(HotwordsBox.Text)));

            var llmBase = LlmBaseBox.Text.Trim();
            if (llmBase.Length > 0) _store.SetString("llm_base_url", llmBase);
            var llmModel = LlmModelBox.Text.Trim();
            if (llmModel.Length > 0) _store.SetString("llm_model", llmModel);
            _store.SetString("llm_api_key", LlmKeyBox.Password);

            _store.SetString("refine_language", TagOf(RefineLangCombo));
            _store.SetString("polish_level", TagOf(PolishLevelCombo));
            _store.SetString("polish_mode", TagOf(PolishModeCombo));
            _store.SetString("ui_font_family", TagOf(UiFontCombo));
            if (int.TryParse(TagOf(UiFontScaleCombo), NumberStyles.Integer, CultureInfo.InvariantCulture, out var scale))
                _store.SetInt("ui_font_scale_percent", scale);
            _store.SetString("overlay_size", TagOf(OverlaySizeCombo));

            if (int.TryParse(TagOf(SensXCombo), NumberStyles.Integer, CultureInfo.InvariantCulture, out var sx))
                _store.SetInt("mouse_sensitivity_x_percent", sx);
            if (int.TryParse(TagOf(SensYCombo), NumberStyles.Integer, CultureInfo.InvariantCulture, out var sy))
                _store.SetInt("mouse_sensitivity_y_percent", sy);
            if (int.TryParse(TagOf(AudioVolumeCombo), NumberStyles.Integer, CultureInfo.InvariantCulture, out var vol))
                _store.SetInt("audio_cue_volume_percent", vol);

            _store.SetBool("agent_alerts_enabled", AgentAlertsToggle.IsOn);
            if (!double.IsNaN(AgentPortBox.Value))
            {
                var port = (int)Math.Round(AgentPortBox.Value);
                if (port >= 1024 && port <= 65535) _store.SetInt("agent_alerts_port", port);
            }
            _store.SetBool("debug_audio_cache", DebugAudioToggle.IsOn);
            var updateSource = UpdateSourceBox.Text.Trim();
            if (updateSource.Length > 0) _store.SetString("update_source", updateSource);
            var debugDir = DebugDirBox.Text.Trim();
            if (debugDir.Length > 0) _store.SetString("debug_audio_dir", debugDir);

            _gestures.Store(_store);
            _store.SetStringArray("agent_notify_agents", _agentNotifyAgents);
            _store.Save();
            StatusText.Text = "已保存";
            await Task.Delay(120);
            Close();
        }
        catch (Exception ex)
        {
            await ShowMessage("保存失败", ex.Message);
        }
    }

    private void Cancel_Click(object sender, RoutedEventArgs e) => Close();

    private async void SuggestHotwords_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            var history = Path.Combine(ConfigStore.ConfigDirectory, "history.tsv");
            var before = HotwordsBox.Text;
            var after = HotwordSuggester.Suggest(before, history);
            if (string.Equals(after, before, StringComparison.Ordinal))
            {
                await ShowMessage("从历史生成热词", "历史记录里还没有足够的高频词。多录几句再试。");
                return;
            }
            HotwordsBox.Text = after;
            StatusText.Text = "已追加候选热词，请检查后保存。";
        }
        catch (Exception ex)
        {
            await ShowMessage("从历史生成热词", ex.Message);
        }
    }

    private async void Browse_Click(object sender, RoutedEventArgs e)
    {
        var picker = new FolderPicker();
        picker.FileTypeFilter.Add("*");
        var hwnd = WinRT.Interop.WindowNative.GetWindowHandle(this);
        WinRT.Interop.InitializeWithWindow.Initialize(picker, hwnd);
        var folder = await picker.PickSingleFolderAsync();
        if (folder != null) DebugDirBox.Text = folder.Path;
    }

    private void ViewDeviceLog_Click(object sender, RoutedEventArgs e)
    {
        var path = Path.Combine(ConfigStore.ConfigDirectory, "device_history.log");
        if (!File.Exists(path)) File.WriteAllText(path, "");
        Process.Start(new ProcessStartInfo(path) { UseShellExecute = true });
    }

    private void OpenConfigFolder_Click(object sender, RoutedEventArgs e)
    {
        Directory.CreateDirectory(ConfigStore.ConfigDirectory);
        Process.Start(new ProcessStartInfo("explorer.exe", ConfigStore.ConfigDirectory) { UseShellExecute = true });
    }

    private async void ButtonGestures_Click(object sender, RoutedEventArgs e)
    {
        var editor = new GestureEditorContent(_gestures);
        var dialog = new ContentDialog
        {
            Title = "按键手势",
            Content = editor.Root,
            PrimaryButtonText = "保存",
            CloseButtonText = "取消",
            DefaultButton = ContentDialogButton.Primary,
            XamlRoot = RootGrid.XamlRoot,
            MaxWidth = 760,
            MinWidth = 560
        };
        if (await dialog.ShowAsync() == ContentDialogResult.Primary)
        {
            _gestures = editor.Read();
            StatusText.Text = "按键手势已更新，点击「保存」生效。";
        }
    }

    private async void AgentScan_Click(object sender, RoutedEventArgs e)
    {
        var agents = LocalAgentDetector.Detect();
        if (agents.Count == 0)
        {
            await ShowMessage("扫描 Agent", "未在本机发现可识别的主流 Agent（Claude Code / Claude Desktop / DeepSeek Harness / Codex CLI / Gemini CLI / Copilot / Cursor 等）。");
            return;
        }
        var entries = new List<LocalAgentInfo>(agents);
        foreach (var id in _agentNotifyAgents)
        {
            if (entries.Any(a => string.Equals(a.Id, id, StringComparison.Ordinal))) continue;
            entries.Add(new LocalAgentInfo(id, LocalAgentDetector.NameForId(id), "已配置（本次未检测到）"));
        }
        var picker = new AgentPickerContent(entries, _agentNotifyAgents, _agentNotifyAgents.Count == 0);
        var dialog = new ContentDialog
        {
            Title = "扫描本机 Agent",
            Content = picker.Root,
            PrimaryButtonText = "确定",
            CloseButtonText = "取消",
            DefaultButton = ContentDialogButton.Primary,
            XamlRoot = RootGrid.XamlRoot
        };
        if (await dialog.ShowAsync() != ContentDialogResult.Primary) return;
        _agentNotifyAgents = picker.SelectedIds;
        UpdateAgentListText();
        StatusText.Text = "已选择 " + _agentNotifyAgents.Count + " 个 Agent，点击「保存」生效。";
    }

    private async void ApplyTrial_Click(object sender, RoutedEventArgs e)
    {
        if (TagOf(ProviderCombo) != "voicestick_cloud") return;
        var previous = ApplyTrialButton.Content;
        ApplyTrialButton.IsEnabled = false;
        ApplyTrialButton.Content = "正在领取…";
        try
        {
            var url = _store.GetString("voicestick_cloud_url", "wss://api.xiaozhi.me/voicestick/asr/");
            var ids = _store.GetString("paired_device_ids", "");
            var deviceId = ids.Split(new[] { ',', ' ' }, StringSplitOptions.RemoveEmptyEntries).FirstOrDefault() ?? "";
            var result = await TrialApiClient.ApplyAsync(url, deviceId);
            if (!string.IsNullOrEmpty(result.ApiKey))
            {
                _voiceKey = result.ApiKey;
                ApiKeyBox.Password = result.ApiKey;
                UpdateTrialVisibility();
                return;
            }
            if (!string.IsNullOrEmpty(result.Url))
            {
                Process.Start(new ProcessStartInfo(result.Url) { UseShellExecute = true });
                return;
            }
            await ShowMessage("无法领取试用激活码",
                string.IsNullOrEmpty(result.Error) ? "无法领取试用激活码。" : result.Error);
        }
        catch (Exception ex)
        {
            await ShowMessage("无法领取试用激活码", ex.Message);
        }
        finally
        {
            ApplyTrialButton.Content = previous;
            ApplyTrialButton.IsEnabled = true;
            UpdateTrialVisibility();
        }
    }

    private async Task ShowMessage(string title, string message)
    {
        var dialog = new ContentDialog
        {
            Title = title,
            Content = message,
            CloseButtonText = "确定",
            XamlRoot = RootGrid.XamlRoot
        };
        await dialog.ShowAsync();
    }
}