#ifndef MESSAGE_CONFIG_H
#define MESSAGE_CONFIG_H

#include <QString>
#include <QVector>

struct MessageItem
{
    QString name;
    QString content;
};

class MessageConfig
{
public:
    // 配置只暴露 name/content 两要素，和用户约定保持一致。
    static bool loadFromFile(const QString &file_path,
                             QVector<MessageItem> *items,
                             QString *error);
};

#endif // MESSAGE_CONFIG_H
