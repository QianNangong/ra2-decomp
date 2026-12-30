// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "savefields.h"
#include <algorithm>
#include "astar.h"
#include "swizzle.h"
#include "globals.h"
#include "geometry.h"
#include "tiberium.h"
#include "_map.h"
#include "animtype.h"
#include "ccini.h"
#include "cell.h"
#include "findmake.h"
#include "incdec.h"
#include "overtype.h"
#include "priority.h"
#include "scenario.h"
#include "sun.h"
#include "tracker.h"
#define MAX_SPREAD_DELAY	50
#define MAX_GROWTH_DELAY	50

// SYNTHETIC: GAMEMD 0x00721430 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x00721460 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x00721480 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x007214A0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x007214C0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x007214E0 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00721500 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00721540 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00721570 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x007215A0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x007215D0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x007215E0 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00721600 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00721620 SYMBOL
// _$E43

DynamicVectorClass<TiberiumClass *> Tiberiums;

// SYNTHETIC: GAMEMD 0x00721640 SYMBOL
// _$E99
// SYNTHETIC: GAMEMD 0x00721680 SYMBOL
// _$E97

// FUNCTION: GAMEMD 0x007216C0
TiberiumClass::TiberiumClass(char const * ininame) :
	BASECLASS(ininame),
	HeapID(TIBERIUM_NONE),
	SpreadPercentage(0.1),
	GrowthPercentage(0.1),
	SpreadDelay(0),
	GrowthDelay(0),
	CreditValue(0),
	Power(0),
	Color(0),
	Debris(),
	Overlay(NULL),
	FrameCount(0),
	Variety(0),
	RampVariety(0),
	SpreadCount(0),
	SpreadQueue(NULL),
	SpreadState(NULL),
	SpreadNodes(NULL),
	SpreadTimer(),
	GrowthCount(0),
	GrowthQueue(NULL),
	GrowthState(NULL),
	GrowthNodes(NULL),
	GrowthTimer()
{
	HeapID = (TiberiumType)Tiberiums.Count();
	Tiberiums.Add(this);
	Debris.Clear();
	AbstractTypePtrTracker.Add(this);
}

// FUNCTION: GAMEMD 0x00721880
TiberiumClass::~TiberiumClass(void)
{
	Detach_This_From_All(this);
	AbstractTypePtrTracker.Delete(this);
	Tiberiums.Delete(this);

	delete [] SpreadNodes;
	SpreadNodes = NULL;

	delete [] SpreadState;
	SpreadState = NULL;

	if (SpreadQueue) {
		delete SpreadQueue;
	}
	SpreadQueue = NULL;

	if (GrowthQueue) {
		GrowthQueue->Clear();
		delete GrowthQueue;
		GrowthQueue = NULL;
	}

	if (GrowthNodes) {
		delete [] GrowthNodes;
		GrowthNodes = NULL;
	}

	if (GrowthState) {
		delete [] GrowthState;
		GrowthState = NULL;
	}

	GrowthCount = 0;
}

// FUNCTION: GAMEMD 0x00721A50
bool TiberiumClass::Read_INI(CCINIClass & ini)
{
	ini.Reset();
	if (BASECLASS::Read_INI(ini)) {

		SpreadDelay = ini.Get_Int(IniName, "Spread", SpreadDelay);
		SpreadPercentage = ini.Get_Float(IniName, "SpreadPercentage", SpreadPercentage);
		GrowthDelay = ini.Get_Int(IniName, "Growth", GrowthDelay);
		GrowthPercentage = ini.Get_Float(IniName, "GrowthPercentage", GrowthPercentage);
		CreditValue = ini.Get_Int(IniName, "Value", CreditValue);
		Power = ini.Get_Int(IniName, "Power", Power);
		Color = ini.Get_Scheme_Index(IniName, "Color", Color);
		Debris = TGet_TypeList<AnimTypeClass>(ini, IniName, "Debris", Debris);

		switch (ini.Get_Int(IniName, "Image", -1)) {
			case -1:
				break;

			case 2:
				Overlay = OverlayTypes[OVERLAY_LARGE_TIBERIUM01];
				Variety = FrameCount = 12;
				return(true);

			case 3:
				Overlay = OverlayTypes[OVERLAY_TIBERIUM2_01];
				FrameCount = 12;
				RampVariety = 8;
				Variety = 12;
				break;

			case 4:
				Overlay = OverlayTypes[OVERLAY_TIBERIUM3_01];
				FrameCount = 12;
				RampVariety = 8;
				Variety = 12;
				break;

			case 0:
			case 1:
			default:
				Overlay = OverlayTypes[OVERLAY_TIBERIUM01];
				FrameCount = 12;
				RampVariety = 8;
				Variety = 12;
				break;
		}

		return(true);
	}
	return(false);
}

// FUNCTION: GAMEMD 0x00721D10
bool TiberiumClass::Process(CCINIClass & ini)
{
	char buffer[24];
	int count = ini.Entry_Count("Tiberiums");
	for (int i = 0; i < count; i++) {
		char const * index = ini.Get_Entry("Tiberiums", i);
		if (ini.Get_String("Tiberiums", index, "", buffer, sizeof(buffer)) > 0) {
			int tibindex = atoi(index);
			TiberiumClass * tib;
			if (tibindex < Tiberiums.Count()) {
				tib = Tiberiums[tibindex];
			} else {
				tib = new TiberiumClass(buffer);
			}
			tib->Read_INI(ini);
		}
	}
	return(true);
}

// FUNCTION: GAMEMD 0x00721DC0
void TiberiumClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(SpreadDelay);
	crc(GrowthDelay);
	crc(CreditValue);
	crc(Power);
	crc(Color);
	crc(FrameCount);
	crc(Variety);
}

// FUNCTION: GAMEMD 0x00721E40
HRESULT STDMETHODCALLTYPE TiberiumClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_TiberiumClass;
	return(S_OK);
}

namespace {
// Packed heap indexes refer to the playable diamond, whereas Array uses
// rectangular coordinates. Validate both before touching either array.
int ResourceIndex(const Cell &cell)
{
	if (unsigned(cell.X) >= MAP_CELL_W || unsigned(cell.Y) >= MAP_CELL_H) return -1;
	const int slot = cell.X + cell.Y * MAP_CELL_W;
	if (slot >= Map.Array.Length() || !Map.Array[slot]) return -1;
	const int index = Map_Cell_Index(cell);
	return index >= 0 && index < Map_Cell_Count() ? index : -1;
}

// The queue's live count shrinks when a node is popped. The node pool's
// insertion cursor does not. Guard the latter on every insertion path.
void Enqueue(const Cell &cell, int index, float score, PriorityQueueClass<CellNode> *queue,
	CellNode *nodes, int &cursor, bool *state)
{
	if (index < 0 || state[index] || cursor >= Map_Cell_Count()) return;
	auto &node = nodes[cursor];
	node.Element = cell;
	node.Score = score;
	if (queue->Insert(node)) {
		++cursor;
		state[index] = true;
	}
}

// The heap order (including ties), per-cell flags and the insertion cursor
// affect which cells advance and which random numbers the next frame consumes.
bool SaveQueue(IStream *stream, const int count, PriorityQueueClass<CellNode> *queue, CellNode *nodes, bool *state)
{
	const int capacity = Map_Cell_Count();
	if (capacity < 0 || capacity > save::MaxEntries || count < 0 || count > capacity) return false;
	if (FAILED(save::Write(stream, queue != nullptr))) return false;
	if (!queue) return !count && !state && !nodes;
	return SUCCEEDED(save::WriteArray(stream, state, capacity)) &&
		SUCCEEDED(save::WriteArray(stream, nodes, count)) && queue->Save(stream, nodes, count);
}

bool LoadQueue(IStream *stream, const int count, PriorityQueueClass<CellNode> *&queue, CellNode *&nodes, bool *&state)
{
	const int capacity = Map_Cell_Count();
	if (capacity < 0 || capacity > save::MaxEntries || count < 0 || count > capacity) return false;
	bool present = false;
	if (FAILED(save::Read(stream, present))) return false;
	if (!present) return count == 0;
	state = new bool[capacity];
	nodes = new CellNode[capacity];
	queue = new PriorityQueueClass<CellNode>(capacity);
	return SUCCEEDED(save::ReadArray(stream, state, capacity)) &&
		SUCCEEDED(save::ReadArray(stream, nodes, count)) && queue->Load(stream, nodes, count);
}
}

// FUNCTION: GAMEMD 0x00721E80
HRESULT STDMETHODCALLTYPE TiberiumClass::Load(IStream * stream)
{
	Clear_Spread();
	Clear_Growth();
	Debris.Clear();

	HRESULT result = BASECLASS::Load(stream);
	if (SUCCEEDED(result)) {
		Swizzle_Pointer(&Overlay);

		Debris.Load(stream);
		for (int i = 0; i < Debris.Count(); i++) {
			Swizzle_Pointer(&Debris[i]);
		}

		if (!LoadQueue(stream, SpreadCount, SpreadQueue, SpreadNodes, SpreadState) ||
			!LoadQueue(stream, GrowthCount, GrowthQueue, GrowthNodes, GrowthState))
			return save::Error(stream);
	}
	return(result);
}

// FUNCTION: GAMEMD 0x007220A0
HRESULT STDMETHODCALLTYPE TiberiumClass::GetSizeMax(ULARGE_INTEGER *pcbSize)
{
	HRESULT res = BASECLASS::GetSizeMax(pcbSize);
	if (SUCCEEDED(res)) {
		pcbSize->u.LowPart += sizeof(int) + (Debris.Count() * sizeof(Debris[0]));
		res = S_OK;
	}
	return(res);
}

// FUNCTION: GAMEMD 0x007220D0
HRESULT STDMETHODCALLTYPE TiberiumClass::Save(IStream * stream, BOOL cleardirty)
{
	HRESULT result = BASECLASS::Save(stream, cleardirty);
	if (SUCCEEDED(result)) {
		Debris.Save(stream);
		if (!SaveQueue(stream, SpreadCount, SpreadQueue, SpreadNodes, SpreadState) ||
			!SaveQueue(stream, GrowthCount, GrowthQueue, GrowthNodes, GrowthState))
			return save::Error(stream, STG_E_WRITEFAULT);
	}
	return(result);
}

// FUNCTION: GAMEMD 0x00722140
void TiberiumClass::Detach(AbstractClass const * target, bool all)
{
	for (int i = Debris.Count() -1; i >= 0; i--) {
		if (Debris[i] == target) {
			Debris.Delete_Index(i);
		}
	}

	if (Overlay == target) {
		Overlay = NULL;
	}
}

// FUNCTION: GAMEMD 0x007221B0
void TiberiumClass::Tiberium_Spread(void)
{
	if (Scen->IsTibGrowth) {
		for (int i = 0; i < Tiberiums.Count(); i++) {
			if (!Tiberiums[i]->SpreadTimer) {
				Tiberiums[i]->Spread_AI();
				Tiberiums[i]->SpreadTimer = Tiberiums[i]->SpreadDelay;
			}
		}
	}
}


// FUNCTION: GAMEMD 0x00722240
void TiberiumClass::Init_Tiberium_Spread_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++) {
		Tiberiums[i]->Init_Spread();
	}
}

// FUNCTION: GAMEMD 0x00722390
void TiberiumClass::Deinit_Tiberium_Spread_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++) {
		Tiberiums[i]->Clear_Spread();
	}
}

// FUNCTION: GAMEMD 0x00722440
void TiberiumClass::Spread_AI(void)
{
	if (!SpreadQueue || !SpreadQueue->Count() || SpreadPercentage <= 0.00001) return;
	int count = MIN(25, MAX(5, (int)(SpreadQueue->Count() * SpreadPercentage)));
	count = abs(Scen->RandomNumber() % count) + 1;

	for (int attempts = 0; attempts < count; ) {
		auto *node = SpreadQueue->Extract_Min();
		if (!node) break;
		const Cell cell = node->Element;
		const int index = ResourceIndex(cell);
		if (index < 0 || !SpreadState[index]) continue;
		SpreadState[index] = false;
		auto &source = Map[cell];
		if (source.Tiberium_Type_Here() != HeapID) continue;
		int neighbors = 0;
		for (FacingType facing = FACING_N; facing < FACING_COUNT; facing++) {
			if (source.Adjacent_Cell(facing).Can_Tiberium_Germinate(this)) ++neighbors;
		}
		if (!neighbors) continue;
		++attempts;
		// A blocked source used to be put back at the front with priority
		// zero, starving the other cells and eventually exhausting the pool.
		if (source.Spread_Tiberium() && neighbors > 1) Queue_Spread(cell);
	}
}

// FUNCTION: GAMEMD 0x00722770
void TiberiumClass::Init_Spread(void)
{
	Clear_Spread();

	SpreadNodes = new CellNode[Map_Cell_Count()];
	SpreadState = new bool [Map_Cell_Count()];
	SpreadQueue = new PriorityQueueClass<CellNode>(Map_Cell_Count());

	Recalc_Spread();
}

// FUNCTION: GAMEMD 0x007228B0
void TiberiumClass::Recalc_Spread(void)
{
	SpreadCount = 0;
	SpreadQueue->Clear();
	std::fill_n(SpreadState, Map_Cell_Count(), false);
	Map.Reset_Iterator();
	while (auto *cell = Map.Iterate()) {
		if (cell->Tiberium_Type_Here() == HeapID && cell->Can_Tiberium_Spread())
			Enqueue(cell->CellID, ResourceIndex(cell->CellID), 0.0f, SpreadQueue, SpreadNodes, SpreadCount, SpreadState);
	}
}

// FUNCTION: GAMEMD 0x00722A20
void TiberiumClass::Clear_Spread(void)
{
	if (SpreadQueue) {
		SpreadQueue->Clear();
		delete SpreadQueue;
		SpreadQueue = NULL;
	}

	if (SpreadNodes) {
		delete[] SpreadNodes;
		SpreadNodes = NULL;
	}

	if (SpreadState) {
		delete[] SpreadState;
		SpreadState = NULL;
	}

	SpreadCount = 0;
}

// FUNCTION: GAMEMD 0x00722AB0
void TiberiumClass::Clear_Spread_State(Cell const & cell)
{
	const int index = ResourceIndex(cell);
	if (index < 0) return;
	for (int i = 0; i < Tiberiums.Count(); i++) {
		if (Tiberiums[i]->SpreadState) Tiberiums[i]->SpreadState[index] = false;
		if (Tiberiums[i]->GrowthState) Tiberiums[i]->GrowthState[index] = false;
	}
}

// FUNCTION: GAMEMD 0x00722AF0
void TiberiumClass::Queue_Spread(Cell const & cell)
{
	const int index = ResourceIndex(cell);
	if (index < 0 || !SpreadQueue || SpreadState[index] || Map[cell].Tiberium_Type_Here() != HeapID ||
		!Map[cell].Can_Tiberium_Spread()) return;
	if (SpreadCount >= Map_Cell_Count() - 20) Recalc_Spread();
	if (!SpreadState[index]) {
		const float score = float(Frame + Scen->RandomNumber(1, MAX_SPREAD_DELAY));
		Enqueue(cell, index, score, SpreadQueue, SpreadNodes, SpreadCount, SpreadState);
	}
}

// FUNCTION: GAMEMD 0x00722C40
void TiberiumClass::Tiberium_Growth(void)
{
	if (Scen->IsTibGrowth) {
		for (int i = 0; i < Tiberiums.Count(); i++) {
			if (!Tiberiums[i]->GrowthTimer) {
				Tiberiums[i]->Growth_AI();
				Tiberiums[i]->GrowthTimer = Tiberiums[i]->GrowthDelay * (Scen->Special.IsTGrowth ? 0.3 : 1.0);
			}
		}
	}
}

// FUNCTION: GAMEMD 0x00722D00
void TiberiumClass::Init_Tiberium_Growth_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++) {
		Tiberiums[i]->Init_Growth();
	}
}

// FUNCTION: GAMEMD 0x00722E50
void TiberiumClass::Deinit_Tiberium_Growth_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++) {
		Tiberiums[i]->Clear_Growth();
	}
}

// FUNCTION: GAMEMD 0x00722F00
void TiberiumClass::Growth_AI(void)
{
	if (!GrowthQueue || !GrowthQueue->Count() || GrowthPercentage <= 0.00001) return;
	int count = MIN(50, MAX(5, (int)(GrowthQueue->Count() * GrowthPercentage)));
	count = abs(Scen->RandomNumber() % count) + 1;

	for (int i = 0; i < count; ++i) {
		auto *node = GrowthQueue->Extract_Min();
		if (!node) break;
		// Rebuilding a queue can overwrite its backing array, so copy first.
		const Cell cell = node->Element;
		const int index = ResourceIndex(cell);
		if (index < 0 || !GrowthState[index]) continue;
		GrowthState[index] = false;
		auto &source = Map[cell];
		if (source.Tiberium_Type_Here() != HeapID) continue;
		source.Grow_Tiberium();
		if (source.Can_Tiberium_Grow()) Queue_Growth(cell);
		Queue_Spread(cell);
	}
}

// FUNCTION: GAMEMD 0x00723260
void TiberiumClass::Init_Growth(void)
{
	Clear_Growth();

	GrowthNodes = new CellNode[Map_Cell_Count()];
	GrowthState = new bool [Map_Cell_Count()];
	GrowthQueue = new PriorityQueueClass<CellNode>(Map_Cell_Count());

	Recalc_Growth();
}

// FUNCTION: GAMEMD 0x007233A0
void TiberiumClass::Recalc_Growth(void)
{
	GrowthCount = 0;
	GrowthQueue->Clear();
	std::fill_n(GrowthState, Map_Cell_Count(), false);
	Map.Reset_Iterator();
	while (auto *cell = Map.Iterate()) {
		if (cell->Tiberium_Type_Here() == HeapID && cell->Can_Tiberium_Grow())
			Enqueue(cell->CellID, ResourceIndex(cell->CellID), 0.0f, GrowthQueue, GrowthNodes, GrowthCount, GrowthState);
	}
}

// FUNCTION: GAMEMD 0x00723510
void TiberiumClass::Clear_Growth(void)
{
	if (GrowthQueue) {
		GrowthQueue->Clear();
		delete GrowthQueue;
		GrowthQueue = NULL;
	}

	if (GrowthNodes) {
		delete[] GrowthNodes;
		GrowthNodes = NULL;
	}

	if (GrowthState) {
		delete[] GrowthState;
		GrowthState = NULL;
	}

	GrowthCount = 0;
}

// FUNCTION: GAMEMD 0x007235A0
void TiberiumClass::Queue_Growth(Cell const & cell)
{
	const int index = ResourceIndex(cell);
	if (index < 0 || !GrowthQueue || GrowthState[index] || Map[cell].Tiberium_Type_Here() != HeapID ||
		!Map[cell].Can_Tiberium_Grow()) return;
	if (GrowthCount >= Map_Cell_Count() - 20) Recalc_Growth();
	if (!GrowthState[index]) {
		const float score = float(Frame + abs(Scen->RandomNumber() % MAX_GROWTH_DELAY));
		Enqueue(cell, index, score, GrowthQueue, GrowthNodes, GrowthCount, GrowthState);
	}
}

// FUNCTION: GAMEMD 0x007236D0
void TiberiumClass::Post_Load_Game(void)
{
}

// FUNCTION: GAMEMD 0x007236E0
// TiberiumClass::Fetch_Object_Size
// FUNCTION: GAMEMD 0x007236F0
// TiberiumClass::Fetch_RTTI
// FUNCTION: GAMEMD 0x00723700
// TiberiumClass::Fetch_Heap_ID
// SYNTHETIC: GAMEMD 0x00723710
// ??_GTiberiumClass@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x00723730
// ?Clear@?$DynamicVectorClass@PAVTiberiumClass@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x00723760
// ?ID@?$DynamicVectorClass@PAVTiberiumClass@@@@UAEHPBQAVTiberiumClass@@@Z
// TEMPLATE: GAMEMD 0x00723780
// ?GetItem@?$VectorClass@PAVTiberiumClass@@@@UBEPAVTiberiumClass@@H@Z

// TEMPLATE: GAMEMD 0x00723790
// ??8?$VectorClass@PAVTiberiumClass@@@@UBE_NABV0@@Z
// TEMPLATE: GAMEMD 0x007237D0
// ?Resize@?$VectorClass@PAVTiberiumClass@@@@UAE_NHPBQAVTiberiumClass@@@Z
// TEMPLATE: GAMEMD 0x00723880
// ?Clear@?$VectorClass@PAVTiberiumClass@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x007238B0
// ?ID@?$VectorClass@PAVTiberiumClass@@@@UAEHABQAVTiberiumClass@@@Z
// TEMPLATE: GAMEMD 0x007238F0
// ?ID@?$VectorClass@PAVTiberiumClass@@@@UAEHPBQAVTiberiumClass@@@Z

// TEMPLATE: GAMEMD 0x00723910
// ?Resize@?$DynamicVectorClass@PAVTiberiumClass@@@@UAE_NHPBQAVTiberiumClass@@@Z
// TEMPLATE: GAMEMD 0x007239C0
// ?ID@?$DynamicVectorClass@PAVTiberiumClass@@@@UAEHABQAVTiberiumClass@@@Z

// SYNTHETIC: GAMEMD 0x007239F0
// ??_G?$VectorClass@PAVTiberiumClass@@@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x00723A40
// ??_G?$DynamicVectorClass@PAVTiberiumClass@@@@UAEPAXI@Z
