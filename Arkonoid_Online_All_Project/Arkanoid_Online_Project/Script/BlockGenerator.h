#pragma once
#include "Component.h"
#include "../AllComponent.h"

class BlockGenerator : public Component {
private:
	int stage = 0;

	string BallName = "pBall";
	bool isLocal = true;	// true = 내 판, false = 상대 판 (Default_Scene.json에서 지정)

	static constexpr int MAX_BLOCKS = 66;	// 스테이지 1 (6줄 x 11칸). 서버 BLOCK_COUNT와 같아야 함
	Object* blocks[MAX_BLOCKS] = {};		// 블록 번호 → 블록. 상대 판에서 받은 번호로 블록을 찾는 데 사용

public:
	void Start() override;
	void Update(float deltaTime) override;	// 상대 판: 받은 이벤트를 꺼내 화면에 반영

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};