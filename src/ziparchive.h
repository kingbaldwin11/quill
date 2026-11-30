#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>

// Just enough zip for office documents: .docx and .odt are zip containers of
// XML files. Reads stored and deflated entries, writes deflated ones (and a
// stored first entry when asked, which ODF's "mimetype" requires).
namespace Zip {

struct Entry {
    QString name;
    QByteArray data;
    bool store = false;
};

bool read(const QByteArray &archive, QHash<QString, QByteArray> *files, QString *error);
QByteArray write(const QList<Entry> &entries);

} // namespace Zip
