#include "Plugin.hpp"

static CESFlightStripBayPlugin* g_Plugin = NULL;

void __declspec(dllexport) EuroScopePlugInInit(EuroScopePlugIn::CPlugIn** ppPlugInInstance)
{
	g_Plugin = new CESFlightStripBayPlugin();
	*ppPlugInInstance = g_Plugin;
}

void __declspec(dllexport) EuroScopePlugInExit(void)
{
	delete g_Plugin;
	g_Plugin = NULL;
}
