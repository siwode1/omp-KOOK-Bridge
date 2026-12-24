/*
	案例 02 - 卡片消息

	你将学到：
	  - 用构建器做一张完整卡片（标题/文本/字段/按钮/备注/倒计时）；
	  - 多栏字段排版（Discord embed field 的等价物）；
	  - 构建器的"发送即销毁"语义；
	  - 用 KBR_CardBuild 导出 JSON 实现一张卡片发多个频道。

	要点：
	  - 按钮连续添加会自动打包，每 4 个一行；
	  - 字段区块（BeginFields/AddField）在遇到其他模块时自动结束；
	  - 发送成功后构建器自动销毁，不要再调 KBR_DestroyCardBuilder。
*/

#include <open.mp>
#include <kook-bridge>

#define GENERAL_CHANNEL "2762776084224867"  // 换成你的频道 ID

// 辅助：键值对字段，粗体标签在上、值在下。
stock KBR_CardAddFieldPair(KookCardBuilder:builder, const name[], const value[])
{
	new field[144];
	format(field, sizeof field, "**%s**\n%s", name, value);
	KBR_CardAddField(builder, field);
}

CMD:servercard(playerid, params[])
{
	new KookCardBuilder:builder = KBR_CreateCardBuilder();
	KBR_CardSetColor(builder, "#53783A");       // 自定义边框颜色（覆盖主题色）
	KBR_CardAddHeader(builder, "LSRP 服务器状态");

	// 三栏字段网格
	KBR_CardBeginFields(builder, 3);
	KBR_CardAddFieldPair(builder, "在线人数", "128/200");
	KBR_CardAddFieldPair(builder, "今日新进", "36 人");
	KBR_CardAddFieldPair(builder, "运行时间", "12 天");
	// 不需要显式结束——下面添加按钮自动关闭字段区块

	KBR_CardAddDivider(builder);

	// 连续按钮自动打包成一行（最多 4 个）
	KBR_CardAddButton(builder, "primary", "查看规则", "rules");
	KBR_CardAddButton(builder, "success", "绑定账号", "bind");
	KBR_CardAddButton(builder, "", "访问论坛", "https://example.com", true);  // link=true 跳转链接

	// 倒计时：参数是 unix 秒级时间戳（比如明天这时候）
	KBR_CardAddCountdown(builder, gettime() + 86400, "hour");

	// 备注行：底部小字，可混排小图
	KBR_CardAddContextText(builder, "数据每分钟刷新");

	new KookChannel:channel = KBR_FindChannelByID(GENERAL_CHANNEL);
	KBR_SendChannelCardBuilder(channel, builder);
	// 发送被接受后构建器已自动销毁，不要再用 builder，也不用 Destroy。
	return 1;
}

// 广播场景：同一张卡片发多个频道——导出 JSON 复用。
stock BroadcastCard(KookCardBuilder:builder, const channelIds[][24], count)
{
	new json[4096];
	KBR_CardBuild(builder, json, sizeof json);
	KBR_DestroyCardBuilder(builder);  // 手动销毁：没有用发送消费它

	if (!json[0]) return;  // build 失败（比如字段区块为空）

	for (new i = 0; i < count; i++)
	{
		new KookChannel:channel = KBR_FindChannelByID(channelIds[i]);
		if (channel != KOOK_INVALID_CHANNEL)
		{
			KBR_SendChannelCard(channel, json);
		}
	}
}

// 编辑器工作流：复杂排版在 KOOK 卡片编辑器里做好，存 ANSI 编码的
// json 文件到 scriptfiles，读取后直接发送。注意 dest 要够大，
// strcat 装满会静默截断导致 JSON 残缺。
stock bool:LoadCardFile(const path[], dest[], size = sizeof dest)
{
	new File:f = fopen(path, io_read);
	if (!f) return false;
	dest[0] = EOS;
	new line[512];
	while (fread(f, line, sizeof line))
	{
		strcat(dest, line, size);
	}
	fclose(f);
	if (strlen(dest) >= size - 2)
	{
		printf("[kook] 警告: %s 可能被截断，缓冲区 %d 不够用", path, size);
		return false;
	}
	return true;
}
