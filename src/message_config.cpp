#include "message_config.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#if defined(_MSC_VER)
#pragma execution_character_set("utf-8")
#endif


namespace {

bool appendMessageFromObject(const QJsonObject &object,
                             QVector<MessageItem> *items,
                             QString *error)
{
    const QString name = object.value("name").toString().trimmed();
    const QString content = object.value("content").toString();
    if (name.isEmpty()) {
        if (error) {
            *error = "指令项缺少 name";
        }
        return false;
    }

    MessageItem item;
    item.name = name;
    item.content = content;
    items->append(item);
    return true;
}

} // namespace

bool MessageConfig::loadFromFile(const QString &file_path,
                                 QVector<MessageItem> *items,
                                 QString *error)
{
    if (!items) {
        if (error) {
            *error = "items 指针为空";
        }
        return false;
    }
    items->clear();

    QFile file(file_path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    QJsonParseError parse_error;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError) {
        if (error) {
            *error = parse_error.errorString();
        }
        return false;
    }

    QJsonArray array;
    if (doc.isObject()) {
        array = doc.object().value("messages").toArray();
    } else if (doc.isArray()) {
        array = doc.array();
    }

    if (array.isEmpty()) {
        if (error) {
            *error = "未找到 messages 数组";
        }
        return false;
    }

    for (int i = 0; i < array.size(); ++i) {
        if (!array.at(i).isObject()) {
            if (error) {
                *error = QString("第 %1 个指令项不是对象").arg(i);
            }
            return false;
        }
        if (!appendMessageFromObject(array.at(i).toObject(), items, error)) {
            return false;
        }
    }
    return true;
}
