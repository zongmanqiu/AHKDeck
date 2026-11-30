#include "core/HelpIndex.h"

#include "core/Json.h"
#include "core/TextFile.h"

#include <cctype>

namespace ahkdeck
{
namespace
{

std::string LowerAscii(const std::string &aText)
{
	std::string out;
	out.reserve(aText.size());
	for (char c : aText)
		out += (char)std::tolower((unsigned char)c);
	return out;
}

} // namespace

bool BuildSignatureIndex(const std::string &aJsonText, SignatureIndex &aOut,
	std::string &aError)
{
	aOut.clear();
	Json root;
	if (!Json::Parse(aJsonText, root, aError))
		return false;
	const Json &entries = root["entries"];
	if (!entries.IsArray())
	{
		aError = "help index has no entries array";
		return false;
	}
	for (size_t i = 0; i < entries.Size(); ++i)
	{
		const Json &entry = entries[i];
		const std::string name = entry["name"].AsString();
		const std::string syntax = entry["syntax"].AsString();
		if (name.empty() || syntax.empty())
			continue;
		aOut.emplace(LowerAscii(name), syntax); // first wins on duplicates
	}
	return true;
}

bool LoadSignatureIndex(const std::wstring &aPath, SignatureIndex &aOut,
	std::string &aError)
{
	TextDocument document;
	if (!ReadTextDocument(aPath, document, aError))
		return false;
	return BuildSignatureIndex(document.utf8, aOut, aError);
}

const std::string *LookupSignature(const SignatureIndex &aIndex,
	const std::string &aName)
{
	if (aName.empty())
		return nullptr;
	const auto it = aIndex.find(LowerAscii(aName));
	if (it == aIndex.end())
		return nullptr;
	return &it->second;
}

namespace
{
bool IsWordByte(char c)
{
	const unsigned char u = (unsigned char)c;
	return (u < 0x80) && (std::isalnum(u) || c == '_');
}
} // namespace

WordSpan WordAtCaret(const std::string &aText, int aCaret)
{
	WordSpan span;
	if (aCaret < 0 || aCaret > (int)aText.size())
		return span;
	int pos = aCaret;
	// At a boundary (caret on a non-word byte or just after a word), step back
	// one byte so the just-typed word is still under the caret.
	if (pos == (int)aText.size() || !IsWordByte(aText[pos]))
	{
		if (pos > 0 && IsWordByte(aText[pos - 1]))
			--pos;
		else
			return span; // caret on whitespace / punctuation / empty
	}
	int start = pos;
	while (start > 0 && IsWordByte(aText[start - 1]))
		--start;
	int end = pos;
	while (end < (int)aText.size() && IsWordByte(aText[end]))
		++end;
	span.start = start;
	span.end = end;
	return span;
}

const std::string *SignatureForCaret(const SignatureIndex &aIndex,
	const std::string &aText, int aCaret)
{
	const WordSpan span = WordAtCaret(aText, aCaret);
	if (span.end <= span.start)
		return nullptr;
	return LookupSignature(aIndex, aText.substr(span.start, span.end - span.start));
}

} // namespace ahkdeck
