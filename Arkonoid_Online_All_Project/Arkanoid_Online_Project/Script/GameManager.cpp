#include "GameManager.h"
#include "AllNetworkLib.h"
#include "NetworkManager.h"
#include <iomanip>
#include <sstream>

extern SOCKET sock;

void GameManager::Start() {

	timerText = timerObj->GetComponent<UIText>();
	startTimerText = startTimerObj->GetComponent<UIText>();

	player1NameText = player1NameObj->GetComponent<UIText>();
	player2NameText = player2NameObj->GetComponent<UIText>();
	player1ScoreText = player1ScoreObj->GetComponent<UIText>();
	player2ScoreText = player2ScoreObj->GetComponent<UIText>();

	buttonUI = buttonUIObj->GetComponent<UIButton>();
	buttonUIText = buttonUIObj->GetComponent<UIText>();
}

void GameManager::Update(float deltaTime) {
	timerText->SetText(to_string(currentTime));

	if (NetworkManager::IsPlaying()) {
		remainTime = NetworkManager::GetRemainStartTimeMs() / 1000;
		string startTimerStr;
		if (remainTime > 0) startTimerStr = to_string(remainTime);
		else {
			SetIsPlaying(true);
			startTimerStr = "";
		}
		startTimerText->SetText(startTimerStr);
	}
	else startTimerText->SetText("");

	player1NameText->SetText(player1Name);
	player2NameText->SetText(player2Name);

	playerRootObj->SetisValid(player1isValid);
	oponentRootObj->SetisValid(player2isValid);

	std::ostringstream oss;
	oss.imbue(std::locale::classic()); // 천 단위 쉼표 비활성화
	oss << std::setw(maxScoreDigit) << std::setfill('0') << player1Score;
	player1ScoreText->SetText(oss.str());

	oss.str("");
	oss.clear();
	oss << std::setw(maxScoreDigit) << std::setfill('0') << player2Score;
	player2ScoreText->SetText(oss.str());

	buttonUIObj->SetisValid(buttonisValid);
}

UIButton* GameManager::GetButtonComp() {
	return buttonUI;
}

void GameManager::SetCurrentTime(int time) {
	currentTime = time;
}

void GameManager::SetPlayer1Name(const char* name) {
	player1Name = name;
}

void GameManager::SetPlayer2Name(const char* name) {
	player2Name = name;
}

void GameManager::SetPlayer1Valid(bool valid) {
	player1isValid = valid;
}

void GameManager::SetPlayer2Valid(bool valid) {
	player2isValid = valid;
}

void GameManager::SetButtonValid(bool valid) {
	buttonisValid = valid;
}

void GameManager::SetButtonText(const string text) {
	buttonUIText->SetText(text);
}

void GameManager::SetPlayer1Score(int score) {
	player1Score = score;
}

int GameManager::GetPlayer1Score() {
	return player1Score;
}

void GameManager::SetPlayer2Score(int score) {
	player2Score = score;
}

int GameManager::GetPlayer2Score() {
	return player2Score;
}

void GameManager::SetIsPlaying(bool playing) {
	isPlaying = playing;
}

bool GameManager::GetIsPlaying() {
	return isPlaying;
}

Component* GameManager::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	GameManager* script = obj->AddComponent<GameManager>();
	
	if (props.contains("timerObj")) script->timerObj = spawnedObjects.at(props["timerObj"]);
	if (props.contains("startTimerObj")) script->startTimerObj = spawnedObjects.at(props["startTimerObj"]);
	if (props.contains("playerRootObj")) script->playerRootObj = spawnedObjects.at(props["playerRootObj"]);
	if (props.contains("oponentRootObj")) script->oponentRootObj = spawnedObjects.at(props["oponentRootObj"]);
	if (props.contains("player1NameObj")) script->player1NameObj = spawnedObjects.at(props["player1NameObj"]);
	if (props.contains("player2NameObj")) script->player2NameObj = spawnedObjects.at(props["player2NameObj"]);
	if (props.contains("player1ScoreObj")) script->player1ScoreObj = spawnedObjects.at(props["player1ScoreObj"]);
	if (props.contains("player2ScoreObj")) script->player2ScoreObj = spawnedObjects.at(props["player2ScoreObj"]);
	if (props.contains("buttonUIObj")) script->buttonUIObj = spawnedObjects.at(props["buttonUIObj"]);

	return script;
}

REGISTER_COMPONENT(GameManager);