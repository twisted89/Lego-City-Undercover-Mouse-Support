#include <windows.h>

#include <MinHook.h>

#include "../game/FreeRunTimerHooks.h"

#include <cstdio>

int wmain(int argc, wchar_t** argv)
{
	if (argc != 2)
	{
		return 1;
	}

	// Map the supported executable as an inert image. DONT_RESOLVE_DLL_REFERENCES
	// prevents game startup while retaining the exact code bytes MinHook must decode.
	const HMODULE image = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
	if (image == nullptr || MH_Initialize() != MH_OK)
	{
		std::fputs("Cannot initialize the native Free Run hook fixture.\n", stderr);
		if (image != nullptr)
		{
			FreeLibrary(image);
		}
		return 2;
	}

	const auto moduleBase = reinterpret_cast<std::uintptr_t>(image);
	MH_STATUS status = lcu_free_run::PrepareHooks(moduleBase, 2.0f);
	if (status == MH_OK)
	{
		status = lcu_free_run::EnableHooks();
	}

	// Uninitialize before releasing callback pointers, matching production
	// teardown and ensuring no enabled trampoline can reference unloaded test code.
	const MH_STATUS cleanup = MH_Uninitialize();
	lcu_free_run::ReleaseHooks();
	FreeLibrary(image);
	if (status != MH_OK || cleanup != MH_OK)
	{
		std::fprintf(stderr, "Native Free Run hooks failed: setup=%s cleanup=%s\n",
			MH_StatusToString(status), MH_StatusToString(cleanup));
		return 3;
	}

	std::puts("FreeRunTimerNativeTests passed");
	return 0;
}
