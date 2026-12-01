#pragma once
#include "Component.h"
#include "../AllComponent.h"

class TestScript : public Component {
private:
	Transform* tr;
	RigidBody* rb;

	Object* testButtonObj = nullptr;
	UIButton* testButton = nullptr;

	Object* testProgressBarObj = nullptr;
	UIProgressBar* testProgressBar = nullptr;

	float max = 1.0f;

public:
	void Start() override;
	void Update(float deltaTime) override;

	void OnTriggerStay(Object* other) override;

	void Jump();
	void ReduceProgress(float val);

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};