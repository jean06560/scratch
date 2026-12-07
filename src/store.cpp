#include "store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPlainTextDocumentLayout>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTextBlock>
#include <QUuid>

namespace {
constexpr int kMaxTrash = 100;
constexpr qint64 kTrashDays = 30;
constexpr qint64 kMaxFileBytes = 10 * 1024 * 1024;
}

QString Note::title() const { return Store::titleOf(doc); }

QString Store::titleOf(const QTextDocument *doc) {
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        const QString line = block.text().trimmed();
        if (!line.isEmpty())
            return line.left(80);
    }
    return {};
}

// A file name a portal dialog can offer: the first line, minus characters
// that no file system likes.
QString Store::fileNameFor(const Note *note) {
    QString name = note->title();
    name.replace(QRegularExpression(R"([/\\:*?"<>|\x00-\x1f])"), " ");
    name = name.simplified().left(50).trimmed();
    while (name.startsWith('.'))
        name.remove(0, 1);
    return (name.isEmpty() ? QStringLiteral("note") : name) + ".txt";
}

Store::Store(const QString &stateDirectory, QObject *parent) : QObject(parent) {
    if (stateDirectory.isEmpty()) {
        const QString base = qEnvironmentVariableIsEmpty("XDG_STATE_HOME")
                                 ? QDir::homePath() + "/.local/state"
                                 : qEnvironmentVariable("XDG_STATE_HOME");
        m_directory = base + "/scratch";
    } else {
        m_directory = stateDirectory;
    }
    QDir().mkpath(m_directory + "/drafts");
    QDir().mkpath(m_directory + "/trash");

    // Typing is saved shortly after the last key, so a crash costs a moment of
    // text at most.
    m_timer.setSingleShot(true);
    m_timer.setInterval(300);
    connect(&m_timer, &QTimer::timeout, this, &Store::flush);

    load();
    if (m_notes.isEmpty())
        add();
    m_current = qBound(0, m_current, int(m_notes.size()) - 1);
}

Store::~Store() { flush(); }

bool Store::writeAtomically(const QString &path, const QByteArray &data, QString *error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

// Reads a text file, refusing what is not UTF-8 text so saving never mangles it.
bool Store::readText(const QString &path, QString *text, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return false;
    }
    if (file.size() > kMaxFileBytes) {
        *error = tr("file is too large");
        return false;
    }
    const QByteArray bytes = file.readAll();
    QStringDecoder decoder(QStringConverter::Utf8, QStringConverter::Flag::ConvertInitialBom);
    const QString decoded = decoder(bytes);
    if (decoder.hasError() || bytes.contains('\0')) {
        *error = tr("not a UTF-8 text file");
        return false;
    }
    *text = decoded;
    return true;
}

Note *Store::makeNote(const QString &id, const QString &text, const QString &path, int cursor) {
    auto *note = new Note;
    note->id = id;
    note->path = path;
    note->cursor = cursor;
    note->doc = new QTextDocument(this);
    note->doc->setDocumentLayout(new QPlainTextDocumentLayout(note->doc));
    note->doc->setPlainText(text);
    note->doc->clearUndoRedoStacks();
    if (!path.isEmpty()) {
        // The disk copy is compared as the document normalizes it (line endings).
        QString disk, ignored;
        if (readText(path, &disk, &ignored)) {
            QTextDocument normalized;
            normalized.setPlainText(disk);
            note->savedText = normalized.toPlainText();
        }
    }
    refreshModified(note);
    connect(note->doc, &QTextDocument::contentsChanged, this, [this, note] { textChanged(note); });
    return note;
}

void Store::refreshModified(Note *note) {
    if (note->path.isEmpty()) {
        note->modified = false;
        return;
    }
    // characterCount() includes the final paragraph separator, so unequal
    // lengths settle it without building the whole string.
    note->modified = note->doc->characterCount() - 1 != note->savedText.size()
                     || note->doc->toPlainText() != note->savedText;
}

void Store::textChanged(Note *note) {
    note->dirty = true;
    refreshModified(note);
    emit noteChanged(note);
    m_timer.start();
}

void Store::touchSession() {
    m_sessionDirty = true;
    m_timer.start();
}

void Store::load() {
    QFile file(m_directory + "/session.json");
    if (!file.exists()) {
        recoverDrafts();
        return;
    }
    QJsonParseError parseError;
    const QJsonObject session = QJsonDocument::fromJson(file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(),
                                                        &parseError).object();
    if (parseError.error != QJsonParseError::NoError || !session.contains("notes")) {
        // A damaged session must not hide the drafts that are still on disk.
        recoverDrafts();
        return;
    }

    for (const auto &value : session.value("notes").toArray()) {
        const QJsonObject o = value.toObject();
        const QString id = o.value("id").toString(), path = o.value("path").toString();
        if (id.isEmpty())
            continue;
        QString text, error;
        if (!readText(draftPath(id), &text, &error) && !path.isEmpty())
            readText(path, &text, &error);
        m_notes.append(makeNote(id, text, path, o.value("cursor").toInt()));
    }
    m_current = session.value("current").toInt();
    m_zoom = session.value("zoom").toInt();
    m_proportional = session.value("proportional").toBool();

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (const auto &value : session.value("trash").toArray()) {
        const QJsonObject o = value.toObject();
        Trashed t{o.value("id").toString(), o.value("title").toString(), o.value("path").toString(),
                  o.value("cursor").toInt(), o.value("index").toInt(), qint64(o.value("closed").toDouble())};
        if (t.id.isEmpty())
            continue;
        if (now - t.closed > kTrashDays * 86400 || m_trash.size() >= kMaxTrash)
            QFile::remove(trashPath(t.id));
        else
            m_trash.append(t);
    }
}

void Store::recoverDrafts() {
    QFileInfoList drafts = QDir(m_directory + "/drafts").entryInfoList({"*.txt"}, QDir::Files, QDir::Time | QDir::Reversed);
    for (const QFileInfo &info : drafts) {
        QString text, error;
        if (readText(info.absoluteFilePath(), &text, &error))
            m_notes.append(makeNote(info.completeBaseName(), text, {}, 0));
    }
}

void Store::flush() {
    m_timer.stop();
    for (Note *note : std::as_const(m_notes)) {
        if (!note->dirty)
            continue;
        // A failed draft write stays dirty and is retried on the next flush.
        if (writeAtomically(draftPath(note->id), note->doc->toPlainText().toUtf8()))
            note->dirty = false;
    }

    QJsonArray notes, trash;
    for (const Note *note : std::as_const(m_notes))
        notes.append(QJsonObject{{"id", note->id}, {"path", note->path}, {"cursor", note->cursor}});
    for (const Trashed &t : std::as_const(m_trash))
        trash.append(QJsonObject{{"id", t.id}, {"title", t.title}, {"path", t.path}, {"cursor", t.cursor},
                                 {"index", t.index}, {"closed", double(t.closed)}});
    const QJsonObject session{{"version", 1}, {"current", m_current}, {"zoom", m_zoom}, {"proportional", m_proportional}, {"notes", notes}, {"trash", trash}};
    if (writeAtomically(m_directory + "/session.json", QJsonDocument(session).toJson(QJsonDocument::Compact)))
        m_sessionDirty = false;
}

void Store::setCurrent(int index) {
    if (index < 0 || index >= m_notes.size() || index == m_current)
        return;
    m_current = index;
    touchSession();
}

void Store::setZoom(int zoom) {
    m_zoom = zoom;
    touchSession();
}

void Store::setProportional(bool on) {
    m_proportional = on;
    touchSession();
}

Note *Store::add(const QString &text, int index) {
    Note *note = makeNote(QUuid::createUuid().toString(QUuid::WithoutBraces), text, {}, 0);
    note->dirty = true;
    m_notes.insert(index < 0 ? m_notes.size() : qMin(index, int(m_notes.size())), note);
    m_current = m_notes.indexOf(note);
    touchSession();
    return note;
}

Note *Store::open(const QString &path, QString *error) {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    for (Note *note : std::as_const(m_notes)) {
        if (!note->path.isEmpty() && QFileInfo(note->path).canonicalFilePath() == canonical) {
            m_current = m_notes.indexOf(note);
            touchSession();
            return note;
        }
    }
    QString text;
    if (!readText(path, &text, error))
        return nullptr;
    Note *note = makeNote(QUuid::createUuid().toString(QUuid::WithoutBraces), text, path, 0);
    note->dirty = true;
    m_notes.append(note);
    m_current = m_notes.size() - 1;
    touchSession();
    return note;
}

bool Store::save(Note *note, const QString &path, QString *error) {
    const QString text = note->doc->toPlainText();
    if (!writeAtomically(path, text.toUtf8(), error))
        return false;
    note->path = path;
    note->savedText = text;
    refreshModified(note);
    touchSession();
    emit noteChanged(note);
    return true;
}

bool Store::close(int index, bool trashIt) {
    if (index < 0 || index >= m_notes.size())
        return false;
    Note *note = m_notes.at(index);
    const bool keep = trashIt && !(note->path.isEmpty() && note->doc->isEmpty());
    if (keep) {
        // The trash copy is written before the draft goes, so the text is never
        // on disk nowhere.
        if (writeAtomically(trashPath(note->id), note->doc->toPlainText().toUtf8())) {
            m_trash.append({note->id, note->title(), note->path, note->cursor, index,
                            QDateTime::currentSecsSinceEpoch()});
            while (m_trash.size() > kMaxTrash)
                QFile::remove(trashPath(m_trash.takeFirst().id));
        }
    }
    QFile::remove(draftPath(note->id));
    m_notes.removeAt(index);
    delete note->doc;
    delete note;

    if (m_notes.isEmpty())
        add();
    else if (index < m_current)
        --m_current;
    m_current = qBound(0, m_current, int(m_notes.size()) - 1);
    flush();
    return keep;
}

Note *Store::restore() {
    if (m_trash.isEmpty())
        return nullptr;
    const Trashed t = m_trash.takeLast();
    QString text, error;
    readText(trashPath(t.id), &text, &error);
    QFile::remove(trashPath(t.id));
    Note *note = makeNote(t.id, text, t.path, t.cursor);
    note->dirty = true;
    m_notes.insert(qMin(t.index, int(m_notes.size())), note);
    m_current = m_notes.indexOf(note);
    flush();
    return note;
}

void Store::move(int from, int to) {
    if (from == to || from < 0 || to < 0 || from >= m_notes.size() || to >= m_notes.size())
        return;
    m_notes.move(from, to);
    if (m_current == from)
        m_current = to;
    else if (from < m_current && m_current <= to)
        --m_current;
    else if (to <= m_current && m_current < from)
        ++m_current;
    touchSession();
}
