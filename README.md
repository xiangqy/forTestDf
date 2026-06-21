# DirectionFindingTcpTool

这是一个面向测向设备的 Qt TCP 测试程序，目标环境为 VS2013 + Qt 5.6.2。

## 功能

- 输入 IP/端口连接测向 TCP，并支持异常断线后的自动重连。
- 从 JSON 配置动态加载指令列表。
- 配置项只包含 `name` 和 `content` 两个字段。
- 下拉框显示 `name`，内部保存并加载对应 `content`。
- 发送时将 `content` 作为 text 字符串，并自动封装 CX 帧头。
- 接收 TCP 字节流后按 CX 帧拆包，并在界面和日志中打印解析数据类型。

## 协议参考

实现参考：

```text
E:\work_data\vs\blueOrigin\signal_integration\src\protocol\DeviceCommandBuilder.cpp
E:\work_data\vs\blueOrigin\signal_integration\src\protocol\StreamFrameParser.cpp
E:\work_data\vs\blueOrigin\signal_integration\src\protocol\DfProtocolParser.cpp
```

关键约定：

- `magic = 0xf99feffe`
- `CxFrameHeader` 长度为 32 字节
- CX 的 `packageLen` 是整帧长度，包含帧头
- 文本指令使用本地编码，并在 payload 末尾保留一个 `0`
- `Type:0205` 推断为窄带测向控制
- `Type:0204` 推断为宽带测向控制
- `Type:0203` 推断为 LM/门限类控制
- `0x0514` 接收包按 `NarrowbandPositionPackageFixed` 打印类型和首个点信息
- `0x0513` 接收包按 `WidebandPositionPackageFixed` 打印类型和首个点信息

## 在 Visual Studio 2013 中使用

可以直接打开：

```text
DirectionFindingTcpTool.sln
```

当前 solution 已配置为 `Debug|x64` 和 `Release|x64`，使用 VS2013 工具集 `v120`，Qt 路径为：

```text
C:\Qt\Qt5.6.2\5.6\msvc2013_64
```

如果修改了 `.pro` 或新增源文件，可以重新生成 VS 工程：

```bat
C:\Qt\Qt5.6.2\5.6\msvc2013_64\bin\qmake.exe DirectionFindingTcpTool.pro -spec win32-msvc2013 -tp vc
```

## 命令行构建

进入 VS2013 x64 编译环境后也可以命令行构建：

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio 12.0\VC\vcvarsall.bat" amd64
nmake debug
nmake release
```

`.pro` 里保留了 `CONFIG += no_batch`。VS2013 在 qmake/nmake 批量编译多个 `.cpp` 时可能触发 `cl.exe internal compiler error`，关闭 batch 后会逐文件编译。


## 运行库部署

如果运行时提示找不到 Qt 库，或提示找不到/无法加载 `platforms/qwindows.dll`，运行：

```bat
deploy_qt_runtime_vs2013.bat
```

该脚本会调用 Qt 5.6.2 的 `windeployqt`，把 Qt DLL、平台插件、图像插件和 `config/messages.json` 复制到 `debug` / `release` 输出目录。

VS 调试环境也已在 `.vcxproj` 中设置：

```text
PATH=C:\Qt\Qt5.6.2\5.6\msvc2013_64\bin;%PATH%
Working Directory=$(ProjectDir)
```
## 配置示例

默认配置文件：

```text
config/messages.json
```

格式：

```json
{
  "messages": [
    {
      "name": "narrowband_start",
      "content": "Task:1;Sta:2;Type:0205;Act:1;DFreq:433920000;"
    }
  ]
}
```

程序默认勾选 `Append CRLF when missing`，发送前会补 `\r\n`，用于和原项目测向控制命令保持一致。