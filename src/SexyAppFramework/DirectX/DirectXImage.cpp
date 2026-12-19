#if SEXY_USE_DIRECTX

#include "DirectXImage.h"

using namespace Sexy;

DirectXImage::DirectXImage()
{
}

DirectXImage::DirectXImage(Renderer *theRenderer) : GPUImage(theRenderer)
{
}

DirectXImage::~DirectXImage()
{
}

void DirectXImage::Init()
{
}

void DirectXImage::DeleteAllNonSurfaceData()
{
}

bool DirectXImage::GenerateSurface()
{
	return false;
}

void DirectXImage::DeleteSurface()
{
}

void *DirectXImage::GetSurface()
{
	return nullptr;
}

void DirectXImage::BitsChanged()
{
}

bool DirectXImage::LockSurface()
{
	return false;
}

bool DirectXImage::UnlockSurface()
{
	return false;
}

void DirectXImage::CreateImageBuffers()
{
}

void DirectXImage::PreTextureDraw()
{
}

void DirectXImage::SetSurface(void *theSurface)
{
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

		mBits = new uint32_t[mWidth * mHeight + 1];
		mBits[mWidth * mHeight] = MEMORYCHECK_ID;

		// ADD BITS HERE :sob:

		UnlockSurface();
	}

	return mBits;
}

void DirectXImage::ImplBlt(
    Image *theImage, int theX, int theY, const Rect &theSrcRect, const Color &theColor, int theDrawMode)
{
}

void DirectXImage::ImplBltF(Image *theImage,
                            float theX,
                            float theY,
                            const Rect &theSrcRect,
                            const Rect &theClipRect,
                            const Color &theColor,
                            int theDrawMode)
{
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
}

void DirectXImage::ImplStretchBlt(Image *theImage,
                                  const Rect &theDestRect,
                                  const Rect &theSrcRect,
                                  const Rect &theClipRect,
                                  const Color &theColor,
                                  int theDrawMode,
                                  bool fastStretch)
{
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
}

void DirectXImage::ImplBltMirror(
    Image *theImage, int theX, int theY, const Rect &theSrcRect, const Color &theColor, int theDrawMode)
{
}

void DirectXImage::ImplStretchBltMirror(Image *theImage,
                                        const Rect &theDestRectOrig,
                                        const Rect &theSrcRect,
                                        const Rect &theClipRect,
                                        const Color &theColor,
                                        int theDrawMode,
                                        bool fastStretch)
{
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
}

void DirectXImage::ImplDrawLine(
    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode)
{
}

void DirectXImage::ImplDrawLineAA(
    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode)
{
}

void DirectXImage::ImplFillRect(const Rect &theRect, const Color &theColor, int theDrawMode)
{
}

#endif