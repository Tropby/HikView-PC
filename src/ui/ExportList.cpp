#include "ui/ExportList.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

using Error = VlcRecorder::Error;

ExportList::ExportList(GridView::AccessLookup lookup, QWidget *parent)
    : QWidget(parent)
    , m_lookup(std::move(lookup))
    , m_text(new QLabel(this))
    , m_progress(new QProgressBar(this))
    , m_cancel(new QPushButton(tr("Abbrechen"), this))
    , m_show(new QPushButton(tr("Ordner öffnen"), this))
    , m_close(new QPushButton(tr("Schließen"), this))
{
    m_text->setWordWrap(true);
    m_text->setTextFormat(Qt::PlainText);
    m_text->setObjectName(QStringLiteral("exportText"));
    m_progress->setRange(0, 1000);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(6);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(6);
    layout->addWidget(m_text);
    layout->addWidget(m_progress);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_show);
    buttons->addWidget(m_close);
    layout->addLayout(buttons);
    connect(m_cancel, &QPushButton::clicked, this, &ExportList::cancelAll);
    connect(m_close, &QPushButton::clicked, this, &QWidget::hide);
    connect(m_show, &QPushButton::clicked, this, [this] {
        // Opens the folder with the file selected.
        QProcess explorer;
        explorer.setProgram(QStringLiteral("explorer.exe"));
        explorer.setNativeArguments(QStringLiteral("/select,\"%1\"")
                                        .arg(QDir::toNativeSeparators(m_lastFile)));
        explorer.startDetached();
    });
    hide();
}

void ExportList::add(const ExportJob &job)
{
    m_waiting.enqueue(job);
    if (m_exporter)
        showProgress();
    else
        startNext();
}

void ExportList::cancelAll()
{
    m_waiting.clear();
    if (!m_exporter)
        return;
    m_exporter->disconnect(this);
    delete std::exchange(m_exporter, nullptr); // removes the unfinished file
    m_lastFile.clear();
    showResult(tr("Export abgebrochen"));
}

void ExportList::startNext()
{
    if (m_waiting.isEmpty())
        return;
    m_current = m_waiting.dequeue();
    const auto access = m_lookup(m_current.camera.device);
    if (!access)
        return exportFinished(Error::LoginRejected);
    m_exporter = new Exporter(m_current, access->device, access->credentials, this);
    connect(m_exporter, &Exporter::progressChanged, this, &ExportList::showProgress);
    connect(m_exporter, &Exporter::finished, this, &ExportList::exportFinished,
            Qt::QueuedConnection);
    m_exporter->start();
    showProgress();
}

void ExportList::exportFinished(Error error)
{
    if (m_exporter)
        std::exchange(m_exporter, nullptr)->deleteLater();
    const QString name = QFileInfo(m_current.file).fileName();
    m_lastFile.clear();
    switch (error) {
    case Error::None:
        m_lastFile = m_current.file;
        showResult(tr("Gespeichert: %1").arg(name));
        break;
    case Error::Interrupted:
        m_lastFile = m_current.file;
        showResult(tr("Unvollständig gespeichert, die Verbindung brach ab: %1").arg(name));
        break;
    case Error::LoginRejected: {
        const Device device = m_current.camera.device;
        // The other jobs must not try the same login.
        m_waiting.removeIf([&](const ExportJob &job) { return job.camera.device.isSameAs(device); });
        showResult(tr("Export nicht möglich: Anmeldung abgelehnt"));
        emit loginRejected(device);
        break;
    }
    case Error::CannotWrite:
        showResult(tr("Die Datei konnte nicht geschrieben werden: %1").arg(name));
        break;
    case Error::EngineFailed:
    case Error::NoData:
        showResult(tr("Der Rekorder hat für den Export nichts geliefert: %1").arg(name));
        break;
    }
    startNext();
}

void ExportList::showProgress()
{
    if (!m_exporter)
        return;
    QString text = tr("Export: %1\n%2 %").arg(m_current.camera.title())
                       .arg(int(m_exporter->progress() * 100));
    if (m_exporter->isSlow())
        text += tr(" in normaler Geschwindigkeit, der Rekorder bietet keinen Download");
    if (!m_waiting.isEmpty())
        text += tr(", danach noch %1").arg(m_waiting.size());
    m_text->setText(text);
    m_progress->setValue(int(m_exporter->progress() * 1000));
    m_progress->show();
    m_cancel->show();
    m_show->hide();
    m_close->hide();
    show();
}

void ExportList::showResult(const QString &text)
{
    m_text->setText(text);
    m_progress->hide();
    m_cancel->hide();
    m_show->setVisible(QFileInfo::exists(m_lastFile));
    m_close->show();
    show();
    emit messageShown(text);
}
