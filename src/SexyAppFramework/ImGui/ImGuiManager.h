#pragma once
#if SEXY_USE_IMGUI

#include <vector>
#include <imgui/imgui.h>
#include <imgui/imgui_impl_sdl3.h>
#if SEXY_USE_OPENGL
#include <imgui/imgui_impl_opengl3.h>
#endif
#if SEXY_USE_DIRECTX
#include <imgui/imgui_impl_dx11.h>
#endif

namespace Sexy
{

class SexyAppBase;
class ImGuiWindow;

class ImGuiManager
{
  public:
	ImGuiManager(SexyAppBase *theApp);
	~ImGuiManager();
	void Reset();
	void Frame();
	void Flush();

	void Init();

  public:
	std::vector<ImGuiWindow *> mWindows;
	bool mHasInitiated;

  private:
	SexyAppBase *mApp;
};

} // namespace Sexy

#endif