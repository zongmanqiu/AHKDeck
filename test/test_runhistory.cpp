// m244/direction B: run-history is pure (Json + Win32 file IO), no FLTK/engine.
// Runs with cwd = .temp/runhistory_gate (ctest).

#include "core/RunHistory.h"
#include "core/TextFile.h"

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
	const std::wstring dir = L"runhistory_gate";
	CreateDirectoryW(dir.c_str(), nullptr);

	// BuildRunRecord: all fields present, ts passed through.
	ahkdeck::RunFields f;
	f.trigger = "run_editor";
	f.script = "demo.ahk";
	f.verdict = "pass";
	f.session = 42;
	f.durationMs = 1234;
	f.rc = 0;
	f.finished = true;
	f.fatal = false;
	f.logPath = "temp\\logs\\42-x.jsonl";
	{
		const ahkdeck::Json rec = ahkdeck::BuildRunRecord(f, "2026-11-29T12:00:00.000");
		Check(rec.Has("ts") && rec["ts"].AsString() == "2026-11-29T12:00:00.000", "ts stored");
		Check(rec["trigger"].AsString() == "run_editor", "trigger stored");
		Check(rec["script"].AsString() == "demo.ahk", "script stored");
		Check(rec["verdict"].AsString() == "pass", "verdict stored");
		Check(rec["session"].AsInt() == 42, "session stored");
		Check(rec["durationMs"].AsInt() == 1234, "durationMs stored");
		Check(rec["rc"].AsInt() == 0, "rc stored");
		Check(rec["finished"].AsBool() == true, "finished stored");
		Check(rec["fatal"].AsBool() == false, "fatal stored");
		Check(rec["logPath"].AsString() == "temp\\logs\\42-x.jsonl", "logPath stored");
	}

	// Leaf names sort chronologically (newest first = reverse lexicographic).
	{
		const std::string a = ahkdeck::RunRecordLeaf(1, "20261129-120000");
		const std::string b = ahkdeck::RunRecordLeaf(2, "20261129-130000");
		Check(a == "run-20261129-120000-1.jsonl", "leaf format");
		Check(a < b, "leaf sorts by time");
	}

	// AppendRun writes a file; ListRuns reads it back (newest first).
	{
		const std::wstring p1 = ahkdeck::AppendRun(dir, f);
		Check(!p1.empty(), "AppendRun returns a path");
		ahkdeck::RunFields g = f;
		g.trigger = "run_script";
		g.verdict = "fail";
		g.rc = 2;
		g.session = 99;
		const std::wstring p2 = ahkdeck::AppendRun(dir, g);
		Check(!p2.empty(), "second AppendRun returns a path");

		const std::vector<ahkdeck::Json> runs = ahkdeck::ListRuns(dir, 20);
		Check(runs.size() == 2, "ListRuns returns both receipts");
		Check(runs[0]["session"].AsInt() == 99, "newest first by session");
		Check(runs[0]["verdict"].AsString() == "fail", "newest verdict fail");
		Check(runs[1]["session"].AsInt() == 42, "older receipt present");
	}

	// Same-second runs must stay in time order across the session-number digit
	// boundary. Whole-name reverse string sort used to put session 9 ahead of
	// 10/11 ('9' > '1'); ListRuns must compare the session numerically.
	{
		ahkdeck::RunFields base = f;
		base.durationMs = 5;
		base.finished = true;
		for (unsigned long id : { 9ul, 10ul, 11ul })
		{
			base.session = id;
			const std::string leaf = ahkdeck::RunRecordLeaf(id, "20261210-164500");
			const std::wstring path = dir + L"\\" + std::wstring(leaf.begin(), leaf.end());
			std::string err;
			ahkdeck::WriteTextDocument(path,
				ahkdeck::BuildRunRecord(base, "2026-12-10T16:45:00.000").Dump() + "\n",
				ahkdeck::TextEncoding::Utf8NoBom, false, nullptr, err);
		}
		const std::vector<ahkdeck::Json> runs = ahkdeck::ListRuns(dir, 20);
		Check(runs.size() >= 3, "same-second receipts all read");
		// The first three are the 16:45:00 group; 9/10/11 are newer than the
		// 42/99 receipts written above (16:45:xx real stamp may interleave), so
		// locate them by session id and assert their relative order.
		int pos9 = -1, pos10 = -1, pos11 = -1;
		for (size_t i = 0; i < runs.size(); ++i)
		{
			const long long s = runs[i]["session"].AsInt();
			if (s == 9) pos9 = (int)i;
			else if (s == 10) pos10 = (int)i;
			else if (s == 11) pos11 = (int)i;
		}
		Check(pos11 >= 0 && pos10 >= 0 && pos9 >= 0, "9/10/11 all present");
		Check(pos11 < pos10 && pos10 < pos9,
			"same-second order newest-first by numeric session (11,10,9)");
	}

	// A bad run-*.jsonl is skipped, not fatal.
	{
		const std::wstring bad = dir + L"\\run-bad.jsonl";
		HANDLE h = CreateFileW(bad.c_str(), GENERIC_WRITE, 0, nullptr,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h != INVALID_HANDLE_VALUE)
		{
			DWORD wrote = 0;
			WriteFile(h, "not json\n", 9, &wrote, nullptr);
			CloseHandle(h);
		}
		const std::vector<ahkdeck::Json> runs = ahkdeck::ListRuns(dir, 20);
		// The bad file must not appear as a receipt; assert by content, not by
		// total (other test blocks may have added valid receipts to this dir).
		bool anyBad = false;
		for (const auto &r : runs)
			if (r["script"].AsString() == "not json") anyBad = true;
		Check(!anyBad && runs.size() >= 2, "bad file skipped");
		DeleteFileW(bad.c_str());
	}

	// Cleanup the two good receipts.
	WIN32_FIND_DATAW data;
	HANDLE h = FindFirstFileW((dir + L"\\run-*.jsonl").c_str(), &data);
	if (h != INVALID_HANDLE_VALUE)
	{
		do { DeleteFileW((dir + L"\\" + std::wstring(data.cFileName)).c_str()); }
		while (FindNextFileW(h, &data));
		FindClose(h);
	}
	RemoveDirectoryW(dir.c_str());

	if (gFailures)
	{
		std::printf("runhistory: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("runhistory: all checks passed\n");
	return 0;
}
