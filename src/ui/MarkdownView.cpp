// ui/MarkdownView.cpp - see ui/MarkdownView.h.
#include "ui/MarkdownView.h"

#include "ui/Theme.h"

#include <FL/Fl.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace ahkdeck
{
namespace ui
{
namespace
{

constexpr int kPadX = 12;
constexpr int kPadTop = 8;
constexpr int kPadBottom = 10;
constexpr int kScrollbarW = 10;
constexpr int kScrollReserve = 16;
constexpr int kScrollStep = 48;

class FlatMarkdownScrollbar : public Fl_Scrollbar
{
public:
	FlatMarkdownScrollbar(int aX, int aY, int aW, int aH)
		: Fl_Scrollbar(aX, aY, aW, aH)
	{
		type(FL_VERT_SLIDER);
		box(FL_FLAT_BOX);
		const ThemeColors &colors = DeckColors();
		color(colors.background1);
		selection_color(colors.background2);
		linesize(kScrollStep);
	}

	void draw() override { DeckDrawScrollbar(this, false); }
};

int HeadingSize(int aLevel)
{
	if (aLevel <= 1)
		return 22;
	if (aLevel == 2)
		return 20;
	if (aLevel == 3)
		return 18;
	return TextSize();
}

int Utf8Length(unsigned char aLead)
{
	if (aLead < 0x80)
		return 1;
	if (aLead < 0xE0)
		return 2;
	if (aLead < 0xF0)
		return 3;
	return 4;
}

int MeasureText(Fl_Font aFont, int aSize, const std::string &aText)
{
	fl_font(aFont, aSize);
	return (int)std::ceil(fl_width(aText.c_str()));
}

struct Token
{
	std::string text;
	int width = 0;
	Fl_Font font = FL_HELVETICA;
	int size = 16;
	Fl_Color color = 0;
	bool code = false;
	bool space = false;
};

} // namespace

MarkdownView::MarkdownView(int aX, int aY, int aW, int aH)
	: Fl_Group(aX, aY, aW, aH)
{
	box(FL_BORDER_BOX);
	color(DeckColors().background1);
	mBar = new FlatMarkdownScrollbar(aX + aW - kScrollbarW - 1, aY + 1, kScrollbarW, aH - 2);
	mBar->callback(MarkdownView::OnScroll, this);
	mBar->hide();
	end();
}

void MarkdownView::SetMarkdown(const std::string &aMarkdown)
{
	mBlocks = ParseMarkdownLite(aMarkdown);
	mScroll = 0;
	Relayout();
	redraw();
}

void MarkdownView::ScrollTo(int aPosition)
{
	mScroll = std::max(0, std::min(aPosition, std::max(0, mContentHeight - h())));
	UpdateScrollbar();
	redraw();
}

void MarkdownView::OnScroll(Fl_Widget *, void *aData)
{
	auto *self = static_cast<MarkdownView *>(aData);
	self->mScroll = std::max(0, std::min((int)self->mBar->value(),
		std::max(0, self->mContentHeight - self->h())));
	self->redraw();
}

void MarkdownView::UpdateScrollbar()
{
	if (!mBar)
		return;
	const int maxScroll = std::max(0, mContentHeight - h());
	mScroll = std::max(0, std::min(mScroll, maxScroll));
	mBar->linesize(kScrollStep);
	const bool needed = mContentHeight > h();
	mBar->resize(x() + w() - kScrollbarW - 1, y() + 1, kScrollbarW, h() - 2);
	mBar->value(mScroll, std::max(1, h()), 0, std::max(mContentHeight, h()));
	mBar->redraw();
	if (needed)
		mBar->show();
	else
		mBar->hide();
}

void MarkdownView::resize(int aX, int aY, int aW, int aH)
{
	Fl_Group::resize(aX, aY, aW, aH);
	Relayout();
}

void MarkdownView::Relayout()
{
	mPieces.clear();
	mBars.clear();
	mDividers.clear();
	const ThemeColors &colors = DeckColors();
	const int maxRight = std::max(kPadX + 80, w() - kPadX - kScrollReserve);
	int y = kPadTop;
	const int contentTop = kPadTop;

	const auto pushLine = [&](std::vector<Token> &aLine, int aStartX, int aLineGap, bool aQuote) {
		while (!aLine.empty() && aLine.back().space)
			aLine.pop_back();
		if (aLine.empty())
			return;
		int maxAscent = 0;
		int maxHeight = 0;
		for (const Token &token : aLine)
		{
			fl_font(token.font, token.size);
			const int height = fl_height();
			const int ascent = height - fl_descent();
			maxAscent = std::max(maxAscent, ascent);
			maxHeight = std::max(maxHeight, height);
		}
		const int baseline = y + maxAscent;
		int pen = aStartX;
		for (const Token &token : aLine)
		{
			Piece piece;
			piece.text = token.text;
			piece.x = pen;
			piece.width = token.width;
			piece.baseline = baseline;
			piece.top = y;
			piece.height = maxHeight;
			piece.font = token.font;
			piece.size = token.size;
			piece.color = token.color;
			piece.code = token.code;
			mPieces.push_back(std::move(piece));
			pen += token.width;
		}
		if (aQuote)
			mBars.push_back({ kPadX + 4, y + 2, std::max(1, maxHeight - 4) });
		y += maxHeight + aLineGap;
	};

	for (const MarkdownBlock &block : mBlocks)
	{
		if (block.kind == MarkdownBlockKind::Divider)
		{
			if (y > contentTop)
				y += 6;
			mDividers.push_back({ y });
			y += 1 + 8;
			continue;
		}
		const bool heading = block.kind == MarkdownBlockKind::Heading;
		const bool bullet = block.hanging > 0;
		if (y > contentTop)
			y += heading ? 10 : (bullet ? 4 : (block.quote ? 6 : 6));
		const int headingSize = heading ? HeadingSize(block.level) : TextSize();
		const int lineGap = heading ? 2 : 3;
		const int firstX = kPadX + block.indent;
		const int nextX = kPadX + block.indent + (bullet ? block.hanging : 0);
		bool firstLine = true;
		int lineWidth = 0;
		std::vector<Token> line;

		const auto lineX = [&]() { return firstLine ? firstX : nextX; };
		const auto finish = [&]() {
			pushLine(line, lineX(), lineGap, block.quote);
			line.clear();
			lineWidth = 0;
			firstLine = false;
		};
		const auto pushHard = [&](const Token &aSource) {
			size_t at = 0;
			while (at < aSource.text.size())
			{
				const int step = std::min(Utf8Length((unsigned char)aSource.text[at]),
					(int)(aSource.text.size() - at));
				Token part = aSource;
				part.text = aSource.text.substr(at, (size_t)step);
				part.width = MeasureText(part.font, part.size, part.text);
				part.space = false;
				const int available = maxRight - lineX();
				if (!line.empty() && lineWidth + part.width > available)
					finish();
				line.push_back(std::move(part));
				lineWidth += line.back().width;
				at += (size_t)step;
			}
		};
		const auto pushToken = [&](const Token &aToken) {
			if (aToken.space && line.empty())
				return;
			if (!line.empty() && lineWidth + aToken.width > maxRight - lineX())
				finish();
			if (aToken.space)
			{
				// Whitespace that caused the wrap belongs to the finished line,
				// not to the left edge of the next one.
				if (line.empty())
					return;
				line.push_back(aToken);
				lineWidth += aToken.width;
				return;
			}
			if (aToken.width > maxRight - lineX())
			{
				pushHard(aToken);
				return;
			}
			line.push_back(aToken);
			lineWidth += aToken.width;
		};

		for (const MarkdownRun &run : block.runs)
		{
			const bool code = run.kind == MarkdownRunKind::Code
				|| run.kind == MarkdownRunKind::BoldCode;
			const bool bold = heading || run.kind == MarkdownRunKind::Bold
				|| run.kind == MarkdownRunKind::BoldCode;
			const Fl_Font font = code ? (bold ? FL_COURIER_BOLD : FL_COURIER)
				: (bold ? FL_HELVETICA_BOLD : FL_HELVETICA);
			const Fl_Color color = (block.quote && !code) ? colors.text2 : colors.text1;
			size_t at = 0;
			while (at < run.text.size())
			{
				const unsigned char lead = (unsigned char)run.text[at];
				Token token;
				token.font = font;
				token.size = headingSize;
				token.color = color;
				token.code = code;
				if (lead < 0x80 && (lead == ' ' || lead == '\t'))
				{
					size_t end = at + 1;
					while (end < run.text.size()
						&& (run.text[end] == ' ' || run.text[end] == '\t'))
						++end;
					token.text = run.text.substr(at, end - at);
					token.space = true;
					at = end;
				}
				else if (lead < 0x80)
				{
					size_t end = at + 1;
					while (end < run.text.size())
					{
						const unsigned char next = (unsigned char)run.text[end];
						if (next >= 0x80 || next == ' ' || next == '\t')
							break;
						++end;
					}
					token.text = run.text.substr(at, end - at);
					at = end;
				}
				else
				{
					const int step = std::min(Utf8Length(lead), (int)(run.text.size() - at));
					token.text = run.text.substr(at, (size_t)step);
					at += (size_t)step;
				}
				token.width = MeasureText(token.font, token.size, token.text);
				pushToken(token);
			}
		}
		if (!line.empty() || firstLine)
			finish();
	}
	mContentHeight = y + kPadBottom;
	UpdateScrollbar();
}

void MarkdownView::draw()
{
	const ThemeColors &colors = DeckColors();
	draw_box();
	fl_push_clip(x() + 1, y() + 1, w() - 2, h() - 2);
	fl_color(colors.background1);
	fl_rectf(x() + 1, y() + 1, w() - 2, h() - 2);
	const int offsetY = y() - mScroll;
	for (const Divider &divider : mDividers)
	{
		fl_color(ThemeBorderLine());
		fl_rectf(x() + kPadX, offsetY + divider.y, std::max(1, w() - 2 * kPadX - kScrollReserve), 1);
	}
	for (const Bar &bar : mBars)
	{
		fl_color(colors.background3);
		fl_rectf(x() + bar.x, offsetY + bar.top, 2, bar.height);
	}
	// All code backdrops first, all glyphs second. A backdrop extends 2px into
	// the gap on both sides; painting it after the preceding word would erase
	// the right edge of that glyph.
	for (const Piece &piece : mPieces)
	{
		if (!piece.code)
			continue;
		fl_color(colors.background2);
		fl_rectf(x() + piece.x - 2, offsetY + piece.top + 2, piece.width + 4,
			std::max(1, piece.height - 4));
	}
	for (const Piece &piece : mPieces)
	{
		fl_font(piece.font, piece.size);
		fl_color(piece.color);
		fl_draw(piece.text.c_str(), x() + piece.x, offsetY + piece.baseline);
	}
	fl_pop_clip();
	if (mBar && mBar->visible())
		draw_child(*mBar);
}

int MarkdownView::handle(int aEvent)
{
	if (aEvent == FL_MOUSEWHEEL)
	{
		const int dy = Fl::event_dy();
		if (dy != 0)
		{
			ScrollTo(mScroll + dy * kScrollStep);
			return 1;
		}
	}
	if (mBar && mBar->visible())
	{
		const int ex = Fl::event_x();
		const int ey = Fl::event_y();
		if (ex >= mBar->x() && ex < mBar->x() + mBar->w()
			&& ey >= mBar->y() && ey < mBar->y() + mBar->h())
		{
			if (aEvent == FL_PUSH || aEvent == FL_DRAG || aEvent == FL_RELEASE
				|| aEvent == FL_ENTER || aEvent == FL_LEAVE || aEvent == FL_MOVE)
				return Fl_Group::handle(aEvent);
		}
	}
	if (aEvent == FL_FOCUS)
		return 1; // this view owns the keyboard, not its scrollbar child
	if (aEvent == FL_PUSH)
	{
		take_focus();
		return 1;
	}
	if (aEvent == FL_KEYDOWN || aEvent == FL_SHORTCUT)
	{
		const int key = Fl::event_key();
		int target = mScroll;
		switch (key)
		{
		case FL_Up: target -= 36; break;
		case FL_Down: target += 36; break;
		case FL_Page_Up: target -= std::max(36, h() - 36); break;
		case FL_Page_Down: target += std::max(36, h() - 36); break;
		case FL_Home: target = 0; break;
		case FL_End: target = std::max(0, mContentHeight - h()); break;
		default: return Fl_Group::handle(aEvent);
		}
		ScrollTo(target);
		return 1;
	}
	return Fl_Group::handle(aEvent);
}

} // namespace ui
} // namespace ahkdeck
