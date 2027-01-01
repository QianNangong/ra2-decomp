// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "file_chunk.h"
#include "lobby_edition.h"
#include <math.h>
#include "cd.h"
#include "ccfile.h"
#include "ini.h"
#include "conquer.h"
#include "globals.h"
#include "ipxmgr.h"
#include "msgloop.h"
#include "nullmgr.h"
#include "geometry.h"
#include "progress.h"
#include "rawfile.h"
#include "saveaux.h"
#include "session.h"
#include "stimer.h"
#include "wolapi\wolapi.h"
#undef LoadString
#include "stringtable.h"


void __fastcall WideToCharString(char * dest, wchar_t const * src, int count);

// SYNTHETIC: GAMEMD 0x00693940 SYMBOL
// _$E22
// SYNTHETIC: GAMEMD 0x00693960 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x00693990 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x006939B0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x006939D0 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x006939F0 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00693A10 SYMBOL
// _$E41
// SYNTHETIC: GAMEMD 0x00693A30 SYMBOL
// _$E44
// SYNTHETIC: GAMEMD 0x00693A70 SYMBOL
// _$E47
// SYNTHETIC: GAMEMD 0x00693AA0 SYMBOL
// _$E50
// SYNTHETIC: GAMEMD 0x00693AD0 SYMBOL
// _$E53
// SYNTHETIC: GAMEMD 0x00693B00 SYMBOL
// _$E56
// SYNTHETIC: GAMEMD 0x00693B10 SYMBOL
// _$E59
// SYNTHETIC: GAMEMD 0x00693B30 SYMBOL
// _$E62

#define RESPONSE_TIMEOUT TIMER_MINUTE

// FUNCTION: GAMEMD 0x00693B50
int Send_Timeout_For_Type(int type)
{
	int t;
	switch (type) {
	case GAME_IPX:
		t = TIMER_MINUTE;
		break;
	case GAME_INTERNET:
		t = 3 * TIMER_MINUTE;
		break;
	default:
		t = TIMER_MINUTE;
		break;
	}
	return t;
}

#include "dbgprint.h"
User * Get_Channel_Host(void);
void __fastcall Darken_Surface(Surface * surface, bool update);
char * __fastcall Wide_To_Narrow(wchar_t const * text);
wchar_t * __fastcall Narrow_To_Wide(char const * text);
bool Receive_Remote_File(char * file_name, unsigned int file_length, int gametype, bool show_progress);


// FUNCTION: GAMEMD 0x00693B70
bool Get_File_From_Host(char * return_name, size_t capacity, int gametype, bool show_progress, DownloadKind kind)
{
	unsigned int file_length = 0;

	SerialPacketType send_packet;
	SerialPacketType receive_packet = {};
	GlobalPacketType net_send_packet;
	GlobalPacketType net_receive_packet = {};
	int packet_len;
	unsigned short product_id;

	IPXAddressClass sender_address;

	DebugString("Getting file from host\n");

	CDTimerClass<SystemTimerClass> response_timer;

	DebugString("Requesting file download\n");

	response_timer = RESPONSE_TIMEOUT;

	if (gametype == GAME_MODEM || gametype == GAME_NULL_MODEM) {
		memset((void *)&send_packet, 0, sizeof(send_packet));
		send_packet.Command = SERIAL_REQ_SCENARIO;
		NullModem.Send_Message(&send_packet, sizeof(send_packet), 1);
		while (NullModem.Num_Send() > 0 && response_timer) {
			Call_Back();
		}
	} else {
		memset((void *)&net_send_packet, 0, sizeof(net_send_packet));
		net_send_packet.Command = NET_REQ_SCENARIO;
		::WideToCharString(net_send_packet.Name, Session.Players[0]->Name, sizeof(net_send_packet.Name));
		if (Session.Type == GAME_IPX) {
			Ipx.Send_Global_Message(&net_send_packet, sizeof(net_send_packet), 1, &Session.HostAddress);
		} else {
			User * owner = Get_Channel_Host();
			if (owner != NULL) {
				Ipx.Send_Global_Message_To_Name(&net_send_packet, sizeof(net_send_packet), 1, Narrow_To_Wide((char *)owner->name));
			}
		}
		while (Ipx.Global_Num_Send() > 0 && response_timer) {
			Call_Back();
		}
	}

	if (!response_timer) {
		DebugString("Timeout waiting for REQ_SCENARIO packet send\n");
		return(false);
	}

	response_timer = RESPONSE_TIMEOUT;
	if (gametype == GAME_MODEM || gametype == GAME_NULL_MODEM) {
		do {
			Call_Back();

			packet_len = sizeof(receive_packet);
			if (NullModem.Get_Message(&receive_packet, &packet_len) > 0 && packet_len == sizeof(receive_packet)) {
				if (receive_packet.Command == SERIAL_FILE_INFO) {
					if (!FileChunk::ReadName(receive_packet.FileInfo, return_name, capacity, kind, MAX_SEND_FILE_PACKET_SIZE) ||
						Lobby::IsOtherEditionMap(return_name)) return false;
					file_length = receive_packet.FileInfo.Length;
					DebugString("Host responded with file info\n");
					DebugString("File name is %s\n", return_name);
					break;
				}
			}
		} while (response_timer);
	} else {
		do {
			Call_Back();
			int receive_packet_length = sizeof(net_receive_packet);
			if (Ipx.Get_Global_Message(&net_receive_packet, &receive_packet_length, &sender_address, &product_id)
					&& receive_packet_length == sizeof(net_receive_packet)) {
				net_receive_packet.Name[sizeof(net_receive_packet.Name) - 1] = 0;
				bool from_host = sender_address.Is_Same_Node(Session.HostAddress);
				if (Session.Type == GAME_INTERNET) {
					User * owner = Get_Channel_Host();
					if (owner != NULL && stricmp((char *)owner->name, net_receive_packet.Name) == 0) {
						from_host = true;
					} else {
						from_host = false;
					}
				}
				if (net_receive_packet.Command == NET_FILE_INFO && from_host) {
					if (!FileChunk::ReadName(net_receive_packet.FileInfo, return_name, capacity, kind, MAX_SEND_FILE_PACKET_SIZE) ||
						Lobby::IsOtherEditionMap(return_name)) return false;
					file_length = net_receive_packet.FileInfo.Length;
					DebugString("Host responded with file info\n");
					DebugString("File name is %s\n", return_name);
					break;
				}
			}
		} while (response_timer);
	}

	if (!response_timer) {
		DebugString("Timeout waiting for host to respond to file info request\n");
		return(false);
	}

	DebugString("Sending file info received ack\n");

	response_timer = RESPONSE_TIMEOUT;
	if (gametype == GAME_MODEM || gametype == GAME_NULL_MODEM) {
		memset((void *)&send_packet, 0, sizeof(send_packet));
		send_packet.Command = SERIAL_FILE_INFO_ACK;
		NullModem.Send_Message(&send_packet, sizeof(send_packet), 1);
		while (NullModem.Num_Send() > 0 && response_timer) {
			Call_Back();
		}
	} else {
		memset((void *)&net_send_packet, 0, sizeof(net_send_packet));
		net_send_packet.Command = NET_FILE_INFO_ACK;
		::WideToCharString(net_send_packet.Name, Session.Players[0]->Name, sizeof(net_send_packet.Name));
		if (Session.Type == GAME_INTERNET) {
			User * owner = Get_Channel_Host();
			if (owner != NULL) {
				Ipx.Send_Global_Message_To_Name(&net_send_packet, sizeof(net_send_packet), 1, Narrow_To_Wide((char *)owner->name));
			}
		} else {
			Ipx.Send_Global_Message(&net_send_packet, sizeof(net_send_packet), 1, &Session.HostAddress);
		}
		while (Ipx.Global_Num_Send() > 0 && response_timer) {
			Call_Back();
		}
	}

	if (!response_timer) {
		DebugString("Timeout waiting for FILE_INFO_ACK send\n");
		return(false);
	}

	bool res = Receive_Remote_File(return_name, file_length, gametype, show_progress);
	DebugString("Receive_Remote_File returned %s\n", res != 0 ? "true" : "false");
	return(res);
}

// FUNCTION: GAMEMD 0x006941A0
bool Receive_Remote_File(char * file_name, unsigned int file_length, int gametype, bool show_progress)
{
	CDTimerClass<SystemTimerClass> response_timer;
	unsigned short product_id;
	IPXAddressClass sender_address;
	constexpr int payload = MAX_SEND_FILE_PACKET_SIZE;
	if (!FileChunk::Fits(file_length, payload)) return false;
	FileChunk::Receiver file(file_length, payload);
	RemoteFileTransferType packet{};
	const bool serial = gametype == GAME_MODEM || gametype == GAME_NULL_MODEM;
	DebugString("Receiving download of file %s\n", file_name);

	if (show_progress) {
		Progress.Initialize(100, 1, NULL);
		Progress.Set_Graphic_Data("PROGBARM.SHP", NULL, NULL);
		Progress.Set_Layout(Point2D(-1, -1), StringTable::LoadString("GUI:MapTransfer", NULL, "D:\\ra2mdpost\\SendFile.CPP", 0x163), false, true);
		Darken_Surface(NULL, true);
		Progress.Display_Progress();
		Progress.Set_Progress_Percent(0, 0);
	}

	if (Session.Type == GAME_INTERNET) {
		Ipx.Save_Timing();
		Ipx.Set_External_Timing(2 * TIMER_SECOND, -1, 20 * TIMER_SECOND);
	}
	response_timer = Send_Timeout_For_Type(gametype);
	while (response_timer && !file.Complete()) {
		Windows_Message_Handler();
		Call_Back();

		int length = sizeof(packet);
		if (serial) {
			if (NullModem.Get_Message(&packet, &length) <= 0 || length < offsetof(RemoteFileTransferType, RawData)
				|| packet.Command != SERIAL_FILE_CHUNK) continue;
		} else {
			if (!Ipx.Get_Global_Message(&packet, &length, &sender_address, &product_id)
				|| length < offsetof(RemoteFileTransferType, RawData) || packet.Command != (SerialCommandType)NET_FILE_CHUNK) continue;
			if (Session.Type == GAME_INTERNET) {
				User *owner = Get_Channel_Host();
				packet.Name[sizeof(packet.Name) - 1] = 0;
				if (!owner || stricmp(reinterpret_cast<char *>(owner->name), packet.Name)) continue;
			} else if (!sender_address.Is_Same_Node(Session.HostAddress)) {
				continue;
			}
		}

		if (file.Accept(packet, length)) {
			response_timer = Send_Timeout_For_Type(gametype) / 2;
			if (show_progress) Progress.Set_Progress_Percent(0, file.Percent());
		}
	}
	if (Session.Type == GAME_INTERNET) Ipx.Restore_Timing();

	if (!file.Complete()) return false;
	if (save::GeneratedMap(file_name)) {
		return save::PublishAuxiliary(file_name, [&](FileClass &output) {
			return output.Write(file.Data(), file_length) == int(file_length);
		});
	}
	// A failed or interrupted transfer leaves an existing local map intact.
	char temporary[MAX_PATH];
	if (!GetTempFileNameA(".", "R2F", 0, temporary)) return false;
	RawFileClass output(temporary);
	const bool written = output.Open(FileClass::WRITE) && output.Write(file.Data(), file_length) == int(file_length);
	output.Close();
	if (written && MoveFileExA(temporary, file_name, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
	DeleteFileA(temporary);
	return false;
}

// FUNCTION: GAMEMD 0x00694760
bool Send_Remote_File(char const * file_name, int gametype, bool send_to_all, bool show_progress)
{
	constexpr int payload = MAX_SEND_FILE_PACKET_SIZE;
	static_assert(sizeof(RemoteFileTransferType) <= MAX_SERIAL_PACKET_SIZE);
	static_assert(sizeof(SerialPacketType) <= MAX_SERIAL_PACKET_SIZE);
	static_assert(sizeof(GlobalPacketType) <= MAX_IPX_PACKET_SIZE);

	const bool serial = gametype == GAME_MODEM || gametype == GAME_NULL_MODEM;
	if (!file_name || !*file_name || Lobby::IsOtherEditionMap(file_name)) return false;
	CCFileClass source(save::MapFile(file_name).c_str());
	if (!source.Is_Available() || !source.Open(FileClass::READ)) return false;
	const int bytes = source.Size();
	FileChunk::Metadata descriptor{};
	if (bytes <= 0 || !FileChunk::Describe(descriptor, file_name, bytes, payload)) return false;

	// Call_Back pumps the lobby and can change the player list. Keep the
	// intended recipients and only count one acknowledgement from each.
	struct Recipient {
		wchar_t Name[MPLAYER_NAME_MAX];
		IPXAddressClass Address;
		bool Ready;
	};
	Recipient recipients[MAX_PLAYERS]{};
	const int count = serial ? 1 : send_to_all ? Session.Players.Count() - 1 : Session.RequestCount;
	if (count <= 0 || count > MAX_PLAYERS) return false;
	if (!serial) {
		for (int i = 0; i < count; ++i) {
			const int player = send_to_all ? i + 1 : Session.ScenarioRequests[i];
			if (player <= 0 || player >= Session.Players.Count()) return false;
			wcsncpy_s(recipients[i].Name, Session.Players[player]->Name, _TRUNCATE);
			recipients[i].Address = Session.Players[player]->Address;
		}
	}
	CDTimerClass<SystemTimerClass> timeout(RESPONSE_TIMEOUT);
	auto send = [&](void *packet, int size) {
		for (int i = 0; i < count; ++i) {
			while (timeout) {
				const int result = serial ? NullModem.Send_Message(packet, size, 1) :
					Ipx.Send_Global_Message_To_Name(packet, size, 1, recipients[i].Name);
				if (result) break;
				Call_Back();
			}
			if (!timeout) return false;
		}
		return true;
	};

	if (serial) {
		SerialPacketType info{};
		info.Command = SERIAL_FILE_INFO;
		info.FileInfo = descriptor;
		if (!send(&info, sizeof(info))) return false;
	} else {
		GlobalPacketType info{};
		info.Command = NET_FILE_INFO;
		info.FileInfo = descriptor;
		::WideToCharString(info.Name, Session.Players[0]->Name, sizeof(info.Name));
		if (!send(&info, sizeof(info))) return false;
	}

	int ready = 0;
	timeout = RESPONSE_TIMEOUT;
	while (timeout && ready < count) {
		Call_Back();
		if (serial) {
			SerialPacketType reply{};
			int length = sizeof(reply);
			if (NullModem.Get_Message(&reply, &length) > 0 && length == sizeof(reply) &&
					reply.Command == SERIAL_FILE_INFO_ACK) ++ready;
		} else {
			GlobalPacketType reply{};
			int length = sizeof(reply);
			IPXAddressClass from;
			unsigned short product;
			if (!Ipx.Get_Global_Message(&reply, &length, &from, &product) ||
				length != sizeof(reply) || reply.Command != NET_FILE_INFO_ACK) continue;
			for (int i = 0; i < count; ++i) {
				auto &recipient = recipients[i];
				if (recipient.Ready || stricmp(reply.Name, Wide_To_Narrow(recipient.Name))) continue;
				if (gametype != GAME_INTERNET && !from.Is_Same_Node(recipient.Address)) continue;
				recipient.Ready = true;
				++ready;
				break;
			}
		}
	}
	if (ready != count) return false;

	if (show_progress) {
		Progress.Initialize(100, 1, NULL);
		Progress.Set_Graphic_Data("PROGBARM.SHP", NULL, NULL);
		Progress.Set_Layout(Point2D(-1, -1), StringTable::LoadString("GUI:MapTransfer", NULL, __FILE__, __LINE__), false, true);
		Darken_Surface(NULL, true);
		Progress.Display_Progress();
		Progress.Set_Progress_Percent(0, 0);
	}
	if (gametype == GAME_INTERNET) {
		Ipx.Save_Timing();
		Ipx.Set_External_Timing(4 * TIMER_SECOND, -1, 20 * TIMER_SECOND);
	}

	const int blocks = (bytes + payload - 1) / payload;
	int block = 0;
	timeout = Send_Timeout_For_Type(gametype);
	while (timeout) {
		Windows_Message_Handler();
		Call_Back();
		const int pending = serial ? NullModem.Num_Send() : Ipx.Global_Num_Send();
		if (block == blocks) {
			if (!pending) break;
			continue;
		}
		if (pending >= (serial ? 2 : 10)) continue;
		RemoteFileTransferType packet{};
		packet.Command = serial ? SERIAL_FILE_CHUNK : (SerialCommandType)NET_FILE_CHUNK;
		if (!serial) ::WideToCharString(packet.Name, Session.Players[0]->Name, sizeof(packet.Name));
		packet.BlockNumber = static_cast<unsigned short>(block);
		const int left = bytes - block * payload;
		packet.BlockLength = static_cast<unsigned short>(left < payload ? left : payload);
		if (source.Read(packet.RawData, packet.BlockLength) != packet.BlockLength ||
			!send(&packet, sizeof(packet))) break;
		++block;
		timeout = Send_Timeout_For_Type(gametype);
		if (show_progress) Progress.Set_Progress_Percent(0, block * 100 / blocks);
	}

	if (gametype == GAME_INTERNET) Ipx.Restore_Timing();
	return timeout && block == blocks;
}


// FUNCTION: GAMEMD 0x006951F0
bool Find_Local_Scenario(char * filename, unsigned int length, char * digest, bool official, bool checkcd)
{
	if (!filename || Lobby::IsOtherEditionMap(filename)) return false;
	if (strcmpi(filename, "RandMap.Sed") != 0) {
		char digest_buffer[32];
		for (int index = 0; index < Session.Scenarios.Count(); index++) {
			if (!stricmp(Session.Scenarios[index]->Get_Filename(), filename)) {
				CCFileClass file(save::MapFile(Session.Scenarios[index]->Get_Filename()).c_str());

				if (!file.Is_Available() && checkcd == true) {
					MultiMission * mm = Session.Scenarios[index];
					if (!mm->Is_On_CD((DiskID)CD::Get_Current_Disk(TIMER_SECOND))) {
						CD::Set_Required_Disk(mm->On_Which_CD());
					}
					Session.Suspended++;
					if (!CD::Force_Available()) {
						Session.Suspended--;
						return false;
					}
					Session.Suspended--;
				}

				if (file.Is_Available()) {
					if ((unsigned)file.Size() == length) {
						INIClass ini;
						ini.Load(file);
						ini.Get_String("Digest", "1", "No Digest", digest_buffer, sizeof(digest_buffer));
						if (digest == NULL || *digest == '\0' || !strcmp(digest, digest_buffer)) {
							strcpy(filename, Session.Scenarios[index]->Get_Filename());
							return true;
						}
					}
				}
			}
		}
	}
	return false;
}
