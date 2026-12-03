#include "AllNetworkLib.h"
#include "UdpRelay.h"
#include <iostream>
#include <map>
#include <vector>

#define SERVERPORT 9090

std::map<char*, Session*> ip2session;
std::map<Session*, char*> session2ip;
std::map<Session*, Room*> session2rooms;
std::map<char*, Room*> name2rooms;
std::map<uint8_t, Room*> id2rooms;

CRITICAL_SECTION csRoomIdCounter; // roomIdCounterï¿½ï¿½ ï¿½ï¿½È£ï¿½Ï´ï¿½ ï¿½ï¿½ï¿½ï¿½ Å©ï¿½ï¿½Æ¼ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
int roomIdCounter = 0;

DWORD WINAPI SessionThread(LPVOID arg);

int main() {
	//Ä«ï¿½ï¿½ï¿½ï¿½ ï¿½Ó°ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½Ê±ï¿½È­
	InitializeCriticalSection(&csRoomIdCounter);

	int retval;

	//ï¿½ï¿½ï¿½ï¿½ ï¿½Ê±ï¿½È­
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		err_quit("WSAStartup()");
		return 1;
	}

	//ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
	SOCKET listen_sock = socket(AF_INET, SOCK_STREAM, 0);
	if (listen_sock == INVALID_SOCKET) {
		err_quit("socket()");
		return 1;
	}

	//bind()
	struct sockaddr_in serveraddr;
	memset(&serveraddr, 0, sizeof(serveraddr));
	serveraddr.sin_family = AF_INET;
	serveraddr.sin_addr.s_addr = htonl(INADDR_ANY);
	serveraddr.sin_port = htons(SERVERPORT);
	retval = bind(listen_sock, (struct sockaddr*)&serveraddr, sizeof(serveraddr));
	if (retval == SOCKET_ERROR) err_quit("bind()");

	//listen()
	retval = listen(listen_sock, SOMAXCONN);
	if (retval == SOCKET_ERROR) err_quit("listen()");

	//ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½Å¿ï¿½ ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
	if (!StartUdpRelay()) {
		closesocket(listen_sock);
		WSACleanup();
		return 1;
	}

	SOCKET client_sock;
	struct sockaddr_in clientaddr;
	int addrlen;

	while (1) {
		//accept()
		std::cout << "[TCP ï¿½ï¿½ï¿½ï¿½] Å¬ï¿½ï¿½ï¿½Ì¾ï¿½Æ® ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ ï¿½ï¿½..." << std::endl;
		addrlen = sizeof(clientaddr);
		client_sock = accept(listen_sock, (struct sockaddr*)&clientaddr, &addrlen);
		if (client_sock == INVALID_SOCKET) {
			err_display("accept()");
			break;
		}

		// ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ Å¬ï¿½ï¿½ï¿½Ì¾ï¿½Æ® ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½
		char addr[INET_ADDRSTRLEN];
		inet_ntop(AF_INET, &clientaddr.sin_addr, addr, sizeof(addr));
		std::cout << "[TCP ï¿½ï¿½ï¿½ï¿½] Å¬ï¿½ï¿½ï¿½Ì¾ï¿½Æ® ï¿½ï¿½ï¿½ï¿½: IP ï¿½Ö¼ï¿½=" << addr << ", ï¿½ï¿½Æ®=" << ntohs(clientaddr.sin_port) << std::endl;

		// ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
		Session* session = new Session();
		session->SetSocket(client_sock);
		ip2session[addr] = session;
		session2ip[session] = addr;
		HANDLE h = CreateThread(NULL, 0, SessionThread, session, 0, NULL);
		if (h) CloseHandle(h);
	}

	StopUdpRelay();
	closesocket(listen_sock);
	WSACleanup();
	
	//ï¿½Ó°ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
	DeleteCriticalSection(&csRoomIdCounter);
	return 0;
}

DWORD WINAPI SessionThread(LPVOID arg)
{
	Session* s = (Session*)arg;
	char buf[MAX_PACKET_SIZE];
	int n;

	while ((n = RecvPacket(s->GetSocket(), buf, sizeof(buf))) > 0) {
		uint16_t type = PeekType(buf);

		// ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ Ã³ï¿½ï¿½
		if (type == CS_LOBBY_INFO) {
			RoomInfoPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ ï¿½Ì¸ï¿½=%s, ï¿½Ã·ï¿½ï¿½Ì¾ï¿½ ï¿½Ì¸ï¿½=%s\n", s->GetId(), pkt.roomName, pkt.playerName);

				//ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
				strncpy(s->GetPlayerName(), pkt.playerName, sizeof(s->GetPlayerName()) - 1);
				s->GetPlayerName()[sizeof(s->GetPlayerName()) - 1] = '\0';

				// ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½-ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
				Room* room = new Room(s);
				strncpy(room->GetRoomName(), pkt.roomName, sizeof(room->GetRoomName()) - 1);
				room->GetRoomName()[sizeof(room->GetRoomName()) - 1] = '\0';
				session2rooms[s] = room;
				id2rooms[room->GetId()] = room;
			}
			else printf("[ï¿½ï¿½ï¿½ï¿½ %d] RoomInfoPacket Å©ï¿½â°¡ ï¿½Ù¸ï¿½ (%dï¿½ï¿½ï¿½ï¿½Æ®) ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId(), n);
		}

		// ï¿½ï¿½ ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½Î°ï¿½Ä§ ï¿½ï¿½Ã» Ã³ï¿½ï¿½
		else if (type == CS_REFRESH_REQUEST) {
			printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½Î°ï¿½Ä§ ï¿½ï¿½Ã»\n", s->GetId());
			SendRoomList(s->GetSocket(), id2rooms);
		}

		// ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½Ã» Ã³ï¿½ï¿½
		else if (type == CS_CONNECTED_ROOM_INFO_REQUEST) {
			printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½Ã»\n", s->GetId());
			Room* room = session2rooms[s];
			if (room) {
				ConnectedRoomInfo pkt;
				SendConnectedRoomInfo(room->GetSession(0)->GetSocket(), room);
				Session* guestSession = room->GetSession(1);
				if(guestSession) SendConnectedRoomInfo(guestSession->GetSocket(), room);
			}
			else printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId());
		}

		// ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½Ã» Ã³ï¿½ï¿½
		else if (type == CS_JOIN_REQUEST) {
			JoinRoomRequestPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				printf("[ï¿½ï¿½ï¿½ï¿½ %d] %s ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½Ã»: roomId=%u\n", s->GetId(), pkt.playerName, pkt.roomId);
				// ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
				strncpy(s->GetPlayerName(), pkt.playerName, sizeof(s->GetPlayerName()) - 1);
				s->GetPlayerName()[sizeof(s->GetPlayerName()) - 1] = '\0';

				// ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ Ã³ï¿½ï¿½
				auto it = id2rooms.find(pkt.roomId);
				if (it != id2rooms.end()) {
					Room* room = it->second;
					if (room->Join(s)) {
						session2rooms[s] = room;
						printf("[ï¿½ï¿½ï¿½ï¿½ %d] %s ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½: roomId=%u\n", s->GetId(), s->GetPlayerName(), pkt.roomId);
					}
					else printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½: ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ Ã¡ï¿½Å³ï¿½ ï¿½Ì¹ï¿½ ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId());
				}
				else printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½: roomId=%uï¿½ï¿½ ï¿½Ø´ï¿½ï¿½Ï´ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId(), pkt.roomId);
			}
			else printf("[ï¿½ï¿½ï¿½ï¿½ %d] JoinRoomRequestPacket Å©ï¿½â°¡ ï¿½Ù¸ï¿½ (%dï¿½ï¿½ï¿½ï¿½Æ®) ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId(), n);
		}

		//°ÔÀÓ ½ÃÀÛ ¿äÃ» Ã³¸®
		else if (type == CS_GAME_START_REQUEST) {
			Room* room = session2rooms[s];
			if (room) {
				if (room->GetSession(0) == s) {
					room->StartGame();
					printf("[¼¼¼Ç %d] °ÔÀÓ ½ÃÀÛ ¿äÃ»: roomId=%u\n", s->GetId(), room->GetId());
				}
				else printf("[¼¼¼Ç %d] °ÔÀÓ ½ÃÀÛ ¿äÃ» ½ÇÆÐ: ¹æÀå¸¸ °ÔÀÓ ½ÃÀÛ °¡´É\n", s->GetId());
			}
			else printf("[¼¼¼Ç %d] °ÔÀÓ ½ÃÀÛ ¿äÃ» ½ÇÆÐ: ¹æÀÌ ¾øÀ½\n", s->GetId());
		}
		
		/*Room* room = GetRoom(s);
		if (!room) {
			printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½Âµï¿½ ï¿½Î°ï¿½ï¿½ï¿½ ï¿½ï¿½Å¶ type=%u ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId(), type);
			continue;
		}*/

		/*if (type == CS_GAME_EVENT) {
			GameEventPacket pkt;
			if (ReadTyped(buf, n, pkt)) room->OnGameEvent(s, pkt);
			else printf("[ï¿½ï¿½ï¿½ï¿½ %d] CS_GAME_EVENT Å©ï¿½â°¡ ï¿½Ù¸ï¿½ (%dï¿½ï¿½ï¿½ï¿½Æ®) ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId(), n);
		}*/
		
		else {
			printf("[ï¿½ï¿½ï¿½ï¿½ %d] Å¬ï¿½ï¿½ï¿½Ì¾ï¿½Æ®ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ type=%u ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½\n", s->GetId(), type);
		}
	}

	printf("[ï¿½ï¿½ï¿½ï¿½ %d] ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ (%s)\n", s->GetId(), n == 0 ? "ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½" : "ï¿½ï¿½ï¿½ï¿½ ï¿½Ç´ï¿½ ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½Å¶");

	s->Close();
	// ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½ï¿½å°¡ ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ Sessionï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½Å³ ï¿½ï¿½ ï¿½Ö¾î¼­ ï¿½×½ï¿½Æ® ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ï¿½ delete ï¿½ï¿½ï¿½ï¿½ ï¿½ï¿½ï¿½ï¿½
	return 0;
}