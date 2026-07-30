# TLS 与 OpenSSL 实操

> **本文定位**：承接《04_通信协议/RS485_ModbusRTU_MQTT.md》的 5.7 节与 6.3 节——那里只给了"生产环境必须 TLS + 单向/双向认证"的**概念结论**和几行增量代码，没有讲 TLS 为什么长这样、证书从哪来、验证失败怎么查。本文把这条链路补齐成**可动手复现的实操**：从握手原理，到用 openssl 命令自建一套测试 PKI，到用 OpenSSL C API 写出可跑通的 TLS 客户端，再回头把 mosquitto broker 与 MQTT 客户端升级到 8883 端口。
>
> TCP 与非阻塞 I/O 基础（`connect`/`epoll`/`O_NONBLOCK`/LT-ET）已由《06_Linux系统编程/epoll并发服务器与TCP分帧.md》覆盖，本文不再重复，第四章直接讨论"TLS 层塞进 epoll 事件循环后多出来的那部分复杂度"。构建与交叉编译背景见《05_Linux基础与工具链》与《08_UBoot与系统构建》相关笔记。
>
> 实验环境：Windows + WSL2（Ubuntu），所有命令在 WSL2 内执行；第七章讨论部署到 aarch64 板子的差异。

## 目录

1. [TLS 原理够用版](#一tls-原理够用版)
2. [自建测试 PKI：从 CA 到客户端证书](#二自建测试-pki从-ca-到客户端证书)
3. [OpenSSL C API：完整 TLS TCP 客户端](#三openssl-c-api完整-tls-tcp-客户端)
4. [与 epoll 集成：非阻塞 TLS 的处理模式](#四与-epoll-集成非阻塞-tls-的处理模式)
5. [MQTT over TLS：mosquitto 全流程](#五mqtt-over-tlsmosquitto-全流程)
6. [libcurl 的 HTTPS](#六libcurl-的-https)
7. [嵌入式特有话题](#七嵌入式特有话题)
8. [诊断工具：openssl s_client 输出解读](#八诊断工具openssl-s_client-输出解读)
9. [自测题](#九自测题)
10. [自测题参考答案](#十自测题参考答案)

---

## 一、TLS 原理够用版

### 1.1 TLS 解决什么问题、在哪一层

TLS（Transport Layer Security）夹在 TCP 与应用层协议之间，对上层透明——所以 HTTP+TLS=HTTPS（443）、MQTT+TLS=MQTTS（8883），应用协议本身一个字节都不用改。它一次性解决三个问题：

| 问题 | 没有 TLS 时的攻击 | TLS 的手段 |
|------|------------------|-----------|
| **机密性** | 抓包直接看到 MQTT 明文密码（回顾 RS485_ModbusRTU_MQTT.md 5.7 节的"裸奔"结论） | 对称加密（AES-GCM/ChaCha20-Poly1305） |
| **完整性** | 中间人篡改报文内容 | AEAD 加密自带认证标签（MAC） |
| **身份认证** | 中间人冒充 broker/服务器（MITM） | **X.509 证书 + 签名验证** |

**关键认知**：加密算法本身不难，TLS 的复杂度 90% 来自第三条——"我怎么确认对面真的是我要连的那台服务器"。这就是证书体系（PKI）存在的全部理由，也是实际工程中 90% 的 TLS 故障来源（证书链、主机名、有效期）。

### 1.2 TLS 1.2 握手流程（面试高频）

以最主流的 ECDHE-RSA 套件为例，完整握手 **2-RTT**：

```
客户端                                        服务器
   │ ── ClientHello ─────────────────────────→ │  支持的版本/密码套件列表 + 随机数C + SNI扩展
   │ ←──────────────────────── ServerHello ──  │  选定套件 + 随机数S
   │ ←──────────────────────── Certificate ──  │  服务器证书链(明文可见!)
   │ ←─────────────────── ServerKeyExchange ─  │  ECDHE临时公钥 + 用证书私钥对其签名
   │ ←─────────────────────  ServerHelloDone ─ │
   │                                           │
   │ (验证证书链→验证签名→生成自己的ECDHE密钥对)  │
   │ ── ClientKeyExchange ───────────────────→ │  客户端ECDHE临时公钥
   │ ── ChangeCipherSpec ────────────────────→ │  "后面开始加密"
   │ ── Finished ────────────────────────────→ │  对全部握手消息的校验值(已加密)
   │ ←──────────────────── ChangeCipherSpec ─  │
   │ ←─────────────────────────── Finished ──  │
   │ ══════════ 应用数据(对称加密) ═══════════ │
```

必须能讲清的三个要点：

1. **非对称只用于握手，应用数据全程对称加密**。RSA/ECDSA 慢（毫秒级），AES-GCM 快且有硬件指令（AES-NI/ARMv8 Crypto Extension），所以握手用非对称算法安全地协商出**会话密钥**，之后全走对称。
2. **ECDHE 提供前向保密（PFS）**：临时密钥对每次握手现生成、用完即弃。即使服务器私钥日后泄露，攻击者也解不开过去录下的流量。旧式"RSA 密钥传输"（客户端用证书公钥加密预主密钥）没有这个性质，TLS 1.3 已将其删除。
3. **证书私钥在握手中的唯一作用是签名**（签 ServerKeyExchange），证明"发这个临时公钥的人持有证书对应的私钥"——身份认证与密钥协商解耦。

### 1.3 TLS 1.3 的差异（面试高频）

| 维度 | TLS 1.2 | TLS 1.3 |
|------|---------|---------|
| 握手延迟 | 2-RTT | **1-RTT**（ClientHello 直接带 key_share 猜测性发出 ECDHE 公钥） |
| 证书传输 | 明文 | **加密**（ServerHello 之后的消息全部加密，旁观者看不到证书内容） |
| 密钥交换 | RSA 传输 / DH / ECDHE 都允许 | **只留 (EC)DHE**，强制前向保密 |
| 密码套件 | 上百种（含 CBC、RC4、SHA1 等弱项） | 只剩 5 种 AEAD（如 TLS_AES_128_GCM_SHA256） |
| 会话恢复 | Session ID / Session Ticket | PSK 机制，支持 **0-RTT**（有重放风险，幂等请求才可用） |
| 重协商 | 支持（曾出安全漏洞） | 删除（改为 KeyUpdate 单向换钥） |

对嵌入式的现实意义：1-RTT 对弱网（NB-IoT/4G）设备的连接建立时间改善明显；套件收敛让配置不易出错。OpenSSL ≥1.1.1 即支持 TLS 1.3，代码层面无感——`TLS_client_method()` 自动协商最高可用版本。

**面试追问示例**："TLS 1.3 为什么能做到 1-RTT？"——因为密钥交换算法收敛到 ECDHE 少数几条曲线，客户端可以在 ClientHello 里**赌**服务器支持 X25519 并直接附上自己的临时公钥；赌对了服务器立刻能算出共享密钥，省掉一个来回（赌错则回退 HelloRetryRequest，多一个 RTT）。

### 1.4 证书链与信任锚（面试高频）

一张 X.509 证书本质是一份**被签名的公钥说明书**：`{持有者身份(Subject/SAN) + 公钥 + 有效期 + 用途} + 签发者(Issuer)用自己私钥做的签名`。

验证是**递归**的：服务器证书由中间 CA 签，中间 CA 证书由根 CA 签，根 CA **自己签自己**（自签名）。递归必须有终点——**信任锚（Trust Anchor）**：

```
服务器证书 (CN=broker.lan)
    ↑ 用中间CA公钥验证签名
中间CA证书 (CN=Intermediate CA)      ← 服务器握手时应连同自己的证书一起发出("链")
    ↑ 用根CA公钥验证签名
根CA证书 (CN=Root CA, 自签名)        ← 不通过网络传输! 预置在客户端本地信任库
```

三个工程要点：

1. **根 CA 从不走网络**。Linux 系统信任库在 `/etc/ssl/certs/ca-certificates.crt`（Debian 系，由 `ca-certificates` 包维护）；嵌入式设备上往往就是烧进文件系统的一个 `ca.crt`。信任的起点是"这个文件在我设备上"这一事实本身。
2. **服务器必须发送完整的中间链**。客户端只预置根，如果服务器只发自己的证书不发中间 CA，客户端拼不出到根的路径——这是 `unable to verify the first certificate` 错误的经典成因（见第八章）。
3. 验证内容不止签名：还要检查**有效期**（notBefore/notAfter，第七章的时间坑）、**主机名是否匹配 SAN**（1.5、2.3 节）、**用途扩展**（serverAuth/clientAuth）、吊销状态（CRL/OCSP，嵌入式常省略）。

### 1.5 单向认证 vs 双向认证（mTLS）（面试高频）

| | 单向认证 | 双向认证（mTLS） |
|---|---------|-----------------|
| 谁验证谁 | 客户端验证服务器 | 互相验证 |
| 客户端需要的文件 | `ca.crt` | `ca.crt` + `client.crt` + `client.key` |
| 服务器需要的文件 | `server.crt` + `server.key` | 再加验证客户端用的 `ca.crt` |
| 客户端身份如何证明 | 靠应用层（用户名密码/token） | **靠证书本身**（TLS 层完成） |
| 典型场景 | 浏览器 HTTPS、App 访问公网 API | 设备接入 IoT 平台、微服务东西向流量、VPN |

**什么场景用哪个**——面试标准答法：

- **单向 + 应用层凭据**：客户端是"人"或数量不可控（浏览器、手机 App）。给亿万客户端逐一发证书不现实，身份交给密码/OAuth 解决，TLS 只负责"服务器是真的 + 信道加密"。
- **mTLS**：客户端是**设备/服务**，数量有限、可管理。每台设备出厂烧录唯一证书（CN=序列号），好处：① 私钥可放安全芯片（ATECC608/TPM），比密码难提取；② 单台失陷可**单独吊销**而不影响他人；③ broker 侧 `use_identity_as_username` 直接拿证书 CN 当身份做 ACL。AWS IoT Core、Azure IoT Hub 默认均为 mTLS——这正是 RS485_ModbusRTU_MQTT.md 5.7 节结论的展开。
- 折中形态：mTLS 负责设备身份 + 应用层再叠加一层业务 token，金融类 IoT 常见。

### 1.6 常见坑与排错表（TLS 原理）

| 现象/疑问 | 根因 | 纠正 |
|------|------|------|
| "TLS 加密用 RSA，所以很慢" | 概念混淆 | 非对称只在握手用一次，应用数据是 AES 对称加密，ARMv8 有硬件指令 |
| 抓包能看到证书内容，觉得"没加密" | TLS 1.2 证书本来就是明文发的 | 正常；TLS 1.3 已改为加密传输证书 |
| 服务器私钥泄露后担心历史流量被解密 | 是否有前向保密取决于套件 | ECDHE 套件/TLS 1.3 有 PFS，历史流量安全；旧 RSA 密钥传输则会被解 |
| 以为 mTLS 里客户端证书用来加密数据 | 误解证书作用 | 客户端证书只用于**身份认证**（CertificateVerify 签名），加密密钥仍由 ECDHE 协商 |
| 把根 CA 证书放到服务器上发给客户端 | 信任模型颠倒 | 根必须预置在客户端本地；网络上收到的"根"毫无信任价值 |

---

## 二、自建测试 PKI：从 CA 到客户端证书

### 2.1 为什么自建 CA 而不是"纯自签证书"

图省事的做法是给服务器生成一张自签证书，客户端 `--insecure` 跳过验证——**这会让你养成永远无法带上生产的肌肉记忆**。正确姿势是花两分钟自建一个测试 CA：

- 客户端加载 `ca.crt` 走**完整验证路径**，与生产环境（换成正式 CA）行为完全一致；
- 能签任意多张服务器/客户端证书，天然支持 mTLS 实验；
- 验证失败时报错与生产一致，排错经验可迁移。

以下命令在 WSL2 中执行（OpenSSL ≥ 1.1.1 均可，`openssl version` 确认），统一放在 `~/pki` 目录。

### 2.2 第一步：自签 CA

```bash
mkdir -p ~/pki && cd ~/pki

# 1. CA 私钥: 用 EC P-256(比 RSA-2048 小且快, 嵌入式友好); 想用 RSA 则换成
#    openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out ca.key
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out ca.key

# 2. 自签 CA 证书(有效期 10 年):
#    -x509 直接输出自签证书(跳过 CSR)
#    basicConstraints=CA:TRUE 声明"我是 CA, 我签出的证书才被承认"
#    keyUsage=keyCertSign 声明该私钥的用途是签证书
openssl req -x509 -new -key ca.key -sha256 -days 3650 \
    -subj "/C=CN/O=MyTestPKI/CN=My Test Root CA" \
    -addext "basicConstraints=critical,CA:TRUE" \
    -addext "keyUsage=critical,keyCertSign,cRLSign" \
    -out ca.crt

# 3. 查看确认(注意 Issuer == Subject, 即自签名)
openssl x509 -in ca.crt -noout -subject -issuer -dates
```

`ca.key` 是整套体系的命根子：谁拿到它就能签出你所有客户端都信任的证书。测试环境放本机即可，生产 CA 私钥要离线保存。

### 2.3 第二步：服务器证书（SAN 扩展，必须！）

```bash
# 1. 服务器私钥
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out server.key

# 2. 证书签名请求(CSR): 只带身份信息和公钥, 拿去找 CA 签
openssl req -new -key server.key \
    -subj "/C=CN/O=MyTestPKI/CN=broker.lan" -out server.csr

# 3. 扩展配置文件: SAN 是重点(原因见下文)
cat > server.ext <<'EOF'
basicConstraints = CA:FALSE
keyUsage = digitalSignature, keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = DNS:broker.lan, DNS:localhost, IP:127.0.0.1
EOF

# 4. 用 CA 签发(825 天: 主流客户端对服务器证书的最长接受期限)
#    -CAcreateserial 首次生成 ca.srl 序列号文件, 后续签发自动递增
openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
    -days 825 -sha256 -extfile server.ext -out server.crt

# 5. 验证证书链是否成立 + 查看 SAN
openssl verify -CAfile ca.crt server.crt        # 期望输出: server.crt: OK
openssl x509 -in server.crt -noout -text | grep -A1 "Subject Alternative Name"
```

**为什么现代客户端必须要 SAN（面试高频）**：

历史上主机名写在 Subject 的 CN 字段里，但 CN 只是个自由文本，既放不下多个域名，也无法区分 DNS 名和 IP。RFC 6125 规定主机名校验应使用 **subjectAltName（SAN）** 扩展，并且**只要 SAN 存在就必须忽略 CN**；2017 年起 Chrome 58+、Go、libcurl、Python requests 等主流实现更进一步——**彻底不看 CN，没有 SAN 直接判定主机名不匹配**。所以：

- 用 `IP:127.0.0.1` 直连测试、用 `DNS:broker.lan` 走域名，想怎么连就要把对应条目写进 SAN；
- 只签了 CN 没签 SAN 的证书，`curl` 会报 `SSL: certificate subject name does not match target host name`，即使 CN 一字不差——这是自建证书最高频的翻车点。

### 2.4 第三步：客户端证书（为 mTLS 准备）

```bash
# 客户端证书用于表明设备身份, CN 通常写设备序列号
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out client.key
openssl req -new -key client.key \
    -subj "/C=CN/O=MyTestPKI/CN=device-0001" -out client.csr

cat > client.ext <<'EOF'
basicConstraints = CA:FALSE
keyUsage = digitalSignature
extendedKeyUsage = clientAuth
EOF
# 客户端证书不需要 SAN(没人会"连接到"客户端, 不存在主机名校验)
# extendedKeyUsage=clientAuth 与服务器的 serverAuth 相对, 用途不可混用

openssl x509 -req -in client.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
    -days 825 -sha256 -extfile client.ext -out client.crt

openssl verify -CAfile ca.crt client.crt        # client.crt: OK
```

最终文件清单与去向：

| 文件 | 内容 | 部署到哪 | 保密性 |
|------|------|---------|--------|
| `ca.key` | CA 私钥 | 哪都不去，锁起来 | **绝密** |
| `ca.crt` | CA 证书（信任锚） | 客户端 + 服务器（mTLS 时验证对方用） | 公开 |
| `server.key` | 服务器私钥 | 仅服务器 | 机密 |
| `server.crt` | 服务器证书 | 服务器 | 公开 |
| `client.key` | 设备私钥 | 仅该设备 | 机密 |
| `client.crt` | 设备证书 | 该设备 | 公开 |

### 2.5 快速自检：先用 s_server/s_client 对跑

写 C 代码之前，先用 openssl 自带工具验证这套 PKI 是好的（这也是隔离问题的排错思路：先证明证书没问题，再排查代码）：

```bash
# 终端A: 起一个 TLS 回显服务器(mTLS: -Verify 1 强制要求客户端证书)
openssl s_server -accept 8443 -cert server.crt -key server.key \
                 -CAfile ca.crt -Verify 1

# 终端B: 客户端连接(带客户端证书)
openssl s_client -connect 127.0.0.1:8443 -CAfile ca.crt \
                 -cert client.crt -key client.key
# 看到 "Verify return code: 0 (ok)" 后, 敲字符回车, 终端A会显示 → 信道已通
# 去掉 -cert/-key 再连: 握手失败, 服务器要求证书而客户端没给 → mTLS 生效
```

### 2.6 常见坑与排错表（PKI 搭建）

| 现象 | 根因 | 解决 |
|------|------|------|
| curl/浏览器报主机名不匹配，但 CN 明明正确 | **没签 SAN**，现代客户端忽略 CN | 用 `-extfile` 带上 `subjectAltName`，重签 |
| 用 IP 直连报主机名不匹配 | SAN 里只有 DNS 条目 | SAN 加 `IP:x.x.x.x`（注意 `IP:` 前缀，写成 `DNS:127.0.0.1` 无效） |
| `openssl x509 -req` 签出的证书没有扩展 | 该命令**默认丢弃 CSR 里的扩展**，必须显式给 | 一律用 `-extfile xx.ext` 传扩展，签完 `-text` 复核 |
| 客户端证书被服务器拒绝 `unsupported certificate` | extendedKeyUsage 签成了 serverAuth | 客户端证书用 `clientAuth` |
| `openssl verify` OK 但程序验证失败 | verify 默认不校验主机名/用途 | 加 `-verify_hostname broker.lan -purpose sslserver` 复现程序行为 |
| 重签证书后客户端仍报错 | 客户端/浏览器缓存了旧会话或旧文件 | 确认加载的是新文件；浏览器需清状态 |
| 私钥文件被 mosquitto/nginx 拒读 | 权限问题（服务以非 root 跑） | `chown mosquitto: server.key && chmod 640 server.key` |

---

## 三、OpenSSL C API：完整 TLS TCP 客户端

### 3.1 对象模型与生命周期

OpenSSL 的 API 围绕两个核心对象，关系类似"配置模板 vs 连接实例"：

```
SSL_CTX  (进程级, 通常一个): 协议版本范围、CA、本端证书/私钥、验证策略
   │  SSL_new(ctx)  —— 每条连接从模板"克隆"出实例
   ▼
SSL      (连接级, 每条 TCP 连接一个): 握手状态机、会话密钥、收发缓冲
```

标准生命周期（客户端）：

```
SSL_CTX_new(TLS_client_method())          ← 1.1.0 起自动初始化库, 无需 SSL_library_init
  ├─ SSL_CTX_set_min_proto_version()        限定 >= TLS1.2
  ├─ SSL_CTX_load_verify_locations()        加载 ca.crt(信任锚)
  ├─ SSL_CTX_set_verify(SSL_VERIFY_PEER)    开启对端证书验证(客户端默认竟是不验证!)
  └─ [mTLS] SSL_CTX_use_certificate_chain_file / use_PrivateKey_file / check_private_key
        │
socket() + connect()                      ← 普通 TCP, epoll 笔记里的老朋友
        │
SSL_new(ctx) → SSL_set_fd(ssl, sockfd)
  ├─ SSL_set_tlsext_host_name()             SNI: 告诉服务器"我要连哪个域名"
  └─ SSL_set1_host()                        开启主机名校验(对照证书 SAN)
        │
SSL_connect()                             ← 在这一步完成整个握手(阻塞版)
        │
SSL_write() / SSL_read()                  ← 替代 send/recv
        │
SSL_shutdown() → SSL_free() → close(fd) → SSL_CTX_free()
```

**三个最容易漏的点**：① `SSL_CTX_set_verify(SSL_VERIFY_PEER, ...)`——客户端不设这个也能握手成功，但**不验证服务器证书**，等于裸奔；② `SSL_set1_host()`——即使开了 VERIFY_PEER，OpenSSL 默认也**不校验主机名**（历史包袱），必须显式设置，否则拿着任意一张本 CA 签的证书都能冒充你的服务器；③ SNI——虚拟主机环境（一 IP 多域名）没有 SNI 服务器不知道该出示哪张证书。

### 3.2 完整示例 `tls_client.c`（在第二章 PKI 下可跑通）

```c
/* tls_client.c — TLS TCP 客户端完整示例
 *
 * 功能: 连接 TLS 服务器 → 严格验证证书(链+主机名) → 发送一行, 读回显
 * 编译: gcc -Wall -O2 tls_client.c -o tls_client -lssl -lcrypto
 * 用法: ./tls_client <host> <port> <ca.crt> [client.crt client.key]
 *       带后两个参数即启用 mTLS
 * 测试: 先跑 openssl s_server -accept 8443 -cert server.crt -key server.key
 *       ./tls_client localhost 8443 ca.crt
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>

#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>

/* 普通 TCP 连接: getaddrinfo 遍历地址族, 与 epoll 笔记 2.3 节相同套路(阻塞版) */
static int tcp_connect(const char *host, const char *port)
{
    struct addrinfo hints = {0}, *res, *rp;
    hints.ai_family   = AF_UNSPEC;      /* IPv4/IPv6 都试 */
    hints.ai_socktype = SOCK_STREAM;

    int rc = getaddrinfo(host, port, &hints, &res);
    if (rc != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(rc));
        return -1;
    }
    int fd = -1;
    for (rp = res; rp != NULL; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) break;  /* 成功 */
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

/* 统一的 OpenSSL 错误打印: errno 体系对 OpenSSL 无效,
 * 必须用它自己的错误队列(线程局部的错误码栈) */
static void ssl_perror(const char *msg)
{
    fprintf(stderr, "%s:\n", msg);
    ERR_print_errors_fp(stderr);        /* 弹出并打印整条错误队列 */
}

int main(int argc, char *argv[])
{
    if (argc != 4 && argc != 6) {
        fprintf(stderr,
            "用法: %s <host> <port> <ca.crt> [client.crt client.key]\n", argv[0]);
        return 1;
    }
    const char *host = argv[1], *port = argv[2], *cafile = argv[3];

    /* ---------- 1. SSL_CTX: 进程级配置模板 ---------- */
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());  /* 自动协商最高版本 */
    if (!ctx) { ssl_perror("SSL_CTX_new"); return 1; }

    /* 拒绝老掉牙的 TLS1.0/1.1(有已知弱点, 现代服务器也不开了) */
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);

    /* 加载信任锚: 我们自建的 CA. 生产上连公网服务则改为系统信任库:
     *   SSL_CTX_set_default_verify_paths(ctx);  → /etc/ssl/certs */
    if (SSL_CTX_load_verify_locations(ctx, cafile, NULL) != 1) {
        ssl_perror("加载 CA 失败"); goto err_ctx;
    }

    /* 关键! 客户端默认 SSL_VERIFY_NONE(不验证服务器), 必须显式开启.
     * 开启后 SSL_connect 会在证书验证失败时直接让握手失败 */
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);

    /* ---------- 可选: mTLS 客户端证书 ---------- */
    if (argc == 6) {
        /* use_certificate_chain_file 可加载"设备证书+中间CA"拼接的 PEM */
        if (SSL_CTX_use_certificate_chain_file(ctx, argv[4]) != 1 ||
            SSL_CTX_use_PrivateKey_file(ctx, argv[5], SSL_FILETYPE_PEM) != 1) {
            ssl_perror("加载客户端证书/私钥失败"); goto err_ctx;
        }
        if (SSL_CTX_check_private_key(ctx) != 1) {   /* 证书与私钥是否配对 */
            ssl_perror("客户端证书与私钥不匹配"); goto err_ctx;
        }
    }

    /* ---------- 2. TCP 连接(TLS 之下先得有 TCP) ---------- */
    int fd = tcp_connect(host, port);
    if (fd < 0) { perror("tcp_connect"); goto err_ctx; }

    /* ---------- 3. SSL 实例: 绑定 fd, 设置 SNI 与主机名校验 ---------- */
    SSL *ssl = SSL_new(ctx);
    if (!ssl) { ssl_perror("SSL_new"); goto err_fd; }
    SSL_set_fd(ssl, fd);

    /* SNI 扩展: 服务器据此选择出示哪张证书(一 IP 多域名场景必需) */
    SSL_set_tlsext_host_name(ssl, host);

    /* 主机名校验: 用 host 对照证书 SAN. 不调用这个 = 任意本 CA 签发的
     * 证书都能冒充目标服务器 —— 与"关闭验证"几乎一样危险 */
    if (SSL_set1_host(ssl, host) != 1) {
        ssl_perror("SSL_set1_host"); goto err_ssl;
    }

    /* ---------- 4. TLS 握手 ---------- */
    int r = SSL_connect(ssl);
    if (r != 1) {
        /* 先看证书验证结果: 大多数握手失败是证书问题, 这里能拿到人话 */
        long vr = SSL_get_verify_result(ssl);
        if (vr != X509_V_OK)
            fprintf(stderr, "证书验证失败: %s (code=%ld)\n",
                    X509_verify_cert_error_string(vr), vr);
        /* 再看 SSL 层错误分类(非阻塞时这里区分 WANT_READ/WANT_WRITE, 见第四章) */
        fprintf(stderr, "SSL_get_error = %d\n", SSL_get_error(ssl, r));
        ssl_perror("SSL_connect 失败");
        goto err_ssl;
    }

    /* 握手成功: 打印协商结果与对端证书信息 */
    printf("协议: %s, 套件: %s\n", SSL_get_version(ssl),
           SSL_get_cipher(ssl));
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
    X509 *peer = SSL_get1_peer_certificate(ssl);   /* 3.0 起改名 */
#else
    X509 *peer = SSL_get_peer_certificate(ssl);
#endif
    if (peer) {
        char subj[256];
        X509_NAME_oneline(X509_get_subject_name(peer), subj, sizeof(subj));
        printf("服务器证书: %s\n", subj);
        X509_free(peer);          /* get1 语义: 引用计数+1, 用完必须 free */
    }

    /* ---------- 5. 应用数据: SSL_write / SSL_read ---------- */
    const char msg[] = "hello over TLS\n";
    if (SSL_write(ssl, msg, sizeof(msg) - 1) <= 0) {
        ssl_perror("SSL_write"); goto err_ssl;
    }

    char buf[512];
    int n = SSL_read(ssl, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        printf("收到 %d 字节: %s", n, buf);
    } else {
        /* n<=0 不一定是错误: 对端可能发送 close_notify 正常关闭 */
        int e = SSL_get_error(ssl, n);
        if (e == SSL_ERROR_ZERO_RETURN)
            printf("对端正常关闭 TLS 连接(close_notify)\n");
        else
            ssl_perror("SSL_read");
    }

    /* ---------- 6. 有序拆除: 先 TLS 层, 再 TCP 层 ---------- */
    SSL_shutdown(ssl);    /* 发送 close_notify; 返回0表示还没收到对方的, 可再调一次 */
    SSL_free(ssl);
    close(fd);
    SSL_CTX_free(ctx);
    return 0;

err_ssl: SSL_free(ssl);
err_fd:  close(fd);
err_ctx: SSL_CTX_free(ctx);
    return 1;
}
```

### 3.3 编译、运行、验证

```bash
cd ~/pki
gcc -Wall -O2 tls_client.c -o tls_client -lssl -lcrypto   # WSL2 先装 libssl-dev

# 场景1: 单向认证
openssl s_server -accept 8443 -cert server.crt -key server.key &   # 对端
./tls_client localhost 8443 ca.crt
#   协议: TLSv1.3, 套件: TLS_AES_256_GCM_SHA384
#   服务器证书: /C=CN/O=MyTestPKI/CN=broker.lan
# (s_server 终端里敲字可回传, 演示双向数据)

# 场景2: 故意破坏 — 用错误 CA 验证(体验报错)
./tls_client localhost 8443 /etc/ssl/certs/ca-certificates.crt
#   证书验证失败: unable to get local issuer certificate (code=20)

# 场景3: 主机名不匹配(127.0.0.1 不在 SAN? 在的话换个不存在的名字试)
# 把 /etc/hosts 加 "127.0.0.1 evil.lan" 后:
./tls_client evil.lan 8443 ca.crt
#   证书验证失败: hostname mismatch (code=62)

# 场景4: mTLS
kill %1
openssl s_server -accept 8443 -cert server.crt -key server.key \
                 -CAfile ca.crt -Verify 1 &
./tls_client localhost 8443 ca.crt                      # 失败: 服务器要证书
./tls_client localhost 8443 ca.crt client.crt client.key  # 成功
```

### 3.4 错误处理体系：SSL_get_error 的语义（面试高频）

OpenSSL 的 I/O 函数（`SSL_connect/accept/read/write`）返回 `<=0` 时，**不能看 errno**，要立刻用 `SSL_get_error(ssl, ret)` 分类——注意中间不能插入其他 SSL 调用（错误状态是按连接暂存的）：

| 返回值 | 含义 | 应对 |
|--------|------|------|
| `SSL_ERROR_NONE` | 成功 | — |
| `SSL_ERROR_ZERO_RETURN` | 对端发来 close_notify，TLS 层正常关闭 | 走关闭流程（类比 `recv`返回0） |
| `SSL_ERROR_WANT_READ` | 底层 fd 暂不可读，需等可读后**重试同一调用** | 非阻塞核心，见第四章 |
| `SSL_ERROR_WANT_WRITE` | 底层 fd 暂不可写，需等可写后重试 | 同上 |
| `SSL_ERROR_SYSCALL` | 底层 I/O 出错（这时才看 errno；对端裸断连接也报这个） | 连接作废，不可再用（也不做 SSL_shutdown） |
| `SSL_ERROR_SSL` | 协议层错误（证书验证失败、握手参数不合等） | `ERR_print_errors_fp` 打详情；连接作废 |

配套的详细信息在**错误队列**里：`ERR_get_error()` 逐条取，`ERR_print_errors_fp(stderr)` 一次倒完。排错时真正有用的人话（比如 `certificate verify failed`）都在这个队列里，只看返回值是查不出原因的。

### 3.5 常见坑与排错表（OpenSSL C API）

| 现象 | 根因 | 解决 |
|------|------|------|
| 不加载 CA、不设 verify 也"连接成功" | 客户端默认 `SSL_VERIFY_NONE` | 必须 `SSL_CTX_set_verify(SSL_VERIFY_PEER)`，把这行当模板固定下来 |
| 开了 VERIFY_PEER 仍能被同 CA 的其他证书冒充 | 没做主机名校验 | `SSL_set1_host()`（或 1.0.2 的 X509_VERIFY_PARAM API） |
| 连接虚拟主机拿到默认站点证书导致验证失败 | 没设 SNI | `SSL_set_tlsext_host_name()` |
| `SSL_read` 返回 -1 后用 perror 打印"Success" | errno 对 OpenSSL 大多无效 | 用 `SSL_get_error` + `ERR_print_errors_fp` |
| 程序退出时 valgrind 报内存泄漏 | `SSL_get1_peer_certificate` 拿的 X509 没 free；SSL/SSL_CTX 忘 free | `get1` 系列都要配对 `X509_free`；成对释放所有对象 |
| 对端异常断开时进程直接死掉 | `SIGPIPE`（写已关闭连接） | 与 epoll 笔记第 8 章相同：忽略 SIGPIPE 或 `SSL_MODE` 无关，socket 层处理 |
| 链接报 `undefined reference to SSL_...` | 少链接库或顺序错 | `-lssl -lcrypto`（ssl 在前），交叉编译还要 `-L` 指向目标平台库 |

---

## 四、与 epoll 集成：非阻塞 TLS 的处理模式

### 4.1 为什么 TLS 让"读写方向"变得不对称

在纯 TCP 的 epoll 服务器里（epoll 笔记第 5 章），"读事件处理读、写事件处理写"是天经地义的。TLS 打破了这个对称性，根源是**一次应用层读写可能触发底层双向流量**：

- **握手本身是多轮对话**：`SSL_connect`/`SSL_accept`/`SSL_do_handshake` 中途要发一段、等一段。非阻塞 fd 上，它随时可能"发不出去"（内核发送缓冲满 → WANT_WRITE）或"等对方的下一段"（→ WANT_READ）。
- **`SSL_read` 可能返回 WANT_WRITE**：TLS 1.3 的 KeyUpdate、会话票据应答等场景下，读操作内部需要先发出协议消息。
- **`SSL_write` 可能返回 WANT_READ**：对称的情形。

所以非阻塞 TLS 的正确心智模型是：**WANT_READ/WANT_WRITE 描述的是"底层 fd 接下来需要什么事件"，而不是"你刚才调的是读还是写"**。收到 WANT_WRITE，就去 epoll 注册 EPOLLOUT，等可写后**重试刚才那个函数**（哪怕它是 SSL_read）。

### 4.2 核心模式：状态 + "想要的事件"

连接结构体（对照 epoll 笔记 5.1 节）增加两个字段：

```c
enum tls_state { T_HANDSHAKING, T_OPEN, T_CLOSING };

struct conn {
    int             fd;
    SSL            *ssl;
    enum tls_state  state;
    uint32_t        want;      /* 当前向 epoll 注册的事件(EPOLLIN/EPOLLOUT) */
    /* ...发送队列、分帧缓冲等, 与纯 TCP 版一致... */
};

/* 按 SSL 的"要求"调整 epoll 关注的事件 */
static void conn_want(struct conn *c, int epfd, uint32_t events)
{
    if (c->want == events) return;             /* 避免无谓的系统调用 */
    struct epoll_event ev = { .events = events, .data.ptr = c };
    epoll_ctl(epfd, EPOLL_CTL_MOD, c->fd, &ev);
    c->want = events;
}
```

**握手推进函数**——无论 epoll 报的是可读还是可写，握手期一律调它：

```c
/* 返回: 1=握手完成, 0=继续等事件, -1=失败 */
static int tls_handshake_step(struct conn *c, int epfd)
{
    int r = SSL_do_handshake(c->ssl);          /* 客户端/服务器通用 */
    if (r == 1) {
        c->state = T_OPEN;
        conn_want(c, epfd, EPOLLIN);           /* 进入正常收发, 默认关注可读 */
        return 1;
    }
    switch (SSL_get_error(c->ssl, r)) {
    case SSL_ERROR_WANT_READ:
        conn_want(c, epfd, EPOLLIN);  return 0;   /* 等对方下一段握手消息 */
    case SSL_ERROR_WANT_WRITE:
        conn_want(c, epfd, EPOLLOUT); return 0;   /* 等内核缓冲腾出空间 */
    default:
        ERR_print_errors_fp(stderr);  return -1;  /* 证书/协议错误, 关连接 */
    }
}
```

**事件分发**——事件循环里不再按"读事件调读、写事件调写"，而是按连接状态分发：

```c
/* epoll_wait 返回后, 对每个就绪连接: */
if (c->state == T_HANDSHAKING) {
    if (tls_handshake_step(c, epfd) < 0) conn_close(c);
    continue;                       /* 握手期间读写事件都只喂给握手函数 */
}
/* T_OPEN 状态: 正常数据处理 */
if (ev & (EPOLLIN | EPOLLOUT)) {
    if (conn_do_read(c, epfd) < 0 || conn_flush_write(c, epfd) < 0)
        conn_close(c);
}
```

**读循环**（对照 epoll 笔记 3.2 节的 ET 读循环，把 `recv` 换成 `SSL_read` 后的差异）：

```c
static int conn_do_read(struct conn *c, int epfd)
{
    for (;;) {
        char buf[4096];
        int n = SSL_read(c->ssl, buf, sizeof(buf));
        if (n > 0) {
            feed_frame_parser(c, buf, n);      /* 分帧逻辑完全复用 TCP 版 */
            continue;
        }
        switch (SSL_get_error(c->ssl, n)) {
        case SSL_ERROR_WANT_READ:              /* 本轮数据读完了 */
            conn_want(c, epfd, EPOLLIN);  return 0;
        case SSL_ERROR_WANT_WRITE:             /* 读操作需要先写(如 KeyUpdate) */
            conn_want(c, epfd, EPOLLOUT); return 0;
        case SSL_ERROR_ZERO_RETURN:            /* 对端 TLS 层正常关闭 */
            return -1;
        default:
            return -1;
        }
    }
}
```

### 4.3 三条铁律与一个隐蔽陷阱

**铁律 1：重试必须用同样的参数**。`SSL_write` 返回 WANT_XXX 后，下次重试必须传**同一段数据**（OpenSSL 内部记录了未完成的写操作）。如果你的发送队列会挪动缓冲区（例如 realloc），要么设置：

```c
SSL_CTX_set_mode(ctx, SSL_MODE_ENABLE_PARTIAL_WRITE |     /* 允许部分写成功即返回 */
                      SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER); /* 允许重试时缓冲地址变化(内容仍须一致) */
```

`ENABLE_PARTIAL_WRITE` 让 `SSL_write` 语义靠近 `write`（写多少算多少），与 epoll 笔记 6.4 节的发送队列模式无缝衔接。

**铁律 2：WANT_READ ≠ 出错，也 ≠ 数据没了就绪事件才有**。它只是"现在推进不下去"，绝不能当错误关连接。

**铁律 3（隐蔽陷阱）：`SSL_pending()`——TLS 记录缓冲会"藏数据"**。TLS 按**记录**（最大 16KB）解密：一次底层 `read` 可能取回 1.5 个记录，`SSL_read(buf, 100)` 只取走 100 字节，剩余**已解密数据留在 OpenSSL 用户态缓冲里**——内核 socket 缓冲已空，**epoll 不会再报可读**！LT 模式也救不了你（epoll 看的是内核缓冲，不是 OpenSSL 缓冲）。因此每轮处理完必须检查：

```c
/* 事件处理末尾: OpenSSL 缓冲里还有已解密数据, 必须继续消费, 不能等 epoll */
while (SSL_pending(c->ssl) > 0) {
    conn_do_read(c, epfd);
}
/* 更稳的写法是 conn_do_read 内部循环读到 WANT_READ 为止(上面示例已如此),
 * 此时 SSL_pending 自然为 0 —— 这正是"读到 EAGAIN"纪律在 TLS 层的对应物 */
```

### 4.4 常见坑与排错表（非阻塞 TLS）

| 现象 | 根因 | 解决 |
|------|------|------|
| 偶发"卡住"：对端发了数据但 epoll 不触发 | 数据滞留在 OpenSSL 记录缓冲，内核缓冲已空 | 循环 `SSL_read` 到 WANT_READ；或检查 `SSL_pending()` |
| WANT_WRITE 被当错误处理，连接被误关 | 把返回 ≤0 一律视为失败 | 严格按 `SSL_get_error` 分类 |
| 重试 SSL_write 报 `bad write retry` | 重试时换了缓冲区地址/长度 | 同参数重试，或设 `SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER` |
| 握手期 EPOLLOUT 常驻导致 CPU 空转 | 握手完成后没把关注事件切回 EPOLLIN | 参照 conn_want 模式；EPOLLOUT 用完即撤（epoll 笔记 5.2 的老规矩） |
| ET 模式偶发丢事件 | SSL 一层之后仍必须"读/写到 WANT_XXX 为止" | ET 纪律对 SSL_read/SSL_write 同样适用 |
| 服务器上千连接握手时 CPU 尖峰 | 非对称运算集中发生 | 正常现象；可限流新连接握手数，或硬件加速 |

---

## 五、MQTT over TLS：mosquitto 全流程

前置：RS485_ModbusRTU_MQTT.md 5.6 节的 mosquitto 明文 1883 流程已跑通，第二章的 `~/pki` 证书已生成。目标：8883 端口 + mTLS。

### 5.1 broker 侧配置

```bash
# 1. 部署证书(mosquitto 以 mosquitto 用户运行, 注意私钥权限)
sudo mkdir -p /etc/mosquitto/certs
sudo cp ~/pki/ca.crt ~/pki/server.crt ~/pki/server.key /etc/mosquitto/certs/
sudo chown mosquitto: /etc/mosquitto/certs/server.key
sudo chmod 640 /etc/mosquitto/certs/server.key

# 2. TLS 监听配置
sudo tee /etc/mosquitto/conf.d/tls.conf > /dev/null <<'EOF'
# ===== 8883: MQTT over TLS (mTLS) =====
listener 8883
cafile   /etc/mosquitto/certs/ca.crt      # 验证"客户端证书"用的信任锚
certfile /etc/mosquitto/certs/server.crt  # broker 出示给客户端的证书
keyfile  /etc/mosquitto/certs/server.key

require_certificate true        # 强制客户端出示证书 => mTLS; 设 false 则退化为单向认证
use_identity_as_username true   # 直接拿客户端证书的 CN 当用户名(device-0001), 免密码
allow_anonymous false
EOF

# 3. 重启并确认监听
sudo systemctl restart mosquitto
ss -ltnp | grep 8883
# 排错入口: journalctl -u mosquitto -e   (证书路径/权限错误都在这里报)
```

配置项语义：`cafile` 是"我用什么验证**对方**"，`certfile/keyfile` 是"我自己的身份"——与客户端参数镜像对称。`use_identity_as_username` 打通了 TLS 身份与 MQTT ACL：`acl_file` 里就能按 `user device-0001` 限制每台设备只能碰自己的 topic 前缀（呼应 RS485_ModbusRTU_MQTT.md 5.7 节的 ACL 建议）。

### 5.2 命令行验证（先于代码，隔离问题）

```bash
# 证书 SAN 里签了 broker.lan, 让名字可解析(也可以直接用 localhost, SAN 里也有)
grep -q broker.lan /etc/hosts || echo "127.0.0.1 broker.lan" | sudo tee -a /etc/hosts

# 终端A: 订阅
mosquitto_sub -h broker.lan -p 8883 \
    --cafile ~/pki/ca.crt --cert ~/pki/client.crt --key ~/pki/client.key \
    -t 'sensors/#' -v

# 终端B: 发布
mosquitto_pub -h broker.lan -p 8883 \
    --cafile ~/pki/ca.crt --cert ~/pki/client.crt --key ~/pki/client.key \
    -t 'sensors/room1/temp' -m '23.5' -d

# 负面用例(每个都应失败, 失败即证明安全配置生效):
mosquitto_pub -h broker.lan -p 8883 --cafile ~/pki/ca.crt -t t -m 1
#   → 失败: require_certificate 而客户端没带证书
mosquitto_pub -h 127.0.0.1 -p 8883 --cafile ~/pki/ca.crt --cert ... --key ...
#   → 若 SAN 未含 IP:127.0.0.1 则主机名校验失败
mosquitto_pub -h broker.lan -p 1883 -t t -m 1
#   → 明文口若还开着, 说明该关了: 生产 broker 不留 1883
```

`--insecure` 参数可以跳过主机名校验——**只允许在排错时临时用**，用它连通了恰好说明你的证书 SAN 与主机名不匹配，修证书而不是留参数。

### 5.3 libmosquitto C 客户端的 TLS 参数

在 RS485_ModbusRTU_MQTT.md 6.1 节的完整客户端基础上，`mosquitto_connect` 之前插入：

```c
/* TLS 参数必须在 connect 之前设置 */
int rc = mosquitto_tls_set(mosq,
        "/etc/myapp/certs/ca.crt",     /* cafile: 验证 broker 的信任锚 */
        NULL,                          /* capath: 目录形式的 CA 库, 与 cafile 二选一 */
        "/etc/myapp/certs/client.crt", /* mTLS: 设备证书(单向认证传 NULL) */
        "/etc/myapp/certs/client.key", /* mTLS: 设备私钥(单向认证传 NULL) */
        NULL);                         /* 私钥口令回调(私钥加密存储时用) */
if (rc != MOSQ_ERR_SUCCESS) {
    fprintf(stderr, "tls_set: %s\n", mosquitto_strerror(rc));
    return -1;
}

/* 限定协议版本(可选, 默认已是安全值) */
mosquitto_tls_opts_set(mosq, 1 /*SSL_VERIFY_PEER*/, "tlsv1.2", NULL);

/* 确认主机名校验开启(默认 false 即校验; 千万别在生产设 true) */
mosquitto_tls_insecure_set(mosq, false);

/* 端口换 8883; host 必须与证书 SAN 匹配 */
mosquitto_connect(mosq, "broker.lan", 8883, 60);
```

libmosquitto 底层就是 OpenSSL：`tls_set` 的三个文件参数分别对应第三章的 `SSL_CTX_load_verify_locations` 与 `use_certificate/use_PrivateKey`；`tls_insecure_set(true)` 对应"跳过 SSL_set1_host"——第三章理解了，这里只是换壳。

### 5.4 8883 全流程验证清单

按顺序执行，每步失败都能立刻定位层次（这个"分层验尸"顺序本身值得背下来）：

```bash
# ① TCP 层通不通
nc -zv broker.lan 8883                      # 失败 → 防火墙/监听没起来
# ② TLS 层握手+证书链(第八章详解输出)
openssl s_client -connect broker.lan:8883 -CAfile ~/pki/ca.crt \
    -cert ~/pki/client.crt -key ~/pki/client.key -brief
#   期望: Verification: OK    失败 → 证书问题, 与 MQTT 无关
# ③ MQTT 层
mosquitto_sub ... (见 5.2)                  # 失败 → 看 journalctl -u mosquitto
# ④ 自己的 C 客户端
./mqtt_temp_client                          # 失败 → 对比 ③ 的参数找差异
```

### 5.5 常见坑与排错表（MQTT over TLS）

| 现象 | 根因 | 解决 |
|------|------|------|
| broker 起不来，日志 `Unable to load server key file` | 私钥权限/属主不对 | `chown mosquitto:` + `chmod 640` |
| 客户端 `certificate verify failed` | CA 不对/证书过期/设备时间错 | `openssl s_client` 独立验证；查设备时间（7.3 节） |
| `hostname does not match` | 连接用的 host 不在服务器证书 SAN 里 | 用 SAN 里的名字连；或重签证书补 SAN 条目 |
| 加 `--insecure` 能通，不加不通 | 就是主机名/SAN 问题 | 修证书，禁止把 --insecure 带上生产 |
| broker 日志 `peer did not return a certificate` | require_certificate 但客户端没配 cert/key | 客户端补 `--cert/--key`（或 tls_set 后两参数） |
| 用户名密码正确仍 rc=5 | `use_identity_as_username` 开启后忽略 password_file | 二选一：证书身份或密码身份，别混叠 |
| 1883 通、8883 连接秒断 | 客户端以明文连 8883（没配 TLS 参数） | mosquitto 日志会有提示；客户端必须启用 TLS 再连 8883 |
| WSL2 里 broker 起了，Windows 侧连不上 | WSL2 NAT 网络 | 在 WSL2 内测试；或 Windows 侧用 `localhost`（WSL2 端口转发）排查 |

---

## 六、libcurl 的 HTTPS

设备侧除了 MQTT，还常用 HTTPS 拉配置、传文件、OTA 下载，C 语言标准答案是 libcurl（`sudo apt install libcurl4-openssl-dev`，注意选 OpenSSL 后端的包）。

### 6.1 基本 HTTPS GET + 自建 CA

```c
/* https_get.c — libcurl HTTPS 最小示例(自建 PKI 场景)
 * 编译: gcc -Wall https_get.c -o https_get -lcurl
 */
#include <stdio.h>
#include <curl/curl.h>

/* 响应体回调: 生产中写入缓冲/文件, 这里直接打印 */
static size_t on_body(char *ptr, size_t size, size_t nmemb, void *ud)
{
    (void)ud;
    fwrite(ptr, size, nmemb, stdout);
    return size * nmemb;     /* 返回值不等于输入长度会中止传输 */
}

int main(void)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);      /* 进程级初始化, 只做一次 */
    CURL *curl = curl_easy_init();
    if (!curl) return 1;

    curl_easy_setopt(curl, CURLOPT_URL, "https://broker.lan:8443/config.json");

    /* --- 证书验证三件套 --- */
    /* 信任锚: 自建 CA. 连公网服务时删掉这行, libcurl 默认用系统信任库 */
    curl_easy_setopt(curl, CURLOPT_CAINFO, "/etc/myapp/certs/ca.crt");
    /* 以下两项是默认值, 显式写出表达"我知道它们的存在, 并且绝不关闭": */
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);  /* 验证证书链 */
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);  /* 校验主机名与 SAN 匹配 */

    /* --- mTLS(需要时) --- */
    curl_easy_setopt(curl, CURLOPT_SSLCERT, "/etc/myapp/certs/client.crt");
    curl_easy_setopt(curl, CURLOPT_SSLKEY,  "/etc/myapp/certs/client.key");

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);     /* HTTP>=400 视为失败 */
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);        /* 嵌入式必设超时 */

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK)
        /* CURLE_PEER_FAILED_VERIFICATION(60): 证书验证失败
         * CURLE_SSL_CACERT_BADFILE(77):      CA 文件读不到 */
        fprintf(stderr, "curl 失败(%d): %s\n", res, curl_easy_strerror(res));

    curl_easy_cleanup(curl);
    curl_global_cleanup();
    return res == CURLE_OK ? 0 : 1;
}
```

命令行等价物（写代码前先用它验证环境）：

```bash
curl --cacert ~/pki/ca.crt --cert ~/pki/client.crt --key ~/pki/client.key \
     https://broker.lan:8443/config.json -v
```

### 6.2 为什么绝不能在生产关闭 VERIFYPEER（面试高频）

网上大量"解决 SSL 错误"的答案是 `CURLOPT_SSL_VERIFYPEER, 0L`（命令行 `curl -k`）。必须理解它意味着什么：

- **VERIFYPEER=0 之后，TLS 只剩下"对随机某人加密"**。任何中间人（劫持 DNS、伪造网关、公共 WiFi 的透明代理）都可以出示随手生成的自签证书，你的设备照单全收，与它建立"加密"连接——攻击者全程明文看你的数据、篡改你下发的 OTA 固件。加密而不认证 ≈ 把保险箱钥匙交给不核对身份的快递员。
- **VERIFYHOST=0 是等价的洞**：验证了"证书是某个可信 CA 签的"，却不看签给谁——攻击者拿一张自己域名的合法证书就能冒充你的服务器。两个开关必须同时保持默认开启。
- 真实事故模式：开发期用 `-k` 调通 → 代码带 0L 进了产线 → 设备 OTA 通道可被中间人注入任意固件。**正确的因果是：验证失败说明证书或时间有问题，修它（第二章/7.3 节），而不是关验证**。排错允许用一次 `-k` 来确认"问题确实出在验证环节"，但它是诊断动作，不是修复。

### 6.3 常见坑与排错表（libcurl HTTPS）

| 现象 | 根因 | 解决 |
|------|------|------|
| CURLE_PEER_FAILED_VERIFICATION (60) | CA 不对/过期/主机名不匹配/设备时间错 | `curl -v` 看详细原因；`openssl s_client` 复核 |
| CURLE_SSL_CACERT_BADFILE (77) | CAINFO 路径错误或文件不可读 | 检查路径；交叉编译的 curl 默认 CA 路径可能指向不存在的位置 |
| 板子上 curl 一律验证失败，PC 上正常 | 板子 rootfs 没装 `ca-certificates`（连公网）或时间错 | 部署 CA 包/自家 ca.crt；先对时（7.3 节） |
| `curl -k` 通、去掉不通就长期带着 -k | 掩盖真实问题 | 见 6.2；定位并修复证书/时间 |
| CURLOPT_SSLKEY 报格式错误 | 私钥是加密 PEM 或 DER | `CURLOPT_KEYPASSWD` 提供口令，或转成未加密 PEM |
| 交叉编译链接 curl 失败 | curl 依赖 openssl/zlib 的目标平台版本 | 依赖库全部交叉编译并用 `--with-openssl=路径` 配置（7.4 节思路） |

---

## 七、嵌入式特有话题

### 7.1 OpenSSL vs mbedTLS 选型（面试高频）

| 维度 | OpenSSL | mbedTLS |
|------|---------|---------|
| 目标场景 | 通用/服务器/嵌入式 Linux | **MCU/RTOS/资源受限**（也可用于 Linux） |
| 代码体积 | libssl+libcrypto 数 MB（可裁剪但下限高） | **裁剪后几十~几百 KB**（`mbedtls_config.h` 宏开关粒度极细） |
| RAM 占用 | 每连接数十 KB 起 | 单连接可压到 ~10KB 级（可配小收发缓冲） |
| 许可证 | 3.0 起 Apache-2.0（1.x 是旧双许可证） | Apache-2.0 |
| API 风格 | 历史包袱重，抽象层多 | 干净、无全局状态、上下文显式传递 |
| 功能覆盖 | 最全（各种算法/协议/PKCS 工具箱） | 覆盖 TLS 常用面，冷门特性少 |
| 生态 | 发行版标配；libcurl/mosquitto/nginx 默认后端 | lwIP、各 RTOS、ESP-IDF 标配 |
| 硬件加速 | ENGINE/provider 机制 | ALT 实现接口（对接芯片加密外设） |

**选型答法**：跑完整 Linux 的板子（本仓库路线：buildroot/yocto rootfs、内存百 MB 级）**默认 OpenSSL**——发行版/构建系统原生集成，mosquitto、curl 都依赖它，不引入第二套 TLS 栈；MCU + RTOS（回顾 03_单片机与RTOS）或内存卡在几百 KB 时选 **mbedTLS**。同一产品线两种芯片并存时，可用抽象层（如 mosquitto 支持两种后端编译）隔离。另一个候选 wolfSSL 性能与体积优秀但 GPLv2/商业双许可，商用需评估。

### 7.2 证书部署与轮换策略

设备侧要管理的三类材料，寿命与更新方式完全不同：

| 材料 | 典型有效期 | 存放 | 更新方式 |
|------|-----------|------|---------|
| 根 CA（信任锚） | 10~20 年 | rootfs 只读分区 | 固件升级；**提前内置下一代根**实现平滑换根 |
| 设备证书+私钥 | 1~3 年 | 独立读写分区/安全芯片 | 产线烧录初始证书；在线轮换（EST/自研协议） |
| 服务器证书 | ≤825 天（公网 CA 更短） | 服务器侧 | 与设备无关——**前提是设备只信 CA 不信服务器证书本身** |

工程要点：

1. **设备验证的锚必须是 CA 证书，绝不能把服务器证书本身固定进固件**（服务器证书一年一换，换一次全网设备失联）。若要做 pinning，pin CA 公钥而非叶子证书。
2. **轮换要在过期前完成，且新旧证书有重叠期**：设备用旧证书连上平台 → 申请新证书 → 原子写入（写临时文件 + rename，防掉电半截）→ 下次连接用新证书 → 确认可用后删旧。过期后才轮换的设备只能靠"引导通道"（预置的恢复凭据）救回，这就是重叠期存在的意义。
3. **私钥不出设备**：轮换时设备本地生成新密钥对，只上送 CSR，平台签完回传证书——私钥从始至终不过网。有安全芯片（ATECC608/TPM2.0）时私钥在芯片内生成，物理不可导出。
4. 量产分离：产线烧"出生证书"（长效、仅用于首次注册），首次连云换取"工作证书"（短效、定期轮换）——AWS IoT fleet provisioning 就是这个模型。

### 7.3 设备时间不对导致证书验证失败（面试高频，经典坑）

**现象**：板子断电几天后上电，MQTT/HTTPS 全部报 `certificate verify failed`；`openssl s_client` 显示 `certificate is not yet valid`（错误码 9）或 `certificate has expired`（10）。

**根因**：证书验证必须检查 `notBefore ≤ 当前时间 ≤ notAfter`，而很多板子**没有 RTC 电池**，断电后时钟归零——启动时系统时间是 1970-01-01（epoch 0）或内核编译时间。在 1970 年看，2026 年签发的证书"尚未生效"。

**排查一分钟定位**：

```bash
date                                   # 第一步永远是看时间!
openssl s_client -connect host:8883 2>&1 | grep -E "verify (error|return)"
#   verify error:num=9:certificate is not yet valid   ← 时间在过去
#   verify error:num=10:certificate has expired       ← 时间在未来(或证书真过期)
```

**解决方案分层**：

```bash
# ① 有 RTC 芯片(如 DS3231/PCF8563, 挂 I2C — 见 04_通信协议 I2C 笔记):
#    内核配好驱动后启动时自动从 /dev/rtc0 恢复; 手动同步:
hwclock -s          # RTC → 系统时间
hwclock -w          # 系统时间 → RTC(NTP 校准后回写)

# ② 无 RTC: 启动后先 NTP 对时, 再启动 TLS 业务(服务依赖顺序!)
#    systemd: 业务 unit 加 After=time-sync.target + Wants=time-sync.target
#    并启用 systemd-timesyncd(轻量 SNTP 客户端, 嵌入式够用)
timedatectl set-ntp true

# ③ 兜底: fake-hwclock 思路 — 关机/每小时把当前时间存文件, 开机先恢复
#    保证时间"单调不倒退", 至少不会退回 1970
```

**鸡生蛋问题**：如果对时服务本身走 HTTPS（比如从自家服务器取时间），时间不对连不上、连不上就没时间。工程解法：NTP 用无认证的 UDP 123（可接受，时间不是机密）；或首次连接用"跳过时间检查、只做链验证"的宽松模式**仅获取时间**，拿到时间后立即用严格模式重连业务——切勿因此全局放松验证。

**面试标准叙述**："设备 TLS 验证失败先查三样：时间、CA 文件、主机名。时间排第一，因为无 RTC 设备断电后回到 1970 是嵌入式最高频的证书故障，而且报错信息（verify failed）不直接指向时间。"

### 7.4 交叉编译 OpenSSL 到 aarch64

buildroot/yocto 用户通常勾选即得（`BR2_PACKAGE_OPENSSL`）；需要手动编译时（厂商 SDK 缺失或要特定版本）：

```bash
# 工具链: 沿用本仓库交叉编译环境(aarch64-linux-gnu-gcc)
sudo apt install gcc-aarch64-linux-gnu

wget https://www.openssl.org/source/openssl-3.0.13.tar.gz
tar xf openssl-3.0.13.tar.gz && cd openssl-3.0.13

# Configure 参数:
#   linux-aarch64             目标平台(OpenSSL 自带的配置名, 非 autotools 的 --host)
#   --cross-compile-prefix    工具链前缀(注意结尾的连字符)
#   --prefix                  安装到独立目录, 不污染主机
#   no-tests                  跳过测试程序, 省编译时间
#   shared                    同时产出 .so(板子多个程序共享); 只要静态则 no-shared
./Configure linux-aarch64 \
    --cross-compile-prefix=aarch64-linux-gnu- \
    --prefix=$HOME/sysroot-aarch64/usr \
    --openssldir=/etc/ssl \
    no-tests shared

make -j$(nproc)
make install_sw        # 只装库+头文件+openssl 命令, 跳过 man 手册(全装极慢)

# 验证产物架构
file $HOME/sysroot-aarch64/usr/lib/libssl.so.3
#   ELF 64-bit LSB shared object, ARM aarch64 ...
```

应用侧链接与部署：

```makefile
# Makefile 片段(对照 06 笔记的交叉编译套路)
SYSROOT := $(HOME)/sysroot-aarch64
CC      := aarch64-linux-gnu-gcc
CFLAGS  += -I$(SYSROOT)/usr/include
LDFLAGS += -L$(SYSROOT)/usr/lib -lssl -lcrypto
```

```bash
# 运行库与 CA 部署到板子
scp $HOME/sysroot-aarch64/usr/lib/lib{ssl,crypto}.so.3 root@board:/usr/lib/
scp ~/pki/ca.crt root@board:/etc/myapp/certs/
# 板上确认: ldd ./tls_client 无 "not found"; date 时间正确!
```

注意：`--openssldir` 是**运行时**在目标系统上找配置/默认 CA 的路径（写 `/etc/ssl` 这类板上路径），与 `--prefix`（编译期安装位置）语义不同，两者写反是常见错误。

### 7.5 常见坑与排错表（嵌入式）

| 现象 | 根因 | 解决 |
|------|------|------|
| 上电后 TLS 全挂，过一会儿自己好了 | NTP 未同步前业务已启动 | 业务服务依赖 time-sync.target；或业务内检测时间合理性再发起连接 |
| 每年固定日期批量设备失联 | 设备证书统一到期且无轮换机制 | 提前轮换+重叠期（7.2）；监控证书剩余有效期并上报 |
| 换服务器证书导致全网设备失联 | 设备 pin 了叶子证书 | 只信 CA/pin CA 公钥 |
| 板上程序 `error while loading shared libraries: libssl.so.3` | 运行库没部署或版本不符 | 部署对应 .so；或改静态链接（体积换省事） |
| 交叉编译 Configure 报错找不到编译器 | prefix 少了结尾连字符 | `--cross-compile-prefix=aarch64-linux-gnu-` |
| 板上 openssl 命令报找不到配置 | --openssldir 指向了主机路径 | 重新以板上路径配置；或设 OPENSSL_CONF 环境变量 |
| mbedTLS 握手报内存不足 | 默认 16KB 记录缓冲对小 RAM 太大 | 启用 `MBEDTLS_SSL_MAX_CONTENT_LEN` 裁剪（需两端支持 max_fragment_length） |

---

## 八、诊断工具：openssl s_client 输出解读

`openssl s_client` 之于 TLS，相当于 `nc` 之于 TCP——**绕开你的程序直接测服务器**，是分层排错的第②层（见 5.4 节清单）。

### 8.1 标准用法与健康输出

```bash
openssl s_client -connect broker.lan:8883 \
    -CAfile ~/pki/ca.crt \
    -servername broker.lan \
    -verify_hostname broker.lan \
    -showcerts
# -servername      发送 SNI(默认用 -connect 的主机名, 显式写不吃亏)
# -verify_hostname 让 s_client 也做主机名校验(默认不做! 与程序行为对齐)
# -showcerts       打印服务器发来的整条证书链(查"缺中间证书"必用)
# mTLS 服务器则再加: -cert client.crt -key client.key
```

健康输出逐段解读（省略无关行）：

```
CONNECTED(00000003)                      ← ① TCP 已通(卡在这之前是网络问题)
depth=1 CN = My Test Root CA
verify return:1                          ← ② 逐级验证证书链, return:1 = 该级通过
depth=0 CN = broker.lan
verify return:1
---
Certificate chain                        ← ③ 服务器发来的链(顺序: 叶子→中间CA)
 0 s:CN = broker.lan                        s: = Subject(证书是谁的)
   i:CN = My Test Root CA                   i: = Issuer(谁签的)
---
SSL handshake has read 1290 bytes ...    ← ④ 握手确实完成了字节交换
New, TLSv1.3, Cipher is TLS_AES_256_GCM_SHA384   ← ⑤ 协商出的版本与套件
Verify return code: 0 (ok)               ← ⑥ 最终裁决, 只认这行是 0 才算过
---
```

之后进入交互模式，可以手敲应用层协议验证（HTTP 可敲 `GET / HTTP/1.0`；MQTT 是二进制敲不了，看到握手成功即达到目的，Ctrl+C 退出）。快速模式 `-brief` 只输出协商结果与验证结论，适合写进脚本。

### 8.2 典型失败输出与定位（背下这张表）

| Verify return code / 报错 | 含义 | 根因与修法 |
|--------------------------|------|-----------|
| `20 (unable to get local issuer certificate)` | 拼不出到信任锚的路径 | 客户端 CA 文件不对/没传 `-CAfile`；用自建 PKI 却验了系统信任库 |
| `21 (unable to verify the first certificate)` | 只收到叶子证书，缺中间 CA | **服务器没发完整链**：把中间 CA 拼进 certfile（`cat server.crt intermediate.crt > chain.crt`） |
| `19 (self-signed certificate in certificate chain)` | 链到达了一个客户端不认识的自签根 | 客户端未加载这条链的根 CA（自建 PKI 忘传 ca.crt 的典型报错） |
| `18 (self-signed certificate)` | 服务器用的是纯自签证书 | 测试可临时 -CAfile 它自己；正确做法是按第二章建 CA 重签 |
| `10 (certificate has expired)` | 证书过期，或**本机时间在未来** | 先 `date`，再 `openssl x509 -noout -dates` 看真实有效期 |
| `9 (certificate is not yet valid)` | 本机时间在证书生效前 | 几乎必是设备时间问题（7.3 节），先对时 |
| `62 (hostname mismatch)` | SAN 与 -verify_hostname 不匹配 | 换 SAN 里的名字连，或重签证书（2.3 节） |
| `alert unknown ca` (握手 alert 48) | **对端**不认我们的证书 | 方向反了：是服务器拒绝了客户端证书——查 broker 的 cafile 是否含签发客户端证书的 CA |
| `alert handshake failure` (40) | 版本/套件谈不拢，或 mTLS 缺客户端证书 | `-tls1_2`/`-tls1_3` 逐版本试探；补 `-cert -key` |
| `wrong version number` | 对端根本不是 TLS（连到了 1883 明文口？） | 确认端口；抓到明文应答会被当成非法 TLS 记录头 |
| `CONNECTED` 后立刻断开、无证书 | 对端要求 SNI/直接 RST，或防火墙深度包检测 | 加 `-servername`；换网络环境验证 |

两个进阶开关：`-msg` 打印每条握手消息（定位"停在哪一步"），`-dates -noout` 配合 `openssl x509` 看任意证书有效期。**排错心法**：s_client 通、程序不通 → 差异一定在程序参数（CA 路径/主机名/客户端证书）；s_client 也不通 → 修服务器或证书，别动客户端代码。

### 8.3 常见坑与排错表（诊断工具）

| 现象 | 根因 | 解决 |
|------|------|------|
| s_client 显示 `Verify return code: 0` 但程序主机名校验失败 | s_client 默认**不校验主机名** | 加 `-verify_hostname` 使其与程序行为一致 |
| s_client 挂着不动 | 握手完成后进入交互模式等输入 | 正常；脚本里用 `-brief < /dev/null` |
| 对虚拟主机测试拿到错误证书 | 没发 SNI | 加 `-servername 域名` |
| 用 s_client 测 STARTTLS 类协议失败 | 这类协议先明文后升级 | `-starttls smtp` 等专用选项（MQTT 无此形态，8883 是纯 TLS） |
| 输出太长找不到重点 | 默认输出冗长 | `-brief`；或 `grep -E "Verify|Cipher|error"` |

---

## 九、自测题

1. TLS 1.2 握手中，服务器证书里的公钥和 ECDHE 临时公钥各自的作用是什么？为什么说"证书私钥泄露不影响历史流量"只在 ECDHE 套件下成立？
2. TLS 1.3 相比 1.2 的三个最重要变化是什么？1-RTT 是怎么实现的？
3. 客户端验证服务器证书链的完整过程包含哪几项检查？"信任锚"为什么必须预置在本地而不能从网络获取？
4. 什么场景选单向认证、什么场景选 mTLS？mTLS 相比"TLS+用户名密码"对 IoT 设备管理的三个优势？
5. 为什么给服务器签证书必须带 SAN 扩展？只写 CN 会在现代客户端上发生什么？
6. 写出用已有 `ca.key/ca.crt` 签发一张含 `DNS:api.lan` 和 `IP:192.168.1.10` 的服务器证书的完整命令序列（三条命令+一个扩展文件）。
7. OpenSSL 客户端代码中，哪三个调用分别负责"验证证书链""校验主机名""发送 SNI"？漏掉第二个会有什么安全后果？
8. `SSL_read` 返回 -1 且 `SSL_get_error` 为 `SSL_ERROR_WANT_WRITE`，说明发生了什么？事件循环应该怎么做？
9. 非阻塞 TLS 服务器偶发"对端已发数据但 epoll_wait 不返回"，最可能的原因和两种修法？
10. mosquitto 配置中 `cafile`、`certfile`、`keyfile`、`require_certificate` 各自的作用？`require_certificate true` 后客户端要补什么参数？
11. 为什么生产环境绝不能设置 `CURLOPT_SSL_VERIFYPEER=0`？攻击者具体怎么利用它？
12. 无 RTC 的板子断电重启后 TLS 全部失败，报 `certificate is not yet valid`。解释根因，并给出三层递进的解决方案。

## 十、自测题参考答案

1. 证书公钥用于**验证 ServerKeyExchange 上的签名**（证明对端持有证书私钥，完成身份认证）；ECDHE 临时公钥用于**协商会话密钥**。因为 ECDHE 下会话密钥由每次现生成、用后即弃的临时密钥对派生，与证书私钥无关，所以事后拿到证书私钥也算不出历史会话密钥（前向保密）；旧式 RSA 密钥传输中预主密钥直接用证书公钥加密，私钥泄露即可解出全部历史流量。
2. ① 1-RTT 握手；② ServerHello 之后全部加密（含证书）；③ 只保留 (EC)DHE 密钥交换和 5 个 AEAD 套件，删除 RSA 密钥传输、CBC、重协商等历史包袱。1-RTT 的实现：密钥交换算法收敛后，客户端在 ClientHello 里通过 key_share 扩展直接附上 X25519 等临时公钥，服务器首个应答即可完成密钥协商；猜错则 HelloRetryRequest 退回 2-RTT。
3. 逐级验证签名直至信任锚 + 有效期（notBefore/notAfter）+ 主机名与 SAN 匹配 + 用途扩展（serverAuth 等）+（可选）吊销状态。信任锚是整个验证递归的公理起点：如果根证书本身经由被验证的信道之外的网络获得，攻击者可以连同伪造的链一起递给你一个伪根，验证就变成"用攻击者给的尺子量攻击者给的布"，逻辑上无法成立。
4. 客户端是人/数量不可控（浏览器、App）→ 单向 + 应用层凭据；客户端是可管理的设备/服务 → mTLS。三个优势：① 私钥可存安全芯片，比密码难窃取且不过网；② 每设备唯一证书，失陷可单独吊销；③ TLS 层身份可直通 broker 的用户名/ACL（use_identity_as_username），无需在应用层再造身份体系。
5. RFC 6125 规定主机名校验以 SAN 为准，且 SAN 存在时必须忽略 CN；2017 年后 Chrome、libcurl、Go 等干脆不再回退 CN。只写 CN 的证书在现代客户端上直接报主机名不匹配（curl: `certificate subject name does not match`），即使 CN 与主机名完全一致。
6. `openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out api.key`；`openssl req -new -key api.key -subj "/CN=api.lan" -out api.csr`；扩展文件 `api.ext` 内容含 `basicConstraints=CA:FALSE`、`extendedKeyUsage=serverAuth`、`subjectAltName=DNS:api.lan,IP:192.168.1.10`；`openssl x509 -req -in api.csr -CA ca.crt -CAkey ca.key -CAcreateserial -days 825 -sha256 -extfile api.ext -out api.crt`。要点：`x509 -req` 默认丢弃 CSR 扩展，SAN 必须经 `-extfile` 传入。
7. 验证链：`SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL)`（配合 `SSL_CTX_load_verify_locations` 加载锚）；主机名校验：`SSL_set1_host(ssl, host)`；SNI：`SSL_set_tlsext_host_name(ssl, host)`。漏掉 `SSL_set1_host`，则任何一张由同一信任锚签出的合法证书（比如同 CA 下另一台服务器、公网 CA 下攻击者自己申请的证书）都能通过验证冒充目标服务器——链验证只回答"证书是真的"，不回答"证书是不是他的"。
8. 说明 `SSL_read` 内部需要先向对端发送协议消息（如 TLS 1.3 KeyUpdate 应答），但底层 fd 当前不可写。事件循环应把该连接在 epoll 中的关注事件改为 EPOLLOUT，待可写事件到来后**重试 SSL_read**（而不是去调 SSL_write）——WANT_XXX 表达的是"底层 fd 需要什么"，与刚才调用的是读还是写无关。
9. 已解密数据滞留在 OpenSSL 的用户态记录缓冲：一次底层读取回超过本次 `SSL_read` 消费量的数据后，内核 socket 缓冲已空，epoll（无论 LT/ET）都不会再报可读。修法一：每次事件里循环 `SSL_read` 直到返回 WANT_READ；修法二：事件处理末尾检查 `SSL_pending() > 0` 则继续读。
10. `cafile`：验证**客户端证书**用的信任锚；`certfile/keyfile`：broker 自己出示的服务器证书与私钥；`require_certificate true`：强制客户端出示证书（构成 mTLS），此时客户端必须补 `--cert` 与 `--key`（libmosquitto 则是 `mosquitto_tls_set` 的第 3、4 参数）。
11. VERIFYPEER=0 后 TLS 退化为"与未验明身份者加密通信"：处于路径上的攻击者（DNS 劫持、伪造 AP、透明代理）出示任意自签证书即可与设备完成握手，成为中间人——对设备侧解密后再代理到真实服务器，全程明文读取、可篡改数据，包括向 OTA 通道注入恶意固件。加密没有认证背书时不提供任何抗主动攻击能力。正确做法是修复证书/时间问题；`-k` 只能作为一次性诊断手段。
12. 根因：证书验证要求 `notBefore ≤ 当前时间 ≤ notAfter`，无 RTC 的板子断电后时钟回到 1970（epoch 0），在"1970 年"看所有现代证书都尚未生效。三层方案：① 硬件：加 RTC 芯片+电池（I2C 的 DS3231/PCF8563），启动从 `/dev/rtc0` 恢复，NTP 校准后 `hwclock -w` 回写；② 系统：启用 systemd-timesyncd，业务服务声明 `After=time-sync.target`，保证对时先于 TLS 业务；③ 兜底：fake-hwclock 思路，定期把当前时间落盘、开机恢复，保证时间单调不倒退，即使 NTP 暂不可达也不会退回 1970。

---

## 附：与已有笔记的衔接

```
06_Linux系统编程/epoll并发服务器与TCP分帧.md      04_通信协议/RS485_ModbusRTU_MQTT.md
        (TCP/非阻塞/事件循环)                          (MQTT 协议与安全"概念")
                 │                                            │
                 └──────────────┬─────────────────────────────┘
                                ▼
                     本文: TLS 原理 → 自建 PKI → OpenSSL C API
                          → 非阻塞 TLS → MQTT over TLS → libcurl
                          → 嵌入式部署(选型/轮换/时间/交叉编译) → s_client 诊断
                                │
                                ▼
              10_应用项目实战: 温度监控项目升级 8883 + mTLS 接入
```
