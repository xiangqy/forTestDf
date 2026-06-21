#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include <QMainWindow>
#include <QMap>
#include <QTcpSocket>
#include <QVector>

#include "cx_protocol.h"
#include "message_config.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTextEdit;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = 0);
    ~MainWindow();

private slots:
    void connectToDevice();
    void disconnectFromDevice();
    void onConnected();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError socket_error);
    void onReadyRead();
    void onReconnectTimeout();
    void browseConfig();
    void loadConfig();
    void onMessageChanged(int index);
    void sendCurrentMessage();
    void clearLog();

private:
    QWidget *createConnectionPanel();
    QWidget *createMessagePanel();
    QWidget *createReceivePanel();
    QWidget *createLogPanel();
    void setupUi();
    void setupSignals();
    void updateConnectionState(const QString &state);
    void scheduleReconnect();
    void appendLog(const QString &message);
    void appendParserErrors(const QStringList &errors);
    void handleFrame(const protocol::CxFrame &frame);
    quint16 selectedFallbackPackageType() const;
    QString currentMessageName() const;

private:
    QTcpSocket *m_socket;
    QTimer *m_reconnect_timer;

    QLineEdit *m_host_edit;
    QLineEdit *m_port_edit;
    QLineEdit *m_device_number_edit;
    QSpinBox *m_reconnect_interval_spin;
    QCheckBox *m_auto_reconnect_check;
    QLabel *m_connection_state_label;
    QPushButton *m_connect_button;
    QPushButton *m_disconnect_button;

    QLineEdit *m_config_path_edit;
    QComboBox *m_message_combo;
    QComboBox *m_package_type_combo;
    QTextEdit *m_message_content_edit;
    QCheckBox *m_append_crlf_check;

    QTableWidget *m_frame_table;
    QPlainTextEdit *m_log_edit;

    bool m_manual_disconnect;
    QVector<MessageItem> m_messages;
    QMap<QString, int> m_frame_row_by_type;
    protocol::CxTextCommandBuilder m_command_builder;
    protocol::CxStreamFrameParser m_frame_parser;
};

#endif // MAIN_WINDOW_H
