namespace VoiceStick.Settings;

internal sealed class GestureSettings
{
    public string SecondarySingle { get; set; } = "cancel_restore";
    public string SecondaryDouble { get; set; } = "none";
    public string SecondaryLong { get; set; } = "none";
    public bool TiltEnabled { get; set; }
    public string TiltLeft { get; set; } = "none";
    public string TiltRight { get; set; } = "none";
    public string TiltForward { get; set; } = "none";
    public string TiltBack { get; set; } = "none";

    public static GestureSettings Load(ConfigStore store) => new()
    {
        SecondarySingle = store.GetTableString("button_gestures", "secondary_single", "cancel_restore"),
        SecondaryDouble = store.GetTableString("button_gestures", "secondary_double", "none"),
        SecondaryLong = store.GetTableString("button_gestures", "secondary_long", "none"),
        TiltEnabled = store.GetTableBool("tilt_gestures", "enabled", false),
        TiltLeft = store.GetTableString("tilt_gestures", "left", "none"),
        TiltRight = store.GetTableString("tilt_gestures", "right", "none"),
        TiltForward = store.GetTableString("tilt_gestures", "forward", "none"),
        TiltBack = store.GetTableString("tilt_gestures", "back", "none")
    };

    public void Store(ConfigStore store)
    {
        store.SetTableString("button_gestures", "secondary_single", SecondarySingle);
        store.SetTableString("button_gestures", "secondary_double", SecondaryDouble);
        store.SetTableString("button_gestures", "secondary_long", SecondaryLong);
        store.SetTableBool("tilt_gestures", "enabled", TiltEnabled);
        store.SetTableString("tilt_gestures", "left", TiltLeft);
        store.SetTableString("tilt_gestures", "right", TiltRight);
        store.SetTableString("tilt_gestures", "forward", TiltForward);
        store.SetTableString("tilt_gestures", "back", TiltBack);
    }

    public static readonly (string Value, string Label)[] ActionOptions =
    {
        ("none", "无"),
        ("cancel_restore", "取消 / 恢复"),
        ("restore_last_input", "恢复上次输入"),
        ("open_settings", "打开设置"),
        ("toggle_interaction_mode", "切换交互模式"),
        ("focus_next_input", "查找/切换输入框"),
        ("switch_task", "切换后台任务 (Alt+Tab)"),
        ("task_next", "下一个 (Tab)"),
        ("task_prev", "上一个 (Shift+Tab)")
    };
}
