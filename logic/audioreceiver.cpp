#include "audioreceiver.h"

#include <algorithm>
#include <chrono>
#include <utility>
#include <vector>

#ifdef AMURCORE_HAVE_GSTREAMER
#include <gst/gst.h>
#endif

namespace {
long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}
// rc.api.v2.AudioCodec, kept numeric so this file needs no protobuf.
constexpr int kCodecL16 = 1;
constexpr int kCodecPcmu = 2;
constexpr int kCodecOpus = 3;
}  // namespace

AudioReceiver::AudioReceiver(std::string sink) : sink_(std::move(sink)) {}

AudioReceiver::~AudioReceiver() { stop(); }

long long AudioReceiver::msSinceAudio() const
{
    return lastLevelMs_ < 0 ? -1 : nowMs() - lastLevelMs_;
}

#ifdef AMURCORE_HAVE_GSTREAMER

bool AudioReceiver::start(const Format &format)
{
    stop();
    error_.clear();
    GError *initError = nullptr;
    if (!gst_init_check(nullptr, nullptr, &initError)) {
        error_ = std::string("GStreamer init failed: ") + (initError ? initError->message : "?");
        if (initError) g_error_free(initError);
        return false;
    }
    if (format.port < 1024 || format.port > 65535 || format.sampleRate < 8000 ||
        format.sampleRate > 48000 || format.channels < 1 || format.channels > 2) {
        error_ = "robot sent an unusable audio format";
        return false;
    }
    const char *encoding = nullptr;
    const char *depayName = nullptr;
    const char *decoderName = nullptr;
    int clockRate = format.sampleRate;
    switch (format.codec) {
    case kCodecL16: encoding = "L16"; depayName = "rtpL16depay"; break;
    case kCodecPcmu: encoding = "PCMU"; depayName = "rtppcmudepay"; decoderName = "mulawdec"; break;
    case kCodecOpus: encoding = "OPUS"; depayName = "rtpopusdepay"; decoderName = "opusdec"; clockRate = 48000; break;
    default: error_ = "unknown audio codec from the robot"; return false;
    }

    std::vector<GstElement *> chain;
    auto make = [this, &chain](const char *factory) {
        GstElement *e = gst_element_factory_make(factory, nullptr);
        if (!e && error_.empty())
            error_ = std::string("GStreamer element \"") + factory + "\" is missing (install gst-plugins)";
        chain.push_back(e);
        return e;
    };
    GstElement *src = make("udpsrc");
    if (src) {
        GstCaps *caps = gst_caps_new_simple("application/x-rtp",
                                            "media", G_TYPE_STRING, "audio",
                                            "clock-rate", G_TYPE_INT, clockRate,
                                            "encoding-name", G_TYPE_STRING, encoding,
                                            "payload", G_TYPE_INT, format.payloadType, nullptr);
        if (format.codec == kCodecL16)
            gst_caps_set_simple(caps, "channels", G_TYPE_INT, format.channels, nullptr);
        g_object_set(src, "port", format.port, "caps", caps, nullptr);
        gst_caps_unref(caps);
    }
    GstElement *jitter = make("rtpjitterbuffer");
    // 400 ms and no drops: over a VPN the robot's packets arrive 80-280 ms apart in
    // delay; a late packet played late is a short pause, a dropped one is a gap.
    if (jitter) g_object_set(jitter, "latency", 400u, "drop-on-latency", FALSE, nullptr);
    make(depayName);
    if (decoderName) make(decoderName);
    make("audioconvert");
    make("audioresample");
    GstElement *level = make("level");
    if (level) g_object_set(level, "interval", static_cast<guint64>(100 * GST_MSECOND),
                            "post-messages", TRUE, nullptr);
    GstElement *volume = make("volume");
    if (volume) g_object_set(volume, "volume", volume_, nullptr);
    GstElement *sink = make(sink_.c_str());
    if (sink && sink_ != "autoaudiosink") g_object_set(sink, "sync", FALSE, nullptr);

    GstElement *pipeline = gst_pipeline_new("amurcore_robot_audio");
    const bool ok = error_.empty() && pipeline;
    for (GstElement *e : chain) {
        if (!e) continue;
        if (ok) gst_bin_add(GST_BIN(pipeline), e);
        else gst_object_unref(e);
    }
    if (!ok) {
        if (pipeline) gst_object_unref(pipeline);
        if (error_.empty()) error_ = "cannot create the audio pipeline";
        return false;
    }
    for (std::size_t i = 0; i + 1 < chain.size(); ++i) {
        if (!gst_element_link(chain[i], chain[i + 1])) {
            error_ = std::string("cannot link ") + GST_ELEMENT_NAME(chain[i]) + " -> " +
                     GST_ELEMENT_NAME(chain[i + 1]);
            gst_object_unref(pipeline);
            return false;
        }
    }
    pipeline_ = pipeline;
    volumeElement_ = volume;
    format_ = format;
    levelDb_ = -100.0;
    lastLevelMs_ = -1;
    if (gst_element_set_state(pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        poll();
        if (error_.empty()) error_ = "cannot open UDP port " + std::to_string(format.port) + " or the speakers";
        stop();
        return false;
    }
    return true;
}

void AudioReceiver::stop()
{
    if (!pipeline_) return;
    auto *pipeline = static_cast<GstElement *>(pipeline_);
    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(pipeline);
    pipeline_ = nullptr;
    volumeElement_ = nullptr;
    levelDb_ = -100.0;
}

void AudioReceiver::setVolume(double volume)
{
    volume_ = std::clamp(volume, 0.0, 4.0);
    if (volumeElement_) g_object_set(static_cast<GstElement *>(volumeElement_), "volume", volume_, nullptr);
}

bool AudioReceiver::poll()
{
    if (!pipeline_) return true;
    GstBus *bus = gst_element_get_bus(static_cast<GstElement *>(pipeline_));
    bool alive = true;
    while (GstMessage *msg = gst_bus_pop_filtered(
               bus, static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_ELEMENT))) {
        if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
            GError *err = nullptr;
            gchar *debug = nullptr;
            gst_message_parse_error(msg, &err, &debug);
            error_ = std::string(GST_OBJECT_NAME(GST_MESSAGE_SRC(msg))) + ": " + (err ? err->message : "error");
            if (err) g_error_free(err);
            g_free(debug);
            alive = false;
        } else if (const GstStructure *s = gst_message_get_structure(msg);
                   s && gst_structure_has_name(s, "level")) {
            // "peak": one gdouble per channel (GValueArray in GStreamer 1.x).
            double peak = -100.0;
            const GValue *list = gst_structure_get_value(s, "peak");
            if (list && GST_VALUE_HOLDS_ARRAY(list)) {
                for (guint i = 0; i < gst_value_array_get_size(list); ++i)
                    peak = std::max(peak, g_value_get_double(gst_value_array_get_value(list, i)));
            } else if (list) {
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
                if (G_VALUE_TYPE(list) == g_value_array_get_type()) {
                    auto *array = static_cast<GValueArray *>(g_value_get_boxed(list));
                    for (guint i = 0; array && i < array->n_values; ++i)
                        peak = std::max(peak, g_value_get_double(g_value_array_get_nth(array, i)));
                }
G_GNUC_END_IGNORE_DEPRECATIONS
            }
            levelDb_ = std::max(peak, -100.0);
            lastLevelMs_ = nowMs();
        }
        gst_message_unref(msg);
    }
    gst_object_unref(bus);
    if (!alive) stop();
    return alive;
}

#else  // !AMURCORE_HAVE_GSTREAMER

bool AudioReceiver::start(const Format &)
{
    error_ = "AmurCore was built without GStreamer";
    return false;
}
void AudioReceiver::stop() {}
void AudioReceiver::setVolume(double volume) { volume_ = std::clamp(volume, 0.0, 4.0); }
bool AudioReceiver::poll() { return true; }

#endif
