using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace VoiceStick.Settings;

/// <summary>Content displayed inside a WinUI 3 ContentDialog for button/tilt gestures.</summary>
internal sealed class GestureEditorContent
{
    private readonly ComboBox _primarySingle;
    private readonly ComboBox _primaryDouble;
    private readonly ComboBox _primaryTriple;
    private readonly ComboBox _primaryLong;
    private readonly ComboBox _secondarySingle;
    private readonly ComboBox _secondaryDouble;
    private readonly ComboBox _secondaryTriple;
    private readonly ComboBox _secondaryLong;
    public FrameworkElement Root { get; }

    private readonly GestureSettings _initialTilt;

    public GestureEditorContent(GestureSettings initial)
    {
        _initialTilt = initial;
        var panel = new StackPanel { Spacing = 10, MinWidth = 420 };

        panel.Children.Add(new TextBlock
        {
            Text = "普通模式按键映射 — 每一格就是实际触发的动作，「无」表示什么都不做。",
            TextWrapping = TextWrapping.Wrap,
            FontWeight = Microsoft.UI.Text.FontWeights.SemiBold
        });

        _primarySingle = MakeCombo(initial.PrimarySingle);
        _primaryDouble = MakeCombo(initial.PrimaryDouble);
        _primaryTriple = MakeCombo(initial.PrimaryTriple);
        _primaryLong = MakeCombo(initial.PrimaryLong);
        _secondarySingle = MakeCombo(initial.SecondarySingle);
        _secondaryDouble = MakeCombo(initial.SecondaryDouble);
        _secondaryTriple = MakeCombo(initial.SecondaryTriple);
        _secondaryLong = MakeCombo(initial.SecondaryLong);

        AddButtonGroup(panel, "主键（正面）", _primarySingle, _primaryDouble, _primaryTriple, _primaryLong);
        AddButtonGroup(panel, "侧键", _secondarySingle, _secondaryDouble, _secondaryTriple, _secondaryLong);

        panel.Children.Add(new TextBlock
        {
            Text = "系统固定：确认窗口里主键单击=确认发送，主键双击/长按或侧键单击=取消；Agent 提醒里只有主键单击=打开；鼠标模式与滚轮模式的按键表固定，不在此矩阵内。",
            TextWrapping = TextWrapping.Wrap,
            Opacity = 0.72
        });

        Root = new ScrollViewer
        {
            Content = panel,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
            MaxHeight = 600
        };
    }

    private static void AddButtonGroup(Panel panel, string title,
        ComboBox single, ComboBox dbl, ComboBox triple, ComboBox hold)
    {
        panel.Children.Add(new TextBlock
        {
            Text = title,
            FontWeight = Microsoft.UI.Text.FontWeights.SemiBold,
            Margin = new Thickness(0, 6, 0, 0)
        });
        AddBuiltRow(panel, "单击", single);
        AddBuiltRow(panel, "双击", dbl);
        AddBuiltRow(panel, "三击", triple);
        AddBuiltRow(panel, "长按", hold);
    }

    private static void AddBuiltRow(Panel panel, string label, ComboBox combo)
    {
        var row = new Grid { ColumnSpacing = 12 };
        row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(64) });
        row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        var text = new TextBlock { Text = label, VerticalAlignment = VerticalAlignment.Center };
        Grid.SetColumn(text, 0);
        row.Children.Add(text);
        Grid.SetColumn(combo, 1);
        row.Children.Add(combo);
        panel.Children.Add(row);
    }

    private static ComboBox MakeCombo(string selected)
    {
        var combo = new ComboBox { HorizontalAlignment = HorizontalAlignment.Stretch };
        foreach (var (value, display) in GestureSettings.ActionOptions)
            combo.Items.Add(new ComboBoxItem { Content = display, Tag = value });
        var index = 0;
        for (var i = 0; i < combo.Items.Count; i++)
            if (combo.Items[i] is ComboBoxItem item && string.Equals(item.Tag?.ToString(), selected, StringComparison.Ordinal)) { index = i; break; }
        combo.SelectedIndex = index;
        return combo;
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
        PrimarySingle = ValueOf(_primarySingle),
        PrimaryDouble = ValueOf(_primaryDouble),
        PrimaryTriple = ValueOf(_primaryTriple),
        PrimaryLong = ValueOf(_primaryLong),
        SecondarySingle = ValueOf(_secondarySingle),
        SecondaryDouble = ValueOf(_secondaryDouble),
        SecondaryTriple = ValueOf(_secondaryTriple),
        SecondaryLong = ValueOf(_secondaryLong),
        /* Tilt stays at its stored values: it is a conditional, firmware-side
         * behaviour and not user-facing configuration. */
        TiltEnabled = _initialTilt.TiltEnabled,
        TiltLeft = _initialTilt.TiltLeft,
        TiltRight = _initialTilt.TiltRight,
        TiltForward = _initialTilt.TiltForward,
        TiltBack = _initialTilt.TiltBack
    };
}