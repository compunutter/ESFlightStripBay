// Starts the stand-in for EuroScope, which has to be a DLL of the name that plugins ask for.
#include <windows.h>

#include <cstdio>

int main(int count, char** arguments)
{
	const HMODULE fake = LoadLibraryA("EuroScopePlugInDll.dll");
	const auto run = fake == NULL ? NULL : reinterpret_cast<int (*)(int, char**)>(GetProcAddress(fake, "Run"));
	if (run == NULL)
		return std::puts("The stand-in for EuroScope is missing"), 2;
	return run(count, arguments);
}
