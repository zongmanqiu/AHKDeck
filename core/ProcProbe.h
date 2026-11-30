// core/ProcProbe - stateless, read-only per-process diagnostics for MCP.
//
// m244/direction A (rescoped): the user rejected IDE-ification (no syntax
// highlight - the console is a prop; AI/MCP is the main dev surface). What MCP
// actually needs is runtime intel: "is that long-running script still alive,
// and what is it costing?" This module samples one pid with plain Win32 reads
// (no PDH query, no cached history, no sleep) so it is safe to call from the
// MCP thread and trivially unit-testable for the pure formatting helpers.
//
// Direction: core stays free of UI/engine/FLTK. Win32 here is measurement only.
// CPU is reported as cumulative seconds (a stable absolute), not a percent, so
// no second sample / delta is needed - the caller can compare two reads.

#pragma once

#include <cstdint>
#include <string>

namespace ahkdeck
{

struct ProcProbe
{
	bool valid = false;           // OpenProcess / query succeeded
	uint32_t pid = 0;
	double cpuSeconds = 0.0;      // kernel+user CPU time, cumulative
	uint64_t workingSetBytes = 0; // total working set (includes shared DLLs)
	uint32_t handleCount = 0;
	bool respondsToMessages = false; // alive message loop (caller passes result)
};

// Sample one pid. aMsgLoopAlive is filled by the caller (engine window probe)
// and simply carried through, so this function stays window-free.
ProcProbe ProbeProcess(uint32_t aPid, bool aMsgLoopAlive);

// Pure formatting for machine-readable output: "cpu=1.23s mem=12.3MB th=4 h=56".
std::string FormatProcProbe(const ProcProbe &aProbe);

// Format bytes with one decimal above a MB (shared with status-line conventions).
std::string ProbeFormatBytes(uint64_t aBytes);

} // namespace ahkdeck
