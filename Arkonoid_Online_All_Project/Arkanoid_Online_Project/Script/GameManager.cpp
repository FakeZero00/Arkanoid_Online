#include "GameManager.h"
#include "AllNetworkLib.h"
//#include "GameNet.h"

extern SOCKET sock;

void GameManager::Start() {

	timerText = timerObj->GetComponent<UIText>();

}

void GameManager::Update(float deltaTime) {
	//currentTime = GameNet::GetTimeMs() / 1000;
	//timerText->SetText(to_string(currentTime));
}

Component* GameManager::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	GameManager* script = obj->AddComponent<GameManager>();
	
	if (props.contains("timerObj")) script->timerObj = spawnedObjects.at(props["timerObj"]);
	
	return script;
}

REGISTER_COMPONENT(GameManager);