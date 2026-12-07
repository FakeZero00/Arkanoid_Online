#include "NetworkManager.h"
#include "AllNetworkLib.h"
#include <iostream>
#include "RoomInfo.h"

extern SOCKET sock;                 // main.cpp의 로비 · 인게임 공용 TCP 소켓
extern CRITICAL_SECTION csRecv;     // main.cpp. ctx->recvBuffer · bufSize 임계영역
extern RoomInfo currentRoomInfo;    // main.cpp. 현재 접속 중인 방 정보
extern HWND hdlgRoomWindow;

// 게임 상태. 받기(Update)와 보내기(게임 스크립트) 모두 메인 스레드에서만 쓰므로 잠금 불필요
namespace {
	unsigned long long g_startTick = 0;     // timeMs = 0 이 되는 시각. 0 = 시작 전
	bool               g_ended = false;
	uint32_t           g_score = 0;
}

void NetworkManager::Start() {
	ctx = &gameObject->ctx;

	currentRoomInfo.hostName = "Not Connected";
	currentRoomInfo.guestName = "Not Connected";

	gameManager = gameManagerObj->GetComponent<GameManager>();
	if (pBlockGenObj) pBlockGen = pBlockGenObj->GetComponent<BlockGenerator>();
	if (!pBlockGen) cout << "[NetworkManager] 내 판 BlockGenerator가 없음 → 내 블록 반영 안 함" << endl;
	if (oppBlockGenObj) oppBlockGen = oppBlockGenObj->GetComponent<BlockGenerator>();
	if (!oppBlockGen) cout << "[NetworkManager] 상대 판 BlockGenerator가 없음 → 상대 블록 반영 안 함" << endl;
}

void NetworkManager::Update(float deltaTime) {
	// 수신 스레드가 쌓아 둔 패킷을 임계영역 안에서 통째로 가져옴 (swap: 복사 없이 맞바꿈, 빈 큐가 남음)
	// 처리는 임계영역 밖에서 해서 수신 스레드가 오래 기다리지 않게 함
	deque<array<char, MAX_PACKET_SIZE>> recvBufferCopy;
	deque<int> bufSizeCopy;
	EnterCriticalSection(&csRecv);
	recvBufferCopy.swap(ctx->recvBuffer);
	bufSizeCopy.swap(ctx->bufSize);
	LeaveCriticalSection(&csRecv);

	while (!recvBufferCopy.empty()) {
		char buf[MAX_PACKET_SIZE];
		int n;

		std::copy(recvBufferCopy.front().begin(), recvBufferCopy.front().end(), buf);
		recvBufferCopy.pop_front();
		n = bufSizeCopy.front();
		bufSizeCopy.pop_front();

		uint16_t type = PeekType(buf);
		

		// 게임 시작: 송신에 쓰는 상태 초기화 (countdownMs 뒤가 timeMs = 0)
		if (type == SC_GAME_START) {
			GameStartPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				g_score = 0;
				g_ended = false;
				g_startTick = GetTickCount64() + pkt.countdownMs;
				cout << "[NetworkManager] 게임 시작: 제한 " << pkt.timeLimitSec << "초, " << pkt.countdownMs << "ms 후 시작" << endl;
				gameManager->SetButtonValid(false);
				
				// udp 통신 시작
				ctx->udpStartRequested = true;
			}
			gameManager->SetIsPlaying(false);
			pBlockGen->ClearBlocks();
			pBlockGen->BuildStage(1);
			oppBlockGen->ClearBlocks();
			oppBlockGen->BuildStage(1);
			gameManager->SetPlayer1Score(0);
			gameManager->SetPlayer2Score(0);
		}

		else if (type == SC_CONNECTED_ROOM_INFO) {
			ConnectedRoomInfo pkt;
			if (ReadTyped(buf, n, pkt)) {
				currentRoomInfo.roomId = pkt.roomId;
				currentRoomInfo.hostName = string(pkt.hostName);
				currentRoomInfo.guestName = string(pkt.guestName);
				currentRoomInfo.guestReady = pkt.guestReady;
				currentRoomInfo.isHost = pkt.isHost;
				cout << "접속중인 방 정보: 방 ID=" << (int)currentRoomInfo.roomId
					<< ", 호스트 이름=" << currentRoomInfo.hostName
					<< ", 게스트 이름=" << currentRoomInfo.guestName
					<< ", 게스트 준비 여부=" << (currentRoomInfo.guestReady ? "Ready" : "Not Ready") << endl;

				if (currentRoomInfo.hostName != "Not Connected") {
					gameManager->SetPlayer1Valid(true);
					gameManager->SetButtonValid(true);
				}
				else {
					gameManager->SetPlayer1Valid(false);
					gameManager->SetButtonValid(false);
				}

				if (currentRoomInfo.guestName != "Not Connected") gameManager->SetPlayer2Valid(true);
				else gameManager->SetPlayer2Valid(false);

				if (currentRoomInfo.isHost) {
					gameManager->SetPlayer1Name(currentRoomInfo.hostName.c_str());
					gameManager->SetPlayer2Name(currentRoomInfo.guestName.c_str());
					gameManager->SetButtonText(currentRoomInfo.guestReady ? "Start" : "Waiting for Player");
					gameManager->GetButtonComp()->position = currentRoomInfo.guestReady ? vec2{ 650.0f, 150.0f } : vec2{ 500.0f, 150.0f };
					gameManager->GetButtonComp()->size = currentRoomInfo.guestReady ? vec2{300.0f, 80.0f} : vec2{ 600.0f, 80.0f };
					gameManager->GetButtonComp()->SetOnPress(SendGameStartRequest, sock);
				}
				else {
					gameManager->SetPlayer1Name(currentRoomInfo.guestName.c_str());
					gameManager->SetPlayer2Name(currentRoomInfo.hostName.c_str());
					gameManager->SetButtonText(currentRoomInfo.guestReady ? "Not Ready" : "Ready");
					gameManager->GetButtonComp()->position = currentRoomInfo.guestReady ? vec2{ 550.0f, 150.0f } : vec2{ 650.0f, 150.0f };
					gameManager->GetButtonComp()->size = currentRoomInfo.guestReady ? vec2{ 500.0f, 80.0f } : vec2{ 300.0f, 80.0f };
					gameManager->GetButtonComp()->SetOnPress(SendChangeReadyRequest, sock, currentRoomInfo.guestReady ? false : true);
				}

				// 방 정보가 왔는데 진행 중이던 판이 있으면(게임 중 접속 종료 등) 종료 처리
				if (IsPlaying()) {
					g_ended = true;
					StopUdpClient();
					udpStarted = false;
					gameManager->SetCurrentTime(60);
				}
				g_startTick = 0;
				gameManager->SetIsPlaying(false);
			}
		}

		// 게임 종료: 이후 이벤트는 보내지 않음
		else if (type == SC_GAME_END) {
			GameEndPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				g_ended = true;
				cout << "[NetworkManager] 게임 종료: 결과 " << (int)pkt.result << ", 사유 " << (int)pkt.reason
					<< ", 내 점수 " << pkt.myScore << " : 상대 " << pkt.oppScore << endl;

				// udp 통신 종료
				StopUdpClient();
				udpStarted = false;

				gameManager->SetIsPlaying(false);
				gameManager->SetCurrentTime(60);
				gameManager->SetButtonValid(true);
			}
		}

		// 상대 이벤트: 상대 판에 반영 (우선 블록 파괴만. 나머지 이벤트는 이후 추가)
		else if (type == SC_OPP_EVENT) {
			GameEventPacket pkt;
			if (!ReadTyped(buf, n, pkt)) {
				cout << "[NetworkManager] SC_OPP_EVENT 크기가 다름 (" << n << "바이트) → 무시" << endl;
			}
			else if (g_startTick == 0 || g_ended) {
				// 시작 전이면 무시. 종료 뒤: 유예 시간에 서버가 중계한 이벤트가 결과 패킷보다 늦게 올 수 있음 → 결과 화면은 그대로 둠
			}
			else if (pkt.event == BLOCK_BROKEN && oppBlockGen) {
				oppBlockGen->BreakBlock(pkt.arg16);
				gameManager->SetPlayer2Score(pkt.score);
			}
			else if (pkt.event == BLOCK_HIT && oppBlockGen) {
				oppBlockGen->HitBlock(pkt.arg16);
			}
		}

		// 시간 동기화 처리
		else if (type == SC_TIME_SYNC) {
			TimeSyncPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				gameManager->SetCurrentTime((int)pkt.remainSec);
			}
		}
	}
}

Component* NetworkManager::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	NetworkManager* script = obj->AddComponent<NetworkManager>();

	if (props.contains("gameManager")) script->gameManagerObj = spawnedObjects.at(props["gameManager"]);
	if (props.contains("pBlockGenObj")) script->pBlockGenObj = spawnedObjects.at(props["pBlockGenObj"]);
	if (props.contains("oppBlockGenerator")) script->oppBlockGenObj = spawnedObjects.at(props["oppBlockGenerator"]);

	return script;
}

REGISTER_COMPONENT(NetworkManager);

// 게임 상태 ---------------------------------------------------------------------------
bool NetworkManager::IsPlaying() {
	return g_startTick != 0 && !g_ended;
}

uint32_t NetworkManager::GetTimeMs() {
	unsigned long long now = GetTickCount64();
	if (g_startTick == 0 || now < g_startTick) return 0;    // 시작 전 · 대기 시간 중
	return (uint32_t)(now - g_startTick);
}

uint32_t NetworkManager::GetRemainStartTimeMs()
{
	if (g_startTick == 0 || g_ended) return 0;

	const auto now = GetTickCount64();
	return now < g_startTick
		? static_cast<uint32_t>(g_startTick - now)
		: 0;
}

uint32_t NetworkManager::GetScore() {
	return g_score;
}

// 인게임 이벤트 송신 -------------------------------------------------------------------
bool NetworkManager::SendEvent(uint8_t event, uint8_t a8, uint16_t a16, int32_t a32) {
	if (!IsPlaying()) return false;     // 혼자 테스트 중이거나 끝난 뒤

	GameEventPacket pkt = MakeGameEvent((EventType)event, GetTimeMs(), g_score, a8, a16, a32);
	bool ok = SendTyped(sock, pkt);
	if (!ok) cout << "[NetworkManager] 이벤트 " << (int)event << " 전송 실패: " << WSAGetLastError() << endl;
	return ok;
}

bool NetworkManager::SendBlockHit(uint16_t blockIdx, int remainHp) {
	return SendEvent(BLOCK_HIT, 0, blockIdx, remainHp);
}

bool NetworkManager::SendBlockBroken(uint16_t blockIdx, int points) {
	if (IsPlaying()) g_score += points;     // 서버는 "반영한 뒤의 총점"을 받음
	return SendEvent(BLOCK_BROKEN, 0, blockIdx, points);
}

bool NetworkManager::SendItemGet(uint8_t itemType) { return SendEvent(ITEM_GET, itemType); }
bool NetworkManager::SendItemEnd(uint8_t itemType) { return SendEvent(ITEM_END, itemType); }
bool NetworkManager::SendBallLost(int respawnMs)   { return SendEvent(BALL_LOST, 0, 0, respawnMs); }
bool NetworkManager::SendRespawn()                 { return SendEvent(RESPAWN); }

bool NetworkManager::SendStageClear(uint8_t stage, uint16_t ballsLeft, int bonus) {
	if (IsPlaying()) g_score += bonus;
	return SendEvent(STAGE_CLEAR, stage, ballsLeft, bonus);
}

bool NetworkManager::SendStageStart(uint8_t stage) { return SendEvent(STAGE_START, stage); }
