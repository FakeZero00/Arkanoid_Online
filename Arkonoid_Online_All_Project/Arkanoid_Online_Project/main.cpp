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
#include "RoomInfo.h"
using namespace std;

#define SERVERIP	"10.46.223.202"
#define SERVERPORT	9090

/////////////씬 임포트/////////////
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

//스크린 사이즈 설정
ScreenSize screenSize{ 1600, 900 };

//Mesh, Material 객체 캐시
map<string, Mesh*> meshChache;
map<string, Material*> materialChache;
map<string, Texture*> textureChache;
map<string, Font*> fontChache;

GLFWwindow* window;

////////////////////////////////////////
//윈도우 다이얼로그 관련 변수, 함수

// 대화상자 프로시저
INT_PTR CALLBACK DlgProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK RoomCreateDlgProc(HWND, UINT, WPARAM, LPARAM);

////////////////////////////////////////
//네트워크 변수
SOCKET sock;
CRITICAL_SECTION csRecv;		// ctx.recvBuffer · bufSize 임계영역 (수신 스레드가 넣고 NetworkManager가 꺼냄)
HANDLE hRecvThread;
INT_PTR dlgWindow;
HWND hdlgWindow;

vector<uint8_t> roomIdList;		// 서버에서 받은 방 ID 목록
unordered_map<uint8_t, string> id2rooms;	// 방 ID → 방 이름 (서버에서 받은 방 목록을 저장)

RoomInfo currentRoomInfo; // 현재 접속 중인 방 정보

///////////////////////////////////////

DWORD WINAPI RunReceiveRoomTCPThread(LPVOID lpParam) {
	AppContext* ctx = (AppContext*)lpParam;

	char buf[MAX_PACKET_SIZE];
	int n;

	while ((n = RecvPacket(sock, buf, sizeof(buf))) > 0) {
		uint16_t type = PeekType(buf);

		//다이얼로그에서 처리해야하는 패킷은 여기서 처리하고
		//스크립트에서 처리해야하는 패킷은 ctx->recvBuffer에 넣어 스크립트에서 처리하도록 한다.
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
					cout << "방 ID: " << (int)pair.first << ", 방 이름: " << pair.second << endl;
					roomIdList.push_back(pair.first);
					SendDlgItemMessageA(hdlgWindow, IDC_LIST2, LB_ADDSTRING, 0, (LPARAM)pair.second.c_str());
				}
				cout << "방 목록을 받았습니다." << endl;
			}
		}
		else if (type == SC_ROOM_CREATION_DENY) {
			MessageBoxA(hdlgWindow, "방 생성이 거부되었습니다. 방 목록이 꽉 찼을 수 있습니다.", "방 생성 거부", MB_OK | MB_ICONWARNING);
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), TRUE); // "접속" 버튼 활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), FALSE); // "접속 종료" 버튼 비활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), TRUE); // "방 만들기" 버튼 활성화
		}
		else if (type == SC_ROOM_JOIN_DENY) {
			MessageBoxA(hdlgWindow, "방 참가가 거부되었습니다. 방이 가득 찼거나 없는 방일 수 있습니다.", "방 참가 거부", MB_OK | MB_ICONWARNING);
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), TRUE); // "접속" 버튼 활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), FALSE); // "접속 종료" 버튼 비활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), TRUE); // "방 만들기" 버튼 활성화
		}
		else {
			array<char, MAX_PACKET_SIZE> arrayBuf;
			std::copy(std::begin(buf), std::end(buf), arrayBuf.begin());
			EnterCriticalSection(&csRecv);
			ctx->recvBuffer.push_back(arrayBuf);
			ctx->bufSize.push_back(n);
			LeaveCriticalSection(&csRecv);
		}
	}

	err_quit("서버와 연결이 끊어졌습니다.");

	return 0;
}

DWORD WINAPI RunDialogThread(LPVOID lpParam) {
	// 현재 프로그램의 인스턴스 핸들을 가져옵니다.
	HINSTANCE hInstance = GetModuleHandle(NULL);

	//윈속 초기화
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		err_quit("WSAStartup()");
		return 1;
	}

	int retval;

	// 소켓 생성
	sock = socket(AF_INET, SOCK_STREAM, 0);
	if (sock == INVALID_SOCKET) err_quit("socket()");

	// connect()
	cout << "서버에 연결 중..." << endl;
	struct sockaddr_in serveraddr;
	memset(&serveraddr, 0, sizeof(serveraddr));
	serveraddr.sin_family = AF_INET;
	serveraddr.sin_addr.s_addr = inet_addr(SERVERIP);
	serveraddr.sin_port = htons(SERVERPORT);
	retval = connect(sock, (struct sockaddr*)&serveraddr, sizeof(serveraddr));
	if (retval == SOCKET_ERROR) err_quit("connect()");
	cout << "서버에 연결 완료." << endl;


	// 대화상자 생성
	hRecvThread = CreateThread(NULL, 0, RunReceiveRoomTCPThread, lpParam, 0, NULL);
	dlgWindow = DialogBox(hInstance, MAKEINTRESOURCE(IDD_DIALOG1), NULL, DlgProc);
	return 0;
}

DWORD WINAPI RunRoomCreateDialogThread(LPVOID lpParam) {
	// 1. 현재 프로그램의 인스턴스 핸들을 가져옵니다.
	HINSTANCE hInstance = GetModuleHandle(NULL);

	// 2. 대화상자 생성
	DialogBox(hInstance, MAKEINTRESOURCE(IDD_DIALOG2), NULL, RoomCreateDlgProc);
	return 0;
}

int main() {
	std::locale::global(std::locale(""));
	std::wcout.imbue(std::locale());

	//GLFW 초기화
	if (!glfwInit()) {
		cerr << "GLFW 초기화 실패" << endl;
		return -1;
	}

	//OpenGL 버전 설정
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	//윈도우 생성
	window = glfwCreateWindow(screenSize.width, screenSize.height, "OpenGL Window", nullptr, nullptr);
	if (!window) {
		cerr << "윈도우 생성 실패" << endl;
		glfwTerminate();
		return -1;
	}

	//컨텍스트 설정
	glfwMakeContextCurrent(window);

	//GLEW 초기화
	glewExperimental = GL_TRUE;	//최신 기능 사용
	if (glewInit() != GLEW_OK) {
		cerr << "GLEW 초기화 실패" << endl;
		glfwTerminate();
		return -1;
	}

	//은면 제거 활성화(Z-Buffer)
	glEnable(GL_DEPTH_TEST);

	//Back Face Culling 활성화
	glEnable(GL_CULL_FACE);
	//glCullFace(GL_BACK);
	//glFrontFace(GL_CW);

	//////////////////////셰이더 초기화/////////////////////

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

	//////////////////Mesh, Texture, Material, Font 캐시 초기화//////////////////

	//Mesh 데이터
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

	//Texture 데이터
	textureChache["BrokenSilver"] = new Texture("BrokenSilver_Base_Color.png");

	//Material 데이터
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
	Material* brokenSilver = new Material(shaders["Standard"]);
	brokenSilver->SetTexture("mainTex", textureChache["BrokenSilver"]);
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
	materialChache["BrokenSilver"] = brokenSilver;
	materialChache["Gold"] = gold;
	materialChache["Gray"] = gray;

	//Font 데이터(폰트 기본 크기는 48.0f로 설정)
	fontChache["PixeloidSans"] = new Font("pixeloid/PixeloidSans-Bold.ttf", 48.0f);

	//////////////////사용자 정의 초기화////////////////////

	//외부 입력 콜백 함수 설정
	glfwSetKeyCallback(window, KeyCallback);
	glfwSetMouseButtonCallback(window, MouseButtonCallback);
	glfwSetCursorPosCallback(window, CursorPosCallback);

	//윈도우 크기 변경 시 screenSize를 동기화해 주는 콜백
	glfwSetFramebufferSizeCallback(window, [](GLFWwindow* window, int width, int height) {
		screenSize.width = width;
		screenSize.height = height;
		});

	//컨텍스트 변수 생성, 윈도우 객체에 연결
	AppContext ctx;
	glfwSetWindowUserPointer(window, &ctx);
	ctx.bgColor = { 0.2f, 0.2f, 0.2f, 1.0f }; //배경색 설정

	ColliderManager colliderManager(ctx);

	//시간 초기화
	ctx.time = glfwGetTime();


	//수신 버퍼 임계영역 (수신 스레드가 시작되기 전에 초기화)
	InitializeCriticalSection(&csRecv);


	// 전송할 오브젝트들의 Player_Root
	Transform* pBousRoot = nullptr;

	/////////////////////////씬 로드/////////////////////////
	//다이얼로그 스레드
	HANDLE hThread = CreateThread(NULL, 0, RunDialogThread, &ctx, 0, NULL);
	if (hThread) CloseHandle(hThread);

	/////////////////////////씬 로드/////////////////////////


	Default_Scene defaultScene{screenSize};
	defaultScene.LoadScene(ctx);

	Object* oBous = nullptr;
	Object* oBall = nullptr;
	udpStarted = false;
	auto nextUdpSend = std::chrono::steady_clock::now();


	////////////////////////메인 루프////////////////////////

	while (!glfwWindowShouldClose(window)) {
		//시간 계산
		double currentTime = glfwGetTime();
		ctx.deltaTime = currentTime - ctx.time;
		ctx.deltaTime = std::min(ctx.deltaTime, 0.05); //델타타임 제한(너무 큰 값 방지)
		ctx.time = currentTime;

		//입력 처리
		ctx.inputManager.Update();
		InputProcess(window);

		//이벤트 처리
		glfwPollEvents();

		//Start 처리
		for (auto& obj : ctx.Hierarchy) {
			if (obj.get() == oBous || obj.get() == oBall) continue;
			if (obj->isValid && !obj->isStarted) {
				obj->isStarted = true;
				obj->Start();
			}
		}

		//Update 처리
		for (auto& obj : ctx.Hierarchy) {
			if (obj.get() == oBous || obj.get() == oBall) continue;
			if (obj->isValid) obj->Update(ctx.deltaTime);
		}

		//충돌 감지
		colliderManager.Update();


		// UDP 전송 처리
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
						{ 0, pBous->id, initialBous.x, initialBous.y, currentRoomInfo.roomId }, pBall->id,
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

		//추가할 오브젝트가 있다면 Hierarchy에 추가
		if (!ctx.pendingHierarchy.empty()) {
			for (auto& newObj : ctx.pendingHierarchy) {
				ctx.Hierarchy.push_back(move(newObj));
			}
			ctx.pendingHierarchy.clear();
		}

		//추가할 충돌 감지 콜리전이 있다면 CollisionObjects에 추가
		if (!ctx.pendingCollisionObjects.empty()) {
			for (auto& newCol : ctx.pendingCollisionObjects) {
				ctx.CollisionObjects.push_back(newCol);
			}
			ctx.pendingCollisionObjects.clear();
		}

		//추가할 카메라가 있다면 cameras에 추가
		if (!ctx.pendingCameras.empty()) {
			for (auto& newCam : ctx.pendingCameras) {
				ctx.cameras.push_back(newCam);
			}
			ctx.pendingCameras.clear();
		}

		//추가할 UI 컴포넌트가 있다면 uiComponents에 추가
		if (!ctx.pendingUIComponents.empty()) {
			for (auto& newUI : ctx.pendingUIComponents) {
				ctx.uiComponents.push_back(newUI);
			}
			ctx.pendingUIComponents.clear();
		}

		//제거할 오브젝트가 있다면 Hierarchy에서 제거
		if (!ctx.pendingDestroyObjects.empty()) {
			for (auto& targetObj : ctx.pendingDestroyObjects) {
				//CollisionObjects에서도 제거
				auto& collist = ctx.CollisionObjects;
				collist.erase(remove_if(collist.begin(), collist.end(),
					[targetObj](Collider* col) {
						return col->gameObject == targetObj;
					}),
					collist.end());

				//cameras에서도 제거
				auto& camlist = ctx.cameras;
				camlist.erase(remove_if(camlist.begin(), camlist.end(),
					[targetObj](Camera* cam) {
						return cam->gameObject == targetObj;
					}),
					camlist.end());

				//UIComponents에서도 제거
				auto& uilist = ctx.uiComponents;
				uilist.erase(remove_if(uilist.begin(), uilist.end(),
					[targetObj](UIComponent* ui) {
						return ui->gameObject == targetObj;
					}),
					uilist.end());

				//부모 자식 관계 정리
				Transform* targetTr = targetObj->GetComponent<Transform>();
				if (targetTr && targetTr->parent != nullptr) {
					auto& siblings = targetTr->parent->children;
					siblings.erase(remove(siblings.begin(), siblings.end(), targetTr), siblings.end());
				}

				//Hierarchy에서 제거
				auto& hierarchy = ctx.Hierarchy;
				hierarchy.erase(remove_if(hierarchy.begin(), hierarchy.end(),
					[targetObj](const unique_ptr<Object>& obj) { return obj.get() == targetObj; }),
					hierarchy.end());
			}
			ctx.pendingDestroyObjects.clear();
		}

		//화면 렌더링
		{
			std::lock_guard<std::mutex> lock(positionMutex);
			DrawScene(window);
		}
	}

	/////////////////////////루프 종료/////////////////////////
	//리소스 해제
	if (udpStarted) StopUdpClient();
	glfwDestroyWindow(window);
	glfwTerminate();
	DeleteCriticalSection(&csRecv);
	return 0;
}

// 문자열 확인
bool IsValidAsciiText(const char* str, bool allowSpace = false)
{
	if (str == nullptr || str[0] == '\0') return false;

	unsigned char minAscii = allowSpace ? 32 : 33; // 32: 공백(' '), 33: '!'

	for (int i = 0; str[i] != '\0'; ++i) {
		unsigned char c = static_cast<unsigned char>(str[i]);
		if (c < minAscii || c > 126) { // 126: '~'
			return false; // 한글(128 이상), 제어 문자(0~31), DEL(127) 차단
		}
	}
	return true;
}

// 대화상자 프로시저
INT_PTR CALLBACK DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
		hdlgWindow = hDlg; // 대화상자 핸들을 전역 변수에 저장
		EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), TRUE); // "접속" 버튼 활성화
		EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), FALSE); // "접속 종료" 버튼 비활성화
		EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), TRUE); // "방 만들기" 버튼 활성화
		SendRefreshRequest(sock);	//처음 실행 시 방 목록 요청
		return TRUE;
	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		// "새로고침" 버튼 클릭
		case IDC_BUTTON1:
			// 새로고침 요청
			SendRefreshRequest(sock);
			return TRUE;

		// "접속" 버튼 클릭
		case IDC_BUTTON2:
		{
			int selIndex = SendDlgItemMessageA(hDlg, IDC_LIST2, LB_GETCURSEL, 0, 0);
			if (selIndex != LB_ERR && selIndex < (int)roomIdList.size()) {
				char joinerName[32];
				GetDlgItemTextA(hDlg, IDC_EDIT1, joinerName, sizeof(joinerName));
				joinerName[sizeof(joinerName) - 1] = '\0'; // 안전하게 null-terminate

				if (strlen(joinerName) == 0) {
					MessageBoxA(hDlg, "플레이어 이름을 입력하세요.", "오류", MB_OK | MB_ICONERROR);
					return TRUE;
				}

				if (IsValidAsciiText(joinerName, true) == false) {
					MessageBoxA(hDlg, "플레이어 이름은 영문과 숫자, 특수문자만 사용할 수 있습니다.", "오류", MB_OK | MB_ICONERROR);
					return TRUE;
				}

				uint8_t selectedRoomId = roomIdList[selIndex];
				cout << "선택된 방 ID: " << (int)selectedRoomId << endl;
				// 방 입장 요청
				currentRoomInfo.isHost = false;
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), FALSE); // "접속" 버튼 비활성화
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), TRUE); // "접속 종료" 버튼 활성화
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), FALSE); // "방 만들기" 버튼 비활성화
				
				SendJoinRoomRequest(sock, joinerName, selectedRoomId);
				return TRUE;
			}
			else {
				MessageBoxA(hDlg, "방을 선택하세요.", "오류", MB_OK | MB_ICONERROR);
			}
			return TRUE;
		}

		// "접속 종료" 버튼 클릭
		case IDC_BUTTON3:
			// 방 나가기 요청
			currentRoomInfo.isHost = false;
			SendLeaveRoomRequest(sock);
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), TRUE); // "접속" 버튼 활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), FALSE); // "접속 종료" 버튼 비활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), TRUE); // "방 만들기" 버튼 활성화
			return TRUE;

		// "방 만들기" 버튼 클릭
		case IDC_BUTTON4:
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), FALSE); // "접속" 버튼 활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), FALSE); // "접속 종료" 버튼 비활성화
			EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), FALSE); // "방 만들기" 버튼 활성화
			HANDLE hThread = CreateThread(NULL, 0, RunRoomCreateDialogThread, NULL, 0, NULL);
			return TRUE;
		}
		return FALSE;
	case WM_CLOSE:
		glfwSetWindowShouldClose(window, GLFW_TRUE);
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
			// 방 생성 버튼
			case(IDC_BUTTON1):
			{
				// 방 이름과 비밀번호 가져오기
				char roomName[32];
				char playerName[32];
				GetDlgItemTextA(hDlg, IDC_EDIT1, roomName, sizeof(roomName));
				GetDlgItemTextA(hDlg, IDC_EDIT2, playerName, sizeof(playerName));

				if (strlen(roomName) == 0 || strlen(playerName) == 0) {
					MessageBoxA(hDlg, "방 이름과 플레이어 이름을 입력하세요.", "오류", MB_OK | MB_ICONERROR);
					return TRUE;
				}

				if (IsValidAsciiText(playerName, true) == false) {
					MessageBoxA(hDlg, "플레이어 이름은 영문과 숫자, 특수문자만 사용할 수 있습니다.", "오류", MB_OK | MB_ICONERROR);
					return TRUE;
				}

				// 방 생성 로직 추가 (예: 서버에 방 생성 요청)
				std::cout << "방 생성 요청: 이름=" << roomName << ", 플레이어 이름=" << playerName << std::endl;
				currentRoomInfo.isHost = true;
				SendRoomInfo(sock, roomName, playerName);
				// 대화상자 닫기
				EndDialog(hDlg, 0);

				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), FALSE); // "접속" 버튼 비활성화
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), TRUE); // "접속 종료" 버튼 활성화
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), FALSE); // "방 만들기" 버튼 비활성화
				return TRUE;
			}

			case(IDC_BUTTON2): // 취소 버튼
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON2), TRUE); // "접속" 버튼 활성화
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON3), FALSE); // "접속 종료" 버튼 비활성화
				EnableWindow(GetDlgItem(hdlgWindow, IDC_BUTTON4), TRUE); // "방 만들기" 버튼 활성화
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

	//마우스 좌표를 OpenGL 좌표계로 변환
	int width, height;
	glfwGetWindowSize(window, &width, &height);

	float glX = (xpos / width) * 2.0f - 1.0f;
	float glY = 1.0f - (ypos / height) * 2.0f; //Y축 반전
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

	//버퍼 초기화
	/*glClearColor(ctx->bgColor.r, ctx->bgColor.g, ctx->bgColor.b, ctx->bgColor.a);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);*/

	//활성화 되어 있는 카메라 추출
	vector<Camera*> activeCameras;
	for (Camera* cam : ctx->cameras) {
		if (cam && cam->gameObject && cam->gameObject->isValid) activeCameras.push_back(cam);
	}

	//카메라가 없을때 배경색으로 화면 초기화 후 버퍼 스왑
	if (activeCameras.empty()) {
		glClearColor(ctx->bgColor.r, ctx->bgColor.g, ctx->bgColor.b, ctx->bgColor.a);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glfwSwapBuffers(window);
		return;
	}

	//카메라 우선순위에 따라 정렬
	stable_sort(activeCameras.begin(), activeCameras.end(), [](Camera* a, Camera* b) {
		return a->priority < b->priority;
		});

	//각 카메라 시점별 렌더링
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

		// 현재 그리려는 카메라 객체를 전달하여 렌더링
		for (auto& obj : ctx->Hierarchy) {
			if (obj->isValid) obj->Render(cam);
		}
	}

	// 3D 카메라 루프가 모두 끝난 뒤 최상단 2D UI 렌더링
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

	//버퍼 스왑
	glfwSwapBuffers(window);
}