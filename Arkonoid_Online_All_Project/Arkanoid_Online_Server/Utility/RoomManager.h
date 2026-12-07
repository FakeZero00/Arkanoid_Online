#pragma once
#include "Room.h"
#include "Session.h"
#include <map>

class RoomManager {
private:
	int roomIdCounter = 0;
	int sessionIDCounter = 0;
	CRITICAL_SECTION csRoomIdCounter; // roomIdCounter를 보호하는 전역 크리티컬 섹션
	CRITICAL_SECTION csSessionIDCounter; // sessionIDCounter를 보호하는 전역 크리티컬 섹션

public:
	std::map<char*, Session*> ip2session;
	std::map<Session*, Room*> session2rooms;
	std::map<char*, Room*> name2rooms;
	std::map<uint8_t, Room*> id2rooms;

	Room* CreateRoom(Session* hostSession);
	bool DeleteRoom(Room* room);
	Session* CreateSession();

	int GetRoomCount();
	CRITICAL_SECTION* GetRoomIdCounterCS();

	RoomManager();
	~RoomManager();
};