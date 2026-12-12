# Never nest QMainWindow inside QMainWindow

Symptom: "Exit clears the window content but doesn't quit" — a `QMainWindow` subclass
(`Editor`) was used as the central widget of another plain `QMainWindow` in `main.cpp`.

Cause: `menuBar()`, `setStatusBar()`, dock widgets and `close()` all resolve to the *inner*
QMainWindow. Exit closed/hid the inner window; the outer empty window kept the event loop alive.

Fix: make the subclass the top-level window (`Editor win; win.show();`).
Rule: a QMainWindow is always the frame of a window — never a child widget.
