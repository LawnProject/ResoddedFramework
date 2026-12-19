#pragma once
#if SEXY_USE_DIRECTX
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

#include "Renderer.h"
#include "DirectXImage.h"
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

class DirectXTextureData : public TextureData
{
  public:
	DirectXTextureData();

	virtual void ReleaseTextures();

	virtual void CreateTextures(MemoryImage *theImage, void *theRendererData);
	virtual void CheckCreateTextures(MemoryImage *theImage, void *theRendererData);
};

class DirectXRenderer : public Renderer
{

  public:
	IDXGISwapChain *mSwapChain;
	ID3D11Device *mDevice;
	ID3D11DeviceContext *mDeviceContext;
	ID3D11RenderTargetView *mRenderTargetView;
	XMMATRIX mProjectionMatrix;
	XMMATRIX mOrthoMatrix;
	D3D11_VIEWPORT mViewport;

	static int gDirectXTextureCount;
	static uint64_t gDirectUsedMemoryCount;

  public:
	DirectXRenderer(SexyAppBase *theApp);
	virtual ~DirectXRenderer();

	virtual Shader *CreateShader(const std::string &theVertShader, const std::string &theFragShader);
	virtual void DeleteShader(Shader *theShader);

	virtual GPUImage *NewGPUImage()
	{
		return new DirectXImage(this);
	}

	virtual uint32_t *CaptureFrameBuffer();

	virtual void Cleanup();

	virtual bool Flush();
	virtual void SetVideoOnlyDraw(bool videoOnly);
	virtual void Remove3DData(MemoryImage *theImage);

	virtual void Prepare();
	virtual void End();

	virtual void DeleteTexture(void *theTexture);
	virtual void *CreateTexture(void *thePixels, int theWidth, int theHeight, RawPixelFormat thePixelFormat, int theAlignment = 4);

	virtual RenderingInfo GetRenderingInfo();

	virtual void UpdateViewport();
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
};
}; // namespace Sexy
#endif