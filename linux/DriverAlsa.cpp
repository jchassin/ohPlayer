#include "OhLog.h"
#include <OpenHome/Private/Printer.h>
#include <OpenHome/Net/Private/Globals.h>
#include <OpenHome/OsWrapper.h>
#include <alsa/asoundlib.h>
#include <errno.h>
#include <cstring>
#include <memory>
#include <vector>

#include "DriverAlsa.h"

#ifdef OHPLAYER_DIAG_ALSA_PREPARED_DELAY_CACHE
#include "ohpipeline-diagnostic/DiagnosticAlsaDelayCache.h"
#endif

using namespace OpenHome;
using namespace OpenHome::Media;


PriorityArbitratorDriver::PriorityArbitratorDriver(TUint aOpenHomeMax)
: iOpenHomeMax(aOpenHomeMax)
{
}

TUint PriorityArbitratorDriver::Priority(const TChar* /*aId*/, TUint aRequested, TUint aHostMax)
{
    ASSERT(aRequested == iOpenHomeMax);
    return aHostMax;
}

TUint PriorityArbitratorDriver::OpenHomeMin() const
{
    return iOpenHomeMax;
}

TUint PriorityArbitratorDriver::OpenHomeMax() const
{
    return iOpenHomeMax;
}

TUint PriorityArbitratorDriver::HostRange() const
{
    return 1;
}

class IDataSink
{
public:
    virtual void Write(const Brx& aData) = 0;
    virtual     ~IDataSink() {}
};

// PcmProcessorBase

class PcmProcessorBase : public IPcmProcessor
{
protected:
    PcmProcessorBase(IDataSink& aDataSink, Bwx& aBuffer);
public: // IPcmProcessor
    virtual void BeginBlock() override;
    void ProcessFragment(const Brx& aData, TUint aNumChannels, TUint aSubsampleBytes) override;
    void ProcessSilence(const Brx& aData, TUint aNumChannels, TUint aSubsampleBytes) override;
    virtual void EndBlock() override;
    virtual void Flush() override;
public:
    void SetDuplicateChannel(TBool duplicateChannel);
    void SetBitDepth(TUint bitDepth);
protected:
    void Append(const TByte* aData, TUint aBytes);
    TByte* ConversionBuffer(TUint aBytes);

    virtual void ProcessFragment8(const Brx& aData, TUint aNumChannels) = 0;
    virtual void ProcessFragment16(const Brx& aData, TUint aNumChannels) = 0;
    virtual void ProcessFragment24(const Brx& aData, TUint aNumChannels) = 0;
    virtual void ProcessFragment32(const Brx& aData, TUint aNumChannels) = 0;
protected:
    IDataSink& iSink;
    Bwx&       iBuffer;
    std::vector<TByte> iConversionBuffer;
    TBool      iDuplicateChannel;
    TUint      iBitDepth;
};

PcmProcessorBase::PcmProcessorBase(IDataSink& aDataSink, Bwx& aBuffer)
: iSink(aDataSink)
, iBuffer(aBuffer)
, iDuplicateChannel(false)
, iBitDepth(0)
{
}

void PcmProcessorBase::SetDuplicateChannel(TBool duplicateChannel)
{
    iDuplicateChannel = duplicateChannel;
}

void PcmProcessorBase::SetBitDepth(TUint bitDepth)
{
    iBitDepth = bitDepth;
}

TByte* PcmProcessorBase::ConversionBuffer(TUint aBytes)
{
    if (iConversionBuffer.size() < aBytes) {
        iConversionBuffer.resize(aBytes);
    }
    return iConversionBuffer.data();
}

void PcmProcessorBase::Append(const TByte* aData, TUint aBytes)
{
    if (iBuffer.BytesRemaining() < aBytes)
        Flush();

    iBuffer.Append(aData, aBytes);
}

void PcmProcessorBase::Flush()
{
    if (iBuffer.Bytes() != 0)
    {
        iSink.Write(iBuffer);
        iBuffer.SetBytes(0);
    }
}

void PcmProcessorBase::BeginBlock()
{
    ASSERT(iBuffer.Bytes() == 0);
}

void PcmProcessorBase::EndBlock()
{
    Flush();
}

void PcmProcessorBase::ProcessSilence(const Brx& aData, 
                                      TUint aNumChannels,
                                      TUint aNumSampleBytes)
{
    ProcessFragment(aData, aNumChannels, aNumSampleBytes);
}

void PcmProcessorBase::ProcessFragment(const Brx& aData,
                                       TUint aNumChannels,
                                       TUint /*aNumSampleBytes*/)
{
    switch (iBitDepth)
    {
        case 8: {
            ProcessFragment8(aData, aNumChannels);
            break;
        }
        case 16: {
            ProcessFragment16(aData, aNumChannels);
            break;
        }
        case 24: {
            ProcessFragment24(aData, aNumChannels);
            break;
        }
        case 32: {
            ProcessFragment32(aData, aNumChannels);
            break;
        }
        default: {
            ASSERT_VA(false, "%s", "Unknown bit depth.");
            break; // NOT REACHED
        }
    }

}


// PcmProcessorLe

class PcmProcessorLe : public PcmProcessorBase
{
public:
    PcmProcessorLe(IDataSink& aSink, Bwx& aBuffer);
public: // IPcmProcessor
    virtual void ProcessFragment8(const Brx& aData, TUint aNumChannels);
    virtual void ProcessFragment16(const Brx& aData, TUint aNumChannels);
    virtual void ProcessFragment24(const Brx& aData, TUint aNumChannels);
    virtual void ProcessFragment32(const Brx& aData, TUint aNumChannels);
};

PcmProcessorLe::PcmProcessorLe(IDataSink& aSink, Bwx& aBuffer)
: PcmProcessorBase(aSink, aBuffer)
{
}

void PcmProcessorLe::ProcessFragment8(const Brx& aData, TUint aNumChannels)
{
    TByte *nData;
    TUint  bytes;

    // The input data is converted from unsigned 8 bit to signed 16 bit.
    // to removes poor audio quality and glitches when part of a playlist
    // with tracks of a different bit depth.
    //
    // Accordingly the amount of data is doubled.
    bytes = aData.Bytes() * 2;

    // If we are manually converting mono to stereo the data will double.
    if (iDuplicateChannel)
    {
        bytes *= 2;
    }

    nData = ConversionBuffer(bytes);

    TByte *ptr  = (TByte *)(aData.Ptr() + 0);
    TByte *ptr1 = (TByte *)nData;
    TByte *endp = ptr1 + bytes;

    while (ptr1 < endp)
    {
        // Convert U8 to S16 data in little endian format.
        *ptr1++ = 0x00;
        *ptr1++ = *ptr - 0x80;

        if (iDuplicateChannel)
        {
            *ptr1++ = 0x00;
            *ptr1++ = *ptr - 0x80;
        }

        ptr++;
    }

    Brn fragment(nData, bytes);
    Flush();
    iSink.Write(fragment);
}

void PcmProcessorLe::ProcessFragment16(const Brx& aData, TUint aNumChannels)
{
    TByte *nData;
    TUint  bytes;

    bytes = aData.Bytes();

    // If we are manually converting mono to stereo the data will double.
    if (iDuplicateChannel)
    {
        bytes *= 2;
    }

    nData = ConversionBuffer(bytes);

    TByte *ptr  = (TByte *)(aData.Ptr() + 0);
    TByte *ptr1 = (TByte *)nData;
    TByte *endp = ptr1 + bytes;

    ASSERT(bytes % 2 == 0);

    while (ptr1 < endp)
    {
        // Store the S16 data in little endian format.
        *ptr1++ = *(ptr+1);
        *ptr1++ = *(ptr);

        if (iDuplicateChannel)
        {
            *ptr1++ = *(ptr+1);
            *ptr1++ = *(ptr);
        }

        ptr +=2;
    }

    Brn fragment(nData, bytes);
    Flush();
    iSink.Write(fragment);
}

void PcmProcessorLe::ProcessFragment24(const Brx& aData, TUint aNumChannels)
{
    TByte *nData;
    TUint  bytes;

    // 24 bit audio is not supported on the platform so it is converted
    // to signed 16 bit audio for playback.
    //
    // Accordingly one third of the input data is discarded.
    bytes = (aData.Bytes() * 2) / 3;

    // If we are manually converting mono to stereo the data will double.
    if (iDuplicateChannel)
    {
        bytes *= 2;
    }

    nData = ConversionBuffer(bytes);

    TByte *ptr  = (TByte *)(aData.Ptr() + 0);
    TByte *ptr1 = (TByte *)nData;
    TByte *endp = ptr1 + bytes;

    ASSERT(bytes % 2 == 0);

    while (ptr1 < endp)
    {
        // Store the data in little endian format.
        *ptr1++ = *(ptr+1);
        *ptr1++ = *(ptr+0);

        if (iDuplicateChannel)
        {
            *ptr1++ = *(ptr+1);
            *ptr1++ = *(ptr+0);
        }

        ptr += 3;
    }

    Brn fragment(nData, bytes);
    Flush();
    iSink.Write(fragment);
}

void PcmProcessorLe::ProcessFragment32(const Brx& aData, TUint aNumChannels)
{
    TByte *nData;
    TUint  bytes;

    // Currently the only 32 bit pcm in the pipeline is auto-generated by
    // the ramper.
    //
    // This may differ from the stream format so we must do the conversion
    // here.
    bytes = aData.Bytes();

    // If we are manually converting mono to stereo the data will double.
    //
    // aNumChannels must be checked as the ramper can inject 32 bit
    // stereo into the pipeline.
    if (iDuplicateChannel && (aNumChannels != 2))
    {
        bytes *= 2;
    }

    nData = ConversionBuffer(bytes);

    TByte *ptr  = (TByte *)(aData.Ptr() + 0);
    TByte *endp = ptr + aData.Bytes();
    TByte *ptr1 = (TByte *)nData;

    TUint outBytes = 0;

    while (ptr < endp)
    {
        switch (iBitDepth)
        {
            // The system only supports upto 16 bit.
            //
            // Convert everything above that to 16 bit.
            case 32:
            // Fallthrough
            case 24:
            // Fallthrough
            case 16:
            {
                // Store the data in little endian format.
                *ptr1++ = *(ptr+1);
                *ptr1++ = *(ptr+0);
                outBytes += 2;

                if (iDuplicateChannel && (aNumChannels != 2))
                {
                    *ptr1++ = *(ptr+1);
                    *ptr1++ = *(ptr+0);
                    outBytes += 2;
                }

                break;
            }
            // The platform is configured for 8 bit. Convert.
            case 8:
            {
                // Convert S32 to S8 by taking the most significant 8 bits
                TInt32 sample = *reinterpret_cast<TInt32*>(ptr);
                sample = sample >> 24;
                *ptr1++ = static_cast<TByte>(sample);
                outBytes += 1;

                if (iDuplicateChannel && (aNumChannels != 2))
                {
                    *ptr1++ = static_cast<TByte>(sample);
                    outBytes += 1;
                }

                break;
            }
        }

        ptr += 4;
    }

    Brn fragment(nData, outBytes);
    Flush();
    iSink.Write(fragment);
}

// PcmProcessorLe32

class PcmProcessorLe32 : public PcmProcessorLe
{
public:
    PcmProcessorLe32(IDataSink& aSink, Bwx& aBuffer);
public: // IPcmProcessor
    void ProcessFragment24(const Brx& aData, TUint aNumChannels);
    void ProcessFragment32(const Brx& aData, TUint aNumChannels);
};

PcmProcessorLe32::PcmProcessorLe32(IDataSink& aSink, Bwx& aBuffer)
: PcmProcessorLe(aSink, aBuffer)
{
}

void PcmProcessorLe32::ProcessFragment24(const Brx& aData, TUint aNumChannels)
{
    TByte *nData;
    TUint  bytes;

    // 24 bit audio is not supported on the platform so it is converted
    // to signed 32 bit audio for playback.
    //
    // Accordingly we allocate room for 4 byte samples.
    bytes = (aData.Bytes() * 4) / 3;

    // If we are manually converting mono to stereo the data will double.
    if (iDuplicateChannel)
    {
        bytes *= 2;
    }

    nData = ConversionBuffer(bytes);

    TByte *ptr  = (TByte *)(aData.Ptr() + 0);
    TByte *ptr1 = (TByte *)nData;
    TByte *endp = ptr1 + bytes;

    ASSERT(bytes % 4 == 0);

    while (ptr1 < endp)
    {
        // Store the data in little endian format.
        *ptr1++ = 0;
        *ptr1++ = *(ptr+2);
        *ptr1++ = *(ptr+1);
        *ptr1++ = *(ptr+0);

        if (iDuplicateChannel)
        {
            *ptr1++ = 0;
            *ptr1++ = *(ptr+2);
            *ptr1++ = *(ptr+1);
            *ptr1++ = *(ptr+0);
        }

        ptr += 3;
    }

    Brn fragment(nData, bytes);
    Flush();
    iSink.Write(fragment);
}

void PcmProcessorLe32::ProcessFragment32(const Brx& aData, TUint aNumChannels)
{
    TByte *nData;
    TUint  bytes;

    // Currently the only 32 bit pcm in the pipeline is auto-generated by
    // the ramper.
    //
    // This may differ from the stream format so we must do the conversion
    // here.
    bytes = aData.Bytes();

    // If we are manually converting mono to stereo the data will double.
    //
    // aNumChannels must be checked as the ramper can inject 32 bit
    // stereo into the pipeline.
    if (iDuplicateChannel && (aNumChannels != 2))
    {
        bytes *= 2;
    }

    nData = ConversionBuffer(bytes);

    TByte *ptr  = (TByte *)(aData.Ptr() + 0);
    TByte *endp = ptr + aData.Bytes();
    TByte *ptr1 = (TByte *)nData;

    TUint outBytes = 0;

    while (ptr < endp)
    {
        switch (iBitDepth)
        {
            // The platform supports and is configured for 32 bit audio.
            case 32:
            // Fallthrough
            case 24:
            {
                *ptr1++ = *(ptr+3);
                *ptr1++ = *(ptr+2);
                *ptr1++ = *(ptr+1);
                *ptr1++ = *(ptr+0);
                outBytes += 4;

                if (iDuplicateChannel && (aNumChannels != 2))
                {
                    *ptr1++ = *(ptr+3);
                    *ptr1++ = *(ptr+2);
                    *ptr1++ = *(ptr+1);
                    *ptr1++ = *(ptr+0);
                    outBytes += 4;
                }

                break;
            }
            // The platform is configured for 16 bit. Convert.
            case 16:
            {
                *ptr1++ = *(ptr+1);
                *ptr1++ = *(ptr+0);
                outBytes += 2;

                if (iDuplicateChannel && (aNumChannels != 2))
                {
                    *ptr1++ = *(ptr+1);
                    *ptr1++ = *(ptr+0);
                    outBytes += 2;
                }

                break;
            }
            // The platform is configured for 8 bit. Convert.
            case 8:
            {
                // Convert S32 to S8 by taking the most significant 8 bits
                TInt32 sample = *reinterpret_cast<TInt32*>(ptr);
                sample = sample >> 24;
                *ptr1++ = static_cast<TByte>(sample);
                outBytes += 1;

                if (iDuplicateChannel && (aNumChannels != 2))
                {
                    *ptr1++ = static_cast<TByte>(sample);
                    outBytes += 1;
                }

                break;
            }
        }

        ptr += 4;
    }

    Brn fragment(nData, outBytes);
    Flush();
    iSink.Write(fragment);
}

typedef std::pair<snd_pcm_format_t, TUint> OutputFormat;

class Profile
{
public:
    Profile(IPcmProcessor* aPcmProcessor, OutputFormat aFormat32,
                                          OutputFormat aFormat24,
                                          OutputFormat aFormat16,
                                          OutputFormat aFormat8);
public:
    OutputFormat   GetFormat(TUint aBitDepth) const;
    IPcmProcessor& GetPcmProcessor() const;
private:
    std::unique_ptr<IPcmProcessor> iPcmProcessor;
    OutputFormat                   iOutputDesc[4];
};

Profile::Profile(IPcmProcessor* aPcmProcessor, OutputFormat aFormat32,
                                               OutputFormat aFormat24,
                                               OutputFormat aFormat16,
                                               OutputFormat aFormat8)
: iPcmProcessor(aPcmProcessor)
{
    iOutputDesc[0] = aFormat32;
    iOutputDesc[1] = aFormat24;
    iOutputDesc[2] = aFormat16;
    iOutputDesc[3] = aFormat8;
}

OutputFormat Profile::GetFormat(TUint aBitDepth) const
{
    switch (aBitDepth)
    {
        case 32:
            return iOutputDesc[0];
        case 24:
            return iOutputDesc[1];
        case 16:
            return iOutputDesc[2];
        case 8:
            return iOutputDesc[3];
        default:
            ASSERTS();
            return iOutputDesc[0];
    }
}

IPcmProcessor& Profile::GetPcmProcessor() const
{
    return *iPcmProcessor;
}

/*  Pimpl

    Private implementation of ALSA output. Takes MsgPlayable
    and plays it.
*/

class DriverAlsa::Pimpl : public IDataSink
{
public:
    Pimpl(const TChar* aAlsaDevice, TUint aBufferUs);
    virtual ~Pimpl();
    void ProcessDecodedStream(MsgDecodedStream* aMsg);
    void ProcessPlayable(MsgPlayable* aMsg);
    void ProcessDrain();
    void LogPCMState();
    TUint DriverDelayJiffies(TUint aSampleRate);
public:
    virtual void Write(const Brx& aData);
private:
    TBool TryProfile(Profile& aProfile, TUint aBitDepth, TUint aNumChannels,
                     TUint aSampleRate, TUint aBufferUs);
private:
    snd_pcm_t* iHandle;
    Bwh iSampleBuffer;  // buffer ProcessSampleX data
    TUint iSampleBytes;
    TBool iDuplicateChannel;
    std::vector<Profile> iProfiles;
    TInt iProfileIndex;
    TBool iDitch;
    TUint iBytesSent;
    TUint iXrunCount;
    TUint iRecoverCount;
    TUint iWaitCount;
    TUint iBufferUs;
#ifdef OHPLAYER_DIAG_ALSA_PREPARED_DELAY_CACHE
    DiagnosticAlsaDelayCache iDelayCache;
#endif

    static const TUint kSampleBufSize = 16 * 1024;
};

DriverAlsa::Pimpl::Pimpl(const TChar* aAlsaDevice, TUint aBufferUs)
: iHandle(nullptr)
, iSampleBuffer(kSampleBufSize)
, iSampleBytes(0)
, iDuplicateChannel(false)
, iProfileIndex(-1)
, iDitch(false)
, iBytesSent(0)
, iXrunCount(0)
, iRecoverCount(0)
, iWaitCount(0)
, iBufferUs(aBufferUs)
{
    auto err = snd_pcm_open(&iHandle, aAlsaDevice, SND_PCM_STREAM_PLAYBACK, 0);
    if (err < 0 && std::strcmp(aAlsaDevice, "plug:default") == 0) {
        OhLog::PrintWarning("DriverAlsa: could not open %s (%s), falling back to \"default\"\n",
                            aAlsaDevice, snd_strerror(err));
        err = snd_pcm_open(&iHandle, "default", SND_PCM_STREAM_PLAYBACK, 0);
    }
    ASSERT(err == 0);

    // PcmProcessorLe with S32 support
    iProfiles.emplace_back(new PcmProcessorLe32(*this, iSampleBuffer),
            OutputFormat(SND_PCM_FORMAT_S32_LE, 4),  // S32 -> S32
            OutputFormat(SND_PCM_FORMAT_S32_LE, 4),  // S24 -> S32
            OutputFormat(SND_PCM_FORMAT_S16_LE, 2),  // S16
            OutputFormat(SND_PCM_FORMAT_S16_LE, 2)); // U8 -> S16

    // PcmProcessorLe without S32 support
    iProfiles.emplace_back(new PcmProcessorLe(*this, iSampleBuffer),
            OutputFormat(SND_PCM_FORMAT_S16_LE, 2),  // S32 -> S16
            OutputFormat(SND_PCM_FORMAT_S16_LE, 2),  // S24 -> S16
            OutputFormat(SND_PCM_FORMAT_S16_LE, 2),  // S16
            OutputFormat(SND_PCM_FORMAT_S16_LE, 2)); // U8 -> S16
}

DriverAlsa::Pimpl::~Pimpl()
{
    auto err = snd_pcm_close(iHandle);
    ASSERT(err == 0);
}

void DriverAlsa::Pimpl::ProcessPlayable(MsgPlayable* aMsg)
{
    if (! iDitch)
    	aMsg->Read(iProfiles[iProfileIndex].GetPcmProcessor());
}

void DriverAlsa::Pimpl::ProcessDrain()
{
    // Wait for the native audio buffers to empty.
    if (iProfileIndex != -1)
    {
        // Drain the PCM buffers.
        auto err = snd_pcm_drain(iHandle);
        if (err < 0)
        {
            OhLog::PrintError("DriverAlsa: snd_pcm_drain() error : %s\n",
                       snd_strerror(err));
            ASSERTS();
        }

        // Prepare the PCM to accept new data.
        err = snd_pcm_prepare(iHandle);

        if (err < 0)
        {
            OhLog::PrintError("DriverAlsa: snd_pcm_prepare() error : %s\n",
                       snd_strerror(err));
            ASSERTS();
        }
    }
}
#if 1
void DriverAlsa::Pimpl::Write(const Brx& aData)
{
    if (iSampleBytes == 0) {
        OhLog::PrintError("DriverAlsa: invalid sample size");
        return;
    }

    if ((aData.Bytes() % iSampleBytes) != 0) {
        OhLog::PrintError("DriverAlsa: PCM buffer is not frame aligned: "
                          "bytes=%u frameBytes=%u remainder=%u",
                          aData.Bytes(),
                          iSampleBytes,
                          aData.Bytes() % iSampleBytes);
        return;
    }

    const TByte* ptr = aData.Ptr();
    snd_pcm_uframes_t framesRemaining = aData.Bytes() / iSampleBytes;

    while (framesRemaining > 0) {
        snd_pcm_sframes_t framesWritten =
            snd_pcm_writei(iHandle, ptr, framesRemaining);

        if (framesWritten < 0) {
            const int writeError = static_cast<int>(framesWritten);

            if (writeError == -EPIPE) {
                ++iXrunCount;
                OhLog::PrintWarning("DriverAlsa: XRUN detected (count=%u)",
                                    iXrunCount);
            }

            const int err = snd_pcm_recover(iHandle, writeError, 1);

            if (err < 0) {
                OhLog::PrintError("DriverAlsa: snd_pcm_writei() unrecoverable error: %s",
                                  snd_strerror(err));
                return;
            }

            ++iRecoverCount;
            OhLog::Print("DriverAlsa: recovered from %s (recoveries=%u)",
                       snd_strerror(writeError),
                       iRecoverCount);
            continue;
        }

        if (framesWritten == 0) {
            ++iWaitCount;
            const int err = snd_pcm_wait(iHandle, 1000);

            if (err < 0) {
                OhLog::PrintError("DriverAlsa: snd_pcm_wait() error: %s",
                                  snd_strerror(err));
                return;
            }

            continue;
        }

        ptr += framesWritten * iSampleBytes;
        framesRemaining -= framesWritten;
        iBytesSent += framesWritten * iSampleBytes;
    }
}
#else
void DriverAlsa::Pimpl::Write(const Brx& aData)
{
    int err;

    err = snd_pcm_writei(iHandle, aData.Ptr(), aData.Bytes() / iSampleBytes);

    // Handle underrun errors.
    if(err == -EPIPE) {
        err = snd_pcm_prepare(iHandle);

        if (err < 0)
        {
            OhLog::PrintError("DriverAlsa: failed to snd_pcm_recover with %s\n",
                       snd_strerror(err));
            ASSERTS();
        }

        err = snd_pcm_writei(iHandle,
                             aData.Ptr(),
                             aData.Bytes() / iSampleBytes);
    }


    if (err < 0)
    {
        OhLog::PrintError("DriverAlsa: snd_pcm_writei() got error %s\n",
                   snd_strerror(err));
    }
    else
    {
        iBytesSent += aData.Bytes();
    }
}
#endif
#ifdef DEBUG
void DriverAlsa::Pimpl::LogPCMState()
{
    switch (snd_pcm_state(iHandle))
    {
        case SND_PCM_STATE_OPEN:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_OPEN\n");
            break;
        case SND_PCM_STATE_SETUP:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_SETUP\n");
            break;
        case SND_PCM_STATE_PREPARED:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_PREPARED\n");
            break;
        case SND_PCM_STATE_RUNNING:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_RUNNING\n");
            break;
        case SND_PCM_STATE_XRUN:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_XRUN\n");
            break;
        case SND_PCM_STATE_DRAINING:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_DRAINING\n");
            break;
        case SND_PCM_STATE_PAUSED:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_PAUSED\n");
            break;
        case SND_PCM_STATE_SUSPENDED:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_SUSPENDED\n");
            break;
        case SND_PCM_STATE_DISCONNECTED:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: SND_PCM_STATE_DISCONNECTED\n");
            break;
        default:
            OhLog::PrintDebug("DriverAlsa: PCM STATE: UNKNOWN\n");
            break;
    }
}
#endif

void DriverAlsa::Pimpl::ProcessDecodedStream(MsgDecodedStream* aMsg)
{
    if (iProfileIndex != -1)
    {
        // Drain and stop the PCM.
        auto err = snd_pcm_drain(iHandle);
        if (err < 0)
        {
            OhLog::PrintError("DriverAlsa: snd_pcm_drain() error : %s\n",
                       snd_strerror(err));
            ASSERTS();
        }
    }

    OhLog::Print("DriverAlsa: previous stream stats: "
               "bytes=%u xruns=%u recoveries=%u waits=%u\n",
               iBytesSent,
               iXrunCount,
               iRecoverCount,
               iWaitCount);

    iBytesSent = 0;
    iXrunCount = 0;
    iRecoverCount = 0;
    iWaitCount = 0;

    auto decodedStreamInfo = aMsg->StreamInfo();

    OhLog::Print("DriverAlsa: Finding PcmProcessor for stream: BitDepth = %d, "
               "SampleRate = %d, Channels = %d\n",
               decodedStreamInfo.BitDepth(), decodedStreamInfo.SampleRate(),
               decodedStreamInfo.NumChannels());

    // Mono plays badly on the Raspberry Pi and causes issues when
    // switching to a stereo track.
    //
    // So we configure the playback for stereo and duplicate the
    // channel data.
    if (decodedStreamInfo.NumChannels() == 1)
    {
        iDuplicateChannel = true;
    }
    else
    {
        iDuplicateChannel = false;
    }

    // Try the configured buffer first, then a 4x larger one: at low sample
    // rates (e.g. 16 kHz TTS) a small buffer can fall below the device
    // minimum buffer/period constraints in frames and every profile fails.
    const TUint kMaxBufferUs = 100000;
    TUint bufferTries[2] = { iBufferUs, iBufferUs * 4 };
    if (bufferTries[1] > kMaxBufferUs) {
        bufferTries[1] = kMaxBufferUs;
    }

    for (TUint t = 0; t < 2; ++t)
    for (TUint i = 0; i < iProfiles.size(); ++i)
    {
        if (TryProfile(iProfiles[i], decodedStreamInfo.BitDepth(),
                       decodedStreamInfo.NumChannels(),
                       decodedStreamInfo.SampleRate(), bufferTries[t]))
        {
            iProfileIndex = i;

            PcmProcessorBase& pcmP =
                (PcmProcessorBase&)iProfiles[i].GetPcmProcessor();
            pcmP.SetDuplicateChannel(iDuplicateChannel);
            pcmP.SetBitDepth(decodedStreamInfo.BitDepth());

            iSampleBytes =
                decodedStreamInfo.NumChannels() *
                iProfiles[i].GetFormat(decodedStreamInfo.BitDepth()).second;

            // If we manually converting mono to stereo the sample size doubles.
            if (iDuplicateChannel)
            {
                iSampleBytes *= 2;
            }

            iDitch = false;

            OhLog::PrintDebug("DriverAlsa: found PcmProcessor %d\n", iProfileIndex);

            return;
        }
    }

    OhLog::PrintWarning("DriverAlsa: Could not find a PcmProcessor for stream! "
               "BitDepth = %d, SampleRate = %d, Channels = %d\n",
               decodedStreamInfo.BitDepth(), decodedStreamInfo.SampleRate(),
               decodedStreamInfo.NumChannels());

    // Diagnose the device capabilities so the log says why nothing matched.
    snd_pcm_hw_params_t* hwParams;
    snd_pcm_hw_params_alloca(&hwParams);
    if (snd_pcm_hw_params_any(iHandle, hwParams) == 0) {
        unsigned int rateMin = 0, rateMax = 0;
        snd_pcm_hw_params_get_rate_min(hwParams, &rateMin, nullptr);
        snd_pcm_hw_params_get_rate_max(hwParams, &rateMax, nullptr);
        OhLog::PrintWarning("DriverAlsa: device supports rate range %u-%u Hz\n",
                            rateMin, rateMax);
    }

    iDitch = true;
    iProfileIndex = -1;
}
TBool DriverAlsa::Pimpl::TryProfile(Profile& aProfile,
                                    TUint aBitDepth,
                                    TUint aNumChannels,
                                    TUint aSampleRate,
                                    TUint aBufferUs)
{
    auto outputFormat = aProfile.GetFormat(aBitDepth);

    if (iDuplicateChannel) {
        aNumChannels *= 2;
    }

    snd_pcm_hw_params_t* hwParams;
    snd_pcm_sw_params_t* swParams;
    snd_pcm_hw_params_alloca(&hwParams);
    snd_pcm_sw_params_alloca(&swParams);

    auto rejected = [&](const char* aStep, int aErr) {
        OhLog::PrintWarning("DriverAlsa: profile rejected at %s (rate=%u bitDepth=%u channels=%u bufferUs=%u): %s\n",
                            aStep, aSampleRate, aBitDepth, aNumChannels, aBufferUs,
                            aErr < 0 ? snd_strerror(aErr) : "value not supported");
        return false;
    };

    int err = snd_pcm_hw_params_any(iHandle, hwParams);
    if (err < 0) return rejected("hw_params_any", err);

    err = snd_pcm_hw_params_set_access(iHandle, hwParams,
                                       SND_PCM_ACCESS_RW_INTERLEAVED);
    if (err < 0) return rejected("access", err);

    err = snd_pcm_hw_params_set_format(iHandle, hwParams,
                                       outputFormat.first);
    if (err < 0) return rejected("format", err);

    err = snd_pcm_hw_params_set_channels(iHandle, hwParams,
                                         aNumChannels);
    if (err < 0) return rejected("channels", err);

    unsigned int rate = aSampleRate;
    err = snd_pcm_hw_params_set_rate_near(iHandle, hwParams, &rate, nullptr);
    if (err < 0 || rate != aSampleRate) {
        OhLog::PrintWarning("DriverAlsa: profile rejected at rate: requested %u, nearest %u (%s)\n",
                            aSampleRate, rate, err < 0 ? snd_strerror(err) : "not supported");
        return false;
    }

    unsigned int bufferTime = aBufferUs;
    err = snd_pcm_hw_params_set_buffer_time_near(iHandle,
                                                 hwParams,
                                                 &bufferTime,
                                                 nullptr);
    if (err < 0) return rejected("buffer_time", err);

    // Réglage plus adapté SPI / embarqué :
    // plusieurs petites périodes dans un buffer assez confortable.
    unsigned int periodTime = bufferTime / 8;
    if (periodTime < 10000) {
        periodTime = 10000; // 10 ms minimum
    }

    err = snd_pcm_hw_params_set_period_time_near(iHandle,
                                                 hwParams,
                                                 &periodTime,
                                                 nullptr);
    if (err < 0) return rejected("period_time", err);

    err = snd_pcm_hw_params(iHandle, hwParams);
    if (err < 0) return rejected("hw_params", err);

    snd_pcm_uframes_t bufferSize = 0;
    snd_pcm_uframes_t periodSize = 0;

    snd_pcm_hw_params_get_buffer_size(hwParams, &bufferSize);
    snd_pcm_hw_params_get_period_size(hwParams, &periodSize, nullptr);

    err = snd_pcm_sw_params_current(iHandle, swParams);
    if (err < 0) return rejected("sw_params_current", err);

    err = snd_pcm_sw_params_set_start_threshold(iHandle,
                                                swParams,
                                                periodSize);
    if (err < 0) return rejected("start_threshold", err);

    err = snd_pcm_sw_params_set_avail_min(iHandle,
                                          swParams,
                                          periodSize);
    if (err < 0) return rejected("avail_min", err);

    err = snd_pcm_sw_params(iHandle, swParams);
    if (err < 0) return rejected("sw_params", err);

    snd_pcm_uframes_t startThreshold = 0;
    snd_pcm_uframes_t availMin = 0;
    snd_pcm_sw_params_get_start_threshold(swParams, &startThreshold);
    snd_pcm_sw_params_get_avail_min(swParams, &availMin);

    err = snd_pcm_prepare(iHandle);
    if (err < 0) return rejected("prepare", err);

    OhLog::Print("DriverAlsa: configured ALSA: rate=%u channels=%u "
               "format=%d buffer=%lu frames/%u us "
               "period=%lu frames/%u us "
               "startThreshold=%lu availMin=%lu\n",
               rate,
               aNumChannels,
               outputFormat.first,
               bufferSize,
               bufferTime,
               periodSize,
               periodTime,
               startThreshold,
               availMin);

    return true;
}
TUint DriverAlsa::Pimpl::DriverDelayJiffies(TUint aSampleRate)
{
    if (!aSampleRate || iProfileIndex == -1) {
        OhLog::Print("DriverAlsa: delay report=0 reason=no-profile rate=%u profile=%d state=%d\n",
                     aSampleRate, iProfileIndex, static_cast<int>(snd_pcm_state(iHandle)));
        return 0;
    }

    snd_pcm_sframes_t delayFrames = 0;
    // While the stream is (re)configured - e.g. a live radio switching sample
    // rate 24k->48k - the handle is in SETUP/OPEN state and snd_pcm_delay()
    // returns -EBADF. That is expected, not an error: report no delay.
    const snd_pcm_state_t state = snd_pcm_state(iHandle);
    OhLog::Print("DriverAlsa: delay query rate=%u state=%d\n",
                 aSampleRate, static_cast<int>(state));
    if (state != SND_PCM_STATE_PREPARED && state != SND_PCM_STATE_RUNNING
        && state != SND_PCM_STATE_PAUSED && state != SND_PCM_STATE_XRUN) {
        OhLog::Print("DriverAlsa: delay report=0 reason=pcm-state rate=%u state=%d\n",
                     aSampleRate, static_cast<int>(state));
        return 0;
    }
    int ret = snd_pcm_delay(iHandle, &delayFrames);

    if (ret < 0) {
        ret = snd_pcm_recover(iHandle, ret, 1);
        if (ret < 0) {
            if (ret == -EBADF) {
                OhLog::PrintWarning("DriverAlsa: snd_pcm_delay() not available in current pcm state (stream reconfiguring)\n");
            }
            else {
                OhLog::PrintError("DriverAlsa: snd_pcm_delay() error: %s\n",
                                  snd_strerror(ret));
            }
            OhLog::Print("DriverAlsa: delay report=0 reason=recover-failed rate=%u state=%d ret=%d\n",
                         aSampleRate, static_cast<int>(state), ret);
            return 0;
        }

        ret = snd_pcm_delay(iHandle, &delayFrames);
        if (ret < 0) {
            OhLog::Print("DriverAlsa: delay report=0 reason=delay-failed rate=%u state=%d ret=%d\n",
                         aSampleRate, static_cast<int>(state), ret);
            return 0;
        }
    }

    if (delayFrames < 0) {
        delayFrames = 0;
    }

    snd_pcm_hw_params_t* hwParams;
    snd_pcm_hw_params_alloca(&hwParams);
    ret = snd_pcm_hw_params_current(iHandle, hwParams);
    if (ret < 0) {
        OhLog::Print("DriverAlsa: delay report=0 reason=hw-params-current rate=%u state=%d ret=%d\n",
                     aSampleRate, static_cast<int>(state), ret);
        return 0;
    }

    unsigned int handleRate = 0;
    ret = snd_pcm_hw_params_get_rate(hwParams, &handleRate, nullptr);
    if (ret < 0 || handleRate == 0) {
        OhLog::Print("DriverAlsa: delay report=0 reason=hw-params-rate rate=%u handleRate=%u state=%d ret=%d\n",
                     aSampleRate, handleRate, static_cast<int>(state), ret);
        return 0;
    }

    const TUint delayJiffies = (TUint)delayFrames * Jiffies::PerSample(handleRate);
    OhLog::Print("DriverAlsa: delay report rate=%u handleRate=%u state=%d frames=%ld jiffies=%u ms=%u\n",
                 aSampleRate, handleRate, static_cast<int>(state), static_cast<long>(delayFrames),
                 delayJiffies, delayJiffies / Jiffies::kPerMs);
#ifdef OHPLAYER_DIAG_ALSA_PREPARED_DELAY_CACHE
    TUint cachedDelayJiffies = 0;
    const TUint reportedDelayJiffies = iDelayCache.Report(state == SND_PCM_STATE_RUNNING,
                                                          state == SND_PCM_STATE_PREPARED,
                                                          delayJiffies, cachedDelayJiffies);
    OhLog::Print("DIAG DriverAlsa: delay cache state=%d actual=%u cached=%u reported=%u rate=%u handleRate=%u\n",
                 static_cast<int>(state), delayJiffies, cachedDelayJiffies,
                 reportedDelayJiffies, aSampleRate, handleRate);
    return reportedDelayJiffies;
#else
    return delayJiffies;
#endif
}

// DriverAlsa

const TUint DriverAlsa::kSupportedMsgTypes = PipelineElement::MsgType::eMode
| PipelineElement::MsgType::eDrain
| PipelineElement::MsgType::eHalt
| PipelineElement::MsgType::eDecodedStream
| PipelineElement::MsgType::ePlayable
| PipelineElement::MsgType::eQuit;

DriverAlsa::DriverAlsa(IPipeline& aPipeline, TUint aBufferUs)
    : PipelineElement(kSupportedMsgTypes)
    , iPimpl(new Pimpl("default", aBufferUs))
    , iPipeline(aPipeline)
    , iMutex("alsa")
    , iQuit(false)
{
    iPipeline.SetAnimator(*this);

    iThread = new ThreadFunctor("PipelineAnimator",
                                MakeFunctor(*this, &DriverAlsa::AudioThread),
                                kPrioritySystemHighest);
    iThread->Start();
}

DriverAlsa::~DriverAlsa()
{
    delete iThread;
    delete iPimpl;
}
void DriverAlsa::PipelineAnimatorGetMaxSampleRates(TUint& aPcm, TUint& aDsd) const
{
    aPcm = 192000;
    aDsd = 5644800;
}
void DriverAlsa::AudioThread()
{
    try
    {
        for (;;)
        {
            Msg* msg = iPipeline.Pull();
            msg = msg->Process(*this);
            if (msg != NULL)
            {
                msg->RemoveRef();
            }

            AutoMutex am(iMutex);
            if (iQuit)
                break;
        }
    }
    catch (ThreadKill&) {}
}

TUint DriverAlsa::PipelineAnimatorBufferJiffies() const
{
	OhLog::Print("DriverAlsa: buffer report=0 jiffies reason=stub\n");
	return 0;
}

TUint DriverAlsa::PipelineAnimatorDelayJiffies(AudioFormat aFormat,
											   TUint aSampleRate,
                                               TUint /*aBitDepth*/,
                                               TUint /*aNumChannels*/) const
{
	if (aFormat == AudioFormat::Dsd) {
		THROW(FormatUnsupported);
	}
    return iPimpl->DriverDelayJiffies(aSampleRate);
}

void DriverAlsa::PipelineAnimatorDsdBlockConfiguration(TUint& aSampleBlockWords, TUint& aPadBytesPerChunk) const
{
}

TUint DriverAlsa::PipelineAnimatorMaxBitDepth() const
{
    return 0;
}

Msg* DriverAlsa::ProcessMsg(MsgHalt* aMsg)
{
    aMsg->ReportHalted();

    return aMsg;
}

Msg* DriverAlsa::ProcessMsg(MsgDecodedStream* aMsg)
{
    iPimpl->ProcessDecodedStream(aMsg);
    return aMsg;
}

Msg* DriverAlsa::ProcessMsg(MsgPlayable* aMsg)
{
    iPimpl->ProcessPlayable(aMsg);
    return aMsg;
}

Msg* DriverAlsa::ProcessMsg(MsgQuit* aMsg)
{
    AutoMutex am(iMutex);
    iQuit = true;
    return aMsg;
}

Msg* DriverAlsa::ProcessMsg(MsgMode* aMsg)
{
    // TODO
    return aMsg;
}

Msg* DriverAlsa::ProcessMsg(MsgDrain* aMsg)
{
    // Ensure the ALSA audio buffer is emptied.
    iPimpl->ProcessDrain();

    aMsg->ReportDrained();

    return aMsg;
}
