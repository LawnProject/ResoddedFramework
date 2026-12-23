#pragma once
#if SEXY_USE_DIRECTX
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

#include "../Renderer.h"
#include <SDL3/SDL_video.h>
#include <windows.h>
#include <d3d11.h>
#include <directxmath.h>

#include <unordered_map>
#include <vector>

using namespace DirectX;

namespace Sexy
{
class TriVertex;
class SexyMatrix;
class SexyAppBase;
class DirectXShader;

class DirectXTextureData : public TextureData
{
  public:
	ID3D11Device *mDevice;
	ID3D11DeviceContext *mDeviceContext;
	ID3D11Texture2D *mTexture;
	ID3D11ShaderResourceView *mTextureView;
	bool mIsTarget;
	DirectXTextureData(ID3D11Device *theDevice, ID3D11DeviceContext* theContext);

	virtual void ReleaseTextures();

	virtual void CreateTextures(MemoryImage *theImage);
	virtual void CheckCreateTextures(MemoryImage *theImage);
};

struct DXVertex
{
	XMFLOAT2 pos;
	XMFLOAT2 uv;
	XMFLOAT4 color;
};

struct DXDrawCommand
{
	D3D_PRIMITIVE_TOPOLOGY mPrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	ID3D11ShaderResourceView *mTexture = nullptr;
	BlendMode mBlendMode = BLENDMODE_NORMAL;
	std::vector<DXVertex> mVertices;
	std::vector<uint32_t> mIndices;
	bool mHasClipRect = false;
	Rect mClipRect;
	TextureUVWrapMode mUVWrapMode = UV_CLAMP;
	int mFilterMode = 0; //Eh, maybe look into adding anisotropic into opengl, then make an enum
	DirectXShader *mShader;
};

struct SamplerPair
{
	ID3D11SamplerState *mLinearSampler;
	ID3D11SamplerState *mPointSampler;
};

struct DXTextureResult
{
	// we need to delete both of em!
	ID3D11Texture2D *mTexture;
	ID3D11ShaderResourceView *mTextureView;
};

class DirectXRenderer : public Renderer
{

  public:
	IDXGISwapChain *mSwapChain;
	ID3D11Device *mDevice;
	ID3D11DeviceContext *mDeviceContext;
#if DEBUG
	ID3D11Debug *mDebugger;
#endif

	ID3D11Texture2D *mRenderTexture;
	ID3D11RenderTargetView *mRenderTargetView;
	ID3D11ShaderResourceView *mRenderTextureShaderView;
	ID3D11RenderTargetView *mRenderView;
	XMMATRIX mProjectionMatrix;
	D3D11_VIEWPORT mViewport;

	ID3D11DepthStencilState *mDepthDisabledStencilState;
	ID3D11RasterizerState *mRasterState;
	std::unordered_map<TextureUVWrapMode, SamplerPair> mSamplers;
	ID3D11Buffer *mVertexBuffer;
	ID3D11Buffer *mIndexBuffer;
	std::unordered_map<BlendMode, ID3D11BlendState*> mBlendStates;
	ID3D11SamplerState *mSamplerArray[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT];

	std::vector<DXDrawCommand> mCommandBuffer;

	static int gDirectXTextureCount;
	static uint64_t gDirectUsedMemoryCount;

  public:
	DirectXRenderer(SexyAppBase *theApp);
	virtual ~DirectXRenderer();

	virtual Shader *CreateShader();
	virtual void DeleteShader(Shader *theShader);

	virtual GPUImage *NewGPUImage();

	virtual uint32_t *CaptureFrameBuffer();

	virtual void Cleanup();

	void AddCommand(const DXDrawCommand &theCommand);

	virtual bool Flush();
	virtual void SetVideoOnlyDraw(bool videoOnly);
	virtual void Remove3DData(MemoryImage *theImage);

	virtual void Prepare();
	virtual void End();

	virtual bool HasFeature(RenderFeature theFeature);

	virtual void DeleteTexture(void *theTexture);
	virtual void *CreateTexture(void *thePixels, int theWidth, int theHeight, RawPixelFormat thePixelFormat, int theAlignment = 4);

	virtual RenderingInfo GetRenderingInfo();

	virtual void Resize();
	virtual bool Init();
	virtual RendererError UpdateVSync();

	virtual bool CreateImageTexture(MemoryImage *theImage);
	virtual bool RecoverBits(MemoryImage *theImage);
	virtual uint32_t *GetBitsFromTexture(void *theTexture, int theWidth, int theHeight);

	virtual void Blt(Image *theImage,
	                 float theX,
	                 float theY,
	                 const Rect &theSrcRect,
	                 const Color &theColor,
	                 int theDrawMode,
	                 bool linearFilter = false);
	virtual void BltClipF(Image *theImage,
	                      float theX,
	                      float theY,
	                      const Rect &theSrcRect,
	                      const Rect &theClipRect,
	                      const Color &theColor,
	                      int theDrawMode);
	virtual void BltMirror(Image *theImage,
	                       float theX,
	                       float theY,
	                       const Rect &theSrcRect,
	                       const Color &theColor,
	                       int theDrawMode,
	                       bool linearFilter = false);
	virtual void StretchBlt(Image *theImage,
	                        const Rect &theDestRect,
	                        const Rect &theSrcRect,
	                        const Rect &theClipRect,
	                        const Color &theColor,
	                        int theDrawMode,
	                        bool fastStretch,
	                        bool mirror = false);
	virtual void BltRotated(Image *theImage,
	                        float theX,
	                        float theY,
	                        const Rect &theClipRect,
	                        const Color &theColor,
	                        int theDrawMode,
	                        double theRot,
	                        float theRotCenterX,
	                        float theRotCenterY,
	                        const Rect &theSrcRect);
	virtual void BltTransformed(Image *theImage,
	                            const Rect &theClipRect,
	                            const Color &theColor,
	                            int theDrawMode,
	                            const Rect &theSrcRect,
	                            const SexyMatrix3 &theTransform,
	                            bool linearFilter,
	                            float theX = 0,
	                            float theY = 0,
	                            bool center = false);
	virtual void DrawLine(
	    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode);
	virtual void FillRect(const Rect &theRect, const Color &theColor, int theDrawMode);
	virtual void DrawTriangle(
	    const TriVertex &p1, const TriVertex &p2, const TriVertex &p3, const Color &theColor, int theDrawMode);
	virtual void DrawTriangleTex(const TriVertex &p1,
	                             const TriVertex &p2,
	                             const TriVertex &p3,
	                             const Color &theColor,
	                             int theDrawMode,
	                             Image *theTexture,
	                             bool blend = true);
	virtual void DrawTrianglesTex(const TriVertex theVertices[][3],
	                              int theNumTriangles,
	                              const Color &theColor,
	                              int theDrawMode,
	                              Image *theTexture,
	                              float tx = 0,
	                              float ty = 0,
	                              bool blend = true);
	virtual void DrawTrianglesTexStrip(const TriVertex theVertices[],
	                                   int theNumTriangles,
	                                   const Color &theColor,
	                                   int theDrawMode,
	                                   Image *theTexture,
	                                   float tx = 0,
	                                   float ty = 0,
	                                   bool blend = true);
	virtual void FillPoly(const Point theVertices[],
	                      int theNumVertices,
	                      const Rect &theClipRect,
	                      const Color &theColor,
	                      int theDrawMode,
	                      int tx,
	                      int ty);

	virtual void BltRawTexture(void *theTexture,
	                           int theTexWidth,
	                           int theTexHeight,
	                           const Rect &theDestRect,
	                           const Rect &theSrcRect,
	                           const Rect &theClipRect,
	                           const Color &theColor,
	                           int theDrawMode);

	static bool TestDirectX(SDL_Window *theWindow);

	static XMFLOAT2 RotatePointAroundPivot(const XMFLOAT2 &point, const XMFLOAT2 &pivot, float angleRadians);
	static XMFLOAT2 TransformToPoint(float x, float y, const SexyMatrix3 &m, float aTransX = 0, float aTransY = 0);
};
}; // namespace Sexy
#endif