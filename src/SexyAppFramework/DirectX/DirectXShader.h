#pragma once

#if SEXY_USE_DIRECTX
#pragma comment(lib, "dxguid.lib")
#include <string>
#include <Shader.h>
#include <DirectX/DirectXRenderer.h>
#include <SexyMatrix.h>
#include <d3d11.h>
#include <d3dcompiler.h>

namespace Sexy
{

struct DirectXGlobalVar
{
	UINT mOffset;
	UINT mSize;
};

struct DirectXVariableBuffer
{
	std::unordered_map<std::string, DirectXGlobalVar> mVariableInfo;
	std::unordered_map<std::string, UINT> mTextureSlots;
	ID3D11Buffer *mGPUBuffer = nullptr;
	std::vector<uint8_t> mCPUBuffer;
	bool mQueueSync = false;
};

struct DirectXShaderActivator
{
	uint8_t *mBuffer;
	DirectXGlobalVar mVarInfo;
	void operator()(int value) const
	{
		memcpy(&mBuffer[mVarInfo.mOffset], reinterpret_cast<char *>(&value), mVarInfo.mSize);
	}
	void operator()(unsigned int value) const
	{
		memcpy(&mBuffer[mVarInfo.mOffset], reinterpret_cast<char *>(&value), mVarInfo.mSize);
	}
	void operator()(float value) const
	{
		memcpy(&mBuffer[mVarInfo.mOffset], reinterpret_cast<char *>(&value), mVarInfo.mSize);
	}
	void operator()(Vec2 vec) const
	{
		memcpy(&mBuffer[mVarInfo.mOffset], reinterpret_cast<char *>(&vec), mVarInfo.mSize);
	}
	void operator()(Vec4 vec) const
	{
		memcpy(&mBuffer[mVarInfo.mOffset], reinterpret_cast<char *>(&vec), mVarInfo.mSize);
	}
	void operator()(SexyMatrix4 mat) const
	{
		memcpy(&mBuffer[mVarInfo.mOffset], reinterpret_cast<char *>(mat.m), mVarInfo.mSize);
	}
	void operator()(Image *image) const
	{
		
	}
};
class DirectXShader : public Shader
{
  public:
	DirectXShader(DirectXRenderer* renderer);
	~DirectXShader();

	DirectXRenderer *mRenderer;
	ID3D11VertexShader *mVertexShader;
	ID3D11PixelShader *mPixelShader;
	ID3D11InputLayout *mLayout;

	DirectXVariableBuffer mVertexVariables;
	DirectXVariableBuffer mPixelVariables;
	ID3D11ShaderResourceView *mShaderResourceViews[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT];
	int mNumShaderViews;

	virtual bool AttachStage(ShaderStage theStage, const std::string &theSource);
	virtual bool Finalize();

	virtual void ApplyValues();
};

} // namespace Sexy

#endif