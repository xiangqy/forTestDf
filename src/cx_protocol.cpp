#include "cx_protocol.h"

#include <QJsonDocument>
#include <QRegExp>
#include <QTextCodec>
#include <string.h>
#if defined(_MSC_VER)
#pragma execution_character_set("utf-8")
#endif


namespace {

double rawDbToDbm(quint8 value)
{
    return static_cast<double>(value) - 160.0;
}

double rawPositionToDegree(quint16 value)
{
    return static_cast<double>(value) / 10.0;
}

bool isLikelyText(const QByteArray &payload)
{
    // 调试工具只用于识别和打印类型，文本判定偏保守，避免把二进制误显示成乱码。
    for (int i = 0; i < payload.size(); ++i) {
        const uchar c = static_cast<uchar>(payload.at(i));
        if (c == 0 || c == '\r' || c == '\n' || c == '\t') {
            continue;
        }
        if (c < 0x20 || c > 0x7e) {
            return false;
        }
    }
    return true;
}

QByteArray trimTrailingZeros(const QByteArray &payload)
{
    QByteArray result = payload;
    while (!result.isEmpty() && result.at(result.size() - 1) == '\0') {
        result.chop(1);
    }
    return result;
}

void setParseError(protocol::ParsedPayloadInfo *info, const QString &message)
{
    if (!info) {
        return;
    }
    info->parse_ok = false;
    info->summary = message;
    info->detail = message;
}

protocol::ParsedPayloadInfo parseNarrowbandPayload(const protocol::CxFrame &frame)
{
    protocol::ParsedPayloadInfo info;
    info.frame_type = protocol::packageTypeName(frame.package_type);
    info.data_type = "窄带测向数据";
    info.qt_type = "窄带测向定长结构";

    const int fixed_size = static_cast<int>(sizeof(protocol::NarrowbandPositionPackageFixed));
    if (frame.payload.size() < fixed_size) {
        setParseError(&info, QString("载荷长度不足：字节=%1 需要=%2")
            .arg(frame.payload.size())
            .arg(fixed_size));
        return info;
    }

    protocol::NarrowbandPositionPackageFixed fixed;
    memcpy(&fixed, frame.payload.constData(), sizeof(fixed));
    if (fixed.group_size < 0 || fixed.point_size < 0) {
        setParseError(&info, QString("无效的 group_size=%1 point_size=%2")
            .arg(fixed.group_size)
            .arg(fixed.point_size));
        return info;
    }

    const int item_size = static_cast<int>(sizeof(protocol::NarrowbandPositionDataFixed))
        + fixed.point_size;
    const int required_size = fixed_size + fixed.group_size * item_size;
    if (frame.payload.size() < required_size) {
        setParseError(&info, QString("窄带载荷不完整：字节=%1 需要=%2 组数=%3 单项=%4")
            .arg(frame.payload.size())
            .arg(required_size)
            .arg(fixed.group_size)
            .arg(item_size));
        return info;
    }

    QString first_point = "--";
    if (fixed.group_size > 0) {
        protocol::NarrowbandPositionDataFixed point;
        memcpy(&point, frame.payload.constData() + fixed_size, sizeof(point));
        first_point = QString("首点=电平:%1dBm 方位:%2度 原始电平:%3 原始方位:%4")
            .arg(rawDbToDbm(point.db_value), 0, 'f', 1)
            .arg(rawPositionToDegree(point.position_value), 0, 'f', 1)
            .arg(point.db_value)
            .arg(point.position_value);
    }

    info.summary = QString("中心频率=%1Hz RBW=%2 组数=%3 点大小=%4")
        .arg(fixed.fc)
        .arg(fixed.rbw, 0, 'f', 3)
        .arg(fixed.group_size)
        .arg(fixed.point_size);
    info.detail = info.summary + "\n" + first_point;
    return info;
}

protocol::ParsedPayloadInfo parseWidebandPayload(const protocol::CxFrame &frame)
{
    protocol::ParsedPayloadInfo info;
    info.frame_type = protocol::packageTypeName(frame.package_type);
    info.data_type = "宽带测向数据";
    info.qt_type = "宽带测向定长结构";

    const int fixed_size = static_cast<int>(sizeof(protocol::WidebandPositionPackageFixed));
    if (frame.payload.size() < fixed_size) {
        setParseError(&info, QString("载荷长度不足：字节=%1 需要=%2")
            .arg(frame.payload.size())
            .arg(fixed_size));
        return info;
    }

    protocol::WidebandPositionPackageFixed fixed;
    memcpy(&fixed, frame.payload.constData(), sizeof(fixed));
    if (fixed.result_count < 0 || fixed.times_count < 0) {
        setParseError(&info, QString("无效的 result_count=%1 times_count=%2")
            .arg(fixed.result_count)
            .arg(fixed.times_count));
        return info;
    }

    const int time_bytes = fixed.times_count * static_cast<int>(sizeof(protocol::WidebandTimeData));
    const int position_offset = fixed_size + time_bytes;
    const int required_size = position_offset
        + fixed.result_count * static_cast<int>(sizeof(protocol::WidebandPositionData));
    if (frame.payload.size() < required_size) {
        setParseError(&info, QString("宽带载荷不完整：字节=%1 需要=%2 结果数=%3 时间数=%4")
            .arg(frame.payload.size())
            .arg(required_size)
            .arg(fixed.result_count)
            .arg(fixed.times_count));
        return info;
    }

    QString first_point = "--";
    if (fixed.result_count > 0) {
        protocol::WidebandPositionData point;
        memcpy(&point, frame.payload.constData() + position_offset, sizeof(point));
        first_point = QString("首频=%1Hz 首点=电平:%2dBm 方位:%3度 原始电平:%4 原始方位:%5")
            .arg(fixed.start_freq)
            .arg(rawDbToDbm(point.db_value), 0, 'f', 1)
            .arg(rawPositionToDegree(point.position_value), 0, 'f', 1)
            .arg(point.db_value)
            .arg(point.position_value);
    }

    info.summary = QString("频段=%1-%2Hz RBW=%3kHz 结果数=%4 时间数=%5")
        .arg(fixed.start_freq)
        .arg(fixed.end_freq)
        .arg(fixed.rbw, 0, 'f', 3)
        .arg(fixed.result_count)
        .arg(fixed.times_count);
    info.detail = info.summary + "\n" + first_point;
    return info;
}

protocol::ParsedPayloadInfo parseTextOrGenericPayload(const protocol::CxFrame &frame)
{
    protocol::ParsedPayloadInfo info;
    info.frame_type = protocol::packageTypeName(frame.package_type);

    const QByteArray payload = trimTrailingZeros(frame.payload).trimmed();
    QJsonParseError json_error;
    const QJsonDocument json = QJsonDocument::fromJson(payload, &json_error);
    if (json_error.error == QJsonParseError::NoError && !json.isNull()) {
        if (json.isObject()) {
            info.data_type = "JSON 对象";
            info.qt_type = "Qt 映射 QVariantMap";
        } else if (json.isArray()) {
            info.data_type = "JSON 数组";
            info.qt_type = "Qt 列表 QVariantList";
        } else {
            info.data_type = "JSON 值";
            info.qt_type = "Qt 变量 QVariant";
        }
        info.summary = QString("JSON 字节=%1").arg(payload.size());
        info.detail = QString::fromUtf8(payload);
        return info;
    }

    if (isLikelyText(payload)) {
        info.data_type = "文本";
        info.qt_type = "字符串 QString";
        info.summary = QString("文本字节=%1").arg(payload.size());
        info.detail = QString::fromLocal8Bit(payload);
        return info;
    }

    info.data_type = "二进制";
    info.qt_type = "字节数组 QByteArray";
    info.summary = QString("二进制字节=%1").arg(frame.payload.size());
    info.detail = protocol::toHexPreview(frame.payload, 96);
    return info;
}

} // namespace

namespace protocol {

ParsedPayloadInfo::ParsedPayloadInfo()
    : parse_ok(true)
{
}

CxTextCommandBuilder::CxTextCommandBuilder()
    : m_device_number("02NJHMLSQY0001"),
      m_next_sequence(1)
{
}

void CxTextCommandBuilder::setDeviceNumber(const QString &device_number)
{
    const QString trimmed = device_number.trimmed();
    if (!trimmed.isEmpty()) {
        m_device_number = trimmed;
    }
}

void CxTextCommandBuilder::setNextSequence(quint16 sequence)
{
    m_next_sequence = sequence == 0 ? 1 : sequence;
}

QByteArray CxTextCommandBuilder::buildTextCommand(quint16 package_type, const QString &command_text)
{
    // 这里严格复刻 signal_integration 的 CX 文本命令组包：
    // package_len 是整帧长度，payload 使用本地编码，并额外保留 1 个结尾 0。
    const QByteArray text_bytes = command_text.toLocal8Bit();
    QByteArray packet;
    packet.resize(static_cast<int>(sizeof(CxFrameHeader)) + text_bytes.size() + 1);
    memset(packet.data(), 0, static_cast<size_t>(packet.size()));

    CxFrameHeader *header = reinterpret_cast<CxFrameHeader *>(packet.data());
    header->magic_number = kCxMagicNumber;
    header->version = 0x30;
    header->over_flag = kOverFlagComplete;
    header->package_len = packet.size();
    header->package_sn = m_next_sequence++;
    if (m_next_sequence == 0) {
        m_next_sequence = 1;
    }
    header->package_type = package_type;
    writeFixedString(header->device_number, sizeof(header->device_number), m_device_number);
    header->ts_type = 0xff;
    header->reserve[0] = 0;
    header->reserve[1] = 0;
    header->mj = 5;

    memcpy(packet.data() + sizeof(CxFrameHeader),
           text_bytes.constData(),
           static_cast<size_t>(text_bytes.size()));
    return packet;
}

CxStreamFrameParser::CxStreamFrameParser()
{
}

void CxStreamFrameParser::append(const QByteArray &bytes)
{
    // TCP 是流，不保证 readyRead 一次就是完整一帧，因此先缓存再拆帧。
    if (!bytes.isEmpty()) {
        m_buffer.append(bytes);
    }
}

QVector<CxFrame> CxStreamFrameParser::takeFrames(QStringList *errors)
{
    QVector<CxFrame> frames;
    while (!m_buffer.isEmpty()) {
        const int offset = findMagic();
        if (offset < 0) {
            if (m_buffer.size() > kProtocolHeaderSize) {
                if (errors) {
                    errors->append(QString("丢弃无 CX magic 字节：%1").arg(m_buffer.size()));
                }
                m_buffer.clear();
            }
            break;
        }

        if (offset > 0) {
            if (errors) {
                errors->append(QString("丢弃 CX magic 前字节：%1").arg(offset));
            }
            m_buffer.remove(0, offset);
        }

        if (m_buffer.size() < kProtocolHeaderSize) {
            break;
        }

        CxFrame frame;
        int frame_length = 0;
        QString error;
        if (!decodeFrame(0, &frame, &frame_length, &error)) {
            if (frame_length == 0) {
                break;
            }
            if (errors) {
                errors->append(error);
            }
            m_buffer.remove(0, frame_length);
            continue;
        }

        frames.append(frame);
        m_buffer.remove(0, frame_length);
    }
    return frames;
}

void CxStreamFrameParser::clear()
{
    m_buffer.clear();
}

int CxStreamFrameParser::bufferedBytes() const
{
    return m_buffer.size();
}

int CxStreamFrameParser::findMagic() const
{
    const char b0 = static_cast<char>(kCxMagicNumber & 0xff);
    const char b1 = static_cast<char>((kCxMagicNumber >> 8) & 0xff);
    const char b2 = static_cast<char>((kCxMagicNumber >> 16) & 0xff);
    const char b3 = static_cast<char>((kCxMagicNumber >> 24) & 0xff);

    for (int i = 0; i + 3 < m_buffer.size(); ++i) {
        if (m_buffer.at(i) == b0 && m_buffer.at(i + 1) == b1
            && m_buffer.at(i + 2) == b2 && m_buffer.at(i + 3) == b3) {
            return i;
        }
    }
    return -1;
}

bool CxStreamFrameParser::decodeFrame(int offset,
                                      CxFrame *frame,
                                      int *frame_length,
                                      QString *error) const
{
    *frame_length = 0;
    if (m_buffer.size() - offset < static_cast<int>(sizeof(CxFrameHeader))) {
        return false;
    }

    CxFrameHeader header;
    memcpy(&header, m_buffer.constData() + offset, sizeof(header));
    if (header.magic_number != kCxMagicNumber) {
        *frame_length = 1;
        if (error) {
            *error = "CX magic 不匹配";
        }
        return false;
    }
    if (header.package_len < static_cast<qint32>(sizeof(CxFrameHeader))
        || header.package_len > kMaxFrameSize) {
        *frame_length = 1;
        if (error) {
            *error = QString("CX 包长度无效：%1").arg(header.package_len);
        }
        return false;
    }
    if (m_buffer.size() - offset < header.package_len) {
        // 半包不是错误，等待下一次 readyRead。
        return false;
    }

    *frame_length = header.package_len;
    frame->package_type = header.package_type;
    frame->package_sn = header.package_sn;
    frame->version = header.version;
    frame->over_flag = header.over_flag;
    frame->device_number = fixedString(header.device_number, sizeof(header.device_number));
    frame->raw_frame = m_buffer.mid(offset, header.package_len);
    frame->payload = frame->raw_frame.mid(sizeof(CxFrameHeader));
    return true;
}

QString fixedString(const char *data, int max_size)
{
    int length = 0;
    while (length < max_size && data[length] != '\0') {
        ++length;
    }
    return QString::fromLocal8Bit(data, length).trimmed();
}

void writeFixedString(char *target, int max_size, const QString &value)
{
    memset(target, 0, static_cast<size_t>(max_size));
    const QByteArray bytes = value.toLocal8Bit();
    const int copy_size = qMin(max_size, bytes.size());
    if (copy_size > 0) {
        memcpy(target, bytes.constData(), static_cast<size_t>(copy_size));
    }
}

QString packageTypeName(quint16 package_type)
{
    switch (package_type) {
    case kCxPackageAntenna:
        return "0x0001 天线控制";
    case kCxPackageLmMode:
        return "0x0203 LM 模式控制";
    case kCxPackageFreqCmdWideband:
        return "0x0204 宽带测向控制";
    case kCxPackageFreqCmd:
        return "0x0205 窄带测向控制";
    case kCxPackageCommandReply:
        return "0x0500 指令应答";
    case kCxPackageWidebandData:
        return "0x0513 宽带测向数据";
    case kCxPackageNarrowbandData:
        return "0x0514 窄带测向数据";
    default:
        return QString("0x%1 未知").arg(package_type, 4, 16, QLatin1Char('0')).toUpper();
    }
}

QString overFlagName(quint8 over_flag)
{
    switch (over_flag) {
    case kOverFlagComplete:
        return "完整";
    case kOverFlagBegin:
        return "开始";
    case kOverFlagMiddle:
        return "中间";
    case kOverFlagEnd:
        return "结束";
    default:
        return QString("未知(%1)").arg(over_flag);
    }
}

quint16 inferPackageTypeFromText(const QString &text, quint16 fallback, bool *ok)
{
    // 测向文本指令中 Type:0205 / Type:0204 等字段和 CX packageType 一一对应。
    QRegExp type_regex("Type\\s*:\\s*([0-9A-Fa-f]{4})");
    if (type_regex.indexIn(text) < 0) {
        if (ok) {
            *ok = false;
        }
        return fallback;
    }

    bool convert_ok = false;
    const quint16 value = type_regex.cap(1).toUShort(&convert_ok, 16);
    if (!convert_ok) {
        if (ok) {
            *ok = false;
        }
        return fallback;
    }

    if (ok) {
        *ok = true;
    }
    return value;
}

ParsedPayloadInfo parseCxPayload(const CxFrame &frame)
{
    if (frame.package_type == kCxPackageNarrowbandData) {
        return parseNarrowbandPayload(frame);
    }
    if (frame.package_type == kCxPackageWidebandData) {
        return parseWidebandPayload(frame);
    }
    return parseTextOrGenericPayload(frame);
}

QString toHexPreview(const QByteArray &bytes, int max_bytes)
{
    QStringList parts;
    const int count = qMin(bytes.size(), max_bytes);
    for (int i = 0; i < count; ++i) {
        parts << QString("%1")
            .arg(static_cast<uchar>(bytes.at(i)), 2, 16, QLatin1Char('0'))
            .toUpper();
    }
    if (bytes.size() > max_bytes) {
        parts << "...";
    }
    return parts.join(" ");
}

} // namespace protocol
