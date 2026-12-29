#include <QCoreApplication>
#include <QDirIterator>
#include <QTest>

// Every VLC plugin carries its license text. Only LGPL plugins may be shipped.
class TestVlcPlugins : public QObject
{
    Q_OBJECT

private slots:
    void onlyLgplPluginsAreShipped()
    {
        int count = 0;
        QDirIterator it(QCoreApplication::applicationDirPath() + "/plugins", {"*_plugin.dll"},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile file(it.next());
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QByteArray content = file.readAll();
            QVERIFY2(content.contains("terms of the GNU Lesser General Public License"),
                     qPrintable(file.fileName()));
            QVERIFY2(!content.contains("terms of the GNU General Public License"),
                     qPrintable(file.fileName()));
            ++count;
        }
        QVERIFY(count > 0);
    }
};

QTEST_GUILESS_MAIN(TestVlcPlugins)
#include "tst_vlcplugins.moc"
