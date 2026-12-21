// core/LaunchPolicy - pure, testable pieces of the AI-script launch policy
// distilled from m242-08 (ClautoHotkey) into the deck's engine. No Win32 calls,
// no filesystem: just string arithmetic so it can be unit-tested.
//
// m243/obj08 outcome: only F3 (/force) landed. The job-object flags (E1) were
// tried and reverted: on this Windows build SetInformationJobObject rejects
// DIE_ON_UNHANDLED_EXCEPTION / PROCESS_MEMORY with ERROR_INVALID_PARAMETER(87),
// so only KILL_ON_JOB_CLOSE remains in the engine (gate is the judge). E2
// (idle/wedge) already existed as VerdictOf; F2 had no消费者 (0 real #Include).

#pragma once

#include <string>
#include <vector>

namespace ahkdeck
{

// Build the kernel command line. Switches go before aScript; everything in
// aArgs stays after it (the kernel stores those in A_Args). aForce prepends
// /force. QuoteArg is applied to the exe, the script and each script arg;
// switches are emitted verbatim.
std::wstring BuildRunCommandLine(const std::wstring &aKernel,
	const std::wstring &aScript, const std::vector<std::wstring> &aArgs,
	bool aForce);

// True when command line aCmd carries /force as a kernel switch (before the
// script filespec), not as a script parameter. Used by the gate to prove the
// switch landed on the right side of the script.
bool HasForceSwitchBeforeScript(const std::wstring &aCmd);

} // namespace ahkdeck
