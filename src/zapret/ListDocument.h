#pragma once

#include <QSet>
#include <QStringList>

struct ListDocument
{
    static const QStringList names;
    struct Line {
        int start;
        int length;
        QString text;
        QString issue;
        bool comment;
    };

    QByteArray bytes;
    QList<Line> lines;
    QSet<QString> keys;
    int issues = 0;
    int errorLine = 0;

    QString parse(const QByteArray &raw, bool ip);
    QString append(QByteArray input, bool ip);
    void remove(int row, bool ip);
    bool canSave(int index) const;
};
