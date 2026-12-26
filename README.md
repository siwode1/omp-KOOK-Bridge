# KOOK Bridge for open.mp / SA-MP

KOOK 原生的游戏服务器桥接插件，让 SA-MP/open.mp 服务器与 KOOK 社区双向互通。

本项目基于 [omp-Discord-Bridge](https://github.com/itsneufox/omp-Discord-Bridge) 开发：
网络架构与基础设施（后台网络线程、有预算的 tick 分发、REST 限流/合批、异步回调机制）
借鉴自该项目（MIT License，Copyright (c) itsneufox，许可证副本见 `licenses/`），
协议层、对象模型、事件系统则按 KOOK 自己的语义全部重写——不是 Discord API 的移植。

## 功能

**消息**
- 发送/编辑/删除/回复频道消息与私聊消息，支持 KMarkdown、卡片消息
- 临时消息（仅指定用户可见）
- 表情反应添加/删除，消息引用解析
- 提及解析：@用户、@角色、@全体成员、@在线成员
- 私聊/频道消息区分，自定义回调带 varargs 透传

**卡片**
- 代码构建器覆盖 9/10 种模块：标题/正文/多栏字段/按钮（自动 4 个一行）/备注图文/图片组/通栏大图/倒计时/邀请/分割线，主题色自定义
- 附件文本段：文字右侧附着按钮（投票卡经典布局）或侧附小图（图文混排）
- 多栏字段（paragraph）是 Discord embed field 的等价物，适合键值对网格排版
- 按钮点击事件（`KBR_OnButtonClick`），可做点歌、投票、验证等交互
- 也支持直接发送卡片编辑器导出的原始 JSON
- 附 `tools/card2pawn.html` 转换器：粘贴官方卡片编辑器的 JSON，自动生成构建器代码（双击即用，无需装环境）
- 图片/文件上传：固定 `kook-images/` 目录沙箱，`KBR_UploadAsset` 拿 URL 嵌卡片，`KBR_SendChannelImage`/`KBR_SendDirectImage` 上传+发图一条龙，全局事件 `KBR_OnImageUploaded`

**服务器与频道**
- 服务器/频道/角色全量缓存（后台分页 hydration，不阻塞启动）
- 遍历：服务器列表、频道列表、角色列表、成员列表
- 频道管理：创建/改名/改主题/删除，分组归属查询
- 频道类型常量：文字/语音/分组/公告

**成员管理**
- 踢出/封禁/解封/改昵称
- 语音禁言（闭麦/闭耳机）与解除
- 语音频道管理：移动用户到指定语音频道、踢出语音频道
- 语音状态跟踪：查询用户当前所在语音频道
- 成员上下线事件、进出服务器事件

**角色系统**
- 创建/删除角色，改名/颜色/分组显示/可提及/权限位
- 21 个 `KOOK_PERM_*` 权限位常量
- 授予/收回成员角色，`KookRole:` 标签类型检查

**事件（27 个回调）**
- 消息创建/编辑/删除/置顶/取消置顶
- 反应添加/移除，用户资料变更
- 服务器/频道/角色创建更新删除
- 成员加入/离开/上下线/语音进出
- 连接就绪、REST 操作失败通知（`KBR_OnActionFail`）

**其他**
- bot 游戏状态（"正在玩 xxx"）与音乐状态（"正在听 xxx"）设置与清除，互不影响可同时显示
- GBK↔UTF-8 中文编码全自动转换（发送转码、接收转码，合法 UTF-8 透传）
- 异步 `KBR_FetchMessage`/`KBR_FetchUser` 主动拉取
- 断线自动重连（指数退避）、会话恢复（resume）、优雅关闭（close 帧）

## 构建

需要：`omp-sdk/`（含 CMakeLists.txt）与 `samp-sdk/`（含 amx/amx.h）。
首次克隆请使用 `git clone --recursive`，或在已有仓库执行 `git submodule update --init --recursive`。

```powershell
cmake --preset windows-x86
cmake --build --preset windows-x86
```

Linux: `cmake -S . -B build && cmake --build build`

产物同时支持两种部署：open.mp 组件（components/）与 SA-MP legacy 插件（plugins/）。

## 配置

优先级：环境变量 `KOOK_BOT_TOKEN` > config.json / server.cfg > 脚本调用 `KBR_ConnectBot()`。

机器人连接模式为 [websocket](https://developer.kookapp.cn/doc/websocket)，网关地址由 `/gateway/index` 自动获取，无需单独配置。

config.json 两种写法都支持（`addAlias` 双向别名）：

```json
"kook_bot_token": "你的token"
```

```json
"kook": {
    "bot_token": "你的token"
}
```

可选配置：`kook_channel_id`、`kook_channel_name`。

## 限流合批（可选）

默认关闭。高频率聊天镜像场景（游戏聊天全量同步到 KOOK）可在 config.json 开启：

```json
"kook_batch_rate_limited": true,
"kook_batch_interval_ms": 5000
```

server.cfg：`kook_batch_rate_limited 1` / `kook_batch_interval_ms 5000`；
环境变量 `KOOK_BATCH_RATE_LIMITED` / `KOOK_BATCH_INTERVAL_MS` 优先。

行为语义（与 omp-Discord-Bridge 一致）：正常发送零延迟；当某条消息被限流延迟时，
启动一个 5 秒合批窗口（不随后续消息重置），期间同频道的纯文本消息按换行符合并，
单条上限 2000 UTF-8 字节（按转码后计算），保持频道内顺序。发送等待窗口与限流期限两者。
**带回调的消息、卡片、临时消息、私聊不参与合批**，其他 REST 操作会隔断批次。
REST 队列上限 8192 条，断开连接时清空队列。改配置后需重启服务器。

## 示例

```pawn
#include <kook-bridge>

public KBR_OnReady()
{
    new KookChannel:ch = KBR_FindChannelByID("123456789");
    KBR_SendChannelMessage(ch, "服务器已启动 :rotating_light:");
    return 1;
}

public KBR_OnMessageCreate(KookMessage:message)
{
    // 过滤 bot 自己的消息
    if (KBR_GetMessageAuthorID(message) == KBR_GetBotUser()) return 1;

    new text[256];
    KBR_GetMessageContent(message, text, sizeof text);
    if (!strcmp(text, "!ping"))
        KBR_ReplyMessage(message, "Pong!");
    return 1;
}

// 正式使用必须实现：所有 REST 失败都进这里
public KBR_OnActionFail(const action[], httpStatus, kookCode, const message[])
{
    printf("[KOOK] 操作失败: %s http=%d code=%d 原因=%s", action, httpStatus, kookCode, message);
    return 1;
}

// 异步回调：第一个参数是结果句柄（失败为 0），varargs 透传
forward OnSent(KookMessage:message, tag);
public OnSent(KookMessage:message, tag) { return 1; }

stock SendWithCallback(KookChannel:ch)
{
    KBR_SendChannelMessage(ch, "hello", "OnSent", "i", 42);
}
```

## 使用要点

- **句柄与 ID**：`KookChannel:`/`KookUser:` 等是插件内部句柄不是 KOOK ID。
  用 `KBR_FindChannelByID("字符串ID")` 换算；KOOK ID 超过 32 位整数范围，必须按字符串处理。
- **标签系统**：`KookUser:`/`KookChannel:`/`KookGuild:`/`KookMessage:`/`KookRole:`/`KookCardBuilder:`
  提供编译期类型检查。printf 输出时用 `_:` 脱标签，赋值字面量用 `KookRole:0` 这类写法。
- **中文编码**：固定自动处理，无需配置。发送时 GBK→UTF-8，接收时 UTF-8→GBK。
  emoji 在 GBK 控制台会显示为 `?`，属固有限制。
- **消息类型**：`KBR_SendChannelMessage` 发 type 9（KMarkdown，支持 `(met)` `(emj)` `:smile:` 等标记）；
  `KBR_SendChannelPlainText` 发 type 1（纯文本，不可编辑）。
- **缓存时机**：连接后后台分页拉取频道/角色/成员列表，大服务器需数秒填充，
  刚连接时遍历结果可能不完整。
- **语音状态**：只能跟踪插件连接后进出语音的用户（KOOK 无全量语音状态端点）。

## 卡片模板工作流

复杂卡片建议在 [KOOK 卡片编辑器](https://kookapp.cn/tools/message-builder.html) 可视化制作，
导出 JSON 存为 **ANSI/GBK 编码**的文件放入 scriptfiles，脚本读取后用 `KBR_SendChannelCard` 发送，
动态内容用占位符替换。注意缓冲区要够大（这类 JSON 经常 4KB+）。

## 工具

- `tools/card2pawn.html`：KOOK 卡片编辑器 JSON → Pawn 构建器代码的离线转换器，双击即可用，无需安装环境。
- `tools/test-converter.js` / `tools/test-edge-cases.js`：Node.js 测试脚本，会读取 `card2pawn.html` 内的 `<script>` 并 mock DOM 验证转换逻辑；运行 `node tools/test-converter.js` 或 `node tools/test-edge-cases.js`。

## 项目结构

```
src/
  kook-gateway-session.*  纯协议状态机（HELLO/PING/PONG/RESUME/RECONNECT、sn 排序去重）
  kook-websocket.*        Boost.Asio/TLS 传输，心跳与重连，优雅关闭
  kook-http.*             REST 客户端，envelope 解析，X-Rate-Limit 桶限流
  kook-bot.*              REST worker + websocket 编排，tick 有界分发
  kook-event-parser.*     type 255 系统事件按 extra.type 分发
  kook-cache.hpp          实体缓存（user/guild/channel/role/message/语音状态/成员索引）
  kook-component.*        open.mp 组件集成，事件应用与回调分发
  kook-card-builder.*     卡片构建器
  natives.cpp             Pawn native 实现（114 个）
  samp-main.cpp           SA-MP legacy 插件入口
kook-bridge.inc           Pawn include（doxygen 中文注释）
```

## 致谢

本项目在架构与基础设施层面大量借鉴 [omp-Discord-Bridge](https://github.com/itsneufox/omp-Discord-Bridge)
（MIT License，Copyright (c) itsneufox）：后台网络线程模型、REST 限流与消息合批、
异步回调 varargs 透传、日志管线等核心机制均源自该项目的设计与实现，在此致谢。
其 MIT 许可证副本收录于 `licenses/LICENSE.omp-Discord-Bridge`。

KOOK 协议适配部分参考 [KOOK 官方开发者文档](https://developer.kookapp.cn) 编写。
