#if SEXY_USE_OPENGL

#include "OpenGL/GLShader.h"
#include "OpenGL/OpenGLRenderer.h"
#include "Renderer.h"
#include "SexyAppBase.h"
#include "Window.h"
#include <fstream>
#include <filesystem>
#include <glm/gtc/type_ptr.hpp>
#include <SDL3/SDL_thread.h>

using namespace Sexy;

// PLEASE, ONLY USE GLSHADER IN EITHER LOADINGTREAD OR MAIN THREAD

void CompileOnMainThreadCauseYES(void *userdata)
{
	CompileDataToSendToStupidThread *aData = (CompileDataToSendToStupidThread *)userdata;
	GLuint shader = glCreateShader(aData->mType);
	aData->mShaderResult = shader;
	if (!shader)
	{
		printf("[SexyAppFramework] - OpenGL Shader creation failed: %d\n", glGetError());
		return;
	}
	const char *src = aData->mShader;
	glShaderSource(shader, 1, &src, nullptr);
	glCompileShader(shader);

	GLint success;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
	if (!success)
	{
		GLchar InfoLog[1024];
		glGetShaderInfoLog(shader, sizeof(InfoLog), NULL, InfoLog);
		printf("[SexyAppFramework] - OpenGL Shader compilation failed: %s\n", InfoLog);
		glDeleteShader(shader);
		aData->mShaderResult = 0;
	}
};

void SetupTheProgramOnMainThreadCauseYES(void *userdata)
{
	ProgramDataToSendToStupidThread *aData = (ProgramDataToSendToStupidThread *)userdata;

	if (*aData->mProgramID == 0)
		*aData->mProgramID = glCreateProgram();
	glAttachShader(*aData->mProgramID, aData->mShader);
};

void LinkOnMainThreadCauseYES(void *userdata)
{
	LinkDataToSendToStupidThread *aData = (LinkDataToSendToStupidThread *)userdata;
	glLinkProgram(aData->mProgramID);

	glGetProgramiv(aData->mProgramID, GL_LINK_STATUS, aData->mResult);
	if (*aData->mResult != GL_TRUE)
	{
		char aLog[1024];
		glGetProgramInfoLog(aData->mProgramID, sizeof(aLog), nullptr, aLog);
		printf("[SexyAppFramework] - Failed to link shader program:\n%s\n", aLog);
	}

	for (auto aShader : aData->mAttachedIds)
	{
		glDetachShader(aData->mProgramID, aShader.second);
		glDeleteShader(aShader.second);
	}
};


GLShader::GLShader(OpenGLRenderer *theRenderer)
{
	mRenderer = theRenderer;
	mProgramID = 0;
}

GLShader::~GLShader()
{
	if (mProgramID)
		glDeleteProgram(mProgramID);
}

bool GLShader::AttachStage(ShaderStage theStage, const std::string &theSource)
{
	if (mAttachedIds.find(theStage) != mAttachedIds.end())
	{
		printf("[SexyAppFramework] - Attempted to attach the %s stage to an OpenGL Shader, when it was already attached\n", theStage == STAGE_FRAGMENT ? "fragment" : "vertex");
		return false;
	}
	GLenum aType;
	switch (theStage)
	{
		case STAGE_VERTEX:
			aType = GL_VERTEX_SHADER;
			break;
		case STAGE_FRAGMENT:
			aType = GL_FRAGMENT_SHADER;
			break;
		default:
			return false;
	}
	GLuint aShaderId = CompileShader(aType, theSource);

	if (!aShaderId)
	{
		if (theStage == STAGE_VERTEX)
			printf("[SexyAppFramework] - Failed to load Vertex Shader: \n%s\n", theSource.c_str());
		if (theStage == STAGE_FRAGMENT)
			printf("[SexyAppFramework] - Failed to load Fragment Shader: \n%s\n", theSource.c_str());

		return false;
	}

	ProgramDataToSendToStupidThread aData;
	aData.mShader = aShaderId;
	aData.mProgramID = &mProgramID;
	SDL_RunOnMainThread(SetupTheProgramOnMainThreadCauseYES, &aData, true);
	mAttachedIds[theStage] = aShaderId;

	return true;
}

bool GLShader::Finalize()
{
	if (mAttachedIds.find(STAGE_VERTEX) == mAttachedIds.end())
		AttachStage(STAGE_VERTEX, Renderer::gDefaultVertexShader);
	if (mAttachedIds.find(STAGE_FRAGMENT) == mAttachedIds.end())
		AttachStage(STAGE_FRAGMENT, Renderer::gDefaultFragmentShader);

	GLint aResult;
	LinkDataToSendToStupidThread aData;
	aData.mAttachedIds = mAttachedIds;
	aData.mProgramID = mProgramID;
	aData.mResult = &aResult;
	SDL_RunOnMainThread(LinkOnMainThreadCauseYES, &aData, true);
	mAttachedIds.clear();

	return aResult == GL_TRUE;
}

GLuint GLShader::CompileShader(GLenum type, const std::string &source)
{
	CompileDataToSendToStupidThread aData;
	aData.mShader = source.c_str();
	aData.mType = type;
	aData.mShaderResult = 0;
	SDL_RunOnMainThread(CompileOnMainThreadCauseYES, &aData, true);
	return aData.mShaderResult;
}

GLuint GLShader::GetUniformLocation(const std::string &name) const
{
	GLuint pos = glGetUniformLocation(mProgramID, name.c_str());
	return pos;
}

void GLShader::ApplyValues()
{
	for (const auto &value : mValues)
	{
		std::visit(GLShaderActivator{ GetUniformLocation(value.first) }, value.second);
	}
}


#endif