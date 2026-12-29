#pragma once

#include "ui/Exporter.h"
#include "ui/GridView.h"

#include <QQueue>
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;

// Saves periods one after the other and shows how far it has got. Hidden without jobs.
class ExportList : public QWidget
{
    Q_OBJECT

public:
    explicit ExportList(GridView::AccessLookup lookup, QWidget *parent = nullptr);

    void add(const ExportJob &job);
    void cancelAll();
    bool isBusy() const { return m_exporter != nullptr; }

signals:
    void messageShown(const QString &text);
    void loginRejected(const Device &device);

private:
    void startNext();
    void exportFinished(VlcRecorder::Error error);
    void showProgress();
    void showResult(const QString &text);

    GridView::AccessLookup m_lookup;
    QQueue<ExportJob> m_waiting;
    ExportJob m_current;
    Exporter *m_exporter = nullptr;
    QString m_lastFile;
    QLabel *m_text;
    QProgressBar *m_progress;
    QPushButton *m_cancel;
    QPushButton *m_show;
    QPushButton *m_close;
};
