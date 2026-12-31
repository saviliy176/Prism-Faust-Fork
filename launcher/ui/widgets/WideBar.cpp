// SPDX-License-Identifier: GPL-3.0-only
#include "WideBar.h"

#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QLayout>
#include <QPainter>
#include <QStyleOptionToolButton>
#include <QToolButton>
#include <algorithm>

#include "Application.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/ThemeManager.h"

namespace {

int rowHeightForTokens(const DesignTokens& tokens)
{
    if (tokens.compactToolbar || tokens.density == UiDensity::Compact) {
        return 32;
    }
    if (tokens.density == UiDensity::Spacious) {
        return 36;
    }
    return 32;
}

int iconDimForTokens(const DesignTokens& tokens)
{
    return (tokens.density == UiDensity::Spacious && !tokens.compactToolbar) ? 18 : 16;
}

}  // namespace

class ActionButton : public QToolButton {
    Q_OBJECT
   public:
    ActionButton(QAction* action, QWidget* parent = nullptr, bool use_default_action = false)
        : QToolButton(parent), m_action(action), m_use_default_action(use_default_action)
    {
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        // workaround for breeze and breeze forks
        setProperty("_kde_toolButton_alignment", Qt::AlignLeft);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover, true);

        if (m_use_default_action) {
            setDefaultAction(action);
        } else {
            connect(this, &ActionButton::clicked, action, &QAction::trigger);
        }
        connect(action, &QAction::changed, this, &ActionButton::actionChanged);

        applyTokens(DesignTokens::current());
        actionChanged();
    }

    void applyTokens(const DesignTokens& tokens)
    {
        const int h = rowHeightForTokens(tokens);
        const int ico = iconDimForTokens(tokens);
        setFixedHeight(h);
        setIconSize(QSize(ico, ico));

        QFont f = font();
        if (!tokens.fontFamily.isEmpty()) {
            f.setFamily(tokens.fontFamily);
        }
        if (tokens.fontSize >= 9 && tokens.fontSize <= 16) {
            f.setPointSize(tokens.fontSize);
        }
        f.setWeight(QFont::Medium);
        f.setItalic(false);
        setFont(f);
        updateGeometry();
        update();
    }

    QSize sizeHint() const override
    {
        const DesignTokens& tokens = DesignTokens::current();
        const int h = rowHeightForTokens(tokens);
        const int ico = iconDimForTokens(tokens);
        const QFontMetrics fm(font());
        const QString displayText = text().remove(QLatin1Char('&'));
        const int padX = tokens.compactToolbar ? 8 : 12;
        const int menuExtra = menu() ? 16 : 0;
        const int textW = displayText.isEmpty() ? 0 : (fm.horizontalAdvance(displayText) + 8);
        return QSize(padX + ico + textW + padX + menuExtra, h);
    }

   public slots:
    void actionChanged()
    {
        setEnabled(m_action->isEnabled());
        if (m_action->menu()) {
            setPopupMode(QToolButton::MenuButtonPopup);
        }
        if (!m_use_default_action) {
            setMenu(m_action->menu());
            setChecked(m_action->isChecked());
            setCheckable(m_action->isCheckable());
            setText(m_action->text());
            setIcon(m_action->icon());
            setToolTip(m_action->toolTip());
            setHidden(!m_action->isVisible());
        }
        setFocusPolicy(Qt::NoFocus);
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        const DesignTokens& tokens = DesignTokens::current();
        QStyleOptionToolButton opt;
        initStyleOption(&opt);

        const bool enabled = (opt.state & QStyle::State_Enabled) != 0;
        const bool hovered = enabled && (opt.state & QStyle::State_MouseOver) != 0;
        const bool pressed = enabled && (opt.state & QStyle::State_Sunken) != 0;
        const bool checked = (opt.state & QStyle::State_On) != 0;

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const qreal r = static_cast<qreal>(tokens.controlRadius());
        const QRectF bgRect = QRectF(rect()).adjusted(0.5, 1.5, -0.5, -1.5);

        if (pressed) {
            painter.setBrush(tokens.selectedBg);
            painter.setPen(QPen(tokens.hairlineStrong, 1.0));
            painter.drawRoundedRect(bgRect, r, r);
        } else if (checked) {
            painter.setBrush(tokens.selectedBg);
            painter.setPen(QPen(tokens.hairline, 1.0));
            painter.drawRoundedRect(bgRect, r, r);
        } else if (hovered) {
            painter.setBrush(tokens.hoverBg);
            painter.setPen(Qt::NoPen);
            painter.drawRoundedRect(bgRect, r, r);
        }

        // Optional subtle 2px left accent bar for active/checked item
        if (checked && tokens.accentBar) {
            const qreal barH = qMax(12.0, bgRect.height() - 12.0);
            const QRectF barRect(bgRect.left() + 1.0, bgRect.center().y() - barH / 2.0, 2.0, barH);
            painter.setPen(Qt::NoPen);
            painter.setBrush(tokens.accent);
            painter.drawRoundedRect(barRect, 1.0, 1.0);
        }

        const int padX = tokens.compactToolbar ? 8 : 12;
        const int icoSize = iconDimForTokens(tokens);
        const int centerY = rect().center().y();
        const int rightLimit = menu() ? (rect().right() - 18) : (rect().right() - padX);

        int cursorX = rect().left() + padX;
        if (!icon().isNull()) {
            const QRect iconRect(cursorX, centerY - icoSize / 2, icoSize, icoSize);
            const QIcon::Mode mode = !enabled ? QIcon::Disabled : (hovered || checked ? QIcon::Active : QIcon::Normal);
            const QIcon::State state = checked ? QIcon::On : QIcon::Off;
            icon().paint(&painter, iconRect, Qt::AlignCenter, mode, state);
            cursorX += icoSize + 8;
        }

        const QString displayText = text().remove(QLatin1Char('&'));
        if (!displayText.isEmpty() && cursorX < rightLimit) {
            painter.setFont(font());
            const QColor fg = !enabled ? tokens.textMuted : (checked || hovered || pressed ? tokens.textPrimary : tokens.textSecondary);
            painter.setPen(fg);
            const QFontMetrics fm(font());
            const QRect textRect(cursorX, rect().top(), qMax(0, rightLimit - cursorX), rect().height());
            painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(displayText, Qt::ElideRight, textRect.width()));
        }

        // Crisp subtle chevron when action carries a dropdown menu
        if (menu()) {
            const QPointF center(rect().right() - 10.0, static_cast<qreal>(centerY));
            QPen chevPen(!enabled ? tokens.textMuted : tokens.textSecondary, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter.setPen(chevPen);
            QPolygonF chev;
            chev << QPointF(center.x() - 3.0, center.y() - 1.5) << QPointF(center.x(), center.y() + 1.5)
                 << QPointF(center.x() + 3.0, center.y() - 1.5);
            painter.drawPolyline(chev);
        }
    }

   private:
    QAction* m_action;
    bool m_use_default_action;
};

WideBar::WideBar(const QString& title, QWidget* parent) : QToolBar(title, parent)
{
    initChrome();
}

WideBar::WideBar(QWidget* parent) : QToolBar(parent)
{
    initChrome();
}

void WideBar::initChrome()
{
    setFloatable(false);
    setMovable(false);
    applyDesignTokens(DesignTokens::current());

    if (APPLICATION && APPLICATION->themeManager()) {
        connect(APPLICATION->themeManager(), &ThemeManager::tokensChanged, this, &WideBar::applyDesignTokens);
    }
}

void WideBar::applyDesignTokens(const DesignTokens& tokens)
{
    const int ico = iconDimForTokens(tokens);
    setIconSize(QSize(ico, ico));

    if (QLayout* lay = layout()) {
        const int pad = tokens.compactToolbar ? 4 : 8;
        const int gap = tokens.compactToolbar ? 2 : 4;
        lay->setContentsMargins(pad, pad, pad, pad);
        lay->setSpacing(gap);
    }

    const auto buttons = findChildren<ActionButton*>(QString(), Qt::FindDirectChildrenOnly);
    for (auto* btn : buttons) {
        btn->applyTokens(tokens);
    }
    updateGeometry();
    update();
}

void WideBar::addAction(QAction* action)
{
    BarEntry entry;
    entry.bar_action = addWidget(new ActionButton(action, this, m_use_default_action));
    entry.menu_action = action;
    entry.type = BarEntry::Type::Action;

    m_entries.push_back(entry);
}

void WideBar::addSeparator()
{
    BarEntry entry;
    entry.bar_action = QToolBar::addSeparator();
    entry.type = BarEntry::Type::Separator;

    m_entries.push_back(entry);
}

auto WideBar::getMatching(QAction* act) -> QList<BarEntry>::iterator
{
    return std::ranges::find_if(m_entries, [act](const BarEntry& entry) { return entry.menu_action == act; });
}

void WideBar::insertActionBefore(QAction* before, QAction* action)
{
    auto iter = getMatching(before);
    if (iter == m_entries.end()) {
        return;
    }

    BarEntry entry;
    entry.bar_action = insertWidget(iter->bar_action, new ActionButton(action, this, m_use_default_action));
    entry.menu_action = action;
    entry.type = BarEntry::Type::Action;

    m_entries.insert(iter, entry);
}

void WideBar::insertActionAfter(QAction* after, QAction* action)
{
    auto iter = getMatching(after);
    if (iter == m_entries.end()) {
        return;
    }

    iter++;
    if (iter == m_entries.end()) {
        addAction(action);
        return;
    }

    BarEntry entry;
    entry.bar_action = insertWidget(iter->bar_action, new ActionButton(action, this, m_use_default_action));
    entry.menu_action = action;
    entry.type = BarEntry::Type::Action;

    m_entries.insert(iter, entry);
}

QAction* WideBar::insertWidgetBefore(QAction* before, QWidget* widget)
{
    auto iter = getMatching(before);
    if (iter == m_entries.end()) {
        return nullptr;
    }

    return insertWidget(iter->bar_action, widget);
}

void WideBar::insertSpacer(QAction* action)
{
    auto iter = getMatching(action);
    if (iter == m_entries.end()) {
        return;
    }

    auto* spacer = new QWidget(this);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    BarEntry entry;
    entry.bar_action = insertWidget(iter->bar_action, spacer);
    entry.type = BarEntry::Type::Spacer;
    m_entries.insert(iter, entry);
}

QAction* WideBar::insertSeparator(QAction* before)
{
    auto iter = getMatching(before);
    if (iter == m_entries.end()) {
        return nullptr;
    }

    BarEntry entry;
    entry.bar_action = QToolBar::insertSeparator(iter->bar_action);
    entry.menu_action = entry.bar_action;
    entry.type = BarEntry::Type::Separator;

    m_entries.insert(iter, entry);
    return entry.bar_action;
}

QMenu* WideBar::createContextMenu(QWidget* parent, const QString& title)
{
    auto* contextMenu = new QMenu(title, parent);
    for (auto& item : m_entries) {
        switch (item.type) {
            default:
            case BarEntry::Type::None:
                break;
            case BarEntry::Type::Separator:
            case BarEntry::Type::Spacer:
                contextMenu->addSeparator();
                break;
            case BarEntry::Type::Action:
                contextMenu->addAction(item.menu_action);
                break;
        }
    }
    return contextMenu;
}

void WideBar::removeAction(QAction* action)
{
    auto iter = getMatching(action);
    if (iter == m_entries.end()) {
        return;
    }

    iter->bar_action->setVisible(false);
    QToolBar::removeAction(iter->bar_action);
    m_entries.erase(iter);
}

#include "WideBar.moc"
