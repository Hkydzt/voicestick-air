# 输入历史

- 文件：`%APPDATA%\VoiceStick\history.tsv`，每行 `时间戳<TAB>设备ID<TAB>文本`。
- 每次最终识别文本 `AppendHistoryLine` 追加后调用 `TrimHistoryFile(path, 10)`，只保留最近 10 条；`VoiceStickCoordinator::Start()` 启动时也裁剪一次旧文件。
- WinUI 设置新增「输入历史」导航页：`InputHistoryStore.LoadLatest` 读最后 10 条显示（时间、设备、文本）。客户端/设备重启后仍可看。
- 注意：`history.tsv` 之前用于“从历史生成热词”（会读全部行）；现在同样被限制为10条。
