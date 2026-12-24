/*
	案例 07 - 查询与遍历

	你将学到：
	  - 句柄 vs ID 的区别和查找方法；
	  - 遍历服务器成员；
	  - 读取消息/用户/频道信息；
	  - 查询语音状态和在线状态。

	核心概念：句柄（KookUser: 等）是插件内部的整数引用，随缓存
	有效性变化；ID 是 KOOK 的字符串身份。跨回调保存身份用 ID
	字符串，操作对象用句柄。
*/

#include <open.mp>
#include <kook-bridge>

#define GUILD_ID "替换为你的服务器ID"

// 三种查找方式：按 ID、按名字、从其他对象上取。
stock DemoFind()
{
	// 按 ID（最可靠，ID 唯一不变）
	new KookUser:user = KBR_FindUserByID("2811914443");

	// 按名字（可能重名，取第一个匹配）
	new KookChannel:channel = KBR_FindChannelByName("闲聊");

	// 从对象关系上取（不需要知道 ID）
	new KookGuild:guild = KBR_GetChannelGuild(channel);

	// 注意三种方式的缓存依赖完全不同：
	//   按 ID   —— 任何时候可用，句柄只是 ID 的封装。格式非法
	//              （非纯数字）返回 0；但格式合法而目标不存在时
	//              照样返回句柄，错误在实际操作时由
	//              KBR_OnActionFail 暴露。
	//   按名字  —— 真正扫描缓存，bot 就绪（KBR_OnReady）之前可能
	//              返回 KOOK_INVALID_*。
	//   关系获取 —— 依赖源对象已水合。
	#pragma unused user
	return guild;
}

// 遍历服务器成员，统计在线真人。
stock CountOnline()
{
	new KookGuild:guild = KBR_FindGuildByID(GUILD_ID);
	new count = KBR_GetGuildMemberCount(guild);
	new online = 0, bots = 0;

	for (new i = 0; i < count; i++)
	{
		new KookUser:member = KBR_GetGuildMember(guild, i);
		if (member == KOOK_INVALID_USER) continue;

		if (KBR_IsUserBot(member)) { bots++; continue; }
		if (KBR_IsUserOnline(member)) online++;
	}
	printf("[kook] 成员 %d，在线真人 %d，bot %d", count, online, bots);
	return online;
}

// 读取消息的各种信息。
stock InspectMessage(KookMessage:message)
{
	new content[256], type;

	KBR_GetMessageContent(message, content, sizeof content);

	// 作者和频道返回的是句柄，可直接用于后续操作
	new KookUser:author = KBR_GetMessageAuthorID(message);
	new KookChannel:channel = KBR_GetMessageChannelID(message);
	if (author == KBR_GetBotUser()) return;  // bot 自己的消息

	type = KBR_GetMessageType(message);

	// type 用常量判断，别写魔法数字：
	switch (type)
	{
		case KOOK_MSG_TEXT:      { /* 纯文本（bot 发的） */ }
		case KOOK_MSG_KMARKDOWN: { /* KMarkdown（用户手发的都是） */ }
		case KOOK_MSG_CARD:      { /* 卡片 */ }
		case KOOK_MSG_SYSTEM:    { /* 系统消息：进服、置顶等 */ }
	}

	// 引用链：拿到的是被引用消息的 ID 字符串（不是句柄），
	// 需要跨事件核对身份时用它。
	new quotedId[32];
	KBR_GetMessageQuotedID(message, quotedId, sizeof quotedId);
	if (quotedId[0])
	{
		printf("[kook] 这条消息引用了消息 %s", quotedId);
	}
	#pragma unused channel
}

// 语音状态查询：用户在哪个语音频道。
stock WhereIsUser(KookUser:user)
{
	new KookChannel:voice = KBR_GetUserVoiceChannel(user);
	if (voice == KOOK_INVALID_CHANNEL)
	{
		// 不在任何语音频道
		return false;
	}
	new name[64];
	KBR_GetChannelName(voice, name, sizeof name);
	printf("[kook] 用户在语音频道: %s", name);
	return true;
}
