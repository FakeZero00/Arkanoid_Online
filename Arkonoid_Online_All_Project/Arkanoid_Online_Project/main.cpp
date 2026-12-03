#include "AllNetworkLib.h"
#include "Common.h"
#include "resource.h"
#include "Utility/UdpClient.h"
#include <chrono>
#include <tchar.h>
#include <locale>
#include <cstring>
#include <unordered_map>
#include <array>
//#include "GameNet.h"
using namespace std;

#define SERVERIP	"127.0.0.1"
#define SERVERPORT	9090

/////////////�� ����Ʈ/////////////
#include "Default_Scene.h"
///////////////////////////////////

void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
void CursorPosCallback(GLFWwindow* window, double xpos, double ypos);
void InputProcess(GLFWwindow* window);
void DrawScene(GLFWwindow* window);
Object* Instantiate(AppContext& ctx, string name);
Object* FindObject(AppContext& ctx, string name);

map<string, GLuint> vertexShaders;
map<string, GLuint> fragmentShaders;
map<string, GLuint> shaders;

//��ũ�� ������ ����
ScreenSize screenSize{ 1600, 900 };

//Mesh, Material ��ü ĳ��
map<string, Mesh*> meshChache;
map<string, Material*> materialChache;
map<string, Texture*> textureChache;
map<string, Font*> fontChache;

////////////////////////////////////////
//������ ���̾�α� ���� ����, �Լ�

// ��ȭ���� ���ν���
INT_PTR CALLBACK DlgProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK RoomCreateDlgProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK RoomDlgProc(HWND, UINT, WPARAM, LPARAM);

////////////////////////////////////////
//��Ʈ��ũ ����
//������ ���߿� ���� �ʿ�
CRITICAL_SECTION csRoomIdCounter; // roomIdCounter�� ��ȣ�ϴ� ���� ũ��Ƽ�� ����
int roomIdCounter = 0;

SOCKET sock;
CRITICAL_SECTION csRecv;		// ctx.recvBuffer �� bufSize �Ӱ迵�� (���� �����尡 �ְ� NetworkManager�� ����)
HANDLE hRecvThread;
INT_PTR dlgWindow;
HWND hdlgWindow;
HWND hdlgRoomWindow;

vector<uint8_t> roomIdList;		// �������� ���� �� ID ���
unordered_map<uint8_t, string> id2rooms;	// �� ID �� �� �̸� (�������� ���� �� ����� ����)

struct RoomInfo {
	bool isHost;

	uint8_t roomId;
	string roomName;
	string hostName;
	string guestName;
	bool guestReady;
};

RoomInfo currentRoomInfo; // ���� ���� ���� �� ����

///////////////////////////////////////

DWORD WINAPI RunReceiveRoomTCPThread(LPVOID lpParam) {
	AppContext* ctx = (AppContext*)lpParam;

	char buf[MAX_PACKET_SIZE];
	int n;

	while ((n = RecvPacket(sock, buf, sizeof(buf))) > 0) {
		uint16_t type = PeekType(buf);

		if (type == SC_ROOM_LIST) {
			SendDlgItemMessageA(hdlgWindow, IDC_LIST2, LB_RESETCONTENT, 0, 0);
			roomIdList.clear();
			id2rooms.clear();

			RoomListPacket pkt;
			if (ReadTyped(buf, n, pkt)) {
				for (int i = 0; i < pkt.roomCount; ++i) {
					id2rooms[pkt.roomID[i]] = string(pkt.roomName[i]);
				}
				for (auto pair : id2rooms) {
					cout << "�� ID: " << (int)pair.first << ", �� �̸�: " << pair.second << endl;
					roomIdList.push_back(pair.first);
					SendDlgItemMessageA(hdlgWindow, IDC_LIST2, LB_ADDSTRING, 0, (LPARAM)pair.second.c_str());
				}
				cout << "�� ����� �޾ҽ��ϴ�." << endl;
			}
		}

		else if (type == SC_CONNECTED_ROOM_INFO) {
			ConnectedRoomInfo pkt;
			if (ReadTyped(buf, n, pkt)) {
				currentRoomInfo.roomId = pkt.roomId;
				currentRoomInfo.hostName = string(pkt.hostName);
				currentRoomInfo.guestName = string(pkt.guestName);
				currentRoomInfo.guestReady = pkt.guestReady;
				cout << "�������� �� ����: �� ID=" << (int)currentRoomInfo.roomId
					<< ", ȣ��Ʈ �̸�=" << currentRoomInfo.hostName
					<< ", �Խ�Ʈ �̸�=" << currentRoomInfo.guestName
					<< ", �Խ�Ʈ �غ� ����=" << (currentRoomInfo.guestReady ? "Ready" : "Not Ready") << endl;
				SetDlgItemTextA(hdlgRoomWindow, IDC_PLAYER1_NAME, currentRoomInfo.hostName.c_str());
				SetDlgItemTextA(hdlgRoomWindow, IDC_PLAYER2_NAME, currentRoomInfo.guestName.c_str());
				SetDlgItemTextA(hdlgRoomWindow, IDC_PLAYER2_READY, currentRoomInfo.guestReady ? "Ready" : "Not Ready");
			}
		}

		else {
			array<char, MAX_PACKET_SIZE> arrayBuf;
			std::copy(std::begin(buf), std::end(buf), arrayBuf.begin());
			EnterCriticalSection(&csRecv);	// ���� ������(NetworkManager)�� ���ÿ� ���� �� �����Ƿ� �Ӱ迵��
			ctx->recvBuffer.push_back(arrayBuf);
			ctx->bufSize.push_back(n);
			LeaveCriticalSection(&csRecv);
		}
	}

	return 0;
}

DWORD WINAPI RunDialogThread(LPVOID lpParam) {
	// ���� ���α׷��� �ν��Ͻ� �ڵ��� �����ɴϴ�.
	HINSTANCE hInstance = GetModuleHandle(NULL);

	//���� �ʱ�ȭ
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		err_quit("WSAStartup()");
		return 1;
	}

	int retval;

	// ���� ����
	sock = socket(AF_INET, SOCK_STREAM, 0);
	if (sock == INVALID_SOCKET) err_quit("socket()");

	// connect()
	cout << "������ ���� ��..." << endl;
	struct sockaddr_in serveraddr;
	memset(&serveraddr, 0, sizeof(serveraddr));
	serveraddr.sin_family = AF_INET;
	serveraddr.sin_addr.s_addr = inet_addr(SERVERIP);
	serveraddr.sin_port = htons(SERVERPORT);
	retval = connect(sock, (struct sockaddr*)&serveraddr, sizeof(serveraddr));
	if (retval == SOCKET_ERROR) err_quit("connect()");
	cout << "������ ���� �Ϸ�." << endl;


	// ��ȭ���� ����
	hRecvThread = CreateThread(NULL, 0, RunReceiveRoomTCPThread, lpParam, 0, NULL);
	dlgWindow = DialogBox(hInstance, MAKEINTRESOURCE(IDD_DIALOG1), NULL, DlgProc);
	return 0;
}

DWORD WINAPI RunRoomCreateDialogThread(LPVOID lpParam) {
	// 1. ���� ���α׷��� �ν��Ͻ� �ڵ��� �����ɴϴ�.
	HINSTANCE hInstance = GetModuleHandle(NULL);

	// 2. ��ȭ���� ����
	DialogBox(hInstance, MAKEINTRESOURCE(IDD_DIALOG2), NULL, RoomCreateDlgProc);
	return 0;
}

DWORD WINAPI RunRoomDialogThread(LPVOID lpParam) {
	// 1. ���� ���α׷��� �ν��Ͻ� �ڵ��� �����ɴϴ�.
	HINSTANCE hInstance = GetModuleHandle(NULL);

	// 2. ��ȭ���� ����
	INT_PTR ret = DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG3), NULL, RoomDlgProc, reinterpret_cast<LPARAM>(lpParam));
	// ���̾�α� ���� ��ü�� ������ ��� �޸� ���� ����
	if (ret == -1 && lpParam != nullptr) {
		delete reinterpret_cast<std::string*>(lpParam);
	}
	return 0;
}

int main() {
	std::locale::global(std::locale(""));
	std::wcout.imbue(std::locale());

	//GLFW �ʱ�ȭ
	if (!glfwInit()) {
		cerr << "GLFW �ʱ�ȭ ����" << endl;
		return -1;
	}

	//OpenGL ���� ����
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	//������ ����
	GLFWwindow* window = glfwCreateWindow(screenSize.width, screenSize.height, "OpenGL Window", nullptr, nullptr);
	if (!window) {
		cerr << "������ ���� ����" << endl;
		glfwTerminate();
		return -1;
	}

	//���ؽ�Ʈ ����
	glfwMakeContextCurrent(window);

	//GLEW �ʱ�ȭ
	glewExperimental = GL_TRUE;	//�ֽ� ��� ���
	if (glewInit() != GLEW_OK) {
		cerr << "GLEW �ʱ�ȭ ����" << endl;
		glfwTerminate();
		return -1;
	}

	//���� ���� Ȱ��ȭ(Z-Buffer)
	glEnable(GL_DEPTH_TEST);

	//Back Face Culling Ȱ��ȭ
	glEnable(GL_CULL_FACE);
	//glCullFace(GL_BACK);
	//glFrontFace(GL_CW);

	//////////////////////���̴� �ʱ�ȭ/////////////////////

	make_vertexShaders(vertexShaders, "Debug_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "Debug_fragment.glsl");
	make_shaderProgram("Debug", shaders, vertexShaders["Debug_vertex.glsl"], fragmentShaders["Debug_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "Spline_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "Spline_fragment.glsl");
	make_shaderProgram("Spline", shaders, vertexShaders["Spline_vertex.glsl"], fragmentShaders["Spline_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "Standard_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "Standard_fragment.glsl");
	make_shaderProgram("Standard", shaders, vertexShaders["Standard_vertex.glsl"], fragmentShaders["Standard_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "LocalPosColor_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "LocalPosColor_fragment.glsl");
	make_shaderProgram("LocalPosColor", shaders, vertexShaders["LocalPosColor_vertex.glsl"], fragmentShaders["LocalPosColor_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "UI_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "UI_fragment.glsl");
	make_shaderProgram("UI", shaders, vertexShaders["UI_vertex.glsl"], fragmentShaders["UI_fragment.glsl"]);

	//////////////////Mesh, Texture, Material, Font ĳ�� �ʱ�ȭ//////////////////

	//Mesh ������
	meshChache["Cube"] = new Mesh("Default_Cube.obj");
	meshChache["Pyramid"] = new Mesh("Default_Pyramid.obj");
	meshChache["Sphere"] = new Mesh("Default_Sphere.obj");
	meshChache["Torus"] = new Mesh("Default_Torus.obj");
	meshChache["SpotLight"] = new Mesh("Default_SpotLight.obj");
	meshChache["Block"] = new Mesh("Block.obj");
	meshChache["Wall"] = new Mesh("Wall.obj");
	meshChache["AI_Door"] = new Mesh("AI_Door.obj");
	meshChache["Bous"] = new Mesh("Bous.obj");
	meshChache["Ball"] = new Mesh("Ball.obj");

	//Texture ������

	//Material ������
	Material* white = new Material(shaders["Standard"]);
	white->SetVec4("tColor", vec4(1.0f, 1.0f, 1.0f, 1.0f));
	Material* orange = new Material(shaders["Standard"]);
	orange->SetVec4("tColor", vec4(1.0f, 0.5f, 0.0f, 1.0f));
	Material* cyan = new Material(shaders["Standard"]);
	cyan->SetVec4("tColor", vec4(0.0f, 1.0f, 1.0f, 1.0f));
	Material* green = new Material(shaders["Standard"]);
	green->SetVec4("tColor", vec4(0.0f, 1.0f, 0.0f, 1.0f));
	Material* red = new Material(shaders["Standard"]);
	red->SetVec4("tColor", vec4(1.0f, 0.0f, 0.0f, 1.0f));
	Material* blue = new Material(shaders["Standard"]);
	blue->SetVec4("tColor", vec4(0.0f, 0.0f, 1.0f, 1.0f));
	Material* magenta = new Material(shaders["Standard"]);
	magenta->SetVec4("tColor", vec4(1.0f, 0.0f, 1.0f, 1.0f));
	Material* yellow = new Material(shaders["Standard"]);
	yellow->SetVec4("tColor", vec4(1.0f, 1.0f, 0.0f, 1.0f));
	Material* silver = new Material(shaders["Standard"]);
	silver->SetVec4("tColor", vec4(0.6f, 0.6f, 0.6f, 1.0f));
	Material* gold = new Material(shaders["Standard"]);
	gold->SetVec4("tColor", vec4(0.72f, 0.68f, 0.0f, 1.0f));
	Material* gray = new Material(shaders["Standard"]);
	gray->SetVec4("tColor", vec4(0.72f, 0.72f, 0.72f, 1.0f));

	materialChache["LocalPosColor"] = new Material(shaders["LocalPosColor"]);
	materialChache["White"] = white;
	materialChache["Orange"] = orange;
	materialChache["Cyan"] = cyan;
	materialChache["Green"] = green;
	materialChache["Red"] = red;
	materialChache["Blue"] = blue;
	materialChache["Magenta"] = magenta;
	materialChache["Yellow"] = yellow;
	materialChache["Silver"] = silver;
	materialChache["Gold"] = gold;
	materialChache["Gray"] = gray;

	//Font ������(��Ʈ �⺻ ũ��� 48.0f�� ����)
	fontChache["PixeloidSans"] = new Font("pixeloid/PixeloidSans-Bold.ttf", 48.0f);

	//////////////////����� ���� �ʱ�ȭ////////////////////

	//�ܺ� �Է� �ݹ� �Լ� ����
	glfwSetKeyCallback(window, KeyCallback);
	glfwSetMouseButtonCallback(window, MouseButtonCallback);
	glfwSetCursorPosCallback(window, CursorPosCallback);

	//������ ũ�� ���� �� screenSize�� ����ȭ�� �ִ� �ݹ�
	glfwSetFramebufferSizeCallback(window, [](GLFWwindow* window, int width, int height) {
		screenSize.width = width;
		screenSize.height = height;
		});

	//���ؽ�Ʈ ���� ����, ������ ��ü�� ����
	AppContext ctx;
	glfwSetWindowUserPointer(window, &ctx);
	ctx.bgColor = { 0.2f, 0.2f, 0.2f, 1.0f }; //���� ����

	ColliderManager colliderManager(ctx);

	//�ð� �ʱ�ȭ
	ctx.time = glfwGetTime();


	//���� ���� �Ӱ迵�� (���� �����尡 ���۵Ǳ� ���� �ʱ�ȭ)
	InitializeCriticalSection(&csRecv);


	// ������ ������Ʈ���� Player_Root
	Transform* pBousRoot = nullptr;

	/////////////////////////�� �ε�/////////////////////////
	//���̾�α� ������
	HANDLE hThread = CreateThread(NULL, 0, RunDialogThread, &ctx, 0, NULL);
	if (hThread) CloseHandle(hThread);

	/////////////////////////�� �ε�/////////////////////////


	Default_Scene defaultScene{screenSize};
	defaultScene.LoadScene(ctx);

	Object* oBous = nullptr;
	Object* oBall = nullptr;
	bool udpStarted = false;
	auto nextUdpSend = std::chrono::steady_clock::now();


	////////////////////////���� ����////////////////////////

	while (!glfwWindowShouldClose(window)) {
		//�ð� ���
		double currentTime = glfwGetTime();
		ctx.deltaTime = currentTime - ctx.time;
		ctx.deltaTime = std::min(ctx.deltaTime, 0.05); //��ŸŸ�� ����(�ʹ� ū �� ����)
		ctx.time = currentTime;

		//�Է� ó��
		ctx.inputManager.Update();
		InputProcess(window);

		//�̺�Ʈ ó��
		glfwPollEvents();

		//Start ó��
		for (auto& obj : ctx.Hierarchy) {
			if (obj.get() == oBous || obj.get() == oBall) continue;
			if (obj->isValid && !obj->isStarted) {
				obj->isStarted = true;
				obj->Start();
			}
		}

		//Update ó��
		for (auto& obj : ctx.Hierarchy) {
			if (obj.get() == oBous || obj.get() == oBall) continue;
			if (obj->isValid) obj->Update(ctx.deltaTime);
		}

		//�浹 ����
		colliderManager.Update();


		// UDP ���� ó��
		if (ctx.udpStartRequested) {
			ctx.udpStartRequested = false;
			if (!udpStarted) {
				Object* pBous = defaultScene.FindObject(ctx, "pBous");
				Object* pBall = defaultScene.FindObject(ctx, "pBall");
				Object* opponentBous = defaultScene.FindObject(ctx, "oBous");
				Object* opponentBall = defaultScene.FindObject(ctx, "oBall");

				if (pBous && pBall && opponentBous && opponentBall) {
					Transform* bousTransform = pBous->GetComponent<Transform>();
					const auto& initialBous = bousTransform->position;
					udpStarted = StartUdpClient(SERVERIP,
						{ 0, pBous->id, initialBous.x, initialBous.y }, pBall->id,
						opponentBous->GetComponent<Transform>(), opponentBall->GetComponent<Transform>());

					if (udpStarted) {
						oBous = opponentBous;
						oBall = opponentBall;
						pBousRoot = bousTransform;
						while (pBousRoot->parent) {
							pBousRoot = pBousRoot->parent;
						}
					} else {
						cerr << "Failed to start UDP client." << endl;
					}
				} else {
					cerr << "UDP requires pBous, pBall, oBous, and oBall." << endl;
				}
			}
		}

		if (udpStarted) {
			const auto now = std::chrono::steady_clock::now();
			if (now >= nextUdpSend) {
				for (Transform* child : pBousRoot->children) {
					if (child->gameObject && child->gameObject->isValid) {
						const auto& childPos = child->position;
						QueueUdpPosition(child->gameObject->id, childPos.x, childPos.y);
					}
				}
				nextUdpSend = now + UdpSendInterval;
			}
		}

		//�߰��� ������Ʈ�� �ִٸ� Hierarchy�� �߰�
		if (!ctx.pendingHierarchy.empty()) {
			for (auto& newObj : ctx.pendingHierarchy) {
				ctx.Hierarchy.push_back(move(newObj));
			}
			ctx.pendingHierarchy.clear();
		}

		//�߰��� �浹 ���� �ݸ����� �ִٸ� CollisionObjects�� �߰�
		if (!ctx.pendingCollisionObjects.empty()) {
			for (auto& newCol : ctx.pendingCollisionObjects) {
				ctx.CollisionObjects.push_back(newCol);
			}
			ctx.pendingCollisionObjects.clear();
		}

		//�߰��� ī�޶� �ִٸ� cameras�� �߰�
		if (!ctx.pendingCameras.empty()) {
			for (auto& newCam : ctx.pendingCameras) {
				ctx.cameras.push_back(newCam);
			}
			ctx.pendingCameras.clear();
		}

		//�߰��� UI ������Ʈ�� �ִٸ� uiComponents�� �߰�
		if (!ctx.pendingUIComponents.empty()) {
			for (auto& newUI : ctx.pendingUIComponents) {
				ctx.uiComponents.push_back(newUI);
			}
			ctx.pendingUIComponents.clear();
		}

		//������ ������Ʈ�� �ִٸ� Hierarchy���� ����
		if (!ctx.pendingDestroyObjects.empty()) {
			for (auto& targetObj : ctx.pendingDestroyObjects) {
				//CollisionObjects������ ����
				auto& collist = ctx.CollisionObjects;
				collist.erase(remove_if(collist.begin(), collist.end(),
					[targetObj](Collider* col) {
						return col->gameObject == targetObj;
					}),
					collist.end());

				//cameras������ ����
				auto& camlist = ctx.cameras;
				camlist.erase(remove_if(camlist.begin(), camlist.end(),
					[targetObj](Camera* cam) {
						return cam->gameObject == targetObj;
					}),
					camlist.end());

				//UIComponents������ ����
				auto& uilist = ctx.uiComponents;
				uilist.erase(remove_if(uilist.begin(), uilist.end(),
					[targetObj](UIComponent* ui) {
						return ui->gameObject == targetObj;
					}),
					uilist.end());

				//�θ� �ڽ� ���� ����
				Transform* targetTr = targetObj->GetComponent<Transform>();
				if (targetTr && targetTr->parent != nullptr) {
					auto& siblings = targetTr->parent->children;
					siblings.erase(remove(siblings.begin(), siblings.end(), targetTr), siblings.end());
				}

				//Hierarchy���� ����
				auto& hierarchy = ctx.Hierarchy;
				hierarchy.erase(remove_if(hierarchy.begin(), hierarchy.end(),
					[targetObj](const unique_ptr<Object>& obj) { return obj.get() == targetObj; }),
					hierarchy.end());
			}
			ctx.pendingDestroyObjects.clear();
		}

		//ȭ�� ������
		{
			std::lock_guard<std::mutex> lock(positionMutex);
			DrawScene(window);
		}
	}

	/////////////////////////���� ����/////////////////////////
	//���ҽ� ����
	if (udpStarted) StopUdpClient();
	glfwDestroyWindow(window);
	glfwTerminate();
	DeleteCriticalSection(&csRecv);
	return 0;
}

// ��ȭ���� ���ν���
INT_PTR CALLBACK DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
		hdlgWindow = hDlg; // ��ȭ���� �ڵ��� ���� ������ ����
		return TRUE;
	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		// "���ΰ�ħ" ��ư Ŭ��
		case IDC_BUTTON1:
			// ���ΰ�ħ ��û
			SendRefreshRequest(sock);
			return TRUE;

		// "�� ����" ��ư Ŭ��
		case IDC_BUTTON2:
		{
			int selIndex = SendDlgItemMessageA(hDlg, IDC_LIST2, LB_GETCURSEL, 0, 0);
			if (selIndex != LB_ERR && selIndex < (int)roomIdList.size()) {
				char joinerName[32];
				GetDlgItemTextA(hDlg, IDC_EDIT1, joinerName, sizeof(joinerName));
				joinerName[sizeof(joinerName) - 1] = '\0'; // �����ϰ� null-terminate

				uint8_t selectedRoomId = roomIdList[selIndex];
				cout << "���õ� �� ID: " << (int)selectedRoomId << endl;
				// �� ���� ��û
				SendJoinRoomRequest(sock, joinerName, selectedRoomId);

				// �� ���� �� �� ���� ���̾�α� ����
				HANDLE hThread = CreateThread(NULL, 0, RunRoomDialogThread, (LPVOID)false, 0, NULL);
				if (hThread) CloseHandle(hThread);
				return TRUE;
			}
			else {
				cout << "���õ� ���� �����ϴ�." << endl;
			}
			return TRUE;
		}

		// "�� �����" ��ư Ŭ��
		case IDC_BUTTON4:
			HANDLE hThread = CreateThread(NULL, 0, RunRoomCreateDialogThread, NULL, 0, NULL);
			return TRUE;
		}
		return FALSE;
	case WM_CLOSE:
		EndDialog(hDlg, 0);
		return TRUE;
	}
	return FALSE;
}

INT_PTR CALLBACK RoomCreateDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
		return TRUE;
	case WM_COMMAND:
		switch (LOWORD(wParam)) {
			// �� ���� ��ư
			case(IDC_BUTTON1):
			{
				// �� �̸��� ��й�ȣ ��������
				char roomName[256];
				char playerName[256];
				GetDlgItemTextA(hDlg, IDC_EDIT1, roomName, sizeof(roomName));
				GetDlgItemTextA(hDlg, IDC_EDIT2, playerName, sizeof(playerName));
				// �� ���� ���� �߰� (��: ������ �� ���� ��û)
				std::cout << "�� ���� ��û: �̸�=" << roomName << ", �÷��̾� �̸�=" << playerName << std::endl;
				SendRoomInfo(sock, roomName, playerName);
				// ��ȭ���� �ݱ�
				EndDialog(hDlg, 0);

				std::string* pPlayerName = new std::string(playerName);
				// �� ���� �� �� ���� ���̾�α� ����
				HANDLE hThread = CreateThread(NULL, 0, RunRoomDialogThread, (LPVOID)true, 0, NULL);
				if (hThread) CloseHandle(hThread);
				return TRUE;
			}

			case(IDC_BUTTON2): // ��� ��ư
				EndDialog(hDlg, 0);
				return TRUE;
		}
		return FALSE;
	case WM_CLOSE:
		EndDialog(hDlg, 0);
		return TRUE;
	}
	return FALSE;
}

INT_PTR CALLBACK RoomDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
	{
		hdlgRoomWindow = hDlg; // ��ȭ���� �ڵ��� ���� ������ ����

		bool isHost = (bool)lParam;
		currentRoomInfo.isHost = isHost;
		SendConnectedRoomInfoRequest(sock);
		if(isHost) SetDlgItemText(hDlg, IDOK, L"���� ����");
		else SetDlgItemText(hDlg, IDOK, L"�غ�");
		return TRUE;
	}	
	case WM_COMMAND:
		switch (LOWORD(wParam)) {

			case IDOK:
				if (currentRoomInfo.isHost) {
					// ȣ��Ʈ�� ��� ���� ���� ��û
					SendGameStartRequest(sock);
					cout << "���� ���� ��û ����" << endl;
				}
				else {
					// �Խ�Ʈ�� ��� �غ� ���� ���
				}
			return TRUE;

			//������ ��ư
			case IDCANCEL:
				cout << "�� ������ ��ư Ŭ��" << endl;
				EndDialog(hDlg, 0);
				return TRUE;
			default:
				cout << "�ٸ� ID ���ŵ�: " << LOWORD(wParam) << endl;
				break;
		}
		return FALSE;
	case WM_CLOSE:
		EndDialog(hDlg, 0);
		return TRUE;
	}
	return FALSE;
}

void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));
	if (!ctx) return;
	
	if (action == GLFW_PRESS) ctx->inputManager.SetKey(key, true);
	else if (action == GLFW_RELEASE) ctx->inputManager.SetKey(key, false);
}

void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));
	if (!ctx) return;

	if (action == GLFW_PRESS) ctx->inputManager.SetKey(button, true);
	else if (action == GLFW_RELEASE) ctx->inputManager.SetKey(button, false);
}

void CursorPosCallback(GLFWwindow* window, double xpos, double ypos)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));
	if (!ctx) return;

	//���콺 ��ǥ�� OpenGL ��ǥ��� ��ȯ
	int width, height;
	glfwGetWindowSize(window, &width, &height);

	float glX = (xpos / width) * 2.0f - 1.0f;
	float glY = 1.0f - (ypos / height) * 2.0f; //Y�� ����
	ctx->inputManager.SetMousePosition(glX, glY);
}

void InputProcess(GLFWwindow* window)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));

	if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
		glfwSetWindowShouldClose(window, GL_TRUE);
	}
	/*else if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) {
		glfwSetWindowShouldClose(window, GL_TRUE);
	}*/
}

void DrawScene(GLFWwindow* window)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));

	//���� �ʱ�ȭ
	/*glClearColor(ctx->bgColor.r, ctx->bgColor.g, ctx->bgColor.b, ctx->bgColor.a);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);*/

	//Ȱ��ȭ �Ǿ� �ִ� ī�޶� ����
	vector<Camera*> activeCameras;
	for (Camera* cam : ctx->cameras) {
		if (cam && cam->gameObject && cam->gameObject->isValid) activeCameras.push_back(cam);
	}

	//ī�޶� ������ �������� ȭ�� �ʱ�ȭ �� ���� ����
	if (activeCameras.empty()) {
		glClearColor(ctx->bgColor.r, ctx->bgColor.g, ctx->bgColor.b, ctx->bgColor.a);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glfwSwapBuffers(window);
		return;
	}

	//ī�޶� �켱������ ���� ����
	stable_sort(activeCameras.begin(), activeCameras.end(), [](Camera* a, Camera* b) {
		return a->priority < b->priority;
		});

	//�� ī�޶� ������ ������
	for (Camera* cam : activeCameras) {
		int vpX = static_cast<GLint>(cam->viewportRect.x * screenSize.width);
		int vpY = static_cast<GLint>(cam->viewportRect.y * screenSize.height);
		int vpW = static_cast<GLsizei>(cam->viewportRect.z * screenSize.width);
		int vpH = static_cast<GLsizei>(cam->viewportRect.w * screenSize.height);

		if (vpW <= 0 || vpH <= 0) continue;

		cam->aspectRatio = static_cast<float>(vpW) / static_cast<float>(vpH);

		glViewport(vpX, vpY, vpW, vpH);

		glEnable(GL_SCISSOR_TEST);
		glScissor(vpX, vpY, vpW, vpH);

		GLbitfield clearFlags = 0;
		if (cam->clearColorBuffer) {
			glClearColor(cam->backgroundColor.r, cam->backgroundColor.g, cam->backgroundColor.b, cam->backgroundColor.a);
			clearFlags |= GL_COLOR_BUFFER_BIT;
		}
		if (cam->clearDepthBuffer) {
			clearFlags |= GL_DEPTH_BUFFER_BIT;
		}
		if (clearFlags != 0) glClear(clearFlags);

		glDisable(GL_SCISSOR_TEST);

		// ���� �׸����� ī�޶� ��ü�� �����Ͽ� ������
		for (auto& obj : ctx->Hierarchy) {
			if (obj->isValid) obj->Render(cam);
		}
	}

	// 3D ī�޶� ������ ��� ���� �� �ֻ�� 2D UI ������
	glViewport(0, 0, screenSize.width, screenSize.height);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	mat4 uiProj = ortho(0.0f, static_cast<float>(screenSize.width), 0.0f, static_cast<float>(screenSize.height));

	stable_sort(ctx->uiComponents.begin(), ctx->uiComponents.end(),
		[](UIComponent* a, UIComponent* b) { return a->layer < b->layer; });

	for (UIComponent* ui : ctx->uiComponents) {
		if (ui && ui->gameObject && ui->gameObject->isValid) {
			ui->RenderUI(uiProj);
		}
	}

	glDisable(GL_BLEND);
	glEnable(GL_CULL_FACE);
	glEnable(GL_DEPTH_TEST);

	//���� ����
	glfwSwapBuffers(window);
}