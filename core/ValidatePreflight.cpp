#include "core/ValidatePreflight.h"

#include <windows.h>

#include <cctype>
#include <cstring>

namespace ahkdeck
{
namespace
{

std::wstring Utf8ToWide(const std::string &aUtf8)
{
	if (aUtf8.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, aUtf8.c_str(), (int)aUtf8.size(), nullptr, 0);
	if (n <= 0)
		return std::wstring();
	std::wstring out((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, aUtf8.c_str(), (int)aUtf8.size(), out.data(), n);
	return out;
}

bool IsSpaceOrTab(char c)
{
	return c == ' ' || c == '\t';
}

// AHK treats `;` as a comment starter only when preceded by space/tab, and
// `` `; `` (backtick-escaped) is a literal semicolon. We over-approximate
// toward refusal: cut at the first real comment so text after it cannot hide
// a directive from us.
std::string StripComment(const std::string &aParam)
{
	for (size_t i = 1; i < aParam.size(); ++i)
	{
		if (aParam[i] == ';' && IsSpaceOrTab(aParam[i - 1]) && (i < 2 || aParam[i - 2] != '`'))
			return aParam.substr(0, i);
	}
	return aParam;
}

std::string Trim(const std::string &aText)
{
	size_t b = 0, e = aText.size();
	while (b < e && IsSpaceOrTab(aText[b])) ++b;
	while (e > b && IsSpaceOrTab(aText[e - 1])) --e;
	return aText.substr(b, e - b);
}

// Strip an optional leading `*i` (ignore-load-failure), then surrounding
// quote marks. Both are legal AHK spellings that do not change the target.
std::string NormalizeParam(std::string aParam)
{
	aParam = Trim(std::move(aParam));
	if (aParam.size() >= 2 && aParam[0] == '*' && (aParam[1] == 'i' || aParam[1] == 'I'))
	{
		aParam = Trim(aParam.substr(2));
		if (!aParam.empty() && IsSpaceOrTab(aParam[0]))
			aParam = Trim(aParam.substr(1));
	}
	if (aParam.size() >= 2 && aParam.front() == '"' && aParam.back() == '"')
		aParam = aParam.substr(1, aParam.size() - 2);
	return aParam;
}

// Expand inline %Var%. We can only evaluate A_ScriptDir (the script's own
// directory). Any other name, an unterminated `%` or an empty name is
// unresolvable: refuse rather than guess. This matches the m242-01b finding
// that the preflight must reject what it cannot evaluate.
bool ExpandVars(const std::string &aParam, const std::wstring &aScriptDir,
	std::wstring &aOut, std::string &aError)
{
	std::wstring result;
	size_t pos = 0;
	while (pos < aParam.size())
	{
		if (aParam[pos] != '%')
		{
			// Accumulate a run of non-% bytes, converting once.
			size_t end = aParam.find('%', pos);
			if (end == std::string::npos)
				end = aParam.size();
			std::wstring chunk = Utf8ToWide(aParam.substr(pos, end - pos));
			result += chunk;
			pos = end;
			continue;
		}

		const size_t close = aParam.find('%', pos + 1);
		if (close == std::string::npos)
		{
			aError = "unterminated % variable";
			return false;
		}
		const std::string name = aParam.substr(pos + 1, close - pos - 1);
		if (name.empty())
		{
			aError = "empty % variable";
			return false;
		}
		for (char c : name)
		{
			if (!std::isalnum((unsigned char)c) && c != '_')
			{
				aError = "unsupported % variable name";
				return false;
			}
		}
		if (_stricmp(name.c_str(), "A_ScriptDir") != 0)
		{
			aError = "cannot evaluate %" + name + "%";
			return false;
		}
		result += aScriptDir; // empty when no trusted base -> later refused
		pos = close + 1;
	}

	aOut = std::move(result);
	return true;
}

bool DirectiveName(const std::string &aLine, std::string &aName, std::string &aParam)
{
	// Leading whitespace, then '#', then an ASCII letter-only directive name.
	size_t i = 0;
	while (i < aLine.size() && IsSpaceOrTab(aLine[i])) ++i;
	if (i >= aLine.size() || aLine[i] != '#')
		return false;
	++i;
	const size_t nameStart = i;
	while (i < aLine.size() && std::isalpha((unsigned char)aLine[i])) ++i;
	if (i == nameStart)
		return false;
	// A directive name must be followed by whitespace or end of line, else it
	// is something else (e.g. a hotkey/label) and must not be matched.
	if (i < aLine.size() && !IsSpaceOrTab(aLine[i]) && aLine[i] != '\r')
		return false;
	aName = "#" + aLine.substr(nameStart, i - nameStart);
	aParam = i < aLine.size() ? aLine.substr(i) : std::string();
	return true;
}

} // namespace

PreflightResult ScanValidatePreflight(const std::string &aText,
	const std::wstring &aScriptDir, const AiScriptPolicy &aPolicy)
{
	PreflightResult result;
	size_t begin = 0;
	int lineNo = 0;

	while (begin <= aText.size())
	{
		const size_t nl = aText.find('\n', begin);
		const size_t end = (nl == std::string::npos) ? aText.size() : nl;
		std::string line = aText.substr(begin, end - begin);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		++lineNo;

		std::string name, rawParam;
		if (DirectiveName(line, name, rawParam))
		{
			const std::string param = NormalizeParam(StripComment(rawParam));

			if (_stricmp(name.c_str(), "#DllLoad") == 0)
			{
				// Empty #DllLoad only resets the DLL search directory (harmless,
				// confirmed in 2.0.31 script.cpp:3576-3582); a non-empty one calls
				// LoadLibrary + PIN in the loader (script.cpp:3609/3615).
				if (!param.empty())
				{
					PreflightFinding f;
					f.line = lineNo;
					f.code = PreflightCode::DllLoad;
					f.directive = name;
					f.detail = "non-empty #DllLoad would execute a DLL on load";
					result.findings.push_back(std::move(f));
				}
			}
			else if (_stricmp(name.c_str(), "#Include") == 0 || _stricmp(name.c_str(), "#IncludeAgain") == 0)
			{
				if (param.empty())
				{
					PreflightFinding f;
					f.line = lineNo;
					f.code = PreflightCode::IncludeOutside;
					f.directive = name;
					f.detail = "#Include has no target";
					result.findings.push_back(std::move(f));
				}
				else
				{
					// <Name> library form searches Lib dirs outside our allowlist.
					if (param[0] == '<')
					{
						PreflightFinding f;
						f.line = lineNo;
						f.code = PreflightCode::IncludeOutside;
						f.directive = name;
						f.detail = "<Lib> includes are not allowed during validate";
						result.findings.push_back(std::move(f));
					}
					else
					{
						std::wstring expanded;
						std::string varError;
						if (!ExpandVars(param, aScriptDir, expanded, varError))
						{
							PreflightFinding f;
							f.line = lineNo;
							f.code = PreflightCode::IncludeUnresolved;
							f.directive = name;
							f.detail = std::move(varError);
							result.findings.push_back(std::move(f));
						}
						else
						{
							std::wstring canonical;
							std::string pathError;
							if (!ResolveIncludeTarget(aPolicy, aScriptDir, expanded, canonical, pathError))
							{
								PreflightFinding f;
								f.line = lineNo;
								f.code = PreflightCode::IncludeOutside;
								f.directive = name;
								f.detail = std::move(pathError);
								result.findings.push_back(std::move(f));
							}
						}
					}
				}
			}
		}

		if (nl == std::string::npos)
			break;
		begin = nl + 1;
	}

	result.allowed = result.findings.empty();
	return result;
}

} // namespace ahkdeck
