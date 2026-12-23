#pragma once

#include "Widget.h"
#include <AL/al.h>
#include <deque>
extern "C"
{
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}

namespace Sexy
{
class SexyAppBase;

struct VideoQueuedFrame
{
	std::vector<uint8_t> mPixels;
	double mPresentationTimeStamp;
};

struct AudioQueuedSamples
{
	std::vector<int16_t> mSamples;
};

class VideoWidget : public Widget
{

  public:
	SexyAppBase *mApp;

  public:
	VideoWidget();
	VideoWidget(SexyAppBase *theApp);
	~VideoWidget();

	void Play();
	bool Playing();
	bool IsFinished();

	void LoadVideo(const SexyString &aPath);
	virtual void Draw(Graphics *g);
	virtual void Update();

	double GetFrameTime();

	void QueueVideoFrame();
	void QueueAudioFrame();

	void DecodeVideoPacket(AVPacket* thePacket);
	void DecodeAudioPacket(AVPacket *thePacket);
	void ProcessQueue();

  private:
	void *mVideoTexture;

	bool mFinished;
	bool mVideoStartedRendering;
	int mVidStreamIndex;
	int mVidWidth;
	int mVidHeight;
	AVFormatContext *mFormatContext;
	const AVCodec *mVideoCodec;
	AVCodecContext *mVideoDecoder;
	AVPacket mPacket;
	AVFrame *mVideoFrame;
	AVFrame *mAudioFrame;
	SwsContext *mSwSContext;

	AVCodecContext *mAudioDecoder;
	const AVCodec *mAudioCodec;
	int mAudioStreamIndex;
	SwrContext *mSwrContext;
	ALuint mVidAudioSource;
	ALuint mVidAudioBuffers[16];
	ALenum mAudioFormat;
	int64_t mPlayStartTick;

	int mSamplesPlayed;
	float mAudioQueuedDuration;
	bool mFinishedProcessing;

	std::deque<ALuint> mFreeAudioBuffers;
	std::deque<VideoQueuedFrame> mQueuedVideoFrames;
	std::deque<AudioQueuedSamples> mQueuedAudio;
};
} // namespace Sexy