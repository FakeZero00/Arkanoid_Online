#include "BlockGenerator.h"
#include "Object.h"

#include "BlockBehavior.h"
//#include "GameNet.h"

extern map<string, Mesh*> meshChache;
extern map<string, Material*> materialChache;

void BlockGenerator::Start() {
	if (stage == 1) {
		string colors[6] = { "Silver", "Red", "Blue", "Orange", "Magenta", "Green" };
		for (int row = 0; row < 6; ++row) {
			for (int i = 0; i < 11; ++i) {
				Object* block = gameObject->Instantiate("Block" + to_string(i));
				Transform* blockTr = block->GetComponent<Transform>();
				block->AddComponent<MeshRenderer3D>(meshChache["Block"], materialChache[colors[row]]);
				block->AddComponent<BoxCollider>(vec3{ 0.0f, 0.0f, 0.0f }, vec3{ 1.0f, 1.0f, 1.0f })->isTrigger = true;
				block->AddComponent<BlockBehavior>(colors[row], BallName, row * 11 + i, isLocal);	// 블록 번호 = 줄 * 11 + 칸

				float xPos = -14.14f + (2.828f * (float)i);
				float yPos = 31.87f - (1.6f * (float)row);
				blockTr->SetLocalPosition(xPos, yPos, 0.0f);
				blocks[row * 11 + i] = block;
			}
		}
	}
}

// 상대 판만: 수신 스레드가 큐에 넣은 상대 이벤트를 메인 스레드에서 꺼내 반영
// (상대 블록은 충돌로 깨지지 않으므로 여기서 지운 블록 말고는 Destroy 되지 않음)
void BlockGenerator::Update(float deltaTime) {
	if (isLocal) return;	// 큐는 상대 판 하나만 꺼냄 (내 판이 꺼내면 이벤트를 잃음)

	//GameNet::OppEvent e;
	//while (GameNet::PopOppEvent(e)) {
	//	constexpr uint8_t BLOCK_BROKEN_EVENT = 1;	// Protocol.h EventType::BLOCK_BROKEN (winsock 충돌 때문에 include 안 함)
	//	if (e.event != BLOCK_BROKEN_EVENT) continue;	// 우선 블록 파괴만 반영. 나머지는 이후 추가

	//	if (e.arg16 >= MAX_BLOCKS || blocks[e.arg16] == nullptr) {
	//		cout << "[상대 판] 없는 블록 번호 " << e.arg16 << " → 무시" << endl;
	//		continue;
	//	}
	//	blocks[e.arg16]->Destroy();
	//	blocks[e.arg16] = nullptr;
	//}
}

Component* BlockGenerator::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	BlockGenerator* blockGenerator = obj->AddComponent<BlockGenerator>();
	
	if (props.contains("stage")) blockGenerator->stage = props["stage"].get<int>();
	if (props.contains("BallName")) blockGenerator->BallName = props["BallName"];
	if (props.contains("isLocal")) blockGenerator->isLocal = props["isLocal"].get<bool>();

	return blockGenerator;
}

REGISTER_COMPONENT(BlockGenerator);