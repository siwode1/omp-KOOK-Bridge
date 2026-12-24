# KOOK Bridge 示例

每个文件聚焦一个主题，顶部注释说明学习目标。所有示例都是独立片段，
不要直接整个编译进 gamemode——抽出你需要的部分用。

| 文件 | 主题 |
|---|---|
| `01-getting-started.pwn` | 连接就绪、发消息、完成回调、读消息回复、失败排查 |
| `02-cards.pwn` | 卡片构建器全家桶：字段网格、按钮、倒计时、备注、广播复用、编辑器 JSON 工作流 |
| `03-commands.pwn` | kook-command.inc 文本指令系统、参数、权限拦截 |
| `04-buttons-vote.pwn` | 按钮交互实战：投票，value 编码业务数据 |
| `05-moderation.pwn` | 踢出/封禁/禁言/语音移动与踢出/bot 昵称/黑名单与禁言名单查询（三段式+varargs 透传） |
| `06-bot-status.pwn` | "正在玩"游戏状态、"正在听"音乐状态、定时刷新 |
| `07-lookups.pwn` | 句柄 vs ID、查找、成员遍历、消息检查、语音状态 |
| `08-images.pwn` | 图片消息一条龙、上传拿 URL 嵌卡片、全局事件 KBR_OnImageUploaded 复用资源地址、kook-images 文件夹组织 |

## 运行前通用准备

1. 配置 bot token（config.json 的 `kook.bot_token` 或 server.cfg 的 `kook_bot_token`）
2. 替换示例里的频道/服务器 ID 占位符
3. 自定义回调必须写 `forward` 声明，示例里已示范

## 常见坑（示例里都有对应示范）

- **按 ID 查找随时可用**：句柄只是 ID 的封装，`KBR_FindChannelByID` 在 `OnGameModeInit` 里就能调；格式非法（非纯数字）返回 0，但格式合法而目标不存在时不报错——靠 `KBR_OnActionFail` 发现。真正要等 `KBR_OnReady` 的是按名字查找和元数据读取（01、07）
- **`%s` 不会自动格式化**：先进 `format()` 再给插件（01）
- **三件套不是格式化**：`callback/format/...` 是完成回调的透传参数（01）
- **bot 自己的消息也触发事件**：`KBR_OnMessageCreate` 里先排除（01）
- **构建器发送即销毁**：成功后不要再碰 builder（02）
- **指令宏在 include kook-bridge 之后**：`#include <kook-command>` 顺序不能反（03）
- **消息元数据只保留最近 1000 条**：更早的消息句柄仍有效，但内容/作者等查询会失败——需要历史消息用 `KBR_FetchMessage` 重新拉取
- **图片必须放 kook-images/ 文件夹**：脚本只传文件名，路径穿越（`..`）会被拒绝；文件不存在/超 20MB 进 `KBR_OnActionFail`（08）
