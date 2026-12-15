using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace VoiceStick.Settings;

/// <summary>Content displayed inside a WinUI 3 ContentDialog for button/tilt gestures.</summary>
internal sealed class GestureEditorContent
{
    private readonly ComboBox _secondarySingle = new();
    private readonly ComboBox _secondaryDouble = new();
    private readonly ComboBox _secondaryLong = new();
    private readonly ToggleSwitch _tiltEnabled = new()
    {
        Header = "启用姿态控制（默认关闭；开启后持续采样 IMU，较耗电）",
        OnContent = "开启", OffContent = "关闭"
    };
    private readonly ComboBox _tiltLeft = new();
    private readonly ComboBox _tiltRight = new();
    private readonly ComboBox _tiltForward = new();
    private readonly ComboBox _tiltBack = new();

    public FrameworkElement Root { get; }

    public GestureEditorContent(GestureSettings initial)
    {
        var panel = new StackPanel { Spacing = 12, MinWidth = 520 };

        panel.Children.Add(new TextBlock
        {
            Text = "主按键固定：单击=开始/停止录音，双击=鼠标左键双击，三击=鼠标模式切换，长按=取消/恢复。",
            TextWrapping = TextWrapping.Wrap,
            Opacity = 0.72
        });

        panel.Children.Add(new TextBlock { Text = "副按键（侧面）", FontWeight = Microsoft.UI.Text.FontWeights.SemiBold });
        AddRow(panel, "单击", _secondarySingle, initial.SecondarySingle);
        AddRow(panel, "双击", _secondaryDouble, initial.SecondaryDouble);
        AddRow(panel, "长按", _secondaryLong, initial.SecondaryLong);
        panel.Children.Add(new TextBlock { Text = "三击：暂不支持", Opacity = 0.65 });

        panel.Children.Add(new TextBlock
        {
            Text = "姿态控制（6 轴倾斜触发）", FontWeight = Microsoft.UI.Text.FontWeights.SemiBold,
            Margin = new Thickness(0, 8, 0, 0)
        });
        _tiltEnabled.IsOn = initial.TiltEnabled;
        panel.Children.Add(_tiltEnabled);
        AddRow(panel, "左倾", _tiltLeft, initial.TiltLeft);
        AddRow(panel, "右倾", _tiltRight, initial.TiltRight);
        AddRow(panel, "前倾", _tiltForward, initial.TiltForward);
        AddRow(panel, "后倾", _tiltBack, initial.TiltBack);

        Root = panel;
    }

    private static void AddRow(Panel panel, string label, ComboBox combo, string selected)
    {
        var row = new Grid { ColumnSpacing = 12 };
        row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(84) });
        row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        var text = new TextBlock { Text = label, VerticalAlignment = VerticalAlignment.Center };
        Grid.SetColumn(text, 0);
        row.Children.Add(text);

        foreach (var (value, display) in GestureSettings.ActionOptions)
            combo.Items.Add(new ComboBoxItem { Content = display, Tag = value });
        var index = 0;
        for (var i = 0; i < combo.Items.Count; i++)
            if (combo.Items[i] is ComboBoxItem item && string.Equals(item.Tag?.ToString(), selected, StringComparison.Ordinal)) { index = i; break; }
        combo.SelectedIndex = index;
        Grid.SetColumn(combo, 1);
        row.Children.Add(combo);
        panel.Children.Add(row);
    }

    private static string ValueOf(ComboBox combo) =>
        (combo.SelectedItem as ComboBoxItem)?.Tag?.ToString() ?? "none";

    public GestureSettings Read() => new()
    {
        SecondarySingle = ValueOf(_secondarySingle),
        SecondaryDouble = ValueOf(_secondaryDouble),
        SecondaryLong = ValueOf(_secondaryLong),
        TiltEnabled = _tiltEnabled.IsOn,
        TiltLeft = ValueOf(_tiltLeft),
        TiltRight = ValueOf(_tiltRight),
        TiltForward = ValueOf(_tiltForward),
        TiltBack = ValueOf(_tiltBack)
    };
}
