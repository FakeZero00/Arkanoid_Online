#pragma once
#include "Network.h"
#include "Component.h"
#include "AppContext.h"
#include "Object.h"

#include "GameManager.h"
#include "BlockGenerator.h"

#include "RoomInfo.h"
#include "UdpClient.h"

// 블록 점수 (임시값. 팀에서 점수 규칙이 정해지면 수정)
constexpr int BLOCK_SCORE_NORMAL = 100;
constexpr int BLOCK_SCORE_SILVER = 200;     // 2번 맞아야 깨지는 블록

class NetworkManager : public Component {
private:
	AppContext* ctx;

	Object* gameManagerObj;
	GameManager* gameManager;

	Object* pBlockGenObj = nullptr;		// 내 판 블록 생성기 (Default_Scene.json "blockGenerator")
	BlockGenerator* pBlockGen = nullptr;

	Object* oppBlockGenObj = nullptr;		// 상대 판 블록 생성기 (Default_Scene.json "oppBlockGenerator")
	BlockGenerator* oppBlockGen = nullptr;

	static bool SendEvent(uint8_t event, uint8_t a8 = 0, uint16_t a16 = 0, int32_t a32 = 0);

public:
	void Start() override;
	void Update(float deltaTime) override;

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

	// 게임 상태 (SC_GAME_START · SC_GAME_END를 받으면 Update에서 바뀜) ----------------
	static bool     IsPlaying();        // 시작 후 ~ 종료 전
	static uint32_t GetTimeMs();        // 게임 시작 후 경과 시간 (대기 시간 중에는 0)
	static uint32_t GetRemainStartTimeMs();   // 게임 시작 대기 시간 (대기 시간 후에는 0)
	static uint32_t GetScore();         // 내 총점

	// 인게임 이벤트 송신 (게임 스크립트에서 호출, static이라 어디서나 NetworkManager::Send...) --
	// 성공하면 true. 게임 중이 아니거나(혼자 테스트 · 종료 후) 전송 실패면 false (게임은 계속 진행)
	static bool SendBlockHit(uint16_t blockIdx, int remainHp);        // 맞았지만 안 깨짐
	static bool SendBlockBroken(uint16_t blockIdx, int points);       // 깨짐. 점수를 더한 뒤 보냄
	static bool SendItemGet(uint8_t itemType);
	static bool SendItemEnd(uint8_t itemType);
	static bool SendBallLost(int respawnMs);
	static bool SendRespawn();
	static bool SendStageClear(uint8_t stage, uint16_t ballsLeft, int bonus);  // 보너스를 더한 뒤 보냄
	static bool SendStageStart(uint8_t stage);
};
