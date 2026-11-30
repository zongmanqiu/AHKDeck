#include "core/ProcProbe.h"

#include <windows.h>
#include <psapi.h>

#include <cstdio>
#include <cstring>

namespace ahkdeck
{

ProcProbe ProbeProcess(uint32_t aPid, bool aMsgLoopAlive)
{
	ProcProbe out;
	out.pid = aPid;
	out.respondsToMessages = aMsgLoopAlive;
	if (!aPid)
		return out;
	HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, aPid);
	if (!process)
		return out;

	FILETIME create, exit, kernel, user;
	if (GetProcessTimes(process, &create, &exit, &kernel, &user))
	{
		const uint64_t k = ((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime;
		const uint64_t u = ((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime;
		out.cpuSeconds = (double)(k + u) / 10000000.0; // 100 ns -> seconds
	}

	PROCESS_MEMORY_COUNTERS counters;
	std::memset(&counters, 0, sizeof(counters));
	if (GetProcessMemoryInfo(process, &counters, sizeof(counters)))
		out.workingSetBytes = counters.WorkingSetSize;

	// Thread/handle counts need PROCESS_QUERY_INFORMATION (already have limited).
	// GetProcessHandleCount works with limited info on modern Windows.
	DWORD handles = 0;
	if (GetProcessHandleCount(process, &handles))
		out.handleCount = handles;

	CloseHandle(process);

	// Toolhelp thread counting is deliberately not done (m247/R2 dropped the
	// never-filled threadCount field): the AI reads cpu/mem/handles, and a
	// Toolhelp snapshot would add cost for an optional diagnostic nobody reads.
	out.valid = true;
	return out;
}

std::string ProbeFormatBytes(uint64_t aBytes)
{
	char buf[32];
	if (aBytes >= (1024ull * 1024 * 1024))
		std::snprintf(buf, sizeof(buf), "%.1fGB", (double)aBytes / (1024.0 * 1024 * 1024));
	else if (aBytes >= (1024ull * 1024))
		std::snprintf(buf, sizeof(buf), "%.1fMB", (double)aBytes / (1024.0 * 1024));
	else if (aBytes >= 1024)
		std::snprintf(buf, sizeof(buf), "%.1fKB", (double)aBytes / 1024.0);
	else
		std::snprintf(buf, sizeof(buf), "%lluB", (unsigned long long)aBytes);
	return buf;
}

std::string FormatProcProbe(const ProcProbe &aProbe)
{
	if (!aProbe.valid)
		return "unavailable";
	char buf[96];
	std::snprintf(buf, sizeof(buf), "cpu=%.2fs mem=%s handles=%u alive=%s",
		aProbe.cpuSeconds, ProbeFormatBytes(aProbe.workingSetBytes).c_str(),
		aProbe.handleCount, aProbe.respondsToMessages ? "yes" : "no");
	return buf;
}

} // namespace ahkdeck
