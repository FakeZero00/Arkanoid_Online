#include "BlockGenerator.h"
#include "Object.h"

#include "BlockBehavior.h"
#include "MeshRenderer3D.h"

extern map<string, Mesh*> meshChache;
extern map<string, Material*> materialChache;

void BlockGenerator::Start() {
	gameManager = gameManagerObj->GetComponent<GameManager>();

	if (stage == 1) {
		BuildStage(stage);
	}
}

void BlockGenerator::Update(float deltaTime) {
}

// 상대 판만: 받은 블록 번호의 블록을 지움
// (상대 블록은 충돌로 깨지지 않으므로 여기서 지운 블록 말고는 Destroy 되지 않음)
bool BlockGenerator::BreakBlock(int idx) {
	if (isLocal) return false;		// 내 판 블록은 공 충돌(BlockBehavior)로만 깨짐

	if (idx < 0 || idx >= MAX_BLOCKS || blocks[idx] == nullptr) {
		cout << "[상대 판] 없는 블록 번호 " << idx << " → 무시" << endl;
		return false;
	}
	blocks[idx]->Destroy();
	blocks[idx] = nullptr;
	return true;
}

bool BlockGenerator::HitBlock(int idx) {
	if (isLocal) return false;		// 내 판 블록은 공 충돌(BlockBehavior)로만 맞음
	if (idx < 0 || idx >= MAX_BLOCKS || blocks[idx] == nullptr) {
		cout << "[상대 판] 없는 블록 번호 " << idx << " → 무시" << endl;
		return false;
	}

	blocks[idx]->GetComponent<MeshRenderer3D>()->materials[0] = materialChache["BrokenSilver"];
	return true;
}

bool BlockGenerator::BreakBlockLocal(int idx) {
	if (!isLocal) return false;

	if (idx < 0 || idx >= MAX_BLOCKS || blocks[idx] == nullptr) {
		cout << "[내 판] 없는 블록 번호 " << idx << " → 무시" << endl;
		return false;
	}
	blocks[idx]->Destroy();
	blocks[idx] = nullptr;
	return true;
}

void BlockGenerator::ClearBlocks() {
	for (int i = 0; i < MAX_BLOCKS; ++i) {
		if (blocks[i]) {
			blocks[i]->Destroy();
			blocks[i] = nullptr;
		}
	}
}

void BlockGenerator::BuildStage(int stageNum) {
	string colors[6] = { "Silver", "Red", "Blue", "Orange", "Magenta", "Green" };
	for (int row = 0; row < 6; ++row) {
		for (int i = 0; i < 11; ++i) {
			Object* block = gameObject->Instantiate("Block" + to_string(i));
			Transform* blockTr = block->GetComponent<Transform>();
			block->AddComponent<MeshRenderer3D>(meshChache["Block"], materialChache[colors[row]]);
			block->AddComponent<BoxCollider>(vec3{ 0.0f, 0.0f, 0.0f }, vec3{ 1.0f, 1.0f, 1.0f })->isTrigger = true;
			block->AddComponent<BlockBehavior>(colors[row], BallName, row * 11 + i, isLocal, gameManager);	// 블록 번호 = 줄 * 11 + 칸

			float xPos = -14.14f + (2.828f * (float)i);
			float yPos = 31.87f - (1.6f * (float)row);
			blockTr->SetLocalPosition(xPos, yPos, 0.0f);
			blocks[row * 11 + i] = block;
		}
	}
}

Component* BlockGenerator::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	BlockGenerator* blockGenerator = obj->AddComponent<BlockGenerator>();
	
	if (props.contains("stage")) blockGenerator->stage = props["stage"].get<int>();
	if (props.contains("BallName")) blockGenerator->BallName = props["BallName"];
	if (props.contains("isLocal")) blockGenerator->isLocal = props["isLocal"].get<bool>();
	if (props.contains("gameManager")) blockGenerator->gameManagerObj = spawnedObjects.at(props["gameManager"]);

	return blockGenerator;
}

REGISTER_COMPONENT(BlockGenerator);