// Offscreen Qt5 test for the robot microphone dock (Controls.audio / Sensors.audio).
// With GStreamer it also plays a real RTP L16 stream into a fakesink.
#include "logic/robotaudiowidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QSettings>
#include <QSlider>
#include <QTemporaryDir>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>

#ifdef AMURCORE_HAVE_GSTREAMER
#include <gst/gst.h>
#endif

namespace {
void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

void waitMs(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 20);
}

int freeUdpPort() {
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
    socklen_t len = sizeof(addr);
    getsockname(s, reinterpret_cast<sockaddr *>(&addr), &len);
    close(s);
    return ntohs(addr.sin_port);
}
}  // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir home;
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home.path());
    try {
        auto controls = std::make_shared<Robot::Controls>();
        auto sensors = std::make_shared<Robot::Sensors>();
        std::mutex mutex;
        RobotAudioWidget widget(controls, sensors, mutex, nullptr, "fakesink");
        auto *listen = widget.findChild<QCheckBox *>("robotAudioListen");
        auto *volume = widget.findChild<QSlider *>("robotAudioVolume");
        auto *status = widget.findChild<QLabel *>("robotAudioStatus");
        require(listen && volume && status, "robot audio controls missing");
        widget.show();
        require(widget.volumePercent() == 100, "default volume is not 100 %");

        // No robot: Listen may be checked but nothing is requested.
        widget.setListening(true);
        widget.refresh();
        require(!controls->has_audio(), "audio requested without a robot");

        // Robot without the capability: still nothing.
        auto *info = sensors->mutable_robot_info();
        info->set_robot_id("beerbot");
        info->add_capabilities()->set_id("speech.tts");
        widget.refresh();
        require(!controls->has_audio(), "audio requested without audio.microphone");

        info->add_capabilities()->set_id("audio.microphone");
        widget.refresh();
        require(controls->has_audio() && controls->audio().enabled(), "Listen did not request audio");

        // Robot announces a stream: the receiver follows its format.
        const int port = freeUdpPort();
        auto *audio = sensors->mutable_audio();
        audio->set_streaming(true);
        audio->set_codec(rc::api::v2::AUDIO_CODEC_L16);
        audio->set_sample_rate(16000);
        audio->set_channels(1);
        audio->set_port(static_cast<uint32_t>(port));
        audio->set_payload_type(96);
        widget.refresh();
#ifdef AMURCORE_HAVE_GSTREAMER
        require(widget.receiver().running(), widget.receiver().error().c_str());
        require(widget.receiver().format().port == port, "receiver on the wrong port");

        // Volume slider drives the playback volume and is remembered.
        widget.setVolumePercent(150);
        require(widget.receiver().volume() == 1.5, "volume not applied");
        {
            QSettings saved(QSettings::IniFormat, QSettings::UserScope, "AmurCore", "RobotAudio");
            require(saved.value("volume").toInt() == 150, "volume not saved");
        }

        // A real robot-like sender: sine -> L16 RTP -> UDP.
        const std::string desc =
            "audiotestsrc is-live=true volume=0.5 ! audioconvert ! audioresample"
            " ! audio/x-raw,format=S16BE,rate=16000,channels=1 ! rtpL16pay pt=96"
            " ! udpsink host=127.0.0.1 port=" + std::to_string(port);
        GError *err = nullptr;
        GstElement *sender = gst_parse_launch(desc.c_str(), &err);
        require(sender && !err, "cannot build the test sender");
        gst_element_set_state(sender, GST_STATE_PLAYING);
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 4000 && widget.receiver().msSinceAudio() < 0) waitMs(100);
        require(widget.receiver().msSinceAudio() >= 0, "no audio level from the received stream");
        require(widget.receiver().levelDb() > -40.0, "received sine is too quiet");
        require(status->text().contains("Listening"), "status does not say Listening");
        gst_element_set_state(sender, GST_STATE_NULL);
        gst_object_unref(sender);
#else
        require(!widget.receiver().running(), "receiver runs without GStreamer");
        require(status->text().contains("without GStreamer"), "missing no-GStreamer notice");
#endif

        // Robot disconnects (the server clears robot_info and audio): request and playback end.
        sensors->clear_robot_info();
        sensors->clear_audio();
        widget.refresh();
        require(!controls->has_audio(), "audio still requested after disconnect");
        require(!widget.receiver().running(), "receiver still running after disconnect");
        require(listen->isChecked(), "Listen should stay checked to resume");

        // It comes back by itself, and unchecking switches the robot microphone off.
        info = sensors->mutable_robot_info();
        info->set_robot_id("beerbot");
        info->add_capabilities()->set_id("audio.microphone");
        widget.refresh();
        require(controls->has_audio() && controls->audio().enabled(), "no resume after reconnect");
        widget.setListening(false);
        require(!controls->has_audio(), "unchecking did not stop the request");
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << std::endl;
        return 1;
    }
    std::cout << "robot audio widget smoke OK" << std::endl;
    return 0;
}
