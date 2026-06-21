# Philatelist

一个用 C 实现的集邮收藏 Web 应用，内置 HTTP 服务，无需外置 Web 服务器即可运行。

> 版本：0.1.0（见 `configure.ac`）

## 特性

- **内置 HTTP 服务**：基于 libmicrohttpd，应用自身即是 Web 服务器，无需 Nginx/Apache。
- **双数据库后端**：SQLite 与 MariaDB 二选一，通过 libgda 5 统一访问；迁移脚本按后端分目录维护（`migrations/sqlite/`、`migrations/mariadb/`）。
- **自研模板引擎**：`src/tmpl/` 下独立的词法分析器、解析器与渲染器，支持 HTML 与 Gemini 双格式输出，模板编译期嵌入二进制。
- **Argon2id 认证**：管理员口令使用 libsodium 的 Argon2id 哈希存储。
- **会话 + 独立 CSRF**：基于服务端会话的登录态，配合独立 CSRF 令牌保护写操作。
- **收藏版本历史 / 恢复**：收藏的每次修订留档，可查看历史并恢复到任意版本。
- **分类型标签**：支持分类的标签体系，便于按属性检索。
- **EXIF 提取**：上传邮票图片时通过 MagickWand 提取并保存 EXIF 元数据。
- **密码保护的分享链接**：可生成带可选密码、可设过期时间的对外分享链接。
- **评论审核**：访客评论经审核后对外可见，支持 IP 维度限流反垃圾。
- **国际化（i18n）**：`locale/` 下以 GKeyFile 形式提供多语言文案，默认随附中文与英文。
- **MagickWand 缩略图**：上传时自动生成小尺寸（200px）与中尺寸（800px）缩略图。
- **可选 Gemini 协议**：除 HTTP 外可启用 Gemini 协议（GTLSServerConnection），同一套模板渲染 `.gmi` 输出。
- **备份 / 恢复工具**：`philatelist-backup` 命令行工具支持本地备份、恢复及异地传输（local/scp/rsync）。

## 技术栈

| 类别 | 组件 |
| --- | --- |
| 语言 / 构建 | C11、Autotools（autoconf ≥ 2.71、automake、libtool） |
| 基础库 | GLib ≥ 2.x、GIO（含 glib-networking TLS 后端） |
| HTTP | libmicrohttpd |
| 数据库 | libgda 5（SQLite provider + MySQL/MariaDB provider） |
| 密码哈希 | libsodium（Argon2id） |
| 图像处理 | ImageMagick MagickWand（缩略图、EXIF） |
| 配置 | libconfig |
| 可选协议 | Gemini（GIO TLS） |

## 快速开始（开发环境）

仓库提供 `flake.nix`，用 Nix 可一键准备好全部依赖：

```sh
nix develop        # 进入已配齐依赖与 GIO_EXTRA_MODULES 的开发 shell
autoreconf -fvi    # 生成 configure（首次或修改 configure.ac 后）
./configure
make
make check         # 运行内置测试套件
```

> `make check` 包含覆盖各模块的测试，以及可选的 MariaDB 集成测试脚本 `tests/run_mariadb_integration.sh`（需可用的 MariaDB 实例）。

## 命令行工具

构建产物为四个二进制：

| 名称 | 用途 |
| --- | --- |
| `philatelistd` | 主服务进程，加载配置后启动 HTTP（及可选 Gemini）服务。`philatelistd -c 配置文件` |
| `philatelist-admin` | 管理员管理。子命令：`create <用户名> <口令>`、`list`、`delete <用户名>`、`set-password <用户名> <新口令>` |
| `philatelist-migrate` | 数据库迁移。子命令：`up`（应用待执行迁移，默认）、`list`（列出待执行迁移），支持 `--dry-run` |
| `philatelist-backup` | 备份 / 恢复。`philatelist-backup {backup\|restore} 目录`，`-r type:target`（`local`/`scp`/`rsync`）可在备份后异地传输 |

> 上述命令默认读取 `/etc/philatelist/philatelist.ini`，均可用 `-c FILE` 指定配置文件。若 `.ini` 不存在但 `/etc/philatelist/philatelist.conf` 存在，会回退并提示 `using transitional configuration path`。

## 配置

配置文件采用 **libconfig 语法**（嵌套段 + `key = value;`），而非传统 Windows INI。完整配置项说明见 [docs/configuration.md](docs/configuration.md)，可直接参考的示例见 [examples/philatelist.ini](examples/philatelist.ini)。

默认配置路径：`/etc/philatelist/philatelist.ini`。

## 文档索引

- [部署指南](docs/deployment.md) —— 系统要求、从源码构建、配置 / 数据库 / 存储初始化、init 进程管理、备份恢复、升级、日志。
- [配置说明](docs/configuration.md) —— 全部配置段与键的语义、默认值与示例。

## 许可证

TBD（仓库当前未包含 `LICENSE` 文件）。
