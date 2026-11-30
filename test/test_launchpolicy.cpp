// m243/obj08: launch-policy pure logic (no Win32, no kernel). Runs without FLTK.

#include "core/LaunchPolicy.h"

#include <cstdio>

namespace
{

int gFailures = 0;

void Check(bool aOk, const char *aWhat)
{
	if (aOk)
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
	using namespace ahkdeck;

	// F3: /force is a kernel switch, emitted before the script, never quoted.
	{
		const std::wstring cmd = BuildRunCommandLine(L"C:\\deck\\AutoHotkey64.exe",
			L"C:\\scripts\\demo.ahk", {L"arg1", L"two words"}, true);
		Check(cmd.find(L"\"C:\\deck\\AutoHotkey64.exe\" /force \"C:\\scripts\\demo.ahk\" \"arg1\" \"two words\"") == 0,
			"/force precedes script, args stay after, all quoted");
		Check(HasForceSwitchBeforeScript(cmd), "force detected before script");
	}
	{
		const std::wstring cmd = BuildRunCommandLine(L"k.exe", L"demo.ahk", {}, false);
		Check(cmd.find(L"/force") == std::wstring::npos, "no /force when disabled");
		Check(!HasForceSwitchBeforeScript(cmd), "no force detected when absent");
	}
	// A /force appearing only as a script arg (after the script) must NOT count.
	{
		const std::wstring cmd = BuildRunCommandLine(L"k.exe", L"demo.ahk", {L"/force"}, false);
		Check(!HasForceSwitchBeforeScript(cmd), "/force as script arg is not a kernel switch");
	}
	// Embedded quote is escaped.
	{
		const std::wstring cmd = BuildRunCommandLine(L"k.exe", L"c:\\a\"b.ahk", {}, true);
		Check(cmd.find(L"\\\"") != std::wstring::npos, "embedded quote escaped");
	}

	// E1/E2/F2 are NOT here: E1 job flags were reverted (this Windows build
	// rejects DIE_ON_UNHANDLED/PROCESS_MEMORY with ERROR_INVALID_PARAMETER 87;
	// only KILL_ON_JOB_CLOSE remains, gate-proven); E2 idle/wedge already lives
	// in VerdictOf; F2 has no consumer (0 real #Include in our script repo).

	if (gFailures)
	{
		std::printf("launchpolicy: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("launchpolicy: all checks passed\n");
	return 0;
}
