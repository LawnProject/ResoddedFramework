#include "VideoWidget.h"
#include "SexyAppBase.h"
#include "Renderer.h"
#include <filesystem>
#if SEXY_USE_OPENGL
#include <glad/glad.h>
#endif
#if SEXY_USE_DIRECTX
#include "DirectX/DirectXRenderer.h"
#endif

using namespace Sexy;

VideoWidget::VideoWidget() : VideoWidget(gSexyAppBase)
{
}

VideoWidget::VideoWidget(SexyAppBase *theApp)
{
	mApp = theApp;
	mVideoDecoder = nullptr;
	mFormatContext = nullptr;
	mVideoCodec = nullptr;
	mVideoTexture = nullptr;
	mSwSContext = nullptr;
	mVideoFrame = av_frame_alloc();
	mAudioFrame = av_frame_alloc();

	mSwrContext = nullptr;
	mAudioDecoder = nullptr;
	mAudioCodec = nullptr;
	mAudioStreamIndex = 0;

	mAudioQueuedDuration = 0;
	mSamplesPlayed = 0;
	mVidAudioSource = 0;
	mVidWidth = 0;
	mVidHeight = 0;
	mVidStreamIndex = 0;
	mPlayStartTick = -1;
	mFinished = false;
	mVideoStartedRendering = false;
	mFinishedProcessing = false;
	memset(&mPacket, 0, sizeof(mPacket));
}

VideoWidget::~VideoWidget()
{
	swr_free(&mSwrContext);
	sws_freeContext(mSwSContext);
	avformat_close_input(&mFormatContext);
	av_frame_unref(mVideoFrame);
	av_frame_unref(mAudioFrame);
	av_frame_free(&mVideoFrame);
	av_frame_free(&mAudioFrame);
	av_packet_unref(&mPacket);
	avcodec_free_context(&mVideoDecoder);
	avcodec_free_context(&mAudioDecoder);
	alSourceStop(mVidAudioSource);

	ALint aQueued = 0;
	alGetSourcei(mVidAudioSource, AL_BUFFERS_QUEUED, &aQueued);
	while (aQueued > 0)
	{
		ALuint aBuf;
		alSourceUnqueueBuffers(mVidAudioSource, 1, &aBuf);
		aQueued--;
	}

	alDeleteSources(1, &mVidAudioSource);
	alDeleteBuffers(16, mVidAudioBuffers);
	if (mVideoTexture)
	{
		mApp->mRenderer->DeleteTexture(mVideoTexture);
		mVideoTexture = nullptr;
	}
}

void VideoWidget::Play()
{
	mPlayStartTick = SDL_GetTicks();
}

bool VideoWidget::Playing()
{
	return mPlayStartTick != -1;
}

bool VideoWidget::IsFinished()
{
	return mFinished;
}

void VideoWidget::LoadVideo(const SexyString &aPath)
{
	printf("[SexyAppFramework] - Loading Video: %s\n", aPath.c_str());
	av_log_set_level(AV_LOG_ERROR);

	//Video
	avformat_open_input(&mFormatContext, aPath.c_str(), nullptr, nullptr);
	mVidStreamIndex = av_find_best_stream(mFormatContext, AVMEDIA_TYPE_VIDEO, -1, -1, &mVideoCodec, 0);
	mVideoDecoder = avcodec_alloc_context3(mVideoCodec);
	mVideoDecoder->thread_count = 0;
	avcodec_parameters_to_context(mVideoDecoder, mFormatContext->streams[mVidStreamIndex]->codecpar);
	avcodec_open2(mVideoDecoder, mVideoCodec, nullptr);

	AVCodecParameters *aParameters = mFormatContext->streams[mVidStreamIndex]->codecpar;
	mWidth = mVidWidth = aParameters->width;
	mHeight = mVidHeight = aParameters->height;
	while (av_read_frame(mFormatContext, &mPacket) >= 0)
	{
		if (mPacket.stream_index == mVidStreamIndex)
		{
			avcodec_send_packet(mVideoDecoder, &mPacket);
			if (avcodec_receive_frame(mVideoDecoder, mVideoFrame) == 0)
				break;
		}
	}
	mSwSContext = sws_getContext(mVidWidth, mVidHeight, (AVPixelFormat)mVideoFrame->format, mVidWidth, mVidHeight, mApp->mRenderer->mBackend == RenderingBackend::BACKEND_OPENGL ? AV_PIX_FMT_RGBA : AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr);

	switch (mApp->mRenderer->mBackend)
	{
#if SEXY_USE_OPENGL
	case RenderingBackend::BACKEND_OPENGL: {
		GLuint aTexID;
		glGenTextures(1, &aTexID);
		glBindTexture(GL_TEXTURE_2D, aTexID);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, mVidWidth, mVidHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		mVideoTexture = new GLuint(aTexID);
		break;
	}
#endif
#if SEXY_USE_DIRECTX
	case RenderingBackend::BACKEND_DIRECTX: {
		DirectXRenderer *aDXRenderer = (DirectXRenderer *)mApp->mRenderer;

		ID3D11Texture2D *aTexture;
		ID3D11ShaderResourceView *aTextureView;
		D3D11_TEXTURE2D_DESC aTextureDesc = {};
		aTextureDesc.Height = mVidHeight;
		aTextureDesc.Width = mVidWidth;
		aTextureDesc.MipLevels = 1;
		aTextureDesc.ArraySize = 1;
		aTextureDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		aTextureDesc.SampleDesc.Count = 1;
		aTextureDesc.SampleDesc.Quality = 0;
		aTextureDesc.Usage = D3D11_USAGE_DYNAMIC;
		aTextureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		aTextureDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		aTextureDesc.MiscFlags = 0;

		HRESULT hr = aDXRenderer->mDevice->CreateTexture2D(&aTextureDesc, NULL, &aTexture);
		if (FAILED(hr))
		{
			printf("[SexyAppFramework] - DirectX CreateTexture2D failed\n");
			return;
		}

		D3D11_SHADER_RESOURCE_VIEW_DESC aShaderResourceDesc = {};
		aShaderResourceDesc.Format = aTextureDesc.Format;
		aShaderResourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		aShaderResourceDesc.Texture2D.MostDetailedMip = 0;
		aShaderResourceDesc.Texture2D.MipLevels = 1;

		hr = aDXRenderer->mDevice->CreateShaderResourceView(aTexture, &aShaderResourceDesc, &aTextureView);
		if (FAILED(hr))
		{
			aTexture->Release();
			printf("[SexyAppFramework] - DirectX CreateShaderResourceView failed\n");
			return;
		}
		DXTextureResult *aResult = new DXTextureResult();
		aResult->mTexture = aTexture;
		aResult->mTextureView = aTextureView;
		mVideoTexture = aResult;
		break;
	}
#endif
	}

	//Audio

	mAudioStreamIndex = av_find_best_stream(mFormatContext, AVMEDIA_TYPE_AUDIO, -1, -1, &mAudioCodec, 0);
	mAudioDecoder = avcodec_alloc_context3(mAudioCodec);
	avcodec_parameters_to_context(mAudioDecoder, mFormatContext->streams[mAudioStreamIndex]->codecpar);
	avcodec_open2(mAudioDecoder, mAudioCodec, nullptr);

	AVChannelLayout anOutLayout = AV_CHANNEL_LAYOUT_STEREO;
	AVChannelLayout anInLayout = mAudioDecoder->ch_layout;

	swr_alloc_set_opts2(&mSwrContext, &anOutLayout, AV_SAMPLE_FMT_S16, 44100, &anInLayout, mAudioDecoder->sample_fmt, mAudioDecoder->sample_rate, 0, nullptr);
	mAudioFormat = AL_FORMAT_STEREO16;
	swr_init(mSwrContext);

	alGenSources(1, &mVidAudioSource);
	alGenBuffers(16, mVidAudioBuffers);

	for (int i = 0; i < 16; i++)
	{
		ALuint aCurrentBuffer = mVidAudioBuffers[i];
		mFreeAudioBuffers.push_back(aCurrentBuffer);
	}

	av_seek_frame(mFormatContext, -1, 0, AVSEEK_FLAG_BACKWARD);
	avcodec_flush_buffers(mVideoDecoder);
	avcodec_flush_buffers(mAudioDecoder);
}

void VideoWidget::Draw(Graphics *g)
{
	if (mVideoTexture == nullptr)
		return;
	if (mVideoStartedRendering)
		g->mDestImage->BltRawTexture(mVideoTexture, mVidWidth, mVidHeight,
		                             Rect(mX + g->mTransX, mY + g->mTransY, mWidth, mHeight),
		                             Rect(0, 0, mVidWidth, mVidHeight), g->mClipRect, g->GetColorizeImages() ? g->mColor : Color::White, g->mDrawMode);
	else
	{
		g->PushState();
		g->SetColor(Color(0, 0, 0));
		g->FillRect(mX + g->mTransX, mY + g->mTransY, mWidth, mHeight);
		g->PopState();
	}
}

double VideoWidget::GetFrameTime()
{
	AVStream *aStream = mFormatContext->streams[mVidStreamIndex];
	int64_t aPts = mVideoFrame->best_effort_timestamp;
	double aTime = (double)(aPts * av_q2d(aStream->time_base));
	return aTime;
}

void VideoWidget::QueueVideoFrame()
{
	VideoQueuedFrame aFrame;

	aFrame.mPixels.resize(mVidWidth * mVidHeight * 4);
	uint8_t *aDest[4] = { aFrame.mPixels.data(), nullptr, nullptr, nullptr };
	int aDestLineSize[4] = { mVidWidth * 4, 0, 0, 0 };
	sws_scale(mSwSContext, mVideoFrame->data, mVideoFrame->linesize, 0, mVideoFrame->height, aDest, aDestLineSize);
	aFrame.mPresentationTimeStamp = mVideoFrame->best_effort_timestamp * av_q2d(mFormatContext->streams[mVidStreamIndex]->time_base);
	mQueuedVideoFrames.push_back(std::move(aFrame));
}

void VideoWidget::QueueAudioFrame()
{
	int aMaxOut = swr_get_out_samples(mSwrContext, mAudioFrame->nb_samples);
	AudioQueuedSamples aChunk;
	aChunk.mSamples.resize(aMaxOut * 2);
	uint8_t *aOut[1] = { (uint8_t *)aChunk.mSamples.data() };
	int aGot = swr_convert(mSwrContext, aOut, aMaxOut, (const uint8_t **)mAudioFrame->extended_data, mAudioFrame->nb_samples);
	if (aGot <= 0)
		return;
	aChunk.mSamples.resize(aGot * 2);
	mAudioQueuedDuration += aGot / 44100.0;
	mQueuedAudio.push_back(std::move(aChunk));
}

void VideoWidget::DecodeAudioPacket(AVPacket *thePacket)
{
	avcodec_send_packet(mAudioDecoder, thePacket);
	if (avcodec_receive_frame(mAudioDecoder, mAudioFrame) == 0)
		QueueAudioFrame();
}

void VideoWidget::DecodeVideoPacket(AVPacket *thePacket)
{
	avcodec_send_packet(mVideoDecoder, thePacket);
	if (avcodec_receive_frame(mVideoDecoder, mVideoFrame) == 0)
		QueueVideoFrame();
}

void VideoWidget::Update()
{
	if (mVideoTexture == nullptr || mPlayStartTick == -1)
		return;

	ALint aProcessedBuffers = 0;
	alGetSourcei(mVidAudioSource, AL_BUFFERS_PROCESSED, &aProcessedBuffers);
	while (aProcessedBuffers > 0)
	{
		aProcessedBuffers--;
		ALuint aCurrentBuffer;
		alSourceUnqueueBuffers(mVidAudioSource, 1, &aCurrentBuffer);
		ALint aBytes = 0;
		alGetBufferi(aCurrentBuffer, AL_SIZE, &aBytes);
		mSamplesPlayed += aBytes / (2 * sizeof(int16_t));
		mFreeAudioBuffers.push_back(aCurrentBuffer);
	}

	ProcessQueue();

	while (!mFreeAudioBuffers.empty() && !mQueuedAudio.empty())
	{
		ALuint aBuffer = mFreeAudioBuffers.back();
		mFreeAudioBuffers.pop_back();
		AudioQueuedSamples &aNextChunk = mQueuedAudio.front();
		alBufferData(aBuffer, mAudioFormat, aNextChunk.mSamples.data(), aNextChunk.mSamples.size() * sizeof(int16_t), 44100);
		alSourceQueueBuffers(mVidAudioSource, 1, &aBuffer);
		mAudioQueuedDuration -= aNextChunk.mSamples.size() / 2 / 44100.0;
		mQueuedAudio.pop_front();
	}

	ALint aState;
	ALint aQueuedBuffers = 0;
	alGetSourcei(mVidAudioSource, AL_SOURCE_STATE, &aState);
	alGetSourcei(mVidAudioSource, AL_BUFFERS_QUEUED, &aQueuedBuffers);
	if (aState != AL_PLAYING && aQueuedBuffers > 0)
	{
		alSourcePlay(mVidAudioSource);
	}

	ALint aOffset = 0;
	alGetSourcei(mVidAudioSource, AL_SAMPLE_OFFSET, &aOffset);
	double aCurrentTime = (mSamplesPlayed + aOffset) / 44100.0;

	VideoQueuedFrame aShowedFrame;
	bool aHasFrame = false;

	while (!mQueuedVideoFrames.empty() && mQueuedVideoFrames.front().mPresentationTimeStamp <= aCurrentTime)
	{
		aShowedFrame = std::move(mQueuedVideoFrames.front());
		mQueuedVideoFrames.pop_front();
		aHasFrame = true;
	}

	if (aHasFrame)
	{
		mDirty = true;
		switch (mApp->mRenderer->mBackend)
		{
#if SEXY_USE_OPENGL
		case RenderingBackend::BACKEND_OPENGL: 
		{
			glBindTexture(GL_TEXTURE_2D, *(GLuint *)mVideoTexture);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mVideoFrame->width, mVideoFrame->height, GL_RGBA, GL_UNSIGNED_BYTE, aShowedFrame.mPixels.data());
			break;
		}
#endif
#if SEXY_USE_DIRECTX
		case RenderingBackend::BACKEND_DIRECTX: 
		{
			int aRowPitch = mVideoFrame->width * 4;
			DXTextureResult *aTexture = (DXTextureResult *)mVideoTexture;
			DirectXRenderer *aDXRenderer = (DirectXRenderer *)mApp->mRenderer;

			D3D11_MAPPED_SUBRESOURCE aMap{};
			HRESULT hr = aDXRenderer->mDeviceContext->Map(aTexture->mTexture, 0, D3D11_MAP_WRITE_DISCARD, 0, &aMap);
			if (FAILED(hr))
			{
				printf("[SexyAppFramework] - Failed to create map GPU pixels to CPU Texture\n");
				break;
			}
			for (int y = 0; y < mVideoFrame->height; ++y)
			{
				memcpy((uint8_t *)aMap.pData + y * aMap.RowPitch, aShowedFrame.mPixels.data() + y * aRowPitch, aRowPitch);
			}
			aDXRenderer->mDeviceContext->Unmap(aTexture->mTexture, 0);
			break;
		}
#endif
		}

		mVideoStartedRendering = true;
	}

	if (mFinishedProcessing && mQueuedVideoFrames.empty() && mQueuedAudio.empty() && aQueuedBuffers == 0)
		mFinished = true;
}

void VideoWidget::ProcessQueue()
{
	for (int aBudget = 64; !mFinishedProcessing && aBudget > 0 && (mQueuedVideoFrames.size() < 4 || mAudioQueuedDuration < 0.25); aBudget--)
	{
		if (av_read_frame(mFormatContext, &mPacket) < 0) // EOF
		{
			DecodeVideoPacket(nullptr);
			DecodeAudioPacket(nullptr);
			mFinishedProcessing = true;
			break;
		}
		if (mPacket.stream_index == mVidStreamIndex)
			DecodeVideoPacket(&mPacket);
		else if (mPacket.stream_index == mAudioStreamIndex)
			DecodeAudioPacket(&mPacket);
		av_packet_unref(&mPacket);
	}
}