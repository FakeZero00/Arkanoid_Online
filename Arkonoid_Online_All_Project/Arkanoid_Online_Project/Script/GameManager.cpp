#include "GameManager.h"
#include "AllNetworkLib.h"

extern SOCKET sock;

void GameManager::Start() {

	timerText = timerObj->GetComponent<UIText>();

}

void GameManager::Update(float deltaTime) {
	timerText->SetText(to_string(currentTime));
}

void GameManager::SetCurrentTime(int time) {
	currentTime = time;
}

Component* GameManager::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	GameManager* script = obj->AddComponent<GameManager>();
	
	if (props.contains("timerObj")) script->timerObj = spawnedObjects.at(props["timerObj"]);
	
	return script;
}

REGISTER_COMPONENT(GameManager);