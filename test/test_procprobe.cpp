// m244/direction A: ProcProbe is read-only Win32 measurement; pure format
// helpers are unit-testable, and probing self must return valid readings.

#include "core/ProcProbe.h"

#include <windows.h>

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
	// FormatBytes boundaries.
	Check(ahkdeck::ProbeFormatBytes(512) == "512B", "bytes < 1KB");
	Check(ahkdeck::ProbeFormatBytes(2048) == "2.0KB", "KB format");
	Check(ahkdeck::ProbeFormatBytes(5ull * 1024 * 1024) == "5.0MB", "MB format");
	Check(ahkdeck::ProbeFormatBytes(2ull * 1024 * 1024 * 1024) == "2.0GB", "GB format");

	// Invalid probe formats to "unavailable".
	{
		ahkdeck::ProcProbe p;
		Check(!p.valid, "default probe invalid");
		Check(ahkdeck::FormatProcProbe(p) == "unavailable", "invalid formats to unavailable");
	}

	// Probing self returns valid readings with sane values.
	{
		const ahkdeck::ProcProbe p = ahkdeck::ProbeProcess(GetCurrentProcessId(), false);
		Check(p.valid, "self probe valid");
		Check(p.pid == GetCurrentProcessId(), "pid recorded");
		Check(p.workingSetBytes > 0, "working set > 0");
		Check(p.cpuSeconds >= 0.0, "cpu seconds non-negative");
		const std::string s = ahkdeck::FormatProcProbe(p);
		Check(s.find("cpu=") != std::string::npos && s.find("mem=") != std::string::npos,
			"summary has cpu and mem");
		Check(s.find("alive=no") != std::string::npos, "summary carries alive flag");
	}

	// pid 0 is invalid (no process).
	{
		const ahkdeck::ProcProbe p = ahkdeck::ProbeProcess(0, false);
		Check(!p.valid, "pid 0 invalid");
	}

	if (gFailures)
	{
		std::printf("procprobe: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("procprobe: all checks passed\n");
	return 0;
}
