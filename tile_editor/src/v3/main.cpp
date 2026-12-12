#include <QApplication>
#include <QIcon>
#include <QSharedMemory>
#include <QMessageBox>
#include "mainwindow.h"

// Qt Tile Editor (single-file demo)
// - Open image and split into tiles (default 16x16)
// - Left-click-drag to select multiple tiles (Ctrl to add)
// - Right-click opens context menu for selection: set Type (0..3), set Next tile, set animation speed
// - Select Tile button in properties panel: enters a select mode where the user can click on a single tile from the view
// - Selected tiles highlighted; non-background tiles get colored overlay
// - Per-tile granular quadrant flags (2x2): semi-transparent purple overlay,
//   checkbox UI in the properties panel, persisted in the tileset JSON
// - Zoom: mouse wheel (zooms under the cursor); "Fit View" button resets
// - Per-tile flag bits (manual / pressure pad / flip flop): checkbox row in the
//   properties panel, Set Flag / Unset Flag context menus, "flags" in the JSON
// - Save/Load tileset metadata (JSON): image path, tile size, per-tile type/next/speed

// Build with Qt6/Qt5 (qmake/CMake/Qt Creator)

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/data/ph--squares-four.png"));

    // Prevent a second instance from opening
    QSharedMemory shared("tileeditor-singleton");
    if (!shared.create(1)) {
        qWarning() << "Another instance is already running.";
        QMessageBox::warning(nullptr, "Tile Editor",
                             "Another instance of Tile Editor is already running.");
        return 1;
    }

    MainWindow w;
    w.resize(900, 700);
    w.show();
    return app.exec();
}
