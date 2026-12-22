#pragma once

#include <string>
#include <variant>
#include <unordered_map>
#include "SexyMatrix.h"
#include "Image.h"

namespace Sexy
{

struct Vec2
{
	float x, y;
};
struct Vec4
{
	float x, y, z, w;
};

using ShaderValue = std::variant<int, unsigned int, float, Vec2, Vec4, SexyMatrix4, Image*>;

enum ShaderStage
{
	STAGE_VERTEX,
	STAGE_FRAGMENT
};

class Shader
{
  public:
	Shader() = default;
	virtual ~Shader() {};

	std::unordered_map<std::string, ShaderValue> mValues;

	virtual bool AttachStage(ShaderStage theStage, const std::string &theSource) = 0;
	virtual bool Finalize() = 0;

	void SetValue(const std::string &name, int value)
	{
		mValues[name] = value;
	}
	void SetValue(const std::string &name, unsigned int value)
	{
		mValues[name] = value;
	}
	void SetValue(const std::string &name, float value)
	{
		mValues[name] = value;
	}
	void SetValue(const std::string &name, const float &x, const float &y)
	{
		mValues[name] = Vec2{ x, y };
	}
	void SetValue(const std::string &name, const float &x, const float &y, const float &z, const float &w)
	{
		mValues[name] = Vec4{ x, y, z, w };
	}
	void SetValue(const std::string &name, const SexyMatrix4 &m)
	{
		mValues[name] = m;
	}
	void SetValue(const std::string &name, Image* image)
	{
		mValues[name] = image;
	}

	virtual void ApplyValues() = 0;
};
} // namespace Sexy