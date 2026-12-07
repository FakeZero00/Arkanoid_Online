#include "NetworkManager.h"	// winsock(Network.h)이 다른 헤더보다 먼저 오도록 맨 위에 둠
#include "BlockBehavior.h"
#include "Object.h"

extern map<string, Material*> materialChache;

void BlockBehavior::Start() {
	blockGenerator = gameObject->GetComponent<Transform>()->parent->gameObject->GetComponent<BlockGenerator>();
	mr = gameObject->GetComponent<MeshRenderer3D>();
}

void BlockBehavior::OnTriggerEnter(Object* other)
{
	if (!isLocal) return;	// 상대 판 블록은 서버에서 받은 BLOCK_BROKEN으로만 지움 (11/22 수신)
	if (broken) return;		// 이미 깨짐 (지워지기 전에 공이 또 닿은 경우)

	if (other->name == BallName) {
		hitCount++;

		int maxHp = (color == "Silver") ? 2 : 1;
		if (hitCount >= maxHp) {
			broken = true;
			int point = (color == "Silver") ? BLOCK_SCORE_SILVER : BLOCK_SCORE_NORMAL;
			// 깨질 때는 BLOCK_BROKEN 하나만 보냄 (상대 화면은 이것만 보고 블록을 지움)
			NetworkManager::SendBlockBroken((uint16_t)blockIndex, point);
			gameManager->SetPlayer1Score(gameManager->GetPlayer1Score() + point);
			blockGenerator->BreakBlockLocal(blockIndex);
		}
		else {
			// 맞았지만 안 깨짐: 남은 내구도를 보냄
			mr->materials[0] = materialChache["BrokenSilver"];
			NetworkManager::SendBlockHit((uint16_t)blockIndex, maxHp - hitCount);
		}
	}
}

Component* BlockBehavior::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects)
{
	BlockBehavior* blockBehavior = obj->AddComponent<BlockBehavior>();

	if (props.contains("BallName")) blockBehavior->BallName = props["BallName"];

	return blockBehavior;
}

REGISTER_COMPONENT(BlockBehavior);