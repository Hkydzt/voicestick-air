# 倾斜三档旋钮（tilt knob）

侧键按住期间，以按下瞬间的姿态为零点，用重力加速度相对基线的倾角判定。角度不是陀螺积分，是加速度分量算的。

| 角度（相对零点） | 行为 |
|---|---|
| 0° → 20° | 第 1 次：右倾发 right（默认 task_next），左倾发 left（默认 task_prev） |
| 20° → 40° | 第 2 次：再发一次当前方向 |
| 40° → 60° | 第 3 次：再发一次当前方向 |
| 60° → 40° 以内 | 回退 1 档，发反方向一次（right↔left，forward↔back） |
| 40° → 20° 以内 | 再回退 1 档，再发反方向一次 |
| 20° → 0° 附近（<5°） | 回到中位，再发反方向一次 |

- 阈值：20°/40°/60°，量程 ±60° 内三档等分，回退边界带 2° 回差。
- 角度：magnitude = sqrt(h²+v²)/2，angle = asin(clamp(magnitude,0,1)) × 57.29578°，刻度量程 ±60°（超过按端点）；h/v 是相对基线的加速度差 × 2。
- 主方向按 |h| vs |v| 取；方向号：0 left, 1 right, 2 forward, 3 back。
- 回退发 opposite direction，因此左右默认映射（left=task_prev、right=task_next）自然成为“旋钮上一项/下一项”。
- 代码：`firmware/main/main.c` 的 `handle_tilt_sample()` / `tilt_emit_direction()`，2026-12-15 烧录版本 0.6.44 sha256 80EBD002…A30F。
## 侧键长按界面（刻度尺）

原中心“平衡球”dot 在侧键按住时隐藏，改为全宽横轨刻度：中心 0，左右各 3 格（20°/40°/60°），下方数字 -3..3，绿色游标随 signed 角度左右移动；到达的刻度变绿。按下瞬间调用 ui_status_set_tilt_scale(0) 即零点。接口：ui_status_set_tilt_scale(float angle_degrees) / ui_status_clear_tilt_scale()。