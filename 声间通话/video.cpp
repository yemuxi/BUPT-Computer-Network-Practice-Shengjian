#include <pjsua2.hpp>
#include <pjmedia/port.h>
#include <pjmedia/format.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "video.h"
#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QVector>

namespace {
constexpr int width = 352, height = 288;
constexpr int frameSize = width * height * 3 / 2;
void check(pj_status_t status, const char *operation) {
    if (status != PJ_SUCCESS)
        throw pj::Error(status, operation, pj::Endpoint::instance().utilStrError(status), "", 0);
}
struct Frames {
    QMutex lock;
    QByteArray i420;
    quint64 sequence = 0;
};

// The bridge holds a group-lock reference while a put_frame callback can still run.
struct FramePort {
    pjmedia_port port{};
    pj_pool_t *pool;
    std::shared_ptr<Frames> frames;
    static pj_status_t put(pjmedia_port *port, pjmedia_frame *frame) {
        if (frame->type != PJMEDIA_FRAME_TYPE_VIDEO || !frame->buf || frame->size != frameSize) return PJ_SUCCESS;
        auto &f = *static_cast<FramePort *>(port->port_data.pdata)->frames;
        QMutexLocker lock(&f.lock);
        f.i420 = QByteArray(static_cast<const char *>(frame->buf), frameSize);
        ++f.sequence;
        return PJ_SUCCESS;
    }
    static pj_status_t destroy(pjmedia_port *port) {
        auto *self = static_cast<FramePort *>(port->port_data.pdata);
        pj_pool_release(self->pool);
        delete self;
        return PJ_SUCCESS;
    }
};

class Sink {
    FramePort *port_ = nullptr;
    int slot_ = -1, source_ = -1;
    quint64 shown_ = 0;
    QImage image_;
public:
    ~Sink() { clear(); }
    void clear() {
        if (slot_ >= 0) pjsua_vid_conf_remove_port(slot_);
        if (port_) pjmedia_port_destroy(&port_->port);
        port_ = nullptr;
        source_ = slot_ = -1;
        shown_ = 0;
        image_ = {};
    }
    void connect(int source, unsigned captureRate) {
        if (source < 0) { clear(); return; }
        if (source == source_ && slot_ >= 0) {
            pjsua_vid_conf_port_info info{};
            if (pjsua_vid_conf_get_port_info(source, &info) == PJ_SUCCESS) {
                for (unsigned n = 0; n < info.listener_cnt; ++n)
                    if (info.listeners[n] == slot_) return;
            }
        }
        clear();
        auto *entry = new FramePort;
        entry->frames = std::make_shared<Frames>();
        entry->pool = pjsua_pool_create("qt-video", 2048, 2048);
        if (!entry->pool) { delete entry; check(PJ_ENOMEM, "video pool"); }
        entry->port.port_data.pdata = entry;
        entry->port.put_frame = FramePort::put;
        entry->port.on_destroy = FramePort::destroy;
        pjmedia_format format;
        pjmedia_format_init_video(&format, PJMEDIA_FORMAT_I420, width, height, captureRate, 1);
        pj_str_t name = pj_str(const_cast<char *>("SDL display"));
        pjmedia_port_info_init2(&entry->port.info, &name, PJMEDIA_SIG_CLASS_PORT_VID('S','D'),
                                PJMEDIA_DIR_DECODING, &format);
        port_ = entry;
        try {
            check(pjmedia_port_init_grp_lock(&entry->port, entry->pool, nullptr), "video lock");
            check(pjsua_vid_conf_add_port(entry->pool, &entry->port, nullptr, &slot_), "video display port");
            check(pjsua_vid_conf_connect(source, slot_, nullptr), "connect video display");
            source_ = source;
        } catch (...) { clear(); throw; }
    }
    QImage frame() {
        if (!port_) return {};
        QByteArray input;
        {
            auto &f = *port_->frames;
            QMutexLocker lock(&f.lock);
            if (f.sequence == shown_) return image_;
            shown_ = f.sequence;
            input = f.i420;
        }
        QImage next(width, height, QImage::Format_RGB32);
        if (SDL_ConvertPixels(width, height, SDL_PIXELFORMAT_IYUV, input.constData(), width,
                              SDL_PIXELFORMAT_ARGB8888, next.bits(), next.bytesPerLine()) == 0)
            image_ = std::move(next);
        return image_;
    }
};
}
struct Video::Impl {
    Sink local, remote;
    QVector<int> devices;
    QStringList names;
    int choice = 0, renderer = -1, call = -1, media = -1;
    bool codec = false, opened = false, sending = false, canSend = false;
    quint32 rx = 0;
    QElapsedTimer received;

    void transmit(bool enable) {
        if (call < 0 || enable == sending || (enable && !canSend)) return;
        pjsua_call_vid_strm_op_param op;
        pjsua_call_vid_strm_op_param_default(&op);
        op.med_idx = media;
        if (enable) {
            op.cap_dev = devices.at(choice);
            check(pjsua_call_set_vid_strm(call, PJSUA_CALL_VID_STRM_CHANGE_CAP_DEV, &op), "select call camera");
        }
        check(pjsua_call_set_vid_strm(call, enable ? PJSUA_CALL_VID_STRM_START_TRANSMIT :
                                      PJSUA_CALL_VID_STRM_STOP_TRANSMIT, &op), "switch outgoing video");
        sending = enable;
    }
    void stopPreview() {
        local.clear();
        if (opened) pjsua_vid_preview_stop(devices.at(choice));
        opened = false;
    }
};
Video::Video() : d(std::make_unique<Impl>()) {}
Video::~Video() { endCall(); }

void Video::configure(pj::AccountConfig &account, bool testPattern) {
    auto &ep = pj::Endpoint::instance();
    for (const auto &c : ep.videoCodecEnum2()) {
        unsigned priority = 0;
        if (c.codecId.find("H264/") == 0) priority = 255;
        else if (c.codecId.find("VP8/") == 0) priority = 245;
        else if (c.codecId.find("H263-1998/") == 0) priority = 235;
        ep.videoCodecSetPriority(c.codecId, priority);
        if (!priority) continue;
        auto param = ep.getVideoCodecParam(c.codecId);
        param.encFmt.width = width;
        param.encFmt.height = height;
        param.encFmt.fpsNum = 15;
        param.encFmt.fpsDenum = 1;
        param.encFmt.avgBps = 320000;
        param.encFmt.maxBps = 512000;
        param.encMtu = 1150;
        ep.setVideoCodecParam(c.codecId, param);
        d->codec = true;
    }
    int fallback = -1;
    for (const auto &dev : ep.vidDevManager().enumDev2()) {
        if (dev.driver == "Null") {
            if (dev.dir & PJMEDIA_DIR_RENDER) d->renderer = dev.id;
            if (dev.dir & PJMEDIA_DIR_CAPTURE) fallback = dev.id;
        }
        if (!(dev.dir & PJMEDIA_DIR_CAPTURE)) continue;
        if ((testPattern && dev.driver == "Colorbar") || (!testPattern && dev.driver != "Colorbar" && dev.driver != "Null")) {
            d->devices.push_back(dev.id);
            d->names.push_back(QString::fromLocal8Bit(dev.name.data(), dev.name.size()));
        }
    }
    for (int i = 0; i < d->names.size(); ++i) {
        if (!d->names[i].contains("virtual", Qt::CaseInsensitive)) { d->choice = i; break; }
    }
    account.videoConfig.defaultCaptureDevice = d->devices.isEmpty() ? fallback : d->devices.at(d->choice);
    account.videoConfig.defaultRenderDevice = d->renderer;
    account.videoConfig.autoTransmitOutgoing = false;
    account.videoConfig.autoShowIncoming = false;
    account.videoConfig.rateControlMethod = PJMEDIA_VID_STREAM_RC_SEND_THREAD;
    account.videoConfig.rateControlBandwidth = 1500000;
}
bool Video::available() const { return d->codec && d->renderer >= 0; }
bool Video::negotiated() const { return d->call >= 0; }
QStringList Video::cameras() const { return d->names; }
int Video::selected() const { return d->choice; }
bool Video::previewing() const { return d->opened; }
void Video::select(int index) {
    if (d->call >= 0 || index < 0 || index >= d->devices.size() || index == d->choice) return;
    bool reopen = d->opened;
    preview(false);
    d->choice = index;
    if (reopen) preview(true);
}
void Video::preview(bool enable) {
    if (!enable) {
        d->transmit(false);
        d->stopPreview();
        return;
    }
    if (d->opened) return;
    if (d->devices.isEmpty()) check(PJ_ENOTFOUND, "camera");
    int device = d->devices.at(d->choice);
    pjsua_vid_preview_param param;
    pjsua_vid_preview_param_default(&param);
    param.show = PJ_FALSE;
    param.rend_id = d->renderer;
    check(pjsua_vid_preview_start(device, &param), "start camera preview");
    d->opened = true;
    try {
        int slot = pjsua_vid_preview_get_vid_conf_port(device);
        if (slot < 0) check(PJ_ENOTFOUND, "camera frames");
        d->local.connect(slot, 15);
        d->transmit(true);
    } catch (...) { d->stopPreview(); throw; }
}
void Video::media(int call, int index, int decodeSlot, bool canSend) {
    if (call != d->call || index != d->media) {
        d->rx = 0;
        d->received.invalidate();
    }
    d->call = call;
    d->media = index;
    d->canSend = canSend;
    // A re-INVITE can replace the stream while retaining its media index.
    d->sending = canSend && pjsua_call_vid_stream_is_running(call, index, PJMEDIA_DIR_ENCODING);
    // The hidden PJMEDIA renderer also polls the decoder. Sample every bridge
    // tick so a later empty poll cannot overwrite a frame before Qt sees it.
    d->remote.connect(decodeSlot, 60);
    if (d->opened) d->transmit(true);
}
void Video::detachStream() {
    d->call = d->media = -1;
    d->canSend = d->sending = false;
    d->remote.clear();
    d->rx = 0;
    d->received.invalidate();
}
void Video::endCall() {
    detachStream();
    d->stopPreview();
}
QImage Video::localFrame() { return d->local.frame(); }
QImage Video::remoteFrame() {
    if (d->call < 0) return {};
    pjsua_stream_stat stats{};
    if (pjsua_call_get_stream_stat(d->call, d->media, &stats) != PJ_SUCCESS) return {};
    if (stats.rtcp.rx.pkt != d->rx) {
        d->rx = stats.rtcp.rx.pkt;
        d->received.restart();
    }
    if (!d->received.isValid() || d->received.elapsed() > 1800) return {};
    return d->remote.frame();
}
