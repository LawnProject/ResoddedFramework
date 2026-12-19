#pragma once

#include "GPUImage.h"
#include "Shader.h"
#include "SexyMatrix.h"
#include <set>
#include <mutex>
#include <unordered_map>

#define MAX_VERTICES 16384

namespace Sexy
{
enum BlendMode
{
	BLENDMODE_NONE = 0,
	BLENDMODE_NORMAL,
	BLENDMODE_ADD,
	BLENDMODE_MULTIPLY,
};

enum TextureUVWrapMode
{
	UV_WRAP,
	UV_CLAMP,
};

//TODO: remove the useless ones, add new ones, reimplement useful ones

enum ImageFlags
{
	// subdivide image into fewest possible textures (may use more memory)
	ImageFlag_MinimizeNumSubdivisions = 0x0001,
	// good to use with image strips so the entire texture isn't pulled in when drawing just a piece
	ImageFlag_Use64By64Subdivisions = 0x0002,
	// images with not too many color gradients work well in this format
	ImageFlag_UseA4R4G4B4 = 0x0004,
	// non-alpha images will be stored as R5G6B5 by default so use this option if you want a 32-bit non-alpha image
	ImageFlag_UseA8R8G8B8 = 0x0008
};

enum PixelFormat
{
	PixelFormat_Unknown = 0x0000,
	PixelFormat_A8R8G8B8 = 0x0001,
	PixelFormat_A4R4G4B4 = 0x0002,
	PixelFormat_R5G6B5 = 0x0004,
	PixelFormat_Palette8 = 0x0008
};

enum RawPixelFormat
{
	RAW_FORMAT_RGBA,
	RAW_FORMAT_RGB,
	RAW_FORMAT_R,
};

enum RendererError
{
	ERROR_NONE,
	ERROR_VSYNC,
};

enum OutputFilteringMode
{
	MODE_NEAREST,
	MODE_LINEAR,
	NUM_MODES,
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
	int mTotalVideoMem;
	int mFreeVideoMem;
	int mUsedVideoMemory; //Most backends don't expose this...
	int mNumTextures;
};

class TextureData
{
  public:
	//Use casting to your backend's texture format
	void *mTexData;

	int mWidth, mHeight;
	int mBitsChangedCount;
	int mTexMemSize;
	PixelFormat mPixelFormat;
	uint32_t mImageFlags;

	TextureData();
	virtual ~TextureData();

	virtual void ReleaseTextures()
	{
	}

	// cast theRendererData to a struct that contains the needed variables for your texture creation
	virtual void CreateTextures(MemoryImage *theImage, void *theRendererData)
	{
	}
	virtual void CheckCreateTextures(MemoryImage *theImage, void *theRendererData)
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
	RenderingBackend mCurrentBackend;

	typedef std::set<MemoryImage *> ImageSet;
	ImageSet mImageSet;

	//SysFonts that have to be cleaned manually
	std::set<SysFont *> mSysFonts;

	typedef std::list<SexyMatrix3> TransformStack;
	TransformStack mTransformStack;

	static std::string mErrorString;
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
	virtual ~Renderer() = 0;

	virtual std::string getBackendType()
	{
		for (auto backend : gRenderBackends)
		{
			if (backend.first == mCurrentBackend)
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

	virtual Shader *CreateShader(const std::string &theVertShader = gDefaultVertexShader, const std::string &theFragShader = gDefaultFragmentShader) = 0;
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

	virtual void UpdateViewport() = 0;
	virtual bool Init() = 0;

	virtual RendererError UpdateVSync() = 0;

	virtual RenderingInfo GetRenderingInfo() = 0;

	virtual bool CreateImageTexture(MemoryImage *theImage) = 0;
	virtual bool RecoverBits(MemoryImage *theImage) = 0;
	virtual uint32_t *GetBitsFromTexture(void *theTexture, int theWidth, int theHeight) = 0;

	virtual void DeleteTexture(void *theTexture) = 0;
	virtual void *CreateTexture(void *thePixels, int theWidth, int theHeight, RawPixelFormat thePixelFormat, int theAlignment = 4) = 0;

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
};
}; // namespace Sexy
