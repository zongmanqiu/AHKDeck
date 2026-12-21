// core/MarkdownLite.cpp - see core/MarkdownLite.h.
#include "core/MarkdownLite.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace ahkdeck
{
namespace
{

constexpr int kBulletIndent = 8;
constexpr int kBulletLevel = 18;
constexpr int kBulletHang = 14;
constexpr int kQuoteIndent = 14;

struct CodeSpan
{
	size_t open = 0;
	size_t content = 0;
	size_t contentEnd = 0;
	size_t after = 0;
};

bool IsAsciiSpace(char aChar)
{
	return aChar == ' ' || aChar == '\t' || aChar == '\r' || aChar == '\n'
		|| aChar == '\f' || aChar == '\v';
}

std::string TrimLeft(const std::string &aText)
{
	size_t begin = 0;
	while (begin < aText.size() && IsAsciiSpace(aText[begin]))
		++begin;
	return aText.substr(begin);
}

std::string Trim(const std::string &aText)
{
	size_t begin = 0;
	size_t end = aText.size();
	while (begin < end && IsAsciiSpace(aText[begin]))
		++begin;
	while (end > begin && IsAsciiSpace(aText[end - 1]))
		--end;
	return aText.substr(begin, end - begin);
}

bool IsRule(const std::string &aTrimmed)
{
	if (aTrimmed.size() < 3)
		return false;
	const char first = aTrimmed[0];
	if (first != '-' && first != '*' && first != '_')
		return false;
	for (char c : aTrimmed)
		if (c != first)
			return false;
	return true;
}

bool ParseHeading(const std::string &aLine, int &aLevel, std::string &aRest)
{
	size_t hashes = 0;
	while (hashes < aLine.size() && aLine[hashes] == '#')
		++hashes;
	if (hashes < 1 || hashes > 6 || hashes >= aLine.size() || aLine[hashes] != ' ')
		return false;
	aLevel = (int)hashes;
	aRest = TrimLeft(aLine.substr(hashes + 1));
	return true;
}

bool ParseBullet(const std::string &aLine, int &aLevel, std::string &aBody)
{
	size_t spaces = 0;
	while (spaces < aLine.size() && aLine[spaces] == ' ')
		++spaces;
	if (spaces > 4 || spaces + 2 > aLine.size())
		return false;
	const char first = aLine[spaces];
	const char second = aLine[spaces + 1];
	if ((first != '-' && first != '*') || second != ' ')
		return false;
	aLevel = (int)(spaces / 2);
	aBody = TrimLeft(aLine.substr(spaces + 2));
	return true;
}

bool ParseQuote(const std::string &aLine, std::string &aRest)
{
	const std::string text = TrimLeft(aLine);
	if (text == ">")
	{
		aRest.clear();
		return true;
	}
	if (text.size() >= 2 && text[0] == '>' && text[1] == ' ')
	{
		aRest = TrimLeft(text.substr(2));
		return true;
	}
	return false;
}

size_t FindTickRun(const std::string &aText, size_t aFrom, size_t aCount)
{
	size_t i = aFrom;
	while (i < aText.size())
	{
		if (aText[i] != '`')
		{
			++i;
			continue;
		}
		size_t run = 0;
		while (i + run < aText.size() && aText[i + run] == '`')
			++run;
		if (run == aCount)
			return i;
		i += run;
	}
	return std::string::npos;
}

void JoinSoft(std::string &aAccum, const std::string &aNext)
{
	if (aNext.empty())
		return;
	if (aAccum.empty())
	{
		aAccum = aNext;
		return;
	}
	const bool prevCjk = (unsigned char)aAccum.back() >= 0x80;
	const bool nextCjk = (unsigned char)aNext.front() >= 0x80;
	if (prevCjk || nextCjk || aAccum.back() == ' ')
		aAccum += aNext;
	else
	{
		aAccum.push_back(' ');
		aAccum += aNext;
	}
}

} // namespace

std::vector<MarkdownRun> ParseMarkdownInline(const std::string &aText)
{
	std::vector<CodeSpan> code;
	size_t i = 0;
	while (i < aText.size())
	{
		if (aText[i] != '`')
		{
			++i;
			continue;
		}
		size_t ticks = 0;
		while (i + ticks < aText.size() && aText[i + ticks] == '`')
			++ticks;
		const size_t close = FindTickRun(aText, i + ticks, ticks);
		if (close != std::string::npos)
		{
			code.push_back({ i, i + ticks, close, close + ticks });
			i = close + ticks;
		}
		else
			i += ticks;
	}
	const auto inCode = [&code](size_t aPos) {
		for (const CodeSpan &span : code)
			if (aPos >= span.open && aPos < span.after)
				return true;
		return false;
	};

	std::vector<size_t> marks;
	size_t j = 0;
	while (j + 1 < aText.size())
	{
		if (aText[j] == '*' && aText[j + 1] == '*' && !inCode(j))
		{
			marks.push_back(j);
			j += 2;
		}
		else
			++j;
	}
	if (marks.size() % 2 == 1)
		marks.pop_back();
	const auto isMark = [&marks](size_t aPos) {
		return std::find(marks.begin(), marks.end(), aPos) != marks.end();
	};

	std::vector<MarkdownRun> runs;
	std::string current;
	bool bold = false;
	const auto flush = [&runs, &current, &bold]() {
		if (current.empty())
			return;
		runs.push_back({ bold ? MarkdownRunKind::Bold : MarkdownRunKind::Text,
			std::move(current) });
		current.clear();
	};
	i = 0;
	while (i < aText.size())
	{
		const auto span = std::find_if(code.begin(), code.end(),
			[&](const CodeSpan &aSpan) { return aSpan.open == i; });
		if (span != code.end())
		{
			flush();
			std::string content = aText.substr(span->content, span->contentEnd - span->content);
			if (content.size() >= 2 && content.front() == ' ' && content.back() == ' '
				&& content.find_first_not_of(' ') != std::string::npos)
				content = content.substr(1, content.size() - 2);
			runs.push_back({ bold ? MarkdownRunKind::BoldCode : MarkdownRunKind::Code,
				std::move(content) });
			i = span->after;
			continue;
		}
		if (aText[i] == '*' && i + 1 < aText.size() && aText[i + 1] == '*')
		{
			if (isMark(i))
			{
				flush();
				bold = !bold;
			}
			else
				current += "**";
			i += 2;
			continue;
		}
		current.push_back(aText[i++]);
	}
	flush();
	return runs;
}

std::vector<MarkdownBlock> ParseMarkdownLite(const std::string &aMarkdown)
{
	std::vector<MarkdownBlock> blocks;
	bool pending = false;
	int pendingIndent = 0;
	int pendingHanging = 0;
	bool pendingQuote = false;
	bool pendingBullet = false;
	std::string pendingText;
	const auto flush = [&]() {
		if (!pending)
			return;
		MarkdownBlock block;
		block.kind = MarkdownBlockKind::Paragraph;
		block.indent = pendingIndent;
		block.hanging = pendingHanging;
		block.quote = pendingQuote;
		if (pendingBullet)
			block.runs.push_back({ MarkdownRunKind::Text, "• " });
		std::vector<MarkdownRun> inlineRuns = ParseMarkdownInline(pendingText);
		block.runs.insert(block.runs.end(),
			std::make_move_iterator(inlineRuns.begin()),
			std::make_move_iterator(inlineRuns.end()));
		blocks.push_back(std::move(block));
		pending = false;
		pendingIndent = 0;
		pendingHanging = 0;
		pendingQuote = false;
		pendingBullet = false;
		pendingText.clear();
	};

	size_t start = 0;
	while (start <= aMarkdown.size())
	{
		const size_t newline = aMarkdown.find('\n', start);
		const size_t end = newline == std::string::npos ? aMarkdown.size() : newline;
		std::string line = aMarkdown.substr(start, end - start);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		start = newline == std::string::npos ? aMarkdown.size() + 1 : newline + 1;

		const std::string trimmed = Trim(line);
		if (trimmed.empty())
		{
			flush();
			continue;
		}
		if (IsRule(trimmed))
		{
			flush();
			MarkdownBlock block;
			block.kind = MarkdownBlockKind::Divider;
			blocks.push_back(std::move(block));
			continue;
		}
		int headingLevel = 0;
		std::string rest;
		if (ParseHeading(line, headingLevel, rest))
		{
			flush();
			MarkdownBlock block;
			block.kind = MarkdownBlockKind::Heading;
			block.level = headingLevel;
			block.runs = ParseMarkdownInline(rest);
			blocks.push_back(std::move(block));
			continue;
		}
		int bulletLevel = 0;
		std::string body;
		if (ParseBullet(line, bulletLevel, body))
		{
			flush();
			pending = true;
			pendingIndent = kBulletIndent + bulletLevel * kBulletLevel;
			pendingHanging = kBulletHang;
			pendingBullet = true;
			pendingText = body;
			continue;
		}
		if (ParseQuote(line, rest))
		{
			if (pending && pendingQuote)
				JoinSoft(pendingText, rest);
			else
			{
				flush();
				pending = true;
				pendingIndent = kQuoteIndent;
				pendingQuote = true;
				pendingText = rest;
			}
			continue;
		}
		if (pending)
			JoinSoft(pendingText, trimmed);
		else
		{
			pending = true;
			pendingIndent = 0;
			pendingHanging = 0;
			pendingQuote = false;
			pendingBullet = false;
			pendingText = trimmed;
		}
	}
	flush();
	return blocks;
}

} // namespace ahkdeck
