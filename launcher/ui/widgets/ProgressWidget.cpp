// Licensed under the Apache-2.0 license. See README.md for details.

#include "ProgressWidget.h"

#include <QEvent>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QVBoxLayout>
#include <algorithm>
#include <limits>
#include <utility>

#include "tasks/Task.h"
#include "ui/motion/MotionSystem.h"
#include "ui/themes/DesignTokens.h"

ProgressWidget::ProgressWidget(QWidget* parent, bool show_label) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 4, 0, 4);
    layout->setSpacing(4);

    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(8);

    if (show_label) {
        m_label = new QLabel(this);
        m_label->setWordWrap(true);
        headerRow->addWidget(m_label, 1);
    } else {
        headerRow->addStretch(1);
    }

    m_percentLabel = new QLabel(this);
    m_percentLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headerRow->addWidget(m_percentLabel, 0);

    layout->addLayout(headerRow);

    m_bar = new QProgressBar(this);
    m_bar->setMinimum(0);
    m_bar->setMaximum(100);
    m_bar->setValue(0);
    m_bar->setTextVisible(false);
    m_bar->setFixedHeight(6);
    layout->addWidget(m_bar);

    connect(m_bar, &QProgressBar::valueChanged, this, [this](int) { updatePercentLabel(); });

    setLayout(layout);
    applyTokenStyle();
    updatePercentLabel();
}

void ProgressWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (m_applyingStyle || !event) {
        return;
    }
    const auto type = event->type();
    if (type == QEvent::PaletteChange || type == QEvent::ApplicationPaletteChange || type == QEvent::StyleChange) {
        applyTokenStyle();
    }
}

void ProgressWidget::applyTokenStyle()
{
    if (m_applyingStyle) {
        return;
    }
    m_applyingStyle = true;

    const DesignTokens& tokens = DesignTokens::current();
    const QColor track = tokens.raisedBg.isValid() ? tokens.raisedBg : palette().color(QPalette::Midlight);
    const QColor fill = tokens.accent.isValid() ? tokens.accent : palette().color(QPalette::Highlight);
    const QColor primary = tokens.textPrimary.isValid() ? tokens.textPrimary : palette().color(QPalette::Text);
    const QColor secondary = tokens.textSecondary.isValid() ? tokens.textSecondary : palette().color(QPalette::Text);
    const int barRadius = (tokens.cardBg.isValid() && tokens.baseRadius == 0) ? 0 : 3;

    const QString barCss = QStringLiteral(
                               "QProgressBar { background-color: %1; border: none; border-radius: %3px; min-height: 6px; max-height: 6px; }"
                               "QProgressBar::chunk { background-color: %2; border-radius: %3px; }")
                               .arg(track.name(QColor::HexArgb), fill.name(QColor::HexArgb), QString::number(barRadius));
    if (m_bar->styleSheet() != barCss) {
        m_bar->setStyleSheet(barCss);
    }

    if (m_label) {
        QFont labelFont = font();
        labelFont.setWeight(QFont::Normal);
        labelFont.setItalic(false);
        m_label->setFont(labelFont);
        const QString secCss = QStringLiteral("color: %1;").arg(secondary.name(QColor::HexArgb));
        if (m_label->styleSheet() != secCss) {
            m_label->setStyleSheet(secCss);
        }
    }

    QFont monoFont = tokens.monoFontFamily.isEmpty() ? QFontDatabase::systemFont(QFontDatabase::FixedFont) : QFont(tokens.monoFontFamily);
    if (font().pointSize() > 0) {
        monoFont.setPointSize(std::max(8, font().pointSize() - 1));
    }
    monoFont.setWeight(QFont::Medium);
    monoFont.setItalic(false);
    m_percentLabel->setFont(monoFont);
    const QString primCss = QStringLiteral("color: %1;").arg(primary.name(QColor::HexArgb));
    if (m_percentLabel->styleSheet() != primCss) {
        m_percentLabel->setStyleSheet(primCss);
    }
    m_percentLabel->setMinimumWidth(QFontMetrics(monoFont).horizontalAdvance(QStringLiteral("100%")) + 4);

    m_applyingStyle = false;
}

void ProgressWidget::updatePercentLabel()
{
    if (!m_show_text || m_bar->maximum() <= m_bar->minimum()) {
        m_percentLabel->setVisible(false);
        return;
    }

    const int minVal = m_bar->minimum();
    const int maxVal = m_bar->maximum();
    const double ratio =
        std::clamp(static_cast<double>(m_bar->value() - minVal) / static_cast<double>(maxVal - minVal), 0.0, 1.0);
    const int pct = qRound(ratio * 100.0);

    QString text = m_format;
    text.replace(QStringLiteral("%p"), QString::number(pct));
    text.replace(QStringLiteral("%v"), QString::number(m_rawCurrent));
    text.replace(QStringLiteral("%m"), QString::number(m_rawTotal));
    m_percentLabel->setText(text);
    m_percentLabel->setVisible(true);
}

void ProgressWidget::reset()
{
    if (m_valueAnim) {
        m_valueAnim->stop();
    }
    m_rawCurrent = 0;
    m_rawTotal = 100;
    m_bar->setRange(0, 100);
    m_bar->reset();
    updatePercentLabel();
}

void ProgressWidget::progressFormat(QString format)
{
    if (format.isEmpty()) {
        m_show_text = false;
        m_format.clear();
    } else {
        m_show_text = true;
        m_format = std::move(format);
    }
    updatePercentLabel();
}

void ProgressWidget::watch(Task* task)
{
    if (!task)
        return;

    if (m_task)
        disconnect(m_task, nullptr, this, nullptr);

    m_task = task;

    connect(m_task, &Task::finished, this, &ProgressWidget::handleTaskFinish);
    connect(m_task, &Task::status, this, &ProgressWidget::handleTaskStatus);
    connect(m_task, &Task::progress, this, &ProgressWidget::handleTaskProgress);
    connect(m_task, &Task::destroyed, this, &ProgressWidget::taskDestroyed);

    if (m_task->isRunning())
        show();
    else
        connect(m_task, &Task::started, this, &ProgressWidget::show);
}

void ProgressWidget::start(Task* task)
{
    if (!task)
        return;

    watch(task);
    if (m_task && !m_task->isRunning())
        QMetaObject::invokeMethod(m_task, "start", Qt::QueuedConnection);
}

void ProgressWidget::show()
{
    setHidden(false);
}

void ProgressWidget::hide()
{
    setHidden(true);
}

void ProgressWidget::handleTaskFinish()
{
    if (m_task && !m_task->wasSuccessful() && m_label)
        m_label->setText(m_task->failReason());

    if (m_hide_if_inactive)
        hide();
}

void ProgressWidget::handleTaskStatus(const QString& status)
{
    if (m_label)
        m_label->setText(status);
}

void ProgressWidget::handleTaskProgress(qint64 current, qint64 total)
{
    m_rawCurrent = current;
    m_rawTotal = total;

    if (total <= 0) {
        if (m_valueAnim) {
            m_valueAnim->stop();
        }
        m_bar->setRange(0, 0);
        updatePercentLabel();
        return;
    }

    int barMax = 0;
    int barVal = 0;
    constexpr qint64 kIntMax = std::numeric_limits<int>::max();
    if (total > kIntMax) {
        barMax = std::numeric_limits<int>::max();
        const double ratio = std::clamp(static_cast<double>(current) / static_cast<double>(total), 0.0, 1.0);
        barVal = qRound(ratio * static_cast<double>(barMax));
    } else {
        barMax = static_cast<int>(total);
        barVal = static_cast<int>(std::clamp<qint64>(current, 0, total));
    }

    if (m_bar->minimum() != 0 || m_bar->maximum() != barMax) {
        m_bar->setRange(0, barMax);
    }

    if (m_valueAnim && m_valueAnim->state() == QAbstractAnimation::Running && m_targetValue == barVal) {
        updatePercentLabel();
        return;
    }
    m_targetValue = barVal;

    const int duration = MotionSystem::durationMs(MotionKind::HoverPress);
    if (duration <= 0 || !isVisible() || m_bar->value() == barVal) {
        if (m_valueAnim) {
            m_valueAnim->stop();
        }
        m_bar->setValue(barVal);
        updatePercentLabel();
        return;
    }

    if (!m_valueAnim) {
        m_valueAnim = new QPropertyAnimation(m_bar, "value", this);
    } else {
        m_valueAnim->stop();
    }

    m_valueAnim->setDuration(duration);
    m_valueAnim->setEasingCurve(MotionSystem::easing());
    m_valueAnim->setStartValue(m_bar->value());
    m_valueAnim->setEndValue(barVal);
    m_valueAnim->start();
}

void ProgressWidget::taskDestroyed()
{
    m_task = nullptr;
}
