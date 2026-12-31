#include "window.h"
#include "videoview.h"
#include <QApplication>
#include <QClipboard>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QNetworkInterface>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QTimer>
#include <QUdpSocket>
#include <QVBoxLayout>
#include <cmath>

namespace {
QLabel *label(const QString &text, const char *name) {
    auto *w = new QLabel(text);
    w->setObjectName(name);
    w->setTextFormat(Qt::PlainText);
    return w;
}
QPushButton *button(const QString &text, const char *name) {
    auto *w = new QPushButton(text);
    w->setObjectName(name);
    w->setCursor(Qt::PointingHandCursor);
    return w;
}
class Wave final : public QWidget {
    bool compact_;
public:
    explicit Wave(bool compact = false) : compact_(compact) {
        if (compact) setFixedSize(40, 40);
        else setMinimumHeight(112);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (compact_) {
            p.setBrush(QColor("#19394a"));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(rect(), 12, 12);
        }
        const QPointF center(compact_ ? width()/2.0 : width()*0.5, height()/2.0);
        p.translate(center);
        if (!compact_) {
            for (int i = 0; i < 4; ++i) {
                p.setPen(QPen(QColor(125, 220, 205, 53-i*10), 1));
                p.setBrush(i == 0 ? QBrush(QColor("#234957")) : Qt::NoBrush);
                p.drawEllipse(QPointF(), 32+i*16, 32+i*16);
            }
        }
        const int bars[] = {8, 18, 29, 15, 23, 10};
        const double scale = compact_ ? .63 : 1.0;
        p.scale(scale, scale);
        p.setPen(QPen(QColor("#9cf0d6"), 3.4, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 6; ++i) {
            const double x = (i-2.5)*5.6;
            p.drawLine(QPointF(x, -bars[i]/2.0), QPointF(x, bars[i]/2.0));
        }
    }
};
const char *windowStyle = R"(
QWidget {color:#193346; font-family:'Microsoft YaHei UI','Segoe UI'; font-size:14px;}
QWidget#shell {background:#f1f5f6;}
QLabel#brand {font-size:24px;font-weight:700;} QLabel#subtitle {color:#536974;}
QLabel#badge {color:#185d50;background:#daeee8;border-radius:14px;padding:6px 14px;font-weight:600;}
QWidget#localCard {background:#193747;border-radius:20px;}
QLabel#localTitle {color:#b5d6d8;font-size:14px;}
QLabel#localAddress {color:white;font-family:'Cascadia Mono',Consolas;font-size:19px;font-weight:600;}
QPushButton {border:0;border-radius:9px;padding:10px 16px;font-weight:600;}
QPushButton:focus,QLineEdit:focus {border:2px solid #168477;}
QPushButton#copy {background:#315362;color:#f5fffd;} QPushButton#copy:hover {background:#406774;}
QPushButton#network,QPushButton#portSettings,QPushButton#accountSettings {background:transparent;color:#b2e6dd;}
QPushButton#network:hover,QPushButton#portSettings:hover,QPushButton#accountSettings:hover {background:#294b59;}
QPushButton#portSettings {padding:5px 9px;}
QPushButton#portSettings:disabled {color:#839da8;}
QPushButton#applyPort {background:#a9e9d7;color:#143e3a;}
QPushButton#camera {background:#a9e9d7;color:#143e3a;} QPushButton#camera:hover {background:#caf4e8;}
QPushButton#devices {background:#315362;color:#f5fffd;} QPushButton#devices:hover {background:#406774;}
QPushButton#devices:disabled,QPushButton#camera:disabled {background:#294551;color:#a9bfc4;}
QStackedWidget#pages {background:white;border:1px solid #d9e3e4;border-radius:20px;}
QLabel#title {font-size:27px;font-weight:700;} QLabel#phase {font-size:23px;font-weight:700;}
QLabel#caption,QLabel#feedback,QLabel#callFeedback {color:#49646e;}
QLabel#peer {font-family:'Cascadia Mono',Consolas;font-size:18px;color:#1e4959;}
QLabel#clock {font-family:'Cascadia Mono',Consolas;font-size:30px;color:#17675a;}
QLineEdit {background:#f6f9f9;color:#172f3f;border:1px solid #c5d3d7;border-radius:9px;padding:10px 12px;selection-background-color:#236d67;}
QPushButton#dial,QPushButton#accept {background:#17695f;color:white;}
QPushButton#dial:hover,QPushButton#accept:hover {background:#10584f;}
QPushButton#end {background:#ab3c43;color:white;} QPushButton#end:hover {background:#902e35;}
QPushButton#mute {background:#e3efee;color:#195d56;}
QPushButton:disabled {background:#e2e9ea;color:#7b8990;}
QMenu {background:white;border:1px solid #cad9da;} QMenu::item {padding:8px 14px;} QMenu::item:selected {background:#d9efe9;}
)";
}

quint16 Window::defaultPort() {
    const auto saved = QSettings().value("sip/localPort").toUInt();
    return saved > 0 && saved <= 65535 ? quint16(saved) : 5060;
}

Window::Window(QString bind, quint16 port, bool silentTest, bool testPattern)
    : port_(port), silentTest_(silentTest), testPattern_(testPattern) {
    setObjectName("shell");
    setWindowTitle("声间 · 局域网音视频通话");
    setMinimumSize(800, 560);
    resize(960, 620);
    setStyleSheet(QString::fromUtf8(windowStyle));
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(28, 22, 28, 26);
    outer->setSpacing(20);
    auto *header = new QHBoxLayout;
    auto *mark = new Wave(true);
    header->addWidget(mark);
    header->addSpacing(4);
    header->addWidget(label("声间", "brand"));
    header->addSpacing(6);
    header->addWidget(label("局域网音视频通话", "subtitle"));
    header->addStretch();
    badge_ = label("", "badge");
    header->addWidget(badge_);
    outer->addLayout(header);
    auto *row = new QHBoxLayout;
    row->setSpacing(16);
    outer->addLayout(row, 1);

    auto *local = new QWidget;
    local->setObjectName("localCard");
    local->setAttribute(Qt::WA_StyledBackground);
    auto *left = new QVBoxLayout(local);
    left->setContentsMargins(22, 18, 22, 18);
    previewPages_ = new QStackedWidget;
    previewPages_->addWidget(new Wave);
    preview_ = new VideoView;
    previewPages_->addWidget(preview_);
    left->addWidget(previewPages_, 1);
    camera_ = button("开启摄像头", "camera");
    devices_ = button("选择摄像头", "devices");
    auto *cameraRow = new QHBoxLayout;
    cameraRow->addWidget(camera_);
    cameraRow->addWidget(devices_);
    left->addLayout(cameraRow);
    videoStatus_ = label("", "localTitle");
    videoStatus_->setWordWrap(true);
    left->addWidget(videoStatus_);
    auto *addressRow = new QHBoxLayout;
    addressRow->addWidget(label("本机通话地址", "localTitle"));
    addressRow->addStretch();
    portSettings_ = button("修改端口", "portSettings");
    portSettings_->setCheckable(true);
    addressRow->addWidget(portSettings_);
    left->addLayout(addressRow);
    address_ = label("", "localAddress");
    address_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    left->addWidget(address_);
    auto *portEditor = new QWidget;
    auto *portRow = new QHBoxLayout(portEditor);
    portRow->setContentsMargins(0, 0, 0, 0);
    portInput_ = new QLineEdit;
    portInput_->setObjectName("localPort");
    portInput_->setAccessibleName("本机 SIP 默认端口");
    portInput_->setPlaceholderText("1–65535");
    portInput_->setInputMethodHints(Qt::ImhDigitsOnly);
    auto *apply = button("保存并应用", "applyPort");
    portRow->addWidget(portInput_, 1);
    portRow->addWidget(apply);
    left->addWidget(portEditor);
    portEditor->hide();
    connect(portSettings_, &QPushButton::toggled, this, [this, portEditor](bool open) {
        portEditor->setVisible(open);
        portSettings_->setText(open ? "取消" : "修改端口");
        if (open) {
            portInput_->setText(port_ ? QString::number(port_) : engine_.local().section(':', -1));
            portInput_->setFocus();
            portInput_->selectAll();
        }
    });
    connect(apply, &QPushButton::clicked, this, &Window::applyPort);
    connect(portInput_, &QLineEdit::returnPressed, apply, &QPushButton::click);
    left->addSpacing(12);
    auto *localControls = new QHBoxLayout;
    copy_ = button("复制地址", "copy");
    network_ = button("选择网卡", "network");
    localControls->addWidget(copy_);
    localControls->addWidget(network_);
    left->addLayout(localControls);
    registrationStatus_ = label("", "localTitle");
    registrationStatus_->setWordWrap(true);
    left->addWidget(registrationStatus_);
    accountSettings_ = button("分机账号设置", "accountSettings");
    accountSettings_->setCheckable(true);
    left->addWidget(accountSettings_);
    row->addWidget(local, 4);

    pages_ = new QStackedWidget;
    pages_->setObjectName("pages");
    row->addWidget(pages_, 6);
    auto *home = new QWidget;
    auto *form = new QVBoxLayout(home);
    form->setContentsMargins(27, 25, 27, 22);
    form->setSpacing(9);
    form->addWidget(label("发起通话", "title"));
    form->addWidget(label("输入对方的局域网地址，或拨打已注册服务器上的分机。", "caption"));
    accountForm_ = new QWidget;
    auto *accountFields = new QFormLayout(accountForm_);
    accountFields->setContentsMargins(0, 8, 0, 4);
    server_ = new QLineEdit;
    server_->setObjectName("server");
    server_->setPlaceholderText("服务器 IP 或主机名，默认端口 5060");
    extension_ = new QLineEdit;
    extension_->setObjectName("extension");
    extension_->setPlaceholderText("例如 1001");
    password_ = new QLineEdit;
    password_->setObjectName("password");
    password_->setEchoMode(QLineEdit::Password);
    accountFields->addRow("服务器地址", server_);
    accountFields->addRow("本机分机号", extension_);
    accountFields->addRow("分机密码", password_);
    registrationAction_ = button("注册分机", "registerAccount");
    accountFields->addRow(registrationAction_);
    form->addWidget(accountForm_);
    accountForm_->hide();
    form->addStretch();
    form->addWidget(label("对方地址或分机号", "fieldLabel"));
    destination_ = new QLineEdit;
    destination_->setObjectName("destination");
    destination_->setAccessibleName("对方地址或分机号");
    destination_->setClearButtonEnabled(true);
    destination_->setPlaceholderText("例如 1002 或 192.168.1.23:5060");
    form->addWidget(destination_);
    dial_ = button("呼叫", "dial");
    form->addWidget(dial_);
    feedback_ = label("", "feedback");
    feedback_->setWordWrap(true);
    feedback_->setMinimumHeight(42);
    form->addWidget(feedback_);
    pages_->addWidget(home);

    auto *active = new QWidget;
    auto *conversation = new QVBoxLayout(active);
    conversation->setContentsMargins(27, 25, 27, 24);
    phase_ = label("", "phase");
    contact_ = label("", "peer");
    contact_->setWordWrap(true);
    clock_ = label("", "clock");
    callFeedback_ = label("", "callFeedback");
    callFeedback_->setWordWrap(true);
    conversation->addWidget(phase_);
    conversation->addWidget(contact_);
    stage_ = new VideoView;
    conversation->addWidget(stage_, 1);
    conversation->addWidget(clock_);
    conversation->addWidget(callFeedback_);
    auto *controls = new QHBoxLayout;
    accept_ = button("接听", "accept");
    mute_ = button("静音", "mute");
    end_ = button("挂断", "end");
    for (auto *w : {accept_, mute_, end_}) controls->addWidget(w, 1);
    conversation->addLayout(controls);
    pages_->addWidget(active);

    connect(copy_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(engine_.local());
        copy_->setText("已复制");
        QTimer::singleShot(1200, this, [this]{ copy_->setText("复制地址"); });
    });
    connect(network_, &QPushButton::clicked, this, &Window::chooseInterface);
    connect(accountSettings_, &QPushButton::toggled, accountForm_, &QWidget::setVisible);
    connect(registrationAction_, &QPushButton::clicked, this, [this] {
        if (engine_.registration() == Engine::Registration::Registered)
            engine_.unregisterExtension();
        else
            engine_.registerExtension(server_->text(), extension_->text(), password_->text());
    });
    connect(camera_, &QPushButton::clicked, &engine_, &Engine::toggleCamera);
    connect(devices_, &QPushButton::clicked, this, [this] {
        QMenu menu(this);
        const auto cameras = engine_.cameras();
        for (int i = 0; i < cameras.size(); ++i)
            menu.addAction(cameras[i], this, [this,i]{ engine_.chooseCamera(i); });
        menu.exec(devices_->mapToGlobal(QPoint(0, devices_->height())));
    });
    connect(dial_, &QPushButton::clicked, this, [this]{ engine_.dial(destination_->text()); });
    connect(destination_, &QLineEdit::returnPressed, dial_, &QPushButton::click);
    connect(accept_, &QPushButton::clicked, &engine_, &Engine::answer);
    connect(end_, &QPushButton::clicked, &engine_, &Engine::end);
    connect(mute_, &QPushButton::clicked, &engine_, &Engine::toggleMute);
    connect(&engine_, &Engine::changed, this, &Window::render);
    auto *ticker = new QTimer(this);
    connect(ticker, &QTimer::timeout, this, &Window::tick);
    ticker->start(250);
    auto *videoTimer = new QTimer(this);
    connect(videoTimer, &QTimer::timeout, this, &Window::paintVideo);
    videoTimer->setTimerType(Qt::PreciseTimer);
    videoTimer->start(33);
    bindAddress_ = bind.isEmpty() ? Engine::interfaces().value(0, "127.0.0.1") : bind;
    engine_.start(bindAddress_, port_, silentTest_, testPattern_);
    destination_->setFocus();
}

void Window::applyPort() {
    if (!portSettings_->isChecked() || !portSettings_->isEnabled()) return;
    const auto value = portInput_->text().trimmed();
    const auto requested = value.toUShort();
    if (!requested || value != QString::number(requested)) {
        feedback_->setText("请输入 1–65535 之间的整数作为本机 SIP 端口。");
        portInput_->selectAll();
        return;
    }
    const auto previous = engine_.local().section(':', -1).toUShort();
    if (requested != previous) {
        // Detect conflicts before releasing the existing listener and registration.
        QUdpSocket probe;
        if (!probe.bind(QHostAddress(bindAddress_), requested, QAbstractSocket::DontShareAddress)) {
            feedback_->setText(QString("本机 UDP 端口 %1 已占用或不可用，请换一个端口。").arg(requested));
            portInput_->selectAll();
            return;
        }
        probe.close();
        const bool registered = engine_.registration() == Engine::Registration::Registered;
        engine_.start(bindAddress_, requested, silentTest_, testPattern_);
        const bool applied = engine_.local().section(':', -1).toUShort() == requested;
        if (!applied && previous)
            engine_.start(bindAddress_, previous, silentTest_, testPattern_);
        if (registered && engine_.state() == Engine::State::Idle)
            engine_.registerExtension(server_->text(), extension_->text(), password_->text());
        if (!applied) {
            feedback_->setText(QString("无法切换到端口 %1，请检查本机地址和端口占用。").arg(requested));
            return;
        }
    }
    port_ = requested;
    QSettings settings;
    settings.setValue("sip/localPort", port_);
    settings.sync();
    portSettings_->setChecked(false);
    feedback_->setText(settings.status() == QSettings::NoError
        ? QString("已使用端口 %1，并设为下次启动的默认端口。").arg(port_)
        : QString("已切换到端口 %1，但未能保存下次启动的设置。").arg(port_));
}

void Window::chooseInterface() {
    QMenu menu(this);
    auto addresses = Engine::interfaces();
    addresses << "127.0.0.1";
    for (auto &ip : addresses) {
        QString name = ip == "127.0.0.1" ? ip + "（仅本机）" : ip;
        for (const auto &nic : QNetworkInterface::allInterfaces()) {
            for (const auto &entry : nic.addressEntries()) {
                if (!entry.ip().isLoopback() && entry.ip().toString() == ip)
                    name = nic.humanReadableName() + "  ·  " + ip;
            }
        }
        auto *action = menu.addAction(name);
        action->setCheckable(true);
        action->setChecked(engine_.local().section(':', 0, 0) == ip);
        connect(action, &QAction::triggered, this, [this, ip]{
            if (engine_.state() != Engine::State::Idle && engine_.state() != Engine::State::Offline) return;
            bindAddress_ = ip;
            engine_.start(ip, port_, silentTest_, testPattern_);
        });
    }
    menu.exec(network_->mapToGlobal(QPoint(0, network_->height())));
}

void Window::tick() {
    if (!elapsed_.isValid()) return;
    auto sec = elapsed_.elapsed()/1000;
    clock_->setText(QString("%1:%2").arg(sec/60, 2, 10, QChar('0')).arg(sec%60, 2, 10, QChar('0')));
}

void Window::render() {
    using S = Engine::State;
    const auto s = engine_.state();
    const bool home = s == S::Offline || s == S::Idle;
    const bool incoming = s == S::Incoming, connected = s == S::Connected;
    using R = Engine::Registration;
    const auto registration = engine_.registration();
    portSettings_->setEnabled(home && registration != R::Registering && registration != R::Unregistering);
    if (!portSettings_->isEnabled()) portSettings_->setChecked(false);
    const bool editable = registration == R::Unregistered || registration == R::Failed;
    registrationStatus_->setText(engine_.registrationText());
    accountSettings_->setEnabled(home);
    for (auto *field : {server_, extension_, password_}) field->setReadOnly(!editable);
    registrationAction_->setEnabled(s == S::Idle && (editable || registration == R::Registered));
    registrationAction_->setText(registration == R::Registered ? "注销分机" :
                                 registration == R::Unregistering ? "正在注销…" :
                                 registration == R::Registering ? "正在注册…" : "注册分机");
    camera_->setText(engine_.cameraOn() ? "关闭摄像头" : "开启摄像头");
    camera_->setEnabled(s != S::Offline && s != S::Ending);
    devices_->setEnabled(s == S::Idle && !engine_.cameras().isEmpty());
    videoStatus_->setText(engine_.videoNotice());
    videoStatus_->setVisible(!engine_.videoNotice().isEmpty());
    previewPages_->setCurrentIndex(engine_.cameraOn() && !(connected && engine_.negotiatedVideo()) ? 1 : 0);
    stage_->setVisible(connected && engine_.negotiatedVideo());
    paintVideo();
    address_->setText(engine_.local().isEmpty() ? "—" : engine_.local());
    pages_->setCurrentIndex(home ? 0 : 1);
    network_->setEnabled(home);
    copy_->setEnabled(s != S::Offline);
    dial_->setEnabled(s == S::Idle);
    badge_->setText(home ? (s == S::Idle ? "可接听" : "未就绪") : (connected ? "通话中" : "呼叫处理中"));
    feedback_->setText(engine_.status().isEmpty() && engine_.local().startsWith("127.") ?
                       "当前仅本机可达。与同学通话时请选择局域网网卡。" : engine_.status());
    callFeedback_->setText(engine_.status());
    QString peer = engine_.peer();
    if (peer.contains("sip:")) peer = peer.section("sip:", -1).section('>', 0, 0).section(';', 0, 0);
    contact_->setText(peer);
    switch (s) {
    case S::Calling: phase_->setText("正在呼叫"); break;
    case S::Ringing: phase_->setText("等待对方接听"); break;
    case S::Incoming: phase_->setText("收到语音来电"); break;
    case S::Connecting: phase_->setText("正在接通"); break;
    case S::Connected: phase_->setText("通话中"); break;
    case S::Ending: phase_->setText("正在结束"); break;
    default: break;
    }
    accept_->setVisible(incoming);
    mute_->setVisible(connected);
    mute_->setText(engine_.muted() ? "恢复麦克风" : "静音");
    end_->setText(incoming ? "拒接" : (s == S::Calling || s == S::Ringing ? "取消呼叫" : "挂断"));
    end_->setEnabled(s != S::Ending);
    clock_->setVisible(connected);
    if (connected && !elapsed_.isValid()) elapsed_.start();
    if (!connected) elapsed_.invalidate();
    tick();
    if (incoming && previous_ != s) {
        QApplication::alert(this);
        QApplication::beep();
        accept_->setFocus();
    }
    if (home && previous_ != s) destination_->setFocus();
    previous_ = s;
}

void Window::paintVideo() {
    const QImage local = engine_.localFrame();
    if (engine_.state() == Engine::State::Connected && engine_.negotiatedVideo()) {
        stage_->setFrames(engine_.remoteFrame(), local, "等待对方视频");
        preview_->setFrames({}, {}, {});
    } else {
        preview_->setFrames(local, {}, "等待摄像头画面");
        stage_->setFrames({}, {}, {});
    }
}

