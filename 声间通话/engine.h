#pragma once
#include <QObject>
#include <QImage>
#include <QStringList>
#include <memory>

class Engine final : public QObject {
    Q_OBJECT
public:
    enum class State { Offline, Idle, Calling, Ringing, Incoming, Connecting, Connected, Ending };
    Q_ENUM(State)
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;
    void start(const QString &ip, quint16 port, bool silentTest = false, bool testPattern = false);
    void toggleCamera();
    void chooseCamera(int index);
    bool cameraOn() const;
    QStringList cameras() const;
    QString videoNotice() const;
    bool negotiatedVideo() const;
    QImage localFrame();
    QImage remoteFrame();
    void dial(const QString &address);
    enum class Registration { Unregistered, Registering, Registered, Unregistering, Failed };
    Registration registration() const { return registration_; }
    QString registrationText() const { return registrationText_; }
    void registerExtension(const QString &server, const QString &number, const QString &password);
    void unregisterExtension();
    void answer();
    void end();
    void toggleMute();
    State state() const { return state_; }
    QString local() const { return local_; }
    QString peer() const { return peer_; }
    QString status() const { return status_; }
    bool muted() const { return muted_; }
    static QStringList interfaces();
signals:
    void changed();
private:
    struct Backend;
    std::unique_ptr<Backend> backend_;
    State state_ = State::Offline;
    QString local_, peer_, status_, videoNotice_;
    bool muted_ = false;
    Registration registration_ = Registration::Unregistered;
    QString registrationText_ = "分机未注册";
    void setRegistrationState(Registration state, const QString &message);
    void show(State state, const QString &message);
};

