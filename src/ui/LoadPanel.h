#pragma once

#include "system/LoadMonitor.h"
#include "ui/GridView.h"

#include <QWidget>

#include <functional>

class QLabel;

// Shows how much the program demands of the computer. Only measures while it is visible.
class LoadPanel : public QWidget
{
    Q_OBJECT

public:
    explicit LoadPanel(std::function<GridView::StreamCount()> streams, QWidget *parent = nullptr);

    void showLoad(const LoadValues &load);
    void updateStreams();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    std::function<GridView::StreamCount()> m_count;
    QLabel *m_cpu;
    QLabel *m_memory;
    QLabel *m_gpu;
    QLabel *m_streams;
    LoadMonitor m_monitor;
};
