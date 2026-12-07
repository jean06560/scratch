#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "store.h"
#include "theme.h"

class ScratchTests : public QObject {
    Q_OBJECT

private slots:
    void titleIsFirstNonBlankLine() {
        QTemporaryDir dir;
        Store store(dir.path());
        Note *note = store.notes().first();
        QVERIFY(note->title().isEmpty());
        note->doc->setPlainText("\n  Hello  \nsecond");
        QCOMPARE(note->title(), QString("Hello"));
    }

    void draftsSurviveARestart() {
        QTemporaryDir dir;
        {
            Store store(dir.path());
            store.notes().first()->doc->setPlainText("kept");
            store.add("second");
            store.setZoom(2);
        }
        Store again(dir.path());
        QCOMPARE(again.notes().size(), 2);
        QCOMPARE(again.notes().at(0)->doc->toPlainText(), QString("kept"));
        QCOMPARE(again.notes().at(1)->doc->toPlainText(), QString("second"));
        QCOMPARE(again.zoom(), 2);
    }

    void closingGoesToTheTrashAndComesBack() {
        QTemporaryDir dir;
        Store store(dir.path());
        store.notes().first()->doc->setPlainText("precious");
        store.add("other");
        QVERIFY(store.close(0));
        QCOMPARE(store.notes().size(), 1);
        QCOMPARE(store.trashCount(), 1);
        Note *back = store.restore();
        QVERIFY(back);
        QCOMPARE(back->doc->toPlainText(), QString("precious"));
        QCOMPARE(store.notes().indexOf(back), 0);
        QCOMPARE(store.trashCount(), 0);
    }

    void closingAnEmptyNoteLeavesNoTrash() {
        QTemporaryDir dir;
        Store store(dir.path());
        QVERIFY(!store.close(0));
        QCOMPARE(store.trashCount(), 0);
        QCOMPARE(store.notes().size(), 1);  // there is always one tab
    }

    void trashSurvivesARestart() {
        QTemporaryDir dir;
        {
            Store store(dir.path());
            store.notes().first()->doc->setPlainText("gone but kept");
            store.close(0);
        }
        Store again(dir.path());
        QCOMPARE(again.trashCount(), 1);
        QCOMPARE(again.restore()->doc->toPlainText(), QString("gone but kept"));
    }

    void savingLinksTheNoteAndTracksChanges() {
        QTemporaryDir dir;
        Store store(dir.path());
        Note *note = store.notes().first();
        note->doc->setPlainText("one");
        QVERIFY(!note->modified);  // never saved: always a draft

        const QString path = dir.filePath("out/one.txt");
        QString error;
        QVERIFY(store.save(note, path, &error));
        QVERIFY(!note->modified);
        QCOMPARE(note->path, path);

        note->doc->setPlainText("two");
        QVERIFY(note->modified);
        note->doc->setPlainText("one");
        QVERIFY(!note->modified);

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("one"));
    }

    void linkedDraftStaysModifiedAfterARestart() {
        QTemporaryDir dir;
        const QString path = dir.filePath("n.txt");
        {
            Store store(dir.path() + "/state");
            Note *note = store.notes().first();
            note->doc->setPlainText("saved");
            QString error;
            QVERIFY(store.save(note, path, &error));
            note->doc->setPlainText("edited");
        }
        Store again(dir.path() + "/state");
        QCOMPARE(again.notes().first()->doc->toPlainText(), QString("edited"));
        QVERIFY(again.notes().first()->modified);
    }

    void openingTheSameFileTwiceReusesTheTab() {
        QTemporaryDir dir;
        QFile file(dir.filePath("a.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("héllo");
        file.close();

        Store store(dir.path() + "/state");
        QString error;
        Note *first = store.open(file.fileName(), &error);
        QVERIFY(first);
        QCOMPARE(first->doc->toPlainText(), QString("héllo"));
        QCOMPARE(store.open(file.fileName(), &error), first);
        QCOMPARE(store.notes().size(), 2);
    }

    void binaryFilesAreRefused() {
        QTemporaryDir dir;
        QFile file(dir.filePath("b.bin"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray("a\0b", 3));
        file.close();
        Store store(dir.path() + "/state");
        QString error;
        QVERIFY(!store.open(file.fileName(), &error));
        QVERIFY(!error.isEmpty());
    }

    void damagedSessionRecoversDrafts() {
        QTemporaryDir dir;
        {
            Store store(dir.path());
            store.notes().first()->doc->setPlainText("rescued");
        }
        QFile session(dir.filePath("session.json"));
        QVERIFY(session.open(QIODevice::WriteOnly | QIODevice::Truncate));
        session.write("{ not json");
        session.close();
        Store again(dir.path());
        QCOMPARE(again.notes().first()->doc->toPlainText(), QString("rescued"));
    }

    void movingKeepsTheCurrentNote() {
        QTemporaryDir dir;
        Store store(dir.path());
        store.notes().first()->doc->setPlainText("a");
        store.add("b");
        store.add("c");
        store.setCurrent(0);
        store.move(0, 2);
        QCOMPARE(store.current(), 2);
        QCOMPARE(store.notes().at(2)->doc->toPlainText(), QString("a"));
    }

    void fileNameComesFromTheTitle() {
        QTemporaryDir dir;
        Store store(dir.path());
        store.notes().first()->doc->setPlainText("a/b: c?");
        QCOMPARE(Store::fileNameFor(store.notes().first()), QString("a b c.txt"));
    }

    void themeFallsBackAndReadsColors() {
        QTemporaryDir dir;
        Theme fallback(dir.path());
        QCOMPARE(fallback.palette().accent, QColor("#FFD60A"));

        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("mode = \"light\"\naccent = \"#112233\"\nbackground = \"#f0e6d3\"\n");
        colors.close();
        Theme theme(dir.path());
        QCOMPARE(theme.palette().accent, QColor("#112233"));
        QCOMPARE(theme.palette().background, QColor("#f0e6d3"));
        QVERIFY(!theme.palette().dark);
    }

    void themeFollowsHyprlandRounding() {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        theme.refreshRounding();
        QTRY_COMPARE(theme.radius(), 6);
    }
};

QTEST_MAIN(ScratchTests)
#include "scratch_tests.moc"
