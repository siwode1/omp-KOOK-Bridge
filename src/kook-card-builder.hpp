/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-json.hpp"
#include <string>

// Deep card builder: Pawn scripts describe content in reading order and the
// builder handles KOOK's structural rules - module allocation, action-group
// packing (max 4 buttons per group), size limits and serialization.
// v0.1 builds a single card per message (KOOK allows up to 5).

class KookCardBuilder
{
public:
	void setTheme(const std::string& theme); // primary success danger warning info secondary none invisible
	void setColor(const std::string& hex);   // "#rrggbb", overrides theme color
	void setSize(const std::string& size);   // "sm" or "lg"

	bool addHeader(const std::string& text);                  // max 100 chars
	bool addText(const std::string& text, bool kmarkdown);    // plain 2000 / kmd 5000 chars
	bool addImage(const std::string& src);                    // container module, uncropped full-width
	bool addButton(const std::string& theme, const std::string& text, const std::string& value, bool link);
	// Section with accessory, the voting-card layout: text with a button
	// attached on the right, or an image on either side.  Docs: a button
	// accessory can never sit on the left.
	bool addTextButton(const std::string& text, bool kmarkdown, const std::string& btnTheme, const std::string& btnText, const std::string& value, bool link);
	bool addTextImage(const std::string& text, bool kmarkdown, const std::string& src, bool circle, bool left);
	bool addDivider();

	// Context module (footnote line): consecutive text/image calls pack into
	// one context module, up to 10 elements.
	bool addContextText(const std::string& text, bool kmarkdown);
	bool addContextImage(const std::string& src, bool circle);

	// Image-group module: consecutive calls pack into one group, up to 9
	// square-cropped images.
	bool addImageGroupImage(const std::string& src);

	bool addCountdown(long long endTimeMs, const std::string& mode, long long startTimeMs); // day|hour|second
	bool addInvite(const std::string& code);

	// Multi-column paragraph section (closest KOOK equivalent of embed
	// fields): beginFields starts a section whose text is a paragraph struct,
	// addField appends columns; the block closes when any other module is
	// added. cols 1-3, max 50 fields.
	bool beginFields(int cols);
	bool addField(const std::string& text, bool kmarkdown);

	// Attach an accessory to the currently open fields block.  KOOK allows
	// accessories on any section including paragraphs; the incremental
	// beginFields/addField API just has no natural parameter slot for one,
	// so it is attached explicitly while the block is open.  Button
	// accessories can never sit on the left (docs), images may.
	bool attachFieldsButton(const std::string& theme, const std::string& text, const std::string& value, bool link);
	bool attachFieldsImage(const std::string& src, bool circle, bool left);

	// Serialized card array, ready for message content with type 10.
	// Empty when validation failed; check lastError().  Content errors
	// (bad arguments, capacity overflow) are sticky - the script ignored a
	// failure return and the card would be incomplete.  Build-time state
	// checks (no modules yet, unfinished fields block) are recomputed on
	// every call instead: they describe the present, not a mistake.
	std::string build() const;
	const std::string& lastError() const { return error_.empty() ? buildError_ : error_; }
	int moduleCount() const { return modules_; }

	static constexpr int MAX_MODULES = 50;
	static constexpr int MAX_BUTTONS_PER_GROUP = 4;
	static constexpr int MAX_CONTEXT_ELEMENTS = 10;
	static constexpr int MAX_GROUP_IMAGES = 9;
	static constexpr int MAX_FIELDS = 50;

private:
	enum class OpenModule { None, ActionGroup, Context, ImageGroup, Fields };

	std::string theme_ = "primary";
	std::string color_;
	std::string size_ = "lg";
	mutable std::string error_;
	mutable std::string buildError_; // non-sticky outcome of the latest build()
	int modules_ = 0;

	KOOKJson modulesJson_ = KOOKJson::array();
	OpenModule open_ = OpenModule::None; // module still accepting packed elements
	int openIndex_ = -1;                 // index of that module in modulesJson_
	int openCount_ = 0;                  // elements packed so far

	bool fail(const std::string& error) const;
	bool checkText(const std::string& text, bool kmarkdown) const; // shared 2000/5000 validation
	bool roomForModule();
	void closeOpen() { open_ = OpenModule::None; openIndex_ = -1; openCount_ = 0; }
	// Opens a new packable module (or reuses the open one when it has the same
	// kind and room left). Returns the element capacity remaining, 0 on failure.
	int openPacked(OpenModule kind, const char* type, int capacity);
};
