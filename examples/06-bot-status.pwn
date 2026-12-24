/*
	案例 06 - bot 状态展示

	你将学到：
	  - 设置"正在玩"游戏状态；
	  - 设置"正在听"音乐状态；
	  - 用定时器把服务器人数做成动态状态。

	要点：
	  - 游戏状态首次使用会自动创建游戏记录（每天限 5 个），
	    之后同名复用，尽量固定几个名字轮换，别每次用新名字；
	  - 音乐状态无需创建任何东西，歌手+歌名直接生效；
	  - 两种状态互不影响，可以同时显示。
*/

#include <open.mp>
#include <kook-bridge>

public KBR_OnReady()
{
	// 资料卡显示"正在玩 San Andreas Multiplayer"
	KBR_SetBotGameStatus("San Andreas Multiplayer");

	// 同时显示"正在听 山水之间 - 许嵩"（网易云来源）
	KBR_SetBotMusicStatus("许嵩", "山水之间");

	// 每 5 分钟把在线人数刷进游戏状态。
	// 注意游戏名固定——人数放进昵称或者其他地方更合适，
	// 这里只是演示轮换：固定名重复使用不会消耗创建额度。
	SetTimer("UpdateBotStatus", 5 * 60 * 1000, true);
	return 1;
}

forward UpdateBotStatus();
public UpdateBotStatus()
{
	// 音乐状态可以随便换——没有创建限制，适合做动态展示。
	new players = 0;
	#if defined foreach
		foreach (new i : Player) players++;
	#else
		for (new i = 0; i < MAX_PLAYERS; i++) if (IsPlayerConnected(i)) players++;
	#endif

	// 选一个固定的"节目单"轮换，避免频繁无意义调用
	static const playlist[][] = {
		{ "许嵩", "山水之间" },
		{ "周杰伦", "晴天" },
		{ "陈奕迅", "十年" }
	};
	static index;
	index = (index + 1) % sizeof playlist;
	KBR_SetBotMusicStatus(playlist[index][0], playlist[index][1]);

	printf("[kook] 状态已刷新（在线 %d 人）", players);
	return 1;
}

// 清除状态
CMD:clearstatus(playerid, params[])
{
	KBR_ClearBotGameStatus();   // 清除"正在玩"
	KBR_ClearBotMusicStatus();  // 清除"正在听"
	return 1;
}
