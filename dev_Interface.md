# MT7628DAN-DEV 专用外设接口调用指南

本文描述本板上**专用外设**的设备节点及用户态调用方式。所有示例均提炼自
`test_exe/` 下已在板卡实测通过的工具源码。通用 Linux 外设（USB 存储、
网络、GPIO 等）不在本文范围。

---

## 1. 外设总览

| 设备节点 | 对端外设 | 驱动 | 接口形式 | 默认参数 | 测试工具 |
|---|---|---|---|---|---|
| `/dev/ws63` | M528H-WS63 WiFi/BLE/星闪模组 | ch9437-dev | AT 命令透传 | 115200 | `ws63_test` |
| `/dev/rs485` | RS485 收发器 #1（硬件方向 TNOW2） | ch9437-dev | 原始帧透传 | 9600 | `rs485_test` |
| `/dev/rs485_6` | RS485 收发器 #2（软件方向 GPIO5） | ch9437-dev | 原始帧透传 | 9600 | `rs485_test` |
| `/dev/gps` | ATGM336H-5N31 GPS | ch9437-dev | NMEA 0183 | 9600 | `gps_test` |
| `/dev/mcu0` | N32S032 MCU·UART0 | ch9437-dev | 原始帧透传 | 9600 | — |
| `/dev/mcu3` | N32S032 MCU·UART3 | ch9437-dev | 原始帧透传 | 9600 | — |
| `/dev/rv1106` | RV1106 链路 | ch9437-dev | 原始帧透传 | 9600 | — |
| `/dev/ttyCHn` | CH9437 未分配通道 n | ch9437 | 通用串口 | 9600 | — |
| `/dev/i2c-0` | ES8311 音频 codec @0x18 | i2c-mt7621 | I2C_RDWR ioctl | 400kHz | `audio_test` |
| `/dev/snd/pcmC0D0p` | 音频播放（I2S→ES8311→功放） | ralink-i2s + es8311 | ALSA PCM | 48kHz | `audio_test` |
| `/dev/snd/pcmC0D0c` | 音频录音（ES8311→I2S） | 同上 | ALSA PCM | 48kHz | `audio_test` |
| `/dev/snd/controlC0` | 音量/静音等控件 | 同上 | ALSA ctl | — | `audio_test vol` |
| `/dev/ttyUSB2` 等 | EC200A 4G 模组 AT 口 | option | AT 命令 | 115200 | `ec200a_test` |
| `usb0` | EC200A ECM 网卡 | cdc_ether | 网络接口 | — | — |
| `/dev/mtd0~6` | SPI NOR Flash 分区 | m25p80 | MTD | — | — |

> 本地串口：`ttyS0` = 系统控制台(57600)；`ttyS1` = CH9437 主控链路(500K，
> 被驱动占用**不可直接使用**)。

---

## 2. CH9437F 扩展串口（7 路专用节点）

### 2.1 通用调用接口

所有 CH9437 子串口节点（`/dev/ws63`、`/dev/gps`、`/dev/rs485` ...）
用法一致：**open → ioctl 设波特率 → read/write/poll**。

```c
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <sys/ioctl.h>

/* CH9437 传输层 ioctl（与 package/kernel/ch9437-dev/src/ch9437_dev.h 一致） */
#define CHDEV_IOC_MAGIC  'C'
#define CHDEV_IOC_SET_BAUD  _IOW(CHDEV_IOC_MAGIC, 3, unsigned int)
#define CHDEV_IOC_FLUSH     _IO(CHDEV_IOC_MAGIC, 4)

int main(void)
{
    int fd = open("/dev/gps", O_RDWR);       /* 任一 CH9437 节点 */
    unsigned int baud = 9600;
    char buf[512];
    struct pollfd pfd = { .fd = fd, .events = POLLIN };

    ioctl(fd, CHDEV_IOC_SET_BAUD, &baud);    /* 按外设协议设置波特率 */

    for (;;) {                               /* 轮询读外设数据 */
        if (poll(&pfd, 1, 3000) <= 0)
            break;                           /* 3s 无数据退出 */
        int n = read(fd, buf, sizeof(buf));
        if (n <= 0)
            break;
        write(STDOUT_FILENO, buf, n);        /* 此处即外设数据 */
    }
    close(fd);
    return 0;
}
```

**要点**：

- 发命令前先 `ioctl(fd, CHDEV_IOC_FLUSH)` 清残留接收数据
- 写 = 直接 `write()` 外设协议字节（AT 命令、NMEA、Modbus 帧…）
- 收发统计：`CHDEV_IOC_GET_STATS`（rx/tx 字节、overrun）

### 2.2 各通道速查

**`/dev/gps` — ATGM336H GPS（NMEA 0183 @9600）**

```sh
gps_test read        # 原始 NMEA 流
gps_test status      # 解析定位状态（经纬度/卫星数）
gps_test watch       # 每秒刷新状态行
gps_test beidou      # 切纯北斗模式（+保存+验证）
```

**`/dev/rs485` + `/dev/rs485_6` — 两路 RS485**

方向控制由驱动自动处理（`rs485` 为硬件 TNOW2 自动，`rs485_6` 为
GPIO5 软件切换），用户态只需 write/read：

```sh
rs485_test pair                # 双口对发回环测试（接了外设可用 send）
rs485_test send "hello"        # 单口发送文本
rs485_test sendhex "01 03 00 00 00 02 C4 0B"   # 十六进制帧
rs485_test modbus 1            # Modbus RTU 读保持寄存器帧（含 CRC16）
rs485_test read 5              # 持续收 5 秒（HEX+ASCII）
rs485_test stats               # 收发字节计数
```

**`/dev/ws63` — WS63 WiFi/BLE/星闪模组（AT 命令 @115200）**

```sh
ws63_test raw "AT+HELP"        # 列出模组支持的全部 AT 命令（权威参考）
ws63_test raw "AT+SWINFO"      # 模组版本
ws63_test raw "AT+STASCAN=1" && ws63_test read 5   # WiFi 扫描
ws63_test sle_scan             # 星闪扫描
ws63_test raw "AT+SLEENABLE=1" # 使能星闪
ws63_test read 10              # 持续读模组输出（收异步上报）
```

AT 交互模式：`FLUSH → write("AT+XXX\r\n") → poll+read（500ms 静默判帧）`，
`OK`=成功 / `ERROR`=失败。

**`/dev/mcu0`、`/dev/mcu3`、`/dev/rv1106`** — 原始帧透传，按对端协议
直接 read/write（用法同 2.1 通用示例）。

**`/dev/ttyCHn`** — CH9437 未分配给专用外设的通道回落为通用串口节点。

---

## 3. I2C（/dev/i2c-0）

板上 I2C 总线挂 ES8311 codec（7 位地址 **0x18**）。用户态通过
`I2C_RDWR` ioctl 收发（每消息一次 START/STOP）：

```c
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

/* 读 1 字节寄存器（寄存器地址 + 读数据，两次消息） */
static int i2c_read_reg(int fd, unsigned char addr,
                        unsigned char reg, unsigned char *val)
{
    struct i2c_msg msgs[2];
    struct i2c_rdwr_ioctl_data rdwr;

    msgs[0].addr = addr; msgs[0].flags = 0;          /* 写寄存器地址 */
    msgs[0].len = 1;      msgs[0].buf = &reg;
    msgs[1].addr = addr; msgs[1].flags = I2C_M_RD;   /* 读数据 */
    msgs[1].len = 1;      msgs[1].buf = val;
    rdwr.msgs = msgs; rdwr.nmsgs = 2;
    return ioctl(fd, I2C_RDWR, &rdwr) < 0 ? -1 : 0;
}

int main(void)
{
    int fd = open("/dev/i2c-0", O_RDWR);
    unsigned char id = 0;

    i2c_read_reg(fd, 0x18, 0xFD, &id);      /* ES8311 CHIPID1 */
    printf("CHIPID1 = 0x%02x\n", id);       /* 期望 0x83 = 芯片在线 */
    close(fd);
    return 0;
}
```

写寄存器同理：单条消息 `buf = {reg, val}`，`flags = 0`，`len = 2`。
现成工具：`audio_test rreg <reg>` / `audio_test wreg <reg> <val>` /
`audio_test regs`（ES8311 全寄存器 dump）。

---

## 4. 音频（/dev/snd/）

声卡 `mt7628-es8311`（card 0）：播放 `pcmC0D0p`，录音 `pcmC0D0c`。
推荐 tinyalsa 库（`test_exe/audio/third_party/tinyalsa`，头文件即用）：

```c
#include <tinyalsa/pcm.h>

int main(void)
{
    struct pcm_config cfg = {
        .channels = 2,
        .rate = 48000,
        .format = PCM_FORMAT_S16_LE,
        .period_size = 1024,       /* ① ≥1024 帧（period_bytes_min=PAGE_SIZE）*/
        .period_count = 4,
        .start_threshold = 1024,
        .stop_threshold = 4096,    /* ② 必须等于 period_size*period_count */
    };
    struct pcm *p = pcm_open(0, 0, PCM_OUT, &cfg);

    if (!pcm_is_ready(p))
        return 1;
    /* 循环填充音频帧（S16 交错立体声） */
    while (还有数据)
        pcm_writei(p, buf, frames);

    usleep(300000);                /* 排空缓冲 */
    pcm_close(p);
    return 0;
}
```

**两条实测关键约束**（违反即播放流 XRUN 死循环、永远到不了启动）：

1. `period_size ≥ 1024` 帧：驱动 `period_bytes_min = PAGE_SIZE(4096)`，
   更小的请求会被内核强制重协商放大 period，导致 buffer 与应用预期不符
2. `stop_threshold` 必须等于**重协商后实际的** `period_size × period_count`：
   tinyalsa 1.1.1 的默认值按未协商配置计算，偏小时内核会在写入首笔数据后
   立即 XRUN

录音：`pcm_open(0, 0, PCM_IN, &cfg)` + `pcm_readi()`。

**音量控制**（controlC0，即时生效）：`DAC VOLUME` 控件，寄存器值 0~255，
0=静音，**192≈0dB（不失真上限）**，每级 0.5dB：

```sh
audio_test vol 50          # 50% ≈ -30dB
audio_test mixset "DAC VOLUME" 192     # 直接写寄存器值
audio_test vol             # 列出全部控件
```

现成工具：`audio_test play xx.wav` / `tone --freq 1000` / `vol [0-100]`。

---

## 5. EC200A 4G 模组（USB）

AT 口为 USB 串口（默认 **/dev/ttyUSB2**，用 `ec200a_test probe` 可扫描
确认），标准 termios 串口编程：

```c
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

int main(void)
{
    int fd = open("/dev/ttyUSB2", O_RDWR | O_NOCTTY);
    struct termios tio;
    char buf[256];

    tcgetattr(fd, &tio);
    cfmakeraw(&tio);
    cfsetispeed(&tio, B115200);
    cfsetospeed(&tio, B115200);
    tcsetattr(fd, TCSANOW, &tio);

    write(fd, "AT+CSQ\r\n", 8);           /* 查信号质量 */
    usleep(300000);
    read(fd, buf, sizeof(buf));            /* +CSQ: <rssi>,<ber> ... OK */
    close(fd);
    return 0;
}
```

数据业务走 **ECM 网卡**（`usb0`，`cdc_ether` 驱动，模组默认 ECM 模式）：
AT 拨号激活 PDP 后，`udhcpc -i usb0` 获取运营商 IP 即可上网。

现成工具（推荐）：

```sh
ec200a_test probe     # 扫描定位 AT 口
ec200a_test status    # 一键体检：SIM + 信号 + 注册 + IP
ec200a_test info      # 模组识别（型号/IMEI）
ec200a_test csq       # 信号质量
ec200a_test raw "AT+XXX"   # 任意 AT 命令
```

---

## 6. SPI Flash / MTD（/dev/mtd0~6）

16MB SPI NOR，板级分区表（以板上 `cat /proc/mtd` 实际映射为准）：

| 分区 | 内容 | 说明 |
|---|---|---|
| u-boot | 引导 | 只读 |
| u-boot-env | U-Boot 环境变量 | — |
| **factory** | 出厂数据 | **MAC 地址在偏移 0x28**（6 字节） |
| firmware | OpenWrt 固件 | 内核+rootfs+rootfs_data |

读取 factory 分区（如 MAC）：

```sh
dd if=/dev/mtd2 of=/tmp/factory.bin     # 备份整个 factory 分区
dd if=/dev/mtd2 bs=1 skip=40 count=6 2>/dev/null | hexdump -C
                                        # MAC @0x28(40)：6 字节
```

> 注意：mtdN 与分区的对应关系以 `cat /proc/mtd` 输出为准；
> factory 分区包含校准/MAC 数据，**禁止写入**。

---

## 附录：测试工具一览（test_exe/）

| 工具 | 目录 | 覆盖外设 |
|---|---|---|
| `audio_test` | `test_exe/audio` | 音频播放/录音/音量、ES8311 I2C 寄存器 |
| `ws63_test` | `test_exe/ws63` | WS63 WiFi/BLE/星闪 AT 全功能 |
| `gps_test` | `test_exe/gps-test` | GPS NMEA 解析/模式切换 |
| `rs485_test` | `test_exe/rs485` | 双路 RS485/Modbus RTU |
| `ec200a_test` | `test_exe/ec200a-cn` | EC200A 4G AT/状态 |

编译部署（各目录相同）：

```sh
cd test_exe/<工具目录>
make            # 交叉编译（静态链接）
make install    # scp 到 root@192.168.50.1:/tmp/
```
