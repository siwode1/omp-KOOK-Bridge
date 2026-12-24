/*
 *  KOOK Bridge for open.mp / SA-MP
 *  Version @PROJECT_VERSION@
 *
 *  KOOK 原生 Pawn API。这不是 Discord 兼容接口：对象、事件和消息格式
 *  全部遵循 KOOK 自身的语义。
 *
 *  句柄（KookChannel:/KookUser: 等）是普通整数：0 表示无效/未找到。
 *
 *  缓存说明：服务器/频道/用户/角色等实体缓存随事件长期维护；消息缓存
 *  有上限（最近 1000 条，先进先出淘汰），更早的消息元数据会失效——
 *  需要历史消息时请用 KBR_FetchMessage 重新拉取。消息句柄本身永久有效
 *  （它只是 ID 的封装），失效的只是元数据查询。
 *
 *  编码说明：脚本字符串按服务器系统 ANSI 代码页解读（中文 Windows 即
 *  GBK），发往 KOOK 时自动转 UTF-8；收到的 UTF-8 自动转回。emoji 等
 *  ANSI 无法表示的字符会变成 '?'。
 */

#if defined _kook_bridge_included
	#endinput
#endif
#define _kook_bridge_included

// 版本号由 CMake 构建时写入：仓库中的源文件此处是模板占位符，编译产物与 Release 包中已是真实版本。
#define KOOK_BRIDGE_VERSION "@PROJECT_VERSION@"

// 消息类型（KOOK 的 type 字段）。
#define KOOK_MSG_TEXT       1   // 纯文本，KOOK 不允许编辑
#define KOOK_MSG_IMAGE      2
#define KOOK_MSG_VIDEO      3
#define KOOK_MSG_FILE       4
#define KOOK_MSG_AUDIO      8
#define KOOK_MSG_KMARKDOWN  9   // 可编辑；用户在频道里手动发的消息都是这个类型
#define KOOK_MSG_CARD       10  // 可编辑

// 频道类型。
#define KOOK_CHANNEL_CATEGORY  0   // 分组频道（不能发消息）
#define KOOK_CHANNEL_TEXT      1
#define KOOK_CHANNEL_VOICE     2
#define KOOK_CHANNEL_ANNOUNCE  4   // 公告类频道

// KOOK 角色权限位（位掩码，用 & 判断，用 | 组合）。
// 例：if (KBR_GetRolePermissions(guild, roleId) & KOOK_PERM_MANAGE_CHANNELS) { ... }
#define KOOK_PERM_ADMIN              (1)        // 管理员（拥有全部权限）
#define KOOK_PERM_MANAGE_GUILD       (2)        // 管理服务器
#define KOOK_PERM_VIEW_ADMIN_LOG     (4)        // 查看管理日志
#define KOOK_PERM_CREATE_INVITE      (8)        // 创建服务器邀请
#define KOOK_PERM_MANAGE_INVITES     (16)       // 管理邀请
#define KOOK_PERM_MANAGE_CHANNELS    (32)       // 频道管理
#define KOOK_PERM_KICK               (64)       // 踢出用户
#define KOOK_PERM_BAN                (128)      // 封禁用户
#define KOOK_PERM_MANAGE_EMOJI       (256)      // 管理自定义表情
#define KOOK_PERM_CHANGE_NICKNAME    (512)      // 修改服务器昵称
#define KOOK_PERM_MANAGE_ROLES       (1024)     // 管理角色权限
#define KOOK_PERM_VIEW_CHANNELS      (2048)     // 查看文字、语音频道
#define KOOK_PERM_SEND_MESSAGES      (4096)     // 发布消息
#define KOOK_PERM_MANAGE_MESSAGES    (8192)     // 管理消息（删除/置顶他人消息）
#define KOOK_PERM_UPLOAD_FILES       (16384)    // 上传文件
#define KOOK_PERM_VOICE_CONNECT      (32768)    // 语音链接
#define KOOK_PERM_VOICE_MANAGE       (65536)    // 语音管理（移动/踢出语音频道成员）
#define KOOK_PERM_MENTION_EVERYONE   (131072)   // 提及@全体成员
#define KOOK_PERM_ADD_REACTIONS      (262144)   // 添加反应
#define KOOK_PERM_FOLLOW_REACTIONS   (524288)   // 跟随添加反应
#define KOOK_PERM_PASSIVE_CONNECT    (1048576)  // 被动连接语音频道（限制）
#define KOOK_PERM_PUSH_TO_TALK_ONLY  (2097152)  // 仅按键说话（限制）

// 禁言类型（KOOK 禁言只针对语音，没有文字禁言）。
#define KOOK_MUTE_MIC        1   // 闭麦：用户不能说话，但能听到别人
#define KOOK_MUTE_HEADPHONE  2   // 闭耳机：用户听不到别人说话

// 无效句柄。所有返回句柄的函数在失败/未找到时返回 0，用这些常量比较
// 比直接跟 0 比更表意：if (user == KOOK_INVALID_USER) { ... }
#define KOOK_INVALID_USER         KookUser:0
#define KOOK_INVALID_CHANNEL      KookChannel:0
#define KOOK_INVALID_GUILD        KookGuild:0
#define KOOK_INVALID_MESSAGE      KookMessage:0
#define KOOK_INVALID_ROLE         KookRole:0
#define KOOK_INVALID_CARD_BUILDER KookCardBuilder:0

// ---------------------------------------------------------------------------
// 连接
// ---------------------------------------------------------------------------

/**
 * @brief      使用指定 token 连接 KOOK 机器人。
 *
 * 一般在 config.json 配置 kook_bot_token 后插件会自动连接，
 * 只有需要用脚本动态指定 token 时才调用本函数。
 *
 * @param      token  机器人 token。留空则使用配置中的 token。
 *
 * @return     1 连接流程已启动，0 失败（已在连接中或 token 为空）
 */
native KBR_ConnectBot(const token[] = "");

/**
 * @brief      断开机器人与 KOOK 的连接。
 *
 * @return     1 已请求断开，0 当前没有连接
 */
native KBR_DisconnectBot();

/**
 * @brief      判断 websocket 是否已连接。
 *
 * @return     1 已连接，0 未连接
 */
native KBR_IsConnected();

/**
 * @brief      判断机器人是否已就绪（连接完成且缓存开始填充）。
 *
 * @return     1 已就绪，0 未就绪
 */
native KBR_IsReady();

// ---------------------------------------------------------------------------
// 实体查找
// 句柄在实体被 bot 发现后才有效：guild/channel/role 在连接后自动加载，
// user 则从事件中逐渐学习。
// ---------------------------------------------------------------------------

/**
 * @brief      从 ID 创建频道句柄。
 *
 * 句柄只是 ID 的封装，任何时候都能创建——不需要等 bot 连接，
 * 可以在 OnGameModeInit 里使用。不验证频道是否存在：
 * 格式合法但指向不存在频道的 ID 照样返回句柄，
 * 错误在实际操作时通过 KBR_OnActionFail 暴露。
 *
 * @param      id   频道 ID 字符串（KOOK 的 ID 超出 32 位整数范围，必须用字符串）
 *
 * @return     频道句柄；ID 格式非法（非纯数字）返回 0
 */
native KookChannel:KBR_FindChannelByID(const id[]);

/**
 * @brief      按名称查找频道（精确匹配缓存中的第一个）。
 *
 * @param      name  频道名称
 *
 * @return     频道句柄；未找到返回 0
 */
native KookChannel:KBR_FindChannelByName(const name[]);

/**
 * @brief      从 ID 创建服务器（guild）句柄。
 *
 * 与 KBR_FindChannelByID 相同：随时可用，不验证存在性。
 *
 * @param      id  服务器 ID 字符串
 *
 * @return     服务器句柄；ID 格式非法（非纯数字）返回 0
 */
native KookGuild:KBR_FindGuildByID(const id[]);

/**
 * @brief      按名称查找服务器。
 *
 * @param      name  服务器名称
 *
 * @return     服务器句柄；未找到返回 0
 */
native KookGuild:KBR_FindGuildByName(const name[]);

/**
 * @brief      从 ID 创建用户句柄。
 *
 * 与 KBR_FindChannelByID 相同：随时可用，不验证存在性。
 * 注意句柄只封装 ID——用户名等元数据仍要等该用户
 * 产生过事件进缓存后才能读取。
 *
 * @param      id  用户 ID 字符串
 *
 * @return     用户句柄；ID 格式非法（非纯数字）返回 0
 */
native KookUser:KBR_FindUserByID(const id[]);

// ---------------------------------------------------------------------------
// 消息
//
// KBR_SendChannelMessage 发送 KMarkdown（type 9，可编辑）；
// KBR_SendChannelPlainText 发送原始 type 1 文本（KOOK 不允许编辑）。
//
// 发送类 native 支持异步完成回调：
//   KBR_SendChannelMessage(ch, "hi", "OnSent", "i", 42);
//   public OnSent(KookMessage:message, myValue) { ... }
// 回调第一个参数是创建出的消息句柄（失败为 0），之后按顺序跟随可变参数。
// format 字母：i/b/c/f 数字，s 字符串。
// ---------------------------------------------------------------------------

/**
 * @brief      向频道发送 KMarkdown 消息（type 9，可编辑）。
 *
 * @param      channel   目标频道句柄
 * @param      text      消息内容（KMarkdown 格式）
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交发送队列，0 频道句柄无效
 */
native KBR_SendChannelMessage(KookChannel:channel, const text[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      向频道发送纯文本消息（type 1，不可编辑，不会解析 KMarkdown 标记）。
 *
 * @param      channel   目标频道句柄
 * @param      text      消息内容
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 频道句柄无效
 */
native KBR_SendChannelPlainText(KookChannel:channel, const text[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      向频道发送卡片消息（type 10）。
 *
 * @param      channel   目标频道句柄
 * @param      cardJson  卡片 JSON 字符串（建议用 CardBuilder 生成）
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 频道句柄无效
 */
native KBR_SendChannelCard(KookChannel:channel, const cardJson[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      向用户发送私聊消息。
 *
 * @param      user      目标用户句柄
 * @param      text      消息内容
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 用户句柄无效
 */
native KBR_SendDirectMessage(KookUser:user, const text[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      引用回复一条消息。
 *
 * 频道消息回复到所在频道；私聊消息自动路由为私聊回复（发给对方用户）。
 *
 * @param      message   被回复的消息句柄
 * @param      text      消息内容
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 消息句柄无效
 */
native KBR_ReplyMessage(KookMessage:message, const text[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      发送临时消息：只有指定用户能在频道里看到，其他人不可见。
 *
 * KOOK 特色能力，适合"仅本人可见"的管理通知、私密回复。
 *
 * @param      channel   频道句柄
 * @param      user      可见这条消息的用户句柄
 * @param      text      消息内容（KMarkdown）
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_SendChannelTempMessage(KookChannel:channel, KookUser:user, const text[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      按 ID 拉取一条消息（可获取缓存中没有的历史消息）。
 *
 * 异步操作：完成后回调第一个参数为消息句柄（失败为 0）。
 *   KBR_FetchMessage("消息ID", "OnFetched", "i", 42);
 *   public OnFetched(KookMessage:message, myValue) { ... }
 *
 * @param      msgId     消息 ID 字符串
 * @param      callback  完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 参数无效或未连接
 */
native KBR_FetchMessage(const msgId[], const callback[], const format[] = "", {Float,_}:...);

/**
 * @brief      按 ID 主动拉取用户资料（不等事件发生）。
 *
 * 异步操作：完成后回调第一个参数为用户句柄（失败为 0）。
 *
 * @param      userId    用户 ID 字符串
 * @param      callback  完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 参数无效或未连接
 */
native KBR_FetchUser(const userId[], const callback[], const format[] = "", {Float,_}:...);

/**
 * @brief      编辑一条消息。
 *
 * 只有 type 9（KMarkdown）和 type 10（卡片）消息可以编辑。
 * 频道消息和私聊消息都支持，插件按消息来源自动选择端点。
 *
 * @param      message  消息句柄
 * @param      text     新内容
 *
 * @return     1 已提交，0 消息句柄无效
 */
native KBR_EditMessage(KookMessage:message, const text[]);

/**
 * @brief      删除一条消息。频道消息和私聊消息都支持。
 *
 * @param      message  消息句柄
 *
 * @return     1 已提交，0 消息句柄无效
 */
native KBR_DeleteMessage(KookMessage:message);

/**
 * @brief      给消息添加 reaction 表情。频道消息和私聊消息都支持。
 *
 * @param      message  消息句柄
 * @param      emoji    表情 id 字符串
 *
 * @return     1 已提交，0 消息句柄无效
 */
native KBR_AddReaction(KookMessage:message, const emoji[]);

/**
 * @brief      删除消息上的 reaction 表情。频道消息和私聊消息都支持。
 *
 * @param      message  消息句柄
 * @param      emoji    表情 id 字符串
 *
 * @return     1 已提交，0 消息句柄无效
 */
native KBR_DeleteReaction(KookMessage:message, const emoji[]);

/**
 * @brief      置顶一条频道消息（需要管理消息权限）。
 *
 * 依赖缓存：消息必须在缓存中（需要频道 id 才能调接口），私聊消息不可置顶。
 *
 * @param      message  消息句柄
 *
 * @return     1 已提交，0 句柄无效、消息不在缓存中或是私聊消息
 */
native KBR_PinMessage(KookMessage:message);

/**
 * @brief      取消置顶一条频道消息（需要管理消息权限）。缓存依赖同 KBR_PinMessage。
 *
 * @param      message  消息句柄
 *
 * @return     1 已提交，0 句柄无效、消息不在缓存中或是私聊消息
 */
native KBR_UnpinMessage(KookMessage:message);

// ---------------------------------------------------------------------------
// 图片/文件上传
// pawn 传不了二进制，文件统一放在服务器根目录的 kook-images/ 文件夹里，
// 脚本只传文件名。插件在后台线程读取并上传，不卡游戏主线程。
// 文件名不能含 ".."，不能以 / \ 开头——不允许跳出 kook-images 目录。
// 支持 png/jpg/gif/webp/bmp 图片和 mp4/mov 视频，上限 20MB。
// 每次上传成功都会触发全局事件 KBR_OnImageUploaded（含发图内部的上传），
// 失败只走 KBR_OnActionFail（action 为 "asset:create"）。
// ---------------------------------------------------------------------------

/**
 * @brief      向频道发送图片消息（上传+发送一条龙）。
 *
 * 文件读取、上传、发送全部异步串联完成；完成回调第一个参数是
 * 消息句柄（和 KBR_SendChannelMessage 一致），失败为 0 并进 KBR_OnActionFail。
 *
 * 例：KBR_SendChannelImage(channel, "banner.png");
 *
 * @param      channel   频道句柄
 * @param      filename  kook-images/ 里的文件名（可含子目录，如 "events/pic.png"）
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 句柄无效或文件名非法
 */
native KBR_SendChannelImage(KookChannel:channel, const filename[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      向用户私聊发送图片消息（上传+发送一条龙）。用法同 KBR_SendChannelImage。
 *
 * @param      user      用户句柄
 * @param      filename  kook-images/ 里的文件名
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 句柄无效或文件名非法
 */
native KBR_SendDirectImage(KookUser:user, const filename[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      只上传文件拿 URL，不发送——用于卡片图片、kmarkdown 插图等自定义场景。
 *
 * 完成回调第一个参数是 URL 字符串（失败为空串）。拿到 URL 后可以：
 * 塞进卡片构建器的图片模块，或拼进 kmarkdown：![](url)
 *
 * 例：
 *   KBR_UploadAsset("logo.png", "OnLogoUploaded");
 *   forward OnLogoUploaded(const url[]);
 *
 * @param      filename  kook-images/ 里的文件名
 * @param      callback  完成后的回调函数名，第一个参数为 url 字符串
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 文件名非法或未连接
 */
native KBR_UploadAsset(const filename[], const callback[], const format[] = "", {Float,_}:...);

/**
 * @brief      取出消息内容。
 *
 * 注意 type 9（KMarkdown）消息的内容带原始标记符号。
 *
 * @param      message  消息句柄
 * @param      dest     目标数组
 * @param      size     数组大小
 *
 * @return     1 成功，0 消息不在缓存中
 */
native KBR_GetMessageContent(KookMessage:message, dest[], size = sizeof dest);

/**
 * @brief      取得消息作者的用户句柄。
 *
 * @param      message  消息句柄
 *
 * @return     用户句柄；消息不在缓存中返回 0
 */
native KookUser:KBR_GetMessageAuthorID(KookMessage:message);

/**
 * @brief      取得消息所在频道的句柄。
 *
 * @param      message  消息句柄
 *
 * @return     频道句柄；消息不在缓存中返回 0
 */
native KookChannel:KBR_GetMessageChannelID(KookMessage:message);

/**
 * @brief      取得消息类型（KOOK_MSG_* 常量）。
 *
 * @param      message  消息句柄
 *
 * @return     消息类型；消息不在缓存中返回 0
 */
native KBR_GetMessageType(KookMessage:message);

/**
 * @brief      判断消息是否 @全体成员。
 *
 * @param      message  消息句柄
 *
 * @return     1 是，0 否或消息不在缓存中
 */
native KBR_IsMessageMentioningEveryone(KookMessage:message);

/**
 * @brief      判断消息是否 @在线成员。
 *
 * @param      message  消息句柄
 *
 * @return     1 是，0 否或消息不在缓存中
 */
native KBR_IsMessageMentioningHere(KookMessage:message);

/**
 * @brief      取得消息中 @到的用户数量。配合 KBR_GetMessageUserMention 遍历。
 *
 * @param      message  消息句柄
 *
 * @return     用户数量
 */
native KBR_GetMessageUserMentionCount(KookMessage:message);

/**
 * @brief      按序号取出消息中 @到的用户。
 *
 * @param      message  消息句柄
 * @param      index    序号，从 0 开始
 *
 * @return     用户句柄；越界返回 0
 */
native KookUser:KBR_GetMessageUserMention(KookMessage:message, index);

/**
 * @brief      取得消息中 @到的角色数量。配合 KBR_GetMessageRoleMention 遍历。
 *
 * @param      message  消息句柄
 *
 * @return     角色数量
 */
native KBR_GetMessageRoleMentionCount(KookMessage:message);

/**
 * @brief      按序号取出消息中 @到的角色 ID。
 *
 * @param      message  消息句柄
 * @param      index    序号，从 0 开始
 *
 * @return     角色数值 ID；越界返回 0
 */
native KookRole:KBR_GetMessageRoleMention(KookMessage:message, index);

// ---------------------------------------------------------------------------
// 缓存遍历（索引在会话内稳定，按 ID 排序）
// ---------------------------------------------------------------------------

/**
 * @brief      取得 bot 所在服务器的数量。配合 KBR_GetGuild 遍历。
 *
 * @return     服务器数量
 */
native KBR_GetGuildCount();

/**
 * @brief      按序号取出 bot 所在的服务器。
 *
 * @param      index  序号，从 0 到 KBR_GetGuildCount-1
 *
 * @return     服务器句柄；越界返回 0
 */
native KookGuild:KBR_GetGuild(index);

/**
 * @brief      取得服务器内已缓存的频道数量。
 *
 * @param      guild  服务器句柄
 *
 * @return     频道数量
 */
native KBR_GetGuildChannelCount(KookGuild:guild);

/**
 * @brief      按序号取出服务器内的频道。
 *
 * @param      guild  服务器句柄
 * @param      index  序号，从 0 开始
 *
 * @return     频道句柄；越界返回 0
 */
native KookChannel:KBR_GetGuildChannel(KookGuild:guild, index);

/**
 * @brief      取得服务器内已缓存的角色数量。
 *
 * @param      guild  服务器句柄
 *
 * @return     角色数量
 */
native KBR_GetGuildRoleCount(KookGuild:guild);

/**
 * @brief      按序号取出服务器内的角色 ID。
 *
 * @param      guild  服务器句柄
 * @param      index  序号，从 0 开始
 *
 * @return     角色数值 ID；越界返回 0
 */
native KookRole:KBR_GetGuildRole(KookGuild:guild, index);

// ---------------------------------------------------------------------------
// 实体属性
// ---------------------------------------------------------------------------

/**
 * @brief      取出频道名称。
 *
 * @param      channel  频道句柄
 * @param      dest     目标数组
 * @param      size     数组大小
 *
 * @return     1 成功，0 频道不在缓存中
 */
native KBR_GetChannelName(KookChannel:channel, dest[], size = sizeof dest);

/**
 * @brief      取得频道类型。
 *
 * @param      channel  频道句柄
 *
 * @return     KOOK_CHANNEL_TEXT(1) 或 KOOK_CHANNEL_VOICE(2)；不在缓存中返回 0
 */
native KBR_GetChannelType(KookChannel:channel);

/**
 * @brief      在服务器内创建新频道。
 *
 * 异步操作：完成后回调第一个参数为新频道句柄（失败为 0）。
 *   KBR_CreateGuildChannel(guild, "临时房间", KOOK_CHANNEL_TEXT, "OnCreated");
 *   public OnCreated(KookChannel:channel) { ... }
 *
 * @param      guild     服务器句柄
 * @param      name      频道名称
 * @param      type      KOOK_CHANNEL_TEXT(1) 或 KOOK_CHANNEL_VOICE(2)
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_CreateGuildChannel(KookGuild:guild, const name[], type = 1, const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      修改频道名称。
 *
 * @param      channel  频道句柄
 * @param      name     新名称
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_SetChannelName(KookChannel:channel, const name[]);

/**
 * @brief      修改频道主题。
 *
 * @param      channel  频道句柄
 * @param      topic    新主题
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_SetChannelTopic(KookChannel:channel, const topic[]);

/**
 * @brief      删除频道。删除后该频道的 KBR_OnChannelDelete 事件会触发。
 *
 * @param      channel  频道句柄
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_DeleteChannel(KookChannel:channel);

/**
 * @brief      取出服务器名称。
 *
 * @param      guild  服务器句柄
 * @param      dest   目标数组
 * @param      size   数组大小
 *
 * @return     1 成功，0 服务器不在缓存中
 */
native KBR_GetGuildName(KookGuild:guild, dest[], size = sizeof dest);

/**
 * @brief      取出用户名称。
 *
 * @param      user  用户句柄
 * @param      dest  目标数组
 * @param      size  数组大小
 *
 * @return     1 成功，0 用户不在缓存中
 */
native KBR_GetUserName(KookUser:user, dest[], size = sizeof dest);

/**
 * @brief      取得用户的 ID 字符串（KOOK 的 ID 超出 pawn 整数范围，只能用字符串）。
 *
 * @param      user  用户句柄
 * @param      dest  目标数组
 * @param      size  数组大小
 *
 * @return     1 成功，0 句柄无效
 */
native KBR_GetUserID(KookUser:user, dest[], size = sizeof dest);

/**
 * @brief      取得频道的 ID 字符串。
 *
 * @param      channel  频道句柄
 * @param      dest     目标数组
 * @param      size     数组大小
 *
 * @return     1 成功，0 句柄无效
 */
native KBR_GetChannelID(KookChannel:channel, dest[], size = sizeof dest);

/**
 * @brief      取得服务器的 ID 字符串。
 *
 * @param      guild  服务器句柄
 * @param      dest   目标数组
 * @param      size   数组大小
 *
 * @return     1 成功，0 句柄无效
 */
native KBR_GetGuildID(KookGuild:guild, dest[], size = sizeof dest);

/**
 * @brief      取得消息的 ID 字符串。
 *
 * @param      message  消息句柄
 * @param      dest     目标数组
 * @param      size     数组大小
 *
 * @return     1 成功，0 句柄无效
 */
native KBR_GetMessageID(KookMessage:message, dest[], size = sizeof dest);

/**
 * @brief      取得机器人自己的用户句柄。常用于过滤 bot 自己发的消息。
 *
 * @return     用户句柄；未连接时返回 0
 */
native KookUser:KBR_GetBotUser();

/**
 * @brief      取出用户头像的 URL。
 *
 * @param      user  用户句柄
 * @param      dest  目标数组
 * @param      size  数组大小
 *
 * @return     1 成功，0 用户不在缓存中
 */
native KBR_GetUserAvatar(KookUser:user, dest[], size = sizeof dest);

/**
 * @brief      取出用户在服务器内的昵称（未设置时为空）。
 *
 * @param      user  用户句柄
 * @param      dest  目标数组
 * @param      size  数组大小
 *
 * @return     1 成功，0 用户不在缓存中
 */
native KBR_GetUserNickname(KookUser:user, dest[], size = sizeof dest);

/**
 * @brief      取出用户的数字 ID（identify_num，KOOK 客户端里显示的短号）。
 *
 * @param      user  用户句柄
 * @param      dest  目标数组
 * @param      size  数组大小
 *
 * @return     1 成功，0 用户不在缓存中
 */
native KBR_GetUserIdentifyNum(KookUser:user, dest[], size = sizeof dest);

/**
 * @brief      判断用户是否为 bot 账号。
 *
 * @param      user  用户句柄
 *
 * @return     1 是 bot，0 不是或不在缓存中
 */
native KBR_IsUserBot(KookUser:user);

/**
 * @brief      判断用户当前是否在线。
 *
 * @param      user  用户句柄
 *
 * @return     1 在线，0 离线或不在缓存中
 */
native KBR_IsUserOnline(KookUser:user);

/**
 * @brief      取出频道主题。
 *
 * @param      channel  频道句柄
 * @param      dest     目标数组
 * @param      size     数组大小
 *
 * @return     1 成功，0 频道不在缓存中
 */
native KBR_GetChannelTopic(KookChannel:channel, dest[], size = sizeof dest);

/**
 * @brief      取得频道所属的服务器。
 *
 * @param      channel  频道句柄
 *
 * @return     服务器句柄；失败返回 0
 */
native KookGuild:KBR_GetChannelGuild(KookChannel:channel);

/**
 * @brief      取得频道所属的分组频道（parent）。分组频道即 type 为 KOOK_CHANNEL_CATEGORY 的频道。
 *
 * @param      channel  频道句柄
 *
 * @return     分组频道句柄；频道不在任何分组下或不在缓存中时返回 0
 */
native KookChannel:KBR_GetChannelParent(KookChannel:channel);

/**
 * @brief      查询用户当前所在的语音频道。状态由语音进出事件维护，
 *             只能跟踪插件连接之后进出语音的用户。
 *
 * @param      user  用户句柄
 *
 * @return     语音频道句柄；用户不在语音中返回 0
 */
native KookChannel:KBR_GetUserVoiceChannel(KookUser:user);

/**
 * @brief      判断消息是否为私聊消息（用户与 bot 的一对一聊天）。
 *
 * @param      message  消息句柄
 *
 * @return     1 是私聊，0 是频道消息或句柄无效
 */
native KBR_IsMessageDirect(KookMessage:message);

/**
 * @brief      取出消息引用的原消息 ID 字符串。拿到 ID 后可用
 *             KBR_FetchMessage 拉取原消息内容。
 *
 * @param      message  消息句柄
 * @param      dest     目标数组
 * @param      size     数组大小
 *
 * @return     1 成功，0 消息没有引用或句柄无效
 */
native KBR_GetMessageQuotedID(KookMessage:message, dest[], size = sizeof dest);

/**
 * @brief      取出服务器图标的 URL。
 *
 * @param      guild  服务器句柄
 * @param      dest   目标数组
 * @param      size   数组大小
 *
 * @return     1 成功，0 服务器不在缓存中
 */
native KBR_GetGuildIcon(KookGuild:guild, dest[], size = sizeof dest);

/**
 * @brief      取出服务器简介。
 *
 * @param      guild  服务器句柄
 * @param      dest   目标数组
 * @param      size   数组大小
 *
 * @return     1 成功，0 服务器不在缓存中
 */
native KBR_GetGuildTopic(KookGuild:guild, dest[], size = sizeof dest);

/**
 * @brief      取得服务器主（创建者）的用户句柄。
 *
 * @param      guild  服务器句柄
 *
 * @return     用户句柄；失败返回 0
 */
native KookUser:KBR_GetGuildOwner(KookGuild:guild);

/**
 * @brief      取出角色名称。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 * @param      dest    目标数组
 * @param      size    数组大小
 *
 * @return     1 成功，0 角色不在缓存中
 */
native KBR_GetRoleName(KookGuild:guild, KookRole:roleId, dest[], size = sizeof dest);

/**
 * @brief      取得角色颜色值（十进制整数表示的 RGB）。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 *
 * @return     颜色值；角色不在缓存中返回 0
 */
native KBR_GetRoleColor(KookGuild:guild, KookRole:roleId);

/**
 * @brief      取得角色在列表中的排序位置。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 *
 * @return     位置值；角色不在缓存中返回 0
 */
native KBR_GetRolePosition(KookGuild:guild, KookRole:roleId);

/**
 * @brief      取得角色的权限位掩码（KOOK 权限位定义见官方文档）。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 *
 * @return     权限位掩码；角色不在缓存中返回 0
 */
native KBR_GetRolePermissions(KookGuild:guild, KookRole:roleId);

/**
 * @brief      判断角色是否在成员列表中单独分组显示（hoist）。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 *
 * @return     1 是，0 否或不在缓存中
 */
native KBR_IsRoleHoist(KookGuild:guild, KookRole:roleId);

/**
 * @brief      判断角色是否允许被提及（@）。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 *
 * @return     1 是，0 否或不在缓存中
 */
native KBR_IsRoleMentionable(KookGuild:guild, KookRole:roleId);

/**
 * @brief      按名称查找角色。
 *
 * @param      guild  服务器句柄
 * @param      name   角色名称
 *
 * @return     角色数值 ID；未找到返回 0（注意：ID 为 0 的@everyone角色无法区分）
 */
native KookRole:KBR_FindRoleByName(KookGuild:guild, const name[]);

/**
 * @brief      在服务器内创建新角色。
 *
 * 异步操作：完成后回调第一个参数为新角色数值 ID（失败为 0）。
 *   KBR_CreateGuildRole(guild, "执勤警员", "OnRoleCreated");
 *   public OnRoleCreated(roleId) { ... }
 *
 * @param      guild     服务器句柄
 * @param      name      角色名称
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_CreateGuildRole(KookGuild:guild, const name[], const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      修改角色名称。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 * @param      name    新名称
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_SetGuildRoleName(KookGuild:guild, KookRole:roleId, const name[]);

/**
 * @brief      修改角色颜色。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 * @param      color   颜色值（0x000000 - 0xFFFFFF 的十进制整数）
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_SetGuildRoleColor(KookGuild:guild, KookRole:roleId, color);

/**
 * @brief      设置角色是否在成员列表单独分组显示。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 * @param      hoist   true 单独显示，false 不显示
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_SetGuildRoleHoist(KookGuild:guild, KookRole:roleId, bool:hoist);

/**
 * @brief      设置角色是否允许被提及（@）。
 *
 * @param      guild        服务器句柄
 * @param      roleId       角色数值 ID
 * @param      mentionable  true 允许，false 禁止
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_SetGuildRoleMentionable(KookGuild:guild, KookRole:roleId, bool:mentionable);

/**
 * @brief      设置角色权限（整体覆盖，用 KOOK_PERM_* 常量按位或组合）。
 *
 * 例：KBR_SetGuildRolePermissions(guild, roleId, KOOK_PERM_VIEW_CHANNELS | KOOK_PERM_SEND_MESSAGES);
 *
 * @param      guild       服务器句柄
 * @param      roleId      角色数值 ID
 * @param      permissions 权限位掩码
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_SetGuildRolePermissions(KookGuild:guild, KookRole:roleId, permissions);

/**
 * @brief      删除角色。
 *
 * @param      guild   服务器句柄
 * @param      roleId  角色数值 ID
 *
 * @return     1 已提交，0 参数无效
 */
native KBR_DeleteGuildRole(KookGuild:guild, KookRole:roleId);

/**
 * @brief      取得用户拥有的角色数量。配合 KBR_GetUserRole 遍历使用。
 *
 * 注意：只有用户事件中携带了角色列表时才有数据。
 *
 * @param      user  用户句柄
 *
 * @return     角色数量；用户不在缓存中返回 0
 */
native KBR_GetUserRoleCount(KookUser:user);

/**
 * @brief      按序号取得用户的角色 ID。
 *
 * @param      user   用户句柄
 * @param      index  序号，从 0 到 KBR_GetUserRoleCount-1
 *
 * @return     角色数值 ID；序号越界或用户不在缓存中返回 0
 */
native KookRole:KBR_GetUserRole(KookUser:user, index);

/**
 * @brief      判断用户是否拥有指定角色。
 *
 * @param      user    用户句柄
 * @param      roleId  角色数值 ID
 *
 * @return     1 拥有，0 不拥有或用户不在缓存中
 */
native KBR_HasUserRole(KookUser:user, KookRole:roleId);

// ---------------------------------------------------------------------------
// 管理操作（KOOK 语义：ban = 加入黑名单）
// ---------------------------------------------------------------------------

/**
 * @brief      把成员踢出服务器。
 *
 * @param      guild  服务器句柄
 * @param      user   用户句柄
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_KickGuildMember(KookGuild:guild, KookUser:user);

/**
 * @brief      把成员加入服务器黑名单（封禁）。
 *
 * @param      guild              服务器句柄
 * @param      user               用户句柄
 * @param      reason             封禁理由
 * @param      deleteMessageDays  删除该成员最近几天消息的级别（KOOK 文档：0-5）
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_BanGuildMember(KookGuild:guild, KookUser:user, const reason[] = "", deleteMessageDays = 0);

/**
 * @brief      把成员移出服务器黑名单（解封）。
 *
 * @param      guild  服务器句柄
 * @param      user   用户句柄
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_UnbanGuildMember(KookGuild:guild, KookUser:user);

/**
 * @brief      设置成员在服务器内的昵称。
 *
 * @param      guild     服务器句柄
 * @param      user      用户句柄
 * @param      nickname  新昵称
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_SetGuildMemberNickname(KookGuild:guild, KookUser:user, const nickname[]);

/**
 * @brief      给成员授予角色。
 *
 * @param      guild  服务器句柄
 * @param      user   用户句柄
 * @param      roleId 角色数值 ID（KOOK 的角色用整数 id 标识）
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_GrantGuildMemberRole(KookGuild:guild, KookUser:user, KookRole:roleId);

/**
 * @brief      收回成员的角色。
 *
 * @param      guild  服务器句柄
 * @param      user   用户句柄
 * @param      roleId 角色数值 ID
 *
 * @return     1 已提交，0 句柄无效
 */
native KBR_RevokeGuildMemberRole(KookGuild:guild, KookUser:user, KookRole:roleId);

/**
 * @brief      取得服务器成员数量。成员列表在 bot 连接后由后台分页拉取，
 *             大服务器需要几秒到几十秒才能填完，刚连接时数量可能不完整。
 *
 * @param      guild  服务器句柄
 *
 * @return     成员数量；句柄无效返回 0
 */
native KBR_GetGuildMemberCount(KookGuild:guild);

/**
 * @brief      按序号取出服务器成员。
 *
 * 例：for (new i = 0; i < KBR_GetGuildMemberCount(guild); i++)
 *     {
 *         new KookUser:member = KBR_GetGuildMember(guild, i);
 *         ...
 *     }
 *
 * @param      guild  服务器句柄
 * @param      index  序号（0 起始）
 *
 * @return     用户句柄；序号越界或句柄无效返回 0
 */
native KookUser:KBR_GetGuildMember(KookGuild:guild, index);

/**
 * @brief      禁言成员（仅语音，type 用 KOOK_MUTE_MIC / KOOK_MUTE_HEADPHONE）。
 *             失败会进 KBR_OnActionFail。
 *
 * @param      guild  服务器句柄
 * @param      user   用户句柄
 * @param      type   禁言类型：KOOK_MUTE_MIC 闭麦，KOOK_MUTE_HEADPHONE 闭耳机
 *
 * @return     1 已提交，0 句柄无效或类型错误
 */
native KBR_MuteGuildMember(KookGuild:guild, KookUser:user, type);

/**
 * @brief      解除成员禁言，type 必须与禁言时使用的类型一致。
 *
 * @param      guild  服务器句柄
 * @param      user   用户句柄
 * @param      type   禁言类型：KOOK_MUTE_MIC 闭麦，KOOK_MUTE_HEADPHONE 闭耳机
 *
 * @return     1 已提交，0 句柄无效或类型错误
 */
native KBR_UnmuteGuildMember(KookGuild:guild, KookUser:user, type);

/**
 * @brief      把用户移动到目标语音频道。
 *
 * 用户必须当前正在某个语音频道中才能被移动（不在语音里调用会失败，
 * 失败进 KBR_OnActionFail）。
 *
 * @param      channel  目标语音频道句柄
 * @param      user     用户句柄
 *
 * @return     1 已提交，0 句柄无效或未连接
 */
native KBR_MoveUserToVoiceChannel(KookChannel:channel, KookUser:user);

/**
 * @brief      把用户踢出语音频道（断开语音连接，用户仍留在服务器）。
 *
 * 与闭麦不同，这是真正断开连接。channel 传用户当前所在的语音频道。
 *
 * @param      channel  用户当前所在语音频道句柄
 * @param      user     用户句柄
 *
 * @return     1 已提交，0 句柄无效或未连接
 */
native KBR_KickUserFromVoiceChannel(KookChannel:channel, KookUser:user);

// ---------------------------------------------------------------------------
// 黑名单/禁言名单查询
// 名单类接口是异步 REST：先 Fetch 把结果拉进快照（完成回调第一个参数是
// 条目数量），再用同步迭代函数逐条读取。快照不会自动更新，需要新鲜数据
// 时重新 Fetch。拉取失败快照保持原样，数量回调为 0。
// ---------------------------------------------------------------------------

/**
 * @brief      拉取服务器黑名单到本地快照（自动翻页拉全量）。
 *
 * 完成回调第一个参数为条目数量，随后用
 * KBR_GetBlacklistCount/User/Remark/Time 读取快照。
 *
 * 例：
 *   KBR_FetchBlacklist(guild, "OnBlacklistReady");
 *   ...
 *   forward OnBlacklistReady(count);
 *   public OnBlacklistReady(count)
 *   {
 *       for (new i = 0; i < count; i++)
 *           printf("banned user handle: %d", _:KBR_GetBlacklistUser(guild, i));
 *   }
 *
 * @param      guild     服务器句柄
 * @param      callback  可选：完成后的回调函数名，第一个参数为条目数量
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 句柄无效或未连接
 */
native KBR_FetchBlacklist(KookGuild:guild, const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      取得黑名单快照中的条目数量。
 *
 * @param      guild  服务器句柄
 *
 * @return     条目数量；未拉取过返回 0
 */
native KBR_GetBlacklistCount(KookGuild:guild);

/**
 * @brief      取得黑名单第 index 条目的用户。
 *
 * @param      guild  服务器句柄
 * @param      index  序号（0 起始）
 *
 * @return     用户句柄；序号越界或未拉取过返回 0
 */
native KookUser:KBR_GetBlacklistUser(KookGuild:guild, index);

/**
 * @brief      取得黑名单第 index 条目的备注（封禁原因）。
 *
 * @param      guild  服务器句柄
 * @param      index  序号（0 起始）
 * @param      dest   目标数组
 * @param      size   数组大小
 *
 * @return     1 成功，0 序号越界或未拉取过
 */
native KBR_GetBlacklistRemark(KookGuild:guild, index, dest[], size = sizeof dest);

/**
 * @brief      取得黑名单第 index 条目的封禁时间（秒级时间戳）。
 *
 * @param      guild  服务器句柄
 * @param      index  序号（0 起始）
 *
 * @return     秒级 Unix 时间戳；序号越界或未拉取过返回 0
 */
native KBR_GetBlacklistTime(KookGuild:guild, index);

/**
 * @brief      拉取服务器语音禁言名单到本地快照。
 *
 * 完成回调第一个参数为两种类型禁言的总人数，随后用
 * KBR_GetMutedUserCount/KBR_GetMutedUser 按类型读取。
 *
 * @param      guild     服务器句柄
 * @param      callback  可选：完成后的回调函数名，第一个参数为总人数
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交，0 句柄无效或未连接
 */
native KBR_FetchMuteList(KookGuild:guild, const callback[] = "", const format[] = "", {Float,_}:...);

/**
 * @brief      取得禁言快照中指定类型的人数。
 *
 * @param      guild  服务器句柄
 * @param      type   禁言类型：KOOK_MUTE_MIC 闭麦，KOOK_MUTE_HEADPHONE 闭耳机
 *
 * @return     人数；未拉取过或类型非法返回 0
 */
native KBR_GetMutedUserCount(KookGuild:guild, type);

/**
 * @brief      取得禁言快照中指定类型第 index 个用户。
 *
 * @param      guild  服务器句柄
 * @param      type   禁言类型：KOOK_MUTE_MIC 闭麦，KOOK_MUTE_HEADPHONE 闭耳机
 * @param      index  序号（0 起始）
 *
 * @return     用户句柄；序号越界、未拉取过或类型非法返回 0
 */
native KookUser:KBR_GetMutedUser(KookGuild:guild, type, index);

/**
 * @brief      设置 bot 的游戏状态（资料卡显示"正在玩 xxx"）。
 *
 * 名称不存在时自动创建（每天限创建 5 个）；与已有条目撞名时会自动
 * 翻页查找并直接复用该条目，不算失败。解析到的 id 持久化在服务器
 * 根目录 kook-games.json 里，重启后无需重新查找。首次设置有几秒
 * 延迟属正常现象。真正不可用的名称（撞名对象在列表中不可见）会进
 * KBR_OnActionFail 并在本次运行内跳过重试，重启后恢复。
 *
 * 例：KBR_SetBotGameStatus("GTAStory RP");
 *
 * @param      name  游戏名称
 *
 * @return     1 已提交，0 名称为空或未连接
 */
native KBR_SetBotGameStatus(const name[]);

/**
 * @brief      清除 bot 的游戏状态。
 *
 * @return     1 已提交，0 未连接
 */
native KBR_ClearBotGameStatus();

/**
 * @brief      设置 bot 的音乐状态（资料卡显示"正在听 xxx"）。
 *
 * 与游戏状态互不影响，可同时显示。不需要提前创建任何记录，
 * 直接传歌手和歌名即可。失败会进 KBR_OnActionFail。
 *
 * 例：KBR_SetBotMusicStatus("许嵩", "山水之间");
 *
 * @param      singer     歌手名
 * @param      musicName  歌曲名
 * @param      software   音乐软件：cloudmusic（网易云，默认）/ qqmusic / kugou
 *
 * @return     1 已提交，0 参数为空、software 非法或未连接
 */
native KBR_SetBotMusicStatus(const singer[], const musicName[], const software[] = "cloudmusic");

/**
 * @brief      清除 bot 的音乐状态。
 *
 * @return     1 已提交，0 未连接
 */
native KBR_ClearBotMusicStatus();

/**
 * @brief      开关调试模式。开启后插件输出详细诊断日志：
 *             每个 REST 请求的执行结果、限流延迟、429 重试、
 *             gateway 连接/断开/重连、每个收到的事件原文。
 *             日志同时进控制台和 logs/kook-bridge.log（带精确时间戳），
 *             排查断线/限流问题时开启，平时保持关闭。
 *
 * 例：KBR_SetDebugMode(true);
 *
 * @param      enabled  true 开启，false 关闭
 */
native KBR_SetDebugMode(bool:enabled);

/**
 * @brief      查询调试模式是否开启。
 *
 * @return     1 已开启，0 已关闭
 */
native KBR_IsDebugMode();

// ---------------------------------------------------------------------------
// 卡片构建器
// link=false 的按钮被点击时触发 KBR_OnButtonClick。
// ---------------------------------------------------------------------------

/**
 * @brief      创建卡片构建器。
 *
 * @return     构建器句柄，用完后应调用 KBR_DestroyCardBuilder 释放
 */
native KookCardBuilder:KBR_CreateCardBuilder();

/**
 * @brief      销毁卡片构建器。
 *
 * @param      builder  构建器句柄
 */
native KBR_DestroyCardBuilder(KookCardBuilder:builder);

/**
 * @brief      设置卡片主题色。
 *
 * @param      builder  构建器句柄
 * @param      theme    primary / success / danger / warning / info / secondary / none / invisible
 */
native KBR_CardSetTheme(KookCardBuilder:builder, const theme[]);

/**
 * @brief      设置卡片尺寸。
 *
 * @param      builder  构建器句柄
 * @param      size     "lg"（默认，宽卡）或 "sm"（窄卡）
 */
native KBR_CardSetSize(KookCardBuilder:builder, const size[]);

/**
 * @brief      设置卡片边框自定义颜色，设置后覆盖主题色。
 *
 * @param      builder  构建器句柄
 * @param      hex      "#rrggbb" 格式，如 "#ff6600"
 */
native KBR_CardSetColor(KookCardBuilder:builder, const hex[]);

/**
 * @brief      添加标题模块。
 *
 * @param      builder  构建器句柄
 * @param      text     标题文字
 */
native KBR_CardAddHeader(KookCardBuilder:builder, const text[]);

/**
 * @brief      添加文本模块。
 *
 * @param      builder    构建器句柄
 * @param      text       文本内容
 * @param      kmarkdown  true 则内容按 KMarkdown 解析，false 为纯文本
 */
native KBR_CardAddText(KookCardBuilder:builder, const text[], bool:kmarkdown = false);

/**
 * @brief      添加图片模块。
 *
 * @param      builder  构建器句柄
 * @param      src      图片 URL（需先上传到 KOOK 或使用外链）
 */
native KBR_CardAddImage(KookCardBuilder:builder, const src[]);

/**
 * @brief      添加按钮。按钮每 4 个自动归为一行。
 *
 * @param      builder  构建器句柄
 * @param      theme    按钮主题：primary / success / danger / warning / info
 * @param      text     按钮文字
 * @param      value    点击时回传给 KBR_OnButtonClick 的值；link=true 时作为跳转 URL
 * @param      link     true 为链接按钮（点击跳转，不触发回调），false 为回调按钮
 */
native KBR_CardAddButton(KookCardBuilder:builder, const theme[], const text[], const value[], bool:link = false);

/**
 * @brief      添加带右侧按钮的文本模块（投票卡经典布局：左边文字右边按钮）。
 *
 * 与 KBR_CardAddButton 的区别：那个是独立按钮行，这个按钮附着在文本段右侧。
 * KOOK 规定按钮附件只能在右侧。
 *
 * 例：KBR_CardAddTextButton(card, "**英雄联盟**\n艾欧尼亚", true, "primary", "+1", "vote_lol", false);
 *
 * @param      builder    构建器句柄
 * @param      text       文本内容
 * @param      kmarkdown  true 则文本按 KMarkdown 解析
 * @param      btnTheme   按钮主题：primary / success / danger / warning / info
 * @param      btnText    按钮文字
 * @param      value      点击回传值；link=true 时为跳转 URL
 * @param      link       true 为链接按钮，false 为回调按钮（触发 KBR_OnButtonClick）
 */
native KBR_CardAddTextButton(KookCardBuilder:builder, const text[], bool:kmarkdown, const btnTheme[], const btnText[], const value[], bool:link = false);

/**
 * @brief      添加带侧附图片的文本模块（图文混排：文字旁边一张小图）。
 *
 * @param      builder    构建器句柄
 * @param      text       文本内容
 * @param      kmarkdown  true 则文本按 KMarkdown 解析
 * @param      src        图片 URL
 * @param      circle     true 圆形裁剪，false 方形
 * @param      left       true 图片在文字左侧，false 在右侧
 */
native KBR_CardAddTextImage(KookCardBuilder:builder, const text[], bool:kmarkdown, const src[], bool:circle = true, bool:left = false);

/**
 * @brief      添加分割线模块。
 *
 * @param      builder  构建器句柄
 */
native KBR_CardAddDivider(KookCardBuilder:builder);

/**
 * @brief      添加备注文本（卡片底部小字注释行）。连续的备注文本/图片自动合并为一个备注模块（最多 10 个元素）。
 *
 * @param      builder    构建器句柄
 * @param      text       文本内容
 * @param      kmarkdown  true 则内容按 KMarkdown 解析，false 为纯文本
 */
native KBR_CardAddContextText(KookCardBuilder:builder, const text[], bool:kmarkdown = false);

/**
 * @brief      添加备注小图（圆形头像风格，与备注文本混排）。
 *
 * @param      builder  构建器句柄
 * @param      src      图片 URL
 * @param      circle   true 圆形裁切，false 方形
 */
native KBR_CardAddContextImage(KookCardBuilder:builder, const src[], bool:circle = true);

/**
 * @brief      添加图片组图片（正方形缩略图）。连续调用自动合并为一个图片组模块（最多 9 张）。
 *             与 KBR_CardAddImage 的区别：AddImage 是通栏大图不裁切，图片组是多图并排正方形裁切。
 *
 * @param      builder  构建器句柄
 * @param      src      图片 URL
 */
native KBR_CardAddImageGroupImage(KookCardBuilder:builder, const src[]);

/**
 * @brief      添加倒计时模块（客户端实时渲染的倒计时）。
 *
 * @param      builder    构建器句柄
 * @param      endTime    到期时间，unix 时间戳（秒）
 * @param      mode       显示样式：day 按天 / hour 按小时 / second 按秒
 * @param      startTime  起始时间（秒），仅 second 模式有效；传 0 则取当前时间
 */
native KBR_CardAddCountdown(KookCardBuilder:builder, endTime, const mode[] = "day", startTime = 0);

/**
 * @brief      添加邀请模块（展示服务器/频道邀请卡片）。
 *
 * @param      builder  构建器句柄
 * @param      code     邀请链接或邀请码
 */
native KBR_CardAddInvite(KookCardBuilder:builder, const code[]);

/**
 * @brief      开始一个多栏字段区块（类似 Discord embed 的 field 网格）。
 *             之后用 KBR_CardAddField 逐栏添加，添加其他任意模块自动结束该区块。
 *
 * @param      builder  构建器句柄
 * @param      cols     栏数 1-3（移动端忽略，自动折行）
 *
 * @return     1 成功，0 失败
 */
native KBR_CardBeginFields(KookCardBuilder:builder, cols = 3);

/**
 * @brief      向字段区块添加一栏。必须先调用 KBR_CardBeginFields，最多 50 栏。
 *             建议内容格式：\"**标签**\\n值\"
 *
 * @param      builder    构建器句柄
 * @param      text       栏内容
 * @param      kmarkdown  true 则内容按 KMarkdown 解析（默认，方便加粗标签），false 为纯文本
 *
 * @return     1 成功，0 失败（没有打开的字段区块或超出上限）
 */
native KBR_CardAddField(KookCardBuilder:builder, const text[], bool:kmarkdown = true);

/**
 * @brief      给当前打开的字段区块装一个右侧按钮附件（多栏数据 + 旁边一个操作按钮的布局）。
 *             必须在 KBR_CardBeginFields 之后、区块关闭之前调用；每个区块最多装一个附件。
 *             KOOK 规定按钮附件只能在右侧。
 *
 * 例：服务器状态卡——三栏字段显示在线人数/地图/延迟，右侧"加入游戏"按钮。
 *
 * @param      builder  构建器句柄
 * @param      theme    按钮主题：primary / success / danger / warning / info
 * @param      text     按钮文字
 * @param      value    点击回传值；link=true 时为跳转 URL
 * @param      link     true 为链接按钮，false 为回调按钮（触发 KBR_OnButtonClick）
 *
 * @return     1 成功，0 失败（没有打开的字段区块、已有附件或参数不合法）
 */
native KBR_CardFieldsAttachButton(KookCardBuilder:builder, const theme[], const text[], const value[], bool:link = false);

/**
 * @brief      给当前打开的字段区块装一个侧附图片附件。
 *             必须在 KBR_CardBeginFields 之后、区块关闭之前调用；每个区块最多装一个附件。
 *
 * @param      builder  构建器句柄
 * @param      src      图片 URL
 * @param      circle   true 圆形裁剪，false 方形
 * @param      left     true 图片在左侧，false 在右侧
 *
 * @return     1 成功，0 失败（没有打开的字段区块、已有附件或 src 为空）
 */
native KBR_CardFieldsAttachImage(KookCardBuilder:builder, const src[], bool:circle = true, bool:left = false);

/**
 * @brief      生成卡片 JSON 字符串。
 *
 * @param      builder  构建器句柄
 * @param      dest     目标数组（卡片 JSON 可能较长，建议 2048+）
 * @param      size     数组大小
 *
 * @return     1 成功，0 失败（构建器无效或超出 50 模块上限）
 */
native KBR_CardBuild(KookCardBuilder:builder, dest[], size = sizeof dest);

/**
 * @brief      直接把构建器内容作为卡片消息发送到频道。
 *
 * 发送被接受（返回 1）后构建器自动销毁，不需要也不应该再调用
 * KBR_DestroyCardBuilder；失败（返回 0）时构建器保留，可修正后重发。
 * 同一张卡片要发多个频道：先用 KBR_CardBuild 导出 JSON，再循环用
 * KBR_SendChannelCard 发送。
 *
 * @param      channel   目标频道句柄
 * @param      builder   构建器句柄
 * @param      callback  可选：完成后的回调函数名
 * @param      format    可选：可变参数格式串
 *
 * @return     1 已提交（构建器已销毁），0 句柄无效（构建器保留）
 */
native KBR_SendChannelCardBuilder(KookChannel:channel, KookCardBuilder:builder, const callback[] = "", const format[] = "", {Float,_}:...);

// ---------------------------------------------------------------------------
// 回调 - 只需在一个脚本中定义（第一个定义该回调的脚本会收到事件）
// ---------------------------------------------------------------------------

/**
 * @brief      机器人连接完成：websocket 已建立，缓存开始填充。
 */
forward KBR_OnReady();

/**
 * @brief      某个 REST 操作失败时触发。
 *
 * @param      action      操作名（如 "message/create"）
 * @param      httpStatus  HTTP 状态码，0 表示网络层失败
 * @param      kookCode    KOOK 业务错误码（envelope code），-1 表示无
 * @param      message     错误描述
 */
forward KBR_OnActionFail(const action[], httpStatus, kookCode, const message[]);

/**
 * @brief      一次资源上传成功完成时触发（全局事件）。
 *
 * 无论是 KBR_UploadAsset 单独上传，还是 KBR_SendChannelImage /
 * KBR_SendDirectImage 内部的上传环节，只要成功都会触发；
 * 失败不会触发此回调（走 KBR_OnActionFail，action 为 "asset:create"）。
 * 可用于集中记录可用的资源 URL，之后直接放进卡片或 KMarkdown 复用，
 * 无需重复上传同一文件。
 *
 * @param      filename  上传时的文件名（kook-images/ 内的相对路径）
 * @param      url       KOOK 返回的资源地址
 */
forward KBR_OnImageUploaded(const filename[], const url[]);

/**
 * @brief      收到一条新消息（频道消息或私聊消息）。
 *
 * 注意：type 9（KMarkdown）消息的 content 带原始标记符号；
 * bot 自己发的消息也会触发此回调，可用 KBR_GetBotUser 过滤。
 *
 * @param      message  消息句柄（句柄长期有效，删除事件后 getter 返回空值）
 */
forward KBR_OnMessageCreate(KookMessage:message);

/**
 * @brief      一条消息被编辑。
 *
 * @param      message  被编辑的消息句柄
 */
forward KBR_OnMessageUpdate(KookMessage:message);

/**
 * @brief      一条消息被删除。
 *
 * @param      message  被删除的消息句柄
 */
forward KBR_OnMessageDelete(KookMessage:message);

/**
 * @brief      服务器内创建了新频道。
 *
 * @param      channel  新频道的句柄
 */
forward KBR_OnChannelCreate(KookChannel:channel);

/**
 * @brief      频道信息（名称/主题等）被修改。
 *
 * @param      channel  被修改的频道句柄
 */
forward KBR_OnChannelUpdate(KookChannel:channel);

/**
 * @brief      频道被删除。
 *
 * @param      channel  被删除的频道句柄（删除后 getter 返回空值）
 */
forward KBR_OnChannelDelete(KookChannel:channel);

/**
 * @brief      服务器信息（名称/图标等）被更新。
 *
 * @param      guild  服务器句柄
 */
forward KBR_OnGuildUpdate(KookGuild:guild);

/**
 * @brief      服务器被删除，或机器人自己被移出该服务器。
 *
 * @param      guild  服务器句柄
 */
forward KBR_OnGuildDelete(KookGuild:guild);

/**
 * @brief      机器人自己在运行期间加入了新服务器（缓存会自动填充）。
 *
 * @param      guild  新加入的服务器句柄
 */
forward KBR_OnGuildJoin(KookGuild:guild);

/**
 * @brief      有新成员加入服务器。
 *
 * @param      user   加入的用户句柄
 * @param      guild  所在服务器句柄
 */
forward KBR_OnGuildMemberAdd(KookUser:user, KookGuild:guild);

/**
 * @brief      有成员离开服务器（含被踢/被封）。
 *
 * @param      user   离开的用户句柄
 * @param      guild  所在服务器句柄
 */
forward KBR_OnGuildMemberRemove(KookUser:user, KookGuild:guild);

/**
 * @brief      成员在服务器内的信息（昵称/角色等）发生变化。
 *
 * @param      user   变化的用户句柄
 * @param      guild  所在服务器句柄
 */
forward KBR_OnGuildMemberUpdate(KookUser:user, KookGuild:guild);

/**
 * @brief      成员上线。
 *
 * @param      user  上线的用户句柄
 */
forward KBR_OnGuildMemberOnline(KookUser:user);

/**
 * @brief      成员离线。
 *
 * @param      user  离线的用户句柄
 */
forward KBR_OnGuildMemberOffline(KookUser:user);

/**
 * @brief      服务器内创建了新角色。
 *
 * @param      guild   服务器句柄
 * @param      roleId  新角色的数值 ID
 */
forward KBR_OnGuildRoleCreate(KookGuild:guild, KookRole:roleId);

/**
 * @brief      角色属性（名称/权限/颜色等）被修改。
 *
 * @param      guild   服务器句柄
 * @param      roleId  被修改的角色数值 ID
 */
forward KBR_OnGuildRoleUpdate(KookGuild:guild, KookRole:roleId);

/**
 * @brief      角色被删除。
 *
 * @param      guild   服务器句柄
 * @param      roleId  被删除的角色数值 ID
 */
forward KBR_OnGuildRoleDelete(KookGuild:guild, KookRole:roleId);

/**
 * @brief      用户信息（用户名/头像）更新。
 *
 * @param      user  用户句柄
 */
forward KBR_OnUserUpdate(KookUser:user);

/**
 * @brief      有用户进入语音频道。
 *
 * @param      user     进入的用户句柄
 * @param      channel  语音频道句柄
 */
forward KBR_OnVoiceJoin(KookUser:user, KookChannel:channel);

/**
 * @brief      有用户离开语音频道。
 *
 * @param      user     离开的用户句柄
 * @param      channel  语音频道句柄
 */
forward KBR_OnVoiceLeave(KookUser:user, KookChannel:channel);

/**
 * @brief      有用户给消息添加了 reaction 表情。
 *
 * @param      message  目标消息句柄
 * @param      user     操作用户句柄
 * @param      emoji    表情 id 字符串
 */
forward KBR_OnReactionAdd(KookMessage:message, KookUser:user, const emoji[]);

/**
 * @brief      有用户取消了消息上的 reaction 表情。
 *
 * @param      message  目标消息句柄
 * @param      user     操作用户句柄
 * @param      emoji    表情 id 字符串
 */
forward KBR_OnReactionRemove(KookMessage:message, KookUser:user, const emoji[]);

/**
 * @brief      一条消息被置顶。
 *
 * @param      message      被置顶的消息句柄
 * @param      operatorUser 执行置顶操作的用户句柄
 */
forward KBR_OnMessagePin(KookMessage:message, KookUser:operatorUser);

/**
 * @brief      一条消息被取消置顶。
 *
 * @param      message      被取消置顶的消息句柄
 * @param      operatorUser 执行操作的用户句柄
 */
forward KBR_OnMessageUnpin(KookMessage:message, KookUser:operatorUser);

/**
 * @brief      卡片上的回调按钮（link=false）被点击。
 *
 * @param      message  按钮所在卡片消息的句柄
 * @param      user     点击者用户句柄
 * @param      value    KBR_CardAddButton 时设置的 value 字符串
 */
forward KBR_OnButtonClick(KookMessage:message, KookUser:user, const value[]);
