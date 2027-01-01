// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Fork by Faust - Minecraft Launcher
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "DownloadSourceDialog.h"

#include <QCloseEvent>
#include <QEasingCurve>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPropertyAnimation>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QSizePolicy>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>

#include "Application.h"
#include "BuildConfig.h"
#include "meta/DirectMojangProvider.h"
#include "meta/Index.h"
#include "meta/VersionList.h"
#include "settings/SettingsObject.h"
#include "ui/motion/FaustAudio.h"
#include "ui/shell/DwmTitleBar.h"
#include "ui/themes/FaustIcons.h"

namespace {

constexpr int kDialogWidth = 840;
constexpr int kDialogHeight = 660;
constexpr int kScreenMargin = 48;
constexpr int kDiagTimeoutMs = 6000;
constexpr int kEndpointCount = 8;

constexpr int kPanelRadius = 12;
constexpr int kControlRadius = 8;

enum class ProbeStatus {
    Idle,
    Testing,
    Ok,
    Warn,
    Blocked,
};

struct EndpointSpec {
    const char* name;
    const char* hostLabel;
    const char* url;
};

constexpr std::array<EndpointSpec, kEndpointCount> kEndpoints = {{
    {"Mojang Piston Meta", "piston-meta.mojang.com", "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"},
    {"Mojang Launcher Meta", "launchermeta.mojang.com", "https://launchermeta.mojang.com/mc/game/version_manifest_v2.json"},
    {"Mojang Libraries", "libraries.minecraft.net", "https://libraries.minecraft.net/com/google/code/gson/gson/2.10.1/gson-2.10.1.jar"},
    {"Mojang Assets", "resources.download.minecraft.net", "https://resources.download.minecraft.net/db/db5582c177aca966ba1a9b062cead233a262a939"},
    {"Fabric Meta API", "meta.fabricmc.net", "https://meta.fabricmc.net/v2/versions/game"},
    {"Quilt Meta API", "meta.quiltmc.org", "https://meta.quiltmc.org/v3/versions/game"},
    {"Forge Promotions", "files.minecraftforge.net", "https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json"},
    {"Prism Meta", "meta.prismlauncher.org", "https://meta.prismlauncher.org/v1/index.json"},
}};

enum EndpointIndex : int {
    EpPistonMeta = 0,
    EpLauncherMeta = 1,
    EpLibraries = 2,
    EpAssets = 3,
    EpFabricMeta = 4,
    EpQuiltMeta = 5,
    EpForgePromo = 6,
    EpPrismMeta = 7,
};

struct EndpointResult {
    ProbeStatus status = ProbeStatus::Idle;
    int httpCode = 0;
    qint64 latencyMs = -1;
    QString detail;
};

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

QColor lerpColor(const QColor& a, const QColor& b, qreal t)
{
    const qreal k = std::clamp(t, 0.0, 1.0);
    return QColor(qRound(a.red() + (b.red() - a.red()) * k),
                  qRound(a.green() + (b.green() - a.green()) * k),
                  qRound(a.blue() + (b.blue() - a.blue()) * k),
                  qRound(a.alpha() + (b.alpha() - a.alpha()) * k));
}

QColor baseDeep(const DesignTokens& tokens)
{
    return tokens.bgDeep.isValid() ? tokens.bgDeep : (tokens.isDark ? QColor(QStringLiteral("#0B1018")) : QColor(QStringLiteral("#F0F4FA")));
}

QColor baseSurface(const DesignTokens& tokens)
{
    return tokens.surfaceSolid.isValid() ? tokens.surfaceSolid : tokens.cardBg;
}

QColor baseRaised(const DesignTokens& tokens)
{
    return tokens.raisedBg.isValid() ? tokens.raisedBg : baseSurface(tokens);
}

QColor hairColor(const DesignTokens& tokens)
{
    return withAlpha(tokens.textPrimary, tokens.isDark ? 22 : 20);
}

QColor neutralSecondary(const DesignTokens& tokens)
{
    return withAlpha(tokens.textPrimary, tokens.isDark ? 182 : 185);
}

QColor hoverHairColor(const DesignTokens& tokens)
{
    return withAlpha(tokens.textPrimary, tokens.isDark ? 42 : 36);
}

QColor tonedStatusText(const QColor& base, const QColor& bg, bool isDark)
{
    if (!base.isValid() || !bg.isValid()) {
        return base;
    }
    QColor c = base;
    if (DesignTokens::contrastRatio(c, bg) >= 4.5) {
        return c;
    }
    for (int i = 0; i < 12; ++i) {
        c = isDark ? c.lighter(112) : c.darker(112);
        if (DesignTokens::contrastRatio(c, bg) >= 4.5) {
            return c;
        }
    }
    return isDark ? QColor(QStringLiteral("#F2F3F5")) : QColor(QStringLiteral("#111316"));
}

QFont makeUiFont(const DesignTokens& tokens, int pixelSize, QFont::Weight weight = QFont::Normal)
{
    QFont f;
    if (!tokens.fontFamily.isEmpty()) {
        f.setFamily(tokens.fontFamily);
    }
    f.setPixelSize(std::max(11, pixelSize));
    f.setWeight(weight);
    return f;
}

QFont makeMonoFont(const DesignTokens& tokens, int pixelSize, QFont::Weight weight = QFont::Normal)
{
    QFont f;
    if (!tokens.monoFontFamily.isEmpty()) {
        f.setFamily(tokens.monoFontFamily);
    } else {
        f.setFamily(QStringLiteral("Cascadia Code"));
        f.setStyleHint(QFont::Monospace);
    }
    f.setPixelSize(std::max(11, pixelSize));
    f.setWeight(weight);
    f.setFeature(QFont::Tag("tnum"), 1);
    return f;
}

QString normalizeOverrideUrl(const QString& raw, bool appendTrailingSlash)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    QUrl url(trimmed);
    const QString host = url.host();
    const bool isLocalhost = (host == QStringLiteral("localhost") || host == QStringLiteral("127.0.0.1") || host == QStringLiteral("::1"));
    if (!url.isEmpty() && url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0 && !isLocalhost) {
        url.setScheme(QStringLiteral("https"));
    }
    if (appendTrailingSlash && !url.isEmpty() && !url.path().endsWith(QLatin1Char('/'))) {
        QString path = url.path();
        path.append(QLatin1Char('/'));
        url.setPath(path);
    }
    return url.toString();
}

int animDuration(const DesignTokens& tokens, int baseMs)
{
    if (tokens.reducedMotion || tokens.animationSpeed <= 0.0) {
        return 0;
    }
    return std::max(40, qRound(baseMs / std::clamp(tokens.animationSpeed, 0.25, 3.0)));
}

QString cssRgba(const QColor& c)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}

void drawStatusDot(QPainter& p, const QPointF& center, const QColor& color, qreal diameter = 6.0)
{
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const qreal r = diameter * 0.5;
    p.drawEllipse(center, r, r);
    p.restore();
}

// ---------------------------------------------------------------------------
// HeaderBar
// ---------------------------------------------------------------------------
class HeaderBar : public QWidget {
   public:
    explicit HeaderBar(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(48);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setActiveMode(bool isDirect)
    {
        if (m_isDirect != isDirect) {
            m_isDirect = isDirect;
            update();
        }
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal tileSize = 32.0;
        const QRectF tileRect(0.0, (height() - tileSize) * 0.5, tileSize, tileSize);
        p.setBrush(baseRaised(m_tokens));
        p.setPen(QPen(hairColor(m_tokens), 1.0));
        p.drawRoundedRect(tileRect.adjusted(0.5, 0.5, -0.5, -0.5), kControlRadius, kControlRadius);

        const QRectF iconRect(tileRect.center().x() - 8.0, tileRect.center().y() - 8.0, 16.0, 16.0);
        FaustIcons::render(&p, iconRect, FaustIcons::Icon::Download, neutralSecondary(m_tokens), 1.5);

        const QString modeText = m_isDirect ? QObject::tr("Mojang Direct active") : QObject::tr("Prism Meta active");
        const QFont modeFont = makeUiFont(m_tokens, 12, QFont::Normal);
        const QFontMetrics modeFm(modeFont);
        const qreal modeTextW = modeFm.horizontalAdvance(modeText);
        const qreal modeTotalW = 6.0 + 8.0 + modeTextW;
        const qreal modeLeft = width() - modeTotalW;

        const QColor dotColor = m_isDirect ? m_tokens.positive : m_tokens.accent;
        drawStatusDot(p, QPointF(modeLeft + 3.0, height() * 0.5), dotColor, 6.0);

        p.setFont(modeFont);
        p.setPen(neutralSecondary(m_tokens));
        p.drawText(QRectF(modeLeft + 14.0, 0.0, modeTextW + 2.0, height()), Qt::AlignLeft | Qt::AlignVCenter, modeText);

        const qreal textLeft = 44.0;
        const qreal textWidth = std::max(40.0, modeLeft - textLeft - 16.0);

        const QFont titleFont = makeUiFont(m_tokens, 20, QFont::Medium);
        p.setFont(titleFont);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRectF(textLeft, 2.0, textWidth, 26.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(titleFont).elidedText(QObject::tr("Download Source"), Qt::ElideRight, qRound(textWidth)));

        const QFont subFont = makeUiFont(m_tokens, 12, QFont::Normal);
        p.setFont(subFont);
        p.setPen(neutralSecondary(m_tokens));
        p.drawText(QRectF(textLeft, 28.0, textWidth, 18.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(subFont).elidedText(QObject::tr("Select where manifests, libraries, and loader metadata are fetched"),
                                                    Qt::ElideRight,
                                                    qRound(textWidth)));
    }

   private:
    DesignTokens m_tokens;
    bool m_isDirect = false;
};

// ---------------------------------------------------------------------------
// SourceCard
// ---------------------------------------------------------------------------
class SourceCard : public QWidget {
   public:
    SourceCard(const QString& title,
               const QString& inlineTag,
               const QString& hostSubtitle,
               const QStringList& lines,
               std::function<void()> onClick,
               QWidget* parent = nullptr)
        : QWidget(parent),
          m_title(title),
          m_inlineTag(inlineTag),
          m_hostSubtitle(hostSubtitle),
          m_lines(lines),
          m_onClick(std::move(onClick))
    {
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(156);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_NoSystemBackground, true);

        m_hoverAnim = new QVariantAnimation(this);
        m_hoverAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_hover = v.toReal();
            update();
        });

        m_selectAnim = new QVariantAnimation(this);
        m_selectAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_selectAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_select = v.toReal();
            update();
        });
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setSelected(bool selected, bool animate = true)
    {
        if (m_selected == selected && !animate) {
            m_select = selected ? 1.0 : 0.0;
            update();
            return;
        }
        m_selected = selected;
        const qreal target = selected ? 1.0 : 0.0;
        const int dur = animate ? animDuration(m_tokens, 160) : 0;
        m_selectAnim->stop();
        if (dur <= 0) {
            m_select = target;
            update();
            return;
        }
        m_selectAnim->setDuration(dur);
        m_selectAnim->setStartValue(m_select);
        m_selectAnim->setEndValue(target);
        m_selectAnim->start();
    }

    void setStatusSummary(const QString& text, const QString& latencyText, ProbeStatus status)
    {
        m_statusText = text;
        m_latencyText = latencyText;
        m_status = status;
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override { animateHover(1.0); }

    void leaveEvent(QEvent* /*event*/) override
    {
        m_pressed = false;
        animateHover(0.0);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_pressed = true;
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_pressed) {
            m_pressed = false;
            if (rect().contains(event->position().toPoint()) && m_onClick) {
                m_onClick();
            }
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor surface = baseSurface(m_tokens);
        const QColor raised = baseRaised(m_tokens);
        const QColor hair = hairColor(m_tokens);
        const QColor hovHair = hoverHairColor(m_tokens);

        const qreal hoverBlend = m_hover * 0.65;
        const QColor unselectedFill = lerpColor(surface, raised, hoverBlend);
        const QColor fill = lerpColor(unselectedFill, raised, m_select);

        const QColor unselectedBorder = lerpColor(hair, hovHair, m_hover);
        const QColor border = lerpColor(unselectedBorder, m_tokens.accent, m_select);

        p.setBrush(fill);
        p.setPen(QPen(border, 1.0));
        p.drawRoundedRect(r, kPanelRadius, kPanelRadius);

        const qreal padX = 20.0;
        const qreal innerRight = width() - padX;

        // Top row (y=20, h=20)
        const qreal radioSize = 16.0;
        const QRectF radioRect(innerRight - radioSize, 22.0, radioSize, radioSize);
        if (m_select < 0.999) {
            p.save();
            p.setOpacity(1.0 - m_select);
            const QColor ringColor = lerpColor(withAlpha(m_tokens.textPrimary, m_tokens.isDark ? 58 : 52),
                                               withAlpha(m_tokens.textPrimary, m_tokens.isDark ? 96 : 84),
                                               m_hover);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(ringColor, 1.5));
            p.drawEllipse(radioRect.adjusted(0.75, 0.75, -0.75, -0.75));
            p.restore();
        }
        if (m_select > 0.001) {
            p.save();
            p.setOpacity(m_select);
            p.setPen(Qt::NoPen);
            p.setBrush(m_tokens.accent);
            p.drawEllipse(radioRect);
            const QRectF checkRect(radioRect.center().x() - 5.0, radioRect.center().y() - 5.0, 10.0, 10.0);
            FaustIcons::render(&p, checkRect, FaustIcons::Icon::Check, m_tokens.accentText, 2.0);
            p.restore();
        }

        const QFont titleFont = makeUiFont(m_tokens, 14, QFont::Medium);
        const QFontMetrics titleFm(titleFont);
        const qreal tagReserved = m_inlineTag.isEmpty() ? 0.0 : (QFontMetrics(makeUiFont(m_tokens, 11, QFont::Normal)).horizontalAdvance(m_inlineTag) + 8.0);
        const qreal maxTitleW = std::max(40.0, radioRect.left() - padX - 12.0 - tagReserved);
        const QString elidedTitle = titleFm.elidedText(m_title, Qt::ElideRight, qRound(maxTitleW));
        const qreal drawnTitleW = titleFm.horizontalAdvance(elidedTitle);

        p.setFont(titleFont);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRectF(padX, 20.0, drawnTitleW + 2.0, 20.0), Qt::AlignLeft | Qt::AlignVCenter, elidedTitle);

        if (!m_inlineTag.isEmpty()) {
            const QFont tagFont = makeUiFont(m_tokens, 11, QFont::Normal);
            p.setFont(tagFont);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(padX + drawnTitleW + 8.0, 20.0, tagReserved + 4.0, 20.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       m_inlineTag);
        }

        // Host subtitle (y=44, h=16)
        const qreal contentW = innerRight - padX;
        const QFont hostFont = makeMonoFont(m_tokens, 11, QFont::Normal);
        p.setFont(hostFont);
        p.setPen(m_tokens.textMuted);
        p.drawText(QRectF(padX, 44.0, contentW, 16.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(hostFont).elidedText(m_hostSubtitle, Qt::ElideRight, qRound(contentW)));

        // 3 concise lines (y=62, 80, 98, h=18)
        const QFont lineFont = makeUiFont(m_tokens, 12, QFont::Normal);
        const QFontMetrics lineFm(lineFont);
        p.setFont(lineFont);
        qreal ly = 62.0;
        for (const QString& line : m_lines) {
            drawStatusDot(p, QPointF(padX + 1.5, ly + 9.0), m_tokens.textMuted, 3.0);
            p.setPen(neutralSecondary(m_tokens));
            p.drawText(QRectF(padX + 11.0, ly, contentW - 11.0, 18.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       lineFm.elidedText(line, Qt::ElideRight, qRound(contentW - 11.0)));
            ly += 18.0;
        }

        // Bottom footer band (h=34, separated by 1px hair line at bottom-34 inset 20px L/R)
        const qreal bandTop = height() - 34.0;
        p.setPen(QPen(hair, 1.0));
        p.drawLine(QPointF(padX, bandTop + 0.5), QPointF(innerRight, bandTop + 0.5));

        QColor dotColor = m_tokens.textMuted;
        switch (m_status) {
            case ProbeStatus::Ok:
                dotColor = m_tokens.positive;
                break;
            case ProbeStatus::Warn:
                dotColor = m_tokens.warning;
                break;
            case ProbeStatus::Blocked:
                dotColor = m_tokens.danger;
                break;
            case ProbeStatus::Testing:
                dotColor = m_tokens.accent;
                break;
            case ProbeStatus::Idle:
                dotColor = m_tokens.textMuted;
                break;
        }

        const qreal bandCy = bandTop + 18.0;
        drawStatusDot(p, QPointF(padX + 3.0, bandCy), dotColor, 6.0);

        qreal latencyW = 0.0;
        if (!m_latencyText.isEmpty()) {
            const QFont latFont = makeMonoFont(m_tokens, 11, QFont::Normal);
            latencyW = QFontMetrics(latFont).horizontalAdvance(m_latencyText);
            p.setFont(latFont);
            p.setPen(m_tokens.textPrimary);
            p.drawText(QRectF(innerRight - latencyW - 2.0, bandTop, latencyW + 2.0, 36.0),
                       Qt::AlignRight | Qt::AlignVCenter,
                       m_latencyText);
        }

        const qreal statusLeft = padX + 14.0;
        const qreal statusW = std::max(20.0, innerRight - statusLeft - (latencyW > 0.0 ? latencyW + 12.0 : 0.0));
        const QFont statusFont = makeUiFont(m_tokens, 12, QFont::Normal);
        const QString statusLabel = m_statusText.isEmpty() ? QObject::tr("Not tested") : m_statusText;
        p.setFont(statusFont);
        p.setPen(neutralSecondary(m_tokens));
        p.drawText(QRectF(statusLeft, bandTop, statusW, 36.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(statusFont).elidedText(statusLabel, Qt::ElideRight, qRound(statusW)));
    }

   private:
    void animateHover(qreal target)
    {
        const int dur = animDuration(m_tokens, 150);
        m_hoverAnim->stop();
        if (dur <= 0) {
            m_hover = target;
            update();
            return;
        }
        m_hoverAnim->setDuration(dur);
        m_hoverAnim->setStartValue(m_hover);
        m_hoverAnim->setEndValue(target);
        m_hoverAnim->start();
    }

    QString m_title;
    QString m_inlineTag;
    QString m_hostSubtitle;
    QStringList m_lines;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;

    bool m_selected = false;
    bool m_pressed = false;
    qreal m_hover = 0.0;
    qreal m_select = 0.0;
    ProbeStatus m_status = ProbeStatus::Idle;
    QString m_statusText;
    QString m_latencyText;

    QVariantAnimation* m_hoverAnim = nullptr;
    QVariantAnimation* m_selectAnim = nullptr;
};

// ---------------------------------------------------------------------------
// LoaderMatrixStrip
// ---------------------------------------------------------------------------
class LoaderMatrixStrip : public QWidget {
   public:
    explicit LoaderMatrixStrip(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(52);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setDirectMode(bool direct)
    {
        if (m_direct != direct) {
            m_direct = direct;
            update();
        }
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor hair = hairColor(m_tokens);
        p.setBrush(baseSurface(m_tokens));
        p.setPen(QPen(hair, 1.0));
        p.drawRoundedRect(r, kPanelRadius, kPanelRadius);

        const qreal labelColW = 72.0;
        const QFont labelFont = makeUiFont(m_tokens, 11, QFont::Medium);
        p.setFont(labelFont);
        p.setPen(m_tokens.textMuted);
        p.drawText(QRectF(16.0, 0.0, labelColW - 16.0, height()), Qt::AlignLeft | Qt::AlignVCenter, QObject::tr("Loaders"));

        p.setPen(QPen(hair, 1.0));
        p.drawLine(QPointF(labelColW + 0.5, 10.0), QPointF(labelColW + 0.5, height() - 10.0));

        struct LoaderInfo {
            const char* name;
            bool directOk;
        };
        static constexpr std::array<LoaderInfo, 5> kLoaders = {{
            {"Vanilla", true},
            {"Fabric", true},
            {"Quilt", true},
            {"Forge", false},
            {"NeoForge", false},
        }};

        const qreal colAreaW = std::max(100.0, width() - labelColW);
        const qreal colW = colAreaW / 5.0;
        const QFont nameFont = makeUiFont(m_tokens, 12, QFont::Medium);
        const QFont subFont = makeUiFont(m_tokens, 11, QFont::Normal);

        for (int i = 0; i < 5; ++i) {
            const qreal colLeft = labelColW + i * colW;
            if (i > 0) {
                p.setPen(QPen(hair, 1.0));
                p.drawLine(QPointF(qRound(colLeft) + 0.5, 10.0), QPointF(qRound(colLeft) + 0.5, height() - 10.0));
            }

            const auto& info = kLoaders[i];
            const QColor dotColor = m_direct ? (info.directOk ? m_tokens.positive : m_tokens.warning) : m_tokens.accent;
            const QString subText = m_direct ? (info.directOk ? QObject::tr("Direct") : QObject::tr("Fallback")) : QObject::tr("Prism Meta");

            const qreal contentLeft = colLeft + 16.0;
            const qreal textLeft = contentLeft + 12.0;
            const qreal textW = std::max(20.0, colW - 28.0);

            drawStatusDot(p, QPointF(contentLeft + 3.0, 20.0), dotColor, 6.0);

            p.setFont(nameFont);
            p.setPen(m_tokens.textPrimary);
            p.drawText(QRectF(textLeft, 11.0, textW, 18.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(nameFont).elidedText(QString::fromLatin1(info.name), Qt::ElideRight, qRound(textW)));

            p.setFont(subFont);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(textLeft, 29.0, textW, 16.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(subFont).elidedText(subText, Qt::ElideRight, qRound(textW)));
        }
    }

   private:
    DesignTokens m_tokens;
    bool m_direct = false;
};

// ---------------------------------------------------------------------------
// FlatButton (header Test button & footer Cancel / Apply / Reset defaults)
// ---------------------------------------------------------------------------
class FlatButton : public QWidget {
   public:
    enum class Variant {
        Neutral,
        Primary,
        Ghost,
    };

    FlatButton(const QString& text, Variant variant, int heightPx, std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_text(text), m_variant(variant), m_onClick(std::move(onClick))
    {
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(heightPx);
        setAttribute(Qt::WA_NoSystemBackground, true);

        m_hoverAnim = new QVariantAnimation(this);
        m_hoverAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_hover = v.toReal();
            update();
        });

        updateMetrics();
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        updateMetrics();
        update();
    }

    void setText(const QString& text)
    {
        if (m_text != text) {
            m_text = text;
            updateMetrics();
            update();
        }
    }

    void setIcon(FaustIcons::Icon icon, int sizePx = 12)
    {
        m_hasIcon = true;
        m_icon = icon;
        m_iconSize = sizePx;
        updateMetrics();
        update();
    }

    void setHorizontalPadding(int padX)
    {
        m_padX = padX;
        updateMetrics();
        update();
    }

    void setEnabledState(bool enabled)
    {
        if (m_enabled != enabled) {
            m_enabled = enabled;
            setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
            if (!enabled) {
                m_pressed = false;
                m_hoverAnim->stop();
                m_hover = 0.0;
            }
            update();
        }
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override
    {
        if (m_enabled) {
            animateHover(1.0);
        }
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        m_pressed = false;
        animateHover(0.0);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (m_enabled && event->button() == Qt::LeftButton) {
            m_pressed = true;
            update();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (m_enabled && event->button() == Qt::LeftButton && m_pressed) {
            m_pressed = false;
            update();
            if (rect().contains(event->position().toPoint()) && m_onClick) {
                m_onClick();
            }
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QFont f = fontForVariant();
        QColor fg = m_tokens.textPrimary;

        if (m_variant == Variant::Primary) {
            const QColor baseBg = m_tokens.isDark ? QColor(QStringLiteral("#F2F3F5")) : m_tokens.accent;
            const QColor hovBg = m_tokens.isDark ? QColor(QStringLiteral("#E2E5E9")) : m_tokens.accent.darker(108);
            const QColor pressBg = m_tokens.isDark ? QColor(QStringLiteral("#D4D8DD")) : m_tokens.accent.darker(115);
            QColor bg = lerpColor(baseBg, hovBg, m_hover);
            if (m_pressed) {
                bg = pressBg;
            }
            p.setPen(Qt::NoPen);
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(rect()), kControlRadius, kControlRadius);
            fg = m_tokens.isDark ? QColor(QStringLiteral("#111316")) : m_tokens.accentText;
        } else if (m_variant == Variant::Neutral) {
            const QColor baseBg = baseRaised(m_tokens);
            const QColor hovBg = lerpColor(baseBg, m_tokens.textPrimary, m_tokens.isDark ? 0.05 : 0.04);
            const QColor pressBg = lerpColor(baseBg, m_tokens.textPrimary, m_tokens.isDark ? 0.09 : 0.07);
            QColor bg = lerpColor(baseBg, hovBg, m_hover);
            if (m_pressed) {
                bg = pressBg;
            }
            const QColor bd = lerpColor(hairColor(m_tokens), hoverHairColor(m_tokens), m_hover);
            p.setBrush(bg);
            p.setPen(QPen(bd, 1.0));
            p.drawRoundedRect(r, kControlRadius, kControlRadius);
            fg = m_tokens.textPrimary;
        } else {
            if (m_hover > 0.005 || m_pressed) {
                const int alpha = m_pressed ? 16 : qRound(10 * m_hover);
                p.setPen(Qt::NoPen);
                p.setBrush(withAlpha(m_tokens.textPrimary, alpha));
                p.drawRoundedRect(QRectF(rect()), kControlRadius, kControlRadius);
            }
            fg = lerpColor(neutralSecondary(m_tokens), m_tokens.textPrimary, m_hover);
        }

        if (!m_enabled) {
            p.setOpacity(0.55);
        }

        const QFontMetrics fm(f);
        p.setFont(f);
        p.setPen(fg);
        if (!m_hasIcon) {
            p.drawText(QRectF(rect()), Qt::AlignCenter, m_text);
            return;
        }

        const qreal gap = 6.0;
        const qreal textW = fm.horizontalAdvance(m_text);
        const qreal totalW = m_iconSize + gap + textW;
        const qreal startX = (width() - totalW) * 0.5;
        const QRectF iconRect(startX, (height() - m_iconSize) * 0.5, m_iconSize, m_iconSize);
        FaustIcons::render(&p, iconRect, m_icon, fg, 1.6);
        p.drawText(QRectF(iconRect.right() + gap, 0.0, textW + 2.0, height()), Qt::AlignLeft | Qt::AlignVCenter, m_text);
    }

   private:
    QFont fontForVariant() const
    {
        return makeUiFont(m_tokens, 12, m_variant == Variant::Ghost ? QFont::Normal : QFont::Medium);
    }

    void animateHover(qreal target)
    {
        const int dur = animDuration(m_tokens, 140);
        m_hoverAnim->stop();
        if (dur <= 0) {
            m_hover = target;
            update();
            return;
        }
        m_hoverAnim->setDuration(dur);
        m_hoverAnim->setStartValue(m_hover);
        m_hoverAnim->setEndValue(target);
        m_hoverAnim->start();
    }

    void updateMetrics()
    {
        const QFont f = fontForVariant();
        const int textW = QFontMetrics(f).horizontalAdvance(m_text);
        const int iconExtra = m_hasIcon ? (m_iconSize + 6) : 0;
        setFixedWidth(m_padX * 2 + iconExtra + textW);
    }

    QString m_text;
    Variant m_variant;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_hasIcon = false;
    FaustIcons::Icon m_icon = FaustIcons::Icon::Refresh;
    int m_iconSize = 12;
    int m_padX = 16;
    bool m_enabled = true;
    bool m_pressed = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// ---------------------------------------------------------------------------
// EndpointTablePanel
// ---------------------------------------------------------------------------
class EndpointTablePanel : public QWidget {
   public:
    explicit EndpointTablePanel(std::function<void()> onTestClick, QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(kHeaderH + kRows * kRowH);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setMouseTracking(true);

        m_testBtn = new FlatButton(QObject::tr("Test"), FlatButton::Variant::Neutral, 28, std::move(onTestClick), this);
        m_testBtn->setIcon(FaustIcons::Icon::Refresh, 12);
        m_testBtn->setHorizontalPadding(12);

        for (int i = 0; i < kEndpointCount; ++i) {
            auto* anim = new QVariantAnimation(this);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            connect(anim, &QVariantAnimation::valueChanged, this, [this, i](const QVariant& v) {
                m_valueAlpha[i] = v.toReal();
                update();
            });
            m_fadeAnims[i] = anim;
            m_valueAlpha[i] = 1.0;
        }
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        m_testBtn->setTokens(tokens);
        positionButton();
        update();
    }

    void setSummary(const QString& text, const QColor& dotColor, int doneCount, bool testing)
    {
        m_summaryText = text;
        m_summaryDot = dotColor;
        m_doneCount = std::clamp(doneCount, 0, kEndpointCount);
        m_testing = testing;
        if (testing) {
            m_hasRunOnce = true;
            m_testBtn->setText(QObject::tr("Testing"));
            m_testBtn->setEnabledState(false);
        } else {
            m_testBtn->setText(m_hasRunOnce ? QObject::tr("Test again") : QObject::tr("Test"));
            m_testBtn->setEnabledState(true);
        }
        positionButton();
        update();
    }

    void setResult(int index, const EndpointResult& res, bool animate)
    {
        if (index < 0 || index >= kEndpointCount) {
            return;
        }
        const auto prev = m_results[index].status;
        const bool wasResolved = (prev == ProbeStatus::Ok || prev == ProbeStatus::Warn || prev == ProbeStatus::Blocked);
        const bool isResolved = (res.status == ProbeStatus::Ok || res.status == ProbeStatus::Warn || res.status == ProbeStatus::Blocked);
        m_results[index] = res;

        auto* anim = m_fadeAnims[index];
        if (isResolved && (!wasResolved || animate)) {
            const int dur = animate ? animDuration(m_tokens, 180) : 0;
            anim->stop();
            if (dur <= 0) {
                m_valueAlpha[index] = 1.0;
            } else {
                m_valueAlpha[index] = 0.0;
                anim->setDuration(dur);
                anim->setStartValue(0.0);
                anim->setEndValue(1.0);
                anim->start();
            }
        } else if (!isResolved) {
            anim->stop();
            m_valueAlpha[index] = 1.0;
        }
        update();
    }

   protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        positionButton();
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const int idx = cellAt(event->position().toPoint());
        if (idx != m_hoveredCell) {
            m_hoveredCell = idx;
            update();
        }
        QWidget::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        if (m_hoveredCell != -1) {
            m_hoveredCell = -1;
            update();
        }
    }

    bool event(QEvent* ev) override
    {
        if (ev->type() == QEvent::ToolTip) {
            auto* he = static_cast<QHelpEvent*>(ev);
            const int idx = cellAt(he->pos());
            if (idx >= 0 && idx < kEndpointCount) {
                QToolTip::showText(he->globalPos(), tooltipFor(idx), this, cellRect(idx).toRect());
            } else {
                QToolTip::hideText();
            }
            return true;
        }
        return QWidget::event(ev);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF outer = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor surface = baseSurface(m_tokens);
        const QColor hair = hairColor(m_tokens);

        QPainterPath clipPath;
        clipPath.addRoundedRect(outer, kPanelRadius, kPanelRadius);

        p.fillPath(clipPath, surface);

        // Header text (h=48, padding 0 16)
        const QFont titleFont = makeUiFont(m_tokens, 13, QFont::Medium);
        const QFontMetrics titleFm(titleFont);
        const QString titleText = QObject::tr("Endpoint status");
        const qreal titleW = titleFm.horizontalAdvance(titleText);

        p.setFont(titleFont);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRectF(16.0, 0.0, titleW + 2.0, kHeaderH), Qt::AlignLeft | Qt::AlignVCenter, titleText);

        const qreal summaryLeft = 16.0 + titleW + 12.0;
        const qreal summaryRight = m_testBtn->x() - 12.0;
        if (summaryRight > summaryLeft + 16.0 && !m_summaryText.isEmpty()) {
            const QColor dotColor = m_summaryDot.isValid() ? m_summaryDot : m_tokens.textMuted;
            drawStatusDot(p, QPointF(summaryLeft + 3.0, kHeaderH * 0.5), dotColor, 6.0);
            const QFont sumFont = makeUiFont(m_tokens, 12, QFont::Normal);
            const qreal sumW = summaryRight - (summaryLeft + 12.0);
            p.setFont(sumFont);
            p.setPen(neutralSecondary(m_tokens));
            p.drawText(QRectF(summaryLeft + 12.0, 0.0, sumW, kHeaderH),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(sumFont).elidedText(m_summaryText, Qt::ElideRight, qRound(sumW)));
        }

        // Body hover + cells clipped to panel radius
        p.save();
        p.setClipPath(clipPath);
        if (m_hoveredCell >= 0 && m_hoveredCell < kEndpointCount) {
            p.fillRect(cellRect(m_hoveredCell), withAlpha(m_tokens.textPrimary, 8));
        }

        // Header bottom hairline
        p.setPen(QPen(hair, 1.0));
        p.drawLine(QPointF(0.0, kHeaderH + 0.5), QPointF(width(), kHeaderH + 0.5));

        // Optional 2px determinate progress rail along header bottom edge only while testing
        if (m_testing) {
            const qreal progress = static_cast<qreal>(m_doneCount) / static_cast<qreal>(kEndpointCount);
            if (progress > 0.0) {
                p.fillRect(QRectF(0.0, kHeaderH - 1.0, width() * progress, 2.0), m_tokens.accent);
            }
        }

        // Center vertical divider
        const qreal midX = qRound(width() * 0.5) + 0.5;
        p.setPen(QPen(hair, 1.0));
        p.drawLine(QPointF(midX, kHeaderH + 1.0), QPointF(midX, height()));

        // Horizontal row dividers between rows only (no divider after last row)
        for (int r = 1; r < kRows; ++r) {
            const qreal y = kHeaderH + r * kRowH + 0.5;
            p.drawLine(QPointF(0.0, y), QPointF(width(), y));
        }
        p.restore();

        // Cell content
        const QFont nameFont = makeUiFont(m_tokens, 12, QFont::Medium);
        const QFontMetrics nameFm(nameFont);
        const QFont hostFont = makeMonoFont(m_tokens, 11, QFont::Normal);
        const QFontMetrics hostFm(hostFont);
        const QFont valFont = makeMonoFont(m_tokens, 11, QFont::Normal);
        const QFontMetrics valFm(valFont);

        const QColor warnText = tonedStatusText(m_tokens.warning, surface, m_tokens.isDark);
        const QColor dangerText = tonedStatusText(m_tokens.danger, surface, m_tokens.isDark);

        for (int i = 0; i < kEndpointCount; ++i) {
            const QRectF cr = cellRect(i);
            const EndpointResult& res = m_results[i];

            QColor dotColor = m_tokens.textMuted;
            QString valText = QStringLiteral("\u2014");
            QColor valColor = m_tokens.textMuted;

            switch (res.status) {
                case ProbeStatus::Idle:
                    dotColor = m_tokens.textMuted;
                    valText = QStringLiteral("\u2014");
                    valColor = m_tokens.textMuted;
                    break;
                case ProbeStatus::Testing:
                    dotColor = m_tokens.accent;
                    valText = QStringLiteral("\u00B7\u00B7\u00B7");
                    valColor = m_tokens.textMuted;
                    break;
                case ProbeStatus::Ok:
                    dotColor = m_tokens.positive;
                    valText = QStringLiteral("%1 ms").arg(std::max<qint64>(1, res.latencyMs));
                    valColor = m_tokens.textPrimary;
                    break;
                case ProbeStatus::Warn:
                    dotColor = m_tokens.warning;
                    valText = QStringLiteral("HTTP %1").arg(res.httpCode);
                    valColor = warnText;
                    break;
                case ProbeStatus::Blocked:
                    dotColor = m_tokens.danger;
                    valText = (res.detail == QStringLiteral("Timeout")) ? QObject::tr("Timeout") : QObject::tr("Blocked");
                    valColor = dangerText;
                    break;
            }

            // Status dot at left + 16
            drawStatusDot(p, QPointF(cr.left() + 19.0, cr.center().y()), dotColor, 6.0);

            // Right value (mono tabular-nums, no pill, no border)
            const qreal valW = valFm.horizontalAdvance(valText);
            const qreal valRight = cr.right() - 16.0;
            p.save();
            p.setOpacity(m_valueAlpha[i]);
            p.setFont(valFont);
            p.setPen(valColor);
            p.drawText(QRectF(valRight - valW - 2.0, cr.top(), valW + 2.0, cr.height()),
                       Qt::AlignRight | Qt::AlignVCenter,
                       valText);
            p.restore();

            // Name & host at left + 30
            const qreal textLeft = cr.left() + 30.0;
            const qreal textW = std::max(24.0, valRight - valW - 12.0 - textLeft);

            p.setFont(nameFont);
            p.setPen(m_tokens.textPrimary);
            p.drawText(QRectF(textLeft, cr.top() + 6.0, textW, 17.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       nameFm.elidedText(QString::fromLatin1(kEndpoints[i].name), Qt::ElideRight, qRound(textW)));

            p.setFont(hostFont);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(textLeft, cr.top() + 23.0, textW, 15.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       hostFm.elidedText(QString::fromLatin1(kEndpoints[i].hostLabel), Qt::ElideRight, qRound(textW)));
        }

        // Crisp 1px outer border drawn last so inner dividers meet cleanly
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(hair, 1.0));
        p.drawRoundedRect(outer, kPanelRadius, kPanelRadius);
    }

   private:
    static constexpr int kHeaderH = 44;
    static constexpr int kRows = 4;
    static constexpr int kRowH = 40;

    void positionButton()
    {
        if (!m_testBtn) {
            return;
        }
        m_testBtn->move(width() - 16 - m_testBtn->width(), (kHeaderH - m_testBtn->height()) / 2);
    }

    QRectF cellRect(int index) const
    {
        const int row = index / 2;
        const int col = index % 2;
        const qreal midX = qRound(width() * 0.5);
        const qreal x = (col == 0) ? 0.0 : midX;
        const qreal w = (col == 0) ? midX : (width() - midX);
        return QRectF(x, kHeaderH + row * kRowH, w, kRowH);
    }

    int cellAt(const QPoint& pos) const
    {
        if (pos.y() < kHeaderH || pos.y() >= kHeaderH + kRows * kRowH || pos.x() < 0 || pos.x() >= width()) {
            return -1;
        }
        const int row = (pos.y() - kHeaderH) / kRowH;
        const int col = (pos.x() < qRound(width() * 0.5)) ? 0 : 1;
        const int idx = row * 2 + col;
        return (idx >= 0 && idx < kEndpointCount) ? idx : -1;
    }

    QString tooltipFor(int index) const
    {
        QString tip = QString::fromLatin1(kEndpoints[index].url);
        const EndpointResult& res = m_results[index];
        if (res.status == ProbeStatus::Ok) {
            tip += QStringLiteral("\nHTTP %1 · %2 ms").arg(res.httpCode).arg(std::max<qint64>(1, res.latencyMs));
        } else if (res.status == ProbeStatus::Warn) {
            tip += QStringLiteral("\nHTTP %1").arg(res.httpCode);
            if (!res.detail.isEmpty()) {
                tip += QStringLiteral(" — ") + res.detail;
            }
        } else if (res.status == ProbeStatus::Blocked) {
            tip += QStringLiteral("\n") + (res.detail.isEmpty() ? QObject::tr("Blocked / Unreachable") : res.detail);
        }
        return tip;
    }

    DesignTokens m_tokens;
    FlatButton* m_testBtn = nullptr;
    QString m_summaryText;
    QColor m_summaryDot;
    int m_doneCount = 0;
    bool m_testing = false;
    bool m_hasRunOnce = false;
    int m_hoveredCell = -1;
    std::array<EndpointResult, kEndpointCount> m_results{};
    std::array<qreal, kEndpointCount> m_valueAlpha{};
    std::array<QVariantAnimation*, kEndpointCount> m_fadeAnims{};
};

// ---------------------------------------------------------------------------
// DrawerContainer & DrawerToggleBar (unified single surfaceSolid container)
// ---------------------------------------------------------------------------
class DrawerContainer : public QWidget {
   public:
    explicit DrawerContainer(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(baseSurface(m_tokens));
        p.setPen(QPen(hairColor(m_tokens), 1.0));
        p.drawRoundedRect(r, kPanelRadius, kPanelRadius);
    }

   private:
    DesignTokens m_tokens;
};

class DrawerToggleBar : public QWidget {
   public:
    explicit DrawerToggleBar(std::function<void()> onToggle, QWidget* parent = nullptr) : QWidget(parent), m_onToggle(std::move(onToggle))
    {
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(44);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_NoSystemBackground, true);

        m_chevronAnim = new QVariantAnimation(this);
        m_chevronAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_chevronAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_chevronDeg = v.toReal();
            update();
        });
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setExpanded(bool expanded, bool animate = true)
    {
        const qreal target = expanded ? 90.0 : 0.0;
        const int dur = animate ? animDuration(m_tokens, 180) : 0;
        m_chevronAnim->stop();
        if (dur <= 0) {
            m_chevronDeg = target;
            update();
            return;
        }
        m_chevronAnim->setDuration(dur);
        m_chevronAnim->setStartValue(m_chevronDeg);
        m_chevronAnim->setEndValue(target);
        m_chevronAnim->start();
    }

    void setBodyOpen(bool open)
    {
        if (m_bodyOpen != open) {
            m_bodyOpen = open;
            update();
        }
    }

    void setCustomCount(int count)
    {
        if (m_customCount != count) {
            m_customCount = count;
            update();
        }
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override
    {
        m_hov = true;
        update();
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        m_hov = false;
        update();
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && m_onToggle) {
            m_onToggle();
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        if (m_hov) {
            QPainterPath path;
            const QRectF r = QRectF(rect()).adjusted(1.0, 1.0, -1.0, m_bodyOpen ? 0.0 : -1.0);
            if (m_bodyOpen) {
                const qreal rad = kPanelRadius - 1.0;
                path.moveTo(r.left(), r.bottom());
                path.lineTo(r.left(), r.top() + rad);
                path.quadTo(r.left(), r.top(), r.left() + rad, r.top());
                path.lineTo(r.right() - rad, r.top());
                path.quadTo(r.right(), r.top(), r.right(), r.top() + rad);
                path.lineTo(r.right(), r.bottom());
                path.closeSubpath();
            } else {
                path.addRoundedRect(r, kPanelRadius - 1.0, kPanelRadius - 1.0);
            }
            p.fillPath(path, withAlpha(m_tokens.textPrimary, 8));
        }

        // Rotating 14x14 ChevronRight (0 -> 90 deg)
        const QRectF chevRect(16.0, (height() - 14.0) * 0.5, 14.0, 14.0);
        p.save();
        p.translate(chevRect.center());
        p.rotate(m_chevronDeg);
        p.translate(-chevRect.center());
        FaustIcons::render(&p, chevRect, FaustIcons::Icon::ChevronRight, neutralSecondary(m_tokens), 1.5);
        p.restore();

        const QFont titleFont = makeUiFont(m_tokens, 13, QFont::Medium);
        const QFontMetrics titleFm(titleFont);
        const QString titleText = QObject::tr("Advanced URLs");
        const qreal titleW = titleFm.horizontalAdvance(titleText);

        p.setFont(titleFont);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRectF(38.0, 0.0, titleW + 2.0, height()), Qt::AlignLeft | Qt::AlignVCenter, titleText);

        if (m_customCount > 0) {
            const QString countText = (m_customCount == 1) ? QObject::tr("1 override") : QObject::tr("%1 overrides").arg(m_customCount);
            const QFont countFont = makeUiFont(m_tokens, 12, QFont::Normal);
            p.setFont(countFont);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(38.0 + titleW + 10.0, 0.0, 140.0, height()), Qt::AlignLeft | Qt::AlignVCenter, countText);
        }

        const QFont hintFont = makeUiFont(m_tokens, 12, QFont::Normal);
        p.setFont(hintFont);
        p.setPen(m_tokens.textMuted);
        p.drawText(QRectF(0.0, 0.0, width() - 16.0, height()),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QObject::tr("Optional mirror or proxy overrides"));
    }

   private:
    std::function<void()> m_onToggle;
    DesignTokens m_tokens;
    bool m_hov = false;
    bool m_bodyOpen = false;
    int m_customCount = 0;
    qreal m_chevronDeg = 0.0;
    QVariantAnimation* m_chevronAnim = nullptr;
};

class DrawerBodyWidget : public QWidget {
   public:
    explicit DrawerBodyWidget(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setPen(QPen(hairColor(m_tokens), 1.0));
        p.drawLine(QPointF(1.0, 0.5), QPointF(width() - 1.0, 0.5));
    }

   private:
    DesignTokens m_tokens;
};

// ---------------------------------------------------------------------------
// FooterBar (pinned below scroll area, bgDeep + 1px top hair divider)
// ---------------------------------------------------------------------------
class FooterBar : public QWidget {
   public:
    explicit FooterBar(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(64);
        setAttribute(Qt::WA_OpaquePaintEvent, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.fillRect(rect(), baseDeep(m_tokens));
        p.setPen(QPen(withAlpha(m_tokens.textPrimary, m_tokens.isDark ? 36 : 28), 1.0));
        p.drawLine(QPointF(0.0, 0.5), QPointF(width(), 0.5));
    }

   private:
    DesignTokens m_tokens;
};

}  // namespace

// ---------------------------------------------------------------------------
// DownloadSourceDialog::State
// ---------------------------------------------------------------------------
struct DownloadSourceDialog::State : public QObject {
    explicit State(QObject* parent) : QObject(parent) {}

    DesignTokens tokens;
    QString selectedMode = QString::fromLatin1(Meta::DirectMojangProvider::kModePrismMeta);
    bool advancedExpanded = false;
    bool autoDiagScheduled = false;

    // Network diagnostics
    QNetworkAccessManager* nam = nullptr;
    quint64 diagGeneration = 0;
    int pendingProbes = 0;
    std::array<EndpointResult, kEndpointCount> results{};
    std::array<QPointer<QNetworkReply>, kEndpointCount> activeReplies{};
    std::array<bool, kEndpointCount> retriedWithGet{};

    // Widgets
    QScrollArea* scrollArea = nullptr;
    QWidget* scrollContent = nullptr;
    HeaderBar* header = nullptr;
    SourceCard* prismCard = nullptr;
    SourceCard* mojangCard = nullptr;
    LoaderMatrixStrip* loaderStrip = nullptr;
    EndpointTablePanel* endpointTable = nullptr;
    DrawerContainer* drawerContainer = nullptr;
    DrawerToggleBar* drawerToggle = nullptr;
    DrawerBodyWidget* drawerBody = nullptr;
    QPropertyAnimation* drawerAnim = nullptr;
    QList<QLabel*> fieldLabels;
    QLineEdit* mojangManifestEdit = nullptr;
    QLineEdit* libraryUrlEdit = nullptr;
    QLineEdit* resourceUrlEdit = nullptr;
    QLineEdit* metaUrlEdit = nullptr;
    FooterBar* footerBar = nullptr;
    FlatButton* resetBtn = nullptr;
    FlatButton* cancelBtn = nullptr;
    FlatButton* applyBtn = nullptr;
};

// ---------------------------------------------------------------------------
// DownloadSourceDialog
// ---------------------------------------------------------------------------
DownloadSourceDialog::DownloadSourceDialog(QWidget* parent) : QDialog(parent), m_state(new State(this))
{
    m_state->tokens = DesignTokens::current();
    setWindowTitle(tr("Download Source"));
    setModal(true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAutoFillBackground(false);

    // Clamp cleanly to screen availableGeometry - 48px
    QScreen* screen = parent && parent->screen() ? parent->screen() : QGuiApplication::primaryScreen();
    const QSize avail = screen ? screen->availableGeometry().size() : QSize(1280, 800);
    const int targetW = std::clamp(kDialogWidth, 720, std::max(720, avail.width() - kScreenMargin));
    const int targetH = std::clamp(kDialogHeight, 520, std::max(520, avail.height() - kScreenMargin));
    resize(targetW, targetH);
    setMinimumSize(std::min(720, targetW), std::min(520, targetH));

    m_state->nam = new QNetworkAccessManager(this);

    auto* settings = APPLICATION->settings();
    const QString savedMode = settings->get("DownloadSourceMode").toString();
    m_state->selectedMode = (savedMode == QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect))
                                ? QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect)
                                : QString::fromLatin1(Meta::DirectMojangProvider::kModePrismMeta);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->viewport()->setAttribute(Qt::WA_OpaquePaintEvent, true);
    scroll->viewport()->installEventFilter(this);
    m_state->scrollArea = scroll;

    auto* content = new QWidget(scroll);
    content->setAutoFillBackground(false);
    m_state->scrollContent = content;

    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(24, 16, 24, 12);
    contentLayout->setSpacing(12);

    // 1. Header bar
    m_state->header = new HeaderBar(content);
    contentLayout->addWidget(m_state->header);

    // 2. Side-by-side Source Selector Cards
    auto* cardsRow = new QHBoxLayout();
    cardsRow->setSpacing(12);

    m_state->prismCard = new SourceCard(
        tr("Prism Launcher Meta"),
        tr("Default"),
        QStringLiteral("meta.prismlauncher.org"),
        {
            tr("All loaders supported"),
            tr("Pre-built ForgeWrapper JSON"),
            tr("Recommended when reachable"),
        },
        [this] { setSelectedMode(QString::fromLatin1(Meta::DirectMojangProvider::kModePrismMeta), true); },
        content);

    m_state->mojangCard = new SourceCard(
        tr("Official Mojang Direct"),
        QString(),
        QStringLiteral("piston-meta.mojang.com"),
        {
            tr("Vanilla, Fabric, and Quilt direct"),
            tr("Auto-fallback to launchermeta.mojang.com"),
            tr("Use when Prism Meta is blocked"),
        },
        [this] { setSelectedMode(QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect), true); },
        content);

    cardsRow->addWidget(m_state->prismCard, 1);
    cardsRow->addWidget(m_state->mojangCard, 1);
    contentLayout->addLayout(cardsRow);

    // 3. Loader Support Strip
    m_state->loaderStrip = new LoaderMatrixStrip(content);
    contentLayout->addWidget(m_state->loaderStrip);

    // 4. Endpoint Status Table
    m_state->endpointTable = new EndpointTablePanel(
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            runDiagnostics();
        },
        content);
    contentLayout->addWidget(m_state->endpointTable);

    // 5. Unified Advanced URLs Drawer
    m_state->drawerContainer = new DrawerContainer(content);
    auto* drawerOuter = new QVBoxLayout(m_state->drawerContainer);
    drawerOuter->setContentsMargins(0, 0, 0, 0);
    drawerOuter->setSpacing(0);

    m_state->drawerToggle = new DrawerToggleBar(
        [this] {
            FaustAudio::play(FaustAudio::Sound::Toggle);
            setAdvancedExpanded(!m_state->advancedExpanded, true);
        },
        m_state->drawerContainer);
    drawerOuter->addWidget(m_state->drawerToggle);

    m_state->drawerBody = new DrawerBodyWidget(m_state->drawerContainer);
    m_state->drawerBody->setMaximumHeight(0);
    m_state->drawerBody->setVisible(false);

    auto* drawerGrid = new QGridLayout(m_state->drawerBody);
    drawerGrid->setContentsMargins(16, 16, 16, 16);
    drawerGrid->setHorizontalSpacing(16);
    drawerGrid->setVerticalSpacing(12);

    auto addUrlField = [this, drawerGrid](int row, int col, const QString& label, const QString& placeholder, const QString& value) -> QLineEdit* {
        auto* fieldBox = new QVBoxLayout();
        fieldBox->setContentsMargins(0, 0, 0, 0);
        fieldBox->setSpacing(4);

        auto* lbl = new QLabel(label, m_state->drawerBody);
        m_state->fieldLabels.append(lbl);

        auto* edit = new QLineEdit(m_state->drawerBody);
        edit->setPlaceholderText(placeholder);
        edit->setText(value);
        edit->setClearButtonEnabled(true);
        edit->setFixedHeight(32);
        connect(edit, &QLineEdit::textChanged, this, [this] { updateAdvancedCustomCount(); });

        fieldBox->addWidget(lbl);
        fieldBox->addWidget(edit);
        drawerGrid->addLayout(fieldBox, row, col);
        return edit;
    };

    m_state->mojangManifestEdit = addUrlField(0,
                                              0,
                                              tr("Mojang manifest URL"),
                                              QString::fromLatin1(Meta::DirectMojangProvider::kDefaultManifestUrl),
                                              settings->get("MojangManifestURLOverride").toString());
    m_state->libraryUrlEdit = addUrlField(0, 1, tr("Libraries URL"), BuildConfig.LIBRARY_BASE, settings->get("LibraryURLOverride").toString());
    m_state->resourceUrlEdit = addUrlField(1, 0, tr("Assets URL"), BuildConfig.DEFAULT_RESOURCE_BASE, settings->get("ResourceURLOverride").toString());
    m_state->metaUrlEdit = addUrlField(1, 1, tr("Prism Meta URL"), BuildConfig.META_URL, settings->get("MetaURLOverride").toString());

    drawerOuter->addWidget(m_state->drawerBody);
    contentLayout->addWidget(m_state->drawerContainer);
    contentLayout->addStretch(1);

    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    m_state->drawerAnim = new QPropertyAnimation(m_state->drawerBody, "maximumHeight", this);
    m_state->drawerAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_state->drawerAnim, &QPropertyAnimation::finished, this, [this] {
        if (!m_state->advancedExpanded) {
            m_state->drawerBody->setVisible(false);
            m_state->drawerToggle->setBodyOpen(false);
        } else {
            m_state->drawerBody->setMaximumHeight(QWIDGETSIZE_MAX);
        }
    });

    // 6. Pinned Footer Bar
    m_state->footerBar = new FooterBar(this);
    auto* footerLayout = new QHBoxLayout(m_state->footerBar);
    footerLayout->setContentsMargins(24, 16, 24, 16);
    footerLayout->setSpacing(8);

    m_state->resetBtn = new FlatButton(tr("Reset defaults"), FlatButton::Variant::Ghost, 32, [this] { resetDefaults(); }, m_state->footerBar);
    m_state->resetBtn->setHorizontalPadding(10);

    m_state->cancelBtn = new FlatButton(
        tr("Cancel"),
        FlatButton::Variant::Neutral,
        32,
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            reject();
        },
        m_state->footerBar);
    m_state->cancelBtn->setHorizontalPadding(16);

    m_state->applyBtn = new FlatButton(tr("Apply"), FlatButton::Variant::Primary, 32, [this] { applyAndSave(); }, m_state->footerBar);
    m_state->applyBtn->setHorizontalPadding(18);

    footerLayout->addWidget(m_state->resetBtn);
    footerLayout->addStretch(1);
    footerLayout->addWidget(m_state->cancelBtn);
    footerLayout->addWidget(m_state->applyBtn);
    root->addWidget(m_state->footerBar, 0);

    applyTokens(m_state->tokens);
    setSelectedMode(m_state->selectedMode, false);
    updateAdvancedCustomCount();
    updateRecommendationBadge();
    updateSourceCardStatuses();
}

void DownloadSourceDialog::applyTokens(const DesignTokens& tokens)
{
    m_state->tokens = tokens;
    m_state->header->setTokens(tokens);
    m_state->prismCard->setTokens(tokens);
    m_state->mojangCard->setTokens(tokens);
    m_state->loaderStrip->setTokens(tokens);
    m_state->endpointTable->setTokens(tokens);
    m_state->drawerContainer->setTokens(tokens);
    m_state->drawerToggle->setTokens(tokens);
    m_state->drawerBody->setTokens(tokens);
    m_state->footerBar->setTokens(tokens);
    m_state->resetBtn->setTokens(tokens);
    m_state->cancelBtn->setTokens(tokens);
    m_state->applyBtn->setTokens(tokens);

    const QFont lblFont = makeUiFont(tokens, 12, QFont::Medium);
    for (QLabel* lbl : m_state->fieldLabels) {
        lbl->setFont(lblFont);
        lbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(neutralSecondary(tokens).name(QColor::HexArgb)));
    }

    const QColor inputBg = baseDeep(tokens);
    const QColor hair = hairColor(tokens);
    const QString editStyle = QStringLiteral(
                                  "QLineEdit {"
                                  "  background: %1;"
                                  "  color: %2;"
                                  "  border: 1px solid %3;"
                                  "  border-radius: 8px;"
                                  "  padding: 0 10px;"
                                  "  selection-background-color: %4;"
                                  "  selection-color: %5;"
                                  "}"
                                  "QLineEdit:focus {"
                                  "  border: 1px solid %4;"
                                  "}")
                                  .arg(inputBg.name(), tokens.textPrimary.name(), cssRgba(hair), tokens.accent.name(), tokens.accentText.name());

    const QFont monoFont = makeMonoFont(tokens, 12, QFont::Normal);
    for (QLineEdit* edit : {m_state->mojangManifestEdit, m_state->libraryUrlEdit, m_state->resourceUrlEdit, m_state->metaUrlEdit}) {
        edit->setFont(monoFont);
        edit->setStyleSheet(editStyle);
    }

    const QColor handle = withAlpha(tokens.textMuted, tokens.isDark ? 72 : 84);
    const QColor handleHov = withAlpha(neutralSecondary(tokens), tokens.isDark ? 120 : 130);
    const QString scrollStyle = QStringLiteral(
                                    "QScrollArea { background: transparent; border: none; }"
                                    "QScrollBar:vertical { background: transparent; width: 7px; margin: 4px 2px; }"
                                    "QScrollBar::handle:vertical { background: %1; border-radius: 3px; min-height: 28px; }"
                                    "QScrollBar::handle:vertical:hover { background: %2; }"
                                    "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
                                    "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }")
                                    .arg(cssRgba(handle), cssRgba(handleHov));
    m_state->scrollArea->setStyleSheet(scrollStyle);

    updateRecommendationBadge();

    if (testAttribute(Qt::WA_WState_Created)) {
        DwmTitleBar::apply(this, baseDeep(tokens), tokens.textPrimary, tokens.isDark);
    }

    update();
}

void DownloadSourceDialog::setSelectedMode(const QString& mode, bool playSound)
{
    const bool isDirect = (mode == QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect));
    m_state->selectedMode = isDirect ? QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect)
                                     : QString::fromLatin1(Meta::DirectMojangProvider::kModePrismMeta);
    if (playSound) {
        FaustAudio::play(FaustAudio::Sound::Click);
    }
    m_state->prismCard->setSelected(!isDirect, playSound);
    m_state->mojangCard->setSelected(isDirect, playSound);
    updateActiveBadges();
}

void DownloadSourceDialog::updateActiveBadges()
{
    const bool isDirect = (m_state->selectedMode == QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect));
    m_state->header->setActiveMode(isDirect);
    m_state->loaderStrip->setDirectMode(isDirect);
}

void DownloadSourceDialog::updateAdvancedCustomCount()
{
    int count = 0;
    for (const QLineEdit* edit : {m_state->mojangManifestEdit, m_state->libraryUrlEdit, m_state->resourceUrlEdit, m_state->metaUrlEdit}) {
        if (edit && !edit->text().trimmed().isEmpty()) {
            ++count;
        }
    }
    m_state->drawerToggle->setCustomCount(count);
}

void DownloadSourceDialog::setAdvancedExpanded(bool expanded, bool animate)
{
    m_state->advancedExpanded = expanded;
    m_state->drawerToggle->setExpanded(expanded, animate);
    m_state->drawerAnim->stop();

    if (expanded) {
        m_state->drawerBody->setVisible(true);
        m_state->drawerToggle->setBodyOpen(true);
    }

    const int targetH = expanded ? (m_state->drawerBody->layout() ? (m_state->drawerBody->layout()->activate(), m_state->drawerBody->sizeHint().height())
                                                                  : m_state->drawerBody->sizeHint().height())
                                 : 0;
    const int dur = animate ? animDuration(m_state->tokens, 180) : 0;

    if (dur <= 0) {
        m_state->drawerBody->setMaximumHeight(expanded ? QWIDGETSIZE_MAX : 0);
        m_state->drawerBody->setVisible(expanded);
        m_state->drawerToggle->setBodyOpen(expanded);
        if (expanded && m_state->scrollArea && m_state->scrollArea->verticalScrollBar()) {
            if (auto* lay = m_state->scrollContent ? m_state->scrollContent->layout() : nullptr) {
                lay->activate();
            }
            if (m_state->scrollContent) {
                m_state->scrollContent->adjustSize();
            }
            QTimer::singleShot(0, this, [this] {
                if (m_state->advancedExpanded && m_state->scrollArea && m_state->scrollArea->verticalScrollBar()) {
                    m_state->scrollArea->verticalScrollBar()->setValue(m_state->scrollArea->verticalScrollBar()->maximum());
                }
            });
        }
        return;
    }

    m_state->drawerAnim->setDuration(dur);
    m_state->drawerAnim->setStartValue(m_state->drawerBody->isVisible() ? m_state->drawerBody->height() : 0);
    m_state->drawerAnim->setEndValue(targetH);
    if (expanded) {
        QTimer::singleShot(dur + 16, this, [this, dur] {
            if (m_state->advancedExpanded && m_state->scrollArea && m_state->scrollArea->verticalScrollBar()) {
                auto* vb = m_state->scrollArea->verticalScrollBar();
                auto* scrollAnim = new QPropertyAnimation(vb, "value", this);
                scrollAnim->setDuration(dur);
                scrollAnim->setEasingCurve(QEasingCurve::OutCubic);
                scrollAnim->setStartValue(vb->value());
                scrollAnim->setEndValue(vb->maximum());
                scrollAnim->start(QAbstractAnimation::DeleteWhenStopped);
            }
        });
    }
    m_state->drawerAnim->start();
}

void DownloadSourceDialog::runDiagnostics()
{
    ++m_state->diagGeneration;
    const quint64 gen = m_state->diagGeneration;
    for (int i = 0; i < kEndpointCount; ++i) {
        if (m_state->activeReplies[i]) {
            m_state->activeReplies[i]->disconnect(this);
            m_state->activeReplies[i]->abort();
            m_state->activeReplies[i]->deleteLater();
            m_state->activeReplies[i].clear();
        }
        m_state->retriedWithGet[i] = false;
        EndpointResult pending;
        pending.status = ProbeStatus::Testing;
        m_state->results[i] = pending;
        m_state->endpointTable->setResult(i, pending, false);
    }

    m_state->pendingProbes = kEndpointCount;
    updateRecommendationBadge();
    updateSourceCardStatuses();

    struct ProbeLauncher {
        DownloadSourceDialog* dlg = nullptr;
        State* state = nullptr;
        quint64 gen = 0;

        void finalize(int index, const EndpointResult& res) const
        {
            if (gen != state->diagGeneration) {
                return;
            }
            if (state->results[index].status != ProbeStatus::Testing) {
                return;
            }
            state->results[index] = res;
            state->endpointTable->setResult(index, res, true);
            if (state->activeReplies[index]) {
                state->activeReplies[index].clear();
            }
            state->pendingProbes = std::max(0, state->pendingProbes - 1);
            dlg->updateRecommendationBadge();
            dlg->updateSourceCardStatuses();
        }

        void start(int index, bool useGet) const
        {
            if (gen != state->diagGeneration) {
                return;
            }

            const QUrl url(QString::fromLatin1(kEndpoints[index].url));
            QNetworkRequest req(url);
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            req.setTransferTimeout(kDiagTimeoutMs);
            const QString ua = BuildConfig.USER_AGENT.isEmpty() ? QStringLiteral("PrismLauncher-Faust/1.0") : BuildConfig.USER_AGENT;
            req.setRawHeader("User-Agent", ua.toUtf8());
            if (useGet) {
                req.setRawHeader("Range", "bytes=0-0");
            }

            auto timer = std::make_shared<QElapsedTimer>();
            timer->start();

            QNetworkReply* rawReply = useGet ? state->nam->get(req) : state->nam->head(req);
            QPointer<QNetworkReply> reply(rawReply);
            state->activeReplies[index] = reply;

            auto settled = std::make_shared<bool>(false);
            const ProbeLauncher self = *this;

            QTimer::singleShot(kDiagTimeoutMs, dlg, [self, index, reply, settled] {
                if (self.gen != self.state->diagGeneration || *settled) {
                    return;
                }
                *settled = true;
                if (reply) {
                    reply->abort();
                    reply->deleteLater();
                }
                EndpointResult res;
                res.status = ProbeStatus::Blocked;
                res.detail = QStringLiteral("Timeout");
                self.finalize(index, res);
            });

            if (useGet) {
                QObject::connect(reply.data(), &QNetworkReply::metaDataChanged, dlg, [self, index, reply, timer, settled] {
                    if (self.gen != self.state->diagGeneration || *settled || !reply) {
                        return;
                    }
                    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    if (code <= 0) {
                        return;
                    }
                    *settled = true;
                    EndpointResult res;
                    res.httpCode = code;
                    res.latencyMs = timer->elapsed();
                    if (code >= 200 && code <= 399) {
                        res.status = ProbeStatus::Ok;
                    } else {
                        res.status = ProbeStatus::Warn;
                        res.detail = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
                    }
                    reply->abort();
                    reply->deleteLater();
                    self.finalize(index, res);
                });
            }

            QObject::connect(reply.data(), &QNetworkReply::finished, dlg, [self, index, useGet, reply, timer, settled] {
                if (self.gen != self.state->diagGeneration || *settled || !reply) {
                    if (reply) {
                        reply->deleteLater();
                    }
                    return;
                }
                const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const qint64 elapsed = timer->elapsed();
                const auto netErr = reply->error();
                const QString errStr = reply->errorString();
                const QString reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
                reply->deleteLater();

                if (!useGet && !self.state->retriedWithGet[index] && (code == 405 || code == 501)) {
                    self.state->retriedWithGet[index] = true;
                    self.start(index, true);
                    return;
                }

                *settled = true;
                EndpointResult res;
                res.httpCode = code;
                res.latencyMs = elapsed;

                if (code >= 200 && code <= 399) {
                    res.status = ProbeStatus::Ok;
                } else if (code >= 400) {
                    res.status = ProbeStatus::Warn;
                    res.detail = reason.isEmpty() ? errStr : reason;
                } else if (netErr == QNetworkReply::OperationCanceledError || netErr == QNetworkReply::TimeoutError) {
                    res.status = ProbeStatus::Blocked;
                    res.detail = QStringLiteral("Timeout");
                } else {
                    res.status = ProbeStatus::Blocked;
                    res.detail = errStr;
                }
                self.finalize(index, res);
            });
        }
    };

    const ProbeLauncher launcher{this, m_state, gen};
    for (int i = 0; i < kEndpointCount; ++i) {
        launcher.start(i, false);
    }
}

void DownloadSourceDialog::updateRecommendationBadge()
{
    const DesignTokens& t = m_state->tokens;
    if (m_state->pendingProbes > 0) {
        const int done = kEndpointCount - m_state->pendingProbes;
        m_state->endpointTable->setSummary(tr("Checking %1 of %2").arg(done).arg(kEndpointCount), t.accent, done, true);
        return;
    }

    int okCount = 0;
    int idleCount = 0;
    for (const auto& r : m_state->results) {
        if (r.status == ProbeStatus::Ok) {
            ++okCount;
        } else if (r.status == ProbeStatus::Idle) {
            ++idleCount;
        }
    }
    if (idleCount == kEndpointCount) {
        m_state->endpointTable->setSummary(tr("Not checked"), t.textMuted, 0, false);
        return;
    }

    const bool prismOk = (m_state->results[EpPrismMeta].status == ProbeStatus::Ok);
    const bool mojangOk = (m_state->results[EpPistonMeta].status == ProbeStatus::Ok || m_state->results[EpLauncherMeta].status == ProbeStatus::Ok);
    const bool libsOk = (m_state->results[EpLibraries].status == ProbeStatus::Ok);

    if (okCount == kEndpointCount) {
        m_state->endpointTable->setSummary(tr("%1 of %2 reachable").arg(kEndpointCount).arg(kEndpointCount), t.positive, kEndpointCount, false);
    } else if (!prismOk && mojangOk && libsOk) {
        m_state->endpointTable->setSummary(tr("%1 of %2 reachable · Mojang Direct ready").arg(okCount).arg(kEndpointCount),
                                           t.warning,
                                           okCount,
                                           false);
    } else {
        m_state->endpointTable->setSummary(tr("%1 of %2 reachable").arg(okCount).arg(kEndpointCount),
                                           okCount > 0 ? t.warning : t.danger,
                                           okCount,
                                           false);
    }
}

void DownloadSourceDialog::updateSourceCardStatuses()
{
    const auto& prismRes = m_state->results[EpPrismMeta];
    if (prismRes.status == ProbeStatus::Idle) {
        m_state->prismCard->setStatusSummary(tr("Not tested"), QString(), ProbeStatus::Idle);
    } else if (prismRes.status == ProbeStatus::Testing) {
        m_state->prismCard->setStatusSummary(tr("Checking"), QString(), ProbeStatus::Testing);
    } else if (prismRes.status == ProbeStatus::Ok) {
        m_state->prismCard->setStatusSummary(tr("Reachable"),
                                             QStringLiteral("%1 ms").arg(std::max<qint64>(1, prismRes.latencyMs)),
                                             ProbeStatus::Ok);
    } else if (prismRes.status == ProbeStatus::Warn) {
        const QString lat = prismRes.latencyMs > 0 ? QStringLiteral("%1 ms").arg(std::max<qint64>(1, prismRes.latencyMs)) : QString();
        m_state->prismCard->setStatusSummary(tr("HTTP %1").arg(prismRes.httpCode), lat, ProbeStatus::Warn);
    } else {
        m_state->prismCard->setStatusSummary(prismRes.detail == QStringLiteral("Timeout") ? tr("Timed out") : tr("Unreachable"),
                                             QString(),
                                             ProbeStatus::Blocked);
    }

    const auto& piston = m_state->results[EpPistonMeta];
    const auto& launcher = m_state->results[EpLauncherMeta];
    const auto& libs = m_state->results[EpLibraries];
    if (piston.status == ProbeStatus::Idle && launcher.status == ProbeStatus::Idle && libs.status == ProbeStatus::Idle) {
        m_state->mojangCard->setStatusSummary(tr("Not tested"), QString(), ProbeStatus::Idle);
    } else if (piston.status == ProbeStatus::Testing || launcher.status == ProbeStatus::Testing || libs.status == ProbeStatus::Testing) {
        m_state->mojangCard->setStatusSummary(tr("Checking"), QString(), ProbeStatus::Testing);
    } else if ((piston.status == ProbeStatus::Ok || launcher.status == ProbeStatus::Ok) && libs.status == ProbeStatus::Ok) {
        qint64 bestMs = (piston.status == ProbeStatus::Ok) ? piston.latencyMs : launcher.latencyMs;
        if (piston.status == ProbeStatus::Ok && launcher.status == ProbeStatus::Ok) {
            bestMs = std::min(piston.latencyMs, launcher.latencyMs);
        }
        m_state->mojangCard->setStatusSummary(tr("Ready"), QStringLiteral("%1 ms").arg(std::max<qint64>(1, bestMs)), ProbeStatus::Ok);
    } else if (piston.status == ProbeStatus::Ok || launcher.status == ProbeStatus::Ok || libs.status == ProbeStatus::Ok) {
        QString lat;
        if (piston.status == ProbeStatus::Ok && launcher.status == ProbeStatus::Ok) {
            lat = QStringLiteral("%1 ms").arg(std::max<qint64>(1, std::min(piston.latencyMs, launcher.latencyMs)));
        } else if (piston.status == ProbeStatus::Ok) {
            lat = QStringLiteral("%1 ms").arg(std::max<qint64>(1, piston.latencyMs));
        } else if (launcher.status == ProbeStatus::Ok) {
            lat = QStringLiteral("%1 ms").arg(std::max<qint64>(1, launcher.latencyMs));
        }
        m_state->mojangCard->setStatusSummary(tr("Partial"), lat, ProbeStatus::Warn);
    } else {
        const bool allTimeout = (piston.detail == QStringLiteral("Timeout") && launcher.detail == QStringLiteral("Timeout") &&
                                 libs.detail == QStringLiteral("Timeout"));
        m_state->mojangCard->setStatusSummary(allTimeout ? tr("Timed out") : tr("Unreachable"), QString(), ProbeStatus::Blocked);
    }
}

void DownloadSourceDialog::startBackgroundAnim()
{
    // Flat backdrop — no looping background animation.
}

void DownloadSourceDialog::stopBackgroundAnim()
{
    // Flat backdrop — no looping background animation.
}

void DownloadSourceDialog::paintBackdrop(QPainter& p, const QSize& size, const QPoint& originOffset)
{
    Q_UNUSED(originOffset);
    p.fillRect(QRect(QPoint(0, 0), size), baseDeep(m_state->tokens));
}

void DownloadSourceDialog::paintEvent(QPaintEvent* /*event*/)
{
    QPainter p(this);
    paintBackdrop(p, size(), QPoint(0, 0));
}

bool DownloadSourceDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (m_state->scrollArea && watched == m_state->scrollArea->viewport() && event->type() == QEvent::Paint) {
        QWidget* vp = m_state->scrollArea->viewport();
        QPainter p(vp);
        paintBackdrop(p, vp->size(), QPoint(0, 0));
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void DownloadSourceDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    applyTokens(DesignTokens::current());
    DwmTitleBar::apply(this, baseDeep(m_state->tokens), m_state->tokens.textPrimary, m_state->tokens.isDark);

    if (!m_state->autoDiagScheduled) {
        m_state->autoDiagScheduled = true;
        QTimer::singleShot(180, this, [this] {
            if (isVisible()) {
                runDiagnostics();
            }
        });
    }
}

void DownloadSourceDialog::hideEvent(QHideEvent* event)
{
    QDialog::hideEvent(event);
}

void DownloadSourceDialog::closeEvent(QCloseEvent* event)
{
    ++m_state->diagGeneration;
    for (int i = 0; i < kEndpointCount; ++i) {
        if (m_state->activeReplies[i]) {
            m_state->activeReplies[i]->disconnect(this);
            m_state->activeReplies[i]->abort();
            m_state->activeReplies[i]->deleteLater();
            m_state->activeReplies[i].clear();
        }
    }
    QDialog::closeEvent(event);
}

void DownloadSourceDialog::resetDefaults()
{
    FaustAudio::play(FaustAudio::Sound::Click);
    setSelectedMode(QString::fromLatin1(Meta::DirectMojangProvider::kModePrismMeta), false);
    m_state->mojangManifestEdit->clear();
    m_state->libraryUrlEdit->clear();
    m_state->resourceUrlEdit->clear();
    m_state->metaUrlEdit->clear();
    updateAdvancedCustomCount();
}

void DownloadSourceDialog::applyAndSave()
{
    auto* s = APPLICATION->settings();

    const QString rawPrevMode = s->get("DownloadSourceMode").toString();
    const QString previousMode = (rawPrevMode == QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect))
                                     ? QString::fromLatin1(Meta::DirectMojangProvider::kModeMojangDirect)
                                     : QString::fromLatin1(Meta::DirectMojangProvider::kModePrismMeta);
    const QString newMode = m_state->selectedMode;

    const QString manifestUrl = normalizeOverrideUrl(m_state->mojangManifestEdit->text(), false);
    const QString libraryUrl = normalizeOverrideUrl(m_state->libraryUrlEdit->text(), true);
    const QString resourceUrl = normalizeOverrideUrl(m_state->resourceUrlEdit->text(), true);
    const QString metaUrl = normalizeOverrideUrl(m_state->metaUrlEdit->text(), true);

    s->set("DownloadSourceMode", newMode);
    s->set("MojangManifestURLOverride", manifestUrl);
    s->set("LibraryURLOverride", libraryUrl);
    s->set("ResourceURLOverride", resourceUrl);
    s->set("MetaURLOverride", metaUrl);

    m_modeChanged = (previousMode != newMode);
    if (m_modeChanged) {
        Meta::DirectMojangProvider::clearMemoryCache();
        if (auto* metadataIndex = APPLICATION->metadataIndex()) {
            metadataIndex->resetLoadStatus();
            for (const auto& list : metadataIndex->lists()) {
                if (list) {
                    list->resetLoadStatus();
                }
            }
        }
    }

    FaustAudio::play(FaustAudio::Sound::Success);
    accept();
}
