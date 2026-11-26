# AnneWaveHud — l4n 2.50.0 客户端「下一波特感」状态机插件

面向 **l4n 2.50.0（官方 ABI 2）** 的纯客户端插件，用于在任意 AnneHappy（普通药役 / 硬核药役 / 喷子药役 / 牛牛冲刺 / 女巫派对等）服务器上，让**生还者视角**也能看到与服务端 `!hudmenu` 源 7 一致的两行「下一波特感」HUD：

```text
下一波 12.4s          （或：击杀阶段 / Anti-Bait 拦截中 / 同步中... / --）
场上 3/6
```

不修改服务端文件、不使用任何 l4n 私有偏移地址、不改游戏本体文件。

---

## 工作原理

服务端 `l4d2_scripted_hud.smx` 使用 SendProxy 对生还者彻底清空了源 7 文本，因此本插件在客户端本地 1:1 复刻 Anne 上游 `infected_control`（2026-11）的 `WaveDecider` + `DifficultyStrategy` + `AntiBait` 状态机：

1. **自动读取公开配置**：通过 `DT_TerrorGameRulesProxy::terror_gamerules_data` 的公开 `DataTableProxy` 读取客户端本来就收到的 15 个 Scripted HUD 槽位，从 HUD2 自动解析 `[模式]`、`[AI:简单/普通/困难/专家/极限/音理]`、`[N特M秒]`（支持简中/繁中/英/日/韩/越），从 HUD1 解析 `进度: [ X% ]`。投票改特感数/刷特时间时实时同步。
2. **开波与击杀阶段判定**：监听 `m_hasAnySurvivorLeftSafeArea` / `player_left_start_area`、`player_spawn`、`player_death`、`tank_spawn` 等标准引擎事件，结合队友血量/倒地/被控/胆汁/药包与 AI 难度表（`checkWindow` = `16/12/10/8/6/6`s、`lowSiRatio` = `0.12/0.20/0.27/0.34/0.50/0.50`）判断何时进入刚性倒计时。
3. **跨波自动锁相 & 区分超时传送**：在 `player_spawn` 前即刻对 `userinfo` / `DT_TerrorPlayerResource` 做槽位对账，识别 Anne `KickClient("Teleport SI")` 导致的无死亡槽位消失与重刷（避免超时传送或 Anti-Bait 快传误判成新一波），并在真正的新波刷特爆发时自动锁相，误差不跨波累积。
4. **防重影自动避让**：默认（`l4n_anne_wave_only_survivor 1`）只在你是**生还者**且**服务端没有下发源 7**（例如公服无 `nexthud`）时绘制；切旁观或在已装 `nexthud` 并解锁的服上会自动隐藏。

---

## 安装与卸载

1. 退出游戏。
2. 将 `AnneWaveHud.dll` 复制到 `<Left 4 Dead 2 根目录>\bin\neko\plugins\AnneWaveHud.dll`，或直接运行：
   ```powershell
   pwsh -NoProfile -File "Install.ps1" -Action Install [-GameRoot "<你的 L4D2 目录>"]
   ```
   （或双击发布包里的 `一键安装.cmd` / `一键卸载.cmd`。）
3. 启动 l4n 2.50.0 进入游戏，按 `\` 打开 l4n 菜单 → **插件 → Anne下一波特感HUD**。

---

## 菜单与控制台变量

配置自动原子保存到 `bin\neko\plugins\AnneWaveHud.ini`：

| ConVar | 默认值 | 范围 | 说明 |
|---|---:|---|---|
| `l4n_anne_wave_hud` | `1` | `0 / 1` | 主开关 |
| `l4n_anne_wave_only_survivor` | `1` | `0 / 1` | `1`=仅生还者且服务端未下发时显示；`0`=旁观也显示（方便与服务端原版 HUD 同屏对照精度） |
| `l4n_anne_wave_x` | `0.78` | `0.00..0.95` | 水平位置（屏幕宽度比例） |
| `l4n_anne_wave_y` | `0.14` | `0.00..0.95` | 垂直位置（屏幕高度比例） |
| `l4n_anne_wave_scale` | `1.00` | `0.70..2.00` | 字体缩放 |
| `l4n_anne_wave_bg` | `0` | `0 / 1` | 背景框开关（默认 `0` 透明无底框，`1` 半透明背景框） |
| `l4n_anne_wave_debug` | `0` | `0 / 1` | 诊断日志开关（写入同目录 `AnneWaveHud.log`） |

---

## 实机同屏校准与已知边界

- **推荐首次实机验证方式**：进任意 Anne 服后先切旁观，在 `!hudmenu` 里打开服务端原版「下一波特感」，再把 `l4n_anne_wave_only_survivor` 设为 `0`，即可同屏对照本插件与服务端真值的误差；如需排查异常，临时开 `l4n_anne_wave_debug 1` 看 `AnneWaveHud.log`。
- **请保留 `!hudmenu` 的 HUD2（服务器状态）开启**（至少保留模式、AI 难度、特感数量/间隔），否则插件只能按 Anne 默认 `6特16秒 / AI:困难` 估算。
- **个人 CS 击杀列表提示**：服务端 `!hudmenu` 若开启「个人 CS 击杀 HUD」，服务端会屏蔽发给你的 `player_death` 事件；若发现场上数量 `N` 更新变慢（延迟约 0.5 秒或 Spitter 滞留），关闭服务端 CS 击杀 HUD 即可恢复零延迟。
- **中途进服 / 内鬼模式 / 非标服**：中途进服在观测到下一波刷特爆发前会显示 `同步中...`；内鬼 `/neigui` 延长窗口或私自修改过 `inf_ai_wave_check_time` 的非标服可能出现短暂几秒偏差，下一波开刷后自动重新对齐。
- **Anti-Bait 边界**：客户端没有服务端每个生还者独立的 Nav Flow 百分比（只用队友 3D 队形位移 + HUD1 队首进度近似），若倒计时归零后 1.4 秒仍未观测到新波刷特，会自动切入 `Anti-Bait 拦截中` 兜底显示。

---

## 本地构建与测试

需要 Windows Visual Studio 2022 Build Tools（x86 C++ 工具链）：

```cmd
build.cmd
```

会自动完成：
1. x86 `/std:c++17 /O2 /MT /W4 /WX` 编译 `build\bin\neko\plugins\AnneWaveHud.dll`
2. 编译并运行 `StateMachineTests.exe`（8 组测试：多语种 HUD 解析、早触发/刚性倒计时/跨波锁相、不健康与 Tank 阻断、传送与 Anti-Bait 快传区分、胆汁/尸潮/兜底拦截、满员到点/暂停/中途同步、INI 原子持久化、Mock `VEngineCvar007` 注册与钳位）
3. 编译并运行 `HostAbiTests.exe`（基于官方 `l4n 2.50.0` `l4n_plugin.h` 头文件与实件 `left4neko.dll` 验证导出、ABI=2、菜单回调与 INI 持久化）
