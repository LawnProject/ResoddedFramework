#if SEXY_USE_DIRECTX

#include "DirectXImage.h"
#include "DirectXShader.h"
#include "SexyAppBase.h"
#include "TriVertex.h"

using namespace Sexy;

DirectXImage::DirectXImage(Renderer *theRenderer) : GPUImage(theRenderer)
{
	mDXRenderer = (DirectXRenderer *)theRenderer;
	Init();
}

DirectXImage::DirectXImage() : GPUImage(gSexyAppBase->mRenderer)
{
	mDXRenderer = (DirectXRenderer *)gSexyAppBase->mRenderer;
	Init();
}

DirectXImage::~DirectXImage()
{
	if (mRenderTexture)
	{
		mRenderTexture->Release();
		mRenderTexture = nullptr;
		Renderer::gTextureCount--;
		Renderer::gUsedMemoryCount -= mWidth * mHeight * sizeof(uint32_t);
	}
	if (mRenderTargetView)
	{
		mRenderTargetView->Release();
		mRenderTargetView = nullptr;
	}
	if (mRenderTextureShaderView)
	{
		mRenderTextureShaderView->Release();
		mRenderTextureShaderView = nullptr;
	}
}

void DirectXImage::Init()
{
	mRenderTexture = nullptr;
	mRenderTargetView = nullptr;
	mRenderTextureShaderView = nullptr;
}

bool DirectXImage::GenerateSurface()
{
	if (mSurface != nullptr)
		return true;

	CommitBits();

	mWantSurface = true;

	// Force into non-palletized mode for this
	if (mColorTable != NULL)
		GetBits();

	// prevent mSurface from being released while we're in this code
	auto aLock = std::scoped_lock(mRenderer->mCritSect);

	if (!LockSurface())
		return false;

	D3D11_TEXTURE2D_DESC aTextureDesc = {};
	aTextureDesc.Height = mHeight;
	aTextureDesc.Width = mWidth;
	aTextureDesc.MipLevels = 1;
	aTextureDesc.ArraySize = 1;
	aTextureDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	aTextureDesc.SampleDesc.Count = 1;
	aTextureDesc.SampleDesc.Quality = 0;
	aTextureDesc.Usage = D3D11_USAGE_DEFAULT;
	aTextureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	aTextureDesc.CPUAccessFlags = 0;
	aTextureDesc.MiscFlags = 0;

	HRESULT hr = mDXRenderer->mDevice->CreateTexture2D(&aTextureDesc, NULL, &mRenderTexture);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the DirectX render texture\n");
		return false;
	}
	int thePitch = mWidth * sizeof(uint32_t);
	mDXRenderer->mDeviceContext->UpdateSubresource(mRenderTexture, 0, NULL, GetBits(), thePitch * sizeof(unsigned char), 0);

	hr = mDXRenderer->mDevice->CreateShaderResourceView(mRenderTexture, nullptr, &mRenderTextureShaderView);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the DirectX render texture Shader View\n");
		return false;
	}

	hr = mDXRenderer->mDevice->CreateRenderTargetView(mRenderTexture, nullptr, &mRenderTargetView);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create the DirectX render target View\n");
		return false;
	}
	UnlockSurface();
	mProjectionMatrix = XMMatrixOrthographicOffCenterLH(0.0f, (float)mWidth, (float)mHeight, 0.0f, -1.0f, 1.0f);

	mViewport.Width = (float)mWidth;
	mViewport.Height = (float)mHeight;
	mViewport.MinDepth = 0.0f;
	mViewport.MaxDepth = 1.0f;
	mViewport.TopLeftX = 0.0f;
	mViewport.TopLeftY = 0.0f;
	float aClearColor[4] = { 0, 0, 0, 0 };

	mDXRenderer->mDeviceContext->ClearRenderTargetView(mRenderTargetView, aClearColor);
	mSurface = mRenderTextureShaderView;
	Renderer::gTextureCount++;

	return true;
}

void DirectXImage::DeleteSurface()
{
	if (mSurface != nullptr)
	{
		if ((mColorTable == NULL) && (mBits == NULL) && (mGPUData == NULL))
			GetBits();

		if (mRenderTexture)
		{
			mRenderTexture->Release();
			mRenderTexture = nullptr;
		}
		if (mRenderTargetView)
		{
			mRenderTargetView->Release();
			mRenderTargetView = nullptr;
		}
		if (mRenderTextureShaderView)
		{
			mRenderTextureShaderView->Release();
			mRenderTextureShaderView = nullptr;
		}
		mSurface = nullptr;
		Renderer::gTextureCount--;
	}
}

void DirectXImage::BitsChanged()
{
	MemoryImage::BitsChanged();

	if (mSurface != nullptr)
	{
		if (mRenderTexture)
		{
			mRenderTexture->Release();
			mRenderTexture = nullptr;
		}
		if (mRenderTargetView)
		{
			mRenderTargetView->Release();
			mRenderTargetView = nullptr;
		}
		if (mRenderTextureShaderView)
		{
			mRenderTextureShaderView->Release();
			mRenderTextureShaderView = nullptr;
		}
	}
	mSurface = nullptr;
}

bool DirectXImage::LockSurface()
{
	mLockCount++;
	return true;
}

bool DirectXImage::UnlockSurface()
{
	if (mLockCount > 0)
		mLockCount--;
	return true;
}

uint32_t *DirectXImage::GetBits()
{
	if (mBits == nullptr)
	{
		if (mSurface == nullptr)
			return MemoryImage::GetBits();

		if (mNoLock)
			return nullptr;

		if (!LockSurface())
			return nullptr;

		D3D11_TEXTURE2D_DESC aDesc{};
		mRenderTexture->GetDesc(&aDesc);
		D3D11_TEXTURE2D_DESC aStageDesc = aDesc;
		aStageDesc.Usage = D3D11_USAGE_STAGING;
		aStageDesc.BindFlags = 0;
		aStageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		aStageDesc.MiscFlags = 0;

		ID3D11Texture2D *aStageTex;
		HRESULT hr = mDXRenderer->mDevice->CreateTexture2D(&aStageDesc, nullptr, &aStageTex);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - Failed to create Staging Texture to parse bits from GPU Texture\n");
			return nullptr;
		}

		mDXRenderer->mDeviceContext->CopyResource(aStageTex, mRenderTexture);
		D3D11_MAPPED_SUBRESOURCE aMap{};
		hr = mDXRenderer->mDeviceContext->Map(aStageTex, 0, D3D11_MAP_READ, 0, &aMap);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - Failed to create map GPU pixels to CPU Texture\n");
			aStageTex->Release();
			return nullptr;
		}

		mBits = new uint32_t[mWidth * mHeight + 1];
		mBits[mWidth * mHeight] = MEMORYCHECK_ID;

		size_t aRowBytes = mWidth * sizeof(uint32_t);
		uint8_t *aSrc = static_cast<uint8_t *>(aMap.pData);
		uint8_t *aDest = reinterpret_cast<uint8_t *>(mBits);

		for (int y = 0; y < mHeight; ++y)
		{
			memcpy(aDest + y * aRowBytes, aSrc + y * aMap.RowPitch, aRowBytes);
		}

		mDXRenderer->mDeviceContext->Unmap(aStageTex, 0);
		aStageTex->Release();
		UnlockSurface();
	}

	return mBits;
}

void DirectXImage::RenderToDXTarget(const DXDrawCommand &command)
{
	// most of the objects are reused from DirectXRenderer
	// don't need em for EVERY SINGLE DirectXImage

	SexyMatrix4 aMat;
	memcpy(aMat.m, mProjectionMatrix.r, sizeof(aMat.m)); // to not create extra overrides
	command.mShader->SetValue("uProjection", aMat);
	mDXRenderer->mDeviceContext->IASetInputLayout(command.mShader->mLayout);

	mDXRenderer->mDeviceContext->VSSetShader(command.mShader->mVertexShader, NULL, 0);
	mDXRenderer->mDeviceContext->PSSetShader(command.mShader->mPixelShader, NULL, 0);

	if (command.mHasClipRect)
	{
		D3D11_RECT aNativeRect = { command.mClipRect.mX, command.mClipRect.mY, command.mClipRect.mX + command.mClipRect.mWidth, command.mClipRect.mY + command.mClipRect.mHeight };
		mDXRenderer->mDeviceContext->RSSetScissorRects(1, &aNativeRect);
	}
	else
	{
		D3D11_RECT aScreenRect = { 0, 0, mWidth, mHeight };
		mDXRenderer->mDeviceContext->RSSetScissorRects(1, &aScreenRect);
	}
	mDXRenderer->mDeviceContext->OMSetBlendState(mDXRenderer->mBlendStates[command.mBlendMode], NULL, 0xFFFFFFFF);

	D3D11_MAPPED_SUBRESOURCE aBufferAccess;
	mDXRenderer->mDeviceContext->Map(mDXRenderer->mVertexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &aBufferAccess);
	memcpy(aBufferAccess.pData, command.mVertices.data(), command.mVertices.size() * sizeof(DXVertex));
	mDXRenderer->mDeviceContext->Unmap(mDXRenderer->mVertexBuffer, 0);

	mDXRenderer->mDeviceContext->Map(mDXRenderer->mIndexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &aBufferAccess);
	memcpy(aBufferAccess.pData, command.mIndices.data(), command.mIndices.size() * sizeof(uint32_t));
	mDXRenderer->mDeviceContext->Unmap(mDXRenderer->mIndexBuffer, 0);

	command.mShader->SetValue("uUseTexture", command.mTexture != nullptr);
	command.mShader->SetValue("uBlendMode", command.mBlendMode - 1);
	command.mShader->ApplyValues();

	mDXRenderer->mDeviceContext->PSSetShaderResources(0, 1, &command.mTexture); //Slot 0

	if (command.mShader->mNumShaderViews > 0)
	{
		mDXRenderer->mDeviceContext->PSSetShaderResources(1, command.mShader->mNumShaderViews, command.mShader->mShaderResourceViews); // Slot 1...command.mShader->mNumShaderViews
	}

	std::fill(mDXRenderer->mSamplerArray, mDXRenderer->mSamplerArray + command.mShader->mNumShaderViews + 1, command.mFilterMode == OutputFilteringMode::MODE_LINEAR ? mDXRenderer->mSamplers[command.mUVWrapMode].mLinearSampler : mDXRenderer->mSamplers[command.mUVWrapMode].mPointSampler);
	mDXRenderer->mDeviceContext->PSSetSamplers(0, command.mShader->mNumShaderViews + 1, mDXRenderer->mSamplerArray);

	UINT stride = sizeof(DXVertex), offset = 0;
	mDXRenderer->mDeviceContext->IASetVertexBuffers(0, 1, &mDXRenderer->mVertexBuffer, &stride, &offset);
	mDXRenderer->mDeviceContext->IASetIndexBuffer(mDXRenderer->mIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
	mDXRenderer->mDeviceContext->IASetPrimitiveTopology(command.mPrimitiveType);
	mDXRenderer->mDeviceContext->DrawIndexed((UINT)command.mIndices.size(), 0, 0);
}

void DirectXImage::Clear()
{
	if (!mRenderTargetView)
		return;
	FLOAT aClearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	mDXRenderer->mDeviceContext->ClearRenderTargetView(mRenderTargetView, aClearColor);
}

void DirectXImage::PreTextureDraw()
{
	if (Check3D(this) || !GenerateSurface())
		return;

	ID3D11ShaderResourceView *aNull = nullptr;
	mDXRenderer->mDeviceContext->PSSetShaderResources(0, 1, &aNull);
	mDXRenderer->mDeviceContext->OMSetRenderTargets(1, &mRenderTargetView, nullptr);
	mDXRenderer->mDeviceContext->RSSetViewports(1, &mViewport);
	mDXRenderer->mDeviceContext->RSSetState(mDXRenderer->mRasterState);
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

void DirectXImage::ImplBlt(
    Image *theImage, int theX, int theY, const Rect &theSrcRect, const Color &theColor, int theDrawMode)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theX, theY, theSrcRect.mWidth, theSrcRect.mHeight)
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplBltF(Image *theImage,
                            float theX,
                            float theY,
                            const Rect &theSrcRect,
                            const Rect &theClipRect,
                            const Color &theColor,
                            int theDrawMode)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theX, theY, theSrcRect.mWidth, theSrcRect.mHeight)
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplBltRotated(Image *theImage,
                                  float theX,
                                  float theY,
                                  const Rect &theSrcRect,
                                  const Rect &theClipRect,
                                  const Color &theColor,
                                  int theDrawMode,
                                  double theRot,
                                  float theRotCenterX,
                                  float theRotCenterY)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theX, theY, theSrcRect.mWidth, theSrcRect.mHeight)
	XMFLOAT2 aPivot = { theRotCenterX + theX, theRotCenterY + theY };
	float aRadians = XMConvertToRadians(theRot);
	p0 = mDXRenderer->RotatePointAroundPivot(p0, aPivot, aRadians);
	p1 = mDXRenderer->RotatePointAroundPivot(p1, aPivot, aRadians);
	p2 = mDXRenderer->RotatePointAroundPivot(p2, aPivot, aRadians);
	p3 = mDXRenderer->RotatePointAroundPivot(p3, aPivot, aRadians);

	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplStretchBlt(Image *theImage,
                                  const Rect &theDestRect,
                                  const Rect &theSrcRect,
                                  const Rect &theClipRect,
                                  const Color &theColor,
                                  int theDrawMode,
                                  bool fastStretch)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = fastStretch ? OutputFilteringMode::MODE_NEAREST : OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theDestRect.mX, theDestRect.mY, theDestRect.mWidth, theDestRect.mHeight)
	float u0 = (float)(theSrcRect.mX) / (float)(theImage->mWidth);
	float v0 = (float)(theSrcRect.mY) / (float)(theImage->mHeight);
	float u1 = (float)((theSrcRect.mX) + (theSrcRect.mWidth)) / (float)(theImage->mWidth);
	float v1 = (float)((theSrcRect.mY) + (theSrcRect.mHeight)) / (float)(theImage->mHeight);
	XMFLOAT2 uv0 = { u0, v0 };
	XMFLOAT2 uv1 = { u1, v0 };
	XMFLOAT2 uv2 = { u1, v1 };
	XMFLOAT2 uv3 = { u0, v1 };
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplBltMatrix(Image *theImage,
                                 float x,
                                 float y,
                                 const SexyMatrix3 &theMatrix,
                                 const Rect &theClipRect,
                                 const Color &theColor,
                                 int theDrawMode,
                                 const Rect &theSrcRect,
                                 bool blend)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = blend ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };

	float aWidth = static_cast<float>(theSrcRect.mWidth);
	float aHeight = static_cast<float>(theSrcRect.mHeight);

	XMFLOAT2 anOrigin = { aWidth * 0.5f, aHeight * 0.5f };

	XMFLOAT2 localP0 = { -anOrigin.x, -anOrigin.y };
	XMFLOAT2 localP1 = { aWidth - anOrigin.x, -anOrigin.y };
	XMFLOAT2 localP2 = { aWidth - anOrigin.x, aHeight - anOrigin.y };
	XMFLOAT2 localP3 = { -anOrigin.x, aHeight - anOrigin.y };

	XMFLOAT2 p0 = mDXRenderer->TransformToPoint(localP0.x, localP0.y, theMatrix, x, y);
	XMFLOAT2 p1 = mDXRenderer->TransformToPoint(localP1.x, localP1.y, theMatrix, x, y);
	XMFLOAT2 p2 = mDXRenderer->TransformToPoint(localP2.x, localP2.y, theMatrix, x, y);
	XMFLOAT2 p3 = mDXRenderer->TransformToPoint(localP3.x, localP3.y, theMatrix, x, y);
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theImage->mWidth, theImage->mHeight)

	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplBltTrianglesTex(Image *theTexture,
                                       const TriVertex theVertices[][3],
                                       int theNumTriangles,
                                       const Rect &theClipRect,
                                       const Color &theColor,
                                       int theDrawMode,
                                       float tx,
                                       float ty,
                                       bool blend)
{
	MemoryImage *aImg = (MemoryImage *)theTexture;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = blend ? OutputFilteringMode::MODE_LINEAR : OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2 };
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

	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplBltMirror(
    Image *theImage, int theX, int theY, const Rect &theSrcRect, const Color &theColor, int theDrawMode)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = OutputFilteringMode::MODE_LINEAR;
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
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplStretchBltMirror(Image *theImage,
                                        const Rect &theDestRectOrig,
                                        const Rect &theSrcRect,
                                        const Rect &theClipRect,
                                        const Color &theColor,
                                        int theDrawMode,
                                        bool fastStretch)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!mDXRenderer->CreateImageTexture(aImg))
		return;

	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DirectXTextureData *>(aImg->mGPUData)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = fastStretch ? OutputFilteringMode::MODE_NEAREST : OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theDestRectOrig.mX, theDestRectOrig.mY, theDestRectOrig.mWidth, theDestRectOrig.mHeight)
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
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplBltRawTexture(void *theTexture,
                                     int theTexWidth,
                                     int theTexHeight,
                                     const Rect &theDestRect,
                                     const Rect &theSrcRect,
                                     const Rect &theClipRect,
                                     const Color &theColor,
                                     int theDrawMode,
                                     bool fastStretch)
{
	DXDrawCommand aCmd;
	aCmd.mTexture = static_cast<DXTextureResult *>(theTexture)->mTextureView;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = true;
	aCmd.mClipRect = theClipRect;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = fastStretch ? OutputFilteringMode::MODE_NEAREST : OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theDestRect.mX, theDestRect.mY, theDestRect.mWidth, theDestRect.mHeight)
	DX_GEN_UVS(theSrcRect.mX, theSrcRect.mY, theSrcRect.mWidth, theSrcRect.mHeight, theTexWidth, theTexHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplDrawLine(
    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode)
{
	DXDrawCommand aCmd;
	aCmd.mTexture = nullptr;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = OutputFilteringMode::MODE_NEAREST;

	aCmd.mIndices = { 0, 1 };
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
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplDrawLineAA(
    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode)
{
	DXDrawCommand aCmd;
	aCmd.mTexture = nullptr;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = OutputFilteringMode::MODE_LINEAR;
	aCmd.mIndices = { 0, 1 };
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
	RenderToDXTarget(aCmd);
}

void DirectXImage::ImplFillRect(const Rect &theRect, const Color &theColor, int theDrawMode)
{
	DXDrawCommand aCmd;
	aCmd.mTexture = nullptr;
	aCmd.mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	aCmd.mBlendMode = mDXRenderer->ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mDXRenderer->mCurrentUVWrapMode;
	aCmd.mHasClipRect = false;
	aCmd.mShader = (DirectXShader *)mDXRenderer->GetCurrentShader();
	aCmd.mFilterMode = OutputFilteringMode::MODE_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	DX_GEN_POINTS(theRect.mX, theRect.mY, theRect.mWidth, theRect.mHeight)
	DX_GEN_UVS(0, 0, theRect.mWidth, theRect.mHeight, theRect.mWidth, theRect.mHeight)
	DX_GEN_COLOR(theColor)
	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });
	RenderToDXTarget(aCmd);
}

#endif