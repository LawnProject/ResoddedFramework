#if SEXY_USE_DIRECTX

#include "DirectXShader.h"
#include "DirectXImage.h"
#include "Renderer.h"
#include "Common.h"
#include <shaderc/shaderc.hpp>
#include <spirv_cross/spirv_cross.hpp>
#include <spirv_cross/spirv_hlsl.hpp>

using namespace Sexy;

#define DIRECTX_INPUT_FORMAT_VEC2 DXGI_FORMAT_R32G32_FLOAT
#define DIRECTX_INPUT_FORMAT_VEC4 DXGI_FORMAT_R32G32B32A32_FLOAT

DirectXShader::DirectXShader(DirectXRenderer *renderer)
{
	mRenderer = renderer;
	mVertexShader = nullptr;
	mPixelShader = nullptr;
	mLayout = nullptr;
	mNumShaderViews = 0;
	ZeroMemory(mShaderResourceViews, sizeof(mShaderResourceViews));
}

DirectXShader::~DirectXShader()
{
	if (mVertexVariables.mGPUBuffer)
		mVertexVariables.mGPUBuffer->Release();
	if (mPixelVariables.mGPUBuffer)
		mPixelVariables.mGPUBuffer->Release();
	if (mPixelShader)
	{
		mPixelShader->Release();
		mPixelShader = nullptr;
	}
	if (mVertexShader)
	{
		mVertexShader->Release();
		mVertexShader = nullptr;
	}
	if (mLayout)
	{
		mLayout->Release();
		mLayout = nullptr;
	}
}

bool DirectXShader::AttachStage(ShaderStage theStage, const std::string &theSource)
{
	if ((theStage == STAGE_FRAGMENT && mPixelShader != nullptr) || (theStage == STAGE_VERTEX && mVertexShader != nullptr))
	{
		printf("[SexyAppFramework] - Attempted to attach the %s stage to a DirectX Shader, when it was already attached\n", theStage == STAGE_FRAGMENT ? "fragment" : "vertex");
		return false;
	}
	shaderc::Compiler anAsmCompiler;
	shaderc::CompileOptions anOptions;
	anOptions.SetSourceLanguage(shaderc_source_language_glsl);
	anOptions.SetTargetEnvironment(shaderc_target_env_opengl, shaderc_env_version_opengl_4_5);
	anOptions.SetAutoMapLocations(true);
	anOptions.SetAutoBindUniforms(true);
	anOptions.SetOptimizationLevel(shaderc_optimization_level_zero);

	shaderc_shader_kind aKind;
	const char *aKindString;
	switch (theStage)
	{
		case STAGE_VERTEX:
			aKind = shaderc_vertex_shader;
		    aKindString = "Vertex";
			break;
		case STAGE_FRAGMENT:
			aKind = shaderc_fragment_shader;
		    aKindString = "Fragment";
		    break;
	}

	shaderc::CompilationResult result = anAsmCompiler.CompileGlslToSpv(theSource, aKind, StrFormat("SPIR-V_%s", aKindString).c_str(), anOptions);

	if (result.GetCompilationStatus() != shaderc_compilation_status_success)
	{
		printf("[SexyAppFramework] - Failed to compiled to SPIR-V assembly the shader: \n%s\n%s\n", theSource.c_str(), result.GetErrorMessage().c_str());
		return false;
	}

	std::vector<uint32_t> aShaderAsm = { result.cbegin(), result.cend() };

	spirv_cross::CompilerHLSL aDXCompiler{ aShaderAsm };
	spirv_cross::CompilerHLSL::Options aHLSLOptions = {};
	aHLSLOptions.shader_model = 50;
	aHLSLOptions.point_size_compat = true;
	aHLSLOptions.point_coord_compat = true;
	aDXCompiler.set_hlsl_options(aHLSLOptions);
	spirv_cross::HLSLVertexAttributeRemap aRemap = {};
	aRemap.location = 0;
	aRemap.semantic = "POSITION";
	aDXCompiler.add_vertex_attribute_remap(aRemap);
	aRemap.location = 1;
	aRemap.semantic = "TEXCOORD";
	aDXCompiler.add_vertex_attribute_remap(aRemap);
	aRemap.location = 2;
	aRemap.semantic = "COLOR";
	aDXCompiler.add_vertex_attribute_remap(aRemap);

	spirv_cross::CompilerGLSL::Options aCommon = {};
	aCommon.vertex.fixup_clipspace = true;
	aCommon.vertex.flip_vert_y = false;
	aDXCompiler.set_common_options(aCommon);

	const std::map<std::string, uint32_t> aSlots = {
		{ "vPos",      0 },
        { "vTexCoord", 1 },
        { "vColor",    2 }
	};

	spirv_cross::ShaderResources aRes = aDXCompiler.get_shader_resources();
	auto &aVaryings = (theStage == STAGE_VERTEX) ? aRes.stage_outputs : aRes.stage_inputs;

	for (auto &aVar : aVaryings)
	{
		auto it = aSlots.find(aVar.name);
		if (it != aSlots.end())
			aDXCompiler.set_decoration(aVar.id, spv::DecorationLocation, it->second);
	}

	std::string aHLSLResult = aDXCompiler.compile();

	ID3DBlob *aErrorBlob = nullptr;
	ID3DBlob *aShaderBlob = nullptr;

	HRESULT hr = D3DCompile(aHLSLResult.c_str(), aHLSLResult.size(), "ColorVertexShader", nullptr, nullptr, "main", (theStage == STAGE_VERTEX) ? "vs_4_0" : "ps_4_0", D3DCOMPILE_PACK_MATRIX_ROW_MAJOR, 0, &aShaderBlob, &aErrorBlob);
	if (FAILED(hr))
	{
		if (aErrorBlob)
		{
			char* anErrString = (char *)(aErrorBlob->GetBufferPointer());

			// Get the length of the message.
			int anErrorLength = aErrorBlob->GetBufferSize();
			if (anErrString[anErrorLength - 1] != '\0')
				anErrString[anErrorLength - 1] = '\0';
			printf("[SexyAppFramework] - DirectX Shader Compilation Error:\n%s\n", anErrString);
			aErrorBlob->Release();
		}
		else
		{
			printf("[SexyAppFramework] - DirectX Shader Compilation Error: unknown?... What did you do?\n");
		}
		printf("DirectX (compiled) HLSL source: %s\n", aHLSLResult.c_str());

		return false;
	}
	if (aErrorBlob)
		aErrorBlob->Release();

	if (theStage == STAGE_VERTEX)
	{
		hr = mRenderer->mDevice->CreateVertexShader(aShaderBlob->GetBufferPointer(), aShaderBlob->GetBufferSize(), NULL, &mVertexShader);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - DirectX CreateVertexShader Failed\n");
			return false;
		}
		D3D11_INPUT_ELEMENT_DESC aPolygonLayout[3];

		aPolygonLayout[0].SemanticName = "POSITION";
		aPolygonLayout[0].SemanticIndex = 0;
		aPolygonLayout[0].Format = DIRECTX_INPUT_FORMAT_VEC2;
		aPolygonLayout[0].InputSlot = 0;
		aPolygonLayout[0].AlignedByteOffset = 0;
		aPolygonLayout[0].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
		aPolygonLayout[0].InstanceDataStepRate = 0;

		aPolygonLayout[1].SemanticName = "TEXCOORD";
		aPolygonLayout[1].SemanticIndex = 0;
		aPolygonLayout[1].Format = DIRECTX_INPUT_FORMAT_VEC2;
		aPolygonLayout[1].InputSlot = 0;
		aPolygonLayout[1].AlignedByteOffset = D3D11_APPEND_ALIGNED_ELEMENT;
		aPolygonLayout[1].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
		aPolygonLayout[1].InstanceDataStepRate = 0;

		aPolygonLayout[2].SemanticName = "COLOR";
		aPolygonLayout[2].SemanticIndex = 0;
		aPolygonLayout[2].Format = DIRECTX_INPUT_FORMAT_VEC4;
		aPolygonLayout[2].InputSlot = 0;
		aPolygonLayout[2].AlignedByteOffset = D3D11_APPEND_ALIGNED_ELEMENT;
		aPolygonLayout[2].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
		aPolygonLayout[2].InstanceDataStepRate = 0;

		hr = mRenderer->mDevice->CreateInputLayout(aPolygonLayout, 3, aShaderBlob->GetBufferPointer(), aShaderBlob->GetBufferSize(), &mLayout);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - DirectX CreateInputLayout Failed\n");
			return false;
		}
	}
	else if (theStage == STAGE_FRAGMENT)
	{
		hr = mRenderer->mDevice->CreatePixelShader(aShaderBlob->GetBufferPointer(), aShaderBlob->GetBufferSize(), NULL, &mPixelShader);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - DirectX CreatePixelShader Failed\n");
			return false;
		}
	}
	ID3D11ShaderReflection *aReflector = nullptr;
	hr = D3DReflect(aShaderBlob->GetBufferPointer(), aShaderBlob->GetBufferSize(), IID_ID3D11ShaderReflection, reinterpret_cast<void **>(&aReflector));
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - DirectX D3DReflect Failed\n");
		return false;
	}
	aShaderBlob->Release();
	D3D11_SHADER_DESC aShaderDesc;
	aReflector->GetDesc(&aShaderDesc);

	UINT aSizeBuffer = 0;
	if (aShaderDesc.ConstantBuffers > 1)
		printf("[SexyAppFramework] - Shader has %u constant buffers, only the first is used\n", aShaderDesc.ConstantBuffers);
	else if (aShaderDesc.ConstantBuffers == 0)
	{
		aReflector->Release();
		return true;
	}

	DirectXVariableBuffer &aVariableContainer = theStage == STAGE_VERTEX ? mVertexVariables : mPixelVariables;

	for (UINT i = 0; i < aShaderDesc.BoundResources; i++)
	{
		D3D11_SHADER_INPUT_BIND_DESC aBind;
		aReflector->GetResourceBindingDesc(i, &aBind);

		if (aBind.Type == D3D_SIT_TEXTURE)
			aVariableContainer.mTextureSlots[aBind.Name] = aBind.BindPoint;
	}

	ID3D11ShaderReflectionConstantBuffer *aBuffer = aReflector->GetConstantBufferByIndex(0);
	D3D11_SHADER_BUFFER_DESC aBufferDesc;
	aBuffer->GetDesc(&aBufferDesc);
	aSizeBuffer = (aBufferDesc.Size + 15) & ~15u;

	for (UINT i = 0; i < aBufferDesc.Variables; i++)
	{
		ID3D11ShaderReflectionVariable *aVariable = aBuffer->GetVariableByIndex(i);
		D3D11_SHADER_VARIABLE_DESC aVariableDesc;
		aVariable->GetDesc(&aVariableDesc);
		aVariableContainer.mVariableInfo[std::string(aVariableDesc.Name)] = { aVariableDesc.StartOffset, aVariableDesc.Size };
	}

	aVariableContainer.mCPUBuffer.assign(aSizeBuffer, 0);
	aReflector->Release();

	D3D11_BUFFER_DESC aConstBufferDesc = {};
	aConstBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
	aConstBufferDesc.ByteWidth = aSizeBuffer;
	aConstBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	aConstBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	aConstBufferDesc.MiscFlags = 0;
	hr = mRenderer->mDevice->CreateBuffer(&aConstBufferDesc, nullptr, &aVariableContainer.mGPUBuffer);
	if (FAILED(hr))
	{
		printf("[SexyAppFramework] - Failed to create constant buffer\n");
		return false;
	}

	return true;
}

bool DirectXShader::Finalize()
{
	if (mVertexShader == nullptr)
		AttachStage(STAGE_VERTEX, Renderer::gDefaultVertexShader);
	if (mPixelShader == nullptr)
		AttachStage(STAGE_FRAGMENT, Renderer::gDefaultFragmentShader);

	if (!mVertexVariables.mCPUBuffer.empty())
	{
		D3D11_MAPPED_SUBRESOURCE m;
		mRenderer->mDeviceContext->Map(mVertexVariables.mGPUBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &m);
		memcpy(m.pData, mVertexVariables.mCPUBuffer.data(), mVertexVariables.mCPUBuffer.size());
		mRenderer->mDeviceContext->Unmap(mVertexVariables.mGPUBuffer, 0);
		mRenderer->mDeviceContext->VSSetConstantBuffers(0, 1, &mVertexVariables.mGPUBuffer);
	}

	if (!mPixelVariables.mCPUBuffer.empty())
	{
		D3D11_MAPPED_SUBRESOURCE m;
		mRenderer->mDeviceContext->Map(mPixelVariables.mGPUBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &m);
		memcpy(m.pData, mPixelVariables.mCPUBuffer.data(), mPixelVariables.mCPUBuffer.size());
		mRenderer->mDeviceContext->Unmap(mPixelVariables.mGPUBuffer, 0);
		mRenderer->mDeviceContext->PSSetConstantBuffers(0, 1, &mPixelVariables.mGPUBuffer);
	}
	return true;
}

void DirectXShader::ApplyValues()
{
	mNumShaderViews = 0;
	for (const auto &value : mValues)
	{
		auto aPS = mPixelVariables.mVariableInfo.find(value.first);
		if (aPS != mPixelVariables.mVariableInfo.end())
			std::visit(DirectXShaderActivator{ mPixelVariables.mCPUBuffer.data(), aPS->second }, value.second);
		auto aVS = mVertexVariables.mVariableInfo.find(value.first);
		if (aVS != mVertexVariables.mVariableInfo.end())
			std::visit(DirectXShaderActivator{ mVertexVariables.mCPUBuffer.data(), aVS->second }, value.second);

		if (std::holds_alternative<Image *>(value.second))
		{
			auto it = mPixelVariables.mTextureSlots.find(value.first);
			if (it != mPixelVariables.mTextureSlots.end())
			{
				mShaderResourceViews[it->second] = static_cast<DirectXTextureData *>(dynamic_cast<DirectXImage *>(std::get<Image *>(value.second))->mGPUData)->mTextureView;
				mNumShaderViews++;
			}
		}
	}
	if (mVertexVariables.mGPUBuffer)
	{
		D3D11_MAPPED_SUBRESOURCE m;
		if (SUCCEEDED(mRenderer->mDeviceContext->Map(mVertexVariables.mGPUBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
		{
			memcpy(m.pData, mVertexVariables.mCPUBuffer.data(), mVertexVariables.mCPUBuffer.size());
			mRenderer->mDeviceContext->Unmap(mVertexVariables.mGPUBuffer, 0);
		}
		mRenderer->mDeviceContext->VSSetConstantBuffers(0, 1, &mVertexVariables.mGPUBuffer);
	}
	if (mPixelVariables.mGPUBuffer)
	{
		D3D11_MAPPED_SUBRESOURCE m;
		if (SUCCEEDED(mRenderer->mDeviceContext->Map(mPixelVariables.mGPUBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
		{
			memcpy(m.pData, mPixelVariables.mCPUBuffer.data(), mPixelVariables.mCPUBuffer.size());
			mRenderer->mDeviceContext->Unmap(mPixelVariables.mGPUBuffer, 0);
		}
		mRenderer->mDeviceContext->PSSetConstantBuffers(0, 1, &mPixelVariables.mGPUBuffer);
	}
}

#endif
