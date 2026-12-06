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

	Object* player1ScoreObj;
	UIText* player1ScoreText;
	Object* player2ScoreObj;
	UIText* player2ScoreText;

	Object* buttonUIObj;
	UIButton* buttonUI;
	UIText* buttonUIText;

	int currentTime = 60;
	int remainTime = 3;

	bool player1isValid = false;
	bool player2isValid = false;

	string player1Name = "Not Connected";
	string player2Name = "Not Connected";

	int player1Score = 0;
	int player2Score = 0;

	bool buttonisValid = false;

	bool isPlaying = false;

	int maxScoreDigit = 6; // 점수 표시 자리수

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
	void SetPlayer1Score(int score);
	int GetPlayer1Score();
	void SetPlayer2Score(int score);
	int GetPlayer2Score();
	void SetIsPlaying(bool playing);
	bool GetIsPlaying();
	UIButton* GetButtonComp();

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};

