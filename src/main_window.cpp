#include "main_window.h"

#include <QAbstractItemView>

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#if defined(_MSC_VER)
#pragma execution_character_set("utf-8")
#endif

namespace {

void setTableText(QTableWidget *table, int row, int column, const QString &text)
{
    QTableWidgetItem *item = table->item(row, column);
    if (!item) {
        item = new QTableWidgetItem();
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        table->setItem(row, column, item);
    }
    item->setText(text);
}

void setTableNumber(QTableWidget *table, int row, int column, int value)
{
    setTableText(table, row, column, QString::number(value));
    QTableWidgetItem *item = table->item(row, column);
    if (item) {
        item->setData(Qt::UserRole, value);
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }
}

} // namespace
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_socket(new QTcpSocket(this)),
      m_reconnect_timer(new QTimer(this)),
      m_host_edit(0),
      m_port_edit(0),
      m_device_number_edit(0),
      m_reconnect_interval_spin(0),
      m_auto_reconnect_check(0),
      m_connection_state_label(0),
      m_connect_button(0),
      m_disconnect_button(0),
      m_config_path_edit(0),
      m_message_combo(0),
      m_package_type_combo(0),
      m_message_content_edit(0),
      m_append_crlf_check(0),
      m_frame_table(0),
      m_log_edit(0),
      m_manual_disconnect(false)
{
    setupUi();
    setupSignals();
    loadConfig();
}

MainWindow::~MainWindow()
{
}

void MainWindow::connectToDevice()
{
    m_manual_disconnect = false;
    m_reconnect_timer->stop();

    const QString host = m_host_edit->text().trimmed();
    const quint16 port = static_cast<quint16>(m_port_edit->text().toUShort());
    if (host.isEmpty() || port == 0) {
        QMessageBox::warning(this, "地址无效", "请输入有效的 IP 和端口。");
        return;
    }

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    updateConnectionState("正在连接");
    appendLog(QString("正在连接 %1:%2").arg(host).arg(port));
    m_socket->connectToHost(host, port);
}

void MainWindow::disconnectFromDevice()
{
    // 手动断开不触发自动重连；真正异常断线才由定时器重连。
    m_manual_disconnect = true;
    m_reconnect_timer->stop();
    m_socket->disconnectFromHost();
    updateConnectionState("正在断开");
}

void MainWindow::onConnected()
{
    updateConnectionState("已连接");
    appendLog("TCP 已连接");
}

void MainWindow::onDisconnected()
{
    updateConnectionState("未连接");
    appendLog("TCP 已断开");
    scheduleReconnect();
}

void MainWindow::onSocketError(QAbstractSocket::SocketError socket_error)
{
    Q_UNUSED(socket_error);
    appendLog(QString("TCP 错误：%1").arg(m_socket->errorString()));
    scheduleReconnect();
}

void MainWindow::onReadyRead()
{
    const QByteArray bytes = m_socket->readAll();
    appendLog(QString("接收字节=%1").arg(bytes.size()));

    m_frame_parser.append(bytes);
    QStringList errors;
    const QVector<protocol::CxFrame> frames = m_frame_parser.takeFrames(&errors);
    appendParserErrors(errors);

    for (int i = 0; i < frames.size(); ++i) {
        handleFrame(frames.at(i));
    }
    if (frames.isEmpty() && m_frame_parser.bufferedBytes() > 0) {
        appendLog(QString("缓存半包 CX 字节=%1").arg(m_frame_parser.bufferedBytes()));
    }
}

void MainWindow::onReconnectTimeout()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState
        || m_socket->state() == QAbstractSocket::ConnectingState) {
        return;
    }
    appendLog("自动重连");
    connectToDevice();
}

void MainWindow::browseConfig()
{
    const QString file_path = QFileDialog::getOpenFileName(
        this,
        "打开指令配置",
        m_config_path_edit->text(),
        "JSON 文件 (*.json);;所有文件 (*.*)");
    if (!file_path.isEmpty()) {
        m_config_path_edit->setText(file_path);
        loadConfig();
    }
}

void MainWindow::loadConfig()
{
    QVector<MessageItem> items;
    QString error;
    if (!MessageConfig::loadFromFile(m_config_path_edit->text(), &items, &error)) {
        appendLog(QString("配置加载失败：%1").arg(error));
        return;
    }

    m_messages = items;
    m_message_combo->blockSignals(true);
    m_message_combo->clear();
    for (int i = 0; i < m_messages.size(); ++i) {
        m_message_combo->addItem(m_messages.at(i).name);
    }
    m_message_combo->blockSignals(false);
    if (!m_messages.isEmpty()) {
        m_message_combo->setCurrentIndex(0);
        onMessageChanged(0);
    }
    appendLog(QString("配置加载完成：%1 条指令").arg(m_messages.size()));
}

void MainWindow::onMessageChanged(int index)
{
    if (index < 0 || index >= m_messages.size()) {
        return;
    }
    m_message_content_edit->setPlainText(m_messages.at(index).content);

    bool inferred = false;
    const quint16 package_type = protocol::inferPackageTypeFromText(
        m_messages.at(index).content,
        selectedFallbackPackageType(),
        &inferred);
    appendLog(QString("选择指令=%1 包类型=%2 自动识别=%3")
        .arg(m_messages.at(index).name)
        .arg(protocol::packageTypeName(package_type))
        .arg(inferred ? "是" : "否"));
}

void MainWindow::sendCurrentMessage()
{
    if (m_socket->state() != QAbstractSocket::ConnectedState) {
        QMessageBox::warning(this, "未连接", "请先连接设备。");
        return;
    }

    QString text = m_message_content_edit->toPlainText();
    if (m_append_crlf_check->isChecked() && !text.endsWith("\n")) {
        text += "\r\n";
    }

    bool inferred = false;
    const quint16 package_type = protocol::inferPackageTypeFromText(
        text,
        selectedFallbackPackageType(),
        &inferred);
    m_command_builder.setDeviceNumber(m_device_number_edit->text());
    const QByteArray frame = m_command_builder.buildTextCommand(package_type, text);

    const qint64 written = m_socket->write(frame);
    appendLog(QString("发送指令=%1 包类型=%2 自动识别=%3 载荷类型=文本 帧字节=%4 已写入=%5")
        .arg(currentMessageName())
        .arg(protocol::packageTypeName(package_type))
        .arg(inferred ? "是" : "否")
        .arg(frame.size())
        .arg(written));
    appendLog(QString("发送HEX：%1").arg(protocol::toHexPreview(frame, 80)));
}

void MainWindow::clearLog()
{
    m_log_edit->clear();
}

QWidget *MainWindow::createConnectionPanel()
{
    QGroupBox *box = new QGroupBox("连接设置");
    QGridLayout *layout = new QGridLayout(box);

    m_host_edit = new QLineEdit("127.0.0.1");
    m_port_edit = new QLineEdit("8205");
    m_device_number_edit = new QLineEdit("02NJHMLSQY0001");
    m_auto_reconnect_check = new QCheckBox("自动重连");
    m_auto_reconnect_check->setChecked(true);
    m_reconnect_interval_spin = new QSpinBox();
    m_reconnect_interval_spin->setRange(500, 60000);
    m_reconnect_interval_spin->setValue(3000);
    m_reconnect_interval_spin->setSuffix(" 毫秒");
    m_connect_button = new QPushButton("连接");
    m_disconnect_button = new QPushButton("断开");
    m_connection_state_label = new QLabel("未连接");

    layout->addWidget(new QLabel("IP"), 0, 0);
    layout->addWidget(m_host_edit, 0, 1);
    layout->addWidget(new QLabel("端口"), 0, 2);
    layout->addWidget(m_port_edit, 0, 3);
    layout->addWidget(m_connect_button, 0, 4);
    layout->addWidget(m_disconnect_button, 0, 5);
    layout->addWidget(new QLabel("设备编号"), 1, 0);
    layout->addWidget(m_device_number_edit, 1, 1, 1, 2);
    layout->addWidget(m_auto_reconnect_check, 1, 3);
    layout->addWidget(m_reconnect_interval_spin, 1, 4);
    layout->addWidget(m_connection_state_label, 1, 5);
    return box;
}

QWidget *MainWindow::createMessagePanel()
{
    QGroupBox *box = new QGroupBox("指令配置 / 发送");
    QVBoxLayout *layout = new QVBoxLayout(box);

    QHBoxLayout *file_layout = new QHBoxLayout();
    m_config_path_edit = new QLineEdit("config/messages.json");
    QPushButton *browse_button = new QPushButton("浏览");
    QPushButton *load_button = new QPushButton("加载");
    file_layout->addWidget(new QLabel("配置文件"));
    file_layout->addWidget(m_config_path_edit, 1);
    file_layout->addWidget(browse_button);
    file_layout->addWidget(load_button);
    layout->addLayout(file_layout);

    QHBoxLayout *select_layout = new QHBoxLayout();
    m_message_combo = new QComboBox();
    m_package_type_combo = new QComboBox();
    m_package_type_combo->addItem("自动包类型 0x0205", protocol::kCxPackageFreqCmd);
    m_package_type_combo->addItem("0x0204 宽带测向", protocol::kCxPackageFreqCmdWideband);
    m_package_type_combo->addItem("0x0203 LM 模式", protocol::kCxPackageLmMode);
    m_package_type_combo->addItem("0x0001 天线控制", protocol::kCxPackageAntenna);
    select_layout->addWidget(new QLabel("指令名称"));
    select_layout->addWidget(m_message_combo, 1);
    select_layout->addWidget(new QLabel("包类型"));
    select_layout->addWidget(m_package_type_combo);
    layout->addLayout(select_layout);

    m_message_content_edit = new QTextEdit();
    m_message_content_edit->setMinimumHeight(180);
    layout->addWidget(m_message_content_edit, 1);

    QHBoxLayout *send_layout = new QHBoxLayout();
    m_append_crlf_check = new QCheckBox("末尾缺少换行时追加 CRLF");
    m_append_crlf_check->setChecked(true);
    QPushButton *send_button = new QPushButton("发送文本指令");
    send_layout->addWidget(m_append_crlf_check);
    send_layout->addStretch();
    send_layout->addWidget(send_button);
    layout->addLayout(send_layout);

    connect(browse_button, SIGNAL(clicked()), this, SLOT(browseConfig()));
    connect(load_button, SIGNAL(clicked()), this, SLOT(loadConfig()));
    connect(send_button, SIGNAL(clicked()), this, SLOT(sendCurrentMessage()));
    return box;
}

QWidget *MainWindow::createReceivePanel()
{
    QGroupBox *box = new QGroupBox("接收帧类型列表");
    QVBoxLayout *layout = new QVBoxLayout(box);

    m_frame_table = new QTableWidget(0, 6);
    QStringList headers;
    headers << "帧类型"
            << "数据类型"
            << "完整帧字节数"
            << "接收次数"
            << "最后序号"
            << "更新时间";
    m_frame_table->setHorizontalHeaderLabels(headers);
    m_frame_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_frame_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_frame_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_frame_table->setAlternatingRowColors(true);
    m_frame_table->verticalHeader()->setVisible(false);
    m_frame_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_frame_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_frame_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_frame_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_frame_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_frame_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    layout->addWidget(m_frame_table, 1);
    return box;
}
QWidget *MainWindow::createLogPanel()
{
    QGroupBox *box = new QGroupBox("运行日志");
    QVBoxLayout *layout = new QVBoxLayout(box);
    m_log_edit = new QPlainTextEdit();
    m_log_edit->setReadOnly(true);
    QPushButton *clear_button = new QPushButton("清空日志");
    layout->addWidget(m_log_edit, 1);
    layout->addWidget(clear_button, 0, Qt::AlignRight);
    connect(clear_button, SIGNAL(clicked()), this, SLOT(clearLog()));
    return box;
}

void MainWindow::setupUi()
{
    setWindowTitle("测向 TCP 测试工具");

    QWidget *central = new QWidget(this);
    QVBoxLayout *root = new QVBoxLayout(central);
    root->addWidget(createConnectionPanel());

    QHBoxLayout *middle = new QHBoxLayout();
    middle->addWidget(createMessagePanel(), 3);
    middle->addWidget(createReceivePanel(), 2);
    root->addLayout(middle, 1);
    root->addWidget(createLogPanel(), 1);

    setCentralWidget(central);
}

void MainWindow::setupSignals()
{
    connect(m_connect_button, SIGNAL(clicked()), this, SLOT(connectToDevice()));
    connect(m_disconnect_button, SIGNAL(clicked()), this, SLOT(disconnectFromDevice()));
    connect(m_socket, SIGNAL(connected()), this, SLOT(onConnected()));
    connect(m_socket, SIGNAL(disconnected()), this, SLOT(onDisconnected()));
    connect(m_socket, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onSocketError(QAbstractSocket::SocketError)));
    connect(m_socket, SIGNAL(readyRead()), this, SLOT(onReadyRead()));
    connect(m_reconnect_timer, SIGNAL(timeout()), this, SLOT(onReconnectTimeout()));
    connect(m_message_combo, SIGNAL(currentIndexChanged(int)), this, SLOT(onMessageChanged(int)));
}

void MainWindow::updateConnectionState(const QString &state)
{
    if (m_connection_state_label) {
        m_connection_state_label->setText(state);
    }
}

void MainWindow::scheduleReconnect()
{
    if (m_manual_disconnect || !m_auto_reconnect_check->isChecked()) {
        return;
    }
    if (!m_reconnect_timer->isActive()) {
        m_reconnect_timer->start(m_reconnect_interval_spin->value());
        appendLog(QString("将在 %1 毫秒后自动重连").arg(m_reconnect_interval_spin->value()));
    }
}

void MainWindow::appendLog(const QString &message)
{
    const QString time = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz");
    m_log_edit->appendPlainText(time + "  " + message);
}

void MainWindow::appendParserErrors(const QStringList &errors)
{
    for (int i = 0; i < errors.size(); ++i) {
        appendLog("解析警告：" + errors.at(i));
    }
}

void MainWindow::handleFrame(const protocol::CxFrame &frame)
{
    const protocol::ParsedPayloadInfo info = protocol::parseCxPayload(frame);
    const QString frame_type = info.frame_type;

    int row = -1;
    if (m_frame_row_by_type.contains(frame_type)) {
        row = m_frame_row_by_type.value(frame_type);
    } else {
        row = m_frame_table->rowCount();
        m_frame_table->insertRow(row);
        m_frame_row_by_type.insert(frame_type, row);
        setTableNumber(m_frame_table, row, 3, 0);
    }

    int receive_count = 1;
    QTableWidgetItem *count_item = m_frame_table->item(row, 3);
    if (count_item) {
        receive_count = count_item->data(Qt::UserRole).toInt() + 1;
    }

    const QString data_type = info.data_type + (info.parse_ok ? "" : " / 解析错误");
    setTableText(m_frame_table, row, 0, frame_type);
    setTableText(m_frame_table, row, 1, data_type);
    setTableNumber(m_frame_table, row, 2, frame.raw_frame.size());
    setTableNumber(m_frame_table, row, 3, receive_count);
    setTableNumber(m_frame_table, row, 4, frame.package_sn);
    setTableText(m_frame_table, row, 5, QDateTime::currentDateTime().toString("HH:mm:ss.zzz"));
    m_frame_table->selectRow(row);

    // 接收区只按帧类型聚合显示，避免大载荷内容刷屏；完整帧字节数用于确认拆包长度。
    appendLog(QString("更新帧类型=%1 数据类型=%2 完整帧字节=%3 接收次数=%4")
        .arg(frame_type)
        .arg(data_type)
        .arg(frame.raw_frame.size())
        .arg(receive_count));
}
quint16 MainWindow::selectedFallbackPackageType() const
{
    return static_cast<quint16>(m_package_type_combo->itemData(
        m_package_type_combo->currentIndex()).toUInt());
}

QString MainWindow::currentMessageName() const
{
    const int index = m_message_combo->currentIndex();
    if (index >= 0 && index < m_messages.size()) {
        return m_messages.at(index).name;
    }
    return "自定义";
}
