// test_markdown.cpp - core/MarkdownLite parser contract for update notes.
#include "core/MarkdownLite.h"

#include <cstdio>
#include <string>
#include <vector>

using ahkdeck::MarkdownBlock;
using ahkdeck::MarkdownBlockKind;
using ahkdeck::MarkdownRun;
using ahkdeck::MarkdownRunKind;
using ahkdeck::ParseMarkdownInline;
using ahkdeck::ParseMarkdownLite;

static int gFailures = 0;

static void Check(bool aOk, const char *aWhat)
{
	if (!aOk)
	{
		++gFailures;
		std::printf("FAIL %s\n", aWhat);
	}
}

static std::string Runs(const std::vector<MarkdownRun> &aRuns)
{
	std::string out;
	for (const MarkdownRun &run : aRuns)
	{
		const char *kind = "T";
		switch (run.kind)
		{
		case MarkdownRunKind::Text: kind = "T"; break;
		case MarkdownRunKind::Bold: kind = "B"; break;
		case MarkdownRunKind::Code: kind = "C"; break;
		case MarkdownRunKind::BoldCode: kind = "BC"; break;
		}
		out += kind;
		out += ":";
		out += run.text;
		out += "|";
	}
	return out;
}

int main()
{
	{
		const auto blocks = ParseMarkdownLite("### 新增");
		Check(blocks.size() == 1 && blocks[0].kind == MarkdownBlockKind::Heading
			&& blocks[0].level == 3 && Runs(blocks[0].runs) == "T:新增|",
			"heading needs a space after hashes");
		const auto raw = ParseMarkdownLite("###foo");
		Check(raw.size() == 1 && raw[0].kind == MarkdownBlockKind::Paragraph
			&& Runs(raw[0].runs) == "T:###foo|", "missing space is literal text");
		const auto h6 = ParseMarkdownLite("###### 六级");
		Check(h6.size() == 1 && h6[0].kind == MarkdownBlockKind::Heading && h6[0].level == 6,
			"six levels are headings");
		const auto h7 = ParseMarkdownLite("####### 七级");
		Check(h7.size() == 1 && h7[0].kind == MarkdownBlockKind::Paragraph,
			"seven hashes are a paragraph");
	}

	{
		Check(Runs(ParseMarkdownInline("`**x**`")) == "C:**x**|",
			"code span protects stars literally");
		Check(Runs(ParseMarkdownInline("**含 `码` 的粗体**")) == "B:含 |BC:码|B: 的粗体|",
			"code inside bold keeps both styles");
		Check(Runs(ParseMarkdownInline("**a `b` c**")) == "B:a |BC:b|B: c|",
			"bold resumes after code");
		Check(Runs(ParseMarkdownInline("**a** plain **b**")) == "B:a|T: plain |B:b|",
			"multiple bold spans");
		Check(Runs(ParseMarkdownInline("`code ` and ` x `")) == "C:code |T: and |C:x|",
			"one boundary space is trimmed in code spans");
		Check(Runs(ParseMarkdownInline("`  `")) == "C:  |", "all-space code keeps its width");
		Check(Runs(ParseMarkdownInline("`` a ` b ``")) == "C:a ` b|",
			"longer tick fence pairs as one code span");
	}

	{
		Check(Runs(ParseMarkdownInline("a **b")) == "T:a **b|", "unpaired bold marker is literal");
		Check(Runs(ParseMarkdownInline("a `b")) == "T:a `b|", "unpaired tick is literal");
		Check(Runs(ParseMarkdownInline("**a** b **c")) == "B:a|T: b **c|",
			"odd last bold marker stays literal");
		Check(Runs(ParseMarkdownInline("a *b* _c_ [d](e) ~~f~~")) == "T:a *b* _c_ [d](e) ~~f~~|",
			"unsupported inline syntax stays literal");
	}

	{
		const auto blocks = ParseMarkdownLite("- 一级\n  - 二级\n---\n> 引用\n> 续行");
		Check(blocks.size() == 4, "list levels, rule and quote become four blocks");
		if (blocks.size() == 4)
		{
			Check(blocks[0].kind == MarkdownBlockKind::Paragraph && blocks[0].indent == 8
				&& blocks[0].hanging == 14 && !blocks[0].quote
				&& Runs(blocks[0].runs) == "T:• |T:一级|", "first bullet indent and glyph");
			Check(blocks[1].kind == MarkdownBlockKind::Paragraph && blocks[1].indent == 26
				&& blocks[1].hanging == 14, "nested bullet adds 18 px");
			Check(blocks[2].kind == MarkdownBlockKind::Divider, "rule is a divider");
			Check(blocks[3].kind == MarkdownBlockKind::Paragraph && blocks[3].quote
				&& blocks[3].indent == 14 && Runs(blocks[3].runs) == "T:引用续行|",
				"quote lines merge softly");
		}
		const auto star = ParseMarkdownLite("* **粗体** 和 `码`");
		Check(star.size() == 1 && Runs(star[0].runs) == "T:• |B:粗体|T: 和 |C:码|",
			"star bullets and inline styles");
		const auto rawBullet = ParseMarkdownLite("     - 五格不是列表");
		Check(rawBullet.size() == 1 && Runs(rawBullet[0].runs) == "T:- 五格不是列表|",
			"leading whitespace is trimmed for plain paragraphs");
		Check(ParseMarkdownLite("---").size() == 1
			&& ParseMarkdownLite("---")[0].kind == MarkdownBlockKind::Divider,
			"dashes rule");
		Check(ParseMarkdownLite("*****")[0].kind == MarkdownBlockKind::Divider, "stars rule");
		Check(ParseMarkdownLite("_____")[0].kind == MarkdownBlockKind::Divider, "underscores rule");
		Check(ParseMarkdownLite("--")[0].kind == MarkdownBlockKind::Paragraph, "short dashes are text");
		Check(ParseMarkdownLite("-*_")[0].kind == MarkdownBlockKind::Paragraph, "mixed rule chars are text");
	}

	{
		const auto cn = ParseMarkdownLite("第一行\n第二行\n\n新段落");
		Check(cn.size() == 2 && Runs(cn[0].runs) == "T:第一行第二行|",
			"Chinese soft continuation joins without a space");
		const auto en = ParseMarkdownLite("first line\nsecond line");
		Check(en.size() == 1 && Runs(en[0].runs) == "T:first line second line|",
			"ASCII soft continuation gets a space");
		const auto mixed = ParseMarkdownLite("版本 0.8.1\n更新");
		Check(mixed.size() == 1 && Runs(mixed[0].runs) == "T:版本 0.8.1更新|",
			"continuation touching CJK joins directly");
		const auto listCont = ParseMarkdownLite("- 第一行继续\n  第二行");
		Check(listCont.size() == 1 && Runs(listCont[0].runs) == "T:• |T:第一行继续第二行|",
			"list continuation stays in the same item");
	}

	{
		const std::string plain = "普通文字：没有标记。 ── 引号「」、括号（）、数字 123。";
		const auto blocks = ParseMarkdownLite(plain);
		Check(blocks.size() == 1 && Runs(blocks[0].runs) == "T:" + plain + "|",
			"plain input keeps every character");
		const std::string markdown =
			"### 快捷键与录制\n\n**修复版：稳定。**\n\n"
			"- 保留 `Ctrl+F5` 与 `Scripts\\`；**显式绑定**优先。\n"
			"- 下文有 `**字面星号**`。\n\n---\n";
		const auto parsed = ParseMarkdownLite(markdown);
		Check(parsed.size() == 5, "representative HISTORY slice makes five blocks");
		if (parsed.size() == 5)
		{
			Check(parsed[0].kind == MarkdownBlockKind::Heading, "slice heading");
			Check(parsed[1].kind == MarkdownBlockKind::Paragraph
				&& Runs(parsed[1].runs) == "B:修复版：稳定。|", "slice bold paragraph");
			Check(parsed[2].kind == MarkdownBlockKind::Paragraph
				&& Runs(parsed[2].runs) == "T:• |T:保留 |C:Ctrl+F5|T: 与 |C:Scripts\\|T:；|B:显式绑定|T:优先。|",
				"slice bullet with code and bold");
			Check(parsed[3].kind == MarkdownBlockKind::Paragraph
				&& Runs(parsed[3].runs) == "T:• |T:下文有 |C:**字面星号**|T:。|",
				"code markers inside a bullet stay literal");
			Check(parsed[4].kind == MarkdownBlockKind::Divider, "slice divider");
		}
	}

	if (gFailures != 0)
	{
		std::printf("test_markdown: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("test_markdown: all checks passed\n");
	return 0;
}
