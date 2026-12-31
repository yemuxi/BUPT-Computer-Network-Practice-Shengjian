#include "window.h"
#include <QApplication>
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setOrganizationName("Shengjian");
    app.setApplicationName("声间");
    Window window;
    window.show();
    return app.exec();
}

