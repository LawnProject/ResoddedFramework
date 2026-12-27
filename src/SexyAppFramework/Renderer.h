#pragma once

#if !defined(SEXY_USE_OPENGL) && !defined(SEXY_USE_DIRECTX)
#error No rendering backend available.
#endif

#include "GPUImage.h"
#include "Shader.h"
#include "SexyMatrix.h"
#include <set>
#include <mutex>
#include <unordered_map>

#define MAX_VERTICES 16384
#define MAX_INDICES MAX_VERTICES * 6

namespace Sexy
{
enum BlendMode
{
	BLENDMODE_NONE = 0,
	BLENDMODE_NORMAL,
	BLENDMODE_ADD,
	BLENDMODE_MULTIPLY,
	NUM_BLEND_MODES,
};

enum TextureUVWrapMode
{
	UV_WRAP,
	UV_CLAMP,
};

enum ImageFlags
{
	NUM_IMAGE_FLAGS,
};

enum RendererError
{
	ERROR_NONE,
	ERROR_VSYNC,
	NUM_RENDERER_ERRORS,
};

enum OutputFilteringMode
{
	MODE_NEAREST,
	MODE_LINEAR,
	NUM_MODES,
};

enum RenderFeature
{
	FEATURE_VSYNC,
	NUM_FEATURES,
};

enum RenderingBackend
{
	BACKEND_NONE = 0,
#if SEXY_USE_OPENGL
	BACKEND_OPENGL,
#endif
#if SEXY_USE_DIRECTX
	BACKEND_DIRECTX,
#endif
	NUM_BACKENDS,
};

const std::unordered_map<RenderingBackend, std::string> gRenderBackends = {
	{ RenderingBackend::BACKEND_NONE,   "NONE"   }
#if SEXY_USE_OPENGL
	,
	{ RenderingBackend::BACKEND_OPENGL, "OPENGL" }
#endif
#if SEXY_USE_DIRECTX
	,
	{ RenderingBackend::BACKEND_DIRECTX, "DIRECTX" }
#endif
};

struct RenderingInfo
{
	int mUsedVideoMemory;
	int mNumTextures;
};

class TextureData
{
  public:
	int mWidth, mHeight;
	int mBitsChangedCount;
	int mTexMemSize;
	uint32_t mImageFlags;

	TextureData();
	virtual ~TextureData();

	virtual void ReleaseTextures()
	{
	}

	// cast theRendererData to a struct that contains the needed variables for your texture creation
	virtual void CreateTextures(MemoryImage *theImage)
	{
	}
	virtual void CheckCreateTextures(MemoryImage *theImage)
	{
	}
};

class SexyMatrix3;
class TriVertex;
class SexyAppBase;
class SysFont;

class Renderer
{
  public:
	SexyAppBase *mApp;
	int mWidth;
	int mHeight;
	Rect mPresentationRect;
	bool mSceneBegun;
	int mRefreshRate;
	bool mTriedToSetVSync;
	int mMillisecondsPerFrame;
	RenderingBackend mBackend;

	typedef std::set<MemoryImage *> ImageSet;
	ImageSet mImageSet;

	//SysFonts that have to be cleaned manually
	std::set<SysFont *> mSysFonts;

	typedef std::list<SexyMatrix3> TransformStack;
	TransformStack mTransformStack;

	std::recursive_mutex mCritSect;

	GPUImage *mScreenImage;

	uint32_t mRedMask;
	uint32_t mGreenMask;
	uint32_t mBlueMask;
	int mRedBits;
	int mGreenBits;
	int mBlueBits;
	int mRedShift;
	int mGreenShift;
	int mBlueShift;

	TextureUVWrapMode mCurrentUVWrapMode;

	Shader *mDefaultShader;
	Shader *mCurrentShader;

	static bool gRenderingPreDrawError;
	static const char *gDefaultVertexShader;
	static const char *gDefaultFragmentShader;

  public:
	Renderer(SexyAppBase *theApp);
	virtual ~Renderer();

	virtual std::string getBackendType()
	{
		for (auto backend : gRenderBackends)
		{
			if (backend.first == mBackend)
				return backend.second;
		}
		return "UNKNOWN";
	}

	virtual void Cleanup();

	virtual void AddImage(Image *theImage);
	virtual void RemoveImage(Image *theImage);
	virtual void Remove3DData(MemoryImage *theImage) = 0;

	virtual void Prepare() = 0;
	virtual bool Flush() = 0;
	virtual void End() = 0;
	virtual void SetVideoOnlyDraw(bool videoOnly) = 0;

	Shader *GetCurrentShader();

	virtual Shader *CreateShader() = 0;
	virtual void DeleteShader(Shader *theShader);

	virtual GPUImage *NewGPUImage()
	{
		return new GPUImage(this);
	}

	virtual GPUImage *GetScreenImage()
	{
		return mScreenImage;
	}

	virtual uint32_t *CaptureFrameBuffer() = 0;

	virtual void Resize() = 0;
	virtual bool Init() = 0;

	virtual RendererError UpdateVSync() = 0;

	virtual bool HasFeature(RenderFeature theFeature) = 0;

	virtual RenderingInfo GetRenderingInfo();

	virtual bool CreateImageTexture(MemoryImage *theImage) = 0;
	virtual bool RecoverBits(MemoryImage *theImage) = 0;
	virtual uint32_t *GetBitsFromTexture(void *theTexture, int theWidth, int theHeight) = 0;

	virtual void DeleteTexture(void *theTexture) = 0;
	virtual void *CreateTexture(void *thePixels, int theWidth, int theHeight) = 0;

	// Get a blend mode based on a provided draw mode from Graphics
	virtual BlendMode ChooseBlendMode(int theDrawMode);
	virtual void PushTransform(const SexyMatrix3 &theTransform, bool concatenate = true);
	virtual void PopTransform();

	virtual void Blt(Image *theImage,
	                 float theX,
	                 float theY,
	                 const Rect &theSrcRect,
	                 const Color &theColor,
	                 int theDrawMode,
	                 bool linearFilter = false) = 0;
	virtual void BltClipF(Image *theImage,
	                      float theX,
	                      float theY,
	                      const Rect &theSrcRect,
	                      const Rect &theClipRect,
	                      const Color &theColor,
	                      int theDrawMode) = 0;
	virtual void BltMirror(Image *theImage,
	                       float theX,
	                       float theY,
	                       const Rect &theSrcRect,
	                       const Color &theColor,
	                       int theDrawMode,
	                       bool linearFilter = false) = 0;
	virtual void StretchBlt(Image *theImage,
	                        const Rect &theDestRect,
	                        const Rect &theSrcRect,
	                        const Rect &theClipRect,
	                        const Color &theColor,
	                        int theDrawMode,
	                        bool fastStretch,
	                        bool mirror = false) = 0;
	virtual void BltRotated(Image *theImage,
	                        float theX,
	                        float theY,
	                        const Rect &theClipRect,
	                        const Color &theColor,
	                        int theDrawMode,
	                        double theRot,
	                        float theRotCenterX,
	                        float theRotCenterY,
	                        const Rect &theSrcRect) = 0;
	virtual void BltTransformed(Image *theImage,
	                            const Rect &theClipRect,
	                            const Color &theColor,
	                            int theDrawMode,
	                            const Rect &theSrcRect,
	                            const SexyMatrix3 &theTransform,
	                            bool linearFilter,
	                            float theX = 0,
	                            float theY = 0,
	                            bool center = false) = 0;
	virtual void DrawLine(double theStartX,
	                      double theStartY,
	                      double theEndX,
	                      double theEndY,
	                      const Color &theColor,
	                      int theDrawMode) = 0;
	virtual void FillRect(const Rect &theRect, const Color &theColor, int theDrawMode) = 0;
	virtual void DrawTriangle(
	    const TriVertex &p1,
	    const TriVertex &p2,
	    const TriVertex &p3,
	    const Color &theColor,
	    int theDrawMode) = 0;
	virtual void DrawTriangleTex(const TriVertex &p1,
	                             const TriVertex &p2,
	                             const TriVertex &p3,
	                             const Color &theColor,
	                             int theDrawMode,
	                             Image *theTexture,
	                             bool blend = true) = 0;
	virtual void DrawTrianglesTex(const TriVertex theVertices[][3],
	                              int theNumTriangles,
	                              const Color &theColor,
	                              int theDrawMode,
	                              Image *theTexture,
	                              float tx = 0,
	                              float ty = 0,
	                              bool blend = true) = 0;
	virtual void DrawTrianglesTexStrip(const TriVertex theVertices[],
	                                   int theNumTriangles,
	                                   const Color &theColor,
	                                   int theDrawMode,
	                                   Image *theTexture,
	                                   float tx = 0,
	                                   float ty = 0,
	                                   bool blend = true) = 0;
	virtual void FillPoly(const Point theVertices[],
	                      int theNumVertices,
	                      const Rect &theClipRect,
	                      const Color &theColor,
	                      int theDrawMode,
	                      int tx,
	                      int ty) = 0;

	virtual void BltRawTexture(void *theTexture,
	                           int theTexWidth,
	                           int theTexHeight,
	                           const Rect &theDestRect,
	                           const Rect &theSrcRect,
	                           const Rect &theClipRect,
	                           const Color &theColor,
	                           int theDrawMode) = 0;


	static int gTextureCount;
	static uint64_t gUsedMemoryCount;
};
}; // namespace Sexy
