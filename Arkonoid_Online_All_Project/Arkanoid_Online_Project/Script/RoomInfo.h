#pragma once
#include <string>
struct RoomInfo {
	bool isHost;

	uint8_t roomId;
	std::string roomName;
	std::string hostName;
	std::string guestName;
	bool guestReady;
};