"""Widget dialogs in QML apps, checked without a display."""

import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


class WidgetDialogTest(unittest.TestCase):
    def test_apps_with_widget_dialogs_have_a_widget_application(self):
        # Qt aborts the process when a widget such as QFileDialog is created
        # under a QGuiApplication. Store's Install File did exactly that.
        users = [
            path for path in sorted((ROOT / "apps").glob("*/*.cpp"))
            if "QFileDialog::" in path.read_text()
        ]
        self.assertTrue(users)
        header = (ROOT / "src" / "ui" / "qml" / "finn_qml_app.hpp").read_text()
        self.assertRegex(header, r"\bQApplication app_;")

    def test_qml_apps_do_not_inherit_widget_style_as_quick_controls_style(self):
        # QT_STYLE_OVERRIDE=finn in the session makes Qt Quick Controls look
        # for a QML module named "finn"; FilesApp imports QtQuick.Controls.
        source = (ROOT / "src" / "ui" / "qml" / "finn_qml_app.cpp").read_text()
        self.assertIn('qEnvironmentVariable("QT_STYLE_OVERRIDE") == QLatin1String("finn")', source)
        self.assertIn('qunsetenv("QT_STYLE_OVERRIDE")', source)
        self.assertIn('qputenv("QT_QUICK_CONTROLS_STYLE", "Basic")', source)


if __name__ == "__main__":
    unittest.main()
