#include <QApplication>
#include "TrayApp.h"

int main(int argc, char** argv) {
#if defined(Q_OS_MACOS)
    // make sure there’s an NSApp even if we’re LSUIElement
#endif
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);

    TrayApp t;
    t.start();

    return app.exec();
}
