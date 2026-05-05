# 1.14" 135×240 LCD 像素猫 UI 设计方案

## 1. 屏幕布局

屏幕尺寸固定：

```text
135 × 240 px
```

推荐采用三段式布局：

```text
┌─────────────────────┐
│ Top Bar              │ 0–18px
├─────────────────────┤
│ Cat Animation Area   │ 18–178px
├─────────────────────┤
│ Bottom Status Area   │ 178–240px
└─────────────────────┘
```

具体尺寸：

```text
Top Bar:
x: 0
y: 0
w: 135
h: 18

Cat Area:
x: 0
y: 18
w: 135
h: 160

Bottom Status:
x: 0
y: 178
w: 135
h: 62
```

猫动画推荐区域：

```text
cat frame: 108 × 108 px
cat x: 14
cat y: 44
motion range: ±4px
```

也就是猫 sprite 固定在中间区域，只做轻微动作，不要大幅度位移。

---

## 2. 分层资源方案

最终采用 **方案 B：静态背景 + bottom sheet + 猫 sprite sheet**。

### 2.1 资源结构

```text
/assets
  bg_base_135x240.png
  bottom_sheet_135x682.png

  /cat
    cat_ready_sheet.png
    cat_conn_sheet.png
    cat_listen_sheet.png
    cat_send_sheet.png
    cat_yes_sheet.png
    cat_no_sheet.png
    cat_done_sheet.png
    cat_wait_sheet.png
    cat_update_sheet.png
    cat_sleep_sheet.png
    cat_error_sheet.png
```

### 2.2 背景

```text
bg_base_135x240.png
尺寸：135 × 240 px
内容：
- 顶部状态栏背景
- 中间猫咪舞台背景
- 底部状态区基础背景
- 不放猫
- 不放状态文字
```

### 2.3 Bottom 状态条

所有 bottom 状态条合并成一张：

```text
bottom_sheet_135x682.png
尺寸：135 × 682 px
单条：135 × 62 px
状态数：11
```

固件中通过状态索引裁切：

```c
bottom_y = state_index * 62;
drawFromSheet(bottom_sheet, 0, bottom_y, 135, 62, 0, 178);
```

### 2.4 猫 Sprite

每个状态单独一张横向 sprite sheet：

```text
单帧：108 × 108 px
背景：透明，或使用 color key
排列：横向排列
```

例如：

```text
cat_ready_sheet.png
6 帧 → 648 × 108 px

cat_listen_sheet.png
8 帧 → 864 × 108 px
```

---

## 3. 状态种类

目前定稿 11 个状态：

```text
READY
CONN
LISTEN
SEND
YES
NO
DONE
WAIT
UPDATE
SLEEP
ERROR
```

### 3.1 状态说明

| 状态 | 含义 | 使用场景 |
|---|---|---|
| READY | 待机 | 设备正常等待输入 |
| CONN | 已连接 Mac | Mac 程序连接成功 |
| LISTEN | 语音识别中 | 双击按键触发语音输入 |
| SEND | 发送中 | 语音或文本传输到 Mac |
| YES | 确认 / approve | 单击按键，发送 yes / approve |
| NO | 拒绝 / reject | 长按按键，发送 no / reject |
| DONE | 完成 | 识别完成、发送完成、审批完成 |
| WAIT | 等待响应 | 等待 Codex / Claude Code / Mac 程序返回 |
| UPDATE | 固件更新中 | 更新 firmware |
| SLEEP | 休眠 | 低功耗或空闲休眠 |
| ERROR | 错误 | 断连、失败、异常、识别失败等 |

`CONNECTED` 在屏幕上建议显示为 `CONN`，因为 135px 宽度里 `CONNECTED` 太长。

`UPDATING FIRMWARE` 建议显示为 `UPDATE`。

---

## 4. Bottom Sheet 顺序

固定状态索引：

```text
0 READY
1 CONN
2 LISTEN
3 SEND
4 YES
5 NO
6 DONE
7 WAIT
8 UPDATE
9 SLEEP
10 ERROR
```

对应尺寸：

```text
每条：135 × 62 px
总尺寸：135 × 682 px
```

---

## 5. 动画帧数方案

推荐总帧数：

```text
READY    6 frames
CONN     6 frames
LISTEN   8 frames
SEND     8 frames
YES      4 frames
NO       4 frames
DONE     4 frames
WAIT     4 frames
UPDATE   8 frames
SLEEP    6 frames
ERROR    6 frames
```

总计：

```text
64 frames
```

每帧：

```text
108 × 108 px
```

RGB565 存储估算：

```text
cat sprites:
64 × 108 × 108 × 2 ≈ 1.49 MB

bg_base:
135 × 240 × 2 ≈ 63 KB

bottom_sheet:
135 × 682 × 2 ≈ 180 KB

总计：
约 1.75 MB
```

整体资源量合理。

---

## 6. 各状态动画设计

| 状态 | 帧数 | 动画效果 |
|---|---:|---|
| READY | 6 | 小猫眨眼、轻微呼吸、尾巴轻摆 |
| CONN | 6 | 小猫戴耳机或旁边出现 Mac 小图标，轻轻点头 |
| LISTEN | 8 | 小猫戴耳机，嘴巴开合，左右声波跳动 |
| SEND | 8 | 小猫推出一个小气泡 / 小纸飞机，表示传输到 Mac |
| YES | 4 | 小猫举爪、点头、出现小勾 |
| NO | 4 | 小猫伸爪挡住、轻微摇头、出现叉 |
| DONE | 4 | 小猫开心眨眼，出现 OK / 星星 / 勾 |
| WAIT | 4 | 小猫趴着呼吸，旁边省略号或沙漏变化 |
| UPDATE | 8 | 小猫旁边有齿轮或进度环，进度变化 |
| SLEEP | 6 | 小猫趴着睡觉，Zzz 上浮 |
| ERROR | 6 | 小猫惊讶，感叹号闪烁，轻微抖动 |

---

## 7. 刷新策略

### 7.1 启动时

```text
1. 绘制 bg_base_135x240
2. 绘制 bottom READY 状态条
3. 绘制 cat_ready 第 0 帧
```

### 7.2 动画循环时

只刷新猫区域：

```text
1. 恢复 cat area 背景局部
2. 绘制下一帧 108×108 cat sprite
```

也就是只刷新：

```text
108 × 108 × 2 ≈ 23.3 KB / frame
```

不要整屏刷新：

```text
135 × 240 × 2 ≈ 64.8 KB / frame
```

这样可以减少闪烁、降低刷新压力。

### 7.3 状态变化时

```text
1. 刷新底部 bottom 状态条
2. 切换对应 cat_xxx_sheet
3. 从第 0 帧开始播放
```

---

## 8. 屏幕显示文案

小屏只放英文短词，不放中文：

```text
READY
CONN
LISTEN
SEND
YES
NO
DONE
WAIT
UPDATE
SLEEP
ERROR
```

不要放长句，不要放说明文字。

说明可以放在外壳、说明书或 Mac App 里。

---

## 9. 视觉风格方向

最终建议：

```text
cute pixel cat
minimal color blocks
retro handheld UI
warm dark brown + soft beige background
RGB565 friendly
low-detail, high-recognition
```

更适合小屏的原则：

```text
1. 角色轮廓优先
2. 动作幅度小
3. 颜色不要太多
4. 每帧不要有太多小像素噪点
5. 状态差异通过图标 + 动作表达
```

---

## 10. 当前最终推荐方案

```text
屏幕：135 × 240
布局：Top 18 / Cat 160 / Bottom 62
资源：bg_base + bottom_sheet + cat_state_sheets
状态：11 个
猫帧：64 帧
猫单帧：108 × 108
刷新：只刷猫区域，状态变化时刷新 bottom
风格：极简可爱像素猫
```

一句话总结：

**这套 UI 的核心是：固定背景 + 固定 bottom 状态条 + 中间 108×108 小猫动画，通过 11 个状态完成语音、Mac 连接、审批 YES/NO、等待、更新、休眠和错误提示。**
