/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

// Unit tests for KookCardBuilder.  No framework: CHECK records failures and
// main() returns nonzero when any fired, which is all ctest needs.
// NOTE: json values are copied out of build() results rather than bound by
// reference - the parse result is a temporary and references into it dangle.

#include "kook-card-builder.hpp"
#include <iostream>
#include <string>

static int failures = 0;

#define CHECK(cond) \
	do { \
		if (!(cond)) { \
			++failures; \
			std::cout << "FAIL line " << __LINE__ << ": " << #cond << "\n"; \
		} \
	} while (0)

// Parses build() output; asserts validity so test bodies can assume success.
static KOOKJson built(KookCardBuilder& b)
{
	const std::string out = b.build();
	if (out.empty())
	{
		std::cout << "FAIL: build() empty, lastError=" << b.lastError() << "\n";
		++failures;
		return KOOKJson::array();
	}
	return KOOKJson::parse(out);
}

static void testEnvelope()
{
	KookCardBuilder b;
	CHECK(b.build().empty()); // no modules yet

	b.addHeader("标题");
	KOOKJson arr = built(b);
	CHECK(arr.is_array() && arr.size() == 1);
	const KOOKJson card = arr[0];
	CHECK(card.value("type", "") == "card");
	CHECK(card.value("theme", "") == "primary"); // default
	CHECK(card.value("size", "") == "lg");       // default
	CHECK(card.find("color") == card.end());     // absent unless set
	CHECK(card["modules"].size() == 1);
}

static void testCardAttributes()
{
	KookCardBuilder b;
	b.setTheme("warning");
	b.setSize("sm");
	b.setColor("#ff6600");
	b.addDivider();
	const KOOKJson card = built(b)[0];
	CHECK(card.value("theme", "") == "warning");
	CHECK(card.value("size", "") == "sm");
	CHECK(card.value("color", "") == "#ff6600");

	// Unknown size falls back to lg rather than leaking through.
	KookCardBuilder b2;
	b2.setSize("huge");
	b2.addDivider();
	CHECK(built(b2)[0].value("size", "") == "lg");
}

static void testTextModules()
{
	KookCardBuilder b;
	CHECK(b.addText("纯文本", false));
	CHECK(b.addText("**粗体**", true));
	const KOOKJson mods = built(b)[0]["modules"];
	CHECK(mods.size() == 2);
	CHECK(mods[0].value("type", "") == "section");
	CHECK(mods[0]["text"].value("type", "") == "plain-text");
	CHECK(mods[0]["text"].value("content", "") == "纯文本");
	CHECK(mods[0].find("accessory") == mods[0].end());
	CHECK(mods[1]["text"].value("type", "") == "kmarkdown");

	// Validation: empty and over-long text rejected.
	KookCardBuilder b2;
	CHECK(!b2.addText("", false));
	CHECK(!b2.addText(std::string(2001, 'x'), false));
	CHECK(!b2.addText(std::string(5001, 'x'), true));
	CHECK(b2.addText(std::string(2000, 'x'), false));
}

static void testButtonPacking()
{
	KookCardBuilder b;
	for (int i = 0; i < 5; ++i)
		CHECK(b.addButton("", "按钮", "v" + std::to_string(i), false));
	const KOOKJson mods = built(b)[0]["modules"];
	// 5 buttons pack 4+1 into two action-groups.
	CHECK(mods.size() == 2);
	CHECK(mods[0].value("type", "") == "action-group");
	CHECK(mods[0]["elements"].size() == 4);
	CHECK(mods[1]["elements"].size() == 1);
	const KOOKJson btn = mods[0]["elements"][0];
	CHECK(btn.value("type", "") == "button");
	CHECK(btn.value("theme", "") == "primary"); // empty theme defaults
	CHECK(btn.value("click", "") == "return-val");
	CHECK(btn.value("value", "") == "v0");
	CHECK(btn["text"].value("content", "") == "按钮");

	// Link buttons skip the click event and need no value.
	KookCardBuilder b2;
	CHECK(b2.addButton("info", "主页", "https://example.com", true));
	const KOOKJson lbtn = built(b2)[0]["modules"][0]["elements"][0];
	CHECK(lbtn.value("click", "") == "link");
	CHECK(lbtn.value("theme", "") == "info");

	// Validation: return-val button requires a value; text required.
	KookCardBuilder b3;
	CHECK(!b3.addButton("", "x", "", false));
	CHECK(!b3.addButton("", "", "v", false));
}

static void testTextButtonAccessory()
{
	KookCardBuilder b;
	CHECK(b.addTextButton("**英雄联盟**", true, "primary", "+1", "vote_lol", false));
	const KOOKJson mods = built(b)[0]["modules"];
	CHECK(mods.size() == 1);
	const KOOKJson sec = mods[0];
	CHECK(sec.value("type", "") == "section");
	CHECK(sec.value("mode", "") == "right"); // buttons can never sit left
	CHECK(sec["text"].value("type", "") == "kmarkdown");
	CHECK(sec["text"].value("content", "") == "**英雄联盟**");
	const KOOKJson acc = sec["accessory"];
	CHECK(acc.value("type", "") == "button");
	CHECK(acc.value("theme", "") == "primary");
	CHECK(acc.value("value", "") == "vote_lol");
	CHECK(acc.value("click", "") == "return-val");
	CHECK(acc["text"].value("type", "") == "plain-text");
	CHECK(acc["text"].value("content", "") == "+1");

	// Link accessory button.
	KookCardBuilder b2;
	CHECK(b2.addTextButton("点右边", false, "", "打开", "https://example.com", true));
	const KOOKJson acc2 = built(b2)[0]["modules"][0]["accessory"];
	CHECK(acc2.value("click", "") == "link");
	CHECK(acc2.value("theme", "") == "primary"); // empty defaults

	// Validation.
	KookCardBuilder b3;
	CHECK(!b3.addTextButton("t", false, "", "", "v", false));   // empty button text
	CHECK(!b3.addTextButton("t", false, "", "b", "", false));   // return-val needs value
	CHECK(!b3.addTextButton("", false, "", "b", "v", false));   // empty section text

	// Accessory sections are standalone: they do not pack with neighbours.
	KookCardBuilder b4;
	CHECK(b4.addTextButton("甲", false, "", "b", "v1", false));
	CHECK(b4.addTextButton("乙", false, "", "b", "v2", false));
	CHECK(built(b4)[0]["modules"].size() == 2);
	// And they break an open context pack.
	KookCardBuilder b5;
	CHECK(b5.addContextText("备注", false));
	CHECK(b5.addTextButton("正文", false, "", "b", "v", false));
	CHECK(b5.addContextText("备注2", false));
	const KOOKJson m5 = built(b5)[0]["modules"];
	CHECK(m5.size() == 3);
	CHECK(m5[0].value("type", "") == "context");
	CHECK(m5[1].value("type", "") == "section");
	CHECK(m5[2].value("type", "") == "context");
}

static void testTextImageAccessory()
{
	KookCardBuilder b;
	CHECK(b.addTextImage("说明文字", false, "https://img/icon.png", true, false));
	const KOOKJson sec = built(b)[0]["modules"][0];
	CHECK(sec.value("mode", "") == "right");
	const KOOKJson acc = sec["accessory"];
	CHECK(acc.value("type", "") == "image");
	CHECK(acc.value("src", "") == "https://img/icon.png");
	CHECK(acc.value("circle", false) == true);

	// Left placement + square.
	KookCardBuilder b2;
	CHECK(b2.addTextImage("t", true, "s", false, true));
	const KOOKJson sec2 = built(b2)[0]["modules"][0];
	CHECK(sec2.value("mode", "") == "left");
	CHECK(sec2["accessory"].value("circle", true) == false);

	// Validation: empty src rejected.
	KookCardBuilder b3;
	CHECK(!b3.addTextImage("t", false, "", true, false));
}

static void testContextPacking()
{
	KookCardBuilder b;
	CHECK(b.addContextImage("https://img/a.png", true));
	CHECK(b.addContextText("等12人参与", true));
	CHECK(b.addContextImage("https://img/b.png", false));
	const KOOKJson mods = built(b)[0]["modules"];
	CHECK(mods.size() == 1); // all packed into one context module
	CHECK(mods[0].value("type", "") == "context");
	CHECK(mods[0]["elements"].size() == 3);
	CHECK(mods[0]["elements"][0].value("type", "") == "image");
	CHECK(mods[0]["elements"][0].value("circle", false) == true);
	CHECK(mods[0]["elements"][1].value("type", "") == "kmarkdown");
	CHECK(mods[0]["elements"][1].value("content", "") == "等12人参与");

	// A non-context module breaks the pack.
	KookCardBuilder b2;
	CHECK(b2.addContextText("a", false));
	CHECK(b2.addDivider());
	CHECK(b2.addContextText("b", false));
	const KOOKJson m2 = built(b2)[0]["modules"];
	CHECK(m2.size() == 3);
	CHECK(m2[0]["elements"].size() == 1);
	CHECK(m2[2]["elements"].size() == 1);

	// Capacity: the 11th consecutive element spills into a second module.
	KookCardBuilder b3;
	for (int i = 0; i < 11; ++i)
		CHECK(b3.addContextText("x", false));
	const KOOKJson m3 = built(b3)[0]["modules"];
	CHECK(m3.size() == 2);
	CHECK(m3[0]["elements"].size() == 10);
	CHECK(m3[1]["elements"].size() == 1);
}

static void testImageGroupPacking()
{
	KookCardBuilder b;
	for (int i = 0; i < 10; ++i)
		CHECK(b.addImageGroupImage("https://img/" + std::to_string(i) + ".png"));
	const KOOKJson mods = built(b)[0]["modules"];
	CHECK(mods.size() == 2); // 9 + 1
	CHECK(mods[0].value("type", "") == "image-group");
	CHECK(mods[0]["elements"].size() == 9);
	CHECK(mods[1]["elements"].size() == 1);
	CHECK(mods[0]["elements"][0].value("src", "") == "https://img/0.png");
}

static void testFields()
{
	KookCardBuilder b;
	CHECK(b.beginFields(3));
	CHECK(b.addField("**在线**", true));
	CHECK(b.addField("42", false));
	const KOOKJson mods = built(b)[0]["modules"];
	CHECK(mods.size() == 1);
	const KOOKJson text = mods[0]["text"];
	CHECK(text.value("type", "") == "paragraph");
	CHECK(text.value("cols", 0) == 3);
	CHECK(text["fields"].size() == 2);
	CHECK(text["fields"][0].value("type", "") == "kmarkdown");

	// addField without beginFields fails.
	KookCardBuilder b2;
	CHECK(!b2.addField("x", false));

	// cols out of range rejected.
	KookCardBuilder b3;
	CHECK(!b3.beginFields(0));
	CHECK(!b3.beginFields(4));

	// An empty fields block invalidates the whole card at build time, but
	// the failure is not sticky: filling the block recovers the card.
	KookCardBuilder b4;
	CHECK(b4.beginFields(2));
	CHECK(b4.build().empty());
	CHECK(b4.lastError().find("fields") != std::string::npos);
	CHECK(b4.addField("补上", false));
	CHECK(!b4.build().empty());

	// Same for an early build() on an empty card: it must not poison later builds.
	KookCardBuilder b5;
	CHECK(b5.build().empty());
	CHECK(b5.addText("后来加的", false));
	CHECK(!b5.build().empty());
}

static void testFieldsAccessory()
{
	// Button attached to an open fields block.
	KookCardBuilder b;
	CHECK(b.beginFields(3));
	CHECK(b.addField("**在线**", true));
	CHECK(b.attachFieldsButton("primary", "加入游戏", "join", false));
	CHECK(b.addField("42", false)); // fields can still be appended afterwards
	const KOOKJson sec = built(b)[0]["modules"][0];
	CHECK(sec.value("mode", "") == "right"); // buttons can never sit left
	CHECK(sec["text"]["fields"].size() == 2);
	const KOOKJson acc = sec["accessory"];
	CHECK(acc.value("type", "") == "button");
	CHECK(acc.value("theme", "") == "primary");
	CHECK(acc.value("value", "") == "join");
	CHECK(acc.value("click", "") == "return-val");
	CHECK(acc["text"].value("content", "") == "加入游戏");

	// Image accessory, left placement.
	KookCardBuilder b2;
	CHECK(b2.beginFields(2));
	CHECK(b2.addField("一栏", false)); // an empty fields block is invalid even with an accessory
	CHECK(b2.attachFieldsImage("https://img/icon.png", false, true));
	const KOOKJson sec2 = built(b2)[0]["modules"][0];
	CHECK(sec2.value("mode", "") == "left");
	CHECK(sec2["accessory"].value("type", "") == "image");
	CHECK(sec2["accessory"].value("circle", true) == false);

	// No open fields block.
	KookCardBuilder b3;
	CHECK(!b3.attachFieldsButton("", "b", "v", false));
	CHECK(!b3.attachFieldsImage("src", true, false));
	// A plain text section does not count as an open fields block either.
	KookCardBuilder b4;
	CHECK(b4.addText("x", false));
	CHECK(!b4.attachFieldsButton("", "b", "v", false));

	// One accessory per section: the second attach is rejected.
	KookCardBuilder b5;
	CHECK(b5.beginFields(3));
	CHECK(b5.attachFieldsButton("", "b", "v", false));
	CHECK(!b5.attachFieldsButton("", "b2", "v2", false));
	CHECK(!b5.attachFieldsImage("src", true, false));

	// Validation mirrors the standalone accessory natives.
	KookCardBuilder b6;
	CHECK(b6.beginFields(3));
	CHECK(!b6.attachFieldsButton("", "", "v", false));   // empty button text
	CHECK(!b6.attachFieldsButton("", "b", "", false));   // return-val needs value
	CHECK(!b6.attachFieldsImage("", true, false));       // empty src

	// Link variant needs no value semantics and carries click=link.
	KookCardBuilder b7;
	CHECK(b7.beginFields(3));
	CHECK(b7.addField("一栏", false));
	CHECK(b7.attachFieldsButton("info", "主页", "https://example.com", true));
	const KOOKJson acc7 = built(b7)[0]["modules"][0]["accessory"];
	CHECK(acc7.value("click", "") == "link");
	CHECK(acc7.value("theme", "") == "info");
}

static void testMiscModules()
{
	// Content errors are sticky by design, so validation probes get their
	// own builder instances - a poisoned builder can never build again.
	KookCardBuilder b0;
	CHECK(!b0.addHeader(std::string(101, 'x'))); // too long

	KookCardBuilder b;
	CHECK(b.addHeader("h"));
	CHECK(b.addImage("https://img/full.png"));
	CHECK(b.addInvite("abc123"));
	CHECK(b.addCountdown(1700000000000LL, "day", 0));
	const KOOKJson mods = built(b)[0]["modules"];
	CHECK(mods[1].value("type", "") == "container");
	CHECK(mods[1]["elements"][0].value("src", "") == "https://img/full.png");
	CHECK(mods[2].value("type", "") == "invite");
	CHECK(mods[3].value("type", "") == "countdown");
	CHECK(mods[3].value("endTime", 0LL) == 1700000000000LL);
	// day/hour modes carry no startTime.
	CHECK(mods[3].find("startTime") == mods[3].end());

	// second mode auto-fills startTime.
	KookCardBuilder b2;
	CHECK(b2.addCountdown(1700000000000LL, "second", 0));
	const KOOKJson cd = built(b2)[0]["modules"][0];
	CHECK(cd.find("startTime") != cd.end());

	// Validation.
	KookCardBuilder b3;
	CHECK(!b3.addCountdown(0, "day", 0));        // non-positive endTime
	CHECK(!b3.addCountdown(100, "minute", 0));   // bad mode
	CHECK(!b3.addInvite(""));                    // empty code
	CHECK(!b3.addImage(""));                     // empty src
}

static void testModuleLimit()
{
	KookCardBuilder b;
	bool allOk = true;
	for (int i = 0; i < KookCardBuilder::MAX_MODULES; ++i)
		allOk = allOk && b.addDivider();
	CHECK(allOk);
	CHECK(!b.addDivider()); // 51st rejected
	CHECK(b.moduleCount() == KookCardBuilder::MAX_MODULES);
	// Error was recorded, so build() is empty even though content exists.
	CHECK(b.build().empty());
}

#define TRACE(fn) \
	do { std::cout << "run " #fn << std::endl; fn(); } while (0)

int main()
{
	try
	{
		TRACE(testEnvelope);
		TRACE(testCardAttributes);
		TRACE(testTextModules);
		TRACE(testButtonPacking);
		TRACE(testTextButtonAccessory);
		TRACE(testTextImageAccessory);
		TRACE(testContextPacking);
		TRACE(testImageGroupPacking);
		TRACE(testFields);
		TRACE(testFieldsAccessory);
		TRACE(testMiscModules);
		TRACE(testModuleLimit);
	}
	catch (const std::exception& e)
	{
		std::cout << "EXCEPTION: " << e.what() << std::endl;
		return 2;
	}

	if (failures == 0)
	{
		std::cout << "all card-builder tests passed\n";
		return 0;
	}
	std::cout << failures << " check(s) failed\n";
	return 1;
}
