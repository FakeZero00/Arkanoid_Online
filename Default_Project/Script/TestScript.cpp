#include "TestScript.h"
#include "Object.h"

void TestScript::Start() {
	tr = gameObject->GetComponent<Transform>();
	rb = gameObject->GetComponent<RigidBody>();

	testButton = testButtonObj->GetComponent<UIButton>();
	testButton->SetOnPress(this, &TestScript::ReduceProgress, 0.1f);
	testButton->SetOnHold(this, &TestScript::Jump);

	testProgressBar = testProgressBarObj->GetComponent<UIProgressBar>();
}

void TestScript::Update(float deltaTime) {
	InputManager inputManager = gameObject->ctx.inputManager;

	if (inputManager.GetKeyPressed(GLFW_KEY_R)) {
		Jump();
	}
	if (inputManager.GetKeyPressed(GLFW_KEY_UP)) {
		tr->Translate(0.0f, 2.0f * deltaTime, 0.0f);
	}

	testProgressBar->SetProgress(max);
}

void TestScript::OnTriggerStay(Object* other) {
	cout << "Trigger Entered with object: " << other->name << endl;
}

void TestScript::Jump() {
	rb->AddForce(vec3(0.0f, 20.0f, 0.0f));
}

void TestScript::ReduceProgress(float val) {
	max -= val;
}

Component* TestScript::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	TestScript* testScript = obj->AddComponent<TestScript>();
	
	if (props.contains("testButton")) testScript->testButtonObj = spawnedObjects.at(props["testButton"]);
	if (props.contains("testProgressBar")) testScript->testProgressBarObj = spawnedObjects.at(props["testProgressBar"]);

	return testScript;
}

REGISTER_COMPONENT(TestScript);