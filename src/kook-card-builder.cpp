/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-card-builder.hpp"
#include <chrono>

bool KookCardBuilder::fail(const std::string& error) const
{
	if (error_.empty()) error_ = error;
	return false;
}

bool KookCardBuilder::checkText(const std::string& text, bool kmarkdown) const
{
	const size_t limit = kmarkdown ? 5000 : 2000;
	if (text.empty() || text.size() > limit)
		return fail(kmarkdown ? "kmarkdown text must be 1-5000 chars" : "plain text must be 1-2000 chars");
	return true;
}

bool KookCardBuilder::roomForModule()
{
	if (modules_ >= MAX_MODULES) return fail("card message exceeds 50 modules");
	return true;
}

int KookCardBuilder::openPacked(OpenModule kind, const char* type, int capacity)
{
	if (open_ == kind && openCount_ < capacity)
		return capacity - openCount_;
	if (!roomForModule()) return 0;
	modulesJson_.push_back({ { "type", type }, { "elements", KOOKJson::array() } });
	open_ = kind;
	openIndex_ = static_cast<int>(modulesJson_.size()) - 1;
	openCount_ = 0;
	++modules_;
	return capacity;
}

void KookCardBuilder::setTheme(const std::string& theme) { theme_ = theme; }
void KookCardBuilder::setColor(const std::string& hex) { color_ = hex; }
void KookCardBuilder::setSize(const std::string& size) { size_ = size; }

bool KookCardBuilder::addHeader(const std::string& text)
{
	if (!roomForModule()) return false;
	if (text.empty() || text.size() > 100) return fail("header text must be 1-100 chars");
	closeOpen();
	modulesJson_.push_back({
		{ "type", "header" },
		{ "text", { { "type", "plain-text" }, { "content", text } } }
	});
	++modules_;
	return true;
}

bool KookCardBuilder::addText(const std::string& text, bool kmarkdown)
{
	if (!roomForModule()) return false;
	if (!checkText(text, kmarkdown)) return false;
	closeOpen();
	modulesJson_.push_back({
		{ "type", "section" },
		{ "text", { { "type", kmarkdown ? "kmarkdown" : "plain-text" }, { "content", text } } }
	});
	++modules_;
	return true;
}

bool KookCardBuilder::addImage(const std::string& src)
{
	if (!roomForModule()) return false;
	if (src.empty()) return fail("image src is empty");
	closeOpen();
	modulesJson_.push_back({
		{ "type", "container" },
		{ "elements", KOOKJson::array({ { { "type", "image" }, { "src", src } } }) }
	});
	++modules_;
	return true;
}

bool KookCardBuilder::addButton(const std::string& theme, const std::string& text, const std::string& value, bool link)
{
	if (text.empty()) return fail("button text is empty");
	if (!link && value.empty()) return fail("return-val button needs a value");

	// Pack consecutive buttons into one action-group, up to 4 per group.
	if (!openPacked(OpenModule::ActionGroup, "action-group", MAX_BUTTONS_PER_GROUP)) return false;
	KOOKJson button = {
		{ "type", "button" },
		{ "theme", theme.empty() ? "primary" : theme },
		{ "value", value },
		{ "click", link ? "link" : "return-val" },
		{ "text", { { "type", "plain-text" }, { "content", text } } }
	};
	modulesJson_[openIndex_]["elements"].push_back(button);
	++openCount_;
	return true;
}

bool KookCardBuilder::addTextButton(const std::string& text, bool kmarkdown,
	const std::string& btnTheme, const std::string& btnText, const std::string& value, bool link)
{
	if (!roomForModule()) return false;
	if (!checkText(text, kmarkdown)) return false;
	if (btnText.empty()) return fail("button text is empty");
	if (!link && value.empty()) return fail("return-val button needs a value");
	closeOpen();
	// Docs: a button accessory can never sit on the left, so mode is fixed.
	modulesJson_.push_back({
		{ "type", "section" },
		{ "mode", "right" },
		{ "text", { { "type", kmarkdown ? "kmarkdown" : "plain-text" }, { "content", text } } },
		{ "accessory", {
			{ "type", "button" },
			{ "theme", btnTheme.empty() ? "primary" : btnTheme },
			{ "value", value },
			{ "click", link ? "link" : "return-val" },
			{ "text", { { "type", "plain-text" }, { "content", btnText } } }
		} }
	});
	++modules_;
	return true;
}

bool KookCardBuilder::addTextImage(const std::string& text, bool kmarkdown,
	const std::string& src, bool circle, bool left)
{
	if (!roomForModule()) return false;
	if (!checkText(text, kmarkdown)) return false;
	if (src.empty()) return fail("image src is empty");
	closeOpen();
	modulesJson_.push_back({
		{ "type", "section" },
		{ "mode", left ? "left" : "right" },
		{ "text", { { "type", kmarkdown ? "kmarkdown" : "plain-text" }, { "content", text } } },
		{ "accessory", {
			{ "type", "image" },
			{ "src", src },
			{ "circle", circle }
		} }
	});
	++modules_;
	return true;
}

bool KookCardBuilder::addContextText(const std::string& text, bool kmarkdown)
{
	if (!checkText(text, kmarkdown)) return false;
	if (!openPacked(OpenModule::Context, "context", MAX_CONTEXT_ELEMENTS)) return false;
	modulesJson_[openIndex_]["elements"].push_back({
		{ "type", kmarkdown ? "kmarkdown" : "plain-text" },
		{ "content", text }
	});
	++openCount_;
	return true;
}

bool KookCardBuilder::addContextImage(const std::string& src, bool circle)
{
	if (src.empty()) return fail("image src is empty");
	if (!openPacked(OpenModule::Context, "context", MAX_CONTEXT_ELEMENTS)) return false;
	modulesJson_[openIndex_]["elements"].push_back({
		{ "type", "image" },
		{ "src", src },
		{ "circle", circle }
	});
	++openCount_;
	return true;
}

bool KookCardBuilder::addImageGroupImage(const std::string& src)
{
	if (src.empty()) return fail("image src is empty");
	if (!openPacked(OpenModule::ImageGroup, "image-group", MAX_GROUP_IMAGES)) return false;
	modulesJson_[openIndex_]["elements"].push_back({
		{ "type", "image" },
		{ "src", src }
	});
	++openCount_;
	return true;
}

bool KookCardBuilder::addCountdown(long long endTimeMs, const std::string& mode, long long startTimeMs)
{
	if (!roomForModule()) return false;
	if (endTimeMs <= 0) return fail("countdown endTime must be positive");
	std::string m = mode.empty() ? "day" : mode;
	if (m != "day" && m != "hour" && m != "second")
		return fail("countdown mode must be day, hour or second");
	closeOpen();
	KOOKJson module = {
		{ "type", "countdown" },
		{ "endTime", endTimeMs },
		{ "mode", m }
	};
	if (m == "second")
	{
		if (startTimeMs <= 0)
		{
			startTimeMs = std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::system_clock::now().time_since_epoch()).count();
		}
		module["startTime"] = startTimeMs;
	}
	modulesJson_.push_back(module);
	++modules_;
	return true;
}

bool KookCardBuilder::addInvite(const std::string& code)
{
	if (!roomForModule()) return false;
	if (code.empty()) return fail("invite code is empty");
	closeOpen();
	modulesJson_.push_back({
		{ "type", "invite" },
		{ "code", code }
	});
	++modules_;
	return true;
}

bool KookCardBuilder::beginFields(int cols)
{
	if (!roomForModule()) return false;
	if (cols < 1 || cols > 3) return fail("paragraph cols must be 1-3");
	closeOpen();
	modulesJson_.push_back({
		{ "type", "section" },
		{ "text", {
			{ "type", "paragraph" },
			{ "cols", cols },
			{ "fields", KOOKJson::array() }
		} }
	});
	open_ = OpenModule::Fields;
	openIndex_ = static_cast<int>(modulesJson_.size()) - 1;
	openCount_ = 0;
	++modules_;
	return true;
}

bool KookCardBuilder::addField(const std::string& text, bool kmarkdown)
{
	if (open_ != OpenModule::Fields)
		return fail("no open fields block, call beginFields first");
	if (openCount_ >= MAX_FIELDS) return fail("paragraph exceeds 50 fields");
	if (!checkText(text, kmarkdown)) return false;
	modulesJson_[openIndex_]["text"]["fields"].push_back({
		{ "type", kmarkdown ? "kmarkdown" : "plain-text" },
		{ "content", text }
	});
	++openCount_;
	return true;
}

bool KookCardBuilder::attachFieldsButton(const std::string& theme, const std::string& text, const std::string& value, bool link)
{
	if (open_ != OpenModule::Fields)
		return fail("no open fields block, call beginFields first");
	if (text.empty()) return fail("button text is empty");
	if (!link && value.empty()) return fail("return-val button needs a value");
	KOOKJson& section = modulesJson_[openIndex_];
	if (section.find("accessory") != section.end())
		return fail("section already has an accessory");
	// Docs: a button accessory can never sit on the left, so mode is fixed.
	section["mode"] = "right";
	section["accessory"] = {
		{ "type", "button" },
		{ "theme", theme.empty() ? "primary" : theme },
		{ "value", value },
		{ "click", link ? "link" : "return-val" },
		{ "text", { { "type", "plain-text" }, { "content", text } } }
	};
	return true;
}

bool KookCardBuilder::attachFieldsImage(const std::string& src, bool circle, bool left)
{
	if (open_ != OpenModule::Fields)
		return fail("no open fields block, call beginFields first");
	if (src.empty()) return fail("image src is empty");
	KOOKJson& section = modulesJson_[openIndex_];
	if (section.find("accessory") != section.end())
		return fail("section already has an accessory");
	section["mode"] = left ? "left" : "right";
	section["accessory"] = {
		{ "type", "image" },
		{ "src", src },
		{ "circle", circle }
	};
	return true;
}

bool KookCardBuilder::addDivider()
{
	if (!roomForModule()) return false;
	closeOpen();
	modulesJson_.push_back({ { "type", "divider" } });
	++modules_;
	return true;
}

std::string KookCardBuilder::build() const
{
	buildError_.clear();
	if (!error_.empty()) return std::string();
	if (modulesJson_.empty())
	{
		buildError_ = "card has no modules";
		return std::string();
	}
	// A fields block with no fields produces an invalid paragraph.
	for (const auto& m : modulesJson_)
	{
		if (m.value("type", std::string()) != "section") continue;
		const auto text = m.find("text");
		if (text == m.end() || text->value("type", std::string()) != "paragraph") continue;
		const auto fields = text->find("fields");
		if (fields == text->end() || fields->empty())
		{
			buildError_ = "fields block has no fields";
			return std::string();
		}
	}
	KOOKJson card = {
		{ "type", "card" },
		{ "theme", theme_ },
		{ "size", size_ == "sm" ? "sm" : "lg" },
		{ "modules", modulesJson_ }
	};
	if (!color_.empty()) card["color"] = color_;
	return KOOKJson::array({ card }).dump();
}
