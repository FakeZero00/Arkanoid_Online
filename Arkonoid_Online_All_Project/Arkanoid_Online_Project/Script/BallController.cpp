#include "BallController.h"

void BallController::Start()
{
	tr = gameObject->GetComponent<Transform>();
	inputManager = &gameObject->ctx.inputManager;

	gameManager = gameManagerObj->GetComponent<GameManager>();

	initialPosition = tr->position;
}

void BallController::Update(float deltaTime)
{
	if (gameManager->GetIsPlaying()) {
		if (isCatched) {
			if (inputManager->GetKeyPressed(GLFW_KEY_LEFT)) {
				if (canMoveLeft) {
					tr->Translate(-speed * deltaTime, 0.0f, 0.0f);
					velocity.x = -speed;
				}
			}
			else if (inputManager->GetKeyPressed(GLFW_KEY_RIGHT)) {
				if (canMoveRight) {
					tr->Translate(speed * deltaTime, 0.0f, 0.0f);
					velocity.x = speed;
				}
			}
			if (inputManager->GetKeyDown(GLFW_KEY_X)) {
				isCatched = false;
				velocity.y = speed;
			}
		}
		else {
			tr->Translate(velocity.x * deltaTime, velocity.y * deltaTime, 0.0f);
		}
	}
	else {
		isCatched = true;
		speed = 15.0f;
		velocity = vec3(speed, 0.0f, 0.0f);
		tr->SetLocalPosition(initialPosition);
	}

	if (tr->position.y < BousTf->position.y - 5.0f) {
		isCatched = true;
		speed = 15.0f;
		velocity = vec3(speed, 0.0f, 0.0f);
		tr->SetLocalPosition(BousTf->position.x, BousTf->position.y + 1.7f, 0.0f);
	}
}

void BallController::OnTriggerEnter(Object* other) {
	Transform* otherTr = other->GetComponent<Transform>();
	vec3 dir = otherTr->position - tr->position;
	speed += 1.0f; //충돌할 때마다 속도 증가
	speed = std::min(speed, 30.0f); //최대 속도 제한
	//cout << "Ball Speed: " << speed << endl;
	velocity = normalize(velocity) * speed;
	

	//충돌시 절대값으로 반사하는 것은 공과 2개 이상의 오브젝트가 거의 동시에 충돌했을 때 공이 튕기는 방향이 이상하게 나오는 문제를 해결하기 위함
	if (other->name == WallColLName) velocity.x = std::abs(velocity.x); 
	else if (other->name == WallColRName) velocity.x = -std::abs(velocity.x);
	else if (other->name == WallColTName) velocity.y = -std::abs(velocity.y); // 천장 -> 아래(-)로
	else if (other->name == BousName) {
		if (dir.x >= 0) velocity.x = -std::abs(velocity.x);
		else velocity.x = std::abs(velocity.x);
		velocity.y = -velocity.y;
	}
	//벽돌에 충돌했을 경우
	else {
		//공으로 부터 충돌한 오브젝트까지의 방향벡터의 x, y 중 큰 값에 따라 반사 방향을 결정
		if (std::abs(dir.x) >= std::abs(dir.y)) {
			if (dir.x >= 0.0) velocity.x = -std::abs(velocity.x);
			else velocity.x = std::abs(velocity.x);
		}
		else {
			if (dir.y >= 0.0) velocity.y = -std::abs(velocity.y);
			else velocity.y = std::abs(velocity.y);
		}
	}
}

Component* BallController::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects)
{
	BallController* ballController = obj->AddComponent<BallController>();

	if (props.contains("BousName")) {
		ballController->BousName = props["BousName"];
		ballController->BousTf = spawnedObjects.at(ballController->BousName)->GetComponent<Transform>();
	}
	if (props.contains("gameManagerObj")) ballController->gameManagerObj = spawnedObjects.at(props["gameManagerObj"]);
	if (props.contains("WallColLName")) ballController->WallColLName = props["WallColLName"];
	if (props.contains("WallColRName")) ballController->WallColRName = props["WallColRName"];
	if (props.contains("WallColTName")) ballController->WallColTName = props["WallColTName"];

	return ballController;
}

REGISTER_COMPONENT(BallController);