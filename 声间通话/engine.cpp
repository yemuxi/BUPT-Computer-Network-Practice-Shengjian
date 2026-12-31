#include <pjsua2.hpp>
#include <winsock2.h>
#include <iphlpapi.h>
#include "engine.h"
#include "video.h"
#include <QHostAddress>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>
#include <optional>

using State = Engine::State;

static QString errorText(const pj::Error &e)
{
    return QString::fromStdString(e.reason) + QStringLiteral(" (%1)").arg(e.status);
}

// Accept numeric LAN destinations only. Never pass unvalidated input to the SIP URI parser.
static QString destination(QString input)
{
    static const QRegularExpression pattern(
        R"(^(?:sip:)?(?:([A-Za-z0-9_.+~-]+)@)?(\d{1,3}(?:\.\d{1,3}){3})(?::(\d{1,5}))?$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = pattern.match(input.trimmed());
    if (!match.hasMatch()) return {};
    QHostAddress host(match.captured(2));
    if (host.protocol() != QAbstractSocket::IPv4Protocol || host.toString() != match.captured(2)
        || host.toIPv4Address() == 0 || host.isMulticast() || host == QHostAddress::Broadcast)
        return {};
    const int port = match.captured(3).isEmpty() ? 5060 : match.captured(3).toInt();
    if (port < 1 || port > 65535) return {};
    QString user = match.captured(1);
    return "sip:" + (user.isEmpty() ? QString() : user + "@") + host.toString() + ":" + QString::number(port);
}

static bool isExtension(const QString &number)
{
    static const QRegularExpression digits("^[0-9]+$");
    return digits.match(number).hasMatch();
}

static QString serverAddress(const QString &input)
{
    const QString value = input.trimmed();
    static const QRegularExpression hostname(
        R"(^([A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*)(?::([0-9]{1,5}))?$)");
    const auto match = hostname.match(value);
    if (!match.hasMatch()) return {};
    const auto host = match.captured(1);
    static const QRegularExpression numeric("^[0-9.]+$");
    if (numeric.match(host).hasMatch()) return destination(value).mid(4);
    const int port = match.captured(2).isEmpty() ? 5060 : match.captured(2).toInt();
    if (host.size() > 253 || port < 1 || port > 65535) return {};
    return host.toLower() + ":" + QString::number(port);
}

QStringList Engine::interfaces()
{
    QStringList preferred, wifi, ethernet, other;
    DWORD routeIndex = 0;
    // Local routing-table lookup only. Prefer the interface Windows would route off-link traffic over.
    const bool haveRoute = GetBestInterface(htonl(0xc0000201u), &routeIndex) == NO_ERROR;
    for (const auto &nic : QNetworkInterface::allInterfaces()) {
        if (!nic.flags().testFlag(QNetworkInterface::IsUp) ||
            !nic.flags().testFlag(QNetworkInterface::IsRunning) ||
            nic.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;
        for (const auto &entry : nic.addressEntries()) {
            const auto ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLoopback()) continue;
            if (haveRoute && DWORD(nic.index()) == routeIndex &&
                (nic.type() == QNetworkInterface::Wifi || nic.type() == QNetworkInterface::Ethernet))
                preferred << ip.toString();
            else if (nic.type() == QNetworkInterface::Wifi)
                wifi << ip.toString();
            else if (nic.type() == QNetworkInterface::Ethernet)
                ethernet << ip.toString();
            else
                other << ip.toString();
        }
    }
    auto lan = preferred + wifi + ethernet + other;
    lan.removeDuplicates();
    return lan;
}

// PJSIP builds the dialog target from Contact before the call callback runs.
// A LAN FreeSWITCH profile may advertise its public NAT address even on LAN calls.
class SipEndpoint final : public pj::Endpoint {
    pjsip_module contactModule_{};
    QString registrarPeer_;

    static pj_bool_t checkContact(pjsip_rx_data *data) {
        const auto &info = data->msg_info;
        if (!info.cseq || info.cseq->method.id != PJSIP_INVITE_METHOD || info.record_route)
            return PJ_FALSE;
        const bool response = info.msg->type == PJSIP_RESPONSE_MSG;
        if (response && (info.msg->line.status.code < 180 || info.msg->line.status.code >= 300))
            return PJ_FALSE;
        const auto &endpoint = static_cast<SipEndpoint &>(pj::Endpoint::instance());
        const auto &packet = data->pkt_info;
        const QString ip = QString::fromLatin1(packet.src_name);
        if (endpoint.registrarPeer_ != ip + ":" + QString::number(packet.src_port))
            return PJ_FALSE;

        const QHostAddress source(ip);
        if (!source.isPrivateUse() && !source.isLoopback()) return PJ_FALSE;
        auto name = pj_str(const_cast<char *>(response ? "Server" : "User-Agent"));
        auto *agent = static_cast<pjsip_generic_string_hdr *>(
            pjsip_msg_find_hdr_by_name(info.msg, &name, nullptr));
        if (!agent || pj_strnicmp2(&agent->hvalue, "FreeSWITCH", 10) != 0) return PJ_FALSE;

        auto *contact = static_cast<pjsip_contact_hdr *>(
            pjsip_msg_find_hdr(info.msg, PJSIP_H_CONTACT, nullptr));
        if (!contact || !contact->uri || !PJSIP_URI_SCHEME_IS_SIP(contact->uri)) return PJ_FALSE;
        auto *uri = static_cast<pjsip_sip_uri *>(pjsip_uri_get_uri(contact->uri));
        if (uri->transport_param.slen && pj_stricmp2(&uri->transport_param, "udp") != 0)
            return PJ_FALSE;
        const QHostAddress advertised(QString::fromLatin1(uri->host.ptr, uri->host.slen));
        if (advertised.protocol() != QAbstractSocket::IPv4Protocol || advertised == source ||
            advertised.isPrivateUse() || advertised.isMulticast()) return PJ_FALSE;

        // Keep the SIP user and URI parameters. Use only the registered switch's
        // verified UDP endpoint for ACK, BYE and other in-dialog requests.
        pj_strdup2(data->tp_info.pool, &uri->host, packet.src_name);
        uri->port = packet.src_port;
        return PJ_FALSE;
    }
public:
    void installContactHandler() {
        contactModule_.id = -1;
        contactModule_.name = pj_str(const_cast<char *>("mod-shengjian-contact"));
        contactModule_.priority = PJSIP_MOD_PRIORITY_TSX_LAYER - 1;
        contactModule_.on_rx_request = checkContact;
        contactModule_.on_rx_response = checkContact;
        const auto status = pjsip_endpt_register_module(pjsua_get_pjsip_endpt(), &contactModule_);
        if (status != PJ_SUCCESS)
            throw pj::Error(status, "register contact handler", utilStrError(status), "", 0);
    }
    void setRegistrarPeer(const QString &address) { registrarPeer_ = address; }
};

struct Engine::Backend {
    struct Account final : pj::Account {
        Backend &b;
        explicit Account(Backend &backend) : b(backend) {}
        void onIncomingCall(pj::OnIncomingCallParam &p) override { b.incoming(*this, p.callId); }
        void onRegState(pj::OnRegStateParam &p) override {
            if (!b.stopping && b.extension.get() == this) b.registrationResult(p);
        }
    };
    struct Call final : pj::Call, std::enable_shared_from_this<Call> {
        Backend &b;
        Call(Backend &backend, Account &owner, int id) : pj::Call(owner, id), b(backend) {}
        void onStreamPreCreate(pj::OnStreamPreCreateParam &p) override {
            auto &stream = p.streamInfo;
            if (stream.type == PJMEDIA_TYPE_AUDIO) {
                stream.jbInit = 0;
                stream.jbMinPre = 10;
                stream.jbMaxPre = 40;
                stream.jbMax = 100;
            } else if (stream.type == PJMEDIA_TYPE_VIDEO) {
                stream.jbMax = 250;
            }
        }
        void onCallState(pj::OnCallStateParam &) override {
            auto hold = shared_from_this();
            if (b.current.get() != this || b.stopping) return;
            try { b.onState(getInfo()); }
            catch (const pj::Error &e) { b.ui.show(b.ui.state_, errorText(e)); }
        }
        void onCallMediaState(pj::OnCallMediaStateParam &) override {
            auto hold = shared_from_this();
            if (b.current.get() != this || b.stopping) return;
            try {
                const auto info = getInfo();
                bool activeVideo = false;
                for (const auto &media : info.media) {
                    if (media.type == PJMEDIA_TYPE_VIDEO && media.status == PJSUA_CALL_MEDIA_ACTIVE) {
                        activeVideo = true;
                        try {
                            int slot = (media.dir & PJMEDIA_DIR_DECODING) ? getDecodingVideoMedia(media.index).getPortId() : -1;
                            b.video.media(getId(), media.index, slot, media.dir & PJMEDIA_DIR_ENCODING);
                            b.ui.videoNotice_.clear();
                            emit b.ui.changed();
                        } catch (const pj::Error &e) {
                            b.ui.videoNotice_ = "视频未就绪：" + errorText(e);
                            emit b.ui.changed();
                        }
                    }
                    if (media.type != PJMEDIA_TYPE_AUDIO || media.status != PJSUA_CALL_MEDIA_ACTIVE) continue;
                    auto stream = getAudioMedia(media.index);
                    auto &devices = b.ep.audDevManager();
                    stream.startTransmit(devices.getPlaybackDevMedia());
                    if (!b.ui.muted_) devices.getCaptureDevMedia().startTransmit(stream);
                }
                if (!activeVideo && b.video.negotiated()) {
                    b.video.detachStream();
                    emit b.ui.changed();
                }
            } catch (const pj::Error &e) { b.finish("音频设备连接失败：" + errorText(e)); }
        }
    };
    Engine &ui;
    SipEndpoint ep;
    Video video;
    std::unique_ptr<Account> account;
    std::unique_ptr<Account> extension;
    std::optional<pj::AccountConfig> localConfig;
    QString server, number;
    std::shared_ptr<Call> current;
    QTimer pump, deadline;
    QString ending;
    bool silentTest = false, stopping = false, created = false;

    explicit Backend(Engine &engine) : ui(engine) {
        QObject::connect(&pump, &QTimer::timeout, &ui, [this] { ep.libHandleEvents(0); });
        pump.setTimerType(Qt::PreciseTimer);
        deadline.setSingleShot(true);
        QObject::connect(&deadline, &QTimer::timeout, &ui, [this] {
            if (ui.state_ == State::Incoming || ui.state_ == State::Calling || ui.state_ == State::Ringing)
                finish("等待接听超时");
        });
    }
    ~Backend() {
        stopping = true;
        pump.stop();
        deadline.stop();
        video.endCall();
        current.reset();
        extension.reset();
        if (account) {
            try { account->shutdown(); } catch (const pj::Error &) {}
            account.reset();
        }
        if (created) {
            try { ep.libDestroy(); } catch (const pj::Error &) {}
        }
    }
    void open(const QString &ip, quint16 port, bool silent, bool testPattern) {
        silentTest = silent;
        ep.libCreate();
        created = true;
        pj::EpConfig cfg;
        cfg.uaConfig.threadCnt = 0;
        cfg.uaConfig.mainThreadOnly = true;
        cfg.uaConfig.maxCalls = 2; // A second incoming call can receive an explicit Busy response.
        cfg.uaConfig.userAgent = "Shengjian/1.0";
        // RTP must keep draining while the UI opens a camera or paints a frame.
        cfg.medConfig.hasIoqueue = true;
        cfg.medConfig.threadCnt = 1;
        cfg.medConfig.confThreads = 1;
        cfg.medConfig.audioFramePtime = 10;
        cfg.medConfig.sndRecLatency = 40;
        cfg.medConfig.sndPlayLatency = 60;
        cfg.medConfig.noVad = true;
        cfg.medConfig.sndAutoCloseTime = 1;
        cfg.logConfig.consoleLevel = 1;
        ep.libInit(cfg);
        ep.installContactHandler();
        pj::TransportConfig udp;
        udp.port = port;
        udp.boundAddress = udp.publicAddress = ip.toStdString();
        pj::TransportId transport;
        try { transport = ep.transportCreate(PJSIP_TRANSPORT_UDP, udp); }
        catch (const pj::Error &e) {
            if (e.status != PJ_STATUS_FROM_OS(10048) || !port) throw;
            udp.port = 0;
            transport = ep.transportCreate(PJSIP_TRANSPORT_UDP, udp);
        }
        const auto address = ep.transportGetInfo(transport).localName;
        ep.libStart();
        if (silentTest) ep.audDevManager().setNullDev();
        // AccountConfig reads the running endpoint's SIP session-timer defaults.
        auto &config = localConfig.emplace();
        video.configure(config, testPattern);
        config.idUri = "sip:voice@" + address;
        config.sipConfig.transportId = transport;
        config.mediaConfig.transportConfig.boundAddress = ip.toStdString();
        config.mediaConfig.transportConfig.publicAddress = ip.toStdString();
        config.mediaConfig.transportConfig.port = 40000;
        config.mediaConfig.transportConfig.portRange = 200;
        config.mediaConfig.transportConfig.randomizePort = true;
        account = std::make_unique<Account>(*this);
        account->create(config, true);
        ui.local_ = QString::fromStdString(address);
        pump.start(10);
    }
    bool audioReady() {
        if (silentTest) return true;
        try {
            auto &devices = ep.audDevManager();
            devices.refreshDevs();
            const auto list = devices.enumDev2();
            bool mic = false, speaker = false;
            for (const auto &d : list) {
                mic |= d.inputCount > 0;
                speaker |= d.outputCount > 0;
            }
            if (!mic || !speaker) {
                ui.show(ui.state_, !mic ? "未找到麦克风，请连接设备并检查 Windows 麦克风权限。" :
                                         "未找到扬声器或耳机，请连接播放设备后重试。");
                return false;
            }
            if (!devices.sndIsActive()) devices.setSndDevMode(0);
            return true;
        } catch (const pj::Error &e) {
            ui.show(ui.state_, "无法打开音频设备。请检查默认麦克风、扬声器及权限：" + errorText(e));
            return false;
        }
    }
    void registrationResult(const pj::OnRegStateParam &p) {
        if (p.code >= 100 && p.code < 200 && p.status == PJ_SUCCESS) return;
        ep.setRegistrarPeer({});
        if (p.status == PJ_SUCCESS && p.code >= 200 && p.code < 300) {
            if (p.expiration) {
                ep.setRegistrarPeer(QString::fromStdString(p.rdata.srcAddress));
                ui.setRegistrationState(Registration::Registered, "已注册 · " + number + " @ " + server);
            } else
                ui.setRegistrationState(Registration::Unregistered, "分机已注销");
            return;
        }
        QString reason = QString::fromStdString(p.reason);
        if (p.code == 401 || p.code == 403 || p.code == 407)
            reason = "认证失败，请核对分机号和密码";
        else if (p.code == 408)
            reason = "服务器无响应，请核对地址、端口和网络";
        const QString operation = ui.registration_ == Registration::Unregistering ? "注销失败" : "注册失败";
        ui.setRegistrationState(Registration::Failed, QString("%1 · %2 %3").arg(operation).arg(
            p.code ? int(p.code) : int(p.status)).arg(reason));
    }
    void incoming(Account &owner, int id) {
        if (current || stopping) {
            pj::Call busy(owner, id);
            pj::CallOpParam reply;
            reply.statusCode = PJSIP_SC_BUSY_HERE;
            try { busy.answer(reply); } catch (const pj::Error &) {}
            return;
        }
        auto call = std::make_shared<Call>(*this, owner, id);
        current = call;
        ending.clear();
        ui.muted_ = false;
        try {
            ui.peer_ = QString::fromStdString(call->getInfo().remoteUri);
            ui.show(State::Incoming, "对方正在呼叫你");
            deadline.start(35000);
            pj::CallOpParam reply;
            reply.statusCode = PJSIP_SC_RINGING;
            call->answer(reply);
        } catch (const pj::Error &e) { finish("来电处理失败：" + errorText(e)); }
    }
    void onState(const pj::CallInfo &info) {
        if (info.state == PJSIP_INV_STATE_DISCONNECTED) {
            video.endCall();
            ui.videoNotice_.clear();
            deadline.stop();
            QString reason = ending;
            if (reason.isEmpty()) {
                switch (info.lastStatusCode) {
                case PJSIP_SC_BUSY_HERE: reason = "对方忙线或已拒接"; break;
                case PJSIP_SC_DECLINE: reason = "对方已拒接"; break;
                case PJSIP_SC_REQUEST_TERMINATED: reason = "此次呼叫已取消"; break;
                case PJSIP_SC_REQUEST_TIMEOUT:
                    reason = ui.state_ == State::Connecting
                        ? "接听后未收到 SIP 确认（ACK），请检查双方和服务器的地址。"
                        : "对方无响应，请核对地址和网络";
                    break;
                case PJSIP_SC_OK: reason = "对方或服务器结束了通话"; break;
                default: reason = QString("呼叫结束 · %1 %2").arg(int(info.lastStatusCode))
                                      .arg(QString::fromStdString(info.lastReason));
                }
            }
            ending.clear();
            current.reset();
            ui.peer_.clear();
            ui.muted_ = false;
            ui.show(State::Idle, reason);
            return;
        }
        if (ui.state_ == State::Ending) return;
        switch (info.state) {
        case PJSIP_INV_STATE_EARLY:
            if (info.role == PJSIP_ROLE_UAC && info.lastStatusCode == PJSIP_SC_RINGING)
                ui.show(State::Ringing, "对方设备正在响铃");
            break;
        case PJSIP_INV_STATE_CONNECTING:
            deadline.stop();
            ui.show(State::Connecting, "正在等待通话确认");
            break;
        case PJSIP_INV_STATE_CONFIRMED:
            deadline.stop();
            ui.show(State::Connected, "双向语音已连接");
            break;
        default: break;
        }
    }
    void finish(const QString &note, pjsip_status_code code = PJSIP_SC_NULL) {
        auto call = current;
        if (!call) return;
        ending = note;
        deadline.stop();
        ui.show(State::Ending, note);
        try {
            pj::CallOpParam param;
            param.statusCode = code;
            call->hangup(param);
        } catch (const pj::Error &e) {
            if (current == call) {
                current.reset();
                ui.peer_.clear();
                ui.muted_ = false;
                ui.show(State::Idle, note + " · " + errorText(e));
            }
        }
    }
};

Engine::Engine(QObject *parent) : QObject(parent) {}
Engine::~Engine() { backend_.reset(); }
void Engine::setRegistrationState(Registration state, const QString &message) {
    registration_ = state;
    registrationText_ = message;
    emit changed();
}
void Engine::show(State state, const QString &message) {
    state_ = state;
    status_ = message;
    emit changed();
}
void Engine::start(const QString &ip, quint16 port, bool silentTest, bool testPattern) {
    if (backend_ && backend_->current) return;
    const auto camera = backend_ ? cameras().value(backend_->video.selected()) : QString();
    const bool preview = cameraOn();
    backend_.reset();
    registration_ = Registration::Unregistered;
    registrationText_ = "分机未注册";
    local_.clear();
    videoNotice_.clear();
    try {
        backend_ = std::make_unique<Backend>(*this);
        backend_->open(ip, port, silentTest, testPattern);
        const auto index = cameras().indexOf(camera);
        if (index >= 0) {
            try {
                backend_->video.select(index);
                if (preview) backend_->video.preview(true);
            } catch (const pj::Error &e) { videoNotice_ = "无法恢复摄像头：" + errorText(e); }
        }
        if (port && local_.section(':', -1).toUShort() != port)
            show(State::Idle, QString("本机端口 %1 已占用，临时使用 %2。").arg(port).arg(local_.section(':', -1)));
        else
            show(State::Idle, "");
    } catch (const pj::Error &e) {
        backend_.reset();
        show(State::Offline, "无法监听本机地址，请检查网络或更换网卡：" + errorText(e));
    }
}
void Engine::registerExtension(const QString &address, const QString &extension, const QString &password) {
    if (state_ != State::Idle || (registration_ != Registration::Unregistered &&
                                  registration_ != Registration::Failed)) return;
    const QString server = serverAddress(address);
    const QString number = extension.trimmed();
    if (server.isEmpty() || !isExtension(number) || password.isEmpty()) {
        setRegistrationState(Registration::Failed, "请填写服务器 IP 或主机名（可带端口）、数字分机号和密码");
        return;
    }
    auto &b = *backend_;
    b.ep.setRegistrarPeer({});
    b.extension.reset();
    auto config = *b.localConfig;
    config.idUri = ("sip:" + number + "@" + server).toStdString();
    config.regConfig.registrarUri = ("sip:" + server).toStdString();
    config.regConfig.registerOnAdd = false;
    config.regConfig.retryIntervalSec = 0;
    config.sipConfig.authCreds.emplace_back("digest", "*", number.toStdString(), 0, password.toStdString());
    b.number = number;
    b.server = server;
    try {
        b.extension = std::make_unique<Backend::Account>(b);
        b.extension->create(config, false);
        setRegistrationState(Registration::Registering, "正在注册分机 " + number);
        b.extension->setRegistration(true);
    } catch (const pj::Error &e) {
        b.extension.reset();
        setRegistrationState(Registration::Failed, "注册失败 · " + errorText(e));
    }
}

void Engine::unregisterExtension() {
    if (state_ != State::Idle || registration_ != Registration::Registered) return;
    setRegistrationState(Registration::Unregistering, "正在注销分机");
    try {
        backend_->extension->setRegistration(false);
    } catch (const pj::Error &e) {
        setRegistrationState(Registration::Failed, "注销失败 · " + errorText(e));
    }
}

void Engine::dial(const QString &address) {
    if (state_ != State::Idle) return;
    const QString input = address.trimmed();
    const bool byNumber = isExtension(input);
    if (byNumber && registration_ != Registration::Registered) {
        show(State::Idle, "请先注册 FreeSWITCH 分机，再拨分机号。");
        return;
    }
    const auto uri = byNumber ? "sip:" + input + "@" + backend_->server : destination(input);
    if (uri.isEmpty()) {
        show(State::Idle, "地址格式有误，请输入 IPv4 地址或 IP:端口，端口范围为 1–65535。");
        return;
    }
    const QString target = byNumber ? input : uri.mid(4).section('@', -1);
    if (byNumber && input == backend_->number) { show(State::Idle, "这是本机分机号，请输入对方的号码。"); return; }
    if (!byNumber && target == local_) { show(State::Idle, "这是本机地址，请输入对方的通话地址。"); return; }
    if (!backend_->audioReady()) return;
    auto &owner = byNumber ? *backend_->extension : *backend_->account;
    auto call = std::make_shared<Backend::Call>(*backend_, owner, PJSUA_INVALID_ID);
    backend_->current = call;
    backend_->ending.clear();
    peer_ = target;
    muted_ = false;
    show(State::Calling, "正在联系对方设备");
    backend_->deadline.start(35000);
    try {
        pj::CallOpParam param(true);
        // The streaming synchronizer can hold voice behind a stalled video stream.
        param.opt.flag |= PJSUA_CALL_NO_MEDIA_SYNC;
        param.opt.textCount = 0;
        param.opt.audioCount = 1;
        param.opt.videoCount = backend_->video.available() ? 1 : 0;
        call->makeCall(uri.toStdString(), param);
    } catch (const pj::Error &e) {
        backend_->deadline.stop();
        backend_->current.reset();
        peer_.clear();
        show(State::Idle, "拨号失败：" + errorText(e));
    }
}
void Engine::answer() {
    if (state_ != State::Incoming) return;
    // Once the user accepts, only SIP's transaction timers govern the handshake.
    backend_->deadline.stop();
    if (!backend_->audioReady()) { backend_->finish(status_, PJSIP_SC_TEMPORARILY_UNAVAILABLE); return; }
    auto call = backend_->current;
    try {
        pj::CallOpParam param(true);
        param.opt.flag |= PJSUA_CALL_NO_MEDIA_SYNC;
        param.opt.textCount = 0;
        param.opt.audioCount = 1;
        param.opt.videoCount = backend_->video.available() && call->getInfo().remVideoCount ? 1 : 0;
        param.statusCode = PJSIP_SC_OK;
        call->answer(param);
    } catch (const pj::Error &e) { backend_->finish("接听失败：" + errorText(e)); }
}
void Engine::end() {
    if (!backend_ || !backend_->current || state_ == State::Ending) return;
    if (state_ == State::Incoming) backend_->finish("已拒接来电", PJSIP_SC_DECLINE);
    else if (state_ == State::Connected || state_ == State::Connecting) backend_->finish("通话已结束");
    else backend_->finish("已取消呼叫");
}
void Engine::toggleMute() {
    if (state_ != State::Connected) return;
    try {
        auto stream = backend_->current->getAudioMedia(-1);
        auto &capture = backend_->ep.audDevManager().getCaptureDevMedia();
        if (muted_) capture.startTransmit(stream);
        else capture.stopTransmit(stream);
        muted_ = !muted_;
        show(state_, muted_ ? "麦克风已静音，仍可听到对方" : "双向语音已连接");
    } catch (const pj::Error &e) { show(state_, "切换麦克风失败：" + errorText(e)); }
}

bool Engine::cameraOn() const { return backend_ && backend_->video.previewing(); }
bool Engine::negotiatedVideo() const { return backend_ && backend_->video.negotiated(); }
QString Engine::videoNotice() const {
    if (!videoNotice_.isEmpty()) return videoNotice_;
    if (state_ == State::Connected && !negotiatedVideo())
        return "本次只协商到语音。请核对双方和服务器的视频编码设置。";
    return cameraOn() ? cameras().value(backend_->video.selected()) : QString();
}
QStringList Engine::cameras() const { return backend_ ? backend_->video.cameras() : QStringList{}; }
QImage Engine::localFrame() { return backend_ ? backend_->video.localFrame() : QImage{}; }
QImage Engine::remoteFrame() { return backend_ ? backend_->video.remoteFrame() : QImage{}; }
void Engine::toggleCamera() {
    if (!backend_) return;
    videoNotice_.clear();
    if (cameras().isEmpty()) videoNotice_ = "未找到可用摄像头，请检查连接和 Windows 摄像头权限。";
    else {
        try { backend_->video.preview(!cameraOn()); }
        catch (const pj::Error &e) { videoNotice_ = "摄像头操作失败：" + errorText(e); }
    }
    emit changed();
}
void Engine::chooseCamera(int index) {
    if (!backend_ || state_ != State::Idle) return;
    videoNotice_.clear();
    try { backend_->video.select(index); }
    catch (const pj::Error &e) { videoNotice_ = "切换摄像头失败：" + errorText(e); }
    emit changed();
}

