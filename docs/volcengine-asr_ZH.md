# 火山引擎 ASR 说明（VoiceStick 实际使用部分）

## 地址
使用优化双向流式：
```text
wss://openspeech.bytedance.com/api/v3/sauc/bigmodel_async
```
其他模式：`bigmodel`（旧流式）、`bigmodel_nostream`（流式输入、非流式结果）。

## 请求头
| 头 | 值 |
| --- | --- |
| X-Api-Key | 新版控制台 API Key |
| X-Api-Resource-Id | 如 `volc.bigasr.sauc.duration` |
| X-Api-Request-Id | 当前 ASR 会话 UUID |
| X-Api-Sequence | WebSocket 连接时 `-1` |

响应头 `X-Tt-Logid` 用于服务端排障。

## Resource ID
| 模型 | 时长计费 | 并发计费 |
| --- | --- | --- |
| 豆包流式 ASR 1.0 | volc.bigasr.sauc.duration | volc.bigasr.sauc.concurrent |
| 豆包流式 ASR 2.0 | volc.seedasr.sauc.duration | volc.seedasr.sauc.concurrent |

## 首包请求
VoiceStick 发送 Ogg Opus：
```json
{"user":{"uid":"voice-stick-local"},"audio":{"format":"ogg","codec":"opus","rate":16000,"bits":16,"channel":1},"request":{"model_name":"bigmodel","enable_nonstream":true,"show_utterances":false,"enable_ddc":true}}
```
`enable_nonstream=true` 在优化双向流上启用两遍识别：先快速出 partial，再用 nostream 模型重识别完成段以提高最终准确率。

## 音频包
- 建议包长 100–200ms；双向流推荐 200ms。
- StickS3 固件编码 **60ms Opus 包**；macOS 客户端封装为 Ogg Opus 块，录制满 0.5s 后开始转发，松开按钮时发送最后一包（WebSocket last flag）。

## 断句与结束
- `end_window_size`：静音多少毫秒后结束当前段并输出 `definite:true`，默认 800ms，最小 200ms。
- 设置 `end_window_size` 后不再用语义断句，按静音时长断句；`vad_segment_duration`（默认3000ms）在配置 end_window_size 后失效。
- VoiceStick 未在设置中暴露 end_window_size，使用服务默认值。

## 使用字段
- `result.text`：当前识别文本
- `result.utterances[].definite`：段是否最终
- `start_time/end_time`：毫秒时间戳

识别中显示 partial；松开后设备保持 thinking；最终文本进入确认倒计时（默认1秒）。主键暂停/确认，侧键取消。

## 常见错误码
| 码 | 含义 |
| --- | --- |
| 20000000 | 成功 |
| 45000001 | 参数错误/缺字段/重复请求 |
| 45000002 | 空音频 |
| 45000081 | 等待数据包超时 |
| 45000151 | 音频格式错误 |
| 55000031 | 服务繁忙 |
