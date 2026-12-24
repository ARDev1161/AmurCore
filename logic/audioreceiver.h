#ifndef AUDIORECEIVER_H
#define AUDIORECEIVER_H

#include <string>

/**
 * @brief Plays the robot microphone: RTP/UDP -> decoder -> level -> volume -> speakers.
 *
 * udpsrc port ! rtpjitterbuffer ! rtpL16depay | rtppcmudepay ! mulawdec | rtpopusdepay ! opusdec
 *   ! audioconvert ! audioresample ! level ! volume ! autoaudiosink
 *
 * The format comes from the robot's rc.api.v2.AudioStatus (codec enum, rate,
 * channels, port); no pipeline text from the robot is parsed. The volume can be
 * changed while playing. Not thread safe: the GUI thread owns it.
 * Without GStreamer at build time start() fails with a message.
 */
class AudioReceiver
{
public:
    struct Format
    {
        int codec = 0;        ///< rc.api.v2.AudioCodec value.
        int sampleRate = 0;
        int channels = 1;
        int port = 0;
        int payloadType = 96;
        bool operator==(const Format &o) const
        {
            return codec == o.codec && sampleRate == o.sampleRate && channels == o.channels &&
                   port == o.port && payloadType == o.payloadType;
        }
        bool operator!=(const Format &o) const { return !(*this == o); }
    };

    /// @param sink GStreamer sink factory; tests pass "fakesink".
    explicit AudioReceiver(std::string sink = "autoaudiosink");
    ~AudioReceiver();
    AudioReceiver(const AudioReceiver &) = delete;
    AudioReceiver &operator=(const AudioReceiver &) = delete;

    bool start(const Format &format);
    void stop();
    bool running() const { return pipeline_ != nullptr; }
    const Format &format() const { return format_; }
    /// 0.0 = mute, 1.0 = as received, up to 4.0.
    void setVolume(double volume);
    double volume() const { return volume_; }
    /// Drain the bus. @return false when the pipeline stopped on an error (see error()).
    bool poll();
    /// Peak level of the last ~100 ms in dBFS (-100 when silent or not playing).
    double levelDb() const { return levelDb_; }
    /// Milliseconds since the last level message, i.e. since audio last arrived; -1 never.
    long long msSinceAudio() const;
    const std::string &error() const { return error_; }

private:
    std::string sink_;
    void *pipeline_ = nullptr;  // GstElement*
    void *volumeElement_ = nullptr;
    Format format_;
    double volume_ = 1.0;
    double levelDb_ = -100.0;
    long long lastLevelMs_ = -1;
    std::string error_;
};

#endif // AUDIORECEIVER_H
