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

Session* RoomManager::CreateSession() {
	EnterCriticalSection(&csSessionIDCounter);
	int newSessionId = sessionIDCounter++;
	LeaveCriticalSection(&csSessionIDCounter);
	Session* newSession = new Session(newSessionId);
	return newSession;
}