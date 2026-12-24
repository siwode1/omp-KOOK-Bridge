/*
 *  KOOK Command - 文本指令路由（kook-bridge 配套 include）
 *
 *  用法：
 *      #include <kook-bridge>
 *      #include <kook-command>
 *
 *      KCMD:ping(user, channel, params[])
 *      {
 *          KBR_ReplyMessage(KCMD_GetCommandMessage(), "Pong!");
 *          return 1;
 *      }
 *
 *  玩家在 KOOK 频道发 !ping 即触发。带参数：!bind 123456
 *  则 params[] 收到 "123456"，无参数时 params 为空。
 *
 *  可选定义（在 include 之前）：
 *      #define KCMD_PREFIX        '!'   // 指令前缀字符
 *      #define KCMD_ALLOW_BOTS         // 允许 bot 触发指令（默认禁止）
 *      #define KCMD_ALLOW_DIRECT       // 允许私聊触发（此时 channel 为 0）
 */

#if defined _included_kook_command
	#endinput
#endif
#define _included_kook_command

#if !defined KCMD_PREFIX
	#define KCMD_PREFIX '!'
#endif

#define KCMD:%0(%1,%2,%3) \
	forward KCMD_%0(KookUser:%1,KookChannel:%2,%3); \
	public KCMD_%0(KookUser:%1,KookChannel:%2,%3)

const KCMD_TOTAL_CMD_SIZE = 512;

#if defined OnKookCommandAttempt
	forward OnKookCommandAttempt(KookUser:user, KookChannel:channel, cmdtext[]);
#endif

#if defined OnKookCommandPerformed
	forward OnKookCommandPerformed(KookUser:user, KookChannel:channel, cmdtext[], success);
#endif

static KookMessage:g_KCMDMessage = KookMessage:0;

// 当前正在处理的指令所属的消息句柄，用于 KBR_ReplyMessage 等。
stock KookMessage:KCMD_GetCommandMessage()
{
	return g_KCMDMessage;
}

public KBR_OnMessageCreate(KookMessage:message)
{
	new cmdtext[KCMD_TOTAL_CMD_SIZE];
	KBR_GetMessageContent(message, cmdtext, sizeof cmdtext);

	if (cmdtext[0] != KCMD_PREFIX)
	{
		#if defined KCMD_OnMessageCreate
			return KCMD_OnMessageCreate(message);
		#else
			return 1;
		#endif
	}

	new KookUser:user = KBR_GetMessageAuthorID(message);
	new KookChannel:channel = KBR_GetMessageChannelID(message);

	#if !defined KCMD_ALLOW_BOTS
		if (KBR_IsUserBot(user)) return 1;
	#endif

	#if !defined KCMD_ALLOW_DIRECT
		if (!channel) return 1; // 私聊消息没有频道句柄
	#endif

	g_KCMDMessage = message;

	#if defined OnKookCommandAttempt
		if (!OnKookCommandAttempt(user, channel, cmdtext[1]))
			return 1;
	#endif

	// 提取指令名：小写化 ASCII 字母。GBK 汉字是双字节，首字节 >= 0x80
	// 时下一字节必须原样拷贝，否则汉字会被大小写转换损坏。
	new command[40] = "KCMD_", idx = 5, pos = 1;
	while (idx < sizeof command - 1 && cmdtext[pos] > ' ')
	{
		if (cmdtext[pos] & 0x80)
		{
			// GBK 双字节字符：两字节原样拷贝
			command[idx++] = cmdtext[pos++];
			if (cmdtext[pos] && idx < sizeof command - 1) command[idx++] = cmdtext[pos++];
			continue;
		}
		command[idx++] = (cmdtext[pos] >= 'A' && cmdtext[pos] <= 'Z')
			? (cmdtext[pos] | 0x20) : cmdtext[pos];
		pos++;
	}
	command[idx] = EOS;

	// 跳过指令名与参数之间的空格
	while (cmdtext[pos] == ' ') ++pos;

	// 有参数传子数组，无参数传 "\1"（isnull 宏能识别的空串约定）。
	// 注意：不能用三元合并这两行——pawn 的三元运算符不能产出数组。
	new success;
	if (cmdtext[pos])
	{
		success = CallLocalFunction(command, "iis", _:user, _:channel, cmdtext[pos]);
	}
	else
	{
		success = CallLocalFunction(command, "iis", _:user, _:channel, "\1");
	}

	#if defined OnKookCommandPerformed
		return OnKookCommandPerformed(user, channel, cmdtext[1], success);
	#else
		return 1;
	#endif
	#pragma unused success
}

#if defined _ALS_OnMessageCreate
	#undef KBR_OnMessageCreate
#else
	#define _ALS_OnMessageCreate
#endif

#define KBR_OnMessageCreate KCMD_OnMessageCreate

#if defined KCMD_OnMessageCreate
	forward KCMD_OnMessageCreate(KookMessage:message);
#endif
