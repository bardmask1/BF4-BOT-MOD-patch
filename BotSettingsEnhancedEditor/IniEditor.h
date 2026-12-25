/*
 * File: IniEditor.h
 * BotSettingsEnhanced - ImGui INI Editor
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <string>
#include <vector>
#include <IniConfig.h>
#include <imgui.h>

struct IniEditorState
{
	// INI file path
	char iniPath[MAX_PATH] = {};

	// Current config being edited
	IniConfig config = {};

	// Whether config has unsaved changes
	bool hasUnsavedChanges = false;

	// UI state
	bool showAimPanel = true;
	bool showNamesPanel = true;
	bool showChatPanel = true;
	bool showMapListPanel = true;

	// Chat editing state
	int selectedChatTopic = 0;
	int editingChatLine = -1;
	char chatLineBuffer[512] = {};

	// Status message
	std::string statusMessage;
	DWORD statusMessageTime = 0;

	// Window position/size persistence
	bool firstRun = true;
	ImVec2 windowPos = ImVec2(100, 100);
	ImVec2 windowSize = ImVec2(1000, 700);

	// Exit confirmation
	bool showExitConfirm = false;
	bool pendingExit = false;
};

class IniEditor
{
public:
	IniEditor();
	~IniEditor();

	bool Initialize(HINSTANCE hInstance, int nCmdShow);
	void Run();
	void Shutdown();

private:
	// Window and DirectX
	HWND m_hwnd = nullptr;
	HINSTANCE m_hInstance = nullptr;
	ID3D11Device* m_pd3dDevice = nullptr;
	ID3D11DeviceContext* m_pd3dDeviceContext = nullptr;
	IDXGISwapChain* m_pSwapChain = nullptr;
	ID3D11RenderTargetView* m_pRenderTargetView = nullptr;

	// Editor state
	IniEditorState m_state;

	// Window procedure
	static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

	// Initialization
	bool CreateDeviceD3D(HWND hWnd);
	void CleanupDeviceD3D();
	void CreateRenderTarget();
	void CleanupRenderTarget();

	// INI operations
	bool FindIniFile();
	bool LoadIni();
	bool SaveIni();
	void GenerateDefaultIni();

	// UI rendering
	void RenderUI();
	void RenderAimPanel();
	void RenderNamesPanel();
	void RenderChatPanel();
	void RenderChatTopicEditor(int topicIndex);
	void RenderMapListPanel();
	void RenderStatusBar();
	void RenderExitConfirmPopup();

	// Theme
	void SetupCustomTheme();

	// Helpers
	void SetStatusMessage(const char* fmt, ...);
	void UpdateWindowTitle();
	static std::string WideToUtf8(const std::wstring& wide);
	static std::wstring Utf8ToWide(const std::string& utf8);
};