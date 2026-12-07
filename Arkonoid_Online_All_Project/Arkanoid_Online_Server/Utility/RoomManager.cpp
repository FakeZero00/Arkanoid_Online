#include "RoomManager.h"

RoomManager::RoomManager() {
	InitializeCriticalSection(&csRoomIdCounter);
	InitializeCriticalSection(&csSessionIDCounter);
}

RoomManager::~RoomManager() {
	DeleteCriticalSection(&csRoomIdCounter);
	DeleteCriticalSection(&csSessionIDCounter);
}

Room* RoomManager::CreateRoom(Session* hostSession) {
	EnterCriticalSection(&csRoomIdCounter);
	int newRoomId = roomIdCounter++;
	LeaveCriticalSection(&csRoomIdCounter);
	Room* newRoom = new Room(hostSession, newRoomId);
	return newRoom;
}

bool RoomManager::DeleteRoom(Room* room) {
	if (room == nullptr) return false;
	// 세션-방 매핑 제거
	for (auto it = session2rooms.begin(); it != session2rooms.end(); ) {
		if (it->second == room) {
			it = session2rooms.erase(it);
		}
		else {
			++it;
		}
	}
	// 방 ID-방 매핑 제거
	auto idIt = id2rooms.find(room->GetId());
	if (idIt != id2rooms.end()) {
		id2rooms.erase(idIt);
	}
	delete room;
	return true;
}

CRITICAL_SECTION* RoomManager::GetRoomIdCounterCS() {
	return &csRoomIdCounter;
}

int RoomManager::GetRoomCount() {
	EnterCriticalSection(&csRoomIdCounter);
	int count = static_cast<int>(id2rooms.size());
	LeaveCriticalSection(&csRoomIdCounter);
	return count;
}

Session* RoomManager::CreateSession() {
	EnterCriticalSection(&csSessionIDCounter);
	int newSessionId = sessionIDCounter++;
	LeaveCriticalSection(&csSessionIDCounter);
	Session* newSession = new Session(newSessionId);
	return newSession;
}