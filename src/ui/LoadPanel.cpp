#include "ui/LoadPanel.h"

#include <QGridLayout>
#include <QLabel>
#include <QLocale>

namespace {

QString percent(double value) { return QStringLiteral("%1 %").arg(qRound(value)); }

QString memory(double megabytes)
{
    return megabytes < 1000 ? QStringLiteral("%1 MB").arg(qRound(megabytes))
                            : QLocale().toString(megabytes / 1024, 'f', 1) + QStringLiteral(" GB");
}

} // namespace

LoadPanel::LoadPanel(std::function<GridView::StreamCount()> streams, QWidget *parent)
    : QWidget(parent), m_count(std::move(streams))
{
    auto *layout = new QGridLayout(this);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setHorizontalSpacing(8);
    layout->setVerticalSpacing(2);
    layout->setColumnStretch(1, 1);
    layout->setColumnStretch(3, 1);
    const auto add = [&](const QString &title, const QString &name, int row, int column) {
        auto *caption = new QLabel(title, this);
        caption->setObjectName(QStringLiteral("status"));
        auto *value = new QLabel(QStringLiteral("–"), this);
        value->setObjectName(name);
        layout->addWidget(caption, row, column);
        layout->addWidget(value, row, column + 1);
        return value;
    };
    m_cpu = add(tr("CPU"), QStringLiteral("cpu"), 0, 0);
    m_gpu = add(tr("GPU"), QStringLiteral("gpu"), 0, 2);
    m_memory = add(tr("RAM"), QStringLiteral("memory"), 1, 0);
    m_streams = add(tr("Streams"), QStringLiteral("streams"), 1, 2);
    connect(&m_monitor, &LoadMonitor::measured, this, &LoadPanel::showLoad);
}

void LoadPanel::showLoad(const LoadValues &load)
{
    m_cpu->setText(percent(load.cpu.program));
    m_cpu->setToolTip(tr("Dieses Programm: %1\nGanzer PC: %2")
                          .arg(percent(load.cpu.program), percent(load.cpu.total)));
    m_memory->setText(memory(load.memory.program));
    m_memory->setToolTip(tr("Dieses Programm: %1\nGanzer PC: %2 von %3")
                             .arg(memory(load.memory.program), memory(load.memory.total),
                                  memory(load.installedMemory)));
    m_gpu->setText(load.hasGpu ? percent(load.gpu.program) : QStringLiteral("–"));
    m_gpu->setToolTip(load.hasGpu ? tr("Dieses Programm: %1\nGanzer PC: %2")
                                        .arg(percent(load.gpu.program), percent(load.gpu.total))
                                  : tr("Windows liefert für diese Grafikkarte keine Werte."));
    updateStreams();
}

void LoadPanel::updateStreams()
{
    const GridView::StreamCount count = m_count();
    m_streams->setText(count.background > 0
                           ? QStringLiteral("%1 + %2").arg(count.visible).arg(count.background)
                           : QString::number(count.visible));
    m_streams->setToolTip(tr("Sichtbar: %1\nIm Hintergrund: %2\nNoch ohne Bild: %3")
                              .arg(count.visible).arg(count.background).arg(count.pending));
}

void LoadPanel::showEvent(QShowEvent *)
{
    updateStreams();
    m_monitor.setActive(true);
}

void LoadPanel::hideEvent(QHideEvent *) { m_monitor.setActive(false); }
