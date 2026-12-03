#include "NetworkManager.h"
#include "AllNetworkLib.h"
#include <iostream>

extern SOCKET sock;                 // main.cpp의 로비 · 인게임 공용 TCP 소켓
extern CRITICAL_SECTION csRecv;     // main.cpp. ctx->recvBuffer · bufSize 임계영역

// 게임 상태. 받기(Update)와 보내기(게임 스크립트) 모두 메인 스레드에서만 쓰므로 잠금 불필요
namespace {
	unsigned long long g_startTick = 0;     // timeMs = 0 이 되는 시각. 0 = 시작 전
	bool               g_ended = false;
	uint32_t           g_score = 0;
}

void NetworkManager::Start() {
	ctx = &gameObject->ctx;

	gameManager = gameManagerObj->GetComponent<GameManager>();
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
		if (type == SC_GAME_START) {
			GameStartPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				ctx->udpStartRequested = true;
			}
			continue;
		}

		// 게임 시작: 송신에 쓰는 상태 초기화 (countdownMs 뒤가 timeMs = 0)
		if (type == SC_GAME_START) {
			GameStartPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				g_score = 0;
				g_ended = false;
				g_startTick = GetTickCount64() + pkt.countdownMs;
				cout << "[NetworkManager] 게임 시작: 제한 " << pkt.timeLimitSec << "초, " << pkt.countdownMs << "ms 후 시작" << endl;
			}
		}

		// 게임 종료: 이후 이벤트는 보내지 않음
		else if (type == SC_GAME_END) {
			GameEndPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				g_ended = true;
				cout << "[NetworkManager] 게임 종료: 결과 " << (int)pkt.result << ", 사유 " << (int)pkt.reason
					<< ", 내 점수 " << pkt.myScore << " : 상대 " << pkt.oppScore << endl;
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
