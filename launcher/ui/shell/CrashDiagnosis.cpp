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

#include "CrashDiagnosis.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <algorithm>

#include "minecraft/MinecraftInstance.h"

namespace {

constexpr qint64 kMaxReadBytes = 128 * 1024;  // 128 KB safe cap, never blocks UI

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

QString readTextSafely(const QString& path, bool fromEnd)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const qint64 size = file.size();
    if (fromEnd && size > kMaxReadBytes) {
        file.seek(size - kMaxReadBytes);
    }
    const QByteArray bytes = file.read(kMaxReadBytes);
    return QString::fromUtf8(bytes);
}

QString javaReleaseForClassVersion(int majorVersion)
{
    if (majorVersion >= 45 && majorVersion <= 48) {
        return QStringLiteral("Java 1.%1").arg(majorVersion - 44);
    }
    if (majorVersion >= 49) {
        return QStringLiteral("Java %1").arg(majorVersion - 44);
    }
    return {};
}

QString firstMatchingLine(const QStringList& lines, const QRegularExpression& rx)
{
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();
        if (!line.isEmpty() && rx.match(line).hasMatch()) {
            return line.left(200);
        }
    }
    return {};
}

QString buildExcerpt(const QStringList& lines, const QString& anchorLine)
{
    if (lines.isEmpty()) {
        return {};
    }
    int idx = -1;
    if (!anchorLine.isEmpty()) {
        for (int i = 0; i < lines.size(); ++i) {
            if (lines[i].contains(anchorLine.left(64))) {
                idx = i;
                break;
            }
        }
    }
    const int start = (idx >= 0) ? std::max(0, idx - 2) : 0;
    const int end = std::min(static_cast<int>(lines.size()), start + 14);
    QStringList slice;
    for (int i = start; i < end; ++i) {
        slice.append(lines[i]);
    }
    return slice.join(QLatin1Char('\n')).left(1600);
}

class AlertIconBadge : public QWidget {
   public:
    explicit AlertIconBadge(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedSize(36, 36);
        setAutoFillBackground(false);
    }

    void setAccentColor(const QColor& color)
    {
        m_color = color;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = rect().adjusted(1.0, 1.0, -1.0, -1.0);
        p.setPen(QPen(withAlpha(m_color, 110), 1.0));
        p.setBrush(withAlpha(m_color, 34));
        p.drawRoundedRect(r, 10.0, 10.0);

        // Crisp vector warning triangle + exclamation
        QPainterPath tri;
        tri.moveTo(18.0, 9.5);
        tri.lineTo(26.5, 25.0);
        tri.lineTo(9.5, 25.0);
        tri.closeSubpath();

        QPen stroke(m_color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(stroke);
        p.setBrush(Qt::NoBrush);
        p.drawPath(tri);

        p.drawLine(QPointF(18.0, 15.0), QPointF(18.0, 19.6));
        p.setPen(Qt::NoPen);
        p.setBrush(m_color);
        p.drawEllipse(QPointF(18.0, 22.4), 1.15, 1.15);
    }

   private:
    QColor m_color = QColor(QStringLiteral("#EF4444"));
};

}  // namespace

namespace CrashAnalyzer {

CrashReportInfo analyzeInstance(MinecraftInstance* inst)
{
    CrashReportInfo info;
    if (!inst) {
        return info;
    }

    const DesignTokens& tokens = DesignTokens::current();
    const QColor dangerColor = tokens.danger.isValid() ? tokens.danger : QColor(QStringLiteral("#EF4444"));
    const QColor warningColor = tokens.warning.isValid() ? tokens.warning : QColor(QStringLiteral("#F59E0B"));

    const QString gameRoot = inst->gameRoot();
    if (gameRoot.isEmpty()) {
        return info;
    }

    QString targetPath;
    bool isCrashFile = false;

    const QDir crashDir(QDir(gameRoot).filePath(QStringLiteral("crash-reports")));
    if (crashDir.exists()) {
        const QFileInfoList files = crashDir.entryInfoList(
            { QStringLiteral("crash-*.txt") }, QDir::Files | QDir::Readable, QDir::Time);
        if (!files.isEmpty()) {
            targetPath = files.first().absoluteFilePath();
            isCrashFile = true;
        }
    }

    if (targetPath.isEmpty()) {
        const QString latestLog = QDir(gameRoot).filePath(QStringLiteral("logs/latest.log"));
        if (QFileInfo::exists(latestLog)) {
            targetPath = latestLog;
        }
    }

    if (targetPath.isEmpty()) {
        return info;
    }

    const QString content = readTextSafely(targetPath, !isCrashFile);
    if (content.isEmpty()) {
        return info;
    }

    const QStringList lines = content.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    info.logPath = targetPath;

    static const QRegularExpression rxOom(
        QStringLiteral("OutOfMemoryError|Java heap space|GC overhead limit exceeded"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxJavaMismatch(
        QStringLiteral("UnsupportedClassVersionError|class file version\\s*(\\d+)|compiled by a more recent version of the Java Runtime"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxModConflict(
        QStringLiteral("ModResolutionException|MixinApplyError|MixinTransformerError|Missing or unsupported mandatory dependencies|"
                       "Incompatible mod set|Could not find required mod|Failure message:"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxGraphics(
        QStringLiteral("Pixel format not accelerated|GLFW error|nvoglv|atio6axx|igxelpicd|EXCEPTION_ACCESS_VIOLATION"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxCorrupt(
        QStringLiteral("ZipException|MalformedInputException|Invalid CEN header|ChunkIOException"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxGenericCrash(
        QStringLiteral("Caused by:|Description:|---- Minecraft Crash Report ----|\\bException\\b|\\bError\\b"),
        QRegularExpression::CaseInsensitiveOption);

    // 1. Out of Memory
    if (rxOom.match(content).hasMatch()) {
        info.valid = true;
        info.category = QObject::tr("Out of Memory");
        info.title = QObject::tr("Minecraft ran out of memory");
        info.explanation = QObject::tr(
            "This instance hit its allocated RAM ceiling while loading or playing. Boost memory by 2 GB and try launching again.");
        info.detailLine = firstMatchingLine(lines, rxOom);
        info.canBoostRam = true;
        info.canOpenMods = false;
        info.severityColor = warningColor;
        info.excerpt = buildExcerpt(lines, info.detailLine);
        return info;
    }

    // 2. Java Version Mismatch
    const QRegularExpressionMatch javaMatch = rxJavaMismatch.match(content);
    if (javaMatch.hasMatch()) {
        info.valid = true;
        info.category = QObject::tr("Java Version Mismatch");
        info.title = QObject::tr("Incompatible Java runtime detected");
        QString hint;
        const int classVer = javaMatch.captured(1).toInt();
        if (classVer > 0) {
            const QString reqJava = javaReleaseForClassVersion(classVer);
            if (!reqJava.isEmpty()) {
                hint = QObject::tr(" A mod or Minecraft version here requires %1 or newer.").arg(reqJava);
            }
        }
        info.explanation = QObject::tr(
            "The selected Java version cannot load one of the compiled classes in this instance.%1 Switch Java in instance settings.")
                               .arg(hint);
        info.detailLine = firstMatchingLine(lines, rxJavaMismatch);
        info.canBoostRam = false;
        info.canOpenMods = false;
        info.severityColor = warningColor;
        info.excerpt = buildExcerpt(lines, info.detailLine);
        return info;
    }

    // 3. Mod / Dependency / Mixin Conflict
    if (rxModConflict.match(content).hasMatch()) {
        info.valid = true;
        info.category = QObject::tr("Mod Conflict");
        info.title = QObject::tr("A mod conflict or missing dependency stopped launch");
        info.explanation = QObject::tr(
            "One or more mods could not load cleanly together. Open the Mods list to disable the offending mod or install its required dependency.");
        info.detailLine = firstMatchingLine(lines, rxModConflict);
        info.canBoostRam = false;
        info.canOpenMods = true;
        info.severityColor = dangerColor;
        info.excerpt = buildExcerpt(lines, info.detailLine);
        return info;
    }

    // 4. Graphics / Driver / OpenGL
    if (rxGraphics.match(content).hasMatch()) {
        info.valid = true;
        info.category = QObject::tr("Graphics / Driver");
        info.title = QObject::tr("Graphics driver or OpenGL crash");
        info.explanation = QObject::tr(
            "The crash occurred inside the graphics stack or native driver. Update your GPU driver and confirm Minecraft is using the dedicated GPU.");
        info.detailLine = firstMatchingLine(lines, rxGraphics);
        info.canBoostRam = false;
        info.canOpenMods = false;
        info.severityColor = dangerColor;
        info.excerpt = buildExcerpt(lines, info.detailLine);
        return info;
    }

    // 5. Corrupted File / Archive / World
    if (rxCorrupt.match(content).hasMatch()) {
        info.valid = true;
        info.category = QObject::tr("World / File");
        info.title = QObject::tr("Corrupted archive or world file detected");
        info.explanation = QObject::tr(
            "A mod jar, resource pack, or chunk file could not be parsed. Re-download the flagged file or restore your latest backup.");
        info.detailLine = firstMatchingLine(lines, rxCorrupt);
        info.canBoostRam = false;
        info.canOpenMods = true;
        info.severityColor = warningColor;
        info.excerpt = buildExcerpt(lines, info.detailLine);
        return info;
    }

    // 6. Generic Crash (only if we have a crash-*.txt file OR the instance is flagged crashed)
    if (isCrashFile || inst->hasCrashed()) {
        static const QRegularExpression rxDetail(
            QStringLiteral("^(Caused by:|Description:|.*\\b(Exception|Error)\\b:)"), QRegularExpression::CaseInsensitiveOption);
        QString detail = firstMatchingLine(lines, rxDetail);
        if (detail.isEmpty()) {
            detail = firstMatchingLine(lines, rxGenericCrash);
        }
        info.valid = true;
        info.category = QObject::tr("Crash");
        info.title = QObject::tr("Last session ended unexpectedly");
        info.explanation = QObject::tr(
            "Review the highlighted line below or open the full log to inspect the stack trace. Recent mod changes are the most common cause.");
        info.detailLine = detail;
        info.canBoostRam = false;
        info.canOpenMods = true;
        info.severityColor = dangerColor;
        info.excerpt = buildExcerpt(lines, info.detailLine);
        return info;
    }

    return info;
}

}  // namespace CrashAnalyzer

CrashDiagnosisCard::CrashDiagnosisCard(QWidget* parent) : QWidget(parent), m_tokens(DesignTokens::current())
{
    setAutoFillBackground(false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

    auto* rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(20, 14, 14, 14);
    rootLayout->setSpacing(12);

    auto* badge = new AlertIconBadge(this);
    m_iconBadge = badge;
    rootLayout->addWidget(badge, 0, Qt::AlignTop);

    auto* bodyLayout = new QVBoxLayout();
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(6);

    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(8);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setWordWrap(true);
    headerRow->addWidget(m_titleLabel, 0);

    m_categoryLabel = new QLabel(this);
    headerRow->addWidget(m_categoryLabel, 0, Qt::AlignVCenter);
    headerRow->addStretch(1);

    m_dismissBtn = new QPushButton(QStringLiteral("\u00D7"), this);
    m_dismissBtn->setCursor(Qt::PointingHandCursor);
    m_dismissBtn->setFixedSize(26, 26);
    m_dismissBtn->setToolTip(tr("Dismiss"));
    headerRow->addWidget(m_dismissBtn, 0, Qt::AlignTop);

    bodyLayout->addLayout(headerRow);

    m_explanationLabel = new QLabel(this);
    m_explanationLabel->setWordWrap(true);
    bodyLayout->addWidget(m_explanationLabel);

    m_detailLabel = new QLabel(this);
    m_detailLabel->setWordWrap(true);
    m_detailLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_detailLabel->hide();
    bodyLayout->addWidget(m_detailLabel);

    auto* actionRow = new QHBoxLayout();
    actionRow->setContentsMargins(0, 4, 0, 0);
    actionRow->setSpacing(8);

    m_boostRamBtn = new QPushButton(tr("Boost RAM"), this);
    m_boostRamBtn->setCursor(Qt::PointingHandCursor);
    m_boostRamBtn->hide();
    actionRow->addWidget(m_boostRamBtn);

    m_openModsBtn = new QPushButton(tr("Open Mods"), this);
    m_openModsBtn->setCursor(Qt::PointingHandCursor);
    m_openModsBtn->hide();
    actionRow->addWidget(m_openModsBtn);

    m_openLogBtn = new QPushButton(tr("Open Log"), this);
    m_openLogBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_openLogBtn);

    m_copyBtn = new QPushButton(tr("Copy Report"), this);
    m_copyBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_copyBtn);

    actionRow->addStretch(1);
    bodyLayout->addLayout(actionRow);

    rootLayout->addLayout(bodyLayout, 1);

    connect(m_boostRamBtn, &QPushButton::clicked, this, &CrashDiagnosisCard::boostRamClicked);
    connect(m_openModsBtn, &QPushButton::clicked, this, &CrashDiagnosisCard::openModsClicked);
    connect(m_openLogBtn, &QPushButton::clicked, this, &CrashDiagnosisCard::openLogClicked);
    connect(m_copyBtn, &QPushButton::clicked, this, [this] {
        emit copyReportClicked(buildCopyPayload());
    });
    connect(m_dismissBtn, &QPushButton::clicked, this, &CrashDiagnosisCard::dismissClicked);

    refreshStyles();
    hide();
}

void CrashDiagnosisCard::setReport(const CrashReportInfo& info)
{
    m_info = info;
    if (!m_info.valid) {
        clearReport();
        return;
    }

    m_titleLabel->setText(m_info.title);
    m_categoryLabel->setText(m_info.category);
    m_categoryLabel->setVisible(!m_info.category.isEmpty());
    m_explanationLabel->setText(m_info.explanation);

    if (!m_info.detailLine.isEmpty()) {
        m_detailLabel->setText(m_info.detailLine);
        m_detailLabel->show();
    } else {
        m_detailLabel->clear();
        m_detailLabel->hide();
    }

    m_boostRamBtn->setVisible(m_info.canBoostRam);
    m_openModsBtn->setVisible(m_info.canOpenMods);
    m_openLogBtn->setVisible(!m_info.logPath.isEmpty());

    refreshStyles();
    show();
    update();
}

void CrashDiagnosisCard::clearReport()
{
    m_info = {};
    m_titleLabel->clear();
    m_categoryLabel->clear();
    m_explanationLabel->clear();
    m_detailLabel->clear();
    m_detailLabel->hide();
    m_boostRamBtn->hide();
    m_openModsBtn->hide();
    hide();
}

void CrashDiagnosisCard::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;
    refreshStyles();
    update();
}

QString CrashDiagnosisCard::buildCopyPayload() const
{
    QStringList parts;
    if (!m_info.category.isEmpty()) {
        parts.append(QStringLiteral("[%1] %2").arg(m_info.category, m_info.title));
    } else if (!m_info.title.isEmpty()) {
        parts.append(m_info.title);
    }
    if (!m_info.explanation.isEmpty()) {
        parts.append(m_info.explanation);
    }
    if (!m_info.detailLine.isEmpty()) {
        parts.append(QStringLiteral("Detail: %1").arg(m_info.detailLine));
    }
    if (!m_info.logPath.isEmpty()) {
        parts.append(QStringLiteral("Log: %1").arg(m_info.logPath));
    }
    if (!m_info.excerpt.isEmpty()) {
        parts.append(QStringLiteral("\n--- Excerpt ---\n%1").arg(m_info.excerpt));
    }
    return parts.join(QLatin1Char('\n'));
}

void CrashDiagnosisCard::refreshStyles()
{
    const QColor severity = m_info.severityColor.isValid()
                                ? m_info.severityColor
                                : (m_tokens.danger.isValid() ? m_tokens.danger : QColor(QStringLiteral("#EF4444")));

    if (auto* badge = static_cast<AlertIconBadge*>(m_iconBadge)) {
        badge->setAccentColor(severity);
    }

    const QColor primaryText = m_tokens.textPrimary.isValid() ? m_tokens.textPrimary : QColor(QStringLiteral("#F5F6F8"));
    const QColor secondaryText = m_tokens.textSecondary.isValid() ? m_tokens.textSecondary : QColor(QStringLiteral("#CBD5E1"));
    const QColor mutedText = m_tokens.textMuted.isValid() ? m_tokens.textMuted : QColor(QStringLiteral("#94A3B8"));
    const QColor accent = m_tokens.accent.isValid() ? m_tokens.accent : QColor(QStringLiteral("#4F8CFF"));
    const QColor accentText = m_tokens.accentText.isValid() ? m_tokens.accentText : DesignTokens::bestForegroundFor(accent);
    const QColor chipBg = withAlpha(m_tokens.isDark ? QColor(0, 0, 0) : QColor(255, 255, 255), m_tokens.isDark ? 72 : 175);
    const QColor subtleBorder = m_tokens.borderSubtle.isValid() ? m_tokens.borderSubtle : withAlpha(primaryText, 30);
    const QColor btnBg = m_tokens.raisedBg.isValid() ? withAlpha(m_tokens.raisedBg, 220) : withAlpha(primaryText, 18);
    const QColor btnHover = m_tokens.hoverBg.isValid() ? m_tokens.hoverBg : withAlpha(primaryText, 32);
    const int btnRadius = std::clamp(m_tokens.controlRadius(), 6, 12);

    const QString monoFamily = !m_tokens.monoFontFamily.isEmpty()
                                   ? m_tokens.monoFontFamily
                                   : QFontDatabase::systemFont(QFontDatabase::FixedFont).family();

    m_titleLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 13.5px; font-weight: 600; background: transparent;").arg(primaryText.name(QColor::HexArgb)));

    m_categoryLabel->setStyleSheet(QStringLiteral(
                                       "color: %1; background: %2; border: 1px solid %3; border-radius: 6px;"
                                       "padding: 1px 7px; font-size: 11px; font-weight: 500;")
                                       .arg(severity.name(QColor::HexArgb),
                                            withAlpha(severity, 30).name(QColor::HexArgb),
                                            withAlpha(severity, 78).name(QColor::HexArgb)));

    m_explanationLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(secondaryText.name(QColor::HexArgb)));

    m_detailLabel->setStyleSheet(QStringLiteral(
                                     "color: %1; background: %2; border: 1px solid %3; border-radius: 6px;"
                                     "padding: 5px 8px; font-family: '%4'; font-size: 11px;")
                                     .arg(primaryText.name(QColor::HexArgb),
                                          chipBg.name(QColor::HexArgb),
                                          subtleBorder.name(QColor::HexArgb),
                                          monoFamily));

    const QString primaryBtnStyle = QStringLiteral(
                                        "QPushButton { color: %1; background: %2; border: none; border-radius: %3px;"
                                        "padding: 5px 12px; font-size: 12px; font-weight: 600; }"
                                        "QPushButton:hover { background: %4; }")
                                        .arg(accentText.name(QColor::HexArgb),
                                             accent.name(QColor::HexArgb),
                                             QString::number(btnRadius),
                                             accent.lighter(112).name(QColor::HexArgb));

    const QString ghostBtnStyle = QStringLiteral(
                                      "QPushButton { color: %1; background: %2; border: 1px solid %3; border-radius: %4px;"
                                      "padding: 5px 11px; font-size: 12px; font-weight: 500; }"
                                      "QPushButton:hover { background: %5; color: %6; }")
                                      .arg(secondaryText.name(QColor::HexArgb),
                                           btnBg.name(QColor::HexArgb),
                                           subtleBorder.name(QColor::HexArgb),
                                           QString::number(btnRadius),
                                           btnHover.name(QColor::HexArgb),
                                           primaryText.name(QColor::HexArgb));

    m_boostRamBtn->setStyleSheet(primaryBtnStyle);
    m_openModsBtn->setStyleSheet(m_info.canBoostRam ? ghostBtnStyle : primaryBtnStyle);
    m_openLogBtn->setStyleSheet(ghostBtnStyle);
    m_copyBtn->setStyleSheet(ghostBtnStyle);

    m_dismissBtn->setStyleSheet(QStringLiteral(
                                    "QPushButton { color: %1; background: transparent; border: none; border-radius: 6px;"
                                    "font-size: 16px; font-weight: 500; padding: 0px; }"
                                    "QPushButton:hover { background: %2; color: %3; }")
                                    .arg(mutedText.name(QColor::HexArgb),
                                         btnHover.name(QColor::HexArgb),
                                         primaryText.name(QColor::HexArgb)));
}

void CrashDiagnosisCard::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal radius = static_cast<qreal>(std::clamp(m_tokens.cardRadius(), 8, 18));
    const QRectF bounds = rect().adjusted(0.5, 0.5, -0.5, -0.5);

    const QColor severity = m_info.severityColor.isValid()
                                ? m_info.severityColor
                                : (m_tokens.danger.isValid() ? m_tokens.danger : QColor(QStringLiteral("#EF4444")));

    const QColor glassFill = m_tokens.surfaceGlass.isValid()
                                 ? m_tokens.surfaceGlass
                                 : (m_tokens.isDark ? QColor(24, 27, 34, 215) : QColor(255, 255, 255, 224));
    const QColor borderColor = m_tokens.borderSubtle.isValid()
                                   ? m_tokens.borderSubtle
                                   : withAlpha(severity, 70);

    QPainterPath cardPath;
    cardPath.addRoundedRect(bounds, radius, radius);

    // Subtle frosted glass body + very soft severity tint wash on the left edge
    p.fillPath(cardPath, glassFill);
    p.save();
    p.setClipPath(cardPath);
    QLinearGradient edgeWash(bounds.left(), 0.0, bounds.left() + 180.0, 0.0);
    edgeWash.setColorAt(0.0, withAlpha(severity, m_tokens.isDark ? 36 : 22));
    edgeWash.setColorAt(1.0, Qt::transparent);
    p.fillRect(bounds, edgeWash);

    // Crisp left accent bar
    p.setPen(Qt::NoPen);
    p.setBrush(severity);
    p.drawRoundedRect(QRectF(bounds.left(), bounds.top() + 8.0, 4.0, bounds.height() - 16.0), 2.0, 2.0);
    p.restore();

    // Hairline border
    p.setPen(QPen(borderColor, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(cardPath);
}
