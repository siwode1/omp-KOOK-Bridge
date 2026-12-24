/*
	案例 08 - 图片消息与文件上传

	你将学到：
	  - 一条龙发图片：上传+发送自动串联；
	  - 只拿 URL：卡片插图、kmarkdown 插图的自定义用法；
	  - 全局事件 KBR_OnImageUploaded：集中记录可复用的资源地址；
	  - kook-images/ 文件夹的组织方式和限制。

	准备工作：在服务器根目录（samp-server/openmp-server 旁）新建
	kook-images 文件夹，把图片放进去。支持 png/jpg/gif/webp/bmp
	和 mp4/mov，单文件上限 20MB；文件名不能含 ".."，无法跳出该目录。
*/

#include <open.mp>
#include <kook-bridge>

#define CHANNEL_ID "替换为你的频道ID"

// ---------------------------------------------------------------------------
// 1. 最简单的用法：一句话发图
// ---------------------------------------------------------------------------

stock SendSimpleImage()
{
	new KookChannel:channel = KBR_FindChannelByID(CHANNEL_ID);
	// 读取 kook-images/banner.png → 上传 → 发图片消息，全自动串联。
	// 文件 I/O 在后台线程，不会卡游戏主线程。
	KBR_SendChannelImage(channel, "banner.png");
}

// 私聊发图一模一样：
stock SendDirectImage(KookUser:user)
{
	KBR_SendDirectImage(user, "welcome.png");
}

// ---------------------------------------------------------------------------
// 2. 带完成回调：确认图片真的发出去了
// ---------------------------------------------------------------------------

stock SendImageConfirmed()
{
	new KookChannel:channel = KBR_FindChannelByID(CHANNEL_ID);
	KBR_SendChannelImage(channel, "banner.png", "OnImageSent");
}

forward OnImageSent(KookMessage:message);
public OnImageSent(KookMessage:message)
{
	if (message == KOOK_INVALID_MESSAGE)
	{
		// 失败原因看 KBR_OnActionFail——常见的是文件不存在、
		// 超过 20MB、或者 bot 没有发图权限
		print("图片发送失败");
		return 1;
	}
	print("图片已发出");
	return 1;
}

// ---------------------------------------------------------------------------
// 3. 只拿 URL：卡片里嵌自己上传的图
//
// KBR_UploadAsset 上传后不发送，回调给你 URL。
// 这个 URL 可以塞进卡片图片模块，或拼进 kmarkdown。
// ---------------------------------------------------------------------------

new KookChannel:g_CardChannel;

stock UploadCardImage()
{
	g_CardChannel = KBR_FindChannelByID(CHANNEL_ID);
	// 单频道场景频道句柄存全局变量即可；多频道并发上传时
	// 可以像案例 05 那样用 varargs 透传区分。
	KBR_UploadAsset("logo.png", "OnLogoUploaded");
}

forward OnLogoUploaded(const url[]);
public OnLogoUploaded(const url[])
{
	if (url[0] == EOS)
	{
		print("上传失败，看 KBR_OnActionFail");
		return 1;
	}

	// 用拿到的 URL 构建带图卡片
	new KookCardBuilder:card = KBR_CreateCardBuilder();
	KBR_CardAddHeader(card, "服务器banner");
	KBR_CardAddImage(card, url);
	KBR_CardAddText(card, "点击图片模块上方标题查看详情", false);
	KBR_SendChannelCardBuilder(g_CardChannel, card);
	return 1;
}

// kmarkdown 内联插图也是可以的：
//   new text[512];
//   format(text, sizeof text, "活动海报：![](%s)", url);
//   KBR_SendChannelMessage(channel, text);

// ---------------------------------------------------------------------------
// 4. 全局事件 KBR_OnImageUploaded：一次上传，到处复用
//
// 每一次上传成功（包括发图内部的上传环节）都会触发这个全局事件，
// 回调给你 文件名+URL。实战价值：同一张图的 URL 可以一直复用，
// 记下来就不必重复上传。
// ---------------------------------------------------------------------------

// 一个极简的 文件名→URL 缓存（真实脚本可以换成本地缓存系统或数据库）
new g_LogoUrl[256];

public KBR_OnImageUploaded(const filename[], const url[])
{
	if (!strcmp(filename, "logo.png"))
	{
		format(g_LogoUrl, sizeof g_LogoUrl, "%s", url);
		printf("logo.png 资源地址已就绪：%s", url);
	}
	return 1;
}

// 之后的任何时候想再用这张图：g_LogoUrl 非空就直接用，
// 不需要再调 KBR_UploadAsset。
stock SendLogoCardIfReady(KookChannel:channel)
{
	if (g_LogoUrl[0] == EOS) return; // 还没上传过/还没传完
	new KookCardBuilder:card = KBR_CreateCardBuilder();
	KBR_CardAddHeader(card, "欢迎");
	KBR_CardAddImage(card, g_LogoUrl);
	KBR_SendChannelCardBuilder(channel, card);
}

// 注意：这个事件在"第一个定义它的脚本"里触发（与其他 KBR_On* 一致），
// 失败不触发——上传失败走 KBR_OnActionFail（action 为 asset:create）。

// ---------------------------------------------------------------------------
// 5. 多图场景：图片组模块（最多 9 张方形图）
// ---------------------------------------------------------------------------

// 思路：多张图各自上传拿 URL 后，用 KBR_CardAddImageGroupImage 组九宫格。
// 上传是异步的，多张图需要计数等全部完成再构建——
// 用 varargs 透传一个计数器数组的索引或自行组织状态机。
// 多数场景一张大图足够，这里不展开。

// ---------------------------------------------------------------------------
// 常见失败排查（都会进 KBR_OnActionFail）
// ---------------------------------------------------------------------------
// "image file not found in kook-images/" —— 文件名打错或文件夹没建
// "image file exceeds 20MB cap"          —— 压缩后再传
// KOOK 侧 40000 类错误                    —— bot 权限或文件类型问题
