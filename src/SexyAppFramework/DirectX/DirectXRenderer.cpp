#if SEXY_USE_DIRECTX

// Confused?
// here: https://rastertek.com/tutdx11win10.html
// Most of this is just adapted from here lol

#include "DirectXRenderer.h"
#include "Window.h"
#include "SexyAppBase.h"

using namespace Sexy;

int DirectXRenderer::gDirectXTextureCount = 0;
uint64_t DirectXRenderer::gDirectUsedMemoryCount = 0;

DirectXTextureData::DirectXTextureData()
{
}

void DirectXTextureData::ReleaseTextures()
{
}

void DirectXTextureData::CreateTextures(MemoryImage *theImage, void *theRendererData)
{
}

void DirectXTextureData::CheckCreateTextures(MemoryImage *theImage, void *theRendererData)
{
}

DirectXRenderer::DirectXRenderer(SexyAppBase *theApp) : Renderer(theApp)
{
	mCurrentBackend = RenderingBackend::BACKEND_DIRECTX;

	mSwapChain = nullptr;
	mDevice = nullptr;
	mDeviceContext = nullptr;
	mRenderTargetView = nullptr;
}

DirectXRenderer::~DirectXRenderer()
{
}

Shader *DirectXRenderer::CreateShader(const std::string &theVertShader, const std::string &theFragShader)
{
	return nullptr;
}

void DirectXRenderer::DeleteShader(Shader *theShader)
{
}

uint32_t *DirectXRenderer::CaptureFrameBuffer()
{
	return nullptr;
}

void DirectXRenderer::Cleanup()
{
	if (mSwapChain)
	{
		mSwapChain->SetFullscreenState(false, nullptr);
	}

	if (mRenderTargetView)
	{
		mRenderTargetView->Release();
		mRenderTargetView = 0;
	}

	if (mDeviceContext)
	{
		mDeviceContext->Release();
		mDeviceContext = 0;
	}

	if (mDevice)
	{
		mDevice->Release();
		mDevice = 0;
	}

	if (mSwapChain)
	{
		mSwapChain->Release();
		mSwapChain = 0;
	}
}

bool DirectXRenderer::Flush()
{
	float color[4];

	color[0] = 0.0f;
	color[1] = 0.0f;
	color[2] = 0.0f;
	color[3] = 1.0f;

	mDeviceContext->ClearRenderTargetView(mRenderTargetView, color);

	mSwapChain->Present(mApp->mWaitForVSync ? 1 : 0,  mApp->mIsWindowed ? DXGI_PRESENT_ALLOW_TEARING: 0);

	return true;
}

void DirectXRenderer::SetVideoOnlyDraw(bool videoOnly)
{
}

void DirectXRenderer::Remove3DData(MemoryImage *theImage)
{
}

void DirectXRenderer::Prepare()
{
}

void DirectXRenderer::End()
{
}

void DirectXRenderer::DeleteTexture(void *theTexture)
{
}

void *DirectXRenderer::CreateTexture(
    void *thePixels, int theWidth, int theHeight, RawPixelFormat thePixelFormat, int theAlignment)
{
	return nullptr;
}

RenderingInfo DirectXRenderer::GetRenderingInfo()
{
	return RenderingInfo();
}

void DirectXRenderer::UpdateViewport()
{
}

bool DirectXRenderer::Init()
{
	DXGI_SWAP_CHAIN_DESC aSwapChainDesc;
	ZeroMemory(&aSwapChainDesc, sizeof(aSwapChainDesc));

	aSwapChainDesc.BufferCount = 1;

	aSwapChainDesc.BufferDesc.Width = mWidth;
	aSwapChainDesc.BufferDesc.Height = mHeight;
	aSwapChainDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

	if (mApp->mWaitForVSync)
	{
		SDL_DisplayID aPrimaryDisplay = SDL_GetPrimaryDisplay();
		const SDL_DisplayMode *aMode = SDL_GetCurrentDisplayMode(aPrimaryDisplay);

		aSwapChainDesc.BufferDesc.RefreshRate.Numerator = aMode->refresh_rate_numerator;
		aSwapChainDesc.BufferDesc.RefreshRate.Denominator = aMode->refresh_rate_denominator;
	}
	else
	{
		aSwapChainDesc.BufferDesc.RefreshRate.Numerator = 0;
		aSwapChainDesc.BufferDesc.RefreshRate.Denominator = 1;
	}

    aSwapChainDesc.OutputWindow = mApp->mWindow->GetHWND();

	aSwapChainDesc.SampleDesc.Count = 1;
	aSwapChainDesc.SampleDesc.Quality = 0;

	aSwapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;

	aSwapChainDesc.Windowed = mApp->mIsWindowed;

	aSwapChainDesc.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
	aSwapChainDesc.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;

	aSwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

	aSwapChainDesc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

	D3D_FEATURE_LEVEL aFeatureLevel = D3D_FEATURE_LEVEL_11_0;
	HRESULT hr = D3D11CreateDeviceAndSwapChain(
	    NULL,
	    D3D_DRIVER_TYPE_HARDWARE,
	    NULL,
	    0,
	    &aFeatureLevel,
	    1,
	    D3D11_SDK_VERSION,
	    &aSwapChainDesc,
	    &mSwapChain,
	    &mDevice,
	    NULL,
	    &mDeviceContext);

	if (FAILED(hr))
	{
		printf("Failed to create D3D11 device and swap chain!\n");
		return false;
	}

	ID3D11Texture2D *aBackBufferPtr = nullptr;

	hr = mSwapChain->GetBuffer(
	    0,
	    __uuidof(ID3D11Texture2D),
	    (void **)&aBackBufferPtr);

	if (FAILED(hr))
	{
		printf("Failed to retrieve swap chain backbuffer!\n");
		return false;
	}

	hr = mDevice->CreateRenderTargetView(
	    aBackBufferPtr,
	    nullptr,
	    &mRenderTargetView);

	aBackBufferPtr->Release();

	if (FAILED(hr))
	{
		printf("Failed to create render target view!\n");
		return false;
	}

    mViewport.Width = (float)mWidth;
	mViewport.Height = (float)mHeight;
	mViewport.MinDepth = 0.0f;
	mViewport.MaxDepth = 1.0f;
	mViewport.TopLeftX = 0.0f;
	mViewport.TopLeftY = 0.0f;

	mDeviceContext->RSSetViewports(1, &mViewport);


	mOrthoMatrix = XMMatrixOrthographicLH((float)mWidth, (float)mHeight, -1.0f, 1.0f);

	return true;
}

RendererError DirectXRenderer::UpdateVSync()
{
	return RendererError();
}

bool DirectXRenderer::CreateImageTexture(MemoryImage *theImage)
{
	return false;
}

bool DirectXRenderer::RecoverBits(MemoryImage *theImage)
{
	return false;
}

uint32_t *DirectXRenderer::GetBitsFromTexture(void *theTexture, int theWidth, int theHeight)
{
	return nullptr;
}

void DirectXRenderer::Blt(Image *theImage,
                          float theX,
                          float theY,
                          const Rect &theSrcRect,
                          const Color &theColor,
                          int theDrawMode,
                          bool linearFilter)
{
}

void DirectXRenderer::BltClipF(Image *theImage,
                               float theX,
                               float theY,
                               const Rect &theSrcRect,
                               const Rect &theClipRect,
                               const Color &theColor,
                               int theDrawMode)
{
}

void DirectXRenderer::BltMirror(Image *theImage,
                                float theX,
                                float theY,
                                const Rect &theSrcRect,
                                const Color &theColor,
                                int theDrawMode,
                                bool linearFilter)
{
}

void DirectXRenderer::StretchBlt(Image *theImage,
                                 const Rect &theDestRect,
                                 const Rect &theSrcRect,
                                 const Rect &theClipRect,
                                 const Color &theColor,
                                 int theDrawMode,
                                 bool fastStretch,
                                 bool mirror)
{
}

void DirectXRenderer::BltRotated(Image *theImage,
                                 float theX,
                                 float theY,
                                 const Rect &theClipRect,
                                 const Color &theColor,
                                 int theDrawMode,
                                 double theRot,
                                 float theRotCenterX,
                                 float theRotCenterY,
                                 const Rect &theSrcRect)
{
}

void DirectXRenderer::BltTransformed(Image *theImage,
                                     const Rect &theClipRect,
                                     const Color &theColor,
                                     int theDrawMode,
                                     const Rect &theSrcRect,
                                     const SexyMatrix3 &theTransform,
                                     bool linearFilter,
                                     float theX,
                                     float theY,
                                     bool center)
{
}

void DirectXRenderer::DrawLine(
    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode)
{
}

void DirectXRenderer::FillRect(const Rect &theRect, const Color &theColor, int theDrawMode)
{
}

void DirectXRenderer::DrawTriangle(
    const TriVertex &p1, const TriVertex &p2, const TriVertex &p3, const Color &theColor, int theDrawMode)
{
}

void DirectXRenderer::DrawTriangleTex(const TriVertex &p1,
                                      const TriVertex &p2,
                                      const TriVertex &p3,
                                      const Color &theColor,
                                      int theDrawMode,
                                      Image *theTexture,
                                      bool blend)
{
}

void DirectXRenderer::DrawTrianglesTex(const TriVertex theVertices[][3],
                                       int theNumTriangles,
                                       const Color &theColor,
                                       int theDrawMode,
                                       Image *theTexture,
                                       float tx,
                                       float ty,
                                       bool blend)
{
}

void DirectXRenderer::DrawTrianglesTexStrip(const TriVertex theVertices[],
                                            int theNumTriangles,
                                            const Color &theColor,
                                            int theDrawMode,
                                            Image *theTexture,
                                            float tx,
                                            float ty,
                                            bool blend)
{
}

void DirectXRenderer::FillPoly(const Point theVertices[],
                               int theNumVertices,
                               const Rect &theClipRect,
                               const Color &theColor,
                               int theDrawMode,
                               int tx,
                               int ty)
{
}

void DirectXRenderer::BltRawTexture(void *theTexture,
                                    int theTexWidth,
                                    int theTexHeight,
                                    const Rect &theDestRect,
                                    const Rect &theSrcRect,
                                    const Rect &theClipRect,
                                    const Color &theColor,
                                    int theDrawMode)
{
}

bool DirectXRenderer::TestDirectX(SDL_Window *theWindow)
{
	return true;
}

#endif