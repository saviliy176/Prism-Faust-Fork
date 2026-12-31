// Licensed under the Apache-2.0 license. See README.md for details.

#pragma once

#include <QPointer>
#include <QString>
#include <QWidget>

class Task;
class QProgressBar;
class QLabel;
class QPropertyAnimation;

class ProgressWidget : public QWidget {
    Q_OBJECT
   public:
    explicit ProgressWidget(QWidget* parent = nullptr, bool show_label = true);

    /** Whether to hide the widget automatically if it's watching no running task. */
    void hideIfInactive(bool hide) { m_hide_if_inactive = hide; }

    /** Reset the displayed progress to 0 */
    void reset();

    /** The text that shows up alongside the progress bar.
     *  By default it's '%p%', with '%p' being the total progress in percentage.
     */
    void progressFormat(QString format);

   public slots:
    /** Watch the progress of a task. */
    void watch(Task* task);

    /** Watch the progress of a task, and start it if needed */
    void start(Task* task);

    /** Un-hide the widget if needed. */
    void show();

    /** Make the widget invisible. */
    void hide();

   protected:
    void changeEvent(QEvent* event) override;

   private slots:
    void handleTaskFinish();
    void handleTaskStatus(const QString& status);
    void handleTaskProgress(qint64 current, qint64 total);
    void taskDestroyed();

   private:
    void applyTokenStyle();
    void updatePercentLabel();

    QLabel* m_label = nullptr;
    QLabel* m_percentLabel = nullptr;
    QProgressBar* m_bar = nullptr;
    Task* m_task = nullptr;
    QPointer<QPropertyAnimation> m_valueAnim;
    QString m_format = QStringLiteral("%p%");
    qint64 m_rawCurrent = 0;
    qint64 m_rawTotal = 100;
    int m_targetValue = 0;

    bool m_hide_if_inactive = false;
    bool m_show_text = true;
    bool m_applyingStyle = false;
};
