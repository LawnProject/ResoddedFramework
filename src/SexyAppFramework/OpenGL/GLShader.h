#pragma once

#if SEXY_USE_OPENGL

#include <string>
#include <SDL3/SDL_video.h>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include "../Shader.h"
#include "../SexyMatrix.h"

namespace Sexy
{

struct GLShaderActivator
{
	GLuint mUniformLocation;
	void operator()(int value) const
	{
		glUniform1i(mUniformLocation, value);
	}
	void operator()(unsigned int value) const
	{
		glUniform1ui(mUniformLocation, value);
	}
	void operator()(float value) const
	{
		glUniform1f(mUniformLocation, value);
	}
	void operator()(Vec2 vec) const
	{
		glUniform2f(mUniformLocation, vec.x, vec.y);
	}
	void operator()(Vec4 vec) const
	{
		glUniform4f(mUniformLocation, vec.x, vec.y, vec.z, vec.w);
	}
	void operator()(SexyMatrix4 mat) const
	{
		glUniformMatrix4fv(mUniformLocation, 1, GL_FALSE, &mat.m[0][0]);
	}
	void operator()(Image* image) const
	{
		// ignore cause rendering handles these
	}
};
class OpenGLRenderer;

struct CompileDataToSendToStupidThread
{
	GLenum mType;
	const char *mShader;
	GLuint mShaderResult;
};

struct ProgramDataToSendToStupidThread
{
	GLuint mShader;
	GLuint *mProgramID;
};

struct LinkDataToSendToStupidThread
{
	std::unordered_map<ShaderStage, GLuint> mAttachedIds;
	GLuint mProgramID;
	GLint *mResult;
};

class GLShader : public Shader
{
  private:
	GLuint mProgramID;
	OpenGLRenderer* mRenderer;
	GLuint CompileShader(GLenum type, const std::string &source);

  public:
	GLShader(OpenGLRenderer *theRenderer);
	~GLShader();

	virtual bool AttachStage(ShaderStage theStage, const std::string &theSource);
	virtual bool Finalize();

	std::unordered_map<ShaderStage, GLuint> mAttachedIds;

	GLuint GetID() const
	{
		return mProgramID;
	}

	GLuint GetUniformLocation(const std::string &name) const;
	virtual void ApplyValues();
};

} // namespace Sexy

#endif