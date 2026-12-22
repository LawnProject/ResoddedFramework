#if SEXY_USE_IMGUI

#include "ImGuiManager.h"
#include "ImGuiWindow.h"
#include "SexyAppBase.h"
#include "Window.h"
#if SEXY_USE_OPENGL
#include "OpenGL/OpenGLRenderer.h"
#endif
#if SEXY_USE_DIRECTX
#include "DirectX/DirectXRenderer.h"
#endif

using namespace Sexy;

ImGuiManager::ImGuiManager(SexyAppBase *theApp)
{
	mApp = theApp;
	mHasInitiated = false;
}

ImGuiManager::~ImGuiManager()
{
	Reset();
}

void ImGuiManager::Frame()
{
	switch (mApp->mRenderer->mBackend)
	{
#if SEXY_USE_OPENGL
	case RenderingBackend::BACKEND_OPENGL: {
		ImGui_ImplOpenGL3_NewFrame();
		break;
	}
#endif
#if SEXY_USE_DIRECTX
	case RenderingBackend::BACKEND_DIRECTX: {
		ImGui_ImplDX11_NewFrame();
		break;
	}
#endif
	}
	ImGui_ImplSDL3_NewFrame();

	ImGui::NewFrame();
	for (const auto &entry : mWindows)
	{
		if (!entry->mEnabled)
			continue;

		entry->Update();
	}
	ImGui::Render();
}

void ImGuiManager::Flush()
{
	switch (mApp->mRenderer->mBackend)
	{
#if SEXY_USE_OPENGL
	case RenderingBackend::BACKEND_OPENGL: {

		{
			ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
			ImGuiIO &io = ImGui::GetIO();
			if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
			{
				SDL_Window *aBKWindow = SDL_GL_GetCurrentWindow();
				SDL_GLContext aBKContext = SDL_GL_GetCurrentContext();

				ImGui::UpdatePlatformWindows();
				ImGui::RenderPlatformWindowsDefault();

				SDL_GL_MakeCurrent(aBKWindow, aBKContext);
			}
		}

		break;
	}
#endif
#if SEXY_USE_DIRECTX
	case RenderingBackend::BACKEND_DIRECTX: {

		{
			ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
			ImGuiIO &io = ImGui::GetIO();
			if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
			{
				ImGui::UpdatePlatformWindows();
				ImGui::RenderPlatformWindowsDefault();
			}
		}

		break;
	}
#endif
	}
}

void ImGuiManager::Reset()
{
	mHasInitiated = false;

	switch (mApp->mRenderer->mBackend)
	{
#if SEXY_USE_OPENGL
	case RenderingBackend::BACKEND_OPENGL: {
		ImGui_ImplOpenGL3_Shutdown();
		break;
	}
#endif
#if SEXY_USE_DIRECTX
	case RenderingBackend::BACKEND_DIRECTX: {
		ImGui_ImplDX11_Shutdown();
		break;
	}
#endif
	default:
		mApp->Popup("Error - Invalid backend was given to ImGui");
		break;
	}
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext();
}

void ImGuiManager::Init()
{
	if (mHasInitiated)
		Reset();
	ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
#if SEXY_USE_OPENGL
	if (mApp->mRenderer->mBackend == RenderingBackend::BACKEND_OPENGL)
		io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
#endif
#if SEXY_USE_DIRECTX
	if (mApp->mRenderer->mBackend == RenderingBackend::BACKEND_DIRECTX)
		io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
#endif
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
	(void)io;
	ImGui::StyleColorsDark();
	switch (mApp->mRenderer->mBackend)
	{
#if SEXY_USE_OPENGL
	case RenderingBackend::BACKEND_OPENGL: {
		{
			OpenGLRenderer *aRenderer = static_cast<OpenGLRenderer *>(mApp->mRenderer);
			ImGui_ImplSDL3_InitForOpenGL(mApp->mWindow->mInternalWindow, aRenderer->mContext);
			ImGui_ImplOpenGL3_Init();
			break;
		}
	}
#endif
#if SEXY_USE_DIRECTX
	case RenderingBackend::BACKEND_DIRECTX: {
		{
			DirectXRenderer *aRenderer = static_cast<DirectXRenderer *>(mApp->mRenderer);
			ImGui_ImplSDL3_InitForD3D(mApp->mWindow->mInternalWindow);
			ImGui_ImplDX11_Init(aRenderer->mDevice, aRenderer->mDeviceContext);
			break;
		}
	}
#endif
	default:
		mApp->Popup("Error - Invalid backend was given to ImGui");
		break;
	}
	mHasInitiated = true;
}

#endif