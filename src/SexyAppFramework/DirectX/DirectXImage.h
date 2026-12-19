#pragma once
#if SEXY_USE_DIRECTX

#include "GPUImage.h"

namespace Sexy
{

class Renderer;
class DirectXRenderer;
class SysFont;

class DirectXImage : public GPUImage
{
  protected:
	friend class SysFont;
	void DeleteAllNonSurfaceData();

  public:
	DirectXRenderer *mGLRenderer;

  private:
	void Init();

  public:
	bool GenerateSurface();
	void DeleteSurface();

	void *GetSurface();
	virtual void BitsChanged();

  public:
	DirectXImage();
	DirectXImage(Renderer *theRenderer);
	virtual ~DirectXImage() override;

	virtual bool LockSurface();
	virtual bool UnlockSurface();
	void CreateImageBuffers();
	void PreTextureDraw();
	virtual void SetSurface(void *theSurface);

	virtual uint32_t *GetBits();

	virtual void ImplBlt(
	    Image *theImage, int theX, int theY, const Rect &theSrcRect, const Color &theColor, int theDrawMode);
	virtual void ImplBltF(Image *theImage,
	                      float theX,
	                      float theY,
	                      const Rect &theSrcRect,
	                      const Rect &theClipRect,
	                      const Color &theColor,
	                      int theDrawMode);
	virtual void ImplBltRotated(Image *theImage,
	                            float theX,
	                            float theY,
	                            const Rect &theSrcRect,
	                            const Rect &theClipRect,
	                            const Color &theColor,
	                            int theDrawMode,
	                            double theRot,
	                            float theRotCenterX,
	                            float theRotCenterY);
	virtual void ImplStretchBlt(Image *theImage,
	                            const Rect &theDestRect,
	                            const Rect &theSrcRect,
	                            const Rect &theClipRect,
	                            const Color &theColor,
	                            int theDrawMode,
	                            bool fastStretch);
	virtual void ImplBltMatrix(Image *theImage,
	                           float x,
	                           float y,
	                           const SexyMatrix3 &theMatrix,
	                           const Rect &theClipRect,
	                           const Color &theColor,
	                           int theDrawMode,
	                           const Rect &theSrcRect,
	                           bool blend);
	virtual void ImplBltTrianglesTex(Image *theTexture,
	                                 const TriVertex theVertices[][3],
	                                 int theNumTriangles,
	                                 const Rect &theClipRect,
	                                 const Color &theColor,
	                                 int theDrawMode,
	                                 float tx,
	                                 float ty,
	                                 bool blend);

	virtual void ImplBltMirror(
	    Image *theImage, int theX, int theY, const Rect &theSrcRect, const Color &theColor, int theDrawMode);
	virtual void ImplStretchBltMirror(Image *theImage,
	                                  const Rect &theDestRectOrig,
	                                  const Rect &theSrcRect,
	                                  const Rect &theClipRect,
	                                  const Color &theColor,
	                                  int theDrawMode,
	                                  bool fastStretch);

	virtual void ImplBltRawTexture(void *theTexture,
	                               int theTexWidth,
	                               int theTexHeight,
	                               const Rect &theDestRect,
	                               const Rect &theSrcRect,
	                               const Rect &theClipRect,
	                               const Color &theColor,
	                               int theDrawMode,
	                               bool fastStretch);

	virtual void ImplDrawLine(
	    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode);
	virtual void ImplDrawLineAA(
	    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode);

	virtual void ImplFillRect(const Rect &theRect, const Color &theColor, int theDrawMode);
};

} // namespace Sexy

#endif