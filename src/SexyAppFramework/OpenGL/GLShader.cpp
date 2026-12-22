#if SEXY_USE_OPENGL

#include "OpenGL/GLShader.h"
#include "Renderer.h"
#include <fstream>
#include <filesystem>
#include <glm/gtc/type_ptr.hpp>

using namespace Sexy;

GLShader::GLShader()
{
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
			printf("[SexyAppFramework] - Failed to load Fragment Shader: n%s\n", theSource.c_str());

		return false;
	}

	if (mProgramID == 0)
		mProgramID = glCreateProgram();
	glAttachShader(mProgramID, aShaderId);
	mAttachedIds[theStage] = aShaderId;

	return true;
}

bool GLShader::Finalize()
{
	if (mAttachedIds.find(STAGE_VERTEX) == mAttachedIds.end())
		AttachStage(STAGE_VERTEX, Renderer::gDefaultVertexShader);
	if (mAttachedIds.find(STAGE_FRAGMENT) == mAttachedIds.end())
		AttachStage(STAGE_FRAGMENT, Renderer::gDefaultFragmentShader);

	glLinkProgram(mProgramID);

	GLint success;
	glGetProgramiv(mProgramID, GL_LINK_STATUS, &success);
	if (success != GL_TRUE)
	{
		char aLog[1024];
		glGetProgramInfoLog(mProgramID, sizeof(aLog), nullptr, aLog);
		printf("[SexyAppFramework] - Failed to link shader program:\n%s\nError:", aLog);
	}

	for (auto aShader : mAttachedIds)
	{
		glDetachShader(mProgramID, aShader.second);
		glDeleteShader(aShader.second);
	}
	mAttachedIds.clear();

	return success == GL_TRUE;
}

GLuint GLShader::CompileShader(GLenum type, const std::string &source)
{
	GLuint shader = glCreateShader(type);
	const char *src = source.c_str();
	glShaderSource(shader, 1, &src, nullptr);
	glCompileShader(shader);

	GLint success;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

	return shader;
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