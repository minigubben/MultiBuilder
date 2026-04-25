#include "MultiBuilderModule.h"

#include "MultiBuilderHooks.h"

void FMultiBuilderModule::StartupModule()
{
	if (!WITH_EDITOR)
	{
		FMultiBuilderHooks::Register();
	}
}

IMPLEMENT_GAME_MODULE(FMultiBuilderModule, MultiBuilder);

