#include "Room.h"
#include <map>
#ifdef ARKANOID_SERVER
#include "UdpRelay.h"
#endif

// 이벤트 검사 · 반영 (Room.cpp 안에서만 사용) -----------------------------------------
namespace {

// 이벤트가 말이 되는지 검사. 정상이면 nullptr, 이상하면 이유 문자열
const char* ValidateEvent(const PlayerGameState& st, const GameEventPacket& p)
{
    if (p.score < st.score)       return "점수가 줄어듦";
    if (p.timeMs < st.lastTimeMs) return "timeMs가 이전보다 작음";
    if (p.timeMs > TIME_LIMIT_SEC * 1000u) return "제한시간이 지난 뒤의 이벤트";

    switch (p.event) {
    case BLOCK_HIT:
    case BLOCK_BROKEN:
        if (p.arg16 >= BLOCK_COUNT) return "블록 인덱스 범위 밖";
        break;
    case STAGE_CLEAR:
        if (p.arg8 != st.stage) return "지금 스테이지와 다른 번호를 클리어";
        if (st.cleared)         return "이미 클리어한 스테이지";
        break;
    case STAGE_START:
        if (!st.cleared)              return "지금 스테이지를 클리어하지 않고 다음 스테이지 시작";
        if (p.arg8 != st.stage + 1)   return "스테이지 순서가 맞지 않음";
        if (p.arg8 > MAX_STAGE)       return "스테이지 범위 밖";
        break;
    default:
        break;
    }
    return nullptr;
}

// 검사를 통과한 이벤트를 상태에 반영
void ApplyEvent(PlayerGameState& st, const GameEventPacket& p)
{
    st.score = p.score;
    st.lastTimeMs = p.timeMs;

    if (p.event == STAGE_CLEAR) {
        st.cleared = true;
        if (st.stage == MAX_STAGE) st.finished = true;
    }
    else if (p.event == STAGE_START) {
        st.stage = p.arg8;
        st.cleared = false;
    }
}

} // namespace

// 생성 · 소멸 ----------------------------------------------------------------------
Room::Room(Session* host, int id)
{
    InitializeCriticalSection(&cs);
    hStop = CreateEvent(nullptr, TRUE, FALSE, nullptr);     // 수동 리셋: 한 번 켜면 계속 켜짐
    sessions[0] = host;
    roomId = id;
}

Room::~Room()
{
    // 타이머 스레드가 this를 쓰고 있을 수 있으므로, 깨워서 끝날 때까지 기다린 뒤 정리
    // (타이머 스레드 안에서 delete 하면 안 됨)
    if (hStop) SetEvent(hStop);
    if (hTimer) {
        WaitForSingleObject(hTimer, INFINITE);
        CloseHandle(hTimer);
    }
    if (hStop) CloseHandle(hStop);
    DeleteCriticalSection(&cs);
}

// 쓰기 전용 ------------------------------------------------------------------------
void Room::SetIsReady(int idx, bool state)
{
    isReady[idx] = state;
}

// 읽기 전용 ------------------------------------------------------------------------
RoomState Room::GetState() const
{
    EnterCriticalSection(&cs);
    RoomState s = state;
    LeaveCriticalSection(&cs);
    return s;
}

bool Room::IsFull() const
{
    EnterCriticalSection(&cs);
    bool full = (sessions[0] != nullptr && sessions[1] != nullptr);
    LeaveCriticalSection(&cs);
    return full;
}

Session* Room::GetSession(int idx) const
{
    if (idx < 0 || idx > 1) return nullptr;
    EnterCriticalSection(&cs);
    Session* s = sessions[idx];
    LeaveCriticalSection(&cs);
    return s;
}

uint32_t Room::GetScore(int idx) const
{
    if (idx < 0 || idx > 1) return 0;
    EnterCriticalSection(&cs);
    uint32_t score = states[idx].score;
    LeaveCriticalSection(&cs);
    return score;
}

int Room::IndexOf(Session* s) const
{
    return sessions[0] == s ? 0 : (sessions[1] == s ? 1 : -1);
}

char* Room::GetRoomName() const
{
	return (char*)roomName;
}

char* Room::GetPlayerName(int idx) const
{
	if (idx < 0 || idx > 1) return nullptr;
	return sessions[idx] ? sessions[idx]->GetPlayerName() : nullptr;
}

uint8_t Room::GetId() const
{
	return roomId;
}

bool Room::GetIsReady(int idx) const
{
    return isReady[idx];
}

// 동작 -----------------------------------------------------------------------------
bool Room::Join(Session* guest)
{
    EnterCriticalSection(&cs);
    bool ok = (state == RoomState::Waiting && sessions[1] == nullptr && guest != sessions[0]);
    if (ok) sessions[1] = guest;
    LeaveCriticalSection(&cs);
    return ok;
}

bool Room::Leave(Session* s)
{
	EnterCriticalSection(&cs);
	int idx = IndexOf(s);
	bool stopTimer = false;
	if (state == RoomState::Playing || state == RoomState::TimeUp) {  // 확인과 변경을 같은 잠금 안에서 → 한 번만 종료
		state = RoomState::Waiting;
#ifdef ARKANOID_SERVER
		ResetUdpPlayers(roomId);
#endif
		stopTimer = true;
		if (idx >= 0) {
			sessions[1 - idx]->Send(MakeGameEnd(RESULT_WIN, REASON_OPP_LEFT,
				states[1 - idx].score, states[idx].score));
            if (idx == 0) {
				printf("[방 %d] 호스트 세션 %d가 나감 → 세션 %d 승리\n", roomId, s->GetId(), sessions[1]->GetId());

				// 호스트가 나가면 게스트를 호스트로 승격
                sessions[0] = sessions[1];
				sessions[1] = nullptr;

				isReady[1] = false;
            }
            else if (idx == 1) {
				printf("[방 %d] 게스트 세션 %d가 나감 → 세션 %d 승리\n", roomId, s->GetId(), sessions[0]->GetId());
				sessions[1] = nullptr;
				isReady[1] = false;
            }
            else {
				printf("[방 %d] 세션 %d가 나감 → 방에 없던 세션\n", roomId, s->GetId());
                LeaveCriticalSection(&cs);
				return false;
            }
		}
	}
	else if (state == RoomState::Waiting) {
        if (idx == 0) {
            printf("[방 %d] 호스트 세션 %d가 나감\n", roomId, s->GetId());

            // 호스트가 나가면 게스트를 호스트로 승격
            sessions[0] = sessions[1];
            sessions[1] = nullptr;

            isReady[1] = false;
        }
        else if (idx == 1) {
            printf("[방 %d] 게스트 세션 %d가 나감\n", roomId, s->GetId());
            sessions[1] = nullptr;
            isReady[1] = false;
        }
        else {
            printf("[방 %d] 세션 %d가 나감\n", roomId, s->GetId());
            LeaveCriticalSection(&cs);
            return false;
        }
	}

    // 점수 초기화
    states[0] = PlayerGameState{};
    states[1] = PlayerGameState{};
	LeaveCriticalSection(&cs);

	//양쪽에 방 정보 갱신을 위해 정보 송신
    SendConnectedRoomInfo(s->GetSocket(), nullptr, s);
	if (sessions[0]) SendConnectedRoomInfo(sessions[0]->GetSocket(), this, sessions[0]);

	if (stopTimer) SetEvent(hStop);          // 모두 클리어로 끝나면 타이머를 바로 깨워서 종료 (시간 종료면 이미 끝나는 중이라 영향 없음)
	return true;
}

void Room::StartGame()
{
    uint32_t seed = (uint32_t)GetTickCount64() ^ ((uint32_t)rand() << 16);

    // 지난 판 정리 (같은 방에서 다시 시작할 때)
    // Waiting이면 지난 판 타이머 스레드는 이미 끝났거나 곧 끝남 → 끝날 때까지 기다린 뒤 멈춤 신호(hStop)를 끔
    // hStop은 수동 리셋이라 끄지 않으면 새 타이머가 시작하자마자 종료됨
    // (잠금 안에서 기다리면 타이머 스레드가 잠금을 기다리다 서로 멈출 수 있어서 잠금 밖에서 처리)
    if (GetState() == RoomState::Waiting) {
        if (hTimer) {
            WaitForSingleObject(hTimer, INFINITE);
            CloseHandle(hTimer);
            hTimer = nullptr;
        }
        ResetEvent(hStop);
    }

    // 확인과 변경을 같은 잠금 안에서 → 두 번 시작되지 않음
    EnterCriticalSection(&cs);
    // 두 명이 모였는지 확인
    bool ok = (state == RoomState::Waiting && sessions[0] && sessions[1]);
    if (!ok) {
        printf("[방] 게임 시작 실패: 두 명이 모이지 않음\n");
        LeaveCriticalSection(&cs);
        return;
    }

	// 두 명이 모두 준비 상태인지 확인
    ok = (isReady[0] && isReady[1]);
    if (!ok) {
        printf("[방] 게임 시작 실패: 준비 상태가 아님\n");
        LeaveCriticalSection(&cs);
        return;
    }
    Session* a = sessions[0];
    Session* b = sessions[1];

    // 새 판: 점수 · 스테이지 · 마지막 timeMs 초기화 (안 하면 지난 판 기록으로 검사해서 새 판 이벤트가 거부됨)
    states[0] = PlayerGameState{};
    states[1] = PlayerGameState{};
    startTick = GetTickCount64() + COUNTDOWN_MS;
    state = RoomState::Playing;
    LeaveCriticalSection(&cs);

    GameStartPacket pkt = MakeGameStart(seed, TIME_LIMIT_SEC, COUNTDOWN_MS);
    a->Send(pkt);
    b->Send(pkt);
    printf("[방] 게임 시작: 세션 %d vs 세션 %d (seed=%08X, 제한 %u초, 대기 %ums)\n",
        a->GetId(), b->GetId(), seed, TIME_LIMIT_SEC, COUNTDOWN_MS);

    // 방마다 타이머 스레드 1개. 위의 ok 확인 덕분에 한 번만 만들어짐
    hTimer = CreateThread(nullptr, 0, TimerThread, this, 0, nullptr);
    if (!hTimer) printf("[방] 타이머 스레드 생성 실패: %lu\n", GetLastError());
}

// 타이머 ---------------------------------------------------------------------------
DWORD WINAPI Room::TimerThread(LPVOID arg)
{
    static_cast<Room*>(arg)->TimerLoop();
    return 0;
}

bool Room::WaitUntil(ULONGLONG tick)
{
    ULONGLONG now = GetTickCount64();
    DWORD ms = (tick > now) ? (DWORD)(tick - now) : 0;
    return WaitForSingleObject(hStop, ms) == WAIT_TIMEOUT;     // 신호가 오면 바로 깨어남
}

// 1초씩 세되 시작 시각 기준으로 기다려서 오차가 쌓이지 않음.
// 상태 확인과 변경은 같은 잠금 안에서, send와 printf는 잠금 밖에서
void Room::TimerLoop()
{
    for (uint16_t sec = 0; sec <= TIME_LIMIT_SEC; ++sec) {
        if (!WaitUntil(startTick + sec * 1000ULL)) {
            printf("[타이머] 게임이 끝나서 타이머 종료\n");
            return;
        }
        uint16_t remain = (uint16_t)(TIME_LIMIT_SEC - sec);

        EnterCriticalSection(&cs);
        bool running = (state == RoomState::Playing);
        if (running && remain == 0) state = RoomState::TimeUp;
        Session* a = sessions[0];
        Session* b = sessions[1];
        LeaveCriticalSection(&cs);

        if (!running) {
            printf("[타이머] 게임이 이미 끝나서 타이머 종료 (남은 시간 %u초 시점)\n", remain);
            return;
        }
        if (remain % SYNC_INTERVAL_SEC == 0) {
            TimeSyncPacket pkt = MakeTimeSync(remain);
            a->Send(pkt);
            b->Send(pkt);
            printf("[타이머] 남은 시간 %u초 -> 두 클라이언트에 전송\n", remain);
        }
    }
    printf("[타이머] 시간 종료 -> %ums 동안 제한시간 안의 이벤트만 받음\n", GRACE_MS);

    if (!WaitUntil(startTick + TIME_LIMIT_SEC * 1000ULL + GRACE_MS)) {
        printf("[타이머] 게임이 끝나서 타이머 종료\n");
        return;
    }
    printf("[타이머] 유예 끝\n");
    EndGame(REASON_TIME_OVER);          // 이미 다른 이유로 끝났으면 EndGame 안에서 아무것도 안 함
}

// 게임 종료 ------------------------------------------------------------------------
// 확인과 변경을 같은 잠금 안에서 → 시간 종료와 모두 클리어가 겹쳐도 결과는 한 번만 나감
void Room::EndGame(EndReason reason)
{
    EnterCriticalSection(&cs);
    bool ok = (state == RoomState::Playing || state == RoomState::TimeUp);
    if (ok) {
        state = RoomState::Waiting;
#ifdef ARKANOID_SERVER
        ResetUdpPlayers(roomId);
#endif
    }
    Session* a  = sessions[0];
    Session* b  = sessions[1];
    uint32_t s0 = states[0].score, s1 = states[1].score;
    LeaveCriticalSection(&cs);

    if (!ok) return;                    // 이미 끝남 (상대 이탈, 다른 종료 이유)

    SetEvent(hStop);                    // 모두 클리어로 끝나면 타이머를 바로 깨워서 종료 (시간 종료면 이미 끝나는 중이라 영향 없음)

    // 점수만 비교 (Level_Design: 점수가 높은 쪽 승리, 같으면 무승부)
    GameResult r0, r1;
    if      (s0 > s1) { r0 = RESULT_WIN;  r1 = RESULT_LOSE; }
    else if (s0 < s1) { r0 = RESULT_LOSE; r1 = RESULT_WIN;  }
    else              { r0 = RESULT_DRAW; r1 = RESULT_DRAW; }

    a->Send(MakeGameEnd(r0, reason, s0, s1));   // 받는 사람 기준: 내 점수, 상대 점수
    b->Send(MakeGameEnd(r1, reason, s1, s0));

    static const char* RESULT_TEXT[] = { "패배", "승리", "무승부" };
    static const char* REASON_TEXT[] = { "시간 종료", "모두 클리어", "상대 이탈" };
    printf("[결과] %s: 세션 %d %s (%u점) : 세션 %d %s (%u점)\n", REASON_TEXT[reason],
        a->GetId(), RESULT_TEXT[r0], s0, b->GetId(), RESULT_TEXT[r1], s1);
}

void Room::OnGameEvent(Session* from, GameEventPacket pkt)
{
    if (!IsValidEventType(pkt.event)) {
        printf("[방] 세션 %d: 잘못된 event 값 %u → 중계 안 함\n", from->GetId(), pkt.event);
        return;
    }

    // 잠금 안에서는 검사 · 갱신 · 복사만 하고, send와 printf는 잠금 밖에서
    EnterCriticalSection(&cs);
    Session*        opp = nullptr;
    const char*     reject = nullptr;
    PlayerGameState after{};
    bool            bothFinished = false, justFinished = false;
    bool            inGrace = (state == RoomState::TimeUp);   // 유예 중: 검사에서 timeMs가 제한시간 안인 것만 통과
    int idx = IndexOf(from);
    if ((state == RoomState::Playing || inGrace) && idx >= 0) {
        PlayerGameState& st = states[idx];
        reject = ValidateEvent(st, pkt);
        if (!reject) {
            bool wasFinished = st.finished;
            ApplyEvent(st, pkt);
            justFinished = !wasFinished && st.finished;
            bothFinished = states[0].finished && states[1].finished;
            opp = sessions[1 - idx];
        }
        after = st;
    }
    LeaveCriticalSection(&cs);

    if (idx < 0 || (!opp && !reject)) {
        printf("[방] 세션 %d: 게임 중이 아님 → 무시\n", from->GetId());
        return;
    }
    if (reject) {
        printf("[검사] 세션 %d: %s 거부 (%s) → 중계 안 함. 서버 기록 score=%u stage=%u, 받은 score=%u timeMs=%u arg8=%u arg16=%u\n",
            from->GetId(), EVENT_NAME[pkt.event], reject, after.score, after.stage,
            pkt.score, pkt.timeMs, pkt.arg8, pkt.arg16);
        return;
    }

    printf("[중계] 세션 %d → 세션 %d : %s timeMs=%u arg8=%u arg16=%u arg32=%d score=%u%s\n",
        from->GetId(), opp->GetId(), EVENT_NAME[pkt.event], pkt.timeMs,
        pkt.arg8, pkt.arg16, pkt.arg32, pkt.score,
        inGrace ? " (유예 시간 중 도착, 제한시간 안의 이벤트라 받음)" : "");
    printf("[상태] 세션 %d: score=%u stage=%u%s%s\n", from->GetId(), after.score, after.stage,
        after.cleared ? " (클리어)" : "", after.finished ? " (모든 스테이지 완료)" : "");
    if (justFinished)
        printf("[상태] 세션 %d 모든 스테이지 클리어%s\n", from->GetId(),
            bothFinished ? " → 두 사람 모두 완료, 게임 종료" : " → 상대가 끝내거나 시간이 끝날 때까지 대기");

    pkt.type = SC_OPP_EVENT;       // 본문은 그대로, type만 바꿈
    opp->Send(pkt);                // 마지막 클리어 이벤트를 먼저 중계한 뒤 결과 전송

    if (bothFinished && justFinished) EndGame(REASON_ALL_CLEAR);
}

void Room::OnLeave(Session* s)
{
    EnterCriticalSection(&cs);
    Session* opp = nullptr;
    uint32_t oppScore = 0, leftScore = 0;
    int idx = IndexOf(s);
    bool stopTimer = false;
    if (state == RoomState::Playing || state == RoomState::TimeUp) {  // 확인과 변경을 같은 잠금 안에서 → 한 번만 종료
        state = RoomState::Waiting;
#ifdef ARKANOID_SERVER
        ResetUdpPlayers(roomId);
#endif
        stopTimer = true;
        if (idx >= 0) {
            opp = sessions[1 - idx];
            oppScore = states[1 - idx].score;
            leftScore = states[idx].score;
        }
    }
    else if (state == RoomState::Waiting && idx == 1) {
        sessions[1] = nullptr;                // 시작 전에 게스트가 나가면 자리만 비움
    }
    LeaveCriticalSection(&cs);

    if (stopTimer) SetEvent(hStop);           // 타이머가 다음 1초까지 기다리지 않고 바로 끝나게

    if (opp) {
        opp->Send(MakeOppLeft());
        opp->Send(MakeGameEnd(RESULT_WIN, REASON_OPP_LEFT, oppScore, leftScore));  // 받는 사람 기준: 내 점수, 상대 점수
        printf("[방] 세션 %d 이탈 → 세션 %d 승리 처리 (점수 %u : %u)\n", s->GetId(), opp->GetId(), oppScore, leftScore);
    }
}

////////////////////패킷용 함수//////////////////////////
// 접속중인 방 정보 송신(코드는 Room.cpp에 있음)
bool SendConnectedRoomInfo(SOCKET sock, Room* room, Session* session)
{
    ConnectedRoomInfo p{};
    p.size = sizeof(ConnectedRoomInfo);
    p.type = SC_CONNECTED_ROOM_INFO;

	

	if (room == nullptr) {
		p.isHost = false;
		p.roomId = 0;
		strncpy_s(p.hostName, "Not Connected", sizeof(p.hostName) - 1);
		p.hostName[sizeof(p.hostName) - 1] = '\0';
		strncpy_s(p.guestName, "Not Connected", sizeof(p.guestName) - 1);
		p.guestName[sizeof(p.guestName) - 1] = '\0';
		p.guestReady = false;
		return SendTyped(sock, p);
	}

    if (session == room->GetSession(0)) p.isHost = true;
    else p.isHost = false;

    p.roomId = room->GetId();
    strncpy_s(p.hostName, room->GetPlayerName(0), sizeof(p.hostName) - 1);
    p.hostName[sizeof(p.hostName) - 1] = '\0';

    if (room->GetSession(1) != nullptr) {
        strncpy_s(p.guestName, room->GetPlayerName(1), sizeof(p.guestName) - 1);
        p.guestName[sizeof(p.guestName) - 1] = '\0';
        p.guestReady = room->GetIsReady(1);
    }
    else {
        strncpy_s(p.guestName, "Not Connected", sizeof(p.guestName) - 1);
        p.guestName[sizeof(p.guestName) - 1] = '\0';
        p.guestReady = false;
    }

    return SendTyped(sock, p);
}

//방 정보 송신
bool SendRoomList(SOCKET sock, std::map<uint8_t, Room*> id2rooms)
{
    RoomListPacket p{};
    p.size = sizeof(RoomListPacket);
    p.type = SC_ROOM_LIST;
    p.roomCount = static_cast<uint8_t>(id2rooms.size());
    int count = 0;
    for (const auto& pair : id2rooms) {
		p.roomID[count] = pair.first;
        strncpy_s(p.roomName[count], pair.second->GetRoomName(), sizeof(p.roomName[count]) - 1);
        p.roomName[count][sizeof(p.roomName[count]) - 1] = '\0';
        count++;
    }

    return SendTyped(sock, p);
}