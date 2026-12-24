/*
	案例 03 - 文本指令系统（kook-command.inc）

	你将学到：
	  - 用 KCMD 宏注册指令，代替在 KBR_OnMessageCreate 里手写 strcmp；
	  - 带参数指令的写法；
	  - 用 KCMD_GetCommandMessage 回复触发消息；
	  - 用 OnKookCommandAttempt 做权限拦截。

	原理：KOOK 没有斜杠指令，社区惯例是文本前缀指令（!ping 之类）。
	kook-command.inc 在 pawn 层解析分发，零插件依赖。include 后你的
	KBR_OnMessageCreate 依然有效——非指令消息照常到达。
*/

#include <open.mp>
#include <kook-bridge>
#include <kook-command>   // 在 kook-bridge 之后

// 可选开关（在 include 前定义）：
//   #define KCMD_PREFIX '!'        指令前缀，默认 !
//   #define KCMD_ALLOW_BOTS        允许 bot 触发指令，默认禁止
//   #define KCMD_ALLOW_DIRECT      允许私聊触发（channel 参数为 0），默认忽略

// 玩家发 !ping 触发。
KCMD:ping(user, channel, params[])
{
	KBR_ReplyMessage(KCMD_GetCommandMessage(), "Pong!");
	return 1;
}

// 玩家发 !在线 触发——指令名支持中文，但建议保持纯 ASCII。
KCMD:online(user, channel, params[])
{
	new KookGuild:guild = KBR_GetChannelGuild(channel);
	new count = KBR_GetGuildMemberCount(guild), online = 0;
	for (new i = 0; i < count; i++)
	{
		new KookUser:member = KBR_GetGuildMember(guild, i);
		if (member != KOOK_INVALID_USER && KBR_IsUserOnline(member) && !KBR_IsUserBot(member))
		{
			online++;
		}
	}
	new reply[64];
	format(reply, sizeof reply, "当前在线真人: %d 人", online);
	KBR_ReplyMessage(KCMD_GetCommandMessage(), reply);
	return 1;
}

// 带参数：玩家发 !绑定 9541，params 就是 "9541"。
KCMD:bind(user, channel, params[])
{
	if (isnull(params))
	{
		KBR_ReplyMessage(KCMD_GetCommandMessage(), "用法: !绑定 游戏内验证码");
		return 1;
	}
	// params 是字符串；转数字用 strval(params)
	// ... 你的绑定逻辑
	KBR_ReplyMessage(KCMD_GetCommandMessage(), "绑定请求已收到，处理中...");
	return 1;
}

// 指令执行前触发：return 0 拦截执行。适合做权限检查。
public OnKookCommandAttempt(KookUser:user, KookChannel:channel, cmdtext[])
{
	// 例：管理指令只允许特定 KOOK 用户
	if (!strcmp(cmdtext, "opme", true))
	{
		new id[24];
		KBR_GetUserID(user, id, sizeof id);
		if (strcmp(id, "2811914443"))  // 不是你的管理号就拦截
		{
			KBR_ReplyMessage(KCMD_GetCommandMessage(), "你没有权限。");
			return 0;
		}
	}
	return 1;
}

// 指令执行后触发：success 是指令函数的返回值，0 通常表示指令不存在。
public OnKookCommandPerformed(KookUser:user, KookChannel:channel, cmdtext[], success)
{
	if (!success)
	{
		printf("[kcmd] 未知指令: %s", cmdtext);
	}
	return 1;
}
