#pragma once

#include <cstdint>

bool StartUdpRelay(); // Winsock must be initialized by the server.
void StopUdpRelay();
void ResetUdpPlayers(std::uint8_t roomId);
