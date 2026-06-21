#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextStream>

#include "cx_protocol.h"

#include <string.h>

#if defined(_MSC_VER)
#pragma execution_character_set("utf-8")
#endif

namespace {

struct TestState
{
    TestState() : passed(0), failed(0) {}
    int passed;
    int failed;
};

void check(TestState *state, bool ok, const QString &message)
{
    QTextStream out(stdout);
    if (ok) {
        ++state->passed;
        out << "[PASS] " << message << "\n";
    } else {
        ++state->failed;
        out << "[FAIL] " << message << "\n";
    }
}

bool waitForSocketState(QTcpSocket *socket,
                        QAbstractSocket::SocketState state,
                        int timeout_ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (socket->state() == state) {
            return true;
        }
    }
    return socket->state() == state;
}

bool waitForConnection(QTcpServer *server, int timeout_ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (server->hasPendingConnections()) {
            return true;
        }
    }
    return server->hasPendingConnections();
}

bool waitForBytes(QTcpSocket *socket, int min_bytes, int timeout_ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (socket->bytesAvailable() >= min_bytes) {
            return true;
        }
    }
    return socket->bytesAvailable() >= min_bytes;
}

QByteArray buildFrame(quint16 package_type, const QByteArray &payload)
{
    QByteArray packet;
    packet.resize(static_cast<int>(sizeof(protocol::CxFrameHeader)) + payload.size());
    memset(packet.data(), 0, static_cast<size_t>(packet.size()));

    protocol::CxFrameHeader *header =
        reinterpret_cast<protocol::CxFrameHeader *>(packet.data());
    header->magic_number = protocol::kCxMagicNumber;
    header->version = 0x30;
    header->over_flag = protocol::kOverFlagComplete;
    header->package_len = packet.size();
    header->package_sn = 7;
    header->package_type = package_type;
    protocol::writeFixedString(header->device_number,
                               sizeof(header->device_number),
                               "02NJHMLSQY0001");
    header->ts_type = 0xff;
    header->mj = 5;

    if (!payload.isEmpty()) {
        memcpy(packet.data() + sizeof(protocol::CxFrameHeader),
               payload.constData(),
               static_cast<size_t>(payload.size()));
    }
    return packet;
}

QByteArray buildNarrowbandPayload()
{
    protocol::NarrowbandPositionPackageFixed fixed;
    memset(&fixed, 0, sizeof(fixed));
    fixed.cmd = 1;
    fixed.fc = 433920000;
    fixed.rbw = 25.0f;
    fixed.cx_type = 1;
    fixed.position_rbw = 1;
    fixed.n_or_w_type = 0;
    fixed.group_size = 1;
    fixed.point_size = 0;

    protocol::NarrowbandPositionDataFixed point;
    memset(&point, 0, sizeof(point));
    point.start_time_100ns = 123456;
    point.db_value = 170;
    point.position_value = 1234;

    QByteArray payload;
    payload.append(reinterpret_cast<const char *>(&fixed), sizeof(fixed));
    payload.append(reinterpret_cast<const char *>(&point), sizeof(point));
    return payload;
}

QByteArray buildWidebandPayload()
{
    protocol::WidebandPositionPackageFixed fixed;
    memset(&fixed, 0, sizeof(fixed));
    fixed.cmd = 1;
    fixed.start_time_100ns = 987654;
    fixed.rbw = 100.0f;
    fixed.start_freq = 400000000;
    fixed.end_freq = 470000000;
    fixed.cx_type = 1;
    fixed.position_rbw = 1;
    fixed.result_count = 1;
    fixed.times_count = 1;

    protocol::WidebandTimeData time_data;
    memset(&time_data, 0, sizeof(time_data));
    time_data.start_freq = fixed.start_freq;
    time_data.end_freq = fixed.end_freq;
    time_data.time_100ns = fixed.start_time_100ns;

    protocol::WidebandPositionData point;
    memset(&point, 0, sizeof(point));
    point.db_value = 168;
    point.position_value = 900;

    QByteArray payload;
    payload.append(reinterpret_cast<const char *>(&fixed), sizeof(fixed));
    payload.append(reinterpret_cast<const char *>(&time_data), sizeof(time_data));
    payload.append(reinterpret_cast<const char *>(&point), sizeof(point));
    return payload;
}

bool parseSingleFrame(const QByteArray &bytes,
                      protocol::CxFrame *frame,
                      QStringList *errors)
{
    protocol::CxStreamFrameParser parser;
    parser.append(bytes);
    const QVector<protocol::CxFrame> frames = parser.takeFrames(errors);
    if (frames.size() != 1) {
        return false;
    }
    *frame = frames.at(0);
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    TestState state;

    QTcpServer server;
    const bool listen_ok = server.listen(QHostAddress::LocalHost, 0);
    check(&state, listen_ok, "TCP server listen on localhost");
    if (!listen_ok) {
        return 1;
    }

    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, server.serverPort());
    check(&state,
          waitForSocketState(&client, QAbstractSocket::ConnectedState, 2000),
          "client connects to local test server");
    check(&state, waitForConnection(&server, 2000), "server accepts connection");

    QTcpSocket *device = server.nextPendingConnection();
    check(&state, device != 0, "accepted socket is valid");
    if (!device) {
        return 1;
    }

    protocol::CxTextCommandBuilder builder;
    const QString command = "Task:1;Sta:2;Type:0205;Act:1;DFreq:433920000;";
    const QByteArray command_frame =
        builder.buildTextCommand(protocol::kCxPackageFreqCmd, command);
    client.write(command_frame);
    check(&state, client.waitForBytesWritten(1000), "client writes text command frame");
    check(&state, waitForBytes(device, command_frame.size(), 2000),
          "server receives text command frame bytes");

    QStringList errors;
    protocol::CxFrame parsed_command;
    const QByteArray received_command = device->readAll();
    check(&state,
          parseSingleFrame(received_command, &parsed_command, &errors),
          "server parses one CX command frame");
    check(&state,
          parsed_command.package_type == protocol::kCxPackageFreqCmd,
          "command frame package type is 0x0205");
    check(&state,
          parsed_command.raw_frame.size() == command_frame.size(),
          "command full frame byte count matches sent bytes");
    check(&state,
          parsed_command.payload.startsWith(command.toLocal8Bit()),
          "command payload starts with configured text");
    check(&state,
          !parsed_command.payload.isEmpty()
              && parsed_command.payload.at(parsed_command.payload.size() - 1) == '\0',
          "command payload keeps trailing zero byte");

    const QByteArray narrow_frame =
        buildFrame(protocol::kCxPackageNarrowbandData, buildNarrowbandPayload());
    device->write(narrow_frame);
    check(&state, device->waitForBytesWritten(1000), "device sends narrowband frame");
    check(&state, waitForBytes(&client, narrow_frame.size(), 2000),
          "client receives narrowband frame bytes");
    protocol::CxFrame parsed_narrow;
    errors.clear();
    check(&state,
          parseSingleFrame(client.readAll(), &parsed_narrow, &errors),
          "client parses one narrowband frame");
    const protocol::ParsedPayloadInfo narrow_info = protocol::parseCxPayload(parsed_narrow);
    check(&state, narrow_info.parse_ok, "narrowband payload parse_ok");
    check(&state,
          narrow_info.data_type.contains("窄带"),
          "narrowband data type is recognized");
    check(&state,
          parsed_narrow.raw_frame.size() == narrow_frame.size(),
          "narrowband full frame byte count matches received bytes");

    const QByteArray wide_frame =
        buildFrame(protocol::kCxPackageWidebandData, buildWidebandPayload());
    device->write(wide_frame);
    check(&state, device->waitForBytesWritten(1000), "device sends wideband frame");
    check(&state, waitForBytes(&client, wide_frame.size(), 2000),
          "client receives wideband frame bytes");
    protocol::CxFrame parsed_wide;
    errors.clear();
    check(&state,
          parseSingleFrame(client.readAll(), &parsed_wide, &errors),
          "client parses one wideband frame");
    const protocol::ParsedPayloadInfo wide_info = protocol::parseCxPayload(parsed_wide);
    check(&state, wide_info.parse_ok, "wideband payload parse_ok");
    check(&state,
          wide_info.data_type.contains("宽带"),
          "wideband data type is recognized");
    check(&state,
          parsed_wide.raw_frame.size() == wide_frame.size(),
          "wideband full frame byte count matches received bytes");

    QTextStream out(stdout);
    out << "Summary: passed=" << state.passed << ", failed=" << state.failed << "\n";
    delete device;
    return state.failed == 0 ? 0 : 1;
}