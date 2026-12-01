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

CRITICAL_SECTION csRoomIdCounter; // roomIdCounter�� ��ȣ�ϴ� ���� ũ��Ƽ�� ����
int roomIdCounter = 0;

DWORD WINAPI SessionThread(LPVOID arg);

int main() {
	//ī���� �Ӱ� ���� �ʱ�ȭ
	InitializeCriticalSection(&csRoomIdCounter);

	int retval;

	//���� �ʱ�ȭ
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		err_quit("WSAStartup()");
		return 1;
	}

	//���� ����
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

	//������ ��ſ� ����� ����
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
		std::cout << "[TCP ����] Ŭ���̾�Ʈ ���� ��� ��..." << std::endl;
		addrlen = sizeof(clientaddr);
		client_sock = accept(listen_sock, (struct sockaddr*)&clientaddr, &addrlen);
		if (client_sock == INVALID_SOCKET) {
			err_display("accept()");
			break;
		}

		// ������ Ŭ���̾�Ʈ ���� ���
		char addr[INET_ADDRSTRLEN];
		inet_ntop(AF_INET, &clientaddr.sin_addr, addr, sizeof(addr));
		std::cout << "[TCP ����] Ŭ���̾�Ʈ ����: IP �ּ�=" << addr << ", ��Ʈ=" << ntohs(clientaddr.sin_port) << std::endl;

		// ���� ���� �� ������ ����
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
	
	//�Ӱ� ���� ����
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

		// �� ���� ó��
		if (type == CS_LOBBY_INFO) {
			RoomInfoPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				printf("[���� %d] �� �̸�=%s, �÷��̾� �̸�=%s\n", s->GetId(), pkt.roomName, pkt.playerName);

				//���� ���� ����
				strncpy(s->GetPlayerName(), pkt.playerName, sizeof(s->GetPlayerName()) - 1);
				s->GetPlayerName()[sizeof(s->GetPlayerName()) - 1] = '\0';

				// �� ���� �� ����-�� ����
				Room* room = new Room(s);
				strncpy(room->GetRoomName(), pkt.roomName, sizeof(room->GetRoomName()) - 1);
				room->GetRoomName()[sizeof(room->GetRoomName()) - 1] = '\0';
				session2rooms[s] = room;
				id2rooms[room->GetId()] = room;
			}
			else printf("[���� %d] RoomInfoPacket ũ�Ⱑ �ٸ� (%d����Ʈ) �� ����\n", s->GetId(), n);
		}

		// �� ��� ���ΰ�ħ ��û ó��
		else if (type == CS_REFRESH_REQUEST) {
			printf("[���� %d] �� ��� ���ΰ�ħ ��û\n", s->GetId());
			SendRoomList(s->GetSocket(), id2rooms);
		}

		// �������� �� ���� ��û ó��
		else if (type == CS_CONNECTED_ROOM_INFO_REQUEST) {
			printf("[���� %d] �������� �� ���� ��û\n", s->GetId());
			Room* room = session2rooms[s];
			if (room) {
				ConnectedRoomInfo pkt;
				SendConnectedRoomInfo(room->GetSession(0)->GetSocket(), room);
				Session* guestSession = room->GetSession(1);
				if(guestSession) SendConnectedRoomInfo(guestSession->GetSocket(), room);
			}
			else printf("[���� %d] �������� ���� ���� �� ����\n", s->GetId());
		}

		// �� ���� ��û ó��
		else if (type == CS_JOIN_REQUEST) {
			JoinRoomRequestPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				printf("[���� %d] %s �� ���� ��û: roomId=%u\n", s->GetId(), pkt.playerName, pkt.roomId);
				// ���� ���� ����
				strncpy(s->GetPlayerName(), pkt.playerName, sizeof(s->GetPlayerName()) - 1);
				s->GetPlayerName()[sizeof(s->GetPlayerName()) - 1] = '\0';

				// �� ���� ó��
				auto it = id2rooms.find(pkt.roomId);
				if (it != id2rooms.end()) {
					Room* room = it->second;
					if (room->Join(s)) {
						session2rooms[s] = room;
						printf("[���� %d] %s �� ���� ����: roomId=%u\n", s->GetId(), s->GetPlayerName(), pkt.roomId);
					}
					else printf("[���� %d] �� ���� ����: ���� ���� á�ų� �̹� ������ ����\n", s->GetId());
				}
				else printf("[���� %d] �� ���� ����: roomId=%u�� �ش��ϴ� ���� ����\n", s->GetId(), pkt.roomId);
			}
			else printf("[���� %d] JoinRoomRequestPacket ũ�Ⱑ �ٸ� (%d����Ʈ) �� ����\n", s->GetId(), n);
		}
		
		/*Room* room = GetRoom(s);
		if (!room) {
			printf("[���� %d] ���� ���µ� �ΰ��� ��Ŷ type=%u �� ����\n", s->GetId(), type);
			continue;
		}*/

		/*if (type == CS_GAME_EVENT) {
			GameEventPacket pkt;
			if (ReadTyped(buf, n, pkt)) room->OnGameEvent(s, pkt);
			else printf("[���� %d] CS_GAME_EVENT ũ�Ⱑ �ٸ� (%d����Ʈ) �� ����\n", s->GetId(), n);
		}*/
		
		else {
			printf("[���� %d] Ŭ���̾�Ʈ�� ���� �� ���� type=%u �� ����\n", s->GetId(), type);
		}
	}

	printf("[���� %d] ���� ���� (%s)\n", s->GetId(), n == 0 ? "���� ����" : "���� �Ǵ� ������ ��Ŷ");

	s->Close();
	// ��� �����尡 ���� �� Session�� ����ų �� �־ �׽�Ʈ ���������� delete ���� ����
	return 0;
}