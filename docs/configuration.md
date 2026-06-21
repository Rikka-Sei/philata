# Configuration

Philatelist 默认从 `/etc/philatelist/philatelist.ini` 读取配置。

**文件格式**：[libconfig](https://www.hyperrealm.com/libconfig/) 语法（嵌套段 `section: { key = value; };`、字符串带引号、语句以分号结尾）。`.ini` 后缀仅为项目历史命名约定，并非传统 Windows INI（`[section]` + `key=value`）语法。解析基于 libconfig 的 `config_t` API。

兼容行为：如 `.ini` 文件不存在但 `/etc/philatelist/philatelist.conf` 存在，程序会使用旧路径并输出
`using transitional configuration path` 提示，便于逐步迁移。

示例配置文件见 [examples/philatelist.ini](examples/philatelist.ini)。

## HTTP 配置（必填）

- `server.http_listen`：HTTP 监听地址，例如 `127.0.0.1` 或 `::1`
- `server.http_port`：HTTP 监听端口（1-65535）
- `server.cookie_secure`：是否在 Set-Cookie 上附加 `Secure` 标志（布尔，默认 `false`）。HTTPS / TLS 终止部署应设为 `true`（§6 会话安全）。

## Gemini 配置（可选）

`server.gemini_listen`、`server.gemini_port`、`server.tls_cert_file`、`server.tls_key_file`
四项必须成组出现。

- 加载配置时，如果四项都存在则会置位 `gemini_enabled = true`；
  缺一项则会返回 `missing required config key` 错误，配置加载失败。
- 所有四项都缺失时，`gemini_enabled = false`，服务启动时会跳过 Gemini 启动；
  这时 HTTP 会继续启动且不会因 Gemini 配置未启用而失败。

## 数据库配置（必填）

- `database.backend`：数据库后端，`"sqlite"` 或 `"mariadb"`

SQLite 后端还需：

- `database.sqlite_path`：SQLite 数据库文件路径

MariaDB 后端还需（缺一即报 `missing required config key`）：

- `database.host`：主机地址
- `database.port`：端口（1-65535）
- `database.database`：数据库名
- `database.user`：用户名
- `database.password`：密码
- `database.pool_size`：ORM 连接池大小（正整数，默认 `10`）

## 运行时路径（必填）

- `paths.migration_dir`
- `paths.storage_root_dir`

## 限流/大小限制（可选）

- `limits.request_body_bytes`
- `limits.upload_file_bytes`
- `limits.form_field_bytes`
- `limits.multipart_file_count`
- `limits.comment_rate_capacity`：评论提交限流，每 IP 在窗口内允许的次数（默认 `5`）
- `limits.comment_rate_window_sec`：评论限流时间窗口秒数（默认 `60`）
- `limits.login_rate_capacity`：登录尝试限流，每 IP 窗口内允许次数（默认 `10`；`0` 禁用）
- `limits.login_rate_window_sec`：登录限流时间窗口秒数（默认 `60`）
- `limits.share_rate_capacity`：分享链接密码限流，每 token 窗口内允许次数（默认 `10`；`0` 禁用）
- `limits.share_rate_window_sec`：分享限流时间窗口秒数（默认 `60`）
- `limits.search_page_size`：搜索结果每页条数（默认 `24`，§4.6/§7）

未设置时使用默认值（见 `philatelist/limits.h`）。

## 日志配置（可选）

- `logging.level`：日志级别，`"error"`、`"warn"`、`"info"`、`"debug"` 之一（默认 `"info"`；非法值会导致配置加载失败）
- `logging.targets`：输出目标数组，可多选 `"stdout"`、`"file"`、`"syslog"`（默认仅 `"stdout"`；显式指定后按所列目标输出，可同时多路）
- `logging.file`：日志文件路径（`targets` 含 `"file"` 时使用，追加写入）
- `logging.syslog_facility`：syslog facility，如 `"daemon"`、`"user"`、`"local0"`–`"local7"`（`targets` 含 `"syslog"` 时使用，默认 `"daemon"`）

未配置 `logging` 段时，默认以 `info` 级别输出到 stdout。日志级别按严重程度过滤：设为 `"warn"` 时 `info`/`debug` 不输出。

示例：

```
logging: {
  level = "info";
  targets = [ "stdout", "file" ];
  file = "/var/log/philatelist/app.log";
};
```

## 备份配置（可选）

- `backup.enabled`：是否在管理界面启用备份功能（§9.1），bool，默认 `false`。

开启后，管理界面 `/admin/backup` 暴露备份入口（受管理员认证 + CSRF 保护），可在
`storage_root_dir` 的同级 `backups` 目录下生成数据库与媒体文件的完整备份。该开关
仅控制 Web 管理入口；CLI `philatelist-backup` 命令不受此开关影响。

示例：

```
backup: {
  enabled = true;
};
```

备份异地传输支持的 transport（`philatelist-backup --remote type:target`）：`local`、
`scp`、`rsync`、`sftp`。其中 `sftp` 通过临时 batch 文件（`put -r`）经 `g_spawn`
执行，不经 shell（防注入）。
