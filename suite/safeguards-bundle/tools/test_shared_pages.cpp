// The text work of the "Shared stash pages" row (plugin/src/shared_pages.h), outside the game:
//   cl /std:c++20 /EHsc /W4 /utf-8 /I ..\plugin\src test_shared_pages.cpp && test_shared_pages.exe [path of a real d2rloader.toml]
#include "shared_pages.h"

#include <cstdio>
#include <fstream>
#include <iterator>

using SkPages::Why;

static int bad = 0, all = 0;

static void Look(const char* name, const std::string& text, Why why, int total = 0) {
	const auto line = SkPages::Find(text);
	const bool ok = line.why == why && (why != Why::Ok || line.Total() == total);
	std::string out = "untouched";
	const Why set = SkPages::Set(text, SkPages::MostPages, out);
	const bool refused = why == Why::Ok || (set == why && out == "untouched");   // what can not be read is never written
	++all;
	if (!ok || !refused) { ++bad; std::printf("BAD   %s: %s, total %d\n", name, SkPages::Text(line.why), line.Total()); }
	else std::printf("ok    %s\n", name);
}
static void Change(const char* name, const std::string& text, int total, const std::string& want, Why why = Why::Ok) {
	std::string out = "untouched";
	const Why got = SkPages::Set(text, total, out);
	++all;
	if (got != why || out != (why == Why::Ok ? want : "untouched")) { ++bad; std::printf("BAD   %s: %s\n", name, SkPages::Text(got)); }
	else std::printf("ok    %s\n", name);
}

int main(int argc, char** argv) {
	const std::string S = "[d2rcore.stash]\n", K = "add_shared_tabs = 94\n";
	// found
	Look("plain", S + K, Why::Ok, 99);
	Look("no line end at the end", S + "add_shared_tabs = 94", Why::Ok, 99);
	Look("no spaces", S + "add_shared_tabs=0", Why::Ok, 5);
	Look("spaces and tabs", " [ d2rcore . stash ] \n\t add_shared_tabs \t=\t 94 \t\n", Why::Ok, 99);
	Look("comment behind the number", S + "add_shared_tabs = 94# old = 5\n", Why::Ok, 99);
	Look("comment line with the key", S + "# add_shared_tabs = 5\n" + K, Why::Ok, 99);
	Look("same key in another section", "[other]\nadd_shared_tabs = 7\n" + S + K + "[last]\nadd_shared_tabs = 8\n", Why::Ok, 99);
	Look("the most the loader takes", S + "add_shared_tabs = 995\n", Why::Ok, 1000);
	Look("a text with the section in it", "a = \"\"\"\n[d2rcore.stash]\nadd_shared_tabs = 3\n\"\"\"\n" + S + K, Why::Ok, 99);
	Look("a list over several lines", "a = [\n \"[d2rcore.stash]\", # ]\n 1\n]\n" + S + K, Why::Ok, 99);
	Look("escaped quote before", "a = \"x\\\" # [\"\nb = 'c:\\'\n" + S + K, Why::Ok, 99);
	// refused
	Look("empty file", "", Why::NoSection);
	Look("section missing", "[d2rcore.gold]\n" + K, Why::NoSection);
	Look("section twice", S + K + S, Why::TwoSections);
	Look("key missing", S + "x = 1\n[b]\n" + K, Why::NoKey);
	Look("key twice", S + K + K, Why::TwoKeys);
	Look("hex", S + "add_shared_tabs = 0x5E\n", Why::NotPlain);
	Look("underscore", S + "add_shared_tabs = 1_0\n", Why::NotPlain);
	Look("quotes", S + "add_shared_tabs = \"94\"\n", Why::NotPlain);
	Look("plus", S + "add_shared_tabs = +94\n", Why::NotPlain);
	Look("minus", S + "add_shared_tabs = -1\n", Why::NotPlain);
	Look("fraction", S + "add_shared_tabs = 94.0\n", Why::NotPlain);
	Look("zero in front", S + "add_shared_tabs = 094\n", Why::NotPlain);
	Look("list", S + "add_shared_tabs = [94]\n", Why::NotPlain);
	Look("far too long", S + "add_shared_tabs = 99999999999999999999\n", Why::NotPlain);
	Look("no value", S + "add_shared_tabs =\n", Why::Broken);
	Look("only inside a long text", S + "a = '''\n" + K + "'''\n", Why::NoKey);
	Look("long text without an end", S + K + "a = \"\"\"\nx\n", Why::Broken);
	Look("dotted key in [d2rcore]", "[d2rcore]\nstash.add_shared_tabs = 94\n", Why::Unusual);
	Look("dotted key at the top", "d2rcore.stash.add_shared_tabs = 94\n", Why::Unusual);
	Look("dotted key beside the section", "d2rcore.stash.add_shared_tabs = 9\n" + S + K, Why::Unusual);
	Look("inline table", "[d2rcore]\nstash = { add_shared_tabs = 94 }\n", Why::Unusual);
	Look("inline table at the top", "d2rcore = { stash = { add_shared_tabs = 94 } }\n", Why::Unusual);
	Look("list of tables", "[[d2rcore.stash]]\n" + K, Why::Unusual);
	Look("key in quotes", S + "\"add_shared_tabs\" = 94\n", Why::Unusual);
	Look("section in quotes", "[d2rcore.\"stash\"]\n" + K, Why::Unusual);
	Look("the key as a section", S + K + "[d2rcore.stash.add_shared_tabs]\n", Why::Unusual);
	Look("a line that is no setting", S + K + "hello\n", Why::Broken);
	Look("zero bytes (UTF-16)", std::string("[\0d\0", 4) + S + K, Why::Broken);
	Look("bigger than 1 MB", S + K + "#" + std::string(1024 * 1024, 'x') + "\n", Why::TooBig);
	// changed
	Change("94 -> 994", S + K, 999, S + "add_shared_tabs = 994\n");
	Change("CRLF", "[d2rcore.stash]\r\nadd_shared_tabs = 94\r\nb = 1\r\n", 999, "[d2rcore.stash]\r\nadd_shared_tabs = 994\r\nb = 1\r\n");
	Change("mixed line ends", "a = 1\r\n[d2rcore.stash]\nadd_shared_tabs = 94\r\nb = 1\n", 200, "a = 1\r\n[d2rcore.stash]\nadd_shared_tabs = 195\r\nb = 1\n");
	Change("BOM", "\xEF\xBB\xBF[d2rcore.stash]\nadd_shared_tabs = 0\n", 6, "\xEF\xBB\xBF[d2rcore.stash]\nadd_shared_tabs = 1\n");
	Change("comment and spaces stay", S + "\tadd_shared_tabs   =  94   # mine \n\n\n", 999, S + "\tadd_shared_tabs   =  994   # mine \n\n\n");
	Change("last line without an end", "[a]\nb = 1\n[d2rcore.stash]\nadd_shared_tabs = 94", 999, "[a]\nb = 1\n[d2rcore.stash]\nadd_shared_tabs = 994");
	Change("999 -> 505 refused", S + "add_shared_tabs = 994\n", 505, "", Why::Fewer);
	Change("the same number refused", S + K, 99, "", Why::Fewer);
	Change("more than 999 refused", S + K, 1000, "", Why::TooMany);
	Change("1000 in the file stays", S + "add_shared_tabs = 995\n", 999, "", Why::Fewer);
	// the copies of the file: five stay, never without the one made just now
	const auto copies = [](const char* name, const std::vector<std::wstring>& ours, const std::wstring& fresh, const std::vector<std::wstring>& gone) {
		++all;
		if (SkPages::OldCopies(ours, fresh) != gone) { ++bad; std::printf("BAD   %s\n", name); }
		else std::printf("ok    %s\n", name);
	};
	copies("five copies: all stay", {L"1", L"2", L"3", L"4", L"5"}, L"5", {});
	copies("seven copies: the two oldest go", {L"3", L"7", L"1", L"6", L"2", L"5", L"4"}, L"7", {L"1", L"2"});
	copies("five copies with later dates: the new one stays", {L"2027", L"2030a", L"2030b", L"2030c", L"2030d", L"2030e"}, L"2027", {L"2030a"});
	copies("the new one alone", {L"1"}, L"1", {});
	copies("the new one is not in the list", {L"2", L"3", L"4", L"5", L"6", L"7"}, L"1", {L"2"});
	if (argc > 1) {
		std::ifstream f(argv[1], std::ios::binary);
		const std::string text(std::istreambuf_iterator<char>(f), {});
		const auto line = SkPages::Find(text);
		std::string out;
		const Why why = SkPages::Set(text, SkPages::MostPages, out);
		std::size_t same = 0;
		while (same < text.size() && same < out.size() && text[same] == out[same]) ++same;
		std::printf("%s: %zu bytes, %d pages %s; to 999: %s, %zu bytes, first difference at %zu\n", argv[1], text.size(), line.Total(), SkPages::Text(line.why), why == Why::Ok ? "ok" : SkPages::Text(why), out.size(), same);
	}
	std::printf("%d tests, %d bad\n", all, bad);
	return bad == 0 ? 0 : 1;
}
