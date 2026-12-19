using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace VoiceStick.Settings;

/// <summary>One ContentDialog showing every detected Agent as a CheckBox.</summary>
internal sealed class AgentPickerContent
{
    private readonly List<(string Id, CheckBox Box)> _checks = new();
    private bool _syncing;

    public FrameworkElement Root { get; }

    public AgentPickerContent(IReadOnlyList<LocalAgentInfo> agents, IReadOnlyCollection<string> selectedIds,
        bool selectAllWhenEmpty)
    {
        var panel = new StackPanel { Spacing = 8, MinWidth = 420 };

        var selectAll = new CheckBox
        {
            Content = "全选",
            IsChecked = agents.Count > 0 && agents.All(a => selectAllWhenEmpty || selectedIds.Contains(a.Id, StringComparer.Ordinal))
        };
        panel.Children.Add(selectAll);
        panel.Children.Add(new TextBlock
        {
            Text = "勾选允许发送完成提醒的 Agent；一个都不勾 = 不筛选（全部接收）。",
            TextWrapping = TextWrapping.Wrap, Opacity = 0.72
        });

        foreach (var agent in agents)
        {
            var box = new CheckBox
            {
                Content = $"{agent.Name}  ({agent.Id})",
                IsChecked = selectAllWhenEmpty || selectedIds.Contains(agent.Id, StringComparer.Ordinal),
                Tag = agent.Id
            };
            _checks.Add((agent.Id, box));
            panel.Children.Add(box);
            panel.Children.Add(new TextBlock
            {
                Text = agent.Path,
                TextWrapping = TextWrapping.Wrap, Opacity = 0.55,
                Margin = new Thickness(28, -4, 0, 2),
                FontSize = 12
            });
        }

        selectAll.Checked += (_, _) => SetAll(true);
        selectAll.Unchecked += (_, _) => SetAll(false);
        foreach (var (_, box) in _checks)
            box.Checked += (_, _) => UpdateSelectAll(selectAll);
        foreach (var (_, box) in _checks)
            box.Unchecked += (_, _) => UpdateSelectAll(selectAll);

        Root = new ScrollViewer
        {
            Content = panel,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
            MaxHeight = 500
        };
    }

    private void SetAll(bool value)
    {
        if (_syncing) return;
        _syncing = true;
        foreach (var (_, box) in _checks) box.IsChecked = value;
        _syncing = false;
    }

    private void UpdateSelectAll(CheckBox selectAll)
    {
        if (_syncing) return;
        _syncing = true;
        selectAll.IsChecked = _checks.Count > 0 && _checks.All(c => c.Box.IsChecked == true);
        _syncing = false;
    }

    public List<string> SelectedIds =>
        _checks.Where(c => c.Box.IsChecked == true).Select(c => c.Id).ToList();
}