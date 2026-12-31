#pragma once
#include <QImage>
#include <QStringList>
#include <memory>

namespace pj { class AccountConfig; }
class Video {
public:
    Video();
    ~Video();
    void configure(pj::AccountConfig &account, bool testPattern);
    bool available() const;
    bool negotiated() const;
    QStringList cameras() const;
    int selected() const;
    void select(int index);
    void preview(bool enable);
    bool previewing() const;
    void media(int call, int index, int decodeSlot, bool canSend);
    void detachStream();
    void endCall();
    QImage localFrame();
    QImage remoteFrame();
private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
