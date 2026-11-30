#include "core/LaunchPolicy.h"

namespace ahkdeck
{
namespace
{

std::wstring Quote(const std::wstring &aValue)
{
	std::wstring out = L"\"";
	for (wchar_t c : aValue)
	{
		if (c == L'"')
			out += L"\\\"";
		else
			out += c;
	}
	out += L"\"";
	return out;
}

} // namespace

std::wstring BuildRunCommandLine(const std::wstring &aKernel,
	const std::wstring &aScript, const std::vector<std::wstring> &aArgs,
	bool aForce)
{
	std::wstring cmd = Quote(aKernel);
	if (aForce)
		cmd += L" /force"; // a kernel switch: MUST precede the script filespec
	cmd += L" " + Quote(aScript);
	for (const auto &arg : aArgs)
		cmd += L" " + Quote(arg);
	return cmd;
}

bool HasForceSwitchBeforeScript(const std::wstring &aCmd)
{
	const std::wstring token = L"/force";
	const size_t forcePos = aCmd.find(token);
	if (forcePos == std::wstring::npos)
		return false;
	// The script filespec is the first quoted token after the kernel path. The
	// force switch is legal only before the first quote that is not the kernel
	// (i.e. before the script's opening quote).
	size_t firstQuote = aCmd.find(L'"');
	if (firstQuote == std::wstring::npos)
		return false;
	size_t secondQuote = aCmd.find(L'"', firstQuote + 1);
	if (secondQuote == std::wstring::npos)
		return false;
	const size_t scriptQuote = aCmd.find(L'"', secondQuote + 1);
	if (scriptQuote == std::wstring::npos)
		return false;
	return forcePos < scriptQuote;
}

} // namespace ahkdeck
