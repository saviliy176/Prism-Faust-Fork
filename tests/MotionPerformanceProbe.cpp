// SPDX-License-Identifier: GPL-3.0-only
#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <algorithm>
#include <ctime>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include "ui/motion/AmbientCanvas.h"
#include "ui/motion/HeroPlayButton.h"
#include "ui/shell/Skin3DWidget.h"
#include "ui/shell/TransparentScrollArea.h"
#include "ui/themes/DesignTokens.h"

namespace {
double cpuSeconds()
{
#ifdef Q_OS_WIN
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        qFatal("GetProcessTimes failed");
    }
    const auto value = [](FILETIME t) { return (quint64(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return double(value(kernel) + value(user)) * 1e-7;
#else
    return double(std::clock()) / CLOCKS_PER_SEC;
#endif
}

void pump(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

class PaintCounter : public QObject {
   public:
    int count = 0;
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::Paint) {
            ++count;
        }
        return false;
    }
};
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    if (argc != 2) {
        return 2;
    }
    DesignTokens tokens;
    tokens.bgDeep = QColor("#071110");
    tokens.bgMid = QColor("#0B1F1B");
    tokens.bgGlow1 = QColor("#10B981");
    tokens.bgGlow2 = QColor("#06B6D4");
    tokens.accent = QColor("#10B981");
    tokens.accent2 = QColor("#06B6D4");
    tokens.accentText = QColor("#041510");
    tokens.surfaceSolid = QColor("#0E1E1B");
    tokens.textMuted = QColor("#6B9B8E");
    tokens.effectMode = AmbientEffect::Voxels;
    tokens.effectIntensity = 75;
    tokens.reducedMotion = false;
    tokens.animationSpeed = 1.0;
    DesignTokens::setCurrent(tokens);

    QWidget window;
    window.resize(1200, 760);
    AmbientCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    canvas.applyDesignTokens(tokens);
    TransparentScrollArea scroll(&window);
    scroll.setGeometry(250, 95, 900, 590);
    scroll.setAmbientCanvas(&canvas);
    scroll.setWidget(new QWidget);
    HeroPlayButton play(&window);
    play.setGeometry(30, 30, 350, 100);
    play.applyDesignTokens(tokens);
    Skin3DWidget skin(&window);
    skin.setGeometry(400, 130, 380, 500);
    skin.applyDesignTokens(tokens);
    skin.hide();
    PaintCounter counter;
    canvas.installEventFilter(&counter);
    play.installEventFilter(&counter);
    skin.installEventFilter(&counter);
    int frames = 0;
    QObject::connect(&canvas, &AmbientCanvas::frameAdvanced, &window, [&] { ++frames; });
    QWidget other;
    other.resize(20, 20);
    QJsonArray samples;
    const auto sample = [&](const char* name) {
        pump(500);
        counter.count = 0;
        frames = 0;
        const double before = cpuSeconds();
        QElapsedTimer elapsed;
        elapsed.start();
        pump(2500);
        const double seconds = elapsed.nsecsElapsed() / 1e9;
        const double cpu = cpuSeconds() - before;
        samples.append(QJsonObject{{"scenario", name}, {"elapsed_seconds", seconds},
            {"cpu_seconds", cpu}, {"cpu_percent_total", cpu / seconds / (std::max)(1, QThread::idealThreadCount()) * 100.0},
            {"logical_processors", QThread::idealThreadCount()}, {"active_window", window.isActiveWindow()},
            {"minimized", window.isMinimized()}, {"ambient_frames", frames}, {"paint_events", counter.count}});
    };
    window.show();
    window.activateWindow();
    sample("foreground_animated");
    other.show();
    other.activateWindow();
    sample("background_animated");
    window.showMinimized();
    sample("minimized");
    other.hide();
    window.showNormal();
    window.activateWindow();
    tokens.effectMode = AmbientEffect::None;
    DesignTokens::setCurrent(tokens);
    canvas.applyDesignTokens(tokens);
    sample("foreground_static");
    scroll.hide();
    play.hide();
    skin.show();
    sample("foreground_skin");
    QFile file(QString::fromLocal8Bit(argv[1]));
    if (!file.open(QIODevice::WriteOnly)) {
        return 3;
    }
    file.write(QJsonDocument(QJsonObject{{"platform", QGuiApplication::platformName()},
        {"viewport", "1200x760"}, {"samples", samples}}).toJson());
    return 0;
}
