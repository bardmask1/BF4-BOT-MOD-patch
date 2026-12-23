/*
 * File: main.cpp
 * BotSettingsEnhanced - ImGui INI Editor
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#define _CRT_SECURE_NO_WARNINGS

#include "IniEditor.h"

#include <windows.h>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow)
{
	(void)hPrevInstance;
	(void)lpCmdLine;

	IniEditor editor;
	if (!editor.Initialize(hInstance, nCmdShow))
	{
		MessageBoxW(nullptr, L"Failed to initialize editor!", L"Error", MB_OK | MB_ICONERROR);
		return 1;
	}

	editor.Run();
	editor.Shutdown();

	return 0;
}