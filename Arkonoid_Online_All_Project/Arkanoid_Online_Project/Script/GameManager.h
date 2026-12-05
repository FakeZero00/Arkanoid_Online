#pragma once
#include "Component.h"
#include "../AllComponent.h"
#include "Object.h"

class GameManager : public Component {
private:
	Object* timerObj;
	UIText* timerText;

	Object* startTimerObj;
	UIText* startTimerText;

	Object* playerRootObj;
	Object* oponentRootObj;

	Object* player1NameObj;
	UIText* player1NameText;
	Object* player2NameObj;
	UIText* player2NameText;

	Object* buttonUIObj;
	UIButton* buttonUI;
	UIText* buttonUIText;

	int currentTime = 60;
	int remainTime = 3;

	bool player1isValid = false;
	bool player2isValid = false;

	string player1Name = "Not Connected";
	string player2Name = "Not Connected";

	bool buttonisValid = false;

public:
	void Start() override;
	void Update(float deltaTime) override;

	void SetCurrentTime(int time);
	void SetPlayer1Name(const char* name);
	void SetPlayer2Name(const char* name);
	void SetPlayer1Valid(bool valid);
	void SetPlayer2Valid(bool valid);
	void SetButtonValid(bool valid);
	void SetButtonText(const string text);
	UIButton* GetButtonComp();

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};

