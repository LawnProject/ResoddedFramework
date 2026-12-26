#if SEXY_USE_DIRECTX

// Confused?
// here: https://rastertek.com/tutdx11win10.html
// Most of this is just adapted from here lol

#include "DirectXRenderer.h"
#include "DirectXShader.h"
#include "DirectXImage.h"
#include "Window.h"
#include "TriVertex.h"
#include "SysFont.h"
#include "SexyAppBase.h"
#if SEXY_USE_IMGUI
#include "ImGui/ImGuiManager.h"
#endif
#include <dxgi1_5.h>

using namespace Sexy;

int DirectXRenderer::gDirectXTextureCount = 0;
uint64_t DirectXRenderer::gDirectUsedMemoryCount = 0;

DirectXTextureData::DirectXTextureData(ID3D11Device *theDevice, ID3D11DeviceContext *theContext)
{
	mDevice = theDevice;
	mDeviceContext = theContext;
	mTexture = nullptr;
	mTextureView = nullptr;
}

void DirectXTextureData::ReleaseTextures()
{
	if (!mIsTarget) // DirectXImage deletes targets
	{
		if (mTexture)
		{
			mTexture->Release();
			mTexture = nullptr;
			Renderer::gTextureCount--;
			Renderer::gUsedMemoryCount -= mTexMemSize;
		}
		if (mTextureView)
		{
			mTextureView->Release();
			mTextureView = nullptr;
		}
	}

}

void DirectXTextureData::CreateTextures(MemoryImage *theImage)
{
	theImage->DeleteSWBuffers(); // we don't need the software buffers anymore
	theImage->CommitBits();

	bool createTexture = false;

	// recreate only if the WIDTH and HEIGHT changed!!! We can just update the pixels if it's the same size
	if (mWidth != theImage->mWidth || mHeight != theImage->mHeight)
	{
		ReleaseTextures();
		createTexture = true;
	}
	mIsTarget = false;

	DirectXImage *aNativeImage = dynamic_cast<DirectXImage *>(theImage);
	if (aNativeImage != nullptr && aNativeImage->mRenderTexture)
	{
		createTexture = false;
		mTexture = aNativeImage->mRenderTexture;
		mTextureView = aNativeImage->mRenderTextureShaderView;
		mIsTarget = true;
	}

	int aWidth = theImage->GetWidth();
	int aHeight = theImage->GetHeight();
	if (createTexture)
	{
		D3D11_TEXTURE2D_DESC aTextureDesc = {};
		aTextureDesc.Height = aHeight;
		aTextureDesc.Width = aWidth;
		aTextureDesc.MipLevels = 1;
		aTextureDesc.ArraySize = 1;
		aTextureDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		aTextureDesc.SampleDesc.Count = 1;
		aTextureDesc.SampleDesc.Quality = 0;
		aTextureDesc.Usage = D3D11_USAGE_DEFAULT;
		aTextureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		aTextureDesc.CPUAccessFlags = 0;
		aTextureDesc.MiscFlags = 0;

		HRESULT hr = mDevice->CreateTexture2D(&aTextureDesc, NULL, &mTexture);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - DirectX CreateTexture2D failed\n");
			return;
		}
		int thePitch = aWidth * sizeof(uint32_t);
		mDeviceContext->UpdateSubresource(mTexture, 0, NULL, theImage->GetBits(), thePitch * sizeof(unsigned char), 0);

		D3D11_SHADER_RESOURCE_VIEW_DESC aShaderResourceDesc = {};
		aShaderResourceDesc.Format = aTextureDesc.Format;
		aShaderResourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		aShaderResourceDesc.Texture2D.MostDetailedMip = 0;
		aShaderResourceDesc.Texture2D.MipLevels = 1;

		hr = mDevice->CreateShaderResourceView(mTexture, &aShaderResourceDesc, &mTextureView);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - DirectX CreateShaderResourceView failed\n");
			return;
		}
		Renderer::gTextureCount++;
		mTexMemSize = aWidth * aHeight * sizeof(uint32_t);
		Renderer::gUsedMemoryCount += mTexMemSize;
	}
	else if (mBitsChangedCount != theImage->mBitsChangedCount && !mIsTarget)
	{
		void *aBits = theImage->GetBits();
		if (aBits)
		{
			mDeviceContext->UpdateSubresource(mTexture, 0, NULL, aBits, (mWidth * sizeof(uint32_t)) * sizeof(unsigned char), 0);
		}
		else
		{
			printf("[SexyAppFramework] - Tried to update GPU pixels of an image with no bits\n");
		}
	}

	mWidth = theImage->mWidth;
	mHeight = theImage->mHeight;
	mBitsChangedCount = theImage->mBitsChangedCount;
	mTexMemSize = mWidth * mHeight * 4;
}

void DirectXTextureData::CheckCreateTextures(MemoryImage *theImage)
{
	if (mTexture)
	{
		if (mWidth != theImage->mWidth || mHeight != theImage->mHeight || mBitsChangedCount != theImage->mBitsChangedCount)
			CreateTextures(theImage);
		return;
	}
	CreateTextures(theImage);
}

DirectXRenderer::DirectXRenderer(SexyAppBase *theApp) : Renderer(theApp)
{
	mBackend = RenderingBackend::BACKEND_DIRECTX;

	mSwapChain = nullptr;
	mDevice = nullptr;
	mDeviceContext = nullptr;
	mRenderView = nullptr;
	mDepthDisabledStencilState = nullptr;
	mRasterState = nullptr;
	mVertexBuffer = nullptr;
	mIndexBuffer = nullptr;
	mDebugger = nullptr;
	ZeroMemory(mSamplerArray, sizeof(mSamplerArray));
}

DirectXRenderer::~DirectXRenderer()
{
}

Shader *DirectXRenderer::CreateShader()
{
	return new DirectXShader(this);
}

void DirectXRenderer::DeleteShader(Shader *theShader)
{
	if (theShader)
		delete (DirectXShader *)theShader;
}

uint32_t *DirectXRenderer::CaptureFrameBuffer()
{
	D3D11_TEXTURE2D_DESC aStageDesc = {};
	aStageDesc.Height = mHeight;
	aStageDesc.Width = mWidth;
	aStageDesc.MipLevels = 1;
	aStageDesc.ArraySize = 1;
	aStageDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	aStageDesc.SampleDesc.Count = 1;
	aStageDesc.SampleDesc.Quality = 0;
	aStageDesc.Usage = D3D11_USAGE_STAGING;
	aStageDesc.BindFlags = 0;
	aStageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	aStageDesc.MiscFlags = 0;

	ID3D11Texture2D *aStageTex;
	HRESULT hr = mDevice->CreateTexture2D(&aStageDesc, nullptr, &aStageTex);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create Staging Texture to parse bits from GPU Texture\n");
		return nullptr;
	}

	mDeviceContext->CopyResource(aStageTex, mRenderTexture);
	D3D11_MAPPED_SUBRESOURCE aMap{};
	hr = mDeviceContext->Map(aStageTex, 0, D3D11_MAP_READ, 0, &aMap);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create map GPU pixels to CPU Texture\n");
		aStageTex->Release();
		return nullptr;
	}
	uint32_t *aGPUBits = new uint32_t[mWidth * mHeight];
	size_t aRowBytes = mWidth * sizeof(uint32_t);
	uint8_t *aSrc = static_cast<uint8_t *>(aMap.pData);
	uint8_t *aDest = reinterpret_cast<uint8_t *>(aGPUBits);

	for (UINT y = 0; y < mHeight; ++y)
	{
		memcpy(aDest + y * aRowBytes, aSrc + y * aMap.RowPitch, aRowBytes);
	}

	mDeviceContext->Unmap(aStageTex, 0);
	aStageTex->Release();

	return aGPUBits;
}

void DirectXRenderer::Cleanup()
{
	if (mScreenImage)
		delete (DirectXImage *)mScreenImage;
	mScreenImage = nullptr;

	ImageSet::iterator anItr;
	for (anItr = mImageSet.begin(); anItr != mImageSet.end(); ++anItr)
	{
		MemoryImage *anImage = *anItr;


		DirectXImage *anNativeImage = dynamic_cast<DirectXImage *>(anImage);
		if (anNativeImage != nullptr)
			anNativeImage->DeleteSurface();
		DirectXTextureData *aTexData = (DirectXTextureData *)anImage->mGPUData;
		if (aTexData)
		{
			if (aTexData->mTexture)
				aTexData->mTexture->Release();
			if (aTexData->mTextureView)
				aTexData->mTextureView->Release();
			delete aTexData;
			anImage->mGPUData = nullptr;
		}
	}

	std::set<SysFont *>::iterator anFontItr;
	for (anFontItr = mSysFonts.begin(); anFontItr != mSysFonts.end(); ++anFontItr)
	{
		SysFont *aFont = *anFontItr;

		aFont->Reinit();
	}

	mImageSet.clear();
	mCommandBuffer.clear();
	if (mDepthDisabledStencilState)
	{
		mDepthDisabledStencilState->Release();
		mDepthDisabledStencilState = nullptr;
	}

	if (mRasterState)
	{
		mRasterState->Release();
		mRasterState = nullptr;
	}

	for (const auto &sampler : mSamplers)
	{
		sampler.second.mLinearSampler->Release();
		sampler.second.mPointSampler->Release();
	}
	mSamplers.clear();

	for (const auto &blend : mBlendStates)
	{
		blend.second->Release();
	}
	mBlendStates.clear();

	if (mVertexBuffer)
	{
		mVertexBuffer->Release();
		mVertexBuffer = nullptr;
	}

	if (mIndexBuffer)
	{
		mIndexBuffer->Release();
		mIndexBuffer = nullptr;
	}

	if (mRenderTexture)
	{
		mRenderTexture->Release();
		mRenderTexture = nullptr;
	}

	if (mRenderTextureShaderView)
	{
		mRenderTextureShaderView->Release();
		mRenderTextureShaderView = nullptr;
	}

	if (mRenderTargetView)
	{
		mRenderTargetView->Release();
		mRenderTargetView = nullptr;
	}

	if (mSwapChain)
	{
		mSwapChain->SetFullscreenState(false, nullptr);
	}

	if (mRenderView)
	{
		mRenderView->Release();
		mRenderView = nullptr;
	}

	#if DEBUG
	if (mDebugger)
	{
		mDebugger->Release();
		mDebugger = nullptr;
	}
	#endif

	if (mDeviceContext)
	{
		mDeviceContext->Release();
		mDeviceContext = nullptr;
	}

	if (mDevice)
	{
		mDevice->Release();
		mDevice = nullptr;
	}

	if (mSwapChain)
	{
		mSwapChain->Release();
		mSwapChain = nullptr;
	}
}

void DirectXRenderer::SetVideoOnlyDraw(bool videoOnly)
{
	if (mScreenImage)
		delete (DirectXImage *)mScreenImage;
	mScreenImage = nullptr;
	mScreenImage = new DirectXImage(this);
	mScreenImage->Create(mWidth, mHeight);
	mScreenImage->mWidth = mWidth;
	mScreenImage->mHeight = mHeight;
	mScreenImage->SetImageMode(false, false);
}

void DirectXRenderer::Remove3DData(MemoryImage *theImage)
{
	if (theImage->mGPUData != nullptr)
	{
		delete (DirectXTextureData *)theImage->mGPUData;
		theImage->mGPUData = nullptr;

		auto aLock = std::scoped_lock(mCritSect); // Make images thread safe
		mImageSet.erase(theImage);
	}
}

bool DirectXRenderer::Init()
{
	if (mSceneBegun)
		Cleanup();

	DXGI_SWAP_CHAIN_DESC aSwapChainDesc = {};
	ZeroMemory(&aSwapChainDesc, sizeof(aSwapChainDesc));

	aSwapChainDesc.BufferCount = 2;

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

	aSwapChainDesc.Windowed = true;

	aSwapChainDesc.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;

	aSwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	aSwapChainDesc.BufferDesc.Scaling = DXGI_MODE_SCALING_CENTERED;
	aSwapChainDesc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

	UINT aCreateDeviceFlags = 0;
#ifdef _DEBUG
	aCreateDeviceFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

	D3D_FEATURE_LEVEL aFeatureLevel = D3D_FEATURE_LEVEL_11_0;
	HRESULT hr = D3D11CreateDeviceAndSwapChain(
	    NULL,
	    D3D_DRIVER_TYPE_HARDWARE,
	    NULL,
	    aCreateDeviceFlags,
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
		printf("[SexyAppFramework] - Failed to create D3D11 device and swap chain!\n");
		return false;
	}
	#if DEBUG
	if (SUCCEEDED(mDevice->QueryInterface(__uuidof(ID3D11Debug), (void **)&mDebugger)))
	{
		printf("[SexyAppFramework] - Debug build detected, obtaining DirectX Debug Object\n");
	}
	#endif

	IDXGIDevice *aDXGIDevice = nullptr;
	if (SUCCEEDED(mDevice->QueryInterface(__uuidof(IDXGIDevice), (void **)&aDXGIDevice)))
	{
		IDXGIAdapter *aDXGIAdapter = nullptr;
		if (SUCCEEDED(aDXGIDevice->GetParent(__uuidof(IDXGIAdapter), (void **)&aDXGIAdapter)))
		{
			IDXGIFactory *aDXGIFactory = nullptr;
			if (SUCCEEDED(aDXGIAdapter->GetParent(__uuidof(IDXGIFactory), (void **)&aDXGIFactory)))
			{
				aDXGIFactory->MakeWindowAssociation(aSwapChainDesc.OutputWindow, DXGI_MWA_NO_ALT_ENTER);
				aDXGIFactory->Release();
			}
			aDXGIAdapter->Release();
		}
		aDXGIDevice->Release();
	}

	ID3D11Texture2D *aBackBufferPtr = nullptr;

	hr = mSwapChain->GetBuffer(
	    0,
	    __uuidof(ID3D11Texture2D),
	    (void **)&aBackBufferPtr);

	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to retrieve swap chain backbuffer!\n");
		Cleanup();
		return false;
	}

	hr = mDevice->CreateRenderTargetView(
	    aBackBufferPtr,
	    nullptr,
	    &mRenderView);

	aBackBufferPtr->Release();

	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create render target view!\n");
		Cleanup();
		return false;
	}

	D3D11_DEPTH_STENCIL_DESC aDepthDisabledStencilDesc = {};

	ZeroMemory(&aDepthDisabledStencilDesc, sizeof(aDepthDisabledStencilDesc));

	aDepthDisabledStencilDesc.DepthEnable = false;
	aDepthDisabledStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
	aDepthDisabledStencilDesc.DepthFunc = D3D11_COMPARISON_LESS;
	aDepthDisabledStencilDesc.StencilEnable = true;
	aDepthDisabledStencilDesc.StencilReadMask = 0xFF;
	aDepthDisabledStencilDesc.StencilWriteMask = 0xFF;
	aDepthDisabledStencilDesc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
	aDepthDisabledStencilDesc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_INCR;
	aDepthDisabledStencilDesc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
	aDepthDisabledStencilDesc.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
	aDepthDisabledStencilDesc.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
	aDepthDisabledStencilDesc.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_DECR;
	aDepthDisabledStencilDesc.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
	aDepthDisabledStencilDesc.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;

	hr = mDevice->CreateDepthStencilState(&aDepthDisabledStencilDesc, &mDepthDisabledStencilState);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the depth disabled stencil buffer (aka the 2D rendering part)\n");
		Cleanup();
		return false;
	}
	mDeviceContext->OMSetDepthStencilState(mDepthDisabledStencilState, 1);

	D3D11_RASTERIZER_DESC aRasterDesc = {};
	aRasterDesc.AntialiasedLineEnable = false; //TODO: figure out AA lines and non-AA lines at the same time
	aRasterDesc.CullMode = D3D11_CULL_NONE;
	aRasterDesc.DepthBias = 0;
	aRasterDesc.DepthBiasClamp = 0.0f;
	aRasterDesc.DepthClipEnable = true;
	aRasterDesc.FillMode = D3D11_FILL_SOLID;
	aRasterDesc.FrontCounterClockwise = false;
	aRasterDesc.MultisampleEnable = false;
	aRasterDesc.ScissorEnable = true;
	aRasterDesc.SlopeScaledDepthBias = 0.0f;

	hr = mDevice->CreateRasterizerState(&aRasterDesc, &mRasterState);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the raster state\n");
		Cleanup();
		return false;
	}
	D3D11_BUFFER_DESC aVertexBufferDesc = {};
	aVertexBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
	aVertexBufferDesc.ByteWidth = sizeof(DXVertex) * MAX_VERTICES;
	aVertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	aVertexBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	aVertexBufferDesc.MiscFlags = 0;
	hr = mDevice->CreateBuffer(&aVertexBufferDesc, nullptr, &mVertexBuffer);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the vertex buffer\n");
		Cleanup();
		return false;
	}

	D3D11_BUFFER_DESC anIndexBufferDesc = {};
	anIndexBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
	anIndexBufferDesc.ByteWidth = sizeof(uint32_t) * MAX_INDICES;
	anIndexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
	anIndexBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	anIndexBufferDesc.MiscFlags = 0;
	hr = mDevice->CreateBuffer(&anIndexBufferDesc, nullptr, &mIndexBuffer);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the index buffer\n");
		Cleanup();
		return false;
	}
	D3D11_TEXTURE2D_DESC aRenderTextureDesc = {};
	aRenderTextureDesc.Height = mHeight;
	aRenderTextureDesc.Width = mWidth;
	aRenderTextureDesc.MipLevels = 1;
	aRenderTextureDesc.ArraySize = 1;
	aRenderTextureDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	aRenderTextureDesc.SampleDesc.Count = 1;
	aRenderTextureDesc.SampleDesc.Quality = 0;
	aRenderTextureDesc.Usage = D3D11_USAGE_DEFAULT;
	aRenderTextureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	aRenderTextureDesc.CPUAccessFlags = 0;
	aRenderTextureDesc.MiscFlags = 0;

	hr = mDevice->CreateTexture2D(&aRenderTextureDesc, NULL, &mRenderTexture);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the DirectX Render Texture\n");
		Cleanup();
		return false;
	}

	hr = mDevice->CreateShaderResourceView(mRenderTexture, nullptr, &mRenderTextureShaderView);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the DirectX Render Texture View\n");
		Cleanup();
		return false;
	}

	hr = mDevice->CreateRenderTargetView(mRenderTexture, nullptr, &mRenderTargetView);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the DirectX Render Target View\n");
		Cleanup();
		return false;
	}

	D3D11_SAMPLER_DESC aSamplerDesc = {};
	aSamplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	aSamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	aSamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	aSamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	aSamplerDesc.MipLODBias = 0.0f;
	aSamplerDesc.MaxAnisotropy = 1;
	aSamplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
	aSamplerDesc.MinLOD = 0;
	aSamplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
	hr = mDevice->CreateSamplerState(&aSamplerDesc, &mSamplers[UV_CLAMP].mLinearSampler);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the clamp linear sampler\n");
		Cleanup();
		return false;
	}

	aSamplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	hr = mDevice->CreateSamplerState(&aSamplerDesc, &mSamplers[UV_CLAMP].mPointSampler);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the clamp point sampler\n");
		Cleanup();
		return false;
	}

	aSamplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	aSamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	aSamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	aSamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	hr = mDevice->CreateSamplerState(&aSamplerDesc, &mSamplers[UV_WRAP].mLinearSampler);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the linear wrap sampler\n");
		Cleanup();
		return false;
	}

	aSamplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	hr = mDevice->CreateSamplerState(&aSamplerDesc, &mSamplers[UV_WRAP].mPointSampler);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the point wrap sampler\n");
		Cleanup();
		return false;
	}
	D3D11_BLEND_DESC aBlendStateDesc = {};
	aBlendStateDesc.AlphaToCoverageEnable = FALSE;
	aBlendStateDesc.IndependentBlendEnable = FALSE;
	aBlendStateDesc.RenderTarget[0].BlendEnable = TRUE;
	aBlendStateDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
	aBlendStateDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
	aBlendStateDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	aBlendStateDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	aBlendStateDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
	aBlendStateDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	aBlendStateDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	ID3D11BlendState *aBlendState;
	hr = mDevice->CreateBlendState(&aBlendStateDesc, &aBlendState);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed To create normal blend state\n");
		Cleanup();
		return false;
	}
	mBlendStates[BLENDMODE_NORMAL] = aBlendState;
	aBlendStateDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
	aBlendStateDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
	aBlendStateDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	aBlendStateDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
	aBlendStateDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
	aBlendStateDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	hr = mDevice->CreateBlendState(&aBlendStateDesc, &aBlendState);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed To create additive blend state\n");
		Cleanup();
		return false;
	}
	mBlendStates[BLENDMODE_ADD] = aBlendState;
	aBlendStateDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR;
	aBlendStateDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
	aBlendStateDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	aBlendStateDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
	aBlendStateDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
	aBlendStateDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	hr = mDevice->CreateBlendState(&aBlendStateDesc, &aBlendState);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed To create multiply blend state\n");
		Cleanup();
		return false;
	}
	mBlendStates[BLENDMODE_MULTIPLY] = aBlendState;

	mViewport.Width = (float)mWidth;
	mViewport.Height = (float)mHeight;
	mViewport.MinDepth = 0.0f;
	mViewport.MaxDepth = 1.0f;
	mViewport.TopLeftX = 0.0f;
	mViewport.TopLeftY = 0.0f;

	mDeviceContext->RSSetViewports(1, &mViewport);

	mProjectionMatrix = XMMatrixOrthographicOffCenterLH(0.0f, (float)mWidth, (float)mHeight, 0.0f, -1.0f, 1.0f);

	mDefaultShader = CreateShader();
	mDefaultShader->AttachStage(STAGE_VERTEX, gDefaultVertexShader);
	mDefaultShader->AttachStage(STAGE_FRAGMENT, gDefaultFragmentShader);
	if (!mDefaultShader->Finalize())
	{
		printf("[SexyAppFramework] - Failed to compile the DirectX default shaders\n");
		DeleteShader(mDefaultShader);
		Cleanup();
		return false;
	}
	float aClearColor[4] = { 0, 0, 0, 1 };

	mDeviceContext->ClearRenderTargetView(mRenderView, aClearColor);

	mSceneBegun = true;
	mTriedToSetVSync = true; // can't really check
	Resize();
	SetVideoOnlyDraw(false);

	return true;
}

void DirectXRenderer::Prepare()
{
	ID3D11ShaderResourceView *aNull = nullptr;
	mDeviceContext->PSSetShaderResources(0, 1, &aNull);
	mDeviceContext->OMSetRenderTargets(1, &mRenderTargetView, nullptr);
	mDeviceContext->RSSetViewports(1, &mViewport);
	mDeviceContext->RSSetState(mRasterState);
}

bool DirectXRenderer::Flush()
{
	if (mApp->mRenderHighResolution)
	{
		mDeviceContext->OMSetRenderTargets(1, &mRenderView, nullptr);
		mDeviceContext->RSSetViewports(1, &mViewport);
	}
	DirectXShader *theShader = (DirectXShader *)mDefaultShader;
	SexyMatrix4 aMat;
	memcpy(aMat.m, mProjectionMatrix.r, sizeof(aMat.m)); // to not create extra overrides
	theShader->SetValue("uProjection", aMat);
	mDeviceContext->IASetInputLayout(theShader->mLayout);

	mDeviceContext->VSSetShader(theShader->mVertexShader, NULL, 0);
	mDeviceContext->PSSetShader(theShader->mPixelShader, NULL, 0);

	for (const auto &command : mCommandBuffer)
	{
		if (theShader != command.mShader)
		{
			theShader = command.mShader;
			theShader->SetValue("uProjection", aMat);
			mDeviceContext->IASetInputLayout(theShader->mLayout);

			mDeviceContext->VSSetShader(theShader->mVertexShader, NULL, 0);
			mDeviceContext->PSSetShader(theShader->mPixelShader, NULL, 0);
		}

		if (command.mHasClipRect)
		{
			if (mApp->mRenderHighResolution)
			{
				float scaleX = (float)mPresentationRect.mWidth / mWidth;
				float scaleY = (float)mPresentationRect.mHeight / mHeight;

				int sX = (int)(command.mClipRect.mX * scaleX);
				int sY = (int)(command.mClipRect.mY * scaleY);
				int sW = (int)(command.mClipRect.mWidth * scaleX);
				int sH = (int)(command.mClipRect.mHeight * scaleY);
				D3D11_RECT aNativeRect = { mPresentationRect.mX + sX, mPresentationRect.mY + sY, mPresentationRect.mX + sX + sW, mPresentationRect.mX + sY + sH };
				mDeviceContext->RSSetScissorRects(1, &aNativeRect);
			}
			else
			{
				D3D11_RECT aNativeRect = { command.mClipRect.mX, command.mClipRect.mY, command.mClipRect.mX + command.mClipRect.mWidth, command.mClipRect.mY + command.mClipRect.mHeight };
				mDeviceContext->RSSetScissorRects(1, &aNativeRect);
			}
		}
		else
		{
			D3D11_RECT aScreenRect = { 0, 0, mWidth, mHeight };
			if (mApp->mRenderHighResolution)
				aScreenRect = { mPresentationRect.mX, mPresentationRect.mY, mPresentationRect.mX + mPresentationRect.mWidth, mPresentationRect.mY + mPresentationRect.mHeight };
			mDeviceContext->RSSetScissorRects(1, &aScreenRect);
		}
		mDeviceContext->OMSetBlendState(mBlendStates[command.mBlendMode], NULL, 0xFFFFFFFF);

		D3D11_MAPPED_SUBRESOURCE aBufferAccess;
		mDeviceContext->Map(mVertexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &aBufferAccess);
		memcpy(aBufferAccess.pData, command.mVertices.data(), command.mVertices.size() * sizeof(DXVertex));
		mDeviceContext->Unmap(mVertexBuffer, 0);

		mDeviceContext->Map(mIndexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &aBufferAccess);
		memcpy(aBufferAccess.pData, command.mIndices.data(), command.mIndices.size() * sizeof(uint32_t));
		mDeviceContext->Unmap(mIndexBuffer, 0);

		theShader->SetValue("uUseTexture", command.mTexture != nullptr);
		theShader->SetValue("uBlendMode", command.mBlendMode - 1);
		theShader->ApplyValues();

		mDeviceContext->PSSetShaderResources(0, 1, &command.mTexture); //Slot 0

		if (theShader->mNumShaderViews > 0)
		{
			mDeviceContext->PSSetShaderResources(1, theShader->mNumShaderViews, theShader->mShaderResourceViews); // Slot 1...theShader->mNumShaderViews
		}

		std::fill(mSamplerArray, mSamplerArray + theShader->mNumShaderViews + 1, command.mFilterMode == OutputFilteringMode::MODE_LINEAR ? mSamplers[command.mUVWrapMode].mLinearSampler : mSamplers[command.mUVWrapMode].mPointSampler);
		mDeviceContext->PSSetSamplers(0, theShader->mNumShaderViews + 1, mSamplerArray);

		UINT stride = sizeof(DXVertex), offset = 0;
		mDeviceContext->IASetVertexBuffers(0, 1, &mVertexBuffer, &stride, &offset);
		mDeviceContext->IASetIndexBuffer(mIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
		mDeviceContext->IASetPrimitiveTopology(command.mPrimitiveType);
		mDeviceContext->DrawIndexed((UINT)command.mIndices.size(), 0, 0);
	}
	mCommandBuffer.clear();

	return true;
}

void DirectXRenderer::End()
{
	if (!mApp->mRenderHighResolution)
	{
		DXVertex aScreenQuad[4] = {
			{ { 0.0f, 0.0f },                    { 0, 0 }, { 1, 1, 1, 1 } },
			{ { (float)mWidth, 0.0f },           { 1, 0 }, { 1, 1, 1, 1 } },
			{ { (float)mWidth, (float)mHeight }, { 1, 1 }, { 1, 1, 1, 1 } },
			{ { 0.0f, (float)mHeight },          { 0, 1 }, { 1, 1, 1, 1 } },
		};
		uint32_t aScreenIndices[6] = { 0, 1, 2, 2, 3, 0 };

		float aClearColor[4] = { 0, 0, 0, 1 };
		mDeviceContext->OMSetRenderTargets(1, &mRenderView, nullptr);
		mDeviceContext->ClearRenderTargetView(mRenderView, aClearColor);
		D3D11_VIEWPORT aPresentVP = {
			(float)mPresentationRect.mX, (float)mPresentationRect.mY,
			(float)mPresentationRect.mWidth, (float)mPresentationRect.mHeight, 0.0f, 1.0f
		};
		mDeviceContext->RSSetViewports(1, &aPresentVP);
		mDeviceContext->OMSetBlendState(mBlendStates[BLENDMODE_NORMAL], nullptr, 0xFFFFFFFF);

		int aWindowWidth, aWindowHeight;
		SDL_GetWindowSizeInPixels(mApp->mWindow->mInternalWindow, &aWindowWidth, &aWindowHeight);
		D3D11_RECT aFullRect = { 0, 0, aWindowWidth, aWindowHeight };
		mDeviceContext->RSSetScissorRects(1, &aFullRect);

		DirectXShader *theShader = (DirectXShader *)mDefaultShader;

		SexyMatrix4 aMat;
		memcpy(aMat.m, mProjectionMatrix.r, sizeof(aMat.m));

		theShader->SetValue("uProjection", aMat);
		mDeviceContext->IASetInputLayout(theShader->mLayout);

		mDeviceContext->VSSetShader(theShader->mVertexShader, NULL, 0);
		mDeviceContext->PSSetShader(theShader->mPixelShader, NULL, 0);

		D3D11_MAPPED_SUBRESOURCE aBufferAccess;
		mDeviceContext->Map(mVertexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &aBufferAccess);
		memcpy(aBufferAccess.pData, aScreenQuad, 4 * sizeof(DXVertex));
		mDeviceContext->Unmap(mVertexBuffer, 0);

		mDeviceContext->Map(mIndexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &aBufferAccess);
		memcpy(aBufferAccess.pData, aScreenIndices, 6 * sizeof(uint32_t));
		mDeviceContext->Unmap(mIndexBuffer, 0);

		theShader->SetValue("uUseTexture", 1);
		theShader->SetValue("uBlendMode", 0);
		theShader->ApplyValues();

		mDeviceContext->PSSetShaderResources(0, 1, &mRenderTextureShaderView);

		ID3D11SamplerState *aSampler = mApp->mScreenFiltering == OutputFilteringMode::MODE_LINEAR ? mSamplers[UV_CLAMP].mLinearSampler : mSamplers[UV_CLAMP].mPointSampler;
		mDeviceContext->PSSetSamplers(0, 1, &aSampler);

		UINT stride = sizeof(DXVertex), offset = 0;
		mDeviceContext->IASetVertexBuffers(0, 1, &mVertexBuffer, &stride, &offset);
		mDeviceContext->IASetIndexBuffer(mIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
		mDeviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		mDeviceContext->DrawIndexed(6, 0, 0);
	}
	UINT aSyncInterval = mApp->mWaitForVSync ? 1 : 0;
	UINT aPresentFlags = aSyncInterval == 0 ? DXGI_PRESENT_ALLOW_TEARING : 0;

	#if SEXY_USE_IMGUI
	mApp->mImGuiManager->Flush();
	#endif
	mSwapChain->Present(aSyncInterval, aPresentFlags);
}

void DirectXRenderer::DeleteTexture(void* theTexture)
{
	DXTextureResult* aData = static_cast<DXTextureResult*>(theTexture);
	aData->mTexture->Release();
	aData->mTextureView->Release();
	delete aData;
}

GPUImage* DirectXRenderer::NewGPUImage()
{
	return new DirectXImage(this);
}

void* DirectXRenderer::CreateTexture(void* thePixels, int theWidth, int theHeight)
{
	ID3D11Texture2D* aTexture;
	ID3D11ShaderResourceView* aTextureView;
	D3D11_TEXTURE2D_DESC aTextureDesc = {};
	aTextureDesc.Height = theHeight;
	aTextureDesc.Width = theWidth;
	aTextureDesc.MipLevels = 1;
	aTextureDesc.ArraySize = 1;
	aTextureDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	aTextureDesc.SampleDesc.Count = 1;
	aTextureDesc.SampleDesc.Quality = 0;
	aTextureDesc.Usage = D3D11_USAGE_DEFAULT;
	aTextureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	aTextureDesc.CPUAccessFlags = 0;
	aTextureDesc.MiscFlags = 0;

	HRESULT hr = mDevice->CreateTexture2D(&aTextureDesc, NULL, &aTexture);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - DirectX CreateTexture2D failed\n");
		return nullptr;
	}
	mDeviceContext->UpdateSubresource(aTexture, 0, NULL, thePixels, theWidth * 4 * sizeof(unsigned char), 0);

	D3D11_SHADER_RESOURCE_VIEW_DESC aShaderResourceDesc = {};
	aShaderResourceDesc.Format = aTextureDesc.Format;
	aShaderResourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	aShaderResourceDesc.Texture2D.MostDetailedMip = 0;
	aShaderResourceDesc.Texture2D.MipLevels = 1;

	hr = mDevice->CreateShaderResourceView(aTexture, &aShaderResourceDesc, &aTextureView);
	if (FAILED(hr))
	{
		aTexture->Release();
		printf("[SexyAppFramework] - DirectX CreateShaderResourceView failed\n");
		return nullptr;
	}

	DXTextureResult* aResult = new DXTextureResult();
	aResult->mTexture = aTexture;
	aResult->mTextureView = aTextureView;
	return aResult;
}

bool DirectXRenderer::HasFeature(RenderFeature theFeature)
{
	switch (theFeature)
	{
	case RenderFeature::FEATURE_VSYNC:
	{
		BOOL aAllowVSync = false;
		IDXGIDevice* aDXGIDevice = nullptr;
		if (SUCCEEDED(mDevice->QueryInterface(__uuidof(IDXGIDevice), (void**)&aDXGIDevice)))
		{
			IDXGIAdapter* aDXGIAdapter = nullptr;
			if (SUCCEEDED(aDXGIDevice->GetParent(__uuidof(IDXGIAdapter), (void **)&aDXGIAdapter)))
			{
				IDXGIFactory* aDXGIFactory = nullptr;
				if (SUCCEEDED(aDXGIAdapter->GetParent(__uuidof(IDXGIFactory), (void **)&aDXGIFactory)))
				{
					IDXGIFactory5* aDXGIFactory5 = nullptr;
					if (SUCCEEDED(aDXGIFactory->QueryInterface(__uuidof(**(&aDXGIFactory5)), (void **)&aDXGIFactory5)))
					{
						aDXGIFactory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &aAllowVSync, sizeof(aAllowVSync));
						aDXGIFactory5->Release();
					}
					aDXGIFactory->Release();
				}
				aDXGIAdapter->Release();
			}
			aDXGIDevice->Release();
		}
		return aAllowVSync;
	}
	default:
		return false;
	}
}
void DirectXRenderer::Resize()
{
	if (!SDL_IsMainThread())
		return;

	int aWindowWidth, aWindowHeight;
	if (!SDL_GetWindowSizeInPixels(mApp->mWindow->mInternalWindow, &aWindowWidth, &aWindowHeight))
		return;

	float windowAspect = (float)aWindowWidth / aWindowHeight;
	float logicalAspect = (float)mWidth / mHeight;

	int vpX, vpY, vpW, vpH;

	if (windowAspect > logicalAspect)
	{
		vpH = aWindowHeight;
		vpW = (int)(logicalAspect * vpH);
		vpX = (aWindowWidth - vpW) / 2;
		vpY = 0;
	}
	else
	{
		vpW = aWindowWidth;
		vpH = (int)(vpW / logicalAspect);
		vpX = 0;
		vpY = (aWindowHeight - vpH) / 2;
	}

	mPresentationRect = Rect(vpX, vpY, vpW, vpH);

	mDeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
	if (mRenderView)
	{
		mRenderView->Release();
		mRenderView = nullptr;
	}
	mSwapChain->ResizeBuffers(2, aWindowWidth, aWindowHeight, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING);

	ID3D11Texture2D *aBackBufferPtr = nullptr;

	HRESULT hr = mSwapChain->GetBuffer(
	    0,
	    __uuidof(ID3D11Texture2D),
	    (void **)&aBackBufferPtr);

	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to retrieve swap chain backbuffer!\n");
		return;
	}

	hr = mDevice->CreateRenderTargetView(
	    aBackBufferPtr,
	    nullptr,
	    &mRenderView);

	aBackBufferPtr->Release();

	if (mApp->mRenderHighResolution)
	{
		mViewport.Width = (float)mPresentationRect.mWidth;
		mViewport.Height = (float)mPresentationRect.mHeight;
		mViewport.TopLeftX = (float)mPresentationRect.mX;
		mViewport.TopLeftY = (float)mPresentationRect.mY;
	}
	else
	{
		mViewport.Width = (float)mWidth;
		mViewport.Height = (float)mHeight;
		mViewport.TopLeftX = 0.0f;
		mViewport.TopLeftY = 0.0f;
	}
	mDeviceContext->RSSetViewports(1, &mViewport);
}

RendererError DirectXRenderer::UpdateVSync()
{
	return RendererError::ERROR_NONE;
}

bool DirectXRenderer::CreateImageTexture(MemoryImage *theImage)
{
	bool wantPurge = false;

	if (theImage->mGPUData == nullptr)
	{
		theImage->mGPUData = new DirectXTextureData(mDevice, mDeviceContext);

		// The actual purging was deferred
		wantPurge = theImage->mPurgeBits;

		auto aLock = std::scoped_lock(mCritSect); // Make images thread safe
		mImageSet.insert(theImage);
	}

	DirectXTextureData *aData = static_cast<DirectXTextureData *>(theImage->mGPUData);
	aData->CheckCreateTextures(theImage);

	if (wantPurge)
		theImage->PurgeBits();

	return true;
}

bool DirectXRenderer::RecoverBits(MemoryImage *theImage)
{
	if (theImage->mGPUData == nullptr)
		return false;

	DirectXTextureData *aData = (DirectXTextureData *)theImage->mGPUData;
	if (aData->mBitsChangedCount != theImage->mBitsChangedCount) // bits have changed since texture was created
		return false;

	D3D11_TEXTURE2D_DESC aStageDesc = {};
	aStageDesc.Height = theImage->mHeight;
	aStageDesc.Width = theImage->mWidth;
	aStageDesc.MipLevels = 1;
	aStageDesc.ArraySize = 1;
	aStageDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	aStageDesc.SampleDesc.Count = 1;
	aStageDesc.SampleDesc.Quality = 0;
	aStageDesc.Usage = D3D11_USAGE_STAGING;
	aStageDesc.BindFlags = 0;
	aStageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	aStageDesc.MiscFlags = 0;

	ID3D11Texture2D *aStageTex;
	HRESULT hr = mDevice->CreateTexture2D(&aStageDesc, nullptr, &aStageTex);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create Staging Texture to parse bits from GPU Texture\n");
		return false;
	}

	mDeviceContext->CopyResource(aStageTex, aData->mTexture);
	D3D11_MAPPED_SUBRESOURCE aMap{};
	hr = mDeviceContext->Map(aStageTex, 0, D3D11_MAP_READ, 0, &aMap);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create map GPU pixels to CPU Texture\n");
		aStageTex->Release();
		return false;
	}
	uint32_t *aGPUBits = new uint32_t[aData->mWidth * aData->mHeight];
	size_t aRowBytes = aData->mWidth * sizeof(uint32_t);
	uint8_t *aSrc = static_cast<uint8_t *>(aMap.pData);
	uint8_t *aDest = reinterpret_cast<uint8_t *>(aGPUBits);

	for (UINT y = 0; y < aData->mHeight; ++y)
	{
		memcpy(aDest + y * aRowBytes, aSrc + y * aMap.RowPitch, aRowBytes);
	}

	theImage->SetBits(aGPUBits, aData->mWidth, aData->mHeight);

	delete[] aGPUBits;

	mDeviceContext->Unmap(aStageTex, 0);
	aStageTex->Release();
	return true;
}

uint32_t *DirectXRenderer::GetBitsFromTexture(void *theTexture, int theWidth, int theHeight)
{
	DXTextureResult *aResult = (DXTextureResult*)theTexture;
	mDeviceContext->CopyResource(aResult->mTexture, mRenderTexture);
	D3D11_MAPPED_SUBRESOURCE aMap{};
	HRESULT hr = mDeviceContext->Map(aResult->mTexture, 0, D3D11_MAP_READ, 0, &aMap);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create map GPU pixels to CPU Texture\n");
		return nullptr;
	}
	uint32_t *aGPUBits = new uint32_t[theWidth * theHeight];
	size_t aRowBytes = theWidth * sizeof(uint32_t);
	uint8_t *aSrc = static_cast<uint8_t *>(aMap.pData);
	uint8_t *aDest = reinterpret_cast<uint8_t *>(aGPUBits);

	for (UINT y = 0; y < theHeight; ++y)
	{
		memcpy(aDest + y * aRowBytes, aSrc + y * aMap.RowPitch, aRowBytes);
	}

	mDeviceContext->Unmap(aResult->mTexture, 0);
	return aGPUBits;
}

void DirectXRenderer::AddCommand(const DXDrawCommand &theCommand)
{

	if (mCommandBuffer.size() == 0)
	{
		mCommandBuffer.push_back(theCommand);
		return;
	}
	if (theCommand.mShader != mDefaultShader)
	{
		mCommandBuffer.push_back(theCommand);
		Prepare();
		Flush();
		return;
	}
	DXDrawCommand &aLastCommand = mCommandBuffer.back();
	if (aLastCommand.mPrimitiveType != theCommand.mPrimitiveType ||
	    aLastCommand.mTexture != theCommand.mTexture ||
	    aLastCommand.mBlendMode != theCommand.mBlendMode ||
	    aLastCommand.mFilterMode != theCommand.mFilterMode ||
	    aLastCommand.mHasClipRect != theCommand.mHasClipRect ||
	    (aLastCommand.mHasClipRect && theCommand.mHasClipRect && (aLastCommand.mClipRect.mX != theCommand.mClipRect.mX || aLastCommand.mClipRect.mY != theCommand.mClipRect.mY || aLastCommand.mClipRect.mWidth != theCommand.mClipRect.mWidth || aLastCommand.mClipRect.mHeight != theCommand.mClipRect.mHeight)) ||
	    aLastCommand.mUVWrapMode != theCommand.mUVWrapMode ||
	    aLastCommand.mShader != theCommand.mShader)
		mCommandBuffer.push_back(theCommand);
	else
	{
		uint32_t lastSize = (uint32_t)aLastCommand.mVertices.size();
		aLastCommand.mVertices.insert(aLastCommand.mVertices.end(), theCommand.mVertices.begin(), theCommand.mVertices.end());
		for (uint32_t idx : theCommand.mIndices)
			aLastCommand.mIndices.push_back(lastSize + idx);
	}
}

#define DX_GEN_POINTS(x, y, w, h)                             \
	XMFLOAT2 p0 = { (float)(x), (float)(y) };                 \
	XMFLOAT2 p1 = { (float)((x) + (w)), (float)(y) };         \
	XMFLOAT2 p2 = { (float)((x) + (w)), (float)((y) + (h)) }; \
	XMFLOAT2 p3 = { (float)(x), (float)((y) + (h)) };

#define DX_GEN_UVS(srcX, srcY, srcW, srcH, texW, texH)   \
	float u0 = (float)(srcX) / (float)(texW);            \
	float v0 = (float)(srcY) / (float)(texH);            \
	float u1 = (float)((srcX) + (srcW)) / (float)(texW); \
	float v1 = (float)((srcY) + (srcH)) / (float)(texH); \
	XMFLOAT2 uv0 = { u0, v0 };                           \
	XMFLOAT2 uv1 = { u1, v0 };                           \
	XMFLOAT2 uv2 = { u1, v1 };                           \
	XMFLOAT2 uv3 = { u0, v1 };

#define DX_GEN_COLOR(color)             \
	XMFLOAT4 aColor = {                 \
		(float)(color).mRed / 255.0f,   \
		(float)(color).mGreen / 255.0f, \
		(float)(color).mBlue / 255.0f,  \
		(float)(color).mAlpha / 255.0f  \
	};
void DirectXRenderer::Blt(Image *theImage,
                          float theX,
                          float theY,
                          const Rect &theSrcRect,
                          const Color &theColor,
                          int theDrawMode,
                          bool linearFilter)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = linearFilter ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theX, theY, theSrcRect.mWidth, theSrcRect.mHeight)
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
}

void DirectXRenderer::BltClipF(Image *theImage,
                               float theX,
                               float theY,
                               const Rect &theSrcRect,
                               const Rect &theClipRect,
                               const Color &theColor,
                               int theDrawMode)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = mApp->mScreenFiltering ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theX, theY, theSrcRect.mWidth, theSrcRect.mHeight)
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
}

void DirectXRenderer::BltMirror(Image *theImage,
                                float theX,
                                float theY,
                                const Rect &theSrcRect,
                                const Color &theColor,
                                int theDrawMode,
                                bool linearFilter)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = linearFilter ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theX, theY, theSrcRect.mWidth, theSrcRect.mHeight)
	float u0 = (float)(theSrcRect.mX) / (float)(theImage->mWidth);
	float v0 = (float)(theSrcRect.mY) / (float)(theImage->mHeight);
	float u1 = (float)((theSrcRect.mX) + (theSrcRect.mWidth)) / (float)(theImage->mWidth);
	float v1 = (float)((theSrcRect.mY) + (theSrcRect.mHeight)) / (float)(theImage->mHeight);
	std::swap(u0, u1);
	XMFLOAT2 uv0 = { u0, v0 };
	XMFLOAT2 uv1 = { u1, v0 };
	XMFLOAT2 uv2 = { u1, v1 };
	XMFLOAT2 uv3 = { u0, v1 };

	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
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
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = fastStretch ? OutputFilteringMode::MODE_NEAREST : OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theDestRect.mX, theDestRect.mY, theDestRect.mWidth, theDestRect.mHeight)
	float u0 = (float)(theSrcRect.mX) / (float)(theImage->mWidth);
	float v0 = (float)(theSrcRect.mY) / (float)(theImage->mHeight);
	float u1 = (float)((theSrcRect.mX) + (theSrcRect.mWidth)) / (float)(theImage->mWidth);
	float v1 = (float)((theSrcRect.mY) + (theSrcRect.mHeight)) / (float)(theImage->mHeight);
	if (mirror)
		std::swap(u0, u1);
	XMFLOAT2 uv0 = { u0, v0 };
	XMFLOAT2 uv1 = { u1, v0 };
	XMFLOAT2 uv2 = { u1, v1 };
	XMFLOAT2 uv3 = { u0, v1 };
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
}

XMFLOAT2 DirectXRenderer::RotatePointAroundPivot(const XMFLOAT2 &point, const XMFLOAT2 &pivot, float angleRadians)
{
	XMVECTOR vPoint = XMLoadFloat2(&point);
	XMVECTOR vPivot = XMLoadFloat2(&pivot);

	XMVECTOR vRelative = XMVectorSubtract(vPoint, vPivot);

	XMMATRIX mRotation = XMMatrixRotationZ(angleRadians);
	XMVECTOR vRotated = XMVector2Transform(vRelative, mRotation);

	XMVECTOR vResult = XMVectorAdd(vRotated, vPivot);

	XMFLOAT2 result;
	XMStoreFloat2(&result, vResult);
	return result;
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
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = mApp->mScreenFiltering ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theX, theY, theSrcRect.mWidth, theSrcRect.mHeight)
	XMFLOAT2 aPivot = { theRotCenterX + theX, theRotCenterY + theY };
	float aRadians = XMConvertToRadians(theRot);
	p0 = RotatePointAroundPivot(p0, aPivot, aRadians);
	p1 = RotatePointAroundPivot(p1, aPivot, aRadians);
	p2 = RotatePointAroundPivot(p2, aPivot, aRadians);
	p3 = RotatePointAroundPivot(p3, aPivot, aRadians);

	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
}

XMFLOAT2 DirectXRenderer::TransformToPoint(float x, float y, const SexyMatrix3 &m, float aTransX, float aTransY)
{
	XMFLOAT2 result;
	result.x = m.m00 * x + m.m01 * y + m.m02 + aTransX;
	result.y = m.m10 * x + m.m11 * y + m.m12 + aTransY;
	return result;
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
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = linearFilter ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };

	float aWidth = static_cast<float>(theSrcRect.mWidth);
	float aHeight = static_cast<float>(theSrcRect.mHeight);

	XMFLOAT2 anOrigin = { 0, 0 };
	if (center)
		anOrigin = { aWidth * 0.5f, aHeight * 0.5f };

	XMFLOAT2 localP0 = { -anOrigin.x, -anOrigin.y };
	XMFLOAT2 localP1 = { aWidth - anOrigin.x, -anOrigin.y };
	XMFLOAT2 localP2 = { aWidth - anOrigin.x, aHeight - anOrigin.y };
	XMFLOAT2 localP3 = { -anOrigin.x, aHeight - anOrigin.y };

	XMFLOAT2 p0 = TransformToPoint(localP0.x, localP0.y, theTransform, theX, theY);
	XMFLOAT2 p1 = TransformToPoint(localP1.x, localP1.y, theTransform, theX, theY);
	XMFLOAT2 p2 = TransformToPoint(localP2.x, localP2.y, theTransform, theX, theY);
	XMFLOAT2 p3 = TransformToPoint(localP3.x, localP3.y, theTransform, theX, theY);
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)

	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
}

void DirectXRenderer::DrawLine(
    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode)
{
	DXDrawCommand aCmd;
	aCmd.mTexture = nullptr;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = mApp->mScreenFiltering ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1};
	XMFLOAT2 p0 = { (float)theStartX, (float)theStartY };
	XMFLOAT2 p1 = { (float)theEndX, (float)theEndY };
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({
	    p0, { 0, 0 },
         aColor
    });
	aCmd.mVertices.push_back({
	    p1, { 0, 0 },
         aColor
    });
	AddCommand(aCmd);
}

void DirectXRenderer::FillRect(const Rect &theRect, const Color &theColor, int theDrawMode)
{
	DXDrawCommand aCmd;
	aCmd.mTexture = nullptr;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = mApp->mScreenFiltering ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theRect.mX, theRect.mY, theRect.mWidth, theRect.mHeight)
	DX_GEN_UVS(0, 0, theRect.mWidth, theRect.mHeight, theRect.mWidth, theRect.mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
}

void DirectXRenderer::DrawTriangle(
    const TriVertex &p1, const TriVertex &p2, const TriVertex &p3, const Color &theColor, int theDrawMode)
{
	DXDrawCommand aCmd;
	aCmd.mTexture = nullptr;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = mApp->mScreenFiltering ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2 };
	Color aP1Color = Color(p1.color);
	Color aP2Color = Color(p2.color);
	Color aP3Color = Color(p3.color);
	XMFLOAT4 aColor1 = { (float)(aP1Color).mRed / 255.0f, (float)(aP1Color).mGreen / 255.0f, (float)(aP1Color).mBlue / 255.0f, (float)(aP1Color).mAlpha / 255.0f };
	XMFLOAT4 aColor2 = { (float)(aP2Color).mRed / 255.0f, (float)(aP2Color).mGreen / 255.0f, (float)(aP2Color).mBlue / 255.0f, (float)(aP2Color).mAlpha / 255.0f };
	XMFLOAT4 aColor3 = { (float)(aP3Color).mRed / 255.0f, (float)(aP3Color).mGreen / 255.0f, (float)(aP3Color).mBlue / 255.0f, (float)(aP3Color).mAlpha / 255.0f };

	//Like the "documentation" wants
	if (p1.color == 0)
		aColor1 = { 1, 1, 1, 1 };
	if (p2.color == 0)
		aColor2 = { 1, 1, 1, 1 };
	if (p3.color == 0)
		aColor3 = { 1, 1, 1, 1 };

	DX_GEN_COLOR(theColor)
	DirectX::XMVECTOR aBaseColor = DirectX::XMLoadFloat4(&aColor);
	XMFLOAT4 anOutColor1, anOutColor2, anOutColor3;
	DirectX::XMStoreFloat4(&anOutColor1, DirectX::XMVectorMultiply(aBaseColor, DirectX::XMLoadFloat4(&aColor1)));
	DirectX::XMStoreFloat4(&anOutColor2, DirectX::XMVectorMultiply(aBaseColor, DirectX::XMLoadFloat4(&aColor2)));
	DirectX::XMStoreFloat4(&anOutColor3, DirectX::XMVectorMultiply(aBaseColor, DirectX::XMLoadFloat4(&aColor3)));

	aCmd.mVertices.push_back({
	    { p1.x, p1.y },
        { p1.u, p1.v },
	    anOutColor1
    });
	aCmd.mVertices.push_back({
	    { p2.x, p2.y },
        { p2.u, p2.v },
	    anOutColor2
    });
	aCmd.mVertices.push_back({
	    { p3.x, p3.y },
        { p3.u, p3.v },
	    anOutColor3
    });
	AddCommand(aCmd);
}

void DirectXRenderer::DrawTriangleTex(const TriVertex &p1,
                                      const TriVertex &p2,
                                      const TriVertex &p3,
                                      const Color &theColor,
                                      int theDrawMode,
                                      Image *theTexture,
                                      bool blend)
{
	MemoryImage *aImg = (MemoryImage *)theTexture;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = blend ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2 };
	Color aP1Color = Color(p1.color);
	Color aP2Color = Color(p2.color);
	Color aP3Color = Color(p3.color);
	XMFLOAT4 aColor1 = { (float)(aP1Color).mRed / 255.0f, (float)(aP1Color).mGreen / 255.0f, (float)(aP1Color).mBlue / 255.0f, (float)(aP1Color).mAlpha / 255.0f };
	XMFLOAT4 aColor2 = { (float)(aP2Color).mRed / 255.0f, (float)(aP2Color).mGreen / 255.0f, (float)(aP2Color).mBlue / 255.0f, (float)(aP2Color).mAlpha / 255.0f };
	XMFLOAT4 aColor3 = { (float)(aP3Color).mRed / 255.0f, (float)(aP3Color).mGreen / 255.0f, (float)(aP3Color).mBlue / 255.0f, (float)(aP3Color).mAlpha / 255.0f };

	//Like the "documentation" wants
	if (p1.color == 0)
		aColor1 = { 1, 1, 1, 1 };
	if (p2.color == 0)
		aColor2 = { 1, 1, 1, 1 };
	if (p3.color == 0)
		aColor3 = { 1, 1, 1, 1 };

	DX_GEN_COLOR(theColor)
	DirectX::XMVECTOR aBaseColor = DirectX::XMLoadFloat4(&aColor);
	XMFLOAT4 anOutColor1, anOutColor2, anOutColor3;
	DirectX::XMStoreFloat4(&anOutColor1, DirectX::XMVectorMultiply(aBaseColor, DirectX::XMLoadFloat4(&aColor1)));
	DirectX::XMStoreFloat4(&anOutColor2, DirectX::XMVectorMultiply(aBaseColor, DirectX::XMLoadFloat4(&aColor2)));
	DirectX::XMStoreFloat4(&anOutColor3, DirectX::XMVectorMultiply(aBaseColor, DirectX::XMLoadFloat4(&aColor3)));

	aCmd.mVertices.push_back({
	    { p1.x, p1.y },
	    { p1.u, p1.v },
	    anOutColor1
    });
	aCmd.mVertices.push_back({
	    { p2.x, p2.y },
	    { p2.u, p2.v },
	    anOutColor2
    });
	aCmd.mVertices.push_back({
	    { p3.x, p3.y },
	    { p3.u, p3.v },
	    anOutColor3
    });
	AddCommand(aCmd);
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
	MemoryImage *aImg = (MemoryImage *)theTexture;

	if (!CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = blend ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = {};
	int anIndex = 0;

	DX_GEN_COLOR(theColor)

	aCmd.mVertices.reserve(theNumTriangles * 3);

	for (int i = 0; i < theNumTriangles; i++)
	{
		for (int v = 0; v < 3; v++)
		{
			TriVertex tv = theVertices[i][v];
			tv.x += tx;
			tv.y += ty;

			float vertexA = ((tv.color >> 24) & 0xFF) / 255.0f;
			float vertexR = ((tv.color >> 16) & 0xFF) / 255.0f;
			float vertexG = ((tv.color >> 8) & 0xFF) / 255.0f;
			float vertexB = ((tv.color) & 0xFF) / 255.0f;
			if (tv.color == 0)
			{
				vertexA = vertexR = vertexG = vertexB = 1.0f;
			}
			XMFLOAT4 aVertColor;
			aVertColor.x = aColor.x * vertexR;
			aVertColor.y = aColor.y * vertexG;
			aVertColor.z = aColor.z * vertexB;
			aVertColor.w = aColor.w * vertexA;

			aCmd.mVertices.push_back({
			    { tv.x, tv.y },
			    { tv.u, tv.v },
			    aVertColor
            });
			aCmd.mIndices.push_back(anIndex);
			anIndex++;
		}
	}

	AddCommand(aCmd);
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
	TriVertex aList[100][3];
	int aTriNum = 0;
	while (aTriNum < theNumTriangles)
	{
		int aMaxTriangles = std::min(100, theNumTriangles - aTriNum);
		for (int i = 0; i < aMaxTriangles; i++)
		{
			aList[i][0] = theVertices[aTriNum + i];
			aList[i][1] = theVertices[aTriNum + i + 1];
			aList[i][2] = theVertices[aTriNum + i + 2];
		}
		DrawTrianglesTex(aList, aMaxTriangles, theColor, theDrawMode, theTexture, tx, ty, blend);
	}
}

void DirectXRenderer::FillPoly(const Point theVertices[],
                               int theNumVertices,
                               const Rect &theClipRect,
                               const Color &theColor,
                               int theDrawMode,
                               int tx,
                               int ty)
{
	if (theNumVertices < 3)
		return;

	for (int i = 1; i < theNumVertices - 1; ++i)
	{
		TriVertex v0, v1, v2;

		v0.x = theVertices[0].mX + tx;
		v0.y = theVertices[0].mY + ty;

		v1.x = theVertices[i].mX + tx;
		v1.y = theVertices[i].mY + ty;

		v2.x = theVertices[i + 1].mX + tx;
		v2.y = theVertices[i + 1].mY + ty;

		DrawTriangle(v0, v1, v2, theColor, theDrawMode);
	}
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
	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DXTextureResult *>(theTexture)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)GetCurrentShader();
	aCmd.mFilterMode = mApp->mScreenFiltering ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theDestRect.mX, theDestRect.mY, theDestRect.mWidth, theDestRect.mHeight)
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theTexWidth, theTexHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	AddCommand(aCmd);
}

bool DirectXRenderer::TestDirectX(SDL_Window *theWindow)
{
	printf("[SexyAppFramework] - Testing DirectX compatibility\n");
	HRESULT hr;
	D3D_FEATURE_LEVEL aFeatureLevel;

	ID3D11Device *aDevice = nullptr;
	ID3D11DeviceContext *aContext = nullptr;

	hr = D3D11CreateDevice(
	    nullptr,
	    D3D_DRIVER_TYPE_HARDWARE,
	    nullptr,
	    0,
	    nullptr,
	    0,
	    D3D11_SDK_VERSION,
	    &aDevice,
	    &aFeatureLevel,
	    &aContext);

	bool isFailed = FAILED(hr);

	if (isFailed)
		return false;

	if (aDevice)
		aDevice->Release();
	if (aContext)
		aContext->Release();

	return aFeatureLevel >= D3D_FEATURE_LEVEL_11_0;
}

#endif