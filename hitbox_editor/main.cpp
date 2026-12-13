/* ==========================
   main.cpp
   ========================== */

#include "editor.h"

#include <QApplication>
#include <QIcon>
#include <QMainWindow>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/icons/hitbox_editor.svg")); // inherited by all windows/dialogs
    QCoreApplication::setOrganizationName("cfrankb");   // QSettings location for remembered state
    QCoreApplication::setApplicationName("HitboxEditor");
    // Editor IS the main window: never wrap a QMainWindow in another one,
    // close()/menus/docks act on the inner window and the app never quits.
    Editor win;
    win.resize(1000, 700);
    win.setWindowTitle("Qt Hitbox Editor");
    win.show();
    return app.exec();
}
