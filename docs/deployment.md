# 部署指南

面向运维人员的 Philatelist 部署说明。涵盖系统要求、从源码构建、配置与数据库初始化、进程管理、备份恢复、升级与日志。

## 1. 系统要求

**目标平台**：OpenBSD、Linux、macOS。

**运行时依赖（共享库）**，安装后须能被动态链接器找到：

- GLib / GIO（`glib-2.0`、`gio-2.0`）及其 TLS 后端 `glib-networking`（启用 Gemini 时必需）
- libgda 5（`libgda-5.0`，含 SQLite provider `libgda-sqlite-5.0` 与 MySQL provider `libgda-mysql-5.0`）
- libmicrohttpd
- libsodium（Argon2id 口令哈希）
- ImageMagick MagickWand
- libconfig
- sqlite3（SQLite provider 运行时依赖）

可用的最低版本由各发行版包提供；开发环境中的确切版本见 `flake.nix`。

## 2. 从源码构建

```sh
autoreconf -fvi
./configure
make
make check          # 运行测试套件（含可选的 MariaDB 集成测试）
make install        # 默认前缀 /usr/local；可通过 ./configure --prefix=... 调整
```

构建产物（`make install` 后）：

| 二进制 | 说明 |
| --- | --- |
| `philatelistd` | 主服务进程 |
| `philatelist-admin` | 管理员管理 |
| `philatelist-migrate` | 数据库迁移 |
| `philatelist-backup` | 备份 / 恢复 |

> 迁移 SQL 默认随源码树分发，部署时需要保证 `paths.migration_dir` 指向存放 `migrations/{sqlite,mariadb}/*.sql` 的目录（见示例配置中的 `/usr/share/philatelist/migrations`）。`make install` 不会自动安装迁移目录，请按发行版惯例手工放置，或直接指向源码树的 `migrations/`。

## 3. 配置部署

1. 创建配置目录与文件：

   ```sh
   install -d -m 0755 /etc/philatelist
   install -m 0640 examples/philatelist.conf /etc/philatelist/philatelist.conf
   ```

2. 根据环境编辑 `/etc/philatelist/philatelist.conf`（libconfig 语法）。**配置文件可能含口令等敏感信息，权限应收紧**，仅服务运行用户可读：

   ```sh
   chown root:_philatelist /etc/philatelist/philatelist.conf   # 按实际运行用户/组调整
   chmod 0640 /etc/philatelist/philatelist.conf
   ```

3. 各配置段与键的完整语义、默认值见 [configuration.md](configuration.md)，可参考的示例见 `examples/philatelist.conf`。

必填项摘要（详见 `configuration.md`）：

- `server.http_listen`、`server.http_port`
- `database.backend`（`"sqlite"` 或 `"mariadb"`）及对应后端的连接参数
- `paths.migration_dir`、`paths.storage_root_dir`

## 4. 数据库初始化

### SQLite 后端

无需预先建库。`database.sqlite_path` 指向的文件不存在时由 provider 自动创建，随后由 `philatelist-migrate up` 建表：

```sh
install -d -m 0750 /var/lib/philatelist
philatelist-migrate -c /etc/philatelist/philatelist.conf up
```

### MariaDB 后端

先在数据库服务器上创建库与用户（项目自身不做这一步）：

```sql
CREATE DATABASE philatelist CHARACTER SET utf8mb4;
CREATE USER 'philatelist'@'%' IDENTIFIED BY '<口令>';
GRANT ALL PRIVILEGES ON philatelist.* TO 'philatelist'@'%';
FLUSH PRIVILEGES;
```

配置文件中填好 `database.host`、`database.port`、`database.database`、`database.user`、`database.password` 后，再执行迁移：

```sh
philatelist-migrate -c /etc/philatelist/philatelist.conf up
```

迁移版本记录在 `schema_migrations` 表中。可用 `list` 或 `--dry-run` 预览待执行迁移：

```sh
philatelist-migrate -c /etc/philatelist/philatelist.conf list
philatelist-migrate -c /etc/philatelist/philatelist.conf --dry-run
```

## 5. 媒体存储目录准备

`paths.storage_root_dir` 指向的目录存放邮票原始图片与缩略图，需要由服务运行用户可写：

```sh
install -d -m 0750 /var/lib/philatelist/storage
chown -R _philatelist:_philatelist /var/lib/philatelist/storage   # 按实际运行用户/组调整
```

## 6. 管理员初始化

首个管理员账号必须通过命令行创建，**不经 Web**：

```sh
philatelist-admin -c /etc/philatelist/philatelist.conf create <用户名> <口令>
```

> `philatelist-admin` 在执行命令前会自动应用待执行的数据库迁移，因此可在迁移完成后直接调用。

其余管理子命令：

- `list` —— 列出管理员
- `delete <用户名>` —— 删除管理员
- `set-password <用户名> <新口令>` —— 重置口令

## 7. 服务运行

主服务以守护进程方式运行，通过 `-c` 指定配置文件：

```sh
philatelistd -c /etc/philatelist/philatelist.conf
```

`philatelistd` 监听 `SIGINT` / `SIGTERM` 做优雅退出，建议由系统 init 系统托管，以便开机自启、崩溃重启。

### OpenBSD（`/etc/rc.d/philatelist`）

```sh
#!/bin/ksh
daemon="/usr/local/sbin/philatelistd"
daemon_flags="-c /etc/philatelist/philatelist.conf"
daemon_user="_philatelist"

. /etc/rc.d/rc.subr

rc_cmd "$1"
```

在 `/etc/rc.conf.local` 中启用：

```
philatelist_flags=-c /etc/philatelist/philatelist.conf
pkg_scripts="${pkg_scripts} philatelist"
```

### Linux（systemd unit `/etc/systemd/system/philatelist.service`）

```ini
[Unit]
Description=Philatelist collection web service
After=network.target
After=mariadb.service

[Service]
Type=simple
User=_philatelist
Group=_philatelist
ExecStart=/usr/local/sbin/philatelistd -c /etc/philatelist/philatelist.conf
Restart=on-failure
# 确保运行时能找到 GIO TLS 模块（启用 Gemini 时需要）
Environment=GIO_EXTRA_MODULES=/usr/lib/x86_64-linux-gnu/gio/modules

[Install]
WantedBy=multi-user.target
```

启用：

```sh
systemctl daemon-reload
systemctl enable --now philatelist
```

> macOS 上可参照系统惯例用 `launchd` 编写 plist 托管进程，此处不赘述。

## 8. 可选：前置反向代理 / TLS 终止

`philatelistd` 自身只监听 HTTP（及可选 Gemini）。如需对外提供 HTTPS，建议在前端部署 TLS 终止反向代理，将明文 HTTP 转发到 `philatelistd` 的监听端口。

**OpenBSD relayd + httpd** 示意（仅说明思路，按实际域名 / 证书 / 端口调整）：

- `relayd` 负责与上游 `philatelistd`（`127.0.0.1:8080`）的转发；
- `httpd` 或 `relayd` 负责 TLS 终止，证书置于 `/etc/ssl/`、私钥置于 `/etc/ssl/private/`；
- 反向代理把 `Host` 头透传给后端。

由于 `philatelistd` 在 `127.0.0.1` 本地监听（见示例配置），上游代理无需做来源限制即可保证不直接暴露。

## 9. 备份与恢复

`philatelist-backup` 提供本地备份与恢复。**当前实现仅支持 SQLite 后端**（MariaDB 后端会返回 `local file backup currently supports only the sqlite backend`）。

### 本地备份

把数据库文件与媒体目录复制到目标目录（数据库复制为 `database.db`，媒体复制为 `storage/` 子目录）：

```sh
philatelist-backup -c /etc/philatelist/philatelist.conf backup /backup/philatelist-$(date +%F)
```

### 异地传输（仅 backup）

`-r type:target` 在备份成功后把产物传走，`type` 取 `local` / `scp` / `rsync`，`target` 为目标路径或远程地址：

```sh
# 复制到本地另一目录
philatelist-backup -c /etc/philatelist/philatelist.conf \
  backup /var/tmp/snap -r local:/mnt/backup/philatelist

# scp 到远程主机
philatelist-backup -c /etc/philatelist/philatelist.conf \
  backup /var/tmp/snap -r scp:user@remote:/srv/backups/philatelist

# rsync 到远程主机（rsync 尾斜杠语义：复制目录内容）
philatelist-backup -c /etc/philatelist/philatelist.conf \
  backup /var/tmp/snap -r rsync:user@remote:/srv/backups/philatelist/
```

> 传输走 `scp` / `rsync` 时直接 `execvp` 调用对应程序、不经 shell；远程目标须由你自行保证 SSH 凭据可达。

### 恢复

```sh
philatelist-backup -c /etc/philatelist/philatelist.conf restore /backup/philatelist-2026-06-21
```

### 定时任务建议

用 cron 定时产生并转存备份，例如每天凌晨：

```cron
15 3 * * * _philatelist /usr/local/bin/philatelist-backup -c /etc/philatelist/philatelist.conf backup /var/backup/philatelist/$(date +\%F) -r rsync:backup@nas:/srv/philatelist/
```

建议保留若干历史快照并定期校验可恢复性。

## 10. 升级

```sh
cd /path/to/philatelist
git pull
autoreconf -fvi
./configure
make
make check
make install                       # 覆盖安装新二进制
philatelist-migrate -c /etc/philatelist/philatelist.conf up   # 应用新增迁移
systemctl restart philatelist      # 重启服务（OpenBSD：rcctl restart philatelist）
```

> `philatelistd` 启动时本身也会自动应用待执行迁移，升级后显式 `migrate up` 便于在重启前先确认迁移无误。

## 11. 日志

日志由 `logging` 配置段控制（详见 [configuration.md](configuration.md)）：

- `logging.level`：`error` / `warn` / `info` / `debug`（默认 `info`，按严重程度过滤）。
- `logging.targets`：输出目标数组，可多选 `stdout` / `file` / `syslog`（默认仅 `stdout`；显式列出后按所列目标多路输出）。
- `logging.file`：`targets` 含 `file` 时写入的文件路径（追加写入）。
- `logging.syslog_facility`：`targets` 含 `syslog` 时使用的 facility（如 `daemon`、`user`、`local0`–`local7`，默认 `daemon`）。

示例：

```
logging: {
  level = "info";
  targets = [ "stdout", "file" ];
  file = "/var/log/philatelist/app.log";
};
```

**syslog 集成**：将 `syslog` 加入 `targets` 并按需指定 facility，即可由系统日志守护进程统一收集，无需额外配置即可接入 OpenBSD `syslogd` / Linux `rsyslog` / macOS `syslog`：

```
logging: {
  level = "info";
  targets = [ "syslog" ];
  syslog_facility = "local0";
};
```
