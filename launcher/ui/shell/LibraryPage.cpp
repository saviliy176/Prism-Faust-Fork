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

#include "LibraryPage.h"

#include <QCollator>
#include <QComboBox>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

#include "Application.h"
#include "InstanceList.h"
#include "MMCTime.h"
#include "icons/IconList.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "ui/shell/TransparentScrollArea.h"
#include "ui/motion/HoverGlowCard.h"
#include "ui/themes/FaustIcons.h"

namespace {

constexpr int kCardWidth = 228;
constexpr int kCardHeight = 176;
constexpr int kGridGap = 14;

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

struct LibMeta {
    QString mcVer;
    QString loader;
    QColor loaderColor;
    QString playtime;
    bool running = false;
    bool launching = false;
    bool hasError = false;
};

LibMeta readLibMeta(MinecraftInstance* inst, const DesignTokens& tokens)
{
    LibMeta m;
    if (!inst) {
        return m;
    }
    m.running = inst->isRunning();
    m.hasError = inst->hasVersionBroken() || inst->hasCrashed();
    if (LaunchTask* task = inst->getLaunchTask(); task && task->isRunning()) {
        m.launching = true;
    }
    if (PackProfile* profile = inst->getPackProfile()) {
        m.mcVer = profile->getComponentVersion(QStringLiteral("net.minecraft"));
        if (!profile->getComponentVersion(QStringLiteral("net.neoforged")).isEmpty()) {
            m.loader = QStringLiteral("NeoForge");
            m.loaderColor = QColor(QStringLiteral("#F97316"));
        } else if (!profile->getComponentVersion(QStringLiteral("net.minecraftforge")).isEmpty()) {
            m.loader = QStringLiteral("Forge");
            m.loaderColor = QColor(QStringLiteral("#F59E0B"));
        } else if (!profile->getComponentVersion(QStringLiteral("org.quiltmc.quilt-loader")).isEmpty()) {
            m.loader = QStringLiteral("Quilt");
            m.loaderColor = QColor(QStringLiteral("#A855F7"));
        } else if (!profile->getComponentVersion(QStringLiteral("net.fabricmc.fabric-loader")).isEmpty()) {
            m.loader = QStringLiteral("Fabric");
            m.loaderColor = QColor(QStringLiteral("#38BDF8"));
        } else {
            m.loader = QStringLiteral("Vanilla");
            m.loaderColor = tokens.positive;
        }
    }
    const int64_t played = inst->totalTimePlayed();
    if (played > 0) {
        m.playtime = Time::prettifyDuration(played, APPLICATION->settings()->get("ShowGameTimeWithoutDays").toBool());
    }
    return m;
}

class FilterChip : public QWidget {
   public:
    FilterChip(const QString& text, bool active, std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_text(text), m_active(active), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(30);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(active ? QFont::DemiBold : QFont::Medium);
        setFixedWidth(14 + QFontMetrics(f).horizontalAdvance(text) + 14);
    }
   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hov = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hov = false; update(); }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && m_onClick) {
            m_onClick();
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
        if (m_active) {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0.0, m_tokens.accent);
            g.setColorAt(1.0, m_tokens.accent2);
            p.setBrush(g);
            p.setPen(QPen(withAlpha(Qt::white, 90), 1.0));
        } else {
            p.setBrush(m_hov ? m_tokens.surfaceHover : m_tokens.surfaceGlass);
            p.setPen(QPen(m_hov ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        }
        p.drawRoundedRect(r, 15.0, 15.0);

        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(m_active ? QFont::DemiBold : QFont::Medium);
        p.setFont(f);
        p.setPen(m_active ? m_tokens.accentText : (m_hov ? m_tokens.textPrimary : m_tokens.textSecondary));
        p.drawText(rect(), Qt::AlignCenter, m_text);
    }
   private:
    QString m_text;
    bool m_active;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_hov = false;
};

class LibNewBtn : public QWidget {
   public:
    explicit LibNewBtn(std::function<void()> onClick, QWidget* parent = nullptr) : QWidget(parent), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(36);
        setFixedWidth(138);
    }
    void applyTokens(const DesignTokens& tokens) { m_tokens = tokens; update(); }
   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hov = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hov = false; update(); }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && m_onClick) {
            m_onClick();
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
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0.0, m_hov ? m_tokens.accent.lighter(112) : m_tokens.accent);
        g.setColorAt(1.0, m_hov ? m_tokens.accent2.lighter(112) : m_tokens.accent2);
        p.setBrush(g);
        p.setPen(QPen(withAlpha(Qt::white, m_hov ? 130 : 65), 1.0));
        p.drawRoundedRect(r, 12.0, 12.0);
        FaustIcons::render(&p, QRectF(14.0, (height() - 15.0) * 0.5, 15.0, 15.0), FaustIcons::Icon::Plus, m_tokens.accentText, 2.0);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.setPen(m_tokens.accentText);
        p.drawText(QRectF(34.0, 0.0, width() - 44.0, height()), Qt::AlignLeft | Qt::AlignVCenter, QObject::tr("New Instance"));
    }
   private:
    DesignTokens m_tokens;
    std::function<void()> m_onClick;
    bool m_hov = false;
};

class LibCardOverlay : public QWidget {
   public:
    LibCardOverlay(HoverGlowCard* owner, const QIcon& icon, const QString& title, const LibMeta& meta,
                   bool selected, const DesignTokens& tokens, std::function<void()> onQuickPlay)
        : QWidget(owner)
        , m_owner(owner)
        , m_icon(icon)
        , m_title(title)
        , m_meta(meta)
        , m_selected(selected)
        , m_tokens(tokens)
        , m_onQuickPlay(std::move(onQuickPlay))
    {
        setMouseTracking(true);
        setAutoFillBackground(false);
    }

   protected:
    QRectF quickPlayRect() const
    {
        return QRectF(width() - 46.0, 12.0, 34.0, 34.0);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const bool over = quickPlayRect().contains(event->position());
        if (over != m_playHov) {
            m_playHov = over;
            setCursor(over ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
        event->ignore();
    }

    void leaveEvent(QEvent* event) override
    {
        m_playHov = false;
        update();
        QWidget::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_owner && m_owner->hoverProgress() > 0.15 && quickPlayRect().contains(event->position())) {
            event->accept();
            return;
        }
        event->ignore();
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_owner && m_owner->hoverProgress() > 0.15 && quickPlayRect().contains(event->position())) {
            if (m_onQuickPlay) {
                m_onQuickPlay();
            }
            event->accept();
            return;
        }
        event->ignore();
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const qreal hov = m_owner ? m_owner->hoverProgress() : 0.0;
        const QColor stripColor = m_meta.loaderColor.isValid() ? m_meta.loaderColor : m_tokens.accent;

        // Subtle vibrant top accent ribbon
        QLinearGradient ribbon(QPointF(16.0, 0.0), QPointF(width() - 16.0, 0.0));
        ribbon.setColorAt(0.0, withAlpha(stripColor, m_selected ? 235 : (hov > 0.1 ? 190 : 120)));
        ribbon.setColorAt(1.0, withAlpha(m_tokens.accent2, m_selected ? 210 : (hov > 0.1 ? 160 : 80)));
        p.setPen(Qt::NoPen);
        p.setBrush(ribbon);
        p.drawRoundedRect(QRectF(16.0, 1.5, width() - 32.0, 3.0), 1.5, 1.5);

        // Rounded icon well
        const QRectF well(16.0, 14.0, 56.0, 56.0);
        p.setBrush(withAlpha(m_tokens.raisedBg, 190));
        p.setPen(QPen(withAlpha(stripColor, m_selected ? 180 : 85), 1.0));
        p.drawRoundedRect(well, 15.0, 15.0);
        m_icon.paint(&p, well.adjusted(8.0, 8.0, -8.0, -8.0).toRect(), Qt::AlignCenter);

        // Live status dot
        QColor dotCol = m_meta.running ? m_tokens.positive
                                       : (m_meta.launching ? m_tokens.accent2
                                                           : (m_meta.hasError ? m_tokens.danger : QColor()));
        if (dotCol.isValid()) {
            p.setBrush(dotCol);
            p.setPen(QPen(m_tokens.surfaceSolid, 1.5));
            p.drawEllipse(QPointF(well.right() - 2.0, well.top() + 4.0), 5.0, 5.0);
        }

        // Hover quick-play circle button
        if (hov > 0.08) {
            p.save();
            p.setOpacity(std::clamp(hov * 1.2, 0.0, 1.0));
            const QRectF pr = quickPlayRect();
            QLinearGradient pg(pr.topLeft(), pr.bottomRight());
            pg.setColorAt(0.0, m_playHov ? m_tokens.accent.lighter(115) : m_tokens.accent);
            pg.setColorAt(1.0, m_playHov ? m_tokens.accent2.lighter(115) : m_tokens.accent2);
            p.setBrush(pg);
            p.setPen(QPen(withAlpha(Qt::white, m_playHov ? 180 : 90), 1.0));
            p.drawEllipse(pr);
            FaustIcons::render(&p, pr.adjusted(9.5, 9.0, -8.5, -9.0),
                               m_meta.running ? FaustIcons::Icon::Stop : FaustIcons::Icon::Play,
                               m_tokens.accentText, 1.8);
            p.restore();
        }

        // Title
        QFont tf = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            tf.setFamily(m_tokens.fontFamily);
        }
        tf.setPixelSize(14);
        tf.setWeight(QFont::DemiBold);
        p.setFont(tf);
        p.setPen(m_tokens.textPrimary);
        const QRect titleRect(16, 78, width() - 32, 42);
        p.drawText(titleRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   QFontMetrics(tf).elidedText(m_title, Qt::ElideRight, (width() - 32) * 2 - 12));

        // Chips row (Loader + MC version)
        int chipX = 16;
        const int chipY = 128;
        auto drawMiniChip = [&](const QString& label, const QColor& col) {
            if (label.isEmpty()) {
                return;
            }
            QFont cf = font();
            cf.setPixelSize(10);
            cf.setWeight(QFont::DemiBold);
            const int cw = 8 + QFontMetrics(cf).horizontalAdvance(label) + 8;
            if (chipX + cw > width() - 12) {
                return;
            }
            const QRectF cr(chipX, chipY, cw, 20.0);
            p.setBrush(withAlpha(col, m_tokens.isDark ? 48 : 30));
            p.setPen(QPen(withAlpha(col, 120), 1.0));
            p.drawRoundedRect(cr, 10.0, 10.0);
            p.setFont(cf);
            p.setPen(m_tokens.isDark ? m_tokens.textPrimary : col.darker(145));
            p.drawText(cr, Qt::AlignCenter, label);
            chipX += cw + 6;
        };

        drawMiniChip(m_meta.loader, stripColor);
        drawMiniChip(m_meta.mcVer, m_tokens.accent2);

        // Footer playtime / status line
        QFont ff = font();
        ff.setPixelSize(11);
        ff.setWeight(QFont::Normal);
        p.setFont(ff);
        QString footer = m_meta.running ? QObject::tr("In Game")
                                        : (m_meta.launching ? QObject::tr("Launching...")
                                                            : (m_meta.playtime.isEmpty() ? QObject::tr("Ready to play") : m_meta.playtime));
        p.setPen(m_meta.running ? m_tokens.positive : m_tokens.textMuted);
        p.drawText(QRect(16, 152, width() - 32, 16), Qt::AlignLeft | Qt::AlignVCenter, footer);
    }

   private:
    QPointer<HoverGlowCard> m_owner;
    QIcon m_icon;
    QString m_title;
    LibMeta m_meta;
    bool m_selected;
    DesignTokens m_tokens;
    std::function<void()> m_onQuickPlay;
    bool m_playHov = false;
};

}  // namespace

LibraryPage::LibraryPage(QWidget* parent) : QWidget(parent)
{
    m_tokens = DesignTokens::current();
    setAutoFillBackground(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 18, 28, 16);
    root->setSpacing(12);

    // Header bar
    {
        auto* header = new QHBoxLayout;
        header->setSpacing(12);

        m_title = new QLabel(tr("Library"), this);
        header->addWidget(m_title);

        m_countPill = new QLabel(tr("0"), this);
        m_countPill->setFixedHeight(26);
        m_countPill->setAlignment(Qt::AlignCenter);
        header->addWidget(m_countPill);

        header->addStretch(1);

        m_searchFrame = new QWidget(this);
        m_searchFrame->setFixedHeight(36);
        m_searchFrame->setMinimumWidth(200);
        m_searchFrame->setMaximumWidth(300);
        auto* sLay = new QHBoxLayout(m_searchFrame);
        sLay->setContentsMargins(12, 0, 12, 0);
        sLay->setSpacing(8);

        auto* sIcon = new QLabel(m_searchFrame);
        sIcon->setObjectName(QStringLiteral("libSearchIcon"));
        sIcon->setFixedSize(16, 16);
        sLay->addWidget(sIcon);

        m_searchEdit = new QLineEdit(m_searchFrame);
        m_searchEdit->setPlaceholderText(tr("Filter library..."));
        m_searchEdit->setClearButtonEnabled(true);
        m_searchEdit->setFrame(false);
        connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
            m_searchQuery = text.trimmed();
            rebuildGrid();
        });
        sLay->addWidget(m_searchEdit, 1);
        header->addWidget(m_searchFrame);

        m_sortCombo = new QComboBox(this);
        m_sortCombo->addItems({ tr("Name"), tr("Last Played"), tr("Playtime"), tr("Version") });
        m_sortCombo->setFixedHeight(36);
        m_sortCombo->setMinimumWidth(124);
        connect(m_sortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
            m_sortMode = idx;
            rebuildGrid();
        });
        header->addWidget(m_sortCombo);

        m_newBtn = new LibNewBtn([this] { emit addInstanceClicked(); }, this);
        header->addWidget(m_newBtn);

        root->addLayout(header);
    }

    // Group filter chips row
    {
        m_groupScroll = new TransparentScrollArea(this);
        m_groupScroll->setWidgetResizable(true);
        m_groupScroll->setFixedHeight(38);
        m_groupScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_groupScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        m_groupContainer = new QWidget(m_groupScroll);
        m_groupContainer->setAutoFillBackground(false);
        m_groupLayout = new QHBoxLayout(m_groupContainer);
        m_groupLayout->setContentsMargins(0, 2, 0, 2);
        m_groupLayout->setSpacing(8);
        m_groupLayout->addStretch(1);
        m_groupScroll->setWidget(m_groupContainer);
        root->addWidget(m_groupScroll);
    }

    // Card grid scroll area
    {
        m_gridScroll = new TransparentScrollArea(this);
        m_gridScroll->setWidgetResizable(true);
        m_gridScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        m_gridContainer = new QWidget(m_gridScroll);
        m_gridContainer->setAutoFillBackground(false);
        m_gridLayout = new QGridLayout(m_gridContainer);
        m_gridLayout->setContentsMargins(0, 4, 8, 20);
        m_gridLayout->setHorizontalSpacing(kGridGap);
        m_gridLayout->setVerticalSpacing(kGridGap);
        m_gridLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);

        m_gridScroll->setWidget(m_gridContainer);
        root->addWidget(m_gridScroll, 1);
    }

    applyDesignTokens(m_tokens);
}

void LibraryPage::paintEvent(QPaintEvent* /*event*/) {}

void LibraryPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int cols = calculateColumns();
    if (cols != m_lastColumns) {
        rebuildGrid();
    }
}

void LibraryPage::focusSearch()
{
    if (m_searchEdit) {
        m_searchEdit->setFocus();
        m_searchEdit->selectAll();
    }
}

void LibraryPage::setSearchQuery(const QString& query)
{
    m_searchQuery = query.trimmed();
    if (m_searchEdit && m_searchEdit->text() != m_searchQuery) {
        m_searchEdit->setText(m_searchQuery);
    } else {
        rebuildGrid();
    }
}

void LibraryPage::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;

    QFont tf = font();
    if (!tokens.fontFamily.isEmpty()) {
        tf.setFamily(tokens.fontFamily);
    }
    tf.setPixelSize(26);
    tf.setWeight(QFont::Bold);
    m_title->setFont(tf);
    m_title->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textPrimary.name()));

    m_countPill->setStyleSheet(
        QStringLiteral(
            "QLabel { background-color: %1; color: %2; border: 1px solid %3; "
            "border-radius: 13px; padding: 0px 10px; font-size: 11px; font-weight: 600; }")
            .arg(tokens.surfaceGlass.name(QColor::HexArgb), tokens.textSecondary.name(), tokens.borderSubtle.name(QColor::HexArgb)));

    m_searchFrame->setStyleSheet(
        QStringLiteral(
            "QWidget { background-color: %1; border: 1px solid %2; border-radius: 18px; }"
            "QLineEdit { background: transparent; border: none; color: %3; font-size: 12px; }"
            "QLabel#libSearchIcon { background: transparent; border: none; }")
            .arg(tokens.surfaceGlass.name(QColor::HexArgb), tokens.borderSubtle.name(QColor::HexArgb), tokens.textPrimary.name()));
    if (auto* sIcon = m_searchFrame->findChild<QLabel*>(QStringLiteral("libSearchIcon"))) {
        sIcon->setPixmap(FaustIcons::makeIcon(FaustIcons::Icon::Search, tokens.textSecondary, 16).pixmap(16, 16));
    }

    if (auto* nb = dynamic_cast<LibNewBtn*>(m_newBtn)) {
        nb->applyTokens(tokens);
    }

    rebuildGroupPills();
    rebuildGrid();
}

void LibraryPage::setInstances(const QList<MinecraftInstance*>& instances, MinecraftInstance* selected)
{
    m_instances.clear();
    m_instances.reserve(instances.size());
    for (auto* inst : instances) {
        m_instances.append(inst);
    }
    m_selected = selected;
    m_countPill->setText(QString::number(instances.size()));
    rebuildGroupPills();
    rebuildGrid();
}

void LibraryPage::rebuildGroupPills()
{
    while (QLayoutItem* item = m_groupLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    m_groupLayout->addWidget(new FilterChip(tr("All"), m_filterAll, [this] {
        m_filterAll = true;
        m_activeGroup.clear();
        rebuildGroupPills();
        rebuildGrid();
    }, m_groupContainer));

    const QStringList groups = APPLICATION->instances()->getGroups();
    for (const QString& g : groups) {
        const QString label = g.isEmpty() ? tr("Ungrouped") : g;
        const bool isActive = (!m_filterAll && m_activeGroup == g);
        m_groupLayout->addWidget(new FilterChip(label, isActive, [this, g] {
            m_filterAll = false;
            m_activeGroup = g;
            rebuildGroupPills();
            rebuildGrid();
        }, m_groupContainer));
    }

    // Check if there are ungrouped instances when named groups exist
    if (!groups.isEmpty() && !groups.contains(QString())) {
        bool hasUngrouped = false;
        for (const auto& instPtr : m_instances) {
            if (instPtr && APPLICATION->instances()->getInstanceGroup(instPtr->id()).isEmpty()) {
                hasUngrouped = true;
                break;
            }
        }
        if (hasUngrouped) {
            const bool isActive = (!m_filterAll && m_activeGroup.isEmpty());
            m_groupLayout->addWidget(new FilterChip(tr("Ungrouped"), isActive, [this] {
                m_filterAll = false;
                m_activeGroup.clear();
                rebuildGroupPills();
                rebuildGrid();
            }, m_groupContainer));
        }
    }

    m_groupLayout->addStretch(1);
}

int LibraryPage::calculateColumns() const
{
    const int avail = qMax(kCardWidth, width() - 68);
    return qMax(1, (avail + kGridGap) / (kCardWidth + kGridGap));
}

void LibraryPage::rebuildGrid()
{
    while (QLayoutItem* item = m_gridLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    QList<MinecraftInstance*> filtered;
    for (const auto& ptr : m_instances) {
        MinecraftInstance* inst = ptr.data();
        if (!inst) {
            continue;
        }
        if (!m_filterAll) {
            const QString grp = APPLICATION->instances()->getInstanceGroup(inst->id());
            if (grp != m_activeGroup) {
                continue;
            }
        }
        if (!m_searchQuery.isEmpty() && !inst->name().contains(m_searchQuery, Qt::CaseInsensitive)) {
            continue;
        }
        filtered.append(inst);
    }

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    std::sort(filtered.begin(), filtered.end(), [&](MinecraftInstance* a, MinecraftInstance* b) {
        if (m_sortMode == 1) {
            if (a->lastLaunch() != b->lastLaunch()) {
                return a->lastLaunch() > b->lastLaunch();
            }
        } else if (m_sortMode == 2) {
            if (a->totalTimePlayed() != b->totalTimePlayed()) {
                return a->totalTimePlayed() > b->totalTimePlayed();
            }
        } else if (m_sortMode == 3) {
            const QString va = a->getPackProfile() ? a->getPackProfile()->getComponentVersion(QStringLiteral("net.minecraft")) : QString();
            const QString vb = b->getPackProfile() ? b->getPackProfile()->getComponentVersion(QStringLiteral("net.minecraft")) : QString();
            const int cmp = collator.compare(vb, va);
            if (cmp != 0) {
                return cmp < 0;
            }
        }
        return collator.compare(a->name(), b->name()) < 0;
    });

    const int cols = calculateColumns();
    m_lastColumns = cols;

    if (filtered.isEmpty()) {
        auto* emptyLbl = new QLabel(m_instances.isEmpty() ? tr("No instances yet. Click \"New Instance\" to get started.")
                                                          : tr("No instances match your current filter."),
                                    m_gridContainer);
        emptyLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 14px; padding: 36px 8px; background: transparent;")
                                    .arg(m_tokens.textSecondary.name()));
        m_gridLayout->addWidget(emptyLbl, 0, 0, 1, cols);
        return;
    }

    for (int i = 0; i < filtered.size(); ++i) {
        MinecraftInstance* inst = filtered[i];
        const LibMeta meta = readLibMeta(inst, m_tokens);
        const bool selected = (m_selected == inst);

        auto* card = new HoverGlowCard(m_gridContainer);
        card->setFixedSize(kCardWidth, kCardHeight);
        card->setSelected(selected);
        if (meta.loaderColor.isValid()) {
            card->setAccentOverride(meta.loaderColor, m_tokens.accent2);
        }
        card->applyDesignTokens(m_tokens);

        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(0, 0, 0, 0);

        const QString id = inst->id();
        auto* overlay = new LibCardOverlay(card, APPLICATION->icons()->getIcon(inst->iconKey()), inst->name(), meta, selected, m_tokens,
                                           [this, id] { emit instanceQuickPlay(id); });
        lay->addWidget(overlay);

        connect(card, &HoverGlowCard::clicked, this, [this, id] { emit instanceSelected(id); });
        connect(card, &HoverGlowCard::doubleClicked, this, [this, id] { emit instanceActivated(id); });
        connect(card, &HoverGlowCard::contextMenuRequested, this, [this, id](const QPoint& globalPos) {
            emit instanceContextMenuRequested(id, globalPos);
        });

        m_gridLayout->addWidget(card, i / cols, i % cols);
    }
}
