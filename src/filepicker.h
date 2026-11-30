#pragma once

#include <QList>
#include <QObject>
#include <QStringList>
#include <QUrl>

// Open and save dialogs, behind an interface so tests can inject a fake and
// the real one can go through the desktop portal.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~FilePicker() = default;

    virtual void openFiles(const QString &folder) = 0;
    // formatIds are offered as filters, currentFormat preselected. `purpose`
    // rides along to the answer so the caller knows which request it was.
    virtual void saveFile(const QString &purpose, const QUrl &suggestedUrl, const QStringList &formatIds,
                          const QString &currentFormat) = 0;

signals:
    void opened(const QList<QUrl> &urls);
    // formatId is the filter the user left selected, if the portal said.
    void saved(const QString &purpose, const QUrl &url, const QString &formatId);
    void cancelled();
    void failed(const QString &message);
};
