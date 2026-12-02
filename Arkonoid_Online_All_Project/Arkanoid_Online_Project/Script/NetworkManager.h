#pragma once
#include "Network.h"
#include "Component.h"
#include "AppContext.h"
#include "Object.h"

#include "GameManager.h"

class NetworkManager : public Component {
private:
	AppContext* ctx;

	Object* gameManagerObj;
	GameManager* gameManager;

public:
	void Start() override;
	void Update(float deltaTime) override;

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};