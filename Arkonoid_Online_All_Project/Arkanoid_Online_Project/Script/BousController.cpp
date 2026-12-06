#include "BousController.h"
#include "Object.h"

void BousController::Start()
{
	tr = gameObject->GetComponent<Transform>();
	inputManager = &gameObject->ctx.inputManager;

	ballController = ball->GetComponent<BallController>();
	gameManager = gameManagerObj->GetComponent<GameManager>();

	initialPosition = tr->position;
}

void BousController::Update(float deltaTime)
{
	if (gameManager->GetIsPlaying()) {
		if (inputManager->GetKeyPressed(GLFW_KEY_LEFT)) {
			if (canMoveLeft) tr->Translate(-speed * deltaTime, 0.0f, 0.0f);
		}
		else if (inputManager->GetKeyPressed(GLFW_KEY_RIGHT)) {
			if (canMoveRight) tr->Translate(speed * deltaTime, 0.0f, 0.0f);
		}
	}
	else {
		speed = 15.0f;
		tr->SetLocalPosition(initialPosition);
	}
}

void BousController::OnTriggerEnter(Object* other)
{
	if (other->name == WallColLName) {
		//cout << "Left wall collision" << endl;
		canMoveLeft = false;
		ballController->canMoveLeft = false;
	}
	else if (other->name == WallColRName) {
		//cout << "Right wall collision" << endl;
		canMoveRight = false;
		ballController->canMoveRight = false;
	}
}

void BousController::OnTriggerExit(Object* other)
{
	if (other->name == WallColLName) {
		//cout << "Left wall Exit" << endl;
		canMoveLeft = true;
		ballController->canMoveLeft = true;
	}
	else if (other->name == WallColRName) {
		//cout << "Right wall Exit" << endl;
		canMoveRight = true;
		ballController->canMoveRight = true;
	}
}

Component* BousController::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects)
{
	BousController* bousController = obj->AddComponent<BousController>();

	if (props.contains("ball")) bousController->ball = spawnedObjects.at(props["ball"]);
	if (props.contains("gameManagerObj")) bousController->gameManagerObj = spawnedObjects.at(props["gameManagerObj"]);
	if (props.contains("WallColLName")) bousController->WallColLName = props["WallColLName"];
	if (props.contains("WallColRName")) bousController->WallColRName = props["WallColRName"];

	return bousController;
}

REGISTER_COMPONENT(BousController);