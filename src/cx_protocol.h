#ifndef CX_PROTOCOL_H
#define CX_PROTOCOL_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <QVector>

namespace protocol {

// CX 与 signal_integration 项目保持一致：magic 和帧头均为设备侧测向协议格式。
const quint32 kCxMagicNumber = 0xf99feffe;
const int kProtocolHeaderSize = 32;
const int kMaxFrameSize = 64 * 1024 * 1024;

enum CxPackageType {
    kCxPackageAntenna = 0x0001,
    kCxPackageLmMode = 0x0203,
    kCxPackageFreqCmdWideband = 0x0204,
    kCxPackageFreqCmd = 0x0205,
    kCxPackageCommandReply = 0x0500,
    kCxPackageWidebandData = 0x0513,
    kCxPackageNarrowbandData = 0x0514
};

enum OverFlag {
    kOverFlagComplete = 0,
    kOverFlagBegin = 1,
    kOverFlagMiddle = 2,
    kOverFlagEnd = 3
};

#pragma pack(push, 1)

// 外部协议结构必须 1 字节对齐，字段顺序不可随意调整。
struct CxFrameHeader
{
    quint32 magic_number;
    quint8 version;
    quint8 over_flag;
    qint32 package_len;
    quint16 package_sn;
    quint16 package_type;
    char device_number[14];
    quint8 ts_type;
    quint8 reserve[2];
    quint8 mj;
};

struct NarrowbandPositionDataFixed
{
    qint64 start_time_100ns;
    quint8 db_value;
    quint16 position_value;
};

struct NarrowbandPositionPackageFixed
{
    qint32 cmd;
    qint64 fc;
    float rbw;
    qint16 cx_type;
    qint16 position_rbw;
    qint16 n_or_w_type;
    qint16 group_size;
    qint16 point_size;
};

struct WidebandTimeData
{
    qint64 start_freq;
    qint64 end_freq;
    qint64 time_100ns;
};

struct WidebandPositionData
{
    quint8 db_value;
    quint16 position_value;
};

struct WidebandPositionPackageFixed
{
    quint32 cmd;
    qint64 start_time_100ns;
    float rbw;
    qint64 start_freq;
    qint64 end_freq;
    qint16 cx_type;
    qint16 position_rbw;
    qint32 result_count;
    qint32 times_count;
};

#pragma pack(pop)

struct CxFrame
{
    quint16 package_type;
    quint16 package_sn;
    quint8 version;
    quint8 over_flag;
    QString device_number;
    QByteArray payload;
    QByteArray raw_frame;
};

struct ParsedPayloadInfo
{
    ParsedPayloadInfo();

    QString frame_type;
    QString data_type;
    QString qt_type;
    QString summary;
    QString detail;
    bool parse_ok;
};

class CxTextCommandBuilder
{
public:
    CxTextCommandBuilder();

    void setDeviceNumber(const QString &device_number);
    void setNextSequence(quint16 sequence);
    QByteArray buildTextCommand(quint16 package_type, const QString &command_text);

private:
    QString m_device_number;
    quint16 m_next_sequence;
};

class CxStreamFrameParser
{
public:
    CxStreamFrameParser();

    void append(const QByteArray &bytes);
    QVector<CxFrame> takeFrames(QStringList *errors);
    void clear();
    int bufferedBytes() const;

private:
    int findMagic() const;
    bool decodeFrame(int offset, CxFrame *frame, int *frame_length, QString *error) const;

private:
    QByteArray m_buffer;
};

QString fixedString(const char *data, int max_size);
void writeFixedString(char *target, int max_size, const QString &value);
QString packageTypeName(quint16 package_type);
QString overFlagName(quint8 over_flag);
quint16 inferPackageTypeFromText(const QString &text, quint16 fallback, bool *ok);
ParsedPayloadInfo parseCxPayload(const CxFrame &frame);
QString toHexPreview(const QByteArray &bytes, int max_bytes);

} // namespace protocol

#endif // CX_PROTOCOL_H
