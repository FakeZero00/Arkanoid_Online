#include "AllNetworkLib.h"
#include "UdpRelay.h"
#include "RoomManager.h"
#include <iostream>
#include <map>
#include <vector>

#define SERVERPORT 9090

//방 관리자
RoomManager roomManager;

DWORD WINAPI SessionThread(LPVOID arg);

int main() {
	int retval;

	//윈속 초기화
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		err_quit("WSAStartup()");
		return 1;
	}

	//소켓 생성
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

	//데이터 통신에 사용할 변수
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
		std::cout << "[TCP 서버] 클라이언트 접속 대기 중..." << std::endl;
		addrlen = sizeof(clientaddr);
		client_sock = accept(listen_sock, (struct sockaddr*)&clientaddr, &addrlen);
		if (client_sock == INVALID_SOCKET) {
			err_display("accept()");
			break;
		}

		// 접속한 클라이언트 정보 출력
		char addr[INET_ADDRSTRLEN];
		inet_ntop(AF_INET, &clientaddr.sin_addr, addr, sizeof(addr));
		std::cout << "[TCP 서버] 클라이언트 접속: IP 주소=" << addr << ", 포트=" << ntohs(clientaddr.sin_port) << std::endl;

		// 세션 생성 및 스레드 시작
		Session* session = roomManager.CreateSession();
		session->SetSocket(client_sock);
		roomManager.ip2session[addr] = session;
		HANDLE h = CreateThread(NULL, 0, SessionThread, session, 0, NULL);
		if (h) CloseHandle(h);
	}

	StopUdpRelay();
	closesocket(listen_sock);
	WSACleanup();
	
	return 0;
}

DWORD WINAPI SessionThread(LPVOID arg)
{
	Session* s = (Session*)arg;
	char buf[MAX_PACKET_SIZE];
	int n;

	while ((n = RecvPacket(s->GetSocket(), buf, sizeof(buf))) > 0) {
		uint16_t type = PeekType(buf);

		// 방 생성 처리
		if (type == CS_LOBBY_INFO) {
			EnterCriticalSection(roomManager.GetRoomIdCounterCS());
			if (roomManager.GetRoomCount() < 5) {
				RoomInfoPacket pkt;
				if (ReadTyped(buf, n, pkt)) {
					printf("[세션 %d] 방 이름=%s, 플레이어 이름=%s\n", s->GetId(), pkt.roomName, pkt.playerName);

					//세션 정보 갱신
					strncpy(s->GetPlayerName(), pkt.playerName, sizeof(pkt.playerName) - 1);
					s->GetPlayerName()[sizeof(pkt.playerName) - 1] = '\0';

					// 방 생성 및 세션-방 매핑
					Room* room = roomManager.CreateRoom(s);
					strncpy(room->GetRoomName(), pkt.roomName, sizeof(pkt.roomName) - 1);
					room->GetRoomName()[sizeof(pkt.roomName) - 1] = '\0';
					roomManager.session2rooms[s] = room;
					roomManager.id2rooms[room->GetId()] = room;

					// 접속중인 방 정보 갱신을 위해 정보 송신
					SendConnectedRoomInfo(room->GetSession(0)->GetSocket(), room, s);
				}
				else printf("[세션 %d] RoomInfoPacket 크기가 다름 (%d바이트) → 무시\n", s->GetId(), n);
			}
			else {
				printf("[세션 %d] 방 개수가 한계에 도달함\n", s->GetId());
				SendRoomCreationDenied(s->GetSocket());
			}
			LeaveCriticalSection(roomManager.GetRoomIdCounterCS());
		}

		// 방 목록 새로고침 요청 처리
		else if (type == CS_REFRESH_REQUEST) {
			printf("[세션 %d] 방 목록 새로고침 요청\n", s->GetId());
			SendRoomList(s->GetSocket(), roomManager.id2rooms);
		}

		// 접속중인 방 정보 요청 처리
		else if (type == CS_CONNECTED_ROOM_INFO_REQUEST) {
			printf("[세션 %d] 접속중인 방 정보 요청\n", s->GetId());
			Room* room = roomManager.session2rooms[s];
			if (room) {
				ConnectedRoomInfo pkt;
				SendConnectedRoomInfo(room->GetSession(0)->GetSocket(), room, room->GetSession(0));
				Session* guestSession = room->GetSession(1);
				if(guestSession) SendConnectedRoomInfo(guestSession->GetSocket(), room, guestSession);
			}
			else printf("[세션 %d] 접속중인 방이 없음 → 무시\n", s->GetId());
		}

		// 방 참가 요청 처리
		else if (type == CS_JOIN_REQUEST) {
			JoinRoomRequestPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				printf("[세션 %d] %s 방 참가 요청: roomId=%u\n", s->GetId(), pkt.playerName, pkt.roomId);
				// 세션 정보 갱신
				strncpy(s->GetPlayerName(), pkt.playerName, sizeof(pkt.playerName) - 1);
				s->GetPlayerName()[sizeof(pkt.playerName) - 1] = '\0';

				EnterCriticalSection(roomManager.GetRoomIdCounterCS());
				// 방 참가 처리
				auto it = roomManager.id2rooms.find(pkt.roomId);
				if (it != roomManager.id2rooms.end()) {
					Room* room = it->second;
					if (room->Join(s)) {
						roomManager.session2rooms[s] = room;
						printf("[세션 %d] %s 방 참가 성공: roomId=%u\n", s->GetId(), s->GetPlayerName(), pkt.roomId);

						// 접속중인 방 정보 갱신을 위해 정보 송신
						SendConnectedRoomInfo(room->GetSession(0)->GetSocket(), room, room->GetSession(0));
						Session* guestSession = room->GetSession(1);
						if (guestSession) SendConnectedRoomInfo(guestSession->GetSocket(), room, guestSession);
					}
					else {
						printf("[세션 %d] 방 참가 실패: 방이 가득 찼거나 이미 참가한 세션\n", s->GetId());
						SendRoomJoinDenied(s->GetSocket());
					}
				}
				else {
					printf("[세션 %d] 방 참가 실패: roomId=%u에 해당하는 방이 없음\n", s->GetId(), pkt.roomId);
					SendRoomJoinDenied(s->GetSocket());
				}
				LeaveCriticalSection(roomManager.GetRoomIdCounterCS());
			}
			else printf("[세션 %d] JoinRoomRequestPacket 크기가 다름 (%d바이트) → 무시\n", s->GetId(), n);
		}

		// 방 나가기 요청 처리
		else if (type == CS_LEAVE_ROOM_REQUEST) {
			EnterCriticalSection(roomManager.GetRoomIdCounterCS());
			Room* room = roomManager.session2rooms[s];
			if (room) {
				if(room->Leave(s)) {
					printf("[세션 %d] %s 방 나가기 성공: roomId=%u\n", s->GetId(), s->GetPlayerName(), room->GetId());
					roomManager.session2rooms.erase(s);

					if (room->GetSession(0) == nullptr && room->GetSession(1) == nullptr) {
						printf("[방 %d] 방이 비어 삭제됨\n", room->GetId());
						EnterCriticalSection(roomManager.GetRoomIdCounterCS());
						roomManager.DeleteRoom(room);
						LeaveCriticalSection(roomManager.GetRoomIdCounterCS());
					}
				}
			}
			else printf("[세션 %d] 방 나가기 요청 실패: 방이 없음\n", s->GetId());
			LeaveCriticalSection(roomManager.GetRoomIdCounterCS());
		}

		else if (type == CS_READY_REQUEST) {
			ReadyRequestPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				Room* room = roomManager.session2rooms[s];
				if (room) {
					int idx = (room->GetSession(0) == s) ? 0 : 1;
					room->SetIsReady(idx, pkt.isReady);
					printf("[세션 %d] 준비 상태 변경: %s → %s\n", s->GetId(), s->GetPlayerName(), pkt.isReady ? "준비" : "미준비");

					// 접속중인 방 정보 갱신을 위해 정보 송신
					SendConnectedRoomInfo(room->GetSession(0)->GetSocket(), room, room->GetSession(0));
					Session* guestSession = room->GetSession(1);
					if (guestSession) SendConnectedRoomInfo(guestSession->GetSocket(), room, guestSession);
				}
				else printf("[세션 %d] 준비 상태 변경 실패: 방이 없음\n", s->GetId());
			}
			else printf("[세션 %d] ReadyStateChangePacket 크기가 다름 (%d바이트) → 무시\n", s->GetId(), n);
		}

		//게임 시작 요청 처리
		else if (type == CS_GAME_START_REQUEST) {
			Room* room = roomManager.session2rooms[s];
			if (room) {
				if (room->GetSession(0) == s) {
					room->StartGame();
					printf("[세션 %d] 게임 시작 요청: roomId=%u\n", s->GetId(), room->GetId());
				}
				else printf("[세션 %d] 게임 시작 요청 실패: 방장만 게임 시작 가능\n", s->GetId());
			}
			else printf("[세션 %d] 게임 시작 요청 실패: 방이 없음\n", s->GetId());
		}

		// 인게임 이벤트 처리: Room이 검사 · 점수 반영 후 상대에게 SC_OPP_EVENT로 중계
		else if (type == CS_GAME_EVENT) {
			GameEventPacket pkt;
			auto it = roomManager.session2rooms.find(s);     // [] 대신 find: 방이 없는 세션을 map에 추가하지 않음
			Room* room = (it != roomManager.session2rooms.end()) ? it->second : nullptr;
			if (!room) printf("[세션 %d] 방이 없는데 CS_GAME_EVENT → 무시\n", s->GetId());
			else if (ReadTyped(buf, n, pkt)) room->OnGameEvent(s, pkt);
			else printf("[세션 %d] CS_GAME_EVENT 크기가 다름 (%d바이트) → 무시\n", s->GetId(), n);
		}

		else {
			printf("[세션 %d] 클라이언트가 보낼 수 없는 type=%u → 무시\n", s->GetId(), type);
		}
	}

	if (roomManager.session2rooms.find(s) != roomManager.session2rooms.end()) {
		Room* room = roomManager.session2rooms[s];
		if (room) {
			if (room->Leave(s)) {
				printf("[세션 %d] %s 방 나가기 성공: roomId=%u\n", s->GetId(), s->GetPlayerName(), room->GetId());
				roomManager.session2rooms.erase(s);

				if (room->GetSession(0) == nullptr && room->GetSession(1) == nullptr) {
					printf("[방 %d] 방이 비어 삭제됨\n", room->GetId());
					EnterCriticalSection(roomManager.GetRoomIdCounterCS());
					roomManager.DeleteRoom(room);
					LeaveCriticalSection(roomManager.GetRoomIdCounterCS());
				}
			}
		}
	}
	printf("[세션 %d] 연결 끊김 (%s)\n", s->GetId(), n == 0 ? "정상 종료" : "오류 또는 비정상 패킷");

	// 방에 이탈을 알림 (게임 중이면 상대 승리 처리, 시작 전 게스트면 자리 비움). Close 전에 호출
	auto it = roomManager.session2rooms.find(s);
	if (it != roomManager.session2rooms.end() && it->second) it->second->OnLeave(s);

	s->Close();
	// 상대 스레드가 아직 이 Session을 가리킬 수 있어서 테스트 서버에서는 delete 하지 않음
	return 0;
}