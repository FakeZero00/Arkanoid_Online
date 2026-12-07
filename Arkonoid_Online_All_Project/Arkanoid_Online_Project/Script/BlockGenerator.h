#pragma once
#include "Component.h"
#include "../AllComponent.h"
#include "GameManager.h"

class BlockGenerator : public Component {
private:
	int stage = 0;

	string BallName = "pBall";
	bool isLocal = true;	// true = 내 판, false = 상대 판 (Default_Scene.json에서 지정)

	static constexpr int MAX_BLOCKS = 66;	// 스테이지 1 (6줄 x 11칸). 서버 BLOCK_COUNT와 같아야 함
	Object* blocks[MAX_BLOCKS] = {};		// 블록 번호 → 블록. 상대 판에서 받은 번호로 블록을 찾는 데 사용

	Object* gameManagerObj;
	GameManager* gameManager;

public:
	void Start() override;
	void Update(float deltaTime) override;

	// 상대 판: 서버에서 받은 BLOCK_BROKEN의 블록 번호로 블록을 지움 (NetworkManager가 메인 스레드에서 호출)
	// 지웠으면 true. 내 판이거나 없는 번호 · 이미 지운 블록이면 false
	bool BreakBlock(int idx);
	bool HitBlock(int idx);		// 상대 판: 서버에서 받은 BLOCK_HIT의 블록 번호로 블록을 맞음 (NetworkManager가 메인 스레드에서 호출)
	bool BreakBlockLocal(int idx);	// 내 판: 블록 충돌로 깨진 블록을 지움 (BlockBehavior가 메인 스레드에서 호출)

	void ClearBlocks();
	void BuildStage(int stageNum);

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};