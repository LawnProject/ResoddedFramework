#pragma once
#if SEXY_USE_DIRECTX

#include "GPUImage.h"
#include "DirectXRenderer.h"

namespace Sexy
{

class Renderer;
class SysFont;

class DirectXImage : public GPUImage
{
  protected:
	friend class SysFont;

  public:
	DirectXRenderer *mDXRenderer;

	ID3D11Texture2D *mRenderTexture;
	ID3D11RenderTargetView *mRenderTargetView;
	ID3D11ShaderResourceView *mRenderTextureShaderView;
	XMMATRIX mProjectionMatrix;
	D3D11_VIEWPORT mViewport;

  private:
	void Init();
	void RenderToDXTarget(const DXDrawCommand& command); //because i don't want to write the same DX rendering code 400 times

  public:
	bool GenerateSurface();
	void DeleteSurface();

	virtual void BitsChanged();

  public:
	DirectXImage();
	DirectXImage(Renderer *theRenderer);
	virtual ~DirectXImage() override;

	virtual bool LockSurface();
	virtual bool UnlockSurface();
	virtual void PreTextureDraw();

	virtual uint32_t *GetBits();

	virtual void Clear();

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