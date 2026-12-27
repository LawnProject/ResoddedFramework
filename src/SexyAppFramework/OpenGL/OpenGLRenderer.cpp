#if SEXY_USE_OPENGL
#include "OpenGLRenderer.h"
#include "SexyAppBase.h"
#include "TriVertex.h"
#include "SexyMatrix.h"
#include "Window.h"
#include "SysFont.h"
#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>
#if SEXY_USE_IMGUI
#include "ImGui/ImGuiManager.h"
#endif
#include <glm/gtc/type_ptr.hpp>

using namespace Sexy;

// 3.3 is the minimum: shaders use #version 330 core and glGenSamplers/glBindSampler require GL 3.3
static const int gGLVersions[][2] = {
	{ 4, 6 },
	{ 4, 5 },
	{ 4, 4 },
	{ 4, 3 },
	{ 4, 2 },
	{ 4, 1 },
	{ 4, 0 },
	{ 3, 3 }
};

OpenGLRenderer::OpenGLRenderer(SexyAppBase *theApp) : Renderer(theApp)
{
	mBackend = RenderingBackend::BACKEND_OPENGL;
}

OpenGLRenderer::~OpenGLRenderer()
{
	Cleanup();
}

bool OpenGLRenderer::Init()
{
	int aResult = true;

	if (mSceneBegun)
		Cleanup();

	aResult = InitGLContext() && InitBuffers();
	if (!mTriedToSetVSync)
	{
		if (!SDL_GL_SetSwapInterval(mApp->mWaitForVSync ? 1 : 0))
		{
			SDL_GL_SetSwapInterval(1);
		}
	}
	int aVSync = 0;
	SDL_GL_GetSwapInterval(&aVSync);
	mApp->mWaitForVSync = aVSync != 0;
	mApp->mVSyncBroken = aVSync == 0;
	mCurrentShader = nullptr;

	mDefaultShader = CreateShader();
	mDefaultShader->AttachStage(STAGE_VERTEX, gDefaultVertexShader);
	mDefaultShader->AttachStage(STAGE_FRAGMENT, gDefaultFragmentShader);
	if (!mDefaultShader->Finalize())
	{
		printf("[SexyAppFramework] - Failed to compile the OpenGL default shaders\n");
		DeleteShader(mDefaultShader);
		return false;
	}

	mSceneBegun = true;
	mTriedToSetVSync = true;
	Resize();
	return aResult;
}

RendererError OpenGLRenderer::UpdateVSync()
{
	if (!SDL_GL_SetSwapInterval(mApp->mWaitForVSync ? 1 : 0))
	{
		return RendererError::ERROR_VSYNC;
	}
	return RendererError::ERROR_NONE;
}

uint32_t *OpenGLRenderer::CaptureFrameBuffer()
{
	glBindFramebuffer(GL_READ_FRAMEBUFFER, mFBO);
	uint32_t *thePixels = new uint32_t[mWidth * mHeight];
	glReadPixels(0, 0, mWidth, mHeight, GL_BGRA, GL_UNSIGNED_BYTE, thePixels);
	for (int y = 0; y < mHeight / 2; ++y)
	{
		uint32_t *row = thePixels + y * mWidth;
		uint32_t *opp = thePixels + (mHeight - 1 - y) * mWidth;

		for (int x = 0; x < mWidth; ++x)
			std::swap(row[x], opp[x]);
	}

	return thePixels;
}

void OpenGLRenderer::Cleanup()
{
	mSceneBegun = false;

	Renderer::Cleanup();

	DeleteShader(mDefaultShader);

	if (mScreenImage)
		delete (OpenGLImage *)mScreenImage;
	mScreenImage = nullptr;

	ImageSet::iterator anItr;
	for (anItr = mImageSet.begin(); anItr != mImageSet.end(); ++anItr)
	{
		MemoryImage *anImage = *anItr;

		delete (OpenGLTextureData *)anImage->mGPUData;
		anImage->mGPUData = nullptr;

		OpenGLImage *anNativeImage = dynamic_cast<OpenGLImage *>(anImage);
		if (anNativeImage != nullptr && anNativeImage->mFBO != 0) //Delete the FBO incase the renderer resets
		{
			anNativeImage->DeleteSurface();
			glDeleteTextures(1, &anNativeImage->mTexID);
			glDeleteFramebuffers(1, &anNativeImage->mFBO);
			anNativeImage->mFBO = 0;
		}
	}

	mImageSet.clear();

	std::set<SysFont *>::iterator anFontItr;
	for (anFontItr = mSysFonts.begin(); anFontItr != mSysFonts.end(); ++anFontItr)
	{
		SysFont *aFont = *anFontItr;

		aFont->Reinit();
	}

	mCommandBuffer.clear();

	glDeleteTextures(1, &mFBOTexture);

	glDeleteBuffers(1, &mVBO);
	glDeleteVertexArrays(1, &mVAO);
	glDeleteFramebuffers(1, &mFBO);
	mVBO = 0;
	mVAO = 0;
	mFBO = 0;
	mFBOTexture = 0;

	glDeleteSamplers(1, &mSamplers[GL_NEAREST].mWrap);
	glDeleteSamplers(1, &mSamplers[GL_NEAREST].mClamp);
	glDeleteSamplers(1, &mSamplers[GL_LINEAR].mWrap);
	glDeleteSamplers(1, &mSamplers[GL_LINEAR].mClamp);

	//Delete the buffers that OpenGLImage has
	glDeleteBuffers(1, &OpenGLImage::gOpenGLImageVBO);
	glDeleteVertexArrays(1, &OpenGLImage::gOpenGLImageVAO);
	SDL_GL_DestroyContext(mContext);
	OpenGLImage::gOpenGLImageVBO = 0;
	OpenGLImage::gOpenGLImageVAO = 0;
}

void OpenGLRenderer::SetVideoOnlyDraw(bool videoOnly)
{
	if (mScreenImage)
		delete (OpenGLImage *)mScreenImage;
	mScreenImage = nullptr;
	mScreenImage = new OpenGLImage(this);
	mScreenImage->Create(mWidth, mHeight);
	mScreenImage->mWidth = mWidth;
	mScreenImage->mHeight = mHeight;
	mScreenImage->SetImageMode(false, false);
}

void OpenGLRenderer::Remove3DData(MemoryImage *theImage)
{
	if (theImage->mGPUData != nullptr)
	{
		delete (OpenGLTextureData *)theImage->mGPUData;
		theImage->mGPUData = nullptr;

		auto aLock = std::scoped_lock(mCritSect); // Make images thread safe
		mImageSet.erase(theImage);
	}
}

void OpenGLRenderer::DeleteShader(Shader *theShader)
{
	if (theShader)
		delete (GLShader *)theShader;
}

bool TryVersion(SDL_Window *window, int major, int minor)
{
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);

	SDL_GLContext aContext = SDL_GL_CreateContext(window);

	if (aContext)
	{
		SDL_GL_DestroyContext(aContext);
		return true;
	}

	return false;
}

bool OpenGLRenderer::InitGLContext()
{
	int aWorkingMajor = 4;
	int aWorkingMinor = 4;
	bool aFoundAWorkingVersion = false;
	for (auto &aVersion : gGLVersions)
	{
		if (TryVersion(mApp->mWindow->mInternalWindow, aVersion[0], aVersion[1]))
		{
			aWorkingMajor = aVersion[0];
			aWorkingMinor = aVersion[1];
			printf("[SexyAppFramework] - OpenGL Maximum Supported Version: %d.%d\n", aWorkingMajor, aWorkingMinor);

			aFoundAWorkingVersion = true;
			break;
		}
	}
	if (!aFoundAWorkingVersion)
		return false;
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, aWorkingMajor);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, aWorkingMinor);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
	mContext = SDL_GL_CreateContext(mApp->mWindow->mInternalWindow);

	if (!gladLoadGL())
	{
		return false;
	}

	SDL_GL_MakeCurrent(mApp->mWindow->mInternalWindow, mContext);

	mSamplers[GL_NEAREST].mWrap = 0;
	mSamplers[GL_NEAREST].mClamp = 0;
	mSamplers[GL_LINEAR].mWrap = 0;
	mSamplers[GL_LINEAR].mClamp = 0;

	SetVideoOnlyDraw(false);
	return true;
}

bool OpenGLRenderer::InitBuffers()
{
	glGenVertexArrays(1, &mVAO);
	glGenBuffers(1, &mVBO);

	glBindVertexArray(mVAO);
	glBindBuffer(GL_ARRAY_BUFFER, mVBO);

	glBufferData(GL_ARRAY_BUFFER, MAX_VERTICES * sizeof(GLVertex), nullptr, GL_DYNAMIC_DRAW);

	glGenBuffers(1, &mEBO);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mEBO);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, MAX_INDICES * sizeof(uint32_t), NULL, GL_DYNAMIC_DRAW);

	// position
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void *)offsetof(GLVertex, mPos));

	// texcoord
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void *)offsetof(GLVertex, mTexCoord));

	// color
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void *)offsetof(GLVertex, mColor));

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindVertexArray(0);

	glGenFramebuffers(1, &mFBO);
	glBindFramebuffer(GL_FRAMEBUFFER, mFBO);
	glGenTextures(1, &mFBOTexture);

	glBindTexture(GL_TEXTURE_2D, mFBOTexture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, mWidth, mHeight, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mFBOTexture, 0);

	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
	{
		printf("[SexyAppFramework] - OpenGL Framebuffer creation failed: %d\n", glCheckFramebufferStatus(GL_FRAMEBUFFER));
	}

	GLenum possiblefilters[2] = { GL_NEAREST, GL_LINEAR };
	for (int i = 0; i < 2; i++)
	{
		GLenum aFilter = possiblefilters[i];
		glGenSamplers(1, &mSamplers[aFilter].mWrap);
		glSamplerParameteri(mSamplers[aFilter].mWrap, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glSamplerParameteri(mSamplers[aFilter].mWrap, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glSamplerParameteri(mSamplers[aFilter].mWrap, GL_TEXTURE_MIN_FILTER, aFilter);
		glSamplerParameteri(mSamplers[aFilter].mWrap, GL_TEXTURE_MAG_FILTER, aFilter);
		glGenSamplers(1, &mSamplers[aFilter].mClamp);
		glSamplerParameteri(mSamplers[aFilter].mClamp, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glSamplerParameteri(mSamplers[aFilter].mClamp, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glSamplerParameteri(mSamplers[aFilter].mClamp, GL_TEXTURE_MIN_FILTER, aFilter);
		glSamplerParameteri(mSamplers[aFilter].mClamp, GL_TEXTURE_MAG_FILTER, aFilter);
	}

	return true;
}

Shader *OpenGLRenderer::CreateShader()
{
	return new GLShader(this);
}

void OpenGLRenderer::ApplyBlendMode(BlendMode mode)
{
	auto it = gGLBlendDefines.find(mode);
	if (it == gGLBlendDefines.end())
	{
		glDisable(GL_BLEND);
		return;
	}

	const auto &blend = it->second;

	glEnable(GL_BLEND);

	glBlendFuncSeparate(blend.mSrcRGB, blend.mDstRGB, blend.mSrcAlpha, blend.mDstAlpha);

	glBlendEquationSeparate(blend.mEquationRGB, blend.mEquationAlpha);
}

void OpenGLRenderer::Resize()
{
	if (!SDL_IsMainThread())
		return;

	int aWindowWidth, aWindowHeight;
	if (!SDL_GetWindowSize(mApp->mWindow->mInternalWindow, &aWindowWidth, &aWindowHeight))
		return;

	float windowAspect = (float)aWindowWidth / aWindowHeight;
	float logicalAspect = (float)mWidth / mHeight;

	int vpX, vpY, vpW, vpH;

	if (windowAspect > logicalAspect)
	{
		vpH = aWindowHeight;
		vpW = (int)(logicalAspect * vpH);
		vpX = (aWindowWidth - vpW) / 2;
		vpY = 0;
	}
	else
	{
		vpW = aWindowWidth;
		vpH = (int)(vpW / logicalAspect);
		vpX = 0;
		vpY = (aWindowHeight - vpH) / 2;
	}

	mPresentationRect = Rect(vpX, vpY, vpW, vpH);

	glDeleteTextures(1, &mFBOTexture);
	glDeleteFramebuffers(1, &mFBO);

	glGenFramebuffers(1, &mFBO);
	glBindFramebuffer(GL_FRAMEBUFFER, mFBO);
	glGenTextures(1, &mFBOTexture);

	glBindTexture(GL_TEXTURE_2D, mFBOTexture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, mWidth, mHeight, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mFBOTexture, 0);

	mProjection = glm::ortho(0.0f, (float)mWidth, (float)mHeight, 0.0f, -1.0f, 1.0f) * glm::mat4(1.0f);
}

bool OpenGLRenderer::CreateImageTexture(MemoryImage *theImage)
{
	bool wantPurge = false;

	if (theImage->mGPUData == nullptr)
	{
		theImage->mGPUData = new OpenGLTextureData();

		// The actual purging was deferred
		wantPurge = theImage->mPurgeBits;

		auto aLock = std::scoped_lock(mCritSect); // Make images thread safe
		mImageSet.insert(theImage);
	}

	OpenGLTextureData *aData = static_cast<OpenGLTextureData *>(theImage->mGPUData);
	aData->CheckCreateTextures(theImage);

	if (wantPurge)
		theImage->PurgeBits();

	return true;
}

bool OpenGLRenderer::RecoverBits(MemoryImage *theImage)
{
	if (theImage->mGPUData == nullptr)
		return false;

	OpenGLTextureData *aData = (OpenGLTextureData *)theImage->mGPUData;
	if (aData->mBitsChangedCount != theImage->mBitsChangedCount) // bits have changed since texture was created
		return false;

	// Reverse the process: copy texture data to the image
	uint32_t *aPixels = new uint32_t[aData->mWidth * aData->mHeight];
	GLuint aTexID = aData->GetTextureID();
	glBindTexture(GL_TEXTURE_2D, aTexID);
	glGetTexImage(GL_TEXTURE_2D, 0, GL_BGRA, GL_UNSIGNED_BYTE, aPixels);

	theImage->SetBits(aPixels, aData->mWidth, aData->mHeight);
	delete aPixels;

	return true;
}
uint32_t *OpenGLRenderer::GetBitsFromTexture(void *theTexture, int theWidth, int theHeight)
{
	uint32_t *aPixels = new uint32_t[theWidth * theHeight];
	GLuint aTexID = *(GLuint *)theTexture;
	glBindTexture(GL_TEXTURE_2D, aTexID);
	glGetTexImage(GL_TEXTURE_2D, 0, GL_BGRA, GL_UNSIGNED_BYTE, aPixels);

	return aPixels;
}

void OpenGLRenderer::DeleteTexture(void *theTexture)
{
	glDeleteTextures(1, (GLuint *)theTexture);
	delete (GLuint *)theTexture;
	gTextureCount--;
}

void *OpenGLRenderer::CreateTexture(void *thePixels, int theWidth, int theHeight)
{
	GLuint aTexID;
	glGenTextures(1, &aTexID);
	glBindTexture(GL_TEXTURE_2D, aTexID);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, theWidth, theHeight, 0, GL_BGRA, GL_UNSIGNED_BYTE, thePixels);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	gTextureCount++;
	GLuint *aTexPtr = new GLuint(aTexID);
	return aTexPtr;
}

bool OpenGLRenderer::HasFeature(RenderFeature theFeature)
{
	switch (theFeature)
	{
	case RenderFeature::FEATURE_VSYNC:
	{
		int anOGSync = 0;
		SDL_GL_GetSwapInterval(&anOGSync);
		bool aWorks = SDL_GL_SetSwapInterval(1);
		SDL_GL_SetSwapInterval(anOGSync);
		return aWorks;
	}
		
	default:
		return false;
	}
}

// OpenGLTextureData

OpenGLTextureData::OpenGLTextureData()
{
	mTexID = 0;
	mSourceIsFBO = false;
}

OpenGLTextureData::~OpenGLTextureData()
{
	ReleaseTextures();
}

void OpenGLTextureData::ReleaseTextures()
{
	if (mSourceIsFBO) //releasing is handled by the source
		return;
	if (mTexID != 0)
	{
		glDeleteTextures(1, &mTexID);
		mTexID = 0;
		Renderer::gTextureCount--;
		Renderer::gUsedMemoryCount -= mTexMemSize;
	}
}

GLuint OpenGLTextureData::GetTextureID()
{
	return mTexID;
}

void OpenGLTextureData::CreateTextures(MemoryImage *theImage)
{
	if (mSourceIsFBO)
		return;

	theImage->DeleteSWBuffers(); // we don't need the software buffers anymore
	theImage->CommitBits();

	bool createTexture = false;
	mSourceIsFBO = false;

	// recreate only if the WIDTH and HEIGHT changed!!! We can just update the pixels if it's the same size
	if (mWidth != theImage->mWidth || mHeight != theImage->mHeight)
	{
		ReleaseTextures();
		createTexture = true;
	}

	OpenGLImage *aNativeImage = dynamic_cast<OpenGLImage *>(theImage);
	if (aNativeImage != nullptr && aNativeImage->mTexID != 0 && aNativeImage->mFBO != 0)
	{
		createTexture = false;
		mTexID = aNativeImage->mTexID;
		mSourceIsFBO = true;
	}

	int aWidth = theImage->GetWidth();
	int aHeight = theImage->GetHeight();
	if (createTexture)
	{
		glGenTextures(1, &mTexID);
		glBindTexture(GL_TEXTURE_2D, mTexID);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, aWidth, aHeight, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, theImage->GetBits());

		Renderer::gTextureCount++;
		mTexMemSize = aWidth * aHeight * sizeof(uint32_t);
		Renderer::gUsedMemoryCount += mTexMemSize;
	}
	else if (mBitsChangedCount != theImage->mBitsChangedCount && !mSourceIsFBO)
	{
		void *aBits = theImage->GetBits();
		if (aBits)
		{
			glBindTexture(GL_TEXTURE_2D, mTexID);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, aWidth, aHeight, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, aBits);
		}
		else
		{
			printf("[SexyAppFramework] - Tried to update GPU pixels of an image with no bits\n");
		}
	}

	mWidth = theImage->mWidth;
	mHeight = theImage->mHeight;
	mBitsChangedCount = theImage->mBitsChangedCount;
}

void OpenGLTextureData::CheckCreateTextures(MemoryImage *theImage)
{
	if (GetTextureID() != 0)
	{
		if (mWidth != theImage->mWidth || mHeight != theImage->mHeight || mBitsChangedCount != theImage->mBitsChangedCount)
			CreateTextures(theImage);
		return;
	}
	CreateTextures(theImage);
}

//Rendering

void OpenGLRenderer::AddCommand(const GLDrawCommand &theCommand)
{
	if (mCommandBuffer.size() == 0 || true)
	{
		mCommandBuffer.push_back(theCommand);
		return;
	}
	if (theCommand.mShader != mDefaultShader)
	{
		mCommandBuffer.push_back(theCommand);
		Prepare();
		Flush();
		return;
	}
	GLDrawCommand &aLastCommand = mCommandBuffer.back();
	if (aLastCommand.mPrimitiveType != theCommand.mPrimitiveType ||
	    aLastCommand.mTextureID != theCommand.mTextureID ||
	    aLastCommand.mBlendMode != theCommand.mBlendMode ||
	    aLastCommand.mFilterMode != theCommand.mFilterMode ||
	    aLastCommand.mHasClipRect != theCommand.mHasClipRect ||
	    (aLastCommand.mHasClipRect && theCommand.mHasClipRect && (aLastCommand.mClipRect.mX != theCommand.mClipRect.mX || aLastCommand.mClipRect.mY != theCommand.mClipRect.mY || aLastCommand.mClipRect.mWidth != theCommand.mClipRect.mWidth || aLastCommand.mClipRect.mHeight != theCommand.mClipRect.mHeight)) ||
	    aLastCommand.mUVWrapMode != theCommand.mUVWrapMode ||
	    aLastCommand.mShader != theCommand.mShader)
		mCommandBuffer.push_back(theCommand);
	else
	{
		uint32_t lastSize = (uint32_t)aLastCommand.mVertices.size();
		aLastCommand.mVertices.insert(aLastCommand.mVertices.end(), theCommand.mVertices.begin(), theCommand.mVertices.end());
		for (uint32_t idx : theCommand.mIndices)
			aLastCommand.mIndices.push_back(lastSize + idx);
	}

}

void OpenGLRenderer::Prepare()
{
	if (mApp->mRenderHighResolution)
	{
		glViewport(mPresentationRect.mX, mPresentationRect.mY, mPresentationRect.mWidth, mPresentationRect.mHeight);
		glScissor(mPresentationRect.mX, mPresentationRect.mY, mPresentationRect.mWidth, mPresentationRect.mHeight);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}
	else
	{
		glViewport(0, 0, mWidth, mHeight);
		glScissor(0, 0, mWidth, mHeight);
		glBindFramebuffer(GL_FRAMEBUFFER, mFBO);
	}

	glBindVertexArray(mVAO);
	glBindBuffer(GL_ARRAY_BUFFER, mVBO);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mEBO);
}

void doScissorFromTL(int x, int y, int w, int h, int screenHeight)
{
	glScissor(x, screenHeight - h - y, w, h);
}

bool OpenGLRenderer::Flush()
{
	if (mCommandBuffer.empty())
	{
		return !gRenderingPreDrawError;
	}

	GLShader *theShader = (GLShader *)mDefaultShader;
	glUseProgram(theShader->GetID());
	SexyMatrix4 aMat;
	memcpy(aMat.m, glm::value_ptr(mProjection), sizeof(aMat.m)); // to not create extra overrides
	theShader->SetValue("uProjection", aMat);
	for (const auto &cmd : mCommandBuffer)
	{
		if (cmd.mVertices.size() > MAX_VERTICES)
			continue; // Add a warning

		ApplyBlendMode(cmd.mBlendMode);

		GLuint aSamplerId = cmd.mUVWrapMode == UV_WRAP ? mSamplers[cmd.mFilterMode].mWrap : mSamplers[cmd.mFilterMode].mClamp;
		glBindSampler(0, aSamplerId);
		if (cmd.mHasClipRect)
		{
			glEnable(GL_SCISSOR_TEST);
			if (mApp->mRenderHighResolution)
			{
				float scaleX = (float)mPresentationRect.mWidth / mWidth;
				float scaleY = (float)mPresentationRect.mHeight / mHeight;

				int sX = (int)(cmd.mClipRect.mX * scaleX);
				int sY = (int)(cmd.mClipRect.mY * scaleY);
				int sW = (int)(cmd.mClipRect.mWidth * scaleX);
				int sH = (int)(cmd.mClipRect.mHeight * scaleY);
				doScissorFromTL(mPresentationRect.mX + sX, mPresentationRect.mY + sY, sW, sH, mPresentationRect.mHeight);
			}
			else
				doScissorFromTL(cmd.mClipRect.mX, cmd.mClipRect.mY, cmd.mClipRect.mWidth, cmd.mClipRect.mHeight, mHeight);
		}
		else
			glDisable(GL_SCISSOR_TEST);
		if (cmd.mShader && theShader != cmd.mShader)
		{
			theShader = cmd.mShader;
			glUseProgram(theShader->GetID());
			theShader->SetValue("uProjection", aMat);
		}

		theShader->SetValue("uUseTexture", (cmd.mTextureID != 0));
		theShader->SetValue("uBlendMode", cmd.mBlendMode - 1);

		theShader->ApplyValues();
		int aSlot = 1;
		for (auto value : theShader->mValues)
		{
			if (std::holds_alternative<Image *>(value.second))
			{
				GPUImage *anInternalImage = (GPUImage *)std::get<Image *>(value.second);
				GLuint aTexId = *(GLuint *)(anInternalImage->GetSurface());
				glActiveTexture(GL_TEXTURE0 + aSlot);
				glBindTexture(GL_TEXTURE_2D, aTexId);
				glBindSampler(aSlot, aSamplerId);
				glUniform1i(theShader->GetUniformLocation(value.first), aSlot);
				aSlot++;
			}
		}
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, cmd.mTextureID);
		glBufferSubData(GL_ARRAY_BUFFER, 0, cmd.mVertices.size() * sizeof(GLVertex), cmd.mVertices.data());
		glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, cmd.mIndices.size() * sizeof(uint32_t), cmd.mIndices.data());
		glDrawElements(cmd.mPrimitiveType, cmd.mIndices.size(), GL_UNSIGNED_INT, nullptr);
	}
	mCommandBuffer.clear();
	return !gRenderingPreDrawError;
}

void OpenGLRenderer::End()
{
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindVertexArray(0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_BLEND);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

	if (!mApp->mRenderHighResolution)
	{
		glBlitFramebuffer(0, 0, mWidth, mHeight, mPresentationRect.mX, mPresentationRect.mY,
		                  mPresentationRect.mX + mPresentationRect.mWidth,
		                  mPresentationRect.mY + mPresentationRect.mHeight, GL_COLOR_BUFFER_BIT, mApp->mScreenFiltering == MODE_LINEAR ? GL_LINEAR : GL_NEAREST);
	}


#if SEXY_USE_IMGUI
	mApp->mImGuiManager->Flush();
#endif
	SDL_GL_SwapWindow(mApp->mWindow->mInternalWindow);
}

void OpenGLRenderer::Blt(Image *theImage,
                         float theX,
                         float theY,
                         const Rect &theSrcRect,
                         const Color &theColor,
                         int theDrawMode,
                         bool linearFilter)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mFilterMode = linearFilter ? GL_LINEAR : GL_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };

	glm::vec2 p0 = { theX, theY };
	glm::vec2 p1 = { theX + theSrcRect.mWidth, theY };
	glm::vec2 p2 = { theX + theSrcRect.mWidth, theY + theSrcRect.mHeight };
	glm::vec2 p3 = { theX, theY + theSrcRect.mHeight };

	float u0 = (float)theSrcRect.mX / (float)theImage->mWidth;
	float v0 = (float)theSrcRect.mY / (float)theImage->mHeight;
	float u1 = (float)(theSrcRect.mX + theSrcRect.mWidth) / (float)theImage->mWidth;
	float v1 = (float)(theSrcRect.mY + theSrcRect.mHeight) / (float)theImage->mHeight;

	glm::vec2 uv0 = { u0, v0 };
	glm::vec2 uv1 = { u1, v0 };
	glm::vec2 uv2 = { u1, v1 };
	glm::vec2 uv3 = { u0, v1 };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	AddCommand(aCmd);
}

void OpenGLRenderer::BltClipF(Image *theImage,
                              float theX,
                              float theY,
                              const Rect &theSrcRect,
                              const Rect &theClipRect,
                              const Color &theColor,
                              int theDrawMode)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	if (theClipRect != mPresentationRect)
	{
		aCmd.mHasClipRect = true;
		aCmd.mClipRect = theClipRect;
	}

	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mFilterMode = mApp->mScreenFiltering ? GL_LINEAR : GL_NEAREST;
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };

	glm::vec2 p0 = { theX, theY };
	glm::vec2 p1 = { theX + theSrcRect.mWidth, theY };
	glm::vec2 p2 = { theX + theSrcRect.mWidth, theY + theSrcRect.mHeight };
	glm::vec2 p3 = { theX, theY + theSrcRect.mHeight };

	float u0 = (float)theSrcRect.mX / (float)theImage->mWidth;
	float v0 = (float)theSrcRect.mY / (float)theImage->mHeight;
	float u1 = (float)(theSrcRect.mX + theSrcRect.mWidth) / (float)theImage->mWidth;
	float v1 = (float)(theSrcRect.mY + theSrcRect.mHeight) / (float)theImage->mHeight;

	glm::vec2 uv0 = { u0, v0 };
	glm::vec2 uv1 = { u1, v0 };
	glm::vec2 uv2 = { u1, v1 };
	glm::vec2 uv3 = { u0, v1 };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	AddCommand(aCmd);
}

void OpenGLRenderer::BltMirror(Image *theImage,
                               float theX,
                               float theY,
                               const Rect &theSrcRect,
                               const Color &theColor,
                               int theDrawMode,
                               bool linearFilter)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mFilterMode = linearFilter ? GL_LINEAR : GL_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };

	glm::vec2 p0 = { theX, theY };
	glm::vec2 p1 = { theX + theSrcRect.mWidth, theY };
	glm::vec2 p2 = { theX + theSrcRect.mWidth, theY + theSrcRect.mHeight };
	glm::vec2 p3 = { theX, theY + theSrcRect.mHeight };

	float u0 = (float)theSrcRect.mX / (float)theImage->mWidth;
	float v0 = (float)theSrcRect.mY / (float)theImage->mHeight;
	float u1 = (float)(theSrcRect.mX + theSrcRect.mWidth) / (float)theImage->mWidth;
	float v1 = (float)(theSrcRect.mY + theSrcRect.mHeight) / (float)theImage->mHeight;

	std::swap(u0, u1);

	glm::vec2 uv0 = { u0, v0 };
	glm::vec2 uv1 = { u1, v0 };
	glm::vec2 uv2 = { u1, v1 };
	glm::vec2 uv3 = { u0, v1 };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	AddCommand(aCmd);
}

void OpenGLRenderer::StretchBlt(Image *theImage,
                                const Rect &theDestRect,
                                const Rect &theSrcRect,
                                const Rect &theClipRect,
                                const Color &theColor,
                                int theDrawMode,
                                bool fastStretch,
                                bool mirror)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	if (theClipRect != mPresentationRect)
	{
		aCmd.mHasClipRect = true;
		aCmd.mClipRect = theClipRect;
	}
	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mFilterMode = fastStretch ? GL_LINEAR : GL_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };

	glm::vec2 p0 = { theDestRect.mX, theDestRect.mY };
	glm::vec2 p1 = { theDestRect.mX + theDestRect.mWidth, theDestRect.mY };
	glm::vec2 p2 = { theDestRect.mX + theDestRect.mWidth, theDestRect.mY + theDestRect.mHeight };
	glm::vec2 p3 = { theDestRect.mX, theDestRect.mY + theDestRect.mHeight };

	float u0 = (float)theSrcRect.mX / (float)theImage->mWidth;
	float v0 = (float)theSrcRect.mY / (float)theImage->mHeight;
	float u1 = (float)(theSrcRect.mX + theSrcRect.mWidth) / (float)theImage->mWidth;
	float v1 = (float)(theSrcRect.mY + theSrcRect.mHeight) / (float)theImage->mHeight;

	if (mirror)
	{
		std::swap(u0, u1);
	}

	glm::vec2 uv0 = { u0, v0 };
	glm::vec2 uv1 = { u1, v0 };
	glm::vec2 uv2 = { u1, v1 };
	glm::vec2 uv3 = { u0, v1 };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	AddCommand(aCmd);
}

void OpenGLRenderer::BltRotated(Image *theImage,
                                float theX,
                                float theY,
                                const Rect &theClipRect,
                                const Color &theColor,
                                int theDrawMode,
                                double theRot,
                                float theRotCenterX,
                                float theRotCenterY,
                                const Rect &theSrcRect)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	if (theClipRect != mPresentationRect)
	{
		aCmd.mHasClipRect = true;
		aCmd.mClipRect = theClipRect;
	}
	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	aCmd.mFilterMode = mApp->mScreenFiltering ? GL_LINEAR : GL_NEAREST;

	glm::vec2 p0 = { theX, theY };
	glm::vec2 p1 = { theX + theSrcRect.mWidth, theY };
	glm::vec2 p2 = { theX + theSrcRect.mWidth, theY + theSrcRect.mHeight };
	glm::vec2 p3 = { theX, theY + theSrcRect.mHeight };

	float radians = glm::radians(theRot);
	glm::vec2 center = { theRotCenterX + theX, theRotCenterY + theY };
	p0 = RotatePointAroundPivot(p0, center, radians);
	p1 = RotatePointAroundPivot(p1, center, radians);
	p2 = RotatePointAroundPivot(p2, center, radians);
	p3 = RotatePointAroundPivot(p3, center, radians);

	float u0 = (float)theSrcRect.mX / (float)theImage->mWidth;
	float v0 = (float)theSrcRect.mY / (float)theImage->mHeight;
	float u1 = (float)(theSrcRect.mX + theSrcRect.mWidth) / (float)theImage->mWidth;
	float v1 = (float)(theSrcRect.mY + theSrcRect.mHeight) / (float)theImage->mHeight;

	glm::vec2 uv0 = { u0, v0 };
	glm::vec2 uv1 = { u1, v0 };
	glm::vec2 uv2 = { u1, v1 };
	glm::vec2 uv3 = { u0, v1 };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	AddCommand(aCmd);
}

void OpenGLRenderer::BltTransformed(Image *theImage,
                                    const Rect &theClipRect,
                                    const Color &theColor,
                                    int theDrawMode,
                                    const Rect &theSrcRect,
                                    const SexyMatrix3 &theTransform,
                                    bool linearFilter,
                                    float theX,
                                    float theY,
                                    bool center)
{
	MemoryImage *aImg = (MemoryImage *)theImage;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	if (theClipRect != mPresentationRect)
	{
		aCmd.mHasClipRect = true;
		aCmd.mClipRect = theClipRect;
	}
	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mFilterMode = linearFilter ? GL_LINEAR : GL_NEAREST;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };

	float aWidth = static_cast<float>(theSrcRect.mWidth);
	float aHeight = static_cast<float>(theSrcRect.mHeight);

	glm::vec2 origin = { 0.0f, 0.0f };
	if (center)
		origin = { aWidth * 0.5f, aHeight * 0.5f };

	glm::vec2 localP0 = { -origin.x, -origin.y };
	glm::vec2 localP1 = { aWidth - origin.x, -origin.y };
	glm::vec2 localP2 = { aWidth - origin.x, aHeight - origin.y };
	glm::vec2 localP3 = { -origin.x, aHeight - origin.y };

	glm::vec2 p0 = TransformToPoint(localP0.x, localP0.y, theTransform, theX, theY);
	glm::vec2 p1 = TransformToPoint(localP1.x, localP1.y, theTransform, theX, theY);
	glm::vec2 p2 = TransformToPoint(localP2.x, localP2.y, theTransform, theX, theY);
	glm::vec2 p3 = TransformToPoint(localP3.x, localP3.y, theTransform, theX, theY);

	float u0 = (float)theSrcRect.mX / (float)theImage->mWidth;
	float v0 = (float)theSrcRect.mY / (float)theImage->mHeight;
	float u1 = (float)(theSrcRect.mX + theSrcRect.mWidth) / (float)theImage->mWidth;
	float v1 = (float)(theSrcRect.mY + theSrcRect.mHeight) / (float)theImage->mHeight;

	glm::vec2 uv0 = { u0, v0 };
	glm::vec2 uv1 = { u1, v0 };
	glm::vec2 uv2 = { u1, v1 };
	glm::vec2 uv3 = { u0, v1 };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	AddCommand(aCmd);
}

void OpenGLRenderer::DrawLine(
    double theStartX, double theStartY, double theEndX, double theEndY, const Color &theColor, int theDrawMode)
{
	GLDrawCommand aCmd;
	aCmd.mPrimitiveType = GL_LINES;
	aCmd.mTextureID = 0;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mFilterMode = mApp->mScreenFiltering ? GL_LINEAR : GL_NEAREST;
	aCmd.mShader = (GLShader *)GetCurrentShader();
	glm::vec4 color =
	    glm::vec4(theColor.mRed / 255.0f, theColor.mGreen / 255.0f, theColor.mBlue / 255.0f, theColor.mAlpha / 255.0f);
	aCmd.mVertices.push_back({
	    { theStartX, theStartY },
	    {},
	    color
    });
	aCmd.mVertices.push_back({
	    { theEndX, theEndY },
	    {},
	    color
    });
	aCmd.mIndices = { 0, 1 };

	AddCommand(aCmd);
}

void OpenGLRenderer::FillRect(const Rect &theRect, const Color &theColor, int theDrawMode)
{
	GLDrawCommand aCmd;
	aCmd.mTextureID = 0;
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	aCmd.mFilterMode = mApp->mScreenFiltering ? GL_LINEAR : GL_NEAREST;

	glm::vec2 p0 = { theRect.mX, theRect.mY };
	glm::vec2 p1 = { theRect.mX + theRect.mWidth, theRect.mY };
	glm::vec2 p2 = { theRect.mX + theRect.mWidth, theRect.mY + theRect.mHeight };
	glm::vec2 p3 = { theRect.mX, theRect.mY + theRect.mHeight };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	glm::vec2 uv0 = { 0, 0 };
	glm::vec2 uv1 = { 1, 0 };
	glm::vec2 uv2 = { 1, 1 };
	glm::vec2 uv3 = { 0, 1 };

	aCmd.mVertices.push_back({ p0, { uv0 }, aColor });
	aCmd.mVertices.push_back({ p1, { uv1 }, aColor });
	aCmd.mVertices.push_back({ p2, { uv2 }, aColor });
	aCmd.mVertices.push_back({ p3, { uv3 }, aColor });

	AddCommand(aCmd);
}

void OpenGLRenderer::DrawTriangle(
    const TriVertex &p1, const TriVertex &p2, const TriVertex &p3, const Color &theColor, int theDrawMode)
{
	GLDrawCommand aCmd;
	aCmd.mTextureID = 0;
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mUVWrapMode = mCurrentUVWrapMode;

	glm::vec2 vert0 = { p1.x, p1.y };
	glm::vec2 vert1 = { p2.x, p2.y };
	glm::vec2 vert2 = { p3.x, p3.y };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	Color aP1Color = Color(p1.color);
	Color aP2Color = Color(p2.color);
	Color aP3Color = Color(p3.color);

	glm::vec4 aColor1 = { (float)aP1Color.mRed / 255.0f,
		                  (float)aP1Color.mGreen / 255.0f,
		                  (float)aP1Color.mBlue / 255.0f,
		                  (float)aP1Color.mAlpha / 255.0f };

	glm::vec4 aColor2 = { (float)aP2Color.mRed / 255.0f,
		                  (float)aP2Color.mGreen / 255.0f,
		                  (float)aP2Color.mBlue / 255.0f,
		                  (float)aP2Color.mAlpha / 255.0f };

	glm::vec4 aColor3 = { (float)aP3Color.mRed / 255.0f,
		                  (float)aP3Color.mGreen / 255.0f,
		                  (float)aP3Color.mBlue / 255.0f,
		                  (float)aP3Color.mAlpha / 255.0f };

	//Like the "documentation" wants
	if (p1.color == 0)
		aColor1 = { 1, 1, 1, 1 };
	if (p2.color == 0)
		aColor2 = { 1, 1, 1, 1 };
	if (p3.color == 0)
		aColor3 = { 1, 1, 1, 1 };

	aCmd.mVertices.push_back({
	    vert0, { p1.u, p1.v },
         aColor
    });
	aCmd.mVertices.push_back({
	    vert1, { p2.u, p2.v },
         aColor
    });
	aCmd.mVertices.push_back({
	    vert2, { p3.u, p3.v },
         aColor
    });
	aCmd.mIndices = { 0, 1, 2 };

	AddCommand(aCmd);
}

void OpenGLRenderer::DrawTriangleTex(const TriVertex &p1,
                                     const TriVertex &p2,
                                     const TriVertex &p3,
                                     const Color &theColor,
                                     int theDrawMode,
                                     Image *theTexture,
                                     bool blend)
{
	MemoryImage *aImg = (MemoryImage *)theTexture;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mFilterMode = blend ? GL_LINEAR : GL_NEAREST;

	glm::vec2 vert0 = { p1.x, p1.y };
	glm::vec2 vert1 = { p2.x, p2.y };
	glm::vec2 vert2 = { p3.x, p3.y };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	Color aP1Color = Color(p1.color);
	Color aP2Color = Color(p2.color);
	Color aP3Color = Color(p3.color);

	glm::vec4 aColor1 = { (float)aP1Color.mRed / 255.0f,
		                  (float)aP1Color.mGreen / 255.0f,
		                  (float)aP1Color.mBlue / 255.0f,
		                  (float)aP1Color.mAlpha / 255.0f };

	glm::vec4 aColor2 = { (float)aP2Color.mRed / 255.0f,
		                  (float)aP2Color.mGreen / 255.0f,
		                  (float)aP2Color.mBlue / 255.0f,
		                  (float)aP2Color.mAlpha / 255.0f };

	glm::vec4 aColor3 = { (float)aP3Color.mRed / 255.0f,
		                  (float)aP3Color.mGreen / 255.0f,
		                  (float)aP3Color.mBlue / 255.0f,
		                  (float)aP3Color.mAlpha / 255.0f };

	//Like the "documentation" wants
	if (p1.color == 0)
		aColor1 = { 1, 1, 1, 1 };
	if (p2.color == 0)
		aColor2 = { 1, 1, 1, 1 };
	if (p3.color == 0)
		aColor3 = { 1, 1, 1, 1 };

	aCmd.mVertices.push_back({
	    vert0, { p1.u, p1.v },
         aColor
    });
	aCmd.mVertices.push_back({
	    vert1, { p2.u, p2.v },
         aColor
    });
	aCmd.mVertices.push_back({
	    vert2, { p3.u, p3.v },
         aColor
    });
	aCmd.mIndices = { 0, 1, 2 };

	AddCommand(aCmd);
}

void OpenGLRenderer::DrawTrianglesTex(const TriVertex theVertices[][3],
                                      int theNumTriangles,
                                      const Color &theColor,
                                      int theDrawMode,
                                      Image *theTexture,
                                      float tx,
                                      float ty,
                                      bool blend)
{
	MemoryImage *aImg = (MemoryImage *)theTexture;

	if (!CreateImageTexture(aImg))
		return;

	GLDrawCommand aCmd;
	aCmd.mTextureID = static_cast<OpenGLTextureData *>(aImg->mGPUData)->GetTextureID();
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mFilterMode = blend ? GL_LINEAR : GL_NEAREST;
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	int anIndex = 0;

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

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

			glm::vec4 aVertColor;
			aVertColor.r = aColor.r * vertexR;
			aVertColor.g = aColor.g * vertexG;
			aVertColor.b = aColor.b * vertexB;
			aVertColor.a = aColor.a * vertexA;

			aCmd.mVertices.push_back({
			    { tv.x, tv.y },
			    { tv.u, tv.v },
			    aVertColor
            });
			aCmd.mIndices.push_back(anIndex);
			anIndex++;
		}
	}

	AddCommand(aCmd);
}

void OpenGLRenderer::DrawTrianglesTexStrip(const TriVertex theVertices[],
                                           int theNumTriangles,
                                           const Color &theColor,
                                           int theDrawMode,
                                           Image *theTexture,
                                           float tx,
                                           float ty,
                                           bool blend)
{
	TriVertex aList[100][3];
	int aTriNum = 0;
	while (aTriNum < theNumTriangles)
	{
		int aMaxTriangles = std::min(100, theNumTriangles - aTriNum);
		for (int i = 0; i < aMaxTriangles; i++)
		{
			aList[i][0] = theVertices[aTriNum + i];
			aList[i][1] = theVertices[aTriNum + i + 1];
			aList[i][2] = theVertices[aTriNum + i + 2];
		}
		DrawTrianglesTex(aList, aMaxTriangles, theColor, theDrawMode, theTexture, tx, ty, blend);
	}
}

void OpenGLRenderer::FillPoly(const Point theVertices[],
                              int theNumVertices,
                              const Rect &theClipRect,
                              const Color &theColor,
                              int theDrawMode,
                              int tx,
                              int ty)
{
	if (theNumVertices < 3)
		return;

	for (int i = 1; i < theNumVertices - 1; ++i)
	{
		TriVertex v0, v1, v2;

		v0.x = theVertices[0].mX + tx;
		v0.y = theVertices[0].mY + ty;

		v1.x = theVertices[i].mX + tx;
		v1.y = theVertices[i].mY + ty;

		v2.x = theVertices[i + 1].mX + tx;
		v2.y = theVertices[i + 1].mY + ty;

		DrawTriangle(v0, v1, v2, theColor, theDrawMode);
	}
}

void OpenGLRenderer::BltRawTexture(void *theTexture,
                                   int theTexWidth,
                                   int theTexHeight,
                                   const Rect &theDestRect,
                                   const Rect &theSrcRect,
                                   const Rect &theClipRect,
                                   const Color &theColor,
                                   int theDrawMode)
{
	GLuint aTextureID = *(GLuint *)theTexture;

	GLDrawCommand aCmd;
	aCmd.mTextureID = aTextureID;
	aCmd.mPrimitiveType = GL_TRIANGLES;
	aCmd.mBlendMode = ChooseBlendMode(theDrawMode);
	aCmd.mShader = (GLShader *)GetCurrentShader();
	aCmd.mUVWrapMode = mCurrentUVWrapMode;
	aCmd.mIndices = { 0, 1, 2, 2, 3, 0 };
	aCmd.mFilterMode = mApp->mScreenFiltering ? GL_LINEAR : GL_NEAREST;

	glm::vec2 p0 = { theDestRect.mX, theDestRect.mY };
	glm::vec2 p1 = { theDestRect.mX + theDestRect.mWidth, theDestRect.mY };
	glm::vec2 p2 = { theDestRect.mX + theDestRect.mWidth, theDestRect.mY + theDestRect.mHeight };
	glm::vec2 p3 = { theDestRect.mX, theDestRect.mY + theDestRect.mHeight };

	float u0 = (float)theSrcRect.mX / (float)theTexWidth;
	float v0 = (float)theSrcRect.mY / (float)theTexHeight;
	float u1 = (float)(theSrcRect.mX + theSrcRect.mWidth) / (float)theTexWidth;
	float v1 = (float)(theSrcRect.mY + theSrcRect.mHeight) / (float)theTexHeight;

	glm::vec2 uv0 = { u0, v0 };
	glm::vec2 uv1 = { u1, v0 };
	glm::vec2 uv2 = { u1, v1 };
	glm::vec2 uv3 = { u0, v1 };

	glm::vec4 aColor = { (float)theColor.mRed / 255.0f,
		                 (float)theColor.mGreen / 255.0f,
		                 (float)theColor.mBlue / 255.0f,
		                 (float)theColor.mAlpha / 255.0f };

	aCmd.mVertices.push_back({ p0, uv0, aColor });
	aCmd.mVertices.push_back({ p1, uv1, aColor });
	aCmd.mVertices.push_back({ p2, uv2, aColor });
	aCmd.mVertices.push_back({ p3, uv3, aColor });

	AddCommand(aCmd);
}

bool OpenGLRenderer::TestOpenGL(SDL_Window *theWindow)
{
	printf("[SexyAppFramework] - Testing OpenGL compatibility\n");

	int aWorkingMajor = 4;
	int aWorkingMinor = 4;
	bool aFoundAWorkingVersion = false;
	for (auto &aVersion : gGLVersions)
	{
		if (TryVersion(theWindow, aVersion[0], aVersion[1]))
		{
			aWorkingMajor = aVersion[0];
			aWorkingMinor = aVersion[1];
			aFoundAWorkingVersion = true;
			break;
		}
	}
	if (!aFoundAWorkingVersion)
		return false;
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, aWorkingMajor);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, aWorkingMinor);
	SDL_GLContext theContext = SDL_GL_CreateContext(theWindow);
	if (!theContext)
	{
		return false;
	}
	SDL_GL_DestroyContext(theContext);

	return true;
}

#endif
