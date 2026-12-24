/*
	案例 01 - 入门

	你将学到：
	  - 如何知道 bot 连接就绪（KBR_OnReady）；
	  - 如何向频道发消息；
	  - 如何用完成回调确认消息是否发出；
	  - 如何读取聊天消息并回复；
	  - 如何排查失败原因（KBR_OnActionFail）。

	运行前：
	  1. 在 config.json（或 server.cfg）里配置好 bot token，插件会自动连接；
	     也可以在脚本里用 KBR_ConnectBot("token") 手动连接。
	  2. 把 GENERAL_CHANNEL 换成你频道真实 ID（KOOK 里是数字字符串，
	     在频道设置或链接里可以看到）。
*/

#include <open.mp>
#include <kook-bridge>

#define GENERAL_CHANNEL "12345678901234567890"  // 换成你的频道 ID

new KookChannel:g_GeneralChannel = KOOK_INVALID_CHANNEL;

main()
{
}

public OnGameModeInit()
{
	// 可以随时根据频道 ID 创建一个频道句柄，即使在机器人完成连接之前。
	g_GeneralChannel = KBR_FindChannelByID(GENERAL_CHANNEL);
	return 1;
}

// bot 连接成功、服务器数据缓存就绪时触发（只触发一次）。
public KBR_OnReady()
{
	print("[kook] bot 已连接就绪");
	KBR_SendChannelMessage(g_GeneralChannel, "服务器已启动 :tada:");
	return 1;
}

public OnPlayerConnect(playerid)
{
	new name[MAX_PLAYER_NAME + 1], text[128];
	GetPlayerName(playerid, name, sizeof name);
	format(text, sizeof text, "**%s** 进入了游戏服务器", name);

	// 带完成回调的消息：KOOK 服务器响应后回调 OnJoinNoticeSent。
	// 回调第一个参数永远是消息句柄；自己透传的值跟在后面，
	// 类型由格式串描述（"i" = 一个整数）。
	KBR_SendChannelMessage(g_GeneralChannel, text, "OnJoinNoticeSent", "i", playerid);
	return 1;
}

forward OnJoinNoticeSent(KookMessage:message, playerid);
public OnJoinNoticeSent(KookMessage:message, playerid)
{
	// 句柄为 0（KOOK_INVALID_MESSAGE）表示发送失败。
	if (message == KOOK_INVALID_MESSAGE)
	{
		printf("[kook] 玩家 %d 的进服公告发送失败", playerid);
		return 1;
	}
	return 1;
}

// 频道消息事件。注意：bot 自己发的消息也会触发，必须先排除。
public KBR_OnMessageCreate(KookMessage:message)
{
	if (KBR_GetMessageAuthorID(message) == KBR_GetBotUser()) return 1;

	new text[256];
	KBR_GetMessageContent(message, text, sizeof text);

	// 用户手动发的消息是 KMarkdown 类型；!ping 原样到达。
	if (!strcmp(text, "!ping", true))
	{
		// 回复会 @ 原发送者。
		KBR_ReplyMessage(message, "Pong!");
	}
	return 1;
}

// 所有 REST 操作失败都会进这里：action 是操作名（如 "message:create"），
// httpStatus 是 HTTP 状态码，kookCode 是 KOOK 业务码（0 为成功），
// message 是错误描述。排查问题先看这里。
public KBR_OnActionFail(const action[], httpStatus, kookCode, const message[])
{
	printf("[kook] 操作失败: %s http=%d code=%d 原因=%s", action, httpStatus, kookCode, message);
	return 1;
}
