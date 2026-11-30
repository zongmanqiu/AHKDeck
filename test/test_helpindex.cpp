// m243/obj02-F1: the official-signature index is pure logic (Json + std), so
// it runs without FLTK or the kernel. No files needed.

#include "core/HelpIndex.h"

#include <cstdio>
#include <string>

namespace
{

int gFailures = 0;

void Check(bool aCondition, const char *aWhat)
{
	if (aCondition)
		std::printf("ok   %s\n", aWhat);
	else
	{
		std::printf("FAIL %s\n", aWhat);
		++gFailures;
	}
}

} // namespace

int main()
{
	const std::string json =
		"{\"engine\":\"2.0.31\",\"count\":3,\"entries\":["
		"{\"name\":\"MsgBox\",\"page\":\"msgbox.htm\",\"syntax\":\"MsgBox Text, Title, Options\",\"summary\":\"s1\",\"params\":[],\"example\":\"\"},"
		"{\"name\":\"StrSplit\",\"page\":\"strsplit.htm\",\"syntax\":\"Array := StrSplit(String, Delimiters)\",\"summary\":\"s2\",\"params\":[],\"example\":\"\"},"
		"{\"name\":\"NoSyntax\",\"page\":\"x.htm\",\"syntax\":\"\",\"summary\":\"s3\",\"params\":[],\"example\":\"\"}"
		"]}";

	ahkdeck::SignatureIndex index;
	std::string error;
	Check(ahkdeck::BuildSignatureIndex(json, index, error), "valid json builds index");
	Check(error.empty(), "no error on valid json");
	Check(index.size() == 2, "empty-syntax entry skipped (2 kept)");

	const std::string *msg = ahkdeck::LookupSignature(index, "MsgBox");
	Check(msg && *msg == "MsgBox Text, Title, Options", "exact lookup returns syntax");
	Check(ahkdeck::LookupSignature(index, "msgbox") && *ahkdeck::LookupSignature(index, "msgbox")
		== "MsgBox Text, Title, Options", "case-insensitive lookup");
	Check(ahkdeck::LookupSignature(index, "STRSPLIT") != nullptr, "uppercase lookup");
	Check(ahkdeck::LookupSignature(index, "NoSyntax") == nullptr, "empty-syntax entry not indexed");
	Check(ahkdeck::LookupSignature(index, "DoesNotExist") == nullptr, "missing name returns null");
	Check(ahkdeck::LookupSignature(index, "") == nullptr, "empty name returns null");

	// The pointer must be stable across another lookup (Fl_Tooltip stores it).
	const std::string *a = ahkdeck::LookupSignature(index, "MsgBox");
	ahkdeck::LookupSignature(index, "StrSplit");
	Check(a == msg && *a == "MsgBox Text, Title, Options", "returned pointer stays stable");

	// Duplicate names keep the first syntax.
	{
		const std::string dup =
			"{\"entries\":["
			"{\"name\":\"Foo\",\"syntax\":\"FIRST\"},"
			"{\"name\":\"Foo\",\"syntax\":\"SECOND\"}]}";
		ahkdeck::SignatureIndex idx2;
		std::string err2;
		Check(ahkdeck::BuildSignatureIndex(dup, idx2, err2), "duplicate json builds");
		const std::string *foo = ahkdeck::LookupSignature(idx2, "Foo");
		Check(foo && *foo == "FIRST", "duplicate keeps first syntax");
	}

	// Broken input is an error, not a crash or a partial index.
	{
		ahkdeck::SignatureIndex idx3;
		std::string err3;
		Check(!ahkdeck::BuildSignatureIndex("{not json", idx3, err3), "bad json reports error");
		Check(!err3.empty(), "bad json has a reason");
	}
	{
		ahkdeck::SignatureIndex idx4;
		std::string err4;
		Check(!ahkdeck::BuildSignatureIndex("{\"count\":0}", idx4, err4),
			"missing entries array reports error");
	}

	// Word-at-caret (the editor hover logic, now a core pure function).
	{
		const std::string code = "MsgBox(\"hi\")\nzzznotafunc()\n";
		// caret inside "MsgBox" (index 3) -> its signature
		const std::string *sig = ahkdeck::SignatureForCaret(index, code, 3);
		Check(sig && *sig == "MsgBox Text, Title, Options", "caret inside MsgBox -> signature");
		// caret at MsgBox right boundary (index 6 is '(') -> steps back to MsgBox
		const ahkdeck::WordSpan ws1 = ahkdeck::WordAtCaret(code, 6);
		Check(code[ws1.start] == 'M' && ws1.end == 6, "boundary steps back to MsgBox");
		// caret on a non-official word -> null
		const int zpos = (int)code.find("zzznotafunc") + 2;
		Check(ahkdeck::SignatureForCaret(index, code, zpos) == nullptr, "unknown word -> no signature");
		// caret on a newline -> no word
		const int nlpos = (int)code.find('\n');
		const ahkdeck::WordSpan ws3 = ahkdeck::WordAtCaret(code, nlpos);
		Check(ws3.end == ws3.start, "caret on newline -> no word");
		// out-of-range caret -> no crash, no word
		Check(ahkdeck::WordAtCaret(code, 9999).end == 0, "out-of-range caret safe");
		Check(ahkdeck::WordAtCaret(code, -1).end == 0, "negative caret safe");
	}

	if (gFailures)
	{
		std::printf("helpindex: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("helpindex: all checks passed\n");
	return 0;
}
