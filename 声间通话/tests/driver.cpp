// Runs the real window, controlled over the parent process's stdin for repeatable GUI tests.
#include <pjsua-lib/pjsua.h>
#include <windows.h>
#include "window.h"
#include <QApplication>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMetaEnum>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <atomic>
#include <chrono>
#include <iostream>

// Inject a short tone at the sender's audio bridge and timestamp its first
// decoded samples at the other bridge. Both clients use the same Windows clock.
namespace {
std::atomic<int> toneFrames{0};
std::atomic<long long> sentUs{0}, receivedUs{0};
long long nowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
pj_status_t generate(pjmedia_port *port, pjmedia_frame *frame) {
    const auto count = PJMEDIA_PIA_SPF(&port->info);
    auto *samples = static_cast<pj_int16_t *>(frame->buf);
    frame->size = count * sizeof(*samples);
    frame->type = PJMEDIA_FRAME_TYPE_AUDIO;
    if (toneFrames.load() > 0) {
        if (toneFrames.fetch_sub(1) == 4) sentUs = nowUs();
        for (unsigned i = 0; i < count; ++i) samples[i] = i % 16 < 8 ? 10000 : -10000;
    } else {
        pj_bzero(samples, frame->size);
    }
    return PJ_SUCCESS;
}
pj_status_t detect(pjmedia_port *, pjmedia_frame *frame) {
    if (receivedUs.load() || frame->type != PJMEDIA_FRAME_TYPE_AUDIO) return PJ_SUCCESS;
    auto *samples = static_cast<const pj_int16_t *>(frame->buf);
    unsigned hits = 0;
    for (unsigned i = 0; i < frame->size / sizeof(*samples); ++i) {
        if (std::abs(int(samples[i])) > 1500 && ++hits == 8) {
            receivedUs = nowUs();
            break;
        }
    }
    return PJ_SUCCESS;
}
bool attachProbe() {
    pjsua_call_id id;
    unsigned count = 1;
    if (pjsua_enum_calls(&id, &count) != PJ_SUCCESS || !count) return false;
    const auto stream = pjsua_call_get_conf_port(id);
    if (stream < 0) return false;
    auto *pool = pjsua_pool_create("latency", 2048, 2048);
    if (!pool) return false;
    auto *port = PJ_POOL_ZALLOC_T(pool, pjmedia_port);
    pj_str_t name = pj_str(const_cast<char *>("latency"));
    pjmedia_port_info_init(&port->info, &name, PJMEDIA_SIG_CLASS_PORT_AUD('L','T'), 16000, 1, 16, 160);
    port->port_data.pdata = pool;
    port->get_frame = generate;
    port->put_frame = detect;
    port->on_destroy = [](pjmedia_port *p) -> pj_status_t {
        pj_pool_release(static_cast<pj_pool_t *>(p->port_data.pdata));
        return PJ_SUCCESS;
    };
    pjsua_conf_port_id slot;
    if (pjmedia_port_init_grp_lock(port, pool, nullptr) != PJ_SUCCESS ||
        pjsua_conf_add_port(pool, port, &slot) != PJ_SUCCESS) {
        pjmedia_port_destroy(port);
        return false;
    }
    pjmedia_port_destroy(port); // The conference owns the remaining reference.
    return pjsua_conf_connect(slot, stream) == PJ_SUCCESS && pjsua_conf_connect(stream, slot) == PJ_SUCCESS;
}
}

static QJsonObject mediaSnapshot() {
    pjsua_call_id ids[PJSUA_MAX_CALLS];
    unsigned count = PJSUA_MAX_CALLS;
    QJsonObject result;
    if (pjsua_enum_calls(ids, &count) != PJ_SUCCESS || count != 1) return result;
    const auto slot = pjsua_call_get_conf_port(ids[0]);
    pjsua_conf_port_info input{}, remote{};
    if (slot < 0 || pjsua_conf_get_port_info(0, &input) != PJ_SUCCESS ||
        pjsua_conf_get_port_info(slot, &remote) != PJ_SUCCESS) return result;
    bool microphone = false, playback = false;
    for (unsigned i = 0; i < input.listener_cnt; ++i) microphone |= input.listeners[i] == slot;
    for (unsigned i = 0; i < remote.listener_cnt; ++i) playback |= remote.listeners[i] == 0;
    result["microphone"] = microphone;
    result["playback"] = playback;
    pjsua_stream_stat stats{};
    if (pjsua_call_get_stream_stat(ids[0], 0, &stats) == PJ_SUCCESS) {
        result["rx"] = double(stats.rtcp.rx.pkt);
        result["tx"] = double(stats.rtcp.tx.pkt);
        result["jbMs"] = int(stats.jbuf.avg_delay);
        result["lost"] = int(stats.rtcp.rx.loss);
    }
    pjsua_call_info call{};
    if (pjsua_call_get_info(ids[0], &call) == PJ_SUCCESS) {
        for (unsigned i = 0; i < call.media_cnt; ++i) {
            if (call.media[i].type != PJMEDIA_TYPE_VIDEO) continue;
            unsigned index = call.media[i].index;
            pjsua_stream_info info{};
            if (pjsua_call_get_stream_info(ids[0], index, &info) == PJ_SUCCESS) {
                auto codec = info.info.vid.codec_info.encoding_name;
                result["codec"] = QString::fromLatin1(codec.ptr, codec.slen);
            }
            if (pjsua_call_get_stream_stat(ids[0], index, &stats) == PJ_SUCCESS) {
                result["videoRx"] = double(stats.rtcp.rx.pkt);
                result["videoTx"] = double(stats.rtcp.tx.pkt);
            }
        }
    }
    return result;
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setOrganizationName("ShengjianTest");
    const QString settingsDir = qEnvironmentVariable("SHENGJIAN_TEST_SETTINGS");
    if (!settingsDir.isEmpty()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir);
    }
    if (app.platformName() == "offscreen") {
        const auto fonts = qEnvironmentVariable("SystemRoot") + "/Fonts/";
        for (const auto *file : {"msyh.ttc", "msyhbd.ttc", "consola.ttf"})
            QFontDatabase::addApplicationFont(fonts + file);
    }
    const bool hardware = app.arguments().contains("--hardware");
    Window window("127.0.0.1", settingsDir.isEmpty() ? 0 : Window::defaultPort(),
                  !hardware, !app.arguments().contains("--physical-camera"));
    const auto onlyCodec = qgetenv("SHENGJIAN_TEST_CODEC");
    if (!onlyCodec.isEmpty()) {
        pjsua_codec_info codecs[32];
        unsigned count = 32;
        if (pjsua_vid_enum_codecs(codecs, &count) != PJ_SUCCESS) return 2;
        for (unsigned i = 0; i < count; ++i) {
            const auto id = codecs[i].codec_id;
            if (!QByteArray(id.ptr, id.slen).startsWith(onlyCodec + "/"))
                pjsua_vid_codec_set_priority(&id, 0);
        }
    }
    window.show();
    auto snapshot = [&] {
        auto &engine = window.engine();
        QJsonObject data = mediaSnapshot();
        data["state"] = QMetaEnum::fromType<Engine::State>().valueToKey(int(engine.state()));
        data["local"] = engine.local();
        data["feedback"] = window.findChild<QLabel *>("feedback")->text();
        data["portEnabled"] = window.findChild<QPushButton *>("portSettings")->isEnabled();
        data["status"] = engine.status();
        data["registration"] = engine.registrationText();
        data["muted"] = engine.muted();
        data["cameras"] = QJsonArray::fromStringList(engine.cameras());
        data["cameraOn"] = engine.cameraOn();
        data["videoNotice"] = engine.videoNotice();
        auto sample = [](const QImage &frame) {
            int low = 255, high = 0;
            if (frame.isNull()) return -1;
            for (int y=4; y<frame.height(); y+=12)
                for (int x=4; x<frame.width(); x+=12) {
                    const int v = qGray(frame.pixel(x,y));
                    low = qMin(low,v);
                    high = qMax(high,v);
                }
            return high-low;
        };
        data["localContrast"] = sample(engine.localFrame());
        data["remoteContrast"] = sample(engine.remoteFrame());
        data["clock"] = window.findChild<QLabel *>("clock")->text();
        data["sentUs"] = qint64(sentUs.load());
        data["receivedUs"] = qint64(receivedUs.load());
        std::cout << "RESULT " << QJsonDocument(data).toJson(QJsonDocument::Compact).toStdString() << std::endl;
    };
    QByteArray pending;
    QTimer input;
    QObject::connect(&input, &QTimer::timeout, &window, [&] {
        HANDLE pipe = GetStdHandle(STD_INPUT_HANDLE);
        DWORD available = 0, bytes = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) { app.quit(); return; }
        if (!available) return;
        char buffer[512];
        if (!ReadFile(pipe, buffer, qMin<DWORD>(available, sizeof(buffer)), &bytes, nullptr)) return;
        pending.append(buffer, bytes);
        auto pos = pending.indexOf('\n');
        if (pos < 0) return;
        const QString command = QString::fromUtf8(pending.first(pos)).trimmed();
        pending.remove(0, pos+1);
        const QString action = command.section(' ', 0, 0);
        if (action == "attachProbe" && !hardware && !attachProbe()) std::abort();
        if (action == "listen") receivedUs = 0;
        if (action == "tone") {
            sentUs = 0;
            toneFrames = 4;
        }
        if (action == "dial") window.findChild<QLineEdit *>("destination")->setText(command.section(' ', 1));
        if (action == "applyPort") window.findChild<QLineEdit *>("localPort")->setText(command.section(' ', 1));
        if (action == "account") {
            window.findChild<QLineEdit *>("server")->setText(command.section(' ', 1, 1));
            window.findChild<QLineEdit *>("extension")->setText(command.section(' ', 2, 2));
            window.findChild<QLineEdit *>("password")->setText(command.section(' ', 3));
        }
        if (action == "shot") window.grab().save(command.section(' ', 1));
        else if (action == "quit") app.quit();
        else if (action != "poll") {
            auto *control = window.findChild<QPushButton *>(action);
            if (control && control->isVisible() && control->isEnabled()) control->click();
        }
        snapshot();
    });
    input.start(10);
    snapshot();
    return app.exec();
}

