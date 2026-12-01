#pragma once
#include "Component.h"
#include "../AllComponent.h"
#include "Object.h"

class GameManager : public Component {
private:
	Object* timerObj;
	UIText* timerText;

	int currentTime = 60;

public:
	void Start() override;
	void Update(float deltaTime) override;

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};

