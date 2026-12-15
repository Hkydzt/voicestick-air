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
    private readonly ToggleSwitch _tiltEnabled = new()
    {
        Header = "启用倾斜手势（按住侧键时的倾斜旋钮）",
        OnContent = "开启", OffContent = "关闭"
    };
    private readonly ComboBox _tiltLeft = new();
    private readonly ComboBox _tiltRight = new();
    private readonly ComboBox _tiltForward = new();
    private readonly ComboBox _tiltBack = new();

    public FrameworkElement Root { get; }

    public GestureEditorContent(GestureSettings initial)
    {
        var panel = new StackPanel { Spacing = 12, MinWidth = 620 };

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

        var grid = new Grid { ColumnSpacing = 8, RowSpacing = 6 };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(88) });
        for (var i = 0; i < 4; ++i)
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        AddCell(grid, 0, 0, new TextBlock { Text = "按键" });
        AddCell(grid, 0, 1, new TextBlock { Text = "单击" });
        AddCell(grid, 0, 2, new TextBlock { Text = "双击" });
        AddCell(grid, 0, 3, new TextBlock { Text = "三击" });
        AddCell(grid, 0, 4, new TextBlock { Text = "长按" });
        AddCell(grid, 1, 0, new TextBlock { Text = "主键（正面）", VerticalAlignment = VerticalAlignment.Center });
        AddCell(grid, 1, 1, _primarySingle);
        AddCell(grid, 1, 2, _primaryDouble);
        AddCell(grid, 1, 3, _primaryTriple);
        AddCell(grid, 1, 4, _primaryLong);
        AddCell(grid, 2, 0, new TextBlock { Text = "侧键", VerticalAlignment = VerticalAlignment.Center });
        AddCell(grid, 2, 1, _secondarySingle);
        AddCell(grid, 2, 2, _secondaryDouble);
        AddCell(grid, 2, 3, _secondaryTriple);
        AddCell(grid, 2, 4, _secondaryLong);
        panel.Children.Add(grid);

        panel.Children.Add(new TextBlock
        {
            Text = "系统固定：确认窗口里主键单击=确认发送，主键双击/长按或侧键单击=取消；Agent 提醒里只有主键单击=打开；鼠标模式与滚轮模式的按键表固定，不在此矩阵内。",
            TextWrapping = TextWrapping.Wrap,
            Opacity = 0.72
        });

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
        panel.Children.Add(new TextBlock
        {
            Text = "左右倾是一对旋钮动作：到达一档后回退会自动触发对侧动作。",
            TextWrapping = TextWrapping.Wrap, Opacity = 0.72
        });

        Root = panel;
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

    private static void AddCell(Grid grid, int row, int column, FrameworkElement element)
    {
        Grid.SetRow(element, row);
        Grid.SetColumn(element, column);
        grid.Children.Add(element);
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
        TiltEnabled = _tiltEnabled.IsOn,
        TiltLeft = ValueOf(_tiltLeft),
        TiltRight = ValueOf(_tiltRight),
        TiltForward = ValueOf(_tiltForward),
        TiltBack = ValueOf(_tiltBack)
    };
}
