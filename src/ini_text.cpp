// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "ini.h"
#include "cstraw.h"
#include "trim.h"
#include "xpipe.h"
#include "xstraw.h"
#include <cctype>
#include <cstring>
#include <cstdlib>

// FUNCTION: GAMEMD 0x005256F0
INIClass::~INIClass(void)
{
	Clear();
}

// FUNCTION: GAMEMD 0x005257C0
bool INIClass::Clear(char const * section, char const * entry)
{
	Reset();
	if (section == NULL) {
		SectionList.Delete();
		SectionIndex.Clear();

		while (TailComment != NULL) {
			free(TailComment->Comment);
			INIComment * next = TailComment->Next;
			delete TailComment;
			TailComment = next;
		}

	} else {
		INISection * secptr = Find_Section(section);
		if (secptr != NULL) {
			if (entry != NULL) {
				INIEntry * entptr = secptr->Find_Entry(entry);
				if (entptr != NULL) {
					secptr->EntryIndex.Remove_Index(entptr->Index_ID());
					delete entptr;
				}
			} else {
				SectionIndex.Remove_Index(secptr->Index_ID());
				delete secptr;
			}
		}
	}

	return(true);
}

// FUNCTION: GAMEMD 0x00525A10
int INIClass::Load(FileClass & file, bool keepcomments)
{
	Reset();
	FileStraw fs(file);
	return(Load(fs, keepcomments));
}

// FUNCTION: GAMEMD 0x00525A60
int INIClass::Load(Straw & ffile, bool keepcomments)
{
	Reset();

	bool end_of_file = false;
	std::string line;
	char *buffer = nullptr;

	INIComment * rootcomment = NULL;
	INIComment * currentcomment = NULL;
	INIComment * nextcomment = NULL;

	bool merge = false;
	if (Section_Count() > 0) {
		merge = true;
		keepcomments = false;
	}

	CacheStraw file;
	file.Get_From(ffile);
	auto read_line = [&]() {
		const int length = IniText::ReadLine(file, line, end_of_file);
		buffer = line.data();
		return length;
	};

	while (!end_of_file) {
		read_line();
		if (end_of_file) {
			if (keepcomments) {
				TailComment = rootcomment;
				return(true);
			}

			while (rootcomment != NULL) {
				free(rootcomment->Comment);
				INIComment * next = rootcomment->Next;
				delete rootcomment;
				rootcomment = next;
			}
			return(false);
		}
		if (Is_A_Section(buffer)) break;

		if (keepcomments) {
			nextcomment = new INIComment;
			if (nextcomment == NULL) {
				keepcomments = false;
			}
		}

		if (keepcomments) {
			if (currentcomment) {
				currentcomment->Next = nextcomment;
				currentcomment = nextcomment;
			} else {
				currentcomment = nextcomment;
				rootcomment = nextcomment;
			}
			currentcomment->Comment = strdup(buffer);
		}
	}

	if (merge) {

		while (!end_of_file) {

			std::string section;
			strtrim(buffer);

			if (buffer[0] == '[') {
				char * ptr = strchr(buffer, ']');
				if (ptr != NULL) *ptr = '\0';
				section = buffer + 1;
			}

			while (!end_of_file) {

				int len = read_line();
				if (Is_A_Section(buffer)) break;

				Strip_Comments(buffer);
				if (len == 0 || buffer[0] == ';' || buffer[0] == '=') continue;

				char * divider = strchr(buffer, '=');
				if (!divider) continue;

				*divider++ = '\0';
				strtrim(buffer);
				if (!strlen(buffer)) continue;

				strtrim(divider);
				if (!strlen(divider)) continue;

				if (Put_String(section.c_str(), buffer, divider) == false) {
					return(false);
				}
			}
		}

	} else {

		while (TailComment != NULL) {
			free(TailComment->Comment);
			INIComment * next = TailComment->Next;
			delete TailComment;
			TailComment = next;
		};

		while (!end_of_file) {

			strtrim(buffer);
			if (buffer[0] == '[') {
				char * ptr = strchr(buffer, ']');
				if (ptr != NULL) *ptr = '\0';
			} else {
				buffer[0] = '\0';
				buffer[1] = '\0';
			}

			INISection * secptr = new INISection(strdup(buffer + 1), rootcomment);

			if (secptr == NULL) {
				while (rootcomment != NULL) {
					free(rootcomment->Comment);
					INIComment * next = rootcomment->Next;
					delete rootcomment;
					rootcomment = next;
				};
				currentcomment = NULL;

				Clear();
				return(false);
			}

			currentcomment = NULL;
			rootcomment = NULL;

			while (!end_of_file) {

				int len = read_line();
				if (end_of_file) break;
				if (Is_A_Section(buffer)) break;

				if (keepcomments) {
					nextcomment = new INIComment;
					if (nextcomment == NULL) {
						keepcomments = false;
					}
				}

				if (keepcomments) {
					if (currentcomment) {
						currentcomment->Next = nextcomment;
						currentcomment = nextcomment;
					} else {
						currentcomment = nextcomment;
						rootcomment = nextcomment;
					}

					currentcomment->Comment = strdup(buffer);
				}

				int assign_col = 0;
				int value_col = 0;
				int comment_col = 0;
				char *line_comment = NULL;

				if (keepcomments) {
					line_comment = Scan_Line_For_Columns(buffer, assign_col, value_col, comment_col);
					if (line_comment != NULL) {
						line_comment = strdup(line_comment);
					}
				}

				Strip_Comments(buffer);
				if (len == 0 || buffer[0] == ';' || buffer[0] == '=') {
					free(line_comment);
					continue;
				}

				char * divider = strchr(buffer, '=');
				if (!divider) {
					free(line_comment);
					continue;
				}

				*divider++ = '\0';
				strtrim(buffer);
				if (!strlen(buffer)) {
					free(line_comment);
					continue;
				}

				strtrim(divider);
				if (!strlen(divider)) {
					free(line_comment);
					continue;
				}

				if (keepcomments && (currentcomment != NULL) && (currentcomment->Comment != NULL)) {
					free(currentcomment->Comment);
					currentcomment->Comment = NULL;
				}

				INIEntry * entryptr = new INIEntry(strdup(buffer), strdup(divider), rootcomment, line_comment, comment_col, assign_col, value_col);

				if (entryptr == NULL) {
					free(line_comment);
					while (rootcomment != NULL) {
						free(rootcomment->Comment);
						INIComment * next = rootcomment->Next;
						delete rootcomment;
						rootcomment = next;
					};
					currentcomment = NULL;

					delete secptr;
					Clear();
					return(false);
				}

				currentcomment = NULL;
				rootcomment = NULL;

				secptr->EntryIndex.Add_Index(entryptr->Index_ID(), entryptr);
				secptr->EntryList.Add_Tail(entryptr);
			}

			if (!keepcomments && secptr->EntryList.Is_Empty()) {
				while (rootcomment != NULL) {
					free(rootcomment->Comment);
					INIComment * next = rootcomment->Next;
					delete rootcomment;
					rootcomment = next;
				};
				currentcomment = NULL;

				delete secptr;
			} else {
				SectionIndex.Add_Index(secptr->Index_ID(), secptr);
				SectionList.Add_Tail(secptr);
			}
		}
	}

	TailComment = rootcomment;

	return(true);
}

// FUNCTION: GAMEMD 0x00526420
int INIClass::Save(FileClass & file) const
{
	const_cast<INIClass *>(this)->Reset();
	FilePipe fp(file);
	return(Save(fp));
}

// FUNCTION: GAMEMD 0x00526470
int INIClass::Save(Pipe & pipe) const
{
	const_cast<INIClass *>(this)->Reset();
	int total = 0;
	char spacebuffer[MAX_LINE_LENGTH];

	memset(spacebuffer, ' ', sizeof(spacebuffer));
	spacebuffer[MAX_LINE_LENGTH - 1] = '\0';

	INISection * secptr = SectionList.First();
	while (secptr && secptr->Is_Valid()) {

		if (total > 0 && secptr->PrefixComment == NULL) {
			total += pipe.Put("\r\n", strlen("\r\n"));
		}

		INIComment * cmtptr = secptr->PrefixComment;
		while (cmtptr != NULL) {
			if (cmtptr->Comment != NULL) {
				total += pipe.Put(cmtptr->Comment, strlen(cmtptr->Comment));
				total += pipe.Put("\r\n", strlen("\r\n"));
			}
			cmtptr = cmtptr->Next;
		}

		total += pipe.Put("[", 1);
		total += pipe.Put(secptr->Section, strlen(secptr->Section));
		total += pipe.Put("]", 1);
		total += pipe.Put("\r\n", strlen("\r\n"));

		INIEntry * entryptr = secptr->EntryList.First();
		while (entryptr && entryptr->Is_Valid()) {

			INIComment * cmtptr = entryptr->PrefixComment;
			while (cmtptr != NULL) {
				if (cmtptr->Comment != NULL) {
					total += pipe.Put(cmtptr->Comment, strlen(cmtptr->Comment));
					total += pipe.Put("\r\n", strlen("\r\n"));
				}
				cmtptr = cmtptr->Next;
			}

			int entrylen = strlen(entryptr->Entry);
			int valuelen = strlen(entryptr->Value);
			int spacepad = entryptr->AssignColumn - (entrylen);
			int totalspacepad = 0;
			spacepad = MIN(MAX_LINE_LENGTH / 2, spacepad);

			total += pipe.Put(entryptr->Entry, entrylen);
			if (spacepad > 0) {
				total += pipe.Put(spacebuffer, spacepad);
				totalspacepad += spacepad;
			}

			total += pipe.Put("=", 1);

			spacepad = entryptr->ValueColumn - (entrylen + totalspacepad + 1);
			spacepad = MIN(MAX_LINE_LENGTH / 2, spacepad);

			if (spacepad > 0) {
				total += pipe.Put(spacebuffer, spacepad);
				totalspacepad += spacepad;
			}

			total += pipe.Put(entryptr->Value, valuelen);

			if (entryptr->LineComment != NULL) {
				spacepad = entryptr->CommentColumn - (entrylen + valuelen + totalspacepad + 1);
				spacepad = MIN(MAX_LINE_LENGTH / 2, spacepad);

				if (spacepad > 0) {
					total += pipe.Put(spacebuffer, spacepad);
				}

				total += pipe.Put(";", 1);
				total += pipe.Put(entryptr->LineComment, strlen(entryptr->LineComment));
			}

			total += pipe.Put("\r\n", strlen("\r\n"));

			entryptr = entryptr->Next();
		}

		secptr = secptr->Next();
	}

	INIComment * cmtptr = TailComment;
	while (cmtptr != NULL) {
		if (cmtptr->Comment != NULL) {
			total += pipe.Put(cmtptr->Comment, strlen(cmtptr->Comment));
			total += pipe.Put("\r\n", strlen("\r\n"));
		}
		cmtptr = cmtptr->Next;
	}

	total += pipe.End();

	return(total);
}

// FUNCTION: GAMEMD 0x00526810
INIClass::INISection * INIClass::Find_Section(char const * section) const
{
	if (section != NULL) {
		long crc = CRCEngine()(section, strlen(section));

		if (SectionIndex.Is_Present(crc)) {
			return(SectionIndex[crc]);
		}
	}
	return(NULL);
}

// FUNCTION: GAMEMD 0x00526950
int INIClass::Section_Count(void) const
{
	return(SectionIndex.Count());
}

// FUNCTION: GAMEMD 0x00526960
int INIClass::Entry_Count(char const * section) const
{
	INISection * secptr = Find_Section(section);
	if (secptr != NULL) {
		return(secptr->EntryIndex.Count());
	}
	return(0);
}

// FUNCTION: GAMEMD 0x00526B00
void INIClass::Reset(void)
{
	CurrentSectionName = NULL;
	CurrentSection = NULL;
}

// FUNCTION: GAMEMD 0x00526B10
INIClass::INIEntry * INIClass::Find_Entry(char const * section, char const * entry) const
{
	INISection * secptr;
	if (section && CurrentSectionName && strcmp(section, CurrentSectionName) == 0) {
		secptr = CurrentSection;
	} else {
		secptr = Find_Section(section);
		if (secptr != NULL) {
			CurrentSection = secptr;
			CurrentSectionName = secptr->Section;
		} else {
			const_cast<INIClass *>(this)->Reset();
		}
	}

	if (secptr != NULL) {
		return(secptr->Find_Entry(entry));
	}
	return(NULL);
}

// FUNCTION: GAMEMD 0x00526CC0
char const * INIClass::Get_Entry(char const * section, int index) const
{
	INISection * secptr = Find_Section(section);

	if (secptr != NULL && index < secptr->EntryIndex.Count()) {
		INIEntry * entryptr = secptr->EntryList.First();

		while (entryptr != NULL && entryptr->Is_Valid()) {
			if (index == 0) return(entryptr->Entry);
			index--;
			entryptr = entryptr->Next();
		}
	}
	return(NULL);
}

// FUNCTION: GAMEMD 0x005271C0
bool INIClass::Put_TextBlock(char const * section, char const * text)
{
	if (section == NULL) return(false);

	Clear(section);

	int index = 1;
	while (text != NULL && *text != '\0') {

		char buffer[128];

		strncpy(buffer, text, 75);
		buffer[75] = '\0';

		char b[32];
		sprintf(b, "%d", index);

		int count = strlen(buffer);
		if (count > 0) {
			if (count >= 75) {
				while (count) {
					char c = buffer[count];
					if (c != 0 && (unsigned char)c <= ' ') break;
					count--;
				}

				if (count == 0) {
					break;
				} else {
					buffer[count] = '\0';
				}
			}

			strtrim(buffer);
			Put_String(section, b, buffer);
			index++;
			text = ((char  *)text) + count;
		} else {
			break;
		}
	}
	return(true);
}

// FUNCTION: GAMEMD 0x005272B0
int INIClass::Get_TextBlock(char const * section, char * buffer, int len) const
{
	if (!buffer || len <= 0) return(0);

	buffer[0] = '\0';
	if (len <= 1) return(0);

	int elen = Entry_Count(section);
	int total = 0;
	for (int index = 0; index < elen; index++) {
		if (index > 0) {
			*buffer++ = ' ';
			len--;
			total++;
		}

		const int partial = Get_String(section, Get_Entry(section, index), "", buffer, len);
		total += partial;
		buffer += partial;
		len -= partial;
		if (len <= 1) break;
	}
	return(total);
}

// FUNCTION: GAMEMD 0x00528660
bool INIClass::Put_String(char const * section, char const * entry, char const * string)
{
	if (section == NULL || entry == NULL) return(false);

	INISection * secptr = Find_Section(section);

	if (secptr == NULL) {
		secptr = new INISection(strdup(section));
		if (secptr == NULL) return(false);
		SectionList.Add_Tail(secptr);
		SectionIndex.Add_Index(secptr->Index_ID(), secptr);
	}

	INIComment * cmtptr = NULL;
	char * line_comment = NULL;
	int comment_col = 0;
	int assign_col = 0;
	int value_col = 0;
	INIEntry * entryptr = secptr->Find_Entry(entry);
	if (entryptr != NULL) {
		cmtptr = entryptr->PrefixComment;
		line_comment = entryptr->LineComment;
		comment_col = entryptr->CommentColumn;
		assign_col = entryptr->AssignColumn;
		value_col = entryptr->ValueColumn;
		entryptr->PrefixComment = NULL;
		entryptr->LineComment = NULL;

		secptr->EntryIndex.Remove_Index(entryptr->Index_ID());
		delete entryptr;
	}

	if (string != NULL && strlen(string) > 0) {
		entryptr = new INIEntry(strdup(entry), strdup(string), cmtptr, line_comment, comment_col, assign_col, value_col);

		if (entryptr == NULL) {
			free(line_comment);

			while (cmtptr != NULL) {
				free(cmtptr->Comment);
				INIComment * next = cmtptr->Next;
				delete cmtptr;
				cmtptr = next;
			}

			return(false);
		}
		secptr->EntryList.Add_Tail(entryptr);
		secptr->EntryIndex.Add_Index(entryptr->Index_ID(), entryptr);
	}
	return(true);
}

std::string INIClass::Get_Value(char const *section, char const *entry, char const *fallback) const
{
	INIEntry *item = Find_Entry(section, entry);
	std::string value(item && item->Value ? item->Value : fallback ? fallback : "");
	strtrim(value.data());
	value.resize(strlen(value.c_str()));
	return value;
}

// FUNCTION: GAMEMD 0x00528A10
int INIClass::Get_String(char const * section, char const * entry, char const * defvalue, char * buffer, int size) const
{
	if (!buffer || size <= 0) return 0;
	INIEntry *item = Find_Entry(section, entry);
	const char *value = item && item->Value ? item->Value : defvalue;
	const size_t length = value ? strnlen(value, size - 1) : 0;
	if (length) memmove(buffer, value, length);
	buffer[length] = '\0';
	strtrim(buffer);
	return static_cast<int>(strlen(buffer));
}

// FUNCTION: GAMEMD 0x00528E00
bool INIClass::Put_UnicodeString(char const * section, char const * entry, wchar_t const * string)
{
	if (!string) return false;
	std::string encoded;
	for (; *string; ++string) {
		char hex[8];
		_itoa_s(*string, hex, 16);
		encoded += hex;
		encoded += ',';
	}
	return Put_String(section, entry, encoded.c_str());
}

// FUNCTION: GAMEMD 0x00528F00
int INIClass::Get_UnicodeString(char const * section, char const * entry, wchar_t const * defvalue, wchar_t * buffer, int size) const
{
	if (!buffer || size <= 0) return 0;
	IniText::Tokens tokens(Get_Value(section, entry));
	int length = 0;
	if (tokens.Empty()) {
		if (defvalue) {
			length = static_cast<int>(wcsnlen(defvalue, size - 1));
			memmove(buffer, defvalue, length * sizeof(wchar_t));
		}
	} else {
		while (length < size - 1) {
			const char *token = tokens.Next();
			if (!token) break;
			char *end = nullptr;
			const unsigned long code = strtoul(token, &end, 16);
			if (*end || code == 0 || code > 0xffff) break;
			buffer[length++] = static_cast<wchar_t>(code);
		}
	}
	buffer[length] = L'\0';
	return length;
}

// FUNCTION: GAMEMD 0x0052A4D0
INIClass::INIEntry * INIClass::INISection::Find_Entry(char const * entry) const
{
	if (entry != NULL) {
		int crc = CRCEngine()(entry, strlen(entry));
		if (EntryIndex.Is_Present(crc)) {
			return(EntryIndex[crc]);
		}
	}
	return(NULL);
}

// FUNCTION: GAMEMD 0x0052A9E0
char * INIClass::Scan_Line_For_Columns(char * buffer, int & assign_col, int & value_col, int & comment_col)
{
	char * line_comment = NULL;
	assign_col = -1;
	value_col = -1;
	comment_col = -1;

	int col = 0;

	while (*buffer != '\0') {
		if (assign_col >= 0 && value_col < 0) {
			if ((unsigned char)*buffer > _CONTROL) {
				value_col = col;
			}
		}

		if (*buffer == ';') {
			comment_col = col;
			line_comment = buffer + 1;
			break;
		}

		switch (*buffer) {
			case '=' :
				if (assign_col < 0) {
					assign_col = col;
				}
				col++;
				break;

			case '\t' :
				col = (col & -8) + 8;
				break;

			default:
				col++;
				break;
		}

		buffer++;
	};

	assign_col = MAX(0, assign_col);
	value_col = MAX(0, value_col);
	comment_col = MAX(0, comment_col);

	return(line_comment);
}

// FUNCTION: GAMEMD 0x0052AA90
void INIClass::Strip_Comments(char * buffer)
{
	if (buffer != NULL) {
		char * comment = strchr(buffer, ';');
		if (comment) {
			*comment = '\0';
			strtrim(buffer);
		}
	}
}

// FUNCTION: GAMEMD 0x0052AAC0
bool INIClass::Is_A_Section(char * buffer)
{
	if (buffer == NULL) {
		return(false);
	}

	while ((*buffer != 0) && ((unsigned char)*buffer <= _CONTROL)) {
		buffer++;
	}

	if (buffer[0] == '[' && strchr(buffer, ']') != NULL) {
		return(true);
	}

	return(false);
}

// FUNCTION: GAMEMD 0x0052AAF0
INIClass::INIEntry::~INIEntry(void)
{
	free(Entry);
	Entry = NULL;
	free(Value);
	Value = NULL;

	while (PrefixComment != NULL) {
		free(PrefixComment->Comment);
		INIComment * next = PrefixComment->Next;
		delete PrefixComment;
		PrefixComment = next;
	};

	free(LineComment);
	LineComment = NULL;
}

// FUNCTION: GAMEMD 0x0052AB80
INIClass::INISection::~INISection(void)
{
	free(Section);
	Section = 0;
	EntryList.Delete();
	EntryIndex.Clear();

	while (PrefixComment != NULL) {
		free(PrefixComment->Comment);
		INIComment * next = PrefixComment->Next;
		delete PrefixComment;
		PrefixComment = next;
	}
}
