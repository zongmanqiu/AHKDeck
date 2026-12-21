// ui/MarkdownView.h - read-only rendered notes area (m257).
//
// Draws the closed Markdown subset from core/MarkdownLite with FLTK fonts and
// the deck's semantic colours. Scrolling is owned here, so callers only pass
// the manifest notes text.
#pragma once

#include "core/MarkdownLite.h"

#include <FL/Fl.H>
#include <FL/Fl_Group.H>

#include <string>
#include <vector>

class Fl_Scrollbar;

namespace ahkdeck
{
namespace ui
{

class MarkdownView : public Fl_Group
{
public:
	MarkdownView(int aX, int aY, int aW, int aH);
	void SetMarkdown(const std::string &aMarkdown);
	int ContentHeight() const { return mContentHeight; }
	int ScrollPosition() const { return mScroll; }
	void ScrollTo(int aPosition);

	void draw() override;
	int handle(int aEvent) override;
	void resize(int aX, int aY, int aW, int aH) override;

private:
	struct Piece
	{
		std::string text;
		int x = 0;
		int width = 0;
		int baseline = 0;
		int top = 0;
		int height = 0;
		Fl_Font font = 0;
		int size = 0;
		Fl_Color color = 0;
		bool code = false;
	};
	struct Bar
	{
		int x = 0;
		int top = 0;
		int height = 0;
	};
	struct Divider
	{
		int y = 0;
	};

	void Relayout();
	void UpdateScrollbar();
	static void OnScroll(Fl_Widget *aWidget, void *aData);

	Fl_Scrollbar *mBar = nullptr;
	std::vector<MarkdownBlock> mBlocks;
	std::vector<Piece> mPieces;
	std::vector<Bar> mBars;
	std::vector<Divider> mDividers;
	int mContentHeight = 0;
	int mScroll = 0;
};

} // namespace ui
} // namespace ahkdeck
