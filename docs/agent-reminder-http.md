# Agent 完成提醒 — HTTP/WiFi 方案

## Windows 本机自动提醒

打开托盘「设置 → Agent 提醒」，启用提醒，点击「扫描本机 Agent…」，逐个确认添加 UMACode 和 ChatGPT（含 Codex），保存并关闭设置。设备与电脑需处于能接收 UDP 广播的同一局域网。按设备主键确认后，客户端尝试唤起对应应用，不定位到具体对话。

客户端每约两秒检查一次已选应用的默认会话目录。首次扫描跳过已有记录，后续仅在本机解析新增记录。通过局域网广播的内容包括应用名、固定完成提示、提醒 ID 和队列信息，不包含会话正文或路径。无需修改应用配置或额外运行 HTTP 脚本。

| 应用 | 当前支持的本地事件 |
| --- | --- |
| UMACode | `~/.uma/sessions/**/session.v4.jsonl.zstd` 中的 `turn/end`，且 `data.reason.kind` 为 `completed` |
| ChatGPT（含 Codex） | `~/.codex/sessions/**/rollout-*.jsonl` 中的 `event_msg`，且 `payload.type` 为 `task_complete` |

普通网页聊天、没有写入这些文件的任务及自定义会话目录不在支持范围内。应用升级后若记录格式变化，自动提醒可能需要适配。关闭「启用 Agent 提醒」可停止监听。

## 目标
Agent（Claude Code / Claude Desktop / DSH / 其他）完成后：
1. 客户端收到通用 HTTP 通知；
2. 通过 WiFi 通知 VoiceStick；
3. 设备弹出 Agent 图标 + 名称 + 完成状态 + 队列序号，并循环响铃；
4. 必须按主键暂停响铃；
5. 主键按下后客户端打开对应 Agent 窗口：
   - Claude Desktop：激活现有的 Claude 桌面窗口（进程名 `Claude.exe`），没有窗口则启动 Claude Desktop；
   - DSH：打开通知里给的 URL/窗口；
6. 多 Agent 同时完成：按完成先后 **FIFO**，设备显示“1/N”；主键确认当前项后播下一条，全部确认后回待机。

## 1. Agent → 客户端 HTTP 接口

客户端本地监听（默认 `0.0.0.0:17860`，需要局域网可达）：

```http
POST /agent/complete
Content-Type: application/json
X-Agent-Token: <可选 token>

{
  "id": "claude:project-x:session-1",
  "agent": "Claude Code",
  "title": "任务完成",
  "message": "已生成 3 个文件",
  "icon_png_base64": "<可选，32x32 PNG>",
  "open": {
    "kind": "claude_desktop"
  },
  "priority": 0,
  "completed_at": 1760000000000
}
```

DSH 示例：
```json
"open": { "kind": "url", "url": "http://127.0.0.1:xxxx/agent/..." }
```

服务端收到后：
- 以 `id` 去重（同一 Agent 会话重复完成只保留一条）；
- 在锁内分配递增 `seq`，保证并发完成时 **先到先提醒**；
- 队列项保存名称、标题、消息、图标 RGB565、打开目标。

> 示例 hook（Claude Code/DSH 均可调用）：
> `curl -X POST http://127.0.0.1:17860/agent/complete -H "Content-Type: application/json" -d @event.json`

## 2. 客户端 → 设备（WiFi）

设备连接同一 WiFi；客户端启动时通过 BLE 下发一次 `agent.configure`（client_ip、port、token）。之后设备定时轮询：

```http
GET /agent/pending?device=VS-FC30&token=...
```

响应：
```json
{
  "id": "claude:...",
  "agent": "Claude Code",
  "title": "任务完成",
  "message": "已生成 3 个文件",
  "index": 1,
  "count": 3,
  "icon_url": "/agent/icon/claude:..."
}
```

图标单独下载：
```http
GET /agent/icon/<id>
Content-Type: application/octet-stream
# 32x32 RGB565 little-endian，2048 bytes
```

设备端只在 RAM 中缓存当前图标，**不写 flash、不预存 Agent 图标**。

## 3. 主键确认

设备主键按下后：
```http
POST /agent/ack
{"id":"claude:...","device":"VS-FC30","token":"..."}
```

客户端处理：
1. 停止该条响铃（由设备本地停止并回 ACK）；
2. 从队列删除该 id；
3. 按 `open.kind` 打开窗口；
4. 如果队列还有下一条，设备继续显示并响铃；
5. 如果队列为空，设备回待机。

## 4. 设备 UI（135×240）
- 眉题：`AGENT`
- 一级标题：Agent 名称 / “任务完成”
- 32×32 图标（客户端推送）
- 任务标题（最多两行，超出省略）
- 队列徽标：`1 / 3`
- 页脚：**主键 · 打开**
- 响铃：设备本地循环提示音，只有主键确认才停止；不依赖客户端持续发音频包。

## 5. 并发/异常规则
- 并发完成：HTTP 服务端锁内分配 `seq`，FIFO；
- 同一 id 重复上报：更新时间/内容，不重复入队；
- 队列上限 20，超出丢弃最旧的低优先级项；
- 设备离线/ WiFi 断开：客户端保留队列，设备重连后从队首继续；
- 主键重复按：只 ACK 当前项一次，防止重复打开窗口；
- Claude Desktop 窗口：优先 `SetForegroundWindow` 现有 `Claude.exe` 窗口；找不到则启动；
- DSH：按 `open.url` 走默认浏览器/应用。

## 6. 需要确认的实现参数
- HTTP 端口：默认 **17860**，可配置；
- token：默认随机生成，写在客户端设置里；
- 图标：固定 **32×32 RGB565**；
- 队列：FIFO，按完成时间；
- WiFi：设备必须处于已配网状态；未配网时客户端用 BLE 提示先配网。

## 已实现（第一阶段）
- PC 桥接服务：`tools/agent_bridge.py`（HTTP :17860，UDP :17861 → ack :17862）
- 设备端：Agent 场景、32×32 RGB565 图标 RAM 缓存、UDP 接收、主键 ACK、提醒音
- 队列：HTTP 服务端按完成顺序 FIFO，同 id 去重
- 打开目标：Claude Desktop 按 `Claude.exe` 窗口激活；DSH 使用 `open.url`
- 设备需先连接与 PC 相同的 WiFi；PC 防火墙需允许 UDP 17861/17862

启动桥接：

```powershell
python tools/agent_bridge.py
```

Agent 完成调用：

```bash
curl -X POST http://127.0.0.1:17860/agent/complete \
  -H 'Content-Type: application/json' \
  -d '{"id":"claude:session","agent":"Claude Code","title":"任务完成","message":"已完成","icon_png_path":"C:/icons/claude.png","open":{"kind":"claude_desktop"}}'
```
