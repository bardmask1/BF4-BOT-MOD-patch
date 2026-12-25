/*
 * File: IniEditor.cpp
 * BotSettingsEnhanced - ImGui INI Editor
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#define _CRT_SECURE_NO_WARNINGS

#include "IniEditor.h"

#include <imgui.h>
#include <backends/imgui_impl_win32.h>
#include <backends/imgui_impl_dx11.h>
#include <d3d11.h>
#include <tchar.h>
#include <stdio.h>
#include <stdarg.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <algorithm>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "shlwapi.lib")

// Forward declare ImGui functions
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

IniEditor::IniEditor()
{
}

IniEditor::~IniEditor()
{
	Shutdown();
}

void IniEditor::SetupCustomTheme()
{
	ImGuiStyle& style = ImGui::GetStyle();

	// Rounded corners everywhere
	style.WindowRounding = 8.0f;
	style.ChildRounding = 6.0f;
	style.FrameRounding = 4.0f;
	style.PopupRounding = 6.0f;
	style.ScrollbarRounding = 6.0f;
	style.GrabRounding = 4.0f;
	style.TabRounding = 4.0f;

	// Padding and spacing
	style.WindowPadding = ImVec2(12, 12);
	style.FramePadding = ImVec2(8, 6);
	style.ItemSpacing = ImVec2(10, 8);
	style.ItemInnerSpacing = ImVec2(8, 6);
	style.CellPadding = ImVec2(8, 4);
	style.IndentSpacing = 20.0f;
	style.ScrollbarSize = 12.0f;
	style.GrabMinSize = 14.0f;

	// Border sizes
	style.WindowBorderSize = 1.0f;
	style.ChildBorderSize = 1.0f;
	style.PopupBorderSize = 1.0f;
	style.FrameBorderSize = 1.0f;
	style.TabBorderSize = 1.0f;

	// BF1-inspired color scheme (dark military theme with amber/gold accents)
	ImVec4* colors = style.Colors;

	// Background colors
	colors[ImGuiCol_WindowBg] = ImVec4(0.08f, 0.09f, 0.10f, 1.00f);        // Dark charcoal
	colors[ImGuiCol_ChildBg] = ImVec4(0.10f, 0.11f, 0.12f, 1.00f);         // Slightly lighter
	colors[ImGuiCol_PopupBg] = ImVec4(0.12f, 0.13f, 0.14f, 0.98f);

	// Borders
	colors[ImGuiCol_Border] = ImVec4(0.25f, 0.22f, 0.18f, 0.50f);          // Subtle gold border
	colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

	// Text
	colors[ImGuiCol_Text] = ImVec4(0.92f, 0.88f, 0.82f, 1.00f);            // Warm off-white
	colors[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.45f, 0.38f, 1.00f);    // Muted gold

	// Headers
	colors[ImGuiCol_Header] = ImVec4(0.20f, 0.18f, 0.14f, 1.00f);
	colors[ImGuiCol_HeaderHovered] = ImVec4(0.30f, 0.25f, 0.18f, 1.00f);
	colors[ImGuiCol_HeaderActive] = ImVec4(0.40f, 0.32f, 0.20f, 1.00f);

	// Buttons
	colors[ImGuiCol_Button] = ImVec4(0.18f, 0.16f, 0.13f, 1.00f);
	colors[ImGuiCol_ButtonHovered] = ImVec4(0.35f, 0.28f, 0.18f, 1.00f);
	colors[ImGuiCol_ButtonActive] = ImVec4(0.45f, 0.35f, 0.20f, 1.00f);

	// Frame/Input backgrounds
	colors[ImGuiCol_FrameBg] = ImVec4(0.14f, 0.13f, 0.11f, 1.00f);
	colors[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.18f, 0.14f, 1.00f);
	colors[ImGuiCol_FrameBgActive] = ImVec4(0.25f, 0.22f, 0.16f, 1.00f);

	// Title bar
	colors[ImGuiCol_TitleBg] = ImVec4(0.12f, 0.11f, 0.09f, 1.00f);
	colors[ImGuiCol_TitleBgActive] = ImVec4(0.18f, 0.15f, 0.11f, 1.00f);
	colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.08f, 0.07f, 0.06f, 1.00f);

	// Scrollbar
	colors[ImGuiCol_ScrollbarBg] = ImVec4(0.08f, 0.08f, 0.08f, 0.50f);
	colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.30f, 0.25f, 0.18f, 1.00f);
	colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.40f, 0.32f, 0.20f, 1.00f);
	colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.50f, 0.40f, 0.25f, 1.00f);

	// Check mark
	colors[ImGuiCol_CheckMark] = ImVec4(0.85f, 0.70f, 0.30f, 1.00f);       // Gold/amber

	// Slider
	colors[ImGuiCol_SliderGrab] = ImVec4(0.70f, 0.55f, 0.25f, 1.00f);
	colors[ImGuiCol_SliderGrabActive] = ImVec4(0.85f, 0.70f, 0.30f, 1.00f);

	// Separator
	colors[ImGuiCol_Separator] = ImVec4(0.25f, 0.22f, 0.18f, 0.50f);
	colors[ImGuiCol_SeparatorHovered] = ImVec4(0.40f, 0.32f, 0.20f, 0.75f);
	colors[ImGuiCol_SeparatorActive] = ImVec4(0.55f, 0.45f, 0.28f, 1.00f);

	// Resize grip
	colors[ImGuiCol_ResizeGrip] = ImVec4(0.30f, 0.25f, 0.18f, 0.50f);
	colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.40f, 0.32f, 0.20f, 0.75f);
	colors[ImGuiCol_ResizeGripActive] = ImVec4(0.55f, 0.45f, 0.28f, 1.00f);

	// Tabs - not available in this ImGui version

	// Plot/Graph
	colors[ImGuiCol_PlotLines] = ImVec4(0.70f, 0.55f, 0.25f, 1.00f);
	colors[ImGuiCol_PlotLinesHovered] = ImVec4(0.85f, 0.70f, 0.30f, 1.00f);
	colors[ImGuiCol_PlotHistogram] = ImVec4(0.70f, 0.55f, 0.25f, 1.00f);
	colors[ImGuiCol_PlotHistogramHovered] = ImVec4(0.85f, 0.70f, 0.30f, 1.00f);

	// Text selected background
	colors[ImGuiCol_TextSelectedBg] = ImVec4(0.35f, 0.28f, 0.18f, 0.50f);

	// DragDrop
	colors[ImGuiCol_DragDropTarget] = ImVec4(0.85f, 0.70f, 0.30f, 1.00f);

	// Nav highlight
	colors[ImGuiCol_NavHighlight] = ImVec4(0.70f, 0.55f, 0.25f, 1.00f);
	colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
	colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);
	colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.70f);
}

bool IniEditor::Initialize(HINSTANCE hInstance, int nCmdShow)
{
	m_hInstance = hInstance;

	// Find or create INI file
	if (!FindIniFile())
	{
		GenerateDefaultIni();
	}

	// Load INI
	LoadIni();

	// Register window class
	WNDCLASSEXW wc = { sizeof(WNDCLASSEXW), CS_CLASSDC, WndProc, 0L, 0L, hInstance, nullptr, nullptr, nullptr, nullptr, L"BotSettingsEditor", nullptr };
	::RegisterClassExW(&wc);

	// Create window - fixed size, non-resizable
	m_hwnd = ::CreateWindowW(wc.lpszClassName, L"BotSettingsEnhanced Editor", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, 100, 100, 1200, 800, nullptr, nullptr, hInstance, nullptr);

	// Store this instance pointer in window user data for static WndProc
	::SetWindowLongPtrW(m_hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

	// Initialize Direct3D
	if (!CreateDeviceD3D(m_hwnd))
	{
		CleanupDeviceD3D();
		::UnregisterClassW(wc.lpszClassName, hInstance);
		return false;
	}

	// Show window
	::ShowWindow(m_hwnd, nCmdShow);
	::UpdateWindow(m_hwnd);

	// Setup Dear ImGui context
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
	io.IniFilename = nullptr; // Disable external ini file - settings embedded in code

	// Setup custom theme (BF1-inspired with rounded corners)
	SetupCustomTheme();

	// Setup Platform/Renderer backends
	ImGui_ImplWin32_Init(m_hwnd);
	ImGui_ImplDX11_Init(m_pd3dDevice, m_pd3dDeviceContext);

	return true;
}

void IniEditor::Run()
{
	MSG msg = {};
	while (msg.message != WM_QUIT)
	{
		if (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
		{
			::TranslateMessage(&msg);
			::DispatchMessage(&msg);
			continue;
		}

		// Start the Dear ImGui frame
		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		// Render UI
		RenderUI();

		// Render exit confirmation popup
		RenderExitConfirmPopup();

		// Check if we should exit
		if (m_state.pendingExit)
		{
			::PostQuitMessage(0);
			break;
		}

		// Rendering
		ImGui::Render();
		const float clear_color_with_alpha[4] = { 0.1f, 0.1f, 0.12f, 1.0f };
		m_pd3dDeviceContext->OMSetRenderTargets(1, &m_pRenderTargetView, nullptr);
		m_pd3dDeviceContext->ClearRenderTargetView(m_pRenderTargetView, clear_color_with_alpha);
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

		m_pSwapChain->Present(1, 0); // Present with vsync
	}
}

void IniEditor::Shutdown()
{
	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	CleanupDeviceD3D();
	if (m_hwnd)
	{
		::DestroyWindow(m_hwnd);
		m_hwnd = nullptr;
	}
	::UnregisterClassW(L"BotSettingsEditor", m_hInstance);
}

LRESULT WINAPI IniEditor::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
		return true;

	// Get the instance pointer from window user data
	IniEditor* pThis = reinterpret_cast<IniEditor*>(::GetWindowLongPtrW(hWnd, GWLP_USERDATA));

	switch (msg)
	{
	case WM_SIZE:
		if (wParam != SIZE_MINIMIZED)
		{
			// Handle resize
		}
		return 0;
	case WM_SYSCOMMAND:
		if ((wParam & 0xfff0) == SC_KEYMENU) // Disable ALT application menu
			return 0;
		break;
	case WM_CLOSE:
		if (pThis && pThis->m_state.hasUnsavedChanges)
		{
			// Show exit confirmation popup
			pThis->m_state.showExitConfirm = true;
			return 0; // Don't close yet
		}
		// No unsaved changes, allow close
		break;
	case WM_DESTROY:
		::PostQuitMessage(0);
		return 0;
	}
	return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}

bool IniEditor::CreateDeviceD3D(HWND hWnd)
{
	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.BufferCount = 2;
	sd.BufferDesc.Width = 0;
	sd.BufferDesc.Height = 0;
	sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferDesc.RefreshRate.Numerator = 60;
	sd.BufferDesc.RefreshRate.Denominator = 1;
	sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.OutputWindow = hWnd;
	sd.SampleDesc.Count = 1;
	sd.SampleDesc.Quality = 0;
	sd.Windowed = TRUE;
	sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

	UINT createDeviceFlags = 0;
	D3D_FEATURE_LEVEL featureLevel;
	const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

	HRESULT res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pd3dDevice, &featureLevel, &m_pd3dDeviceContext);
	if (res == DXGI_ERROR_UNSUPPORTED)
		res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pd3dDevice, &featureLevel, &m_pd3dDeviceContext);
	if (FAILED(res))
		return false;

	CreateRenderTarget();
	return true;
}

void IniEditor::CleanupDeviceD3D()
{
	CleanupRenderTarget();
	if (m_pSwapChain) { m_pSwapChain->Release(); m_pSwapChain = nullptr; }
	if (m_pd3dDeviceContext) { m_pd3dDeviceContext->Release(); m_pd3dDeviceContext = nullptr; }
	if (m_pd3dDevice) { m_pd3dDevice->Release(); m_pd3dDevice = nullptr; }
}

void IniEditor::CreateRenderTarget()
{
	ID3D11Texture2D* pBackBuffer;
	m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
	m_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &m_pRenderTargetView);
	pBackBuffer->Release();
}

void IniEditor::CleanupRenderTarget()
{
	if (m_pRenderTargetView) { m_pRenderTargetView->Release(); m_pRenderTargetView = nullptr; }
}

bool IniEditor::FindIniFile()
{
	// First, check current directory
	char currentDir[MAX_PATH];
	GetCurrentDirectoryA(MAX_PATH, currentDir);
	snprintf(m_state.iniPath, MAX_PATH, "%s\\BotSettingsEnhanced.ini", currentDir);

	if (GetFileAttributesA(m_state.iniPath) != INVALID_FILE_ATTRIBUTES)
		return true;

	// Check the directory where the executable is
	char exePath[MAX_PATH];
	GetModuleFileNameA(nullptr, exePath, MAX_PATH);
	PathRemoveFileSpecA(exePath);
	snprintf(m_state.iniPath, MAX_PATH, "%s\\BotSettingsEnhanced.ini", exePath);

	if (GetFileAttributesA(m_state.iniPath) != INVALID_FILE_ATTRIBUTES)
		return true;

	// Check the dinput8 project directory (where the DLL would be)
	snprintf(m_state.iniPath, MAX_PATH, "%s\\..\\x64\\Release\\BotSettingsEnhanced.ini", exePath);
	if (GetFileAttributesA(m_state.iniPath) != INVALID_FILE_ATTRIBUTES)
		return true;

	snprintf(m_state.iniPath, MAX_PATH, "%s\\..\\x64\\Debug\\BotSettingsEnhanced.ini", exePath);
	if (GetFileAttributesA(m_state.iniPath) != INVALID_FILE_ATTRIBUTES)
		return true;

	// Default to current directory
	GetCurrentDirectoryA(MAX_PATH, currentDir);
	snprintf(m_state.iniPath, MAX_PATH, "%s\\BotSettingsEnhanced.ini", currentDir);
	return false;
}

bool IniEditor::LoadIni()
{
	// Use the existing SyncAndLoadIni from dinput8
	// We need to provide default chat lines
	std::wstring defaultChat[kChatTopicCount][kChatSlotsPerTopic];

	// Use the fallback defaults from IniConfig.h (inline constexpr)
	for (int t = 0; t < kChatTopicCount; t++)
	{
		for (int s = 0; s < kChatSlotsPerTopic; s++)
		{
			if (kFallbackChatDefaults[t][s] && kFallbackChatDefaults[t][s][0] != L'\0')
				defaultChat[t][s] = kFallbackChatDefaults[t][s];
		}
	}

	ULONGLONG lastWriteTime = 0;
	auto logFn = [](LogLevel level, const char* msg) {
		// Could log to console or file
		OutputDebugStringA(msg);
		OutputDebugStringA("\n");
	};

	bool result = SyncAndLoadIni(m_state.iniPath, defaultChat, m_state.config, lastWriteTime, logFn);
	m_state.hasUnsavedChanges = false;
	UpdateWindowTitle();
	return result;
}

bool IniEditor::SaveIni()
{
	auto logFn = [](LogLevel level, const char* msg) {
		OutputDebugStringA(msg);
		OutputDebugStringA("\n");
	};

	bool result = WriteCleanIni(m_state.iniPath, m_state.config, logFn);
	if (result)
	{
		m_state.hasUnsavedChanges = false;
		SetStatusMessage("Saved to %s", m_state.iniPath);
	}
	else
	{
		SetStatusMessage("Failed to save!");
	}
	UpdateWindowTitle();
	return result;
}

void IniEditor::GenerateDefaultIni()
{
	// Create a default config
	m_state.config = IniConfig{};

	// Add default bot names
	for (int i = 0; i < kDefaultBotNamesCount; i++)
	{
		if (kDefaultBotNames[i])
			m_state.config.botNames.emplace_back(kDefaultBotNames[i]);
	}

	// Add default bot tags
	for (int i = 0; i < kDefaultBotTagsCount; i++)
	{
		if (kDefaultBotTags[i])
			m_state.config.botTags.emplace_back(kDefaultBotTags[i]);
	}

	// Add default chat lines
	for (int t = 0; t < kChatTopicCount; t++)
	{
		for (int s = 0; s < kChatSlotsPerTopic; s++)
		{
			if (kFallbackChatDefaults[t][s] && kFallbackChatDefaults[t][s][0] != L'\0')
				m_state.config.chatLines[t].push_back(kFallbackChatDefaults[t][s]);
		}
	}

	auto logFn = [](LogLevel level, const char* msg) {
		OutputDebugStringA(msg);
		OutputDebugStringA("\n");
	};

	WriteCleanIni(m_state.iniPath, m_state.config, logFn);
	SetStatusMessage("Generated default INI at %s", m_state.iniPath);
}

void IniEditor::RenderExitConfirmPopup()
{
	if (!m_state.showExitConfirm)
		return;

	ImGui::OpenPopup("Exit Confirmation");
	if (ImGui::BeginPopupModal("Exit Confirmation", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::Text("You have unsaved changes. Do you want to save before exiting?");
		ImGui::Separator();
		ImGui::Spacing();

		if (ImGui::Button("Save and Exit", ImVec2(120, 0)))
		{
			SaveIni();
			m_state.pendingExit = true;
			m_state.showExitConfirm = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Exit Without Saving", ImVec2(140, 0)))
		{
			m_state.pendingExit = true;
			m_state.showExitConfirm = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel", ImVec2(80, 0)))
		{
			m_state.showExitConfirm = false;
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
}

void IniEditor::RenderUI()
{
	ImGuiViewport* viewport = ImGui::GetMainViewport();

	// Main window covering full viewport
	ImGui::SetNextWindowPos(viewport->Pos);
	ImGui::SetNextWindowSize(viewport->Size);
	ImGui::SetNextWindowViewport(viewport->ID);

	ImGuiWindowFlags main_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | 
		ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;

	ImGui::Begin("MainWindow", nullptr, main_flags);

	// Top bar with padding
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 10));
	ImGui::BeginChild("TopBar", ImVec2(0, 50), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);

	ImGui::Text("INI: ");
	ImGui::SameLine();
	ImGui::TextColored(ImVec4(0.85f, 0.70f, 0.30f, 1.0f), "%s", m_state.iniPath);

	ImGui::SameLine(ImGui::GetWindowWidth() - 300);

	if (ImGui::Button("Save", ImVec2(110, 0)))
	{
		SaveIni();
	}
	ImGui::SameLine();
	if (ImGui::Button("Generate Default INI", ImVec2(170, 0)))
	{
		GenerateDefaultIni();
		LoadIni();
	}

	ImGui::EndChild(); // TopBar
	ImGui::PopStyleVar();

	ImGui::Separator();

	// Three fixed panels side by side with margins
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 12));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12, 10));

	float panel_width_1 = 350.0f;
	float panel_width_2 = 350.0f;
	float available_width = ImGui::GetContentRegionAvail().x;
	float panel_width_3 = available_width - panel_width_1 - panel_width_2 - 24.0f; // Account for spacing

	// Panel 1: Aim Settings (left)
	ImGui::BeginChild("AimSettingsPanel", ImVec2(panel_width_1, 0), true, ImGuiWindowFlags_NoSavedSettings);
	RenderAimPanel();
	ImGui::EndChild();

	ImGui::SameLine(0, 12.0f); // 12px gap between panels

	// Panel 2: Bot Names & Tags (center)
	ImGui::BeginChild("NamesTagsPanel", ImVec2(panel_width_2, 0), true, ImGuiWindowFlags_NoSavedSettings);
	RenderNamesPanel();
	ImGui::EndChild();

	ImGui::SameLine(0, 12.0f); // 12px gap between panels

	// Panel 3: Bot Chat (right)
	ImGui::BeginChild("ChatPanel", ImVec2(panel_width_3, 0), true, ImGuiWindowFlags_NoSavedSettings);
	RenderChatPanel();
	ImGui::EndChild();

	ImGui::PopStyleVar(2);

	// Map List panel (full width below the three panels)
	ImGui::BeginChild("MapListPanel", ImVec2(0, 120), true, ImGuiWindowFlags_NoSavedSettings);
	RenderMapListPanel();
	ImGui::EndChild();

	ImGui::End(); // MainWindow
}

void IniEditor::RenderAimPanel()
{
	ImGui::Text("Target Acquisition & Aim Behavior");
	ImGui::Separator();

	static const char* fieldDescriptions[kAimFieldCount] = {
		"Target acquisition field of view in degrees",
		"Aim smoothing / response time in seconds (lower = snappier)",
		"Reaction delay before engaging in seconds",
		"Horizontal aim speed (rad/s)",
		"Vertical aim speed (rad/s)",
		"Target lock stickiness / scoring bias",
		"Angular error tolerance before firing",
		"Aim radius around target to allow firing"
	};

	ImGui::PushItemWidth(110);
	for (int i = 0; i < kAimFieldCount; i++)
	{
		float value = m_state.config.aim[i];
		float defaultValue = kDefaultIniAimValues[i];

		ImGui::PushID(i);
		bool changed = ImGui::DragFloat(kFieldNames[i], &value, 0.01f, 0.0f, 360.0f, "%.2f");
		if (changed)
		{
			m_state.config.aim[i] = value;
			m_state.hasUnsavedChanges = true;
		}

		// Show default value on hover
		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("%s\nDefault: %.2f", fieldDescriptions[i], defaultValue);
		}

		// Reset to default button
		ImGui::SameLine();
		if (ImGui::SmallButton("Reset"))
		{
			m_state.config.aim[i] = defaultValue;
			m_state.hasUnsavedChanges = true;
		}
		ImGui::PopID();
	}
	ImGui::PopItemWidth();

	ImGui::Separator();
	ImGui::TextWrapped("Changes take effect after saving the INI and reloading the mod.");
}

void IniEditor::RenderNamesPanel()
{
	// Names Mode
	ImGui::Text("Bot Name Mode");
	ImGui::Separator();

	static const char* namesModeNames[] = { "Native", "Custom", "Custom + Native" };
	static const char* namesModeDescriptions[] = {
		"Use only native game bot names",
		"Use only custom names from the list below",
		"Use both native and custom names"
	};
	static const char* tagsModeNames[] = { "Native", "Custom", "Custom + Native", "Off" };
	static const char* tagsModeDescriptions[] = {
		"Use only native game clan tags",
		"Use only custom tags from the list below",
		"Use both native and custom tags",
		"Disable clan tags entirely"
	};
	int namesMode = static_cast<int>(m_state.config.namesMode);
	int tagsMode = static_cast<int>(m_state.config.tagsMode);

	ImGui::PushItemWidth(140);
	if (ImGui::Combo("##NamesMode", &namesMode, namesModeNames, IM_ARRAYSIZE(namesModeNames)))
	{
		m_state.config.namesMode = static_cast<BotIdentityMode>(namesMode);
		m_state.hasUnsavedChanges = true;
	}
	ImGui::SameLine();
	ImGui::Text("Names Mode");
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip("%s", namesModeDescriptions[namesMode]);

	if (ImGui::Combo("##TagsMode", &tagsMode, tagsModeNames, IM_ARRAYSIZE(tagsModeNames)))
	{
		m_state.config.tagsMode = static_cast<BotIdentityMode>(tagsMode);
		m_state.hasUnsavedChanges = true;
	}
	ImGui::SameLine();
	ImGui::Text("Tags Mode");
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip("%s", tagsModeDescriptions[tagsMode]);
	ImGui::PopItemWidth();

	ImGui::Separator();

		// Bot Names
		ImGui::Text("Custom Bot Names (%zu)", m_state.config.botNames.size());
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Custom bot names used when Names Mode is Custom or Custom + Native");
		if (ImGui::Button("Add Name##names", ImVec2(80, 0)))
		{
			m_state.config.botNames.emplace_back("NewBot");
			m_state.hasUnsavedChanges = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Add Defaults##names", ImVec2(90, 0)))
		{
			for (int i = 0; i < kDefaultBotNamesCount; i++)
			{
				if (kDefaultBotNames[i])
					m_state.config.botNames.emplace_back(kDefaultBotNames[i]);
			}
			m_state.hasUnsavedChanges = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear All##names", ImVec2(70, 0)))
		{
			m_state.config.botNames.clear();
			m_state.hasUnsavedChanges = true;
		}

		ImGui::BeginChild("NamesList", ImVec2(0, 200), true);
	ImGui::PushItemWidth(-40); // Leave room for X button
	for (size_t i = 0; i < m_state.config.botNames.size(); i++)
	{
		ImGui::PushID(("name_" + std::to_string(i)).c_str());
		char buffer[256];
		strncpy(buffer, m_state.config.botNames[i].c_str(), sizeof(buffer) - 1);
		buffer[sizeof(buffer) - 1] = '\0';

		if (ImGui::InputText("##name", buffer, sizeof(buffer)))
		{
			m_state.config.botNames[i] = buffer;
			m_state.hasUnsavedChanges = true;
		}
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Bot name #%zu", i + 1);

		ImGui::SameLine();
		if (ImGui::SmallButton("X"))
		{
			m_state.config.botNames.erase(m_state.config.botNames.begin() + i);
			m_state.hasUnsavedChanges = true;
			ImGui::PopID();
			break;
		}
		ImGui::PopID();
	}
	ImGui::PopItemWidth();
	ImGui::EndChild();

	ImGui::Separator();

		// Bot Tags
		ImGui::Text("Custom Clan Tags (%zu)", m_state.config.botTags.size());
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Custom clan tags (max 4 chars) used when Tags Mode is Custom or Custom + Native");
		if (ImGui::Button("Add Tag##tags", ImVec2(80, 0)))
		{
			m_state.config.botTags.emplace_back("TAG");
			m_state.hasUnsavedChanges = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Add Defaults##tags", ImVec2(90, 0)))
		{
			for (int i = 0; i < kDefaultBotTagsCount; i++)
			{
				if (kDefaultBotTags[i])
					m_state.config.botTags.emplace_back(kDefaultBotTags[i]);
			}
			m_state.hasUnsavedChanges = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear All##tags", ImVec2(70, 0)))
		{
			m_state.config.botTags.clear();
			m_state.hasUnsavedChanges = true;
		}

		ImGui::BeginChild("TagsList", ImVec2(0, 150), true);
	ImGui::PushItemWidth(-40); // Leave room for X button
	for (size_t i = 0; i < m_state.config.botTags.size(); i++)
	{
		ImGui::PushID(("tag_" + std::to_string(i)).c_str());
		char buffer[16];
		strncpy(buffer, m_state.config.botTags[i].c_str(), sizeof(buffer) - 1);
		buffer[sizeof(buffer) - 1] = '\0';

		if (ImGui::InputText("##tag", buffer, sizeof(buffer)))
		{
			// Limit to 4 chars
			if (strlen(buffer) > 4)
				buffer[4] = '\0';
			m_state.config.botTags[i] = buffer;
			m_state.hasUnsavedChanges = true;
		}
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Clan tag #%zu (max 4 chars)", i + 1);

		ImGui::SameLine();
		if (ImGui::SmallButton("X"))
		{
			m_state.config.botTags.erase(m_state.config.botTags.begin() + i);
			m_state.hasUnsavedChanges = true;
			ImGui::PopID();
			break;
		}
		ImGui::PopID();
	}
	ImGui::PopItemWidth();
	ImGui::EndChild();

	ImGui::Separator();
	ImGui::TextWrapped("Names and tags are used to identify bots in-game. Custom lists override or supplement native names based on the selected mode.");
}

void IniEditor::RenderChatPanel()
{
	// Global chat settings
	ImGui::Text("Global Chat Settings");
	ImGui::Separator();

	bool enableCustom = m_state.config.enableCustomChat;
	if (ImGui::Checkbox("##EnableCustomChat", &enableCustom))
	{
		m_state.config.enableCustomChat = enableCustom;
		m_state.hasUnsavedChanges = true;
	}
	ImGui::SameLine();
	ImGui::Text("Enable Custom Chat");
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip("Enable custom chat messages from the topics below");

	DWORD rotateInterval = m_state.config.chatRotateIntervalMs;
	ImGui::PushItemWidth(120);
	if (ImGui::DragScalar("##RotateInterval", ImGuiDataType_U32, &rotateInterval, 100.0f, nullptr, nullptr, "%u ms"))
	{
		if (rotateInterval < 250) rotateInterval = 250;
		m_state.config.chatRotateIntervalMs = rotateInterval;
		m_state.hasUnsavedChanges = true;
	}
	ImGui::PopItemWidth();
	ImGui::SameLine();
	ImGui::Text("Rotate Interval");
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip("Time between rotating to the next chat line (minimum 250ms)");

	ImGui::Separator();

	// Topic selector
	ImGui::Text("Chat Topics");
	ImGui::PushItemWidth(200);
	if (ImGui::BeginCombo("##topic", kChatTopicNames[m_state.selectedChatTopic]))
	{
		for (int i = 0; i < kChatTopicCount; i++)
		{
			bool selected = (m_state.selectedChatTopic == i);
			if (ImGui::Selectable(kChatTopicNames[i], selected))
			{
				m_state.selectedChatTopic = i;
				m_state.editingChatLine = -1;
			}
			if (selected)
				ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	ImGui::PopItemWidth();

	ImGui::SameLine();
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("%s", kChatTopicComments[m_state.selectedChatTopic]);
	}

	// Render the selected topic
	RenderChatTopicEditor(m_state.selectedChatTopic);

	ImGui::Separator();
	ImGui::TextWrapped("Chat lines rotate when a topic has more than 6 entries. Only 6 lines are active at a time, cycling at the specified interval.");
}

void IniEditor::RenderChatTopicEditor(int topicIndex)
{
	auto& lines = m_state.config.chatLines[topicIndex];

	ImGui::Text("Lines for '%s' (%zu lines)", kChatTopicNames[topicIndex], lines.size());
	ImGui::TextWrapped("%s", kChatTopicComments[topicIndex]);
	if (lines.size() > 6)
	{
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(0.85f, 0.70f, 0.30f, 1.0f), "(Exceeds 6: rotates 6 at a time)");
	}
	ImGui::Separator();

		// Add line button
		if (ImGui::Button("Add Line##chat", ImVec2(80, 0)))
		{
			lines.emplace_back(L"New chat line");
			m_state.hasUnsavedChanges = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Add Defaults##chat", ImVec2(90, 0)))
		{
			for (int s = 0; s < kChatSlotsPerTopic; s++)
			{
				if (kFallbackChatDefaults[topicIndex][s] && kFallbackChatDefaults[topicIndex][s][0] != L'\0')
					lines.push_back(kFallbackChatDefaults[topicIndex][s]);
			}
			m_state.hasUnsavedChanges = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear All##chat", ImVec2(70, 0)))
		{
			lines.clear();
			m_state.hasUnsavedChanges = true;
		}

		ImGui::BeginChild("ChatLinesList", ImVec2(0, 300), true);
	ImGui::PushItemWidth(-40); // Leave room for X button
	for (size_t i = 0; i < lines.size(); i++)
	{
		ImGui::PushID(("chatline_" + std::to_string(i)).c_str());

		// Convert to UTF-8 for editing
		std::string utf8 = WideToUtf8(lines[i]);
		char buffer[512];
		strncpy(buffer, utf8.c_str(), sizeof(buffer) - 1);
		buffer[sizeof(buffer) - 1] = '\0';

		bool isEditing = (m_state.editingChatLine == (int)i);

		if (isEditing)
		{
			ImGui::SetKeyboardFocusHere();
			if (ImGui::InputText("##chatline", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue))
			{
				lines[i] = Utf8ToWide(buffer);
				m_state.hasUnsavedChanges = true;
				m_state.editingChatLine = -1;
			}
			if (!ImGui::IsItemActive() && !ImGui::IsItemHovered())
			{
				// Clicked away, commit
				lines[i] = Utf8ToWide(buffer);
				m_state.hasUnsavedChanges = true;
				m_state.editingChatLine = -1;
			}
		}
		else
		{
			ImGui::InputText("##chatline", buffer, sizeof(buffer), ImGuiInputTextFlags_ReadOnly);
			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
			{
				m_state.editingChatLine = (int)i;
			}
		}

		ImGui::SameLine();
		if (ImGui::SmallButton("X"))
		{
			lines.erase(lines.begin() + i);
			m_state.hasUnsavedChanges = true;
			if (m_state.editingChatLine >= (int)i)
				m_state.editingChatLine = -1;
			ImGui::PopID();
			break;
		}

		ImGui::PopID();
	}
	ImGui::PopItemWidth();
	ImGui::EndChild();

	// Info about rotation
	if (lines.size() > 6)
	{
		ImGui::TextColored(ImVec4(1, 1, 0, 1), "Note: This topic has %zu lines. Only 6 are active at a time; they rotate every %u ms.", lines.size(), m_state.config.chatRotateIntervalMs);
	}
}

void IniEditor::RenderMapListPanel()
{
	ImGui::Text("Randomized Map List");
	ImGui::Separator();

	bool enableRandomMapList = m_state.config.enableRandomMapList;
	if (ImGui::Checkbox("##EnableRandomMapList", &enableRandomMapList))
	{
		m_state.config.enableRandomMapList = enableRandomMapList;
		m_state.hasUnsavedChanges = true;
	}
	ImGui::SameLine();
	ImGui::Text("Enable Randomized Map List");
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("When enabled, the mod reads MapList.txt from the server Admin directory,\n"
			"shuffles the entries, writes RandomMapList.txt, and overwrites MapList.txt\n"
			"with the randomized rotation. The server loads the randomized map list.\n"
			"A backup of the original is saved as MapList.txt.bak.");
	}

	ImGui::SameLine(ImGui::GetWindowWidth() - 200);
	if (ImGui::Button("Open MapList Folder"))
	{
		// Open the server Admin directory in Explorer
		char adminDir[MAX_PATH] =
			"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Battlefield 4\\Server\\Instance\\Admin";
		ShellExecuteA(nullptr, "open", adminDir, nullptr, nullptr, SW_SHOWNORMAL);
	}
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("Open the server Admin directory containing MapList.txt");
	}

	ImGui::Separator();
	ImGui::TextWrapped("MapList.txt path: C:\\Program Files (x86)\\Steam\\steamapps\\common\\Battlefield 4\\Server\\Instance\\Admin\\MapList.txt");
	ImGui::TextWrapped("RandomMapList.txt and MapList.txt.bak are written to the same directory when randomization is enabled.");
}

void IniEditor::SetStatusMessage(const char* fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	char buffer[1024];
	vsnprintf(buffer, sizeof(buffer), fmt, args);
	va_end(args);
	m_state.statusMessage = buffer;
	m_state.statusMessageTime = GetTickCount();
}

void IniEditor::UpdateWindowTitle()
{
	char title[512];
	snprintf(title, sizeof(title), "BotSettingsEnhanced Editor%s - %s", m_state.hasUnsavedChanges ? " *" : "", m_state.iniPath);
	SetWindowTextA(m_hwnd, title);
}

std::string IniEditor::WideToUtf8(const std::wstring& wide)
{
	if (wide.empty())
		return "";
	int len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), NULL, 0, NULL, NULL);
	if (len <= 0)
		return "";
	std::string out(len, '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), &out[0], len, NULL, NULL);
	return out;
}

std::wstring IniEditor::Utf8ToWide(const std::string& utf8)
{
	if (utf8.empty())
		return L"";
	int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), NULL, 0);
	if (len <= 0)
		return L"";
	std::wstring out(len, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &out[0], len);
	return out;
}