// core/RunHistory - append-only per-run receipts for "what did that script do".
//
// Direction B (m244): each run writes ONE small JSONL file under <exe>\temp\logs\.
// One-file-per-run (not a single ever-appended runs.jsonl) is deliberate: the
// housekeeping pass prunes by file mtime, and a single growing file's mtime is
// always "now" so it would never be cleaned (unbounded growth). Independent
// files get pruned automatically after the retention window.
//
// Everything here is pure or reads a directory - no FLTK, no engine, no MCP - so
// it can be unit-tested. The caller captures the run fields and calls
// AppendRun; ListRuns reads the directory back for the read-only query tool.

#pragma once

#include "core/Json.h"

#include <string>
#include <vector>

namespace ahkdeck
{

struct RunFields
{
	std::string trigger;   // "run_editor" / "run_script"
	std::string script;    // relative script leaf (never an absolute path, rule 9)
	std::string verdict;   // pass / fail / resident / timeout / ...
	std::string logPath;   // relative temp\logs\<name>.jsonl (may be empty)
	unsigned long session = 0;
	long long durationMs = 0;
	unsigned long rc = 0;
	bool finished = false;
	bool fatal = false;
};

// Build the single-line JSON receipt. ts is a local ISO-8601 string.
Json BuildRunRecord(const RunFields &aFields, const std::string &aIsoTime);

// A stable, sortable leaf name: run-YYYYMMDD-HHMMSS-<session>.jsonl.
std::string RunRecordLeaf(unsigned long aSession, const std::string &aStamp);

// Append one receipt to aDir as its own file. Returns the full path written,
// or empty on failure (aError holds a short reason).
std::wstring AppendRun(const std::wstring &aDir, const RunFields &aFields);

// Read all run receipts in aDir, newest first, capped at aLimit. Each element
// is the parsed record Json. Bad/unreadable files are skipped, not fatal.
std::vector<Json> ListRuns(const std::wstring &aDir, size_t aLimit);

// Local time formatted as YYYY-MM-DDTHH:MM:SS.mmm (same shape as kernel "ts").
std::string RunIsoTime();

} // namespace ahkdeck
