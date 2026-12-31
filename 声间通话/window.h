#pragma once
#include "engine.h"
#include <QElapsedTimer>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class VideoView;
class Window final : public QWidget {
public:
    static quint16 defaultPort();
    explicit Window(QString bind = {}, quint16 port = defaultPort(), bool silentTest = false, bool testPattern = false);
    Engine &engine() { return engine_; }
private:
    Engine engine_;
    QString bindAddress_;
    quint16 port_;
    bool silentTest_, testPattern_;
    QPushButton *camera_, *devices_;
    QLabel *videoStatus_;
    QStackedWidget *previewPages_;
    VideoView *preview_, *stage_;
    void paintVideo();
    QLabel *badge_, *address_, *contact_, *phase_, *clock_, *feedback_, *callFeedback_;
    QPushButton *copy_, *network_, *dial_, *accept_, *end_, *mute_;
    QPushButton *portSettings_;
    QLineEdit *portInput_;
    QLineEdit *destination_;
    QLabel *registrationStatus_;
    QPushButton *accountSettings_, *registrationAction_;
    QWidget *accountForm_;
    QLineEdit *server_, *extension_, *password_;
    QStackedWidget *pages_;
    QElapsedTimer elapsed_;
    Engine::State previous_ = Engine::State::Offline;
    void render();
    void tick();
    void chooseInterface();
    void applyPort();
};

