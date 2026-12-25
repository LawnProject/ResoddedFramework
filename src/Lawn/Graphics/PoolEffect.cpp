#include <Graphics/PoolEffect.h>
#include <LawnApp.h>
#include <Common/Resources.h>
#include <Common/GameConstants.h>
#include <TodLib/TodDebug.h>
#include <SexyAppFramework/GPUImage.h>
#include <SexyAppFramework/Graphics.h>
#include <SexyAppFramework/Renderer.h>

const char *gPoolFragmentShader = R"glsl(
#version 330 core

in vec2 vPos;
in vec2 vTexCoord;
in vec4 vColor;

uniform sampler2D uCausticEffect;
uniform sampler2D uTexture;
uniform bool uUseTexture;
uniform int uBlendMode;
uniform int uPoolCounter;

out vec4 FragColor;

uint GetCaustic(uint u, uint v)
{
	float aPixel = texelFetch(uCausticEffect, ivec2(u, v), 0).r * 255;
	return uint(round(aPixel));
}

uint BilinearLookupFixedPoint(uint u, uint v)
{
	uint timeU = u & 0xFFFF0000U;
	uint timeV = v & 0xFFFF0000U;
	uint factorU1 = ((u - timeU) & 0x0000FFFEU) + 1U;
	uint factorV1 = ((v - timeV) & 0x0000FFFEU) + 1U;
	uint factorU0 = 65536U - factorU1;
	uint factorV0 = 65536U - factorV1;
	uint indexU0 = (timeU >> 16U) % 256U;
	uint indexU1 = ((timeU >> 16U) + 1U) % 256U;
	uint indexV0 = (timeV >> 16) % 256U;
	uint indexV1 = ((timeV >> 16U) + 1U) % 256U;

	return ((((factorU0 * factorV1) / 65536U) * GetCaustic(indexU0, indexV1)) / 65536U) +
	       ((((factorU1 * factorV1) / 65536U) * GetCaustic(indexU1, indexV1)) / 65536U) +
	       ((((factorU0 * factorV0) / 65536U) * GetCaustic(indexU0, indexV0)) / 65536U) +
	       ((((factorU1 * factorV0) / 65536U) * GetCaustic(indexU1, indexV0)) / 65536U);
}

void main() 
{
	uint x = uint(fract(vTexCoord.x) * 128.0); // CAUSTIC_IMAGE_WIDTH
	uint y = uint(fract(vTexCoord.y) * 64.0);
	uint counter = uint(uPoolCounter);

	uint timeV1 = (256U - y) << 17U;
	uint timeV0 = y << 17U;
	uint timeU = x << 17U;
	uint timePool0 = counter << 16U;
	uint timePool1 = ((counter & 65535U) + 1U) << 16U;
	uint a1 = BilinearLookupFixedPoint(timeU - timePool1 / 6U, timeV1 + timePool0 / 8U);
	uint a0 = BilinearLookupFixedPoint(timeU + timePool0 / 10U, timeV0);
	uint a = ((a0 + a1) / 2U);

	uint alpha;
	if (a >= 160U)
	{
		alpha = 255U - 2U * (a - 160U);
	}
	else if (a >= 128U)
	{
		alpha = 5U * (a - 128U);
	}
	else
	{
		alpha = 0U;
	}

	vec4 src = vec4(1.0, 1.0, 1.0, (alpha / 3U) / 255.0);
	if (uBlendMode == 2)
	{
		FragColor = vec4(src.rgb * src.a, src.a);
	}
	else
	{
		FragColor = src * vColor;
	}
}
)glsl";
void PoolEffect::PoolEffectInitialize()
{
	TodHesitationBracket aHesitation("PoolEffectInitialize");

	mApp = gLawnApp;

	mCausticImage = new MemoryImage(gSexyAppBase);
	mCausticImage->mWidth = CAUSTIC_IMAGE_WIDTH;
	mCausticImage->mHeight = CAUSTIC_IMAGE_HEIGHT;
	mCausticImage->mBits = new uint32_t[CAUSTIC_IMAGE_WIDTH * CAUSTIC_IMAGE_HEIGHT + 1];
	mCausticImage->mHasTrans = true;
	mCausticImage->mHasAlpha = true;
	memset(mCausticImage->mBits, 0xFF, CAUSTIC_IMAGE_WIDTH * CAUSTIC_IMAGE_HEIGHT * 4);
	mCausticImage->mBits[CAUSTIC_IMAGE_WIDTH * CAUSTIC_IMAGE_HEIGHT] = MEMORYCHECK_ID;

	mShader = mApp->mRenderer->CreateShader();
	mShader->AttachStage(STAGE_FRAGMENT, gPoolFragmentShader);
	mShader->Finalize();
}

void PoolEffect::PoolEffectDispose()
{
	delete mCausticImage;
	mApp->mRenderer->DeleteShader(mShader);
}

void PoolEffect::PoolEffectDraw(Sexy::Graphics *g, bool theIsNight)
{
	if (!mApp->Is3DAccelerated())
	{
		if (theIsNight)
		{
			g->DrawImage(IMAGE_POOL_NIGHT, 34, 278);
		}
		else
		{
			g->DrawImage(IMAGE_POOL, 34, 278);
		}
		return;
	}

	float aGridSquareX = IMAGE_POOL->GetWidth() / 15.0f;
	float aGridSquareY = IMAGE_POOL->GetHeight() / 5.0f;
	float aOffsetArray[3][16][6][2] = { 0 };
	for (int x = 0; x <= 15; x++)
	{
		for (int y = 0; y <= 5; y++)
		{
			aOffsetArray[2][x][y][0] = x / 15.0f;
			aOffsetArray[2][x][y][1] = y / 5.0f;
			if (x != 0 && x != 15 && y != 0 && y != 5)
			{
				float aPoolPhase = mPoolCounter * 2 * PI;
				float aWaveTime1 = aPoolPhase / 800.0;
				float aWaveTime2 = aPoolPhase / 150.0;
				float aWaveTime3 = aPoolPhase / 900.0;
				float aWaveTime4 = aPoolPhase / 800.0;
				float aWaveTime5 = aPoolPhase / 110.0;
				float xPhase = x * 3.0f * 2 * PI / 15.0f;
				float yPhase = y * 3.0f * 2 * PI / 5.0f;

				aOffsetArray[0][x][y][0] = sin(yPhase + aWaveTime2) * 0.002f + sin(yPhase + aWaveTime1) * 0.005f;
				aOffsetArray[0][x][y][1] = sin(xPhase + aWaveTime5) * 0.01f + sin(xPhase + aWaveTime3) * 0.015f +
				                           sin(xPhase + aWaveTime4) * 0.005f;
				aOffsetArray[1][x][y][0] =
				    sin(yPhase * 0.2f + aWaveTime2) * 0.015f + sin(yPhase * 0.2f + aWaveTime1) * 0.012f;
				aOffsetArray[1][x][y][1] = sin(xPhase * 0.2f + aWaveTime5) * 0.005f +
				                           sin(xPhase * 0.2f + aWaveTime3) * 0.015f +
				                           sin(xPhase * 0.2f + aWaveTime4) * 0.02f;
				aOffsetArray[2][x][y][0] +=
				    sin(yPhase + aWaveTime1 * 1.5f) * 0.004f + sin(yPhase + aWaveTime2 * 1.5f) * 0.005f;
				aOffsetArray[2][x][y][1] += sin(xPhase * 4.0f + aWaveTime5 * 2.5f) * 0.005f +
				                            sin(xPhase * 2.0f + aWaveTime3 * 2.5f) * 0.04f +
				                            sin(xPhase * 3.0f + aWaveTime4 * 2.5f) * 0.02f;
			}
			else
			{
				aOffsetArray[0][x][y][0] = 0.0f;
				aOffsetArray[0][x][y][1] = 0.0f;
				aOffsetArray[1][x][y][0] = 0.0f;
				aOffsetArray[1][x][y][1] = 0.0f;
			}
		}
	}

	int aIndexOffsetX[6] = { 0, 0, 1, 0, 1, 1 };
	int aIndexOffsetY[6] = { 0, 1, 1, 0, 1, 0 };
	TriVertex aVertArray[3][150][3];

	for (int x = 0; x < 15; x++)
	{
		for (int y = 0; y < 5; y++)
		{
			for (int aLayer = 0; aLayer < 3; aLayer++)
			{
				TriVertex *pVert = &aVertArray[aLayer][x * 10 + y * 2][0];
				for (int aVertIndex = 0; aVertIndex < 6; aVertIndex++, pVert++)
				{
					int aIndexX = x + aIndexOffsetX[aVertIndex];
					int aIndexY = y + aIndexOffsetY[aVertIndex];
					if (aLayer == 2)
					{
						pVert->x = (704.0f / 15.0f) * aIndexX + 45.0f;
						pVert->y = 30.0f * aIndexY + 288.0f;
						pVert->u = aOffsetArray[2][aIndexX][aIndexY][0] + aIndexX / 15.0f;
						pVert->v = aOffsetArray[2][aIndexX][aIndexY][1] + aIndexY / 5.0f;

						if (!g->mClipRect.Contains(pVert->x, pVert->y))
						{
							pVert->color = 0x00FFFFFFUL;
						}
						else if (aIndexX == 0 || aIndexX == 15 || aIndexY == 0)
						{
							pVert->color = 0x20FFFFFFUL;
						}
						else if (theIsNight)
						{
							pVert->color = 0x30FFFFFFUL;
						}
						else
						{
							pVert->color = aIndexX <= 7 ? 0xC0FFFFFFUL : 0x80FFFFFFUL;
						}
					}
					else
					{
						pVert->color = 0xFFFFFFFFUL;
						pVert->x = aIndexX * aGridSquareX + 35.0f;
						pVert->y = aIndexY * aGridSquareY + 279.0f;
						pVert->u = aOffsetArray[aLayer][aIndexX][aIndexY][0] + aIndexX / 15.0f;
						pVert->v = aOffsetArray[aLayer][aIndexX][aIndexY][1] + aIndexY / 5.0f;
						if (!g->mClipRect.Contains(pVert->x, pVert->y))
						{
							pVert->color = 0x00FFFFFFUL;
						}
					}
				}
			}
		}
	}

	if (theIsNight)
	{
		g->DrawTrianglesTex(IMAGE_POOL_BASE_NIGHT, aVertArray[0], 150);
		g->DrawTrianglesTex(IMAGE_POOL_SHADING_NIGHT, aVertArray[1], 150);
	}
	else
	{
		g->DrawTrianglesTex(IMAGE_POOL_BASE, aVertArray[0], 150);
		g->DrawTrianglesTex(IMAGE_POOL_SHADING, aVertArray[1], 150);
	}

	mShader->SetValue("uPoolCounter", mPoolCounter);
	mShader->SetValue("uCausticEffect", IMAGE_POOL_CAUSTIC_EFFECT);
	mApp->mRenderer->mCurrentShader = mShader;

	Renderer *aRenderer = ((GPUImage *)g->mDestImage)->mRenderer;
	aRenderer->mCurrentUVWrapMode = UV_WRAP;
	g->DrawTrianglesTex(mCausticImage, aVertArray[2], 150);
	aRenderer->mCurrentUVWrapMode = UV_CLAMP;

	mApp->mRenderer->mCurrentShader = nullptr;
}

void PoolEffect::PoolEffectUpdate()
{
	++mPoolCounter;
}