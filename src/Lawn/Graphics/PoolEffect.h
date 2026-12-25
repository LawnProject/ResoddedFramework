#ifndef __POOLEFFECT_H__
#define __POOLEFFECT_H__

constexpr const int CAUSTIC_IMAGE_WIDTH = 128;
constexpr const int CAUSTIC_IMAGE_HEIGHT = 64;

namespace Sexy
{
class MemoryImage;
class Shader;
class Graphics;
}; // namespace Sexy

class LawnApp;
class PoolEffect
{
  public:
	Sexy::MemoryImage *mCausticImage;
	Sexy::Shader *mShader;
	LawnApp *mApp;
	int mPoolCounter;

  public:
	void PoolEffectInitialize();
	void PoolEffectDispose();
	void PoolEffectDraw(Sexy::Graphics *g, bool theIsNight);
	void PoolEffectUpdate();
};

#endif
