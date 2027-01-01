// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#include "always.h"
#include "savearchive.h"
#include "savepath.h"
#include "savefields.h"
#include "saverefs.h"
#include "savever.h"
#include "priority.h"
#include "swizzle.h"
#include "typelist.h"

#include <cstdio>
#include <cwchar>
#include <cstring>

namespace {

#define CHECK(expression) do { if (!(expression)) { \
	std::fprintf(stderr, "Check failed at line %d (%s)\n", __LINE__, #expression); return false; \
} } while (false)
#define OK(expression) CHECK((expression) == S_OK)

struct Node {
	int number;
	Node *peer;
};

struct Item {
	float Score;
	bool operator<(const Item &other) const { return Score < other.Score; }
};

void SetMetadata(SaveVersionInfo &info)
{
	info.Set_Scenario_Description(L"遭遇战 – Загрузка");
	info.Set_Player_House(L"盟军");
	info.Set_Campaign_Number(-1);
	info.Set_Scenario_Number(13);
	info.Set_Game_Type(1);
	FILETIME time{0x56667788, 0x01020304};
	info.Set_Last_Time(time);
}

bool Metadata(SaveVersionInfo &info)
{
	CHECK(info.Get_Internal_Version() == save::Version);
	CHECK(info.Get_Campaign_Number() == -1);
	CHECK(info.Get_Game_Type() == 1 && info.Get_Scenario_Number() == 13);
	CHECK(!std::wcscmp(info.Get_Scenario_Description(), L"遭遇战 – Загрузка"));
	CHECK(!std::wcscmp(info.Get_Player_House(), L"盟军"));
	CHECK(info.Get_Last_Time().dwLowDateTime == 0x56667788);
	CHECK(info.Get_Last_Time().dwHighDateTime == 0x01020304);
	return true;
}

bool WriteGame(const char *filename)
{
	Node nodes[] = {{1001, nullptr}, {1002, nullptr}};
	nodes[0].peer = &nodes[1];
	nodes[1].peer = &nodes[0];
	save::Archive out;
	OK(save::WriteCount(&out, 2));
	for (auto &node : nodes) {
		OK(save::WriteID(&out, &node, true));
		OK(save::Write(&out, node.number));
		OK(save::Write(&out, node.peer));
	}
	OK(save::WriteID(&out, nullptr));
	OK(save::Write(&out, true));

	TypeList<int> selections;
	for (int i = 0; i < 35; ++i) CHECK(selections.Add(i * 3));
	selections.Save(&out);
	Item items[] = {{6}, {2}, {3}, {1}};
	PriorityQueueClass<Item> queue(10);
	CHECK(queue.Save(&out, nullptr, 0));
	for (auto &item : items) CHECK(queue.Insert(item));
	CHECK(queue.Extract_Min() == &items[3]);
	CHECK(queue.Save(&out, items, 4));

	OK(out.Status());
	SaveVersionInfo info;
	SetMetadata(info);
	CHECK(out.Publish(filename, info));
	return true;
}

bool ReadGame(const char *filename)
{
	SaveVersionInfo info;
	CHECK(save::Archive::Inspect(filename, info) && Metadata(info));
	save::Archive in;
	CHECK(in.Open(filename, info) && Metadata(info));
	int count = -1;
	OK(save::ReadCount(&in, count, 2));
	CHECK(count == 2);
	// Deliberately reverse allocation order and use a different storage class.
	std::vector<Node> nodes(2);
	for (int i = 1; i >= 0; --i) {
		unsigned id = 0;
		OK(save::ReadID(&in, id, true));
		OK(Swizzler.Here_I_Am(id, &nodes[i]));
		OK(save::Read(&in, nodes[i].number));
		OK(save::Read(&in, nodes[i].peer));
		Swizzle_Pointer(&nodes[i].peer);
	}
	unsigned nullID = 999;
	OK(save::ReadID(&in, nullID));
	CHECK(nullID == 0);
	bool running = false;
	OK(save::Read(&in, running));
	CHECK(running);
	TypeList<int> selections;
	selections.Load(&in);
	CHECK(selections.Count() == 35);
	for (int i = 0; i < 35; ++i) CHECK(selections[i] == i * 3);

	Item items[] = {{6}, {2}, {3}, {1}};
	PriorityQueueClass<Item> queue(10);
	CHECK(queue.Load(&in, nullptr, 0));
	CHECK(queue.Count() == 0);
	CHECK(queue.Load(&in, items, 4));
	CHECK(queue.Count() == 3);
	CHECK(queue.Extract_Min() == &items[1]);
	CHECK(queue.Extract_Min() == &items[2]);
	CHECK(queue.Extract_Min() == &items[0]);

	CHECK(in.Finished());
	OK(Swizzler.Reset());
	CHECK(nodes[0].number == 1002 && nodes[1].number == 1001);
	CHECK(nodes[0].peer == &nodes[1] && nodes[1].peer == &nodes[0]);
	int extra = 0;
	CHECK(FAILED(save::Read(&in, extra)));
	CHECK(!in.Finished() && FAILED(in.Status()));
	return true;
}

bool Errors(const char *filename)
{
	SaveVersionInfo info;
	SetMetadata(info);
	save::Archive overflow, nonexistent, duplicate, bad, locked;
	int number = 7;
	CHECK(FAILED(save::WriteCount(&overflow, -1)));
	CHECK(FAILED(save::Write(&overflow, number)));
	CHECK(!overflow.Publish(filename, info));
	OK(nonexistent.PutID(&number, false));
	CHECK(!nonexistent.Publish(filename, info));
	CHECK(FAILED(nonexistent.Status()));
	OK(duplicate.PutID(&number, true));
	OK(duplicate.PutID(&number, true));
	CHECK(!duplicate.Publish(filename, info));
	CHECK(FAILED(duplicate.Status()));
	CHECK(FAILED(save::WriteCount(&bad, save::MaxEntries + 1)));

	// Simulate an interrupted list and a broken ID after the first valid entry.
	// No in-progress reference may be observed as a process address.
	save::Archive tooShort, incomplete;
	DynamicVectorClass<int *> refs;
	OK(save::WriteCount(&tooShort, save::MaxEntries));
	CHECK(tooShort.BeginRestore() && FAILED(save::ReadReferences(&tooShort, refs)));
	CHECK(!refs.Count());
	OK(save::WriteCount(&incomplete, 2));
	OK(save::WriteID(&incomplete, &number));
	OK(save::Write(&incomplete, 1u));
	OK(save::WriteID(&incomplete, &number, true));
	CHECK(incomplete.BeginRestore() && FAILED(save::ReadReferences(&incomplete, refs)));
	CHECK(refs.Count() == 2 && !refs[0] && !refs[1]);
	Swizzler.Discard();

	// A sharing conflict at replacement time must preserve the previous file.
	HANDLE hold = CreateFileA(save::Path(filename).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	CHECK(hold != INVALID_HANDLE_VALUE);
	OK(save::Write(&locked, 42));
	CHECK(!locked.Publish(filename, info));
	CHECK(FAILED(locked.Status()));
	CHECK(CloseHandle(hold));
	CHECK(ReadGame(filename));
	save::Archive rollback;
	OK(rollback.PutID(&number, false));
	OK(rollback.PutID(&number, true));
	OK(save::Write(&rollback, number));
	CHECK(rollback.BeginRestore());
	unsigned ref = 0, definition = 0;
	int restored = 0;
	OK(rollback.GetID(ref, false));
	OK(rollback.GetID(definition, true));
	OK(save::Read(&rollback, restored));
	CHECK(rollback.Finished() && restored == number && ref == 1 && definition == 1);

	Item items[] = {{1}, {2}};
	PriorityQueueClass<Item> pending(4);
	save::Archive invalidQueue;
	OK(save::WriteCount(&invalidQueue, 2));
	OK(save::WriteCount(&invalidQueue, 0));
	OK(save::WriteCount(&invalidQueue, 0));
	CHECK(invalidQueue.BeginRestore());
	CHECK(!pending.Load(&invalidQueue, items, 2) && pending.Count() == 0);
	CHECK(pending.Insert(items[0]) && pending.Insert(items[0]));
	save::Archive duplicateQueue;
	CHECK(!pending.Save(&duplicateQueue, items, 2));

	int *a = nullptr, *b = nullptr;
	OK(Swizzler.Request(1, &a));
	OK(Swizzler.Request(2, &b));
	OK(Swizzler.Here_I_Am(1, &number));
	CHECK(FAILED(Swizzler.Reset()) && !a && !b);
	OK(Swizzler.Here_I_Am(1, &number));
	CHECK(FAILED(Swizzler.Here_I_Am(1, &number)));
	CHECK(FAILED(Swizzler.Reset()));
	CHECK(FAILED(Swizzler.Request(save::MaxEntries + 1, &b)));
	Swizzler.Discard();
	OK(Swizzler.Reset());
	return true;
}

bool Reject(const char *filename, const char *mode)
{
	SaveVersionInfo info;
	save::Archive archive;
	if (!std::strcmp(mode, "reject")) {
		CHECK(!archive.Open(filename, info));
	} else if (!std::strcmp(mode, "reject-header")) {
		CHECK(!save::Archive::Inspect(filename, info) && !archive.Open(filename, info));
	} else if (!std::strcmp(mode, "reject-path")) {
		CHECK(!save::Archive::Inspect(filename, info) && !archive.Open(filename, info));
		OK(save::Write(&archive, 1234));
		CHECK(!archive.Publish(filename, info));
	} else if (!std::strcmp(mode, "reject-count")) {
		int count = 10;
		CHECK(archive.Open(filename, info));
		CHECK(FAILED(save::ReadCount(&archive, count)));
		CHECK(count == 0 && FAILED(archive.Status()));
	} else return false;
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc != 4) return 2;
	Edition::Initialize(nullptr, argc, argv);
	if (!std::strcmp(argv[1], "write")) return WriteGame(argv[2]) ? 0 : 1;
	if (!std::strcmp(argv[1], "read")) return ReadGame(argv[2]) && Errors(argv[2]) ? 0 : 1;
	return Reject(argv[2], argv[1]) ? 0 : 1;
}
