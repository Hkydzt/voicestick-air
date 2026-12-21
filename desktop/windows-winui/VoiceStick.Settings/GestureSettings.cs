namespace VoiceStick.Settings;

internal sealed class GestureSettings
{
    public string PrimarySingle { get; set; } = "record_toggle";
    public string PrimaryDouble { get; set; } = "cancel_restore";
    public string PrimaryTriple { get; set; } = "toggle_mouse_mode";
    public string PrimaryLong { get; set; } = "wheel_mode";
    public string SecondarySingle { get; set; } = "focus_next_input";
    public string SecondaryDouble { get; set; } = "none";
    public string SecondaryTriple { get; set; } = "none";
    public string SecondaryLong { get; set; } = "switch_task";
    public bool TiltEnabled { get; set; }
    public string TiltLeft { get; set; } = "none";
    public string TiltRight { get; set; } = "none";
    public string TiltForward { get; set; } = "none";
    public string TiltBack { get; set; } = "none";

    public static GestureSettings Load(ConfigStore store)
    {
        var v2 = store.GetInt("button_schema_version", 1) >= 2;
        string Primary(string key, string newDefault)
        {
            var value = store.GetTableString("button_gestures", key, newDefault);
            // Pre-v2 configs stored primary_* = none as a placeholder for the
            // firmware-hardcoded defaults. Migrate those meanings once.
            if (!v2 && value == "none") return newDefault;
            return value;
        }
        return new()
        {
            PrimarySingle = Primary("primary_single", "record_toggle"),
            PrimaryDouble = Primary("primary_double", "cancel_restore"),
            PrimaryTriple = Primary("primary_triple", "toggle_mouse_mode"),
            PrimaryLong = Primary("primary_long", "wheel_mode"),
            SecondarySingle = store.GetTableString("button_gestures", "secondary_single", "focus_next_input"),
            SecondaryDouble = store.GetTableString("button_gestures", "secondary_double", "none"),
            SecondaryTriple = store.GetTableString("button_gestures", "secondary_triple", "none"),
            SecondaryLong = store.GetTableString("button_gestures", "secondary_long", "switch_task"),
            TiltEnabled = store.GetTableBool("tilt_gestures", "enabled", false),
            TiltLeft = store.GetTableString("tilt_gestures", "left", "none"),
            TiltRight = store.GetTableString("tilt_gestures", "right", "none"),
            TiltForward = store.GetTableString("tilt_gestures", "forward", "none"),
            TiltBack = store.GetTableString("tilt_gestures", "back", "none")
        };
    }

    public void Store(ConfigStore store)
    {
        store.SetTableString("button_gestures", "primary_single", PrimarySingle);
        store.SetTableString("button_gestures", "primary_double", PrimaryDouble);
        store.SetTableString("button_gestures", "primary_triple", PrimaryTriple);
        store.SetTableString("button_gestures", "primary_long", PrimaryLong);
        store.SetTableString("button_gestures", "secondary_single", SecondarySingle);
        store.SetTableString("button_gestures", "secondary_double", SecondaryDouble);
        store.SetTableString("button_gestures", "secondary_triple", SecondaryTriple);
        store.SetTableString("button_gestures", "secondary_long", SecondaryLong);
        store.SetTableBool("tilt_gestures", "enabled", TiltEnabled);
        store.SetTableString("tilt_gestures", "left", TiltLeft);
        store.SetTableString("tilt_gestures", "right", TiltRight);
        store.SetTableString("tilt_gestures", "forward", TiltForward);
        store.SetTableString("tilt_gestures", "back", TiltBack);
        store.SetInt("button_schema_version", 2);
    }

    public static readonly (string Value, string Label)[] ActionOptions =
    {
        ("none", "无"),
        ("record_toggle", "开始 / 停止录音"),
        ("toggle_mouse_mode", "鼠标模式切换"),
        ("wheel_mode", "滚轮模式（长按）"),
        ("cancel_restore", "取消 / 恢复"),
        ("restore_last_input", "恢复上次输入"),
        ("open_settings", "打开设置"),
        ("toggle_interaction_mode", "切换交互模式"),
        ("focus_next_input", "查找/切换输入框"),
        ("switch_task", "切换后台任务 (Alt+Tab)"),
        ("switch_app", "切换应用（白名单轮转）"),
        ("save_app", "把当前应用加入/移出列表"),
        ("task_next", "下一个 (Tab)"),
        ("task_prev", "上一个 (Shift+Tab)"),
        ("gesture_menu", "手势菜单")
    };
}
