/*
	案例 05 - 服务器与语音管理

	你将学到：
	  - 踢出/封禁/解封成员；
	  - 修改成员昵称（包括 bot 自己）；
	  - 语音禁言与解除（KOOK 只有语音禁言，没有文字禁言）；
	  - 移动/踢出语音频道；
	  - 黑名单/禁言名单查询：拉取 → 回调 → 迭代三段式，varargs 透传实战。

	注意：所有管理操作都是异步的，返回值 1 只表示"已提交"，
	真正失败会进 KBR_OnActionFail。
*/

#include <open.mp>
#include <kook-bridge>

#define GUILD_ID "替换为你的服务器ID"

// 按 KOOK ID 封禁并清空其 1 天内消息。
stock BanById(const userId[], const reason[])
{
	new KookGuild:guild = KBR_FindGuildByID(GUILD_ID);
	new KookUser:user = KBR_FindUserByID(userId);
	if (guild == KOOK_INVALID_GUILD || user == KOOK_INVALID_USER) return false;

	// deleteMessageDays: 0-7，删除该用户最近几天的消息
	KBR_BanGuildMember(guild, user, reason, 1);
	return true;
}

stock UnbanById(const userId[])
{
	new KookGuild:guild = KBR_FindGuildByID(GUILD_ID);
	new KookUser:user = KBR_FindUserByID(userId);
	if (user == KOOK_INVALID_USER) return false;
	KBR_UnbanGuildMember(guild, user);
	return true;
}

// 语音闭麦（能听到别人但说不了话）。type 用 KOOK_MUTE_MIC / KOOK_MUTE_HEADPHONE。
stock MuteVoice(KookUser:user)
{
	new KookGuild:guild = KBR_FindGuildByID(GUILD_ID);
	KBR_MuteGuildMember(guild, user, KOOK_MUTE_MIC);
}

// 解除时 type 必须和禁言时一致。
stock UnmuteVoice(KookUser:user)
{
	new KookGuild:guild = KBR_FindGuildByID(GUILD_ID);
	KBR_UnmuteGuildMember(guild, user, KOOK_MUTE_MIC);
}

// 把用户拉进指定语音频道——前提是该用户当前已在某个语音频道里，
// 否则操作会失败（不在语音里的人无法被"移动"）。
stock PullToVoice(KookUser:user, const targetChannelId[])
{
	new KookChannel:target = KBR_FindChannelByID(targetChannelId);
	if (target == KOOK_INVALID_CHANNEL) return;
	KBR_MoveUserToVoiceChannel(target, user);
}

// 把用户踢出语音（断开连接，但仍留在服务器）。
// 与闭麦不同：这是真正的断开。
stock KickFromVoice(KookUser:user)
{
	new KookChannel:current = KBR_GetUserVoiceChannel(user);
	if (current != KOOK_INVALID_CHANNEL)  // 不在语音里就不用踢
	{
		KBR_KickUserFromVoiceChannel(current, user);
	}
}

// 修改 bot 在某个服务器里的显示昵称（全局用户名没有 API，
// 但每个服务器内的昵称可以随意改）。
stock SetBotNickname(const nickname[])
{
	new KookGuild:guild = KBR_FindGuildByID(GUILD_ID);
	KBR_SetGuildMemberNickname(guild, KBR_GetBotUser(), nickname);
}

// ---------------------------------------------------------------------------
// 名单查询：拉取 → 回调 → 迭代 三段式
//
// 名单类接口是异步 REST，不能同步拿到结果：
//   1. KBR_FetchBlacklist/KBR_FetchMuteList 把名单拉进本地快照；
//   2. 完成回调第一个参数是条目数量；
//   3. 在回调里用同步迭代函数逐条读取。
// 快照不会自动更新——需要新鲜数据就重新 Fetch。
// ---------------------------------------------------------------------------

// 注意 varargs 透传的实战用法：回调第一个参数只有数量，
// 没法区分查的是哪个服务器——用 "d" 格式把 guild 句柄透传进去。
stock SyncBlacklist(KookGuild:guild)
{
	KBR_FetchBlacklist(guild, "OnBlacklistReady", "d", _:guild);
}

forward OnBlacklistReady(count, KookGuild:guild);
public OnBlacklistReady(count, KookGuild:guild)
{
	printf("黑名单共 %d 人", count);
	new KookUser:user, reason[128], name[64];
	for (new i = 0; i < count; i++)
	{
		user = KBR_GetBlacklistUser(guild, i);
		KBR_GetBlacklistRemark(guild, i, reason);
		// Fetch 时完整用户对象已顺带进缓存，所以这里能直接读名字
		KBR_GetUserName(user, name);
		printf("  [%d] %s — %s", i, name, reason);

		// 实战：这里就是把 KOOK 黑名单同步进游戏封禁系统的位置——
		// 取出 KOOK ID 字符串，调你自己的游戏封禁逻辑：
		// new id[32]; KBR_GetUserID(user, id); BanPlayerByKookId(id);
	}
	return 1;
}

stock AuditMuteList(KookGuild:guild)
{
	KBR_FetchMuteList(guild, "OnMuteListReady", "d", _:guild);
}

forward OnMuteListReady(count, KookGuild:guild);
public OnMuteListReady(count, KookGuild:guild)
{
	new micCount = KBR_GetMutedUserCount(guild, KOOK_MUTE_MIC);
	new headsetCount = KBR_GetMutedUserCount(guild, KOOK_MUTE_HEADPHONE);
	printf("禁言名单：%d 人被闭麦，%d 人被闭耳机（共 %d 条）", micCount, headsetCount, count);
	return 1;
}
