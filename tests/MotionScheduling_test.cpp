// SPDX-License-Identifier: GPL-3.0-only
#include <QApplication>
#include <QEnterEvent>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include "ui/motion/AmbientCanvas.h"
#include "ui/motion/HeroPlayButton.h"
#include "ui/motion/MotionSystem.h"
#include "ui/shell/Skin3DWidget.h"
#include "ui/themes/DesignTokens.h"

class MotionSchedulingTest : public QObject {
    Q_OBJECT
   private:
    DesignTokens m_tokens;

   private slots:
    void init()
    {
        m_tokens = DesignTokens();
        m_tokens.bgDeep = QColor("#071110");
        m_tokens.bgMid = QColor("#0B1F1B");
        m_tokens.bgGlow1 = QColor("#10B981");
        m_tokens.bgGlow2 = QColor("#06B6D4");
        m_tokens.effectMode = AmbientEffect::Voxels;
        m_tokens.effectIntensity = 75;
        m_tokens.reducedMotion = false;
        m_tokens.animationSpeed = 1.0;
        DesignTokens::setCurrent(m_tokens);
    }

    void minimizeStopsAndRestoreResumes()
    {
        QWidget window;
        window.resize(640, 420);
        AmbientCanvas canvas(&window);
        canvas.setGeometry(window.rect());
        HeroPlayButton play(&window);
        play.resize(300, 80);
        play.setState(HeroPlayButton::State::Launching);
        Skin3DWidget skin(&window);
        skin.setGeometry(330, 0, 200, 300);
        window.show();
        auto* ambientTimer = canvas.findChild<QTimer*>("FaustAmbientFrameTimer");
        auto* playTimer = play.findChild<QTimer*>("FaustPlayFrameTimer");
        auto* skinTimer = skin.findChild<QTimer*>("FaustSkinFrameTimer");
        QVERIFY(ambientTimer && playTimer && skinTimer);
        QTRY_VERIFY(ambientTimer->isActive() && playTimer->isActive() && skinTimer->isActive());
        window.showMinimized();
        QTRY_VERIFY(window.isMinimized());
        QTRY_VERIFY(!ambientTimer->isActive() && !playTimer->isActive() && !skinTimer->isActive());
        QSignalSpy frames(&canvas, &AmbientCanvas::frameAdvanced);
        QTest::qWait(250);
        QCOMPARE(frames.count(), 0);
        window.showNormal();
        QTRY_VERIFY(ambientTimer->isActive() && playTimer->isActive() && skinTimer->isActive());
        window.hide();
        QTRY_VERIFY(!ambientTimer->isActive() && !playTimer->isActive() && !skinTimer->isActive());
    }

    void backgroundUsesLowerFrameBudget()
    {
        QWidget window;
        AmbientCanvas canvas(&window);
        canvas.resize(400, 300);
        window.resize(400, 300);
        window.show();
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        auto* timer = canvas.findChild<QTimer*>("FaustAmbientFrameTimer");
        QVERIFY(timer);
        QTRY_COMPARE(timer->interval(), 34);
        QWidget other;
        other.show();
        other.activateWindow();
        QTRY_VERIFY(other.isActiveWindow());
        QTRY_COMPARE(timer->interval(), 200);
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        QTRY_COMPARE(timer->interval(), 34);
    }

    void staticBackgroundSleepsAfterParallaxSettles()
    {
        m_tokens.effectMode = AmbientEffect::None;
        DesignTokens::setCurrent(m_tokens);
        AmbientCanvas canvas;
        canvas.resize(400, 300);
        canvas.applyDesignTokens(m_tokens);
        canvas.show();
        auto* timer = canvas.findChild<QTimer*>("FaustAmbientFrameTimer");
        QVERIFY(timer);
        QTRY_VERIFY(!timer->isActive());
        QSignalSpy frames(&canvas, &AmbientCanvas::frameAdvanced);
        canvas.setParallaxNorm(QPointF(0.6, -0.4));
        QVERIFY(timer->isActive());
        QTRY_VERIFY(frames.count() > 0);
        QTRY_VERIFY_WITH_TIMEOUT(!timer->isActive(), 4000);
        frames.clear();
        QTest::qWait(250);
        QCOMPARE(frames.count(), 0);
    }

    void readyButtonSleepsAfterInteraction()
    {
        HeroPlayButton play;
        play.resize(300, 80);
        play.show();
        auto* timer = play.findChild<QTimer*>("FaustPlayFrameTimer");
        QVERIFY(timer);
        QEnterEvent enter(QPointF(30, 30), QPointF(30, 30), QPointF(30, 30));
        QApplication::sendEvent(&play, &enter);
        QVERIFY(timer->isActive());
        QTRY_VERIFY_WITH_TIMEOUT(!timer->isActive(), 2500);
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(&play, &leave);
        QTRY_VERIFY_WITH_TIMEOUT(!timer->isActive(), 2000);
        auto* idle = play.findChild<QTimer*>("FaustPlayIdleTimer");
        QVERIFY(idle);
        play.hide();
        QVERIFY(!timer->isActive() && !idle->isActive());
    }

    void zeroSpeedStopsSkin()
    {
        Skin3DWidget skin;
        skin.resize(200, 300);
        skin.show();
        auto* timer = skin.findChild<QTimer*>("FaustSkinFrameTimer");
        QVERIFY(timer);
        QTRY_VERIFY(timer->isActive());
        m_tokens.animationSpeed = 0.0;
        skin.applyDesignTokens(m_tokens);
        QVERIFY(!timer->isActive());
        m_tokens.animationSpeed = 1.0;
        skin.applyDesignTokens(m_tokens);
        QVERIFY(timer->isActive());
        m_tokens.reducedMotion = true;
        skin.applyDesignTokens(m_tokens);
        QVERIFY(!timer->isActive());
    }

    void staticCacheInvalidatesForThemeAndResize()
    {
        m_tokens.effectMode = AmbientEffect::None;
        DesignTokens::setCurrent(m_tokens);
        AmbientCanvas canvas;
        canvas.resize(320, 240);
        canvas.applyDesignTokens(m_tokens);
        canvas.show();
        QTest::qWait(50);
        const auto first = canvas.grab().toImage();
        QVERIFY(!first.isNull());
        QCOMPARE(canvas.grab().toImage(), first);
        m_tokens.bgDeep = QColor("#501010");
        canvas.applyDesignTokens(m_tokens);
        QVERIFY(canvas.grab().toImage() != first);
        canvas.resize(420, 280);
        QCOMPARE(canvas.grab().size(), QSize(qRound(420 * canvas.devicePixelRatioF()), qRound(280 * canvas.devicePixelRatioF())));
    }

    void effectCachesRenderAllModes()
    {
        m_tokens.reducedMotion = true;
        DesignTokens::setCurrent(m_tokens);
        AmbientCanvas canvas;
        canvas.resize(480, 320);
        canvas.applyDesignTokens(m_tokens);
        canvas.show();
        const AmbientEffect effects[] = { AmbientEffect::None, AmbientEffect::Aurora, AmbientEffect::Voxels,
            AmbientEffect::Embers, AmbientEffect::Starfield, AmbientEffect::Frost, AmbientEffect::CyberGrid, AmbientEffect::NewYear };
        QImage plain;
        for (const auto effect : effects) {
            canvas.setEffectOverride(effect, 75);
            const auto image = canvas.grab().toImage();
            QVERIFY(!image.isNull());
            QCOMPARE(image.pixelColor(0, 0).alpha(), 255);
            if (effect == AmbientEffect::None) {
                plain = image;
            } else {
                QVERIFY(image != plain);
            }
            const QString directory = qEnvironmentVariable("FAUST_MOTION_SNAPSHOTS");
            if (!directory.isEmpty()) {
                QVERIFY(image.save(directory + "/" + DesignTokens::effectToString(effect) + ".png"));
            }
        }
    }
};

QTEST_MAIN(MotionSchedulingTest)
#include "MotionScheduling_test.moc"
