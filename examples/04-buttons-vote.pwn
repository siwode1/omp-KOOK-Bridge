/*
	案例 04 - 按钮交互：投票

	你将学到：
	  - 用卡片按钮做交互（比文本指令体验更好）；
	  - KBR_OnButtonClick 回调的用法；
	  - value 参数如何携带业务数据；
	  - 两种投票布局：独立按钮行 vs 文字右侧附着按钮（官方投票卡经典布局）。

	原理：按钮的 value 是任意字符串，用户点击后原样回传。
	把业务数据编码进 value（比如 "vote:lol"），回调里拆开解析。
	按钮必须是回调型（link=false），点击才会触发事件。
*/

#include <open.mp>
#include <kook-bridge>

#define GENERAL_CHANNEL "2762776084224867"  // 换成你的频道 ID

new g_Votes[3];           // 三个选项的票数
new const g_Options[][] = { "英雄联盟", "Warframe", "CSGO" };

CMD:startvote(playerid, params[])
{
	g_Votes[0] = g_Votes[1] = g_Votes[2] = 0;

	new KookCardBuilder:builder = KBR_CreateCardBuilder();
	KBR_CardSetTheme(builder, "warning");
	KBR_CardAddHeader(builder, "今晚开黑玩什么？");
	KBR_CardAddText(builder, "点击下面按钮投票，实时统计。", true);
	// 三个按钮自动打包进一行（最多 4 个），value 编码了选项编号
	KBR_CardAddButton(builder, "primary", "英雄联盟", "vote:0");
	KBR_CardAddButton(builder, "primary", "Warframe", "vote:1");
	KBR_CardAddButton(builder, "primary", "CSGO", "vote:2");

	new KookChannel:channel = KBR_FindChannelByID(GENERAL_CHANNEL);
	KBR_SendChannelCardBuilder(channel, builder);
	return 1;
}

// 官方投票卡经典布局：每个选项一段文字，右侧附着 "+1" 按钮，
// 下面跟一行备注小字显示票数——比独立按钮行更紧凑好看。
CMD:startvote2(playerid, params[])
{
	g_Votes[0] = g_Votes[1] = g_Votes[2] = 0;

	new KookCardBuilder:builder = KBR_CreateCardBuilder();
	KBR_CardSetTheme(builder, "warning");
	KBR_CardAddHeader(builder, "今晚开黑玩什么？");
	KBR_CardAddDivider(builder);

	new desc[128], val[16];
	for (new i = 0; i < 3; i++)
	{
		// 文本段 + 右侧按钮：value 编码和上面独立按钮版完全一致，
		// 回调处理逻辑两种布局通用。
		format(desc, sizeof desc, "**%s**", g_Options[i]);
		format(val, sizeof val, "vote:%d", i);
		KBR_CardAddTextButton(builder, desc, true, "primary", "+1", val);

		format(desc, sizeof desc, "当前 %d 票", g_Votes[i]);
		KBR_CardAddContextText(builder, desc, true);
	}

	new KookChannel:channel = KBR_FindChannelByID(GENERAL_CHANNEL);
	KBR_SendChannelCardBuilder(channel, builder);
	return 1;
}

// 用户点击任何回调型按钮都会触发。message 是按钮所在卡片的消息句柄。
public KBR_OnButtonClick(KookMessage:message, KookUser:user, const value[])
{
	// 只处理 vote: 开头的 value，其他卡片按钮各走各的
	if (strncmp(value, "vote:", 5)) return 1;

	new option = strval(value[5]);
	if (option < 0 || option > 2) return 1;

	g_Votes[option]++;

	new name[64], reply[160];
	KBR_GetUserName(user, name, sizeof name);
	format(reply, sizeof reply, "%s 投给了 **%s**（当前 %d 票）", name, g_Options[option], g_Votes[option]);

	// 在按钮所在频道回复。频道句柄从消息上取，不用写死。
	new KookChannel:channel = KBR_GetMessageChannelID(message);
	KBR_SendChannelMessage(channel, reply);
	return 1;
}
