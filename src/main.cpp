// quill — a text editor for Omarchy that reads and converts between plain
// text, Markdown, HTML, Word, and OpenDocument, and follows the desktop theme.

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "document.h"
#include "linenumbers.h"
#include "portalfilepicker.h"
#include "theme.h"
#include "translator.h"

// Qt's own words in the text fields' right-click menu, which reach the
// Translator because it ignores the context.
[[maybe_unused]] static const char *const qtStrings[] = {QT_TR_NOOP("Cut"), QT_TR_NOOP("Copy"), QT_TR_NOOP("Paste"),
                                                         QT_TR_NOOP("Select All"), QT_TR_NOOP("Undo"),
                                                         QT_TR_NOOP("Redo"), QT_TR_NOOP("Delete")};

// The desktop's interface font, e.g. "Adwaita Sans 11", from the settings
// portal (as Hype does), so menus and dialogs match the rest of Omarchy.
static void adoptDesktopFont() {
    auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                               "org.freedesktop.portal.Settings", "ReadOne");
    call.setArguments({"org.gnome.desktop.interface", "font-name"});
    const auto reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 500);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return;
    const QString name = reply.arguments().first().value<QDBusVariant>().variant().toString();
    const int space = int(name.lastIndexOf(' '));
    const double size = name.mid(space + 1).toDouble();
    if (space <= 0 || size <= 0)
        return;
    QFont font(name.left(space));
    font.setPointSizeF(size);
    QGuiApplication::setFont(font);
}

int main(int argc, char *argv[]) {
    // Quill themes itself from Omarchy; the gtk3 platform theme would only
    // fight it (and crash inside GTK on theme changes, as Hype found).
    qputenv("QT_QPA_PLATFORMTHEME", "generic");
    const bool command = argc > 1 && isCliCommand(argv[1]);
    bool windowless = command;
    for (int i = 1; i < argc; ++i) {
        const QByteArray argument(argv[i]);
        windowless = windowless || argument == "--help" || argument == "-h" || argument == "--version" ||
                     argument == "-v";
    }
    // Commands draw no window, so they must work without a display.
    if (windowless)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("quill");
    app.setOrganizationName("quill");
    app.setApplicationVersion(QUILL_VERSION);
    // Matches the window to quill.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("quill");
    app.setWindowIcon(QIcon::fromTheme("quill"));

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    if (command)
        return runCli(app.arguments());

    QCommandLineParser parser;
    parser.setApplicationDescription("A text editor for Omarchy.\n\n" + cliSummary());
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("files", "Files to open", "[open] [file...]");
    // For the README and for checking the window without a desktop:
    // QT_QPA_PLATFORM=offscreen quill --screenshot out.png notes.md
    QCommandLineOption screenshot("screenshot", "Save a screenshot of the window and exit", "file");
    screenshot.setFlags(QCommandLineOption::HiddenFromHelp);
    QCommandLineOption size("size", "Window size for --screenshot, like 1200x800", "size", "1200x800");
    size.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(screenshot);
    parser.addOption(size);
    parser.process(app);

    adoptDesktopFont();
    QQuickStyle::setStyle("Material");

    qmlRegisterType<LineNumbers>("Quill", 1, 0, "LineNumbers");
    qmlRegisterUncreatableType<Document>("Quill", 1, 0, "Document", "Documents come from the backend");
    qmlRegisterUncreatableType<DocumentModel>("Quill", 1, 0, "DocumentModel", "The backend owns the model");

    Theme theme;
    PortalFilePicker picker;
    Backend backend(&theme, &picker);

    QStringList files = parser.positionalArguments();
    if (!files.isEmpty() && files.first() == "open")
        files.removeFirst();
    backend.openPaths(files);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (parser.isSet(screenshot)) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const QStringList dims = parser.value(size).split('x');
        if (window && dims.size() == 2)
            window->resize(dims[0].toInt(), dims[1].toInt());
        QTimer::singleShot(1500, &app, [window, path = parser.value(screenshot)] {
            if (window)
                window->grabWindow().save(path);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
