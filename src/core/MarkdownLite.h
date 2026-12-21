// core/MarkdownLite.h - closed Markdown subset used by release notes.
//
// The syntax is deliberately small because the only producer is HISTORY.md's
// version section: ATX headings, "- "/"* " bullets, **bold**, `code`, "> "
// quotes and a standalone --- divider. Unsupported markup is literal text.
#pragma once

#include <string>
#include <vector>

namespace ahkdeck
{

enum class MarkdownRunKind
{
	Text,
	Bold,
	Code,
	BoldCode,
};

struct MarkdownRun
{
	MarkdownRunKind kind = MarkdownRunKind::Text;
	std::string text;
};

enum class MarkdownBlockKind
{
	Heading,
	Paragraph,
	Divider,
};

struct MarkdownBlock
{
	MarkdownBlockKind kind = MarkdownBlockKind::Paragraph;
	int level = 0;          // Heading: 1..6
	int indent = 0;         // Paragraph: left indent in px
	int hanging = 0;        // Paragraph: continuation indent beyond indent
	bool quote = false;
	std::vector<MarkdownRun> runs;
};

std::vector<MarkdownRun> ParseMarkdownInline(const std::string &aText);
std::vector<MarkdownBlock> ParseMarkdownLite(const std::string &aMarkdown);

} // namespace ahkdeck
