#include "NetworkManager.h"
#include "AllNetworkLib.h"
#include <iostream>

void NetworkManager::Start() {
	ctx = &gameObject->ctx;

	gameManager = gameManagerObj->GetComponent<GameManager>();
}

void NetworkManager::Update(float deltaTime) {
	deque<array<char, MAX_PACKET_SIZE>> recvBufferCopy;
	deque<int> bufSizeCopy;
	recvBufferCopy = deque<array<char, MAX_PACKET_SIZE>>(ctx->recvBuffer.begin(), ctx->recvBuffer.end());
	ctx->recvBuffer.clear();
	bufSizeCopy = deque<int>(ctx->bufSize.begin(), ctx->bufSize.end());
	ctx->bufSize.clear();
	
	while (!recvBufferCopy.empty()) {
		char buf[MAX_PACKET_SIZE];
		int n;

		std::copy(recvBufferCopy.front().begin(), recvBufferCopy.front().end(), buf);
		recvBufferCopy.pop_front();
		n = bufSizeCopy.front();
		bufSizeCopy.pop_front();

		uint16_t type = PeekType(buf);
		if (type == SC_GAME_START) {
			GameStartPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				ctx->udpStartRequested = true;
			}
			continue;
		}

		// 시간 동기화 처리
		if (type == SC_TIME_SYNC) {
			TimeSyncPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				gameManager->SetCurrentTime((int)pkt.remainSec);
			}
		}
	}
}

Component* NetworkManager::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	NetworkManager* script = obj->AddComponent<NetworkManager>();

	if (props.contains("gameManager")) script->gameManagerObj = spawnedObjects.at(props["gameManager"]);

	return script;
}

REGISTER_COMPONENT(NetworkManager);