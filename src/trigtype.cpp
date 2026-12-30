// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "globals.h"
#include "geometry.h"
#include "trigtype.h"
#include "_map.h"
#include "_rules.h"
#include "ccini.h"
#include "findmake.h"
#include "house.h"
#include "houstype.h"
#include "incdec.h"
#include "sun.h"
#include "swizzle.h"
#include "taction.h"
#include "teamtype.h"
#include "tevent.h"
#include "tracker.h"
#include "persist.hh"
#include <cstdio>
#include <memory>
#include <vector>

// SYNTHETIC: GAMEMD 0x00726A70 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x00726AA0 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x00726AC0 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x00726AE0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x00726B00 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x00726B20 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00726B40 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00726B80 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00726BB0 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x00726BE0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x00726C10 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x00726C20 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00726C40 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00726C60 SYMBOL
// _$E44

char const * const TriggerTypeClass::INI_NAME = "Triggers";

char const * const TriggerTypeClass::INI_ACTION_NAME = "Actions";

char const * const TriggerTypeClass::INI_EVENT_NAME = "Events";

static char const * PersistentName[3] = {
	"Volatile",
	"Semi-persistant",
	"Persistent"
};

// FUNCTION: GAMEMD 0x00726C80
TriggerTypeClass::TriggerTypeClass(char const * name) :
	BASECLASS(name),
	HeapID(-1),
	_IsEnabled(true),
	IsEnabledOnEasy(true),
	IsEnabledOnMedium(true),
	IsEnabledOnHard(true),
	IsToInherit(false),
	House(NULL),
	LinkedTo(NULL),
	FirstEvent(NULL),
	FirstAction(NULL)
{
	EventActionPtrTracker.Add(this);
	AbstractTypePtrTracker.Add(this);

	HeapID = TriggerTypes.Count();
	TriggerTypes.Add(this);
}

// FUNCTION: GAMEMD 0x00726E00
TriggerTypeClass::~TriggerTypeClass(void)
{
	Detach_This_From_All(this, true);
	TriggerTypes.Delete(this);

	TActionClass * action = FirstAction;
	while (action != NULL) {
		TActionClass * next = action->Next;
		delete action;
		action = next;
	}

	TEventClass * event = FirstEvent;
	while (event != NULL) {
		TEventClass * next = event->Next;
		delete event;
		event = next;
	}

	AbstractTypePtrTracker.Delete(this);
	EventActionPtrTracker.Delete(this);
}

// FUNCTION: GAMEMD 0x00726F50
bool TriggerTypeClass::Is_Cross_Vertical(void) const
{
	bool found = false;
	TEventClass * tevent = FirstEvent;
	while (tevent != NULL) {
		if (tevent->Event == TEVENT_CROSS_VERTICAL) {
			found = true;
			break;
		}
		tevent = tevent->Next;
	}
	return(found);
}

// FUNCTION: GAMEMD 0x00726F80
bool TriggerTypeClass::Is_Cross_Horizontal(void) const
{
	bool found = false;
	TEventClass * tevent = FirstEvent;
	while (tevent != NULL) {
		if (tevent->Event == TEVENT_CROSS_HORIZONTAL) {
			found = true;
			break;
		}
		tevent = tevent->Next;
	}
	return(found);
}

// FUNCTION: GAMEMD 0x00726FB0
bool TriggerTypeClass::Is_Enters_Zone(void) const
{
	bool found = false;
	TEventClass * tevent = FirstEvent;
	while (tevent != NULL) {
		if (tevent->Event == TEVENT_ENTERS_ZONE) {
			found = true;
			break;
		}
		tevent = tevent->Next;
	}
	return(found);
}

// FUNCTION: GAMEMD 0x00726FE0
bool TriggerTypeClass::Is_Allow_Win(void) const
{
	bool found = false;
	TActionClass * taction = FirstAction;
	while (taction != NULL) {
		if (taction->Action == TACTION_ALLOWWIN) {
			found = true;
			break;
		}
		taction = taction->Next;
	}
	return(found);
}

// FUNCTION: GAMEMD 0x00727010
bool TriggerTypeClass::Is_Linked_To_Global(int global) const
{
	bool found = false;
	TEventClass * event = FirstEvent;
	while (event != NULL) {
		if ((event->Event == TEVENT_GLOBAL_SET || event->Event == TEVENT_GLOBAL_CLEAR) && event->Data.Value == global) {
			found = true;
			break;
		}
		event = event->Next;
	}
	return(found);
}

// FUNCTION: GAMEMD 0x00727050
bool TriggerTypeClass::Is_Linked_To_Local(int local) const
{
	bool found = false;
	TEventClass * event = FirstEvent;
	while (event != NULL) {
		if ((event->Event == TEVENT_LOCAL_SET || event->Event == TEVENT_LOCAL_CLEAR) && event->Data.Value == local) {
			found = true;
			break;
		}
		event = event->Next;
	}
	return(found);
}

// FUNCTION: GAMEMD 0x00727090
void TriggerTypeClass::Detach(AbstractClass const * target, bool all)
{
	if (LinkedTo != NULL && LinkedTo == target) {
		LinkedTo = LinkedTo->LinkedTo;
	}

	TActionClass * taction = FirstAction;
	while (taction != NULL) {
		taction->Detach(target);
		taction = taction->Next;
	}
	if (FirstAction == target) {
		FirstAction = FirstAction->Next;
	}

	TEventClass * tevent = FirstEvent;
	while (tevent != NULL) {
		tevent->Detach(target);
		tevent = tevent->Next;
	}
	if (FirstEvent == target) {
		FirstEvent = FirstEvent->Next;
	}
}

// FUNCTION: GAMEMD 0x00727120
TriggerTypeClass * TriggerTypeClass::From_Name(char const * name)
{
	if (name != NULL) {
		for (int index = 0; index < TriggerTypes.Count(); index++) {
			if (stricmp(TriggerTypes[index]->IniName, name) == 0 || stricmp(TriggerTypes[index]->GivenName, name) == 0) {
				return(TriggerTypes[index]);
			}
		}
	}
	return(NULL);
}


// FUNCTION: GAMEMD 0x00727190
PersistentType Persistence_From_Name(char const * name)
{
	for (int index = 0; index < ARRAY_SIZE(PersistentName); index++) {
		if (stricmp(name, PersistentName[index]) == 0) {
			return(PersistentType(index));
		}
	}
	return(VOLATILE);
}

// FUNCTION: GAMEMD 0x007271D0
char const * Name_From_Persistence(PersistentType pers)
{
	return(PersistentName[pers]);
}

// FUNCTION: GAMEMD 0x007271E0
AttachType TriggerTypeClass::Attaches_To(void) const
{
	AttachType attach = ATTACH_NONE;
	TEventClass * tevent = FirstEvent;
	while (tevent != NULL) {
		attach = AttachType(attach | ::Attaches_To(tevent->Event));
		tevent = tevent->Next;
	}
	TActionClass * taction = FirstAction;
	while (taction != NULL) {
		attach = AttachType(attach | ::Attaches_To(taction->Action));
		taction = taction->Next;
	}

	if (LinkedTo != NULL) {
		return(AttachType(attach | LinkedTo->Attaches_To()));
	}
	return(attach);
}

// FUNCTION: GAMEMD 0x00727240
bool TriggerTypeClass::Read_INI(CCINIClass & ini)
{
	ini.Reset();
	IniText::Tokens fields(ini.Get_Value(INI_NAME, IniName));
	const char *owner = fields.Next();
	const char *link = fields.Next();
	const char *name = fields.Next();
	if (!owner || !link || !name) return false;

	const HousesType type = stricmp(owner, "<none>") ? HouseTypeClass::From_Name(owner) : HOUSE_FIRST;
	if (type < HOUSE_FIRST || type >= HouseTypes.Count()) return false;

	// Install only complete lists. A short line must not leave a partially
	// initialized action reachable by the scenario, or spin on a negative count.
	std::vector<std::unique_ptr<TEventClass>> events;
	std::vector<std::unique_ptr<TActionClass>> actions;
	IniText::Tokens event_fields(ini.Get_Value(INI_EVENT_NAME, IniName));
	IniText::Tokens action_fields(ini.Get_Value(INI_ACTION_NAME, IniName));
	int count;
	if (!event_fields.Empty()) {
		if (!event_fields.Integer(count) || count < 0) return false;
		for (int i = 0; i < count; ++i) {
			auto event = std::make_unique<TEventClass>();
			if (!event->Read_INI(event_fields)) return false;
			events.push_back(std::move(event));
		}
	}
	if (!action_fields.Empty()) {
		if (!action_fields.Integer(count) || count < 0) return false;
		for (int i = 0; i < count; ++i) {
			auto action = std::make_unique<TActionClass>();
			if (!action->Read_INI(action_fields)) return false;
			actions.push_back(std::move(action));
		}
	}

	House = HouseTypes[type];
	LinkedTo = TFind_Or_Make<TriggerTypeClass>(link, TriggerTypes);
	GivenName = name;
	int flag;
	IsEnabled = fields.Integer(flag) && flag == 0;
	IsEnabledOnEasy = fields.Integer(flag) && flag != 0;
	IsEnabledOnMedium = fields.Integer(flag) && flag != 0;
	IsEnabledOnHard = fields.Integer(flag) && flag != 0;
	if (fields.Integer(flag) && flag != 0) Set_To_Inherit(true);

	while (FirstEvent) {
		auto *event = FirstEvent;
		FirstEvent = event->Next;
		delete event;
	}
	while (FirstAction) {
		auto *action = FirstAction;
		FirstAction = action->Next;
		delete action;
	}
	for (auto &event : events) {
		event->Next = FirstEvent;
		FirstEvent = event.release();
	}
	TActionClass **tail = &FirstAction;
	for (auto &action : actions) {
		*tail = action.release();
		tail = &(*tail)->Next;
	}
	return true;
}

// FUNCTION: GAMEMD 0x007275D0
void TriggerTypeClass::Read_All(CCINIClass & ini)
{
	int len = ini.Entry_Count(INI_NAME);
	for (int index = 0; index < len; index++) {
		char const * entry = ini.Get_Entry(INI_NAME, index);
		TriggerTypeClass * trigger = Find_Or_Make(entry);
		trigger->Read_INI(ini);
	}
}

// FUNCTION: GAMEMD 0x007276A0
bool TriggerTypeClass::Write_INI(CCINIClass & ini) const
{
	std::string buffer;

	IniText::Append(buffer, "%s,%s,%s,%d,%d,%d,%d,%d",
		(House != NULL) ? (char const *)House->IniName : "<none>",
		(LinkedTo != NULL) ? (char const *)LinkedTo->IniName : "<none>",
		(char const *)GivenName,
		IsEnabled ? 0 : 1,
		IsEnabledOnEasy ? 1 : 0,
		IsEnabledOnMedium ? 1 : 0,
		IsEnabledOnHard ? 1 : 0,
		IsToInherit ? 1 : 0);

	if (!ini.Put_String(INI_NAME, IniName, buffer.c_str())) return false;

	// Read_INI prepends events, so emit them tail first to round trip the order.
	std::vector<const TEventClass *> events;
	for (auto *event = FirstEvent; event; event = event->Next) events.push_back(event);
	buffer = std::to_string(events.size());
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		buffer += ',';
		(*it)->Build_INI_Entry(buffer);
	}
	if (!ini.Put_String(INI_EVENT_NAME, IniName, buffer.c_str())) return false;

	int count = 0;
	for (auto *action = FirstAction; action; action = action->Next) ++count;
	buffer = std::to_string(count);
	for (auto *action = FirstAction; action; action = action->Next) {
		buffer += ',';
		action->Build_INI_Entry(buffer);
	}
	return ini.Put_String(INI_ACTION_NAME, IniName, buffer.c_str());
}

// FUNCTION: GAMEMD 0x00727880
void TriggerTypeClass::Write_All(CCINIClass & ini)
{
	int index;

	int numtypes = ini.Entry_Count(INI_NAME);
	for (index = 0; index < numtypes; index++) {
		char const * entry = ini.Get_Entry(INI_NAME, index);
		char buffer[32];
		ini.Get_String(INI_NAME, entry, "", buffer, sizeof(buffer));
		ini.Clear(buffer);
	}
	ini.Clear(INI_NAME);

	numtypes = ini.Entry_Count(INI_EVENT_NAME);
	for (index = 0; index < numtypes; index++) {
		char const * entry = ini.Get_Entry(INI_EVENT_NAME, index);
		char buffer[32];
		ini.Get_String(INI_NAME, entry, "", buffer, sizeof(buffer));
		ini.Clear(buffer);
	}
	ini.Clear(INI_EVENT_NAME);

	numtypes = ini.Entry_Count(INI_ACTION_NAME);
	for (index = 0; index < numtypes; index++) {
		char const * entry = ini.Get_Entry(INI_ACTION_NAME, index);
		char buffer[32];
		ini.Get_String(INI_NAME, entry, "", buffer, sizeof(buffer));
		ini.Clear(buffer);
	}
	ini.Clear(INI_ACTION_NAME);

	for (index = 0; index < TriggerTypes.Count(); index++) {
		TriggerTypes[index]->Write_INI(ini);
	}
}

// FUNCTION: GAMEMD 0x007279E0
bool TriggerTypeClass::Delete_Action(TActionClass const * taction)
{
	if (FirstAction == taction) {
		FirstAction = taction->Next;
		delete taction;
		return(true);
	}

	TActionClass * tptr = FirstAction;
	while (tptr != NULL) {
		if (tptr->Next == taction) {
			tptr->Next = tptr->Next->Next;
			delete taction;
			return(true);
		}
		tptr = tptr->Next;
	}
	return(false);
}

// FUNCTION: GAMEMD 0x00727A40
bool TriggerTypeClass::Delete_Event(TEventClass const * tevent)
{
	if (FirstEvent == tevent) {
		FirstEvent = tevent->Next;
		delete tevent;
		return(true);
	}

	TEventClass * tptr = FirstEvent;
	while (tptr != NULL) {
		if (tptr->Next == tevent) {
			tptr->Next = tptr->Next->Next;
			delete tevent;
			return(true);
		}
		tptr = tptr->Next;
	}
	return(false);
}

// FUNCTION: GAMEMD 0x00727AA0
TriggerTypeClass * TriggerTypeClass::Find_Or_Make(char const * name)
{
	return(TFind_Or_Make<TriggerTypeClass>(name, TriggerTypes));
}

// FUNCTION: GAMEMD 0x00727B30
void TriggerTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);

	crc(House->Fetch_ID());
	if (LinkedTo != NULL) crc(LinkedTo->Fetch_ID());
	if (FirstEvent != NULL) crc(FirstEvent->Fetch_ID());
	if (FirstAction != NULL) crc(FirstAction->Fetch_ID());
}

// FUNCTION: GAMEMD 0x00727BB0
HRESULT STDMETHODCALLTYPE TriggerTypeClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_TriggerTypeClass;
	return(S_OK);
}

// FUNCTION: GAMEMD 0x00727BF0
HRESULT STDMETHODCALLTYPE TriggerTypeClass::Load(IStream * stream)
{
	HRESULT result = BASECLASS::Load(stream);
	if (SUCCEEDED(result)) {
		Swizzle_Pointer(&LinkedTo);
		Swizzle_Pointer(&FirstEvent);
		Swizzle_Pointer(&FirstAction);
		Swizzle_Pointer(&House);

		result = S_OK;
	}
	return(result);
}

// FUNCTION: GAMEMD 0x00727C80
HRESULT STDMETHODCALLTYPE TriggerTypeClass::Save(IStream * stream, BOOL cleardirty)
{
	return BASECLASS::Save(stream, cleardirty);
}

// FUNCTION: GAMEMD 0x00727CA0
// TriggerTypeClass::Fetch_RTTI
// FUNCTION: GAMEMD 0x00727CB0
// TriggerTypeClass::Fetch_Object_Size
// FUNCTION: GAMEMD 0x00727CC0
// TriggerTypeClass::Fetch_Heap_ID
// SYNTHETIC: GAMEMD 0x00727CD0
// ??_GTriggerTypeClass@@UAEPAXI@Z
