# 内部 API / 接口文档

本文档描述 philatelist（C17 集邮收藏 Web 应用）的内部模块化架构与关键接口。

> **范围声明**：philatelist 是一个服务端单体应用，其 API 仅为**内部 API**（模块间的 C 函数边界），不对外暴露 HTTP/JSON 接口。对外的交互面是渲染好的 HTML/Gemini 页面与少量二进制资源（图片），由 `server` 层生产。本文档面向维护者，描述内部五层架构的职责划分与关键函数签名。

---

## 1. 架构概览

philatelist 采用清晰的分层架构，依赖严格**自上而下**单向流动（下层绝不反向依赖上层）。文字版依赖图：

```
                    ┌─────────────────────────────────────────────┐
                    │                    cli                      │   入口层
                    │  philatelistd / philatelist-admin /         │   （二进制入口、
                    │  philatelist-migrate / philatelist-backup    │    CLI 工具）
                    └──────────────────────┬──────────────────────┘
                                           │ 加载配置、调用下层
                                           ▼
                    ┌─────────────────────────────────────────────┐
                    │                   server                    │   表现层
                    │  http / gemini / routes / handler_public /  │   （协议、路由、
                    │  handler_admin / render / upload /          │    渲染、上传、
                    │  image_policy                               │    图像策略）
                    └──────────────────────┬──────────────────────┘
                                           │ 调用业务能力
                                           ▼
                    ┌─────────────────────────────────────────────┐
                    │                   domain                    │   业务层
                    │  auth / session / collection / stamp /      │   （业务规则、
                    │  tag / share / search / comment             │    校验、编排）
                    └──────────────────────┬──────────────────────┘
                                           │ 委托数据操作
                                           ▼
                    ┌─────────────────────────────────────────────┐
                    │                    repo                     │   数据访问层
                    │  collection_repo / stamp_repo / tag_repo /  │   （参数化 SQL、
                    │  comment_repo / share_repo / search_repo /  │    libgda 映射）
                    │  session_repo / auth_repo                   │
                    └──────────────────────┬──────────────────────┘
                                           │ 依赖基础设施
                                           ▼
                    ┌─────────────────────────────────────────────┐
                    │                    core                     │   基础设施层
                    │  config / orm / orm_pool / migrate /        │   （配置、ORM、
                    │  storage / thumbnail / exif / i18n /        │    存储、迁移、
                    │  rate_limit / backup / log / input          │    工具设施）
                    └──────────────────────┬──────────────────────┘
                                           │ 渲染时使用
                                           ▼
                    ┌─────────────────────────────────────────────┐
                    │                    tmpl                     │   模板引擎
                    │  tmpl_engine / tmpl_parser / tmpl_lexer /   │   （自研模板语言：
                    │  tmpl_ast / tmpl_renderer / tmpl_value /    │    词法/语法分析、
                    │  tmpl_resolver / tmpl_std                   │    渲染、值模型）
                    └─────────────────────────────────────────────┘
```

**依赖方向说明**：

- 箭头 `A → B` 表示"A 依赖 B"（A 调用 B 的接口、或 A 包含 B 的头文件）。
- `cli` 依赖 `server`（启动主服务）与 `core`（管理/迁移/备份工具直接用基础设施）。
- `server` 依赖 `domain`（业务能力）与 `tmpl`（渲染）。
- `domain` 依赖 `repo`（持久化）与 `core`（校验/限流等）。
- `repo` 依赖 `core`（ORM、连接池）。
- `core` 与 `tmpl` 为叶子层，不反向依赖任何上层。`tmpl` 被 `server`（经 `render`）与 `core` 无关地独立使用。
- **禁止反向依赖**：`domain` 不引用 `server` 的头文件，`repo` 不引用 `domain` 的头文件，以此类推。这保证了任一层可独立替换/测试。

---

## 2. 各层职责

| 层 | 目录 | 职责（一句话） |
|----|------|----------------|
| **cli** | `src/cli/` | 四个二进制入口：加载配置、分发子命令，把请求委派给下层 |
| **server** | `src/server/` | HTTP（libmicrohttpd）/Gemini 协议接入、路由分发、页面渲染、图片上传与图像策略（格式/尺寸） |
| **domain** | `src/domain/` | 业务逻辑：输入校验、业务规则与流程编排（auth、session、collection、stamp、tag、share、search、comment） |
| **repo** | `src/repo/` | 数据访问：将 domain 的对象操作翻译为参数化 SQL，经 libgda 在 SQLite/MariaDB 上执行 |
| **core** | `src/core/` | 基础设施：配置解析、ORM 与连接池、迁移引擎、媒体存储、缩略图、EXIF 提取、i18n、速率限制、备份、日志、终端输入 |
| **tmpl** | `src/tmpl/` | 自研模板引擎：词法/语法分析、AST、变量/块渲染、HTML/Gemtext 转义、值模型 |

---

## 3. 关键内部接口

以下列出各模块（头文件 `include/philatelist/*.h`）的**公开函数签名**，不展开实现。约定：

- 函数返回 `gboolean`，`TRUE` 表示成功，`FALSE` 表示失败并通过出参 `GError **error` 报告错误域与码。
- 出参指针（如 `gint64 *collection_id`、`PhilatelistCollection **collection`）在成功时被填充。
- 返回 `GPtrArray *` 的函数返回一个新分配的数组（元素为堆对象），由调用方负责释放（各模块提供 `*_free` 释放元素，数组本身用 `g_ptr_array_free` 释放）。
- 几乎所有业务函数首参为 `const PhilatelistConfig *config`，从中取得数据库后端、连接池、存储根目录、限流参数等运行时配置。

### 3.1 配置 —— `config.h`

```c
typedef enum {
  PHILATELIST_DB_BACKEND_SQLITE,
  PHILATELIST_DB_BACKEND_MARIADB
} PhilatelistDbBackend;

typedef enum {
  PHILATELIST_IMAGE_FORMAT_JPEG,
  PHILATELIST_IMAGE_FORMAT_PNG,
  PHILATELIST_IMAGE_FORMAT_WEBP
} PhilatelistImageFormat;

typedef struct {
  gchar *http_listen; guint http_port;
  gchar *gemini_listen; guint gemini_port; gboolean gemini_enabled;
  gchar *tls_cert_file; gchar *tls_key_file;
  PhilatelistDbBackend db_backend;
  gchar *sqlite_path;
  gchar *mariadb_host; guint mariadb_port;
  gchar *mariadb_database; gchar *mariadb_user; gchar *mariadb_password;
  guint db_pool_size;
  gchar *migration_dir; gchar *locale_dir;
  GArray *http_thumbnail_formats; GArray *gemini_thumbnail_formats;
  gchar *template_user_override_dir; GPtrArray *template_system_dirs;
  gboolean template_prefer_embedded;
  gboolean template_compiled_cache_enabled; gboolean template_render_cache_enabled;
  guint template_render_cache_entries; guint template_render_cache_ttl_sec;
  PhilatelistLimits limits;
  gchar *log_level; gboolean log_to_stdout; gboolean log_to_file;
  gboolean log_to_syslog; gchar *log_file; gchar *log_syslog_facility;
} PhilatelistConfig;

GQuark   philatelist_config_error_quark(void);
gboolean philatelist_config_load_file(const gchar *path,
                                      PhilatelistConfig **config,
                                      GError **error);
void     philatelist_config_free(PhilatelistConfig *config);
```

> 配置项的完整语义、键名与默认值见 `docs/configuration.md`，此处不重复。`PhilatelistLimits`（请求体/上传/表单/评论限流阈值）定义于 `limits.h`。

### 3.2 集邮收藏（collection）—— `collection.h`

```c
typedef struct {
  gint64 id; gchar *slug; gchar *title; gchar *description; gboolean is_public;
} PhilatelistCollection;

typedef struct {
  gint64 id; gint64 collection_id; gchar *slug; gchar *title;
  gchar *description; gboolean is_public; gchar *revision_action; gchar *recorded_at;
} PhilatelistCollectionRevision;

void      philatelist_collection_free(PhilatelistCollection *collection);
void      philatelist_collection_revision_free(PhilatelistCollectionRevision *revision);

gboolean  philatelist_collection_create(const PhilatelistConfig *config,
                                        const gchar *slug, const gchar *title,
                                        const gchar *description, gboolean is_public,
                                        gint64 *collection_id, GError **error);
gboolean  philatelist_collection_update(const PhilatelistConfig *config,
                                        const gchar *current_slug, const gchar *new_slug,
                                        const gchar *title, const gchar *description,
                                        gboolean is_public, gboolean *updated, GError **error);
gboolean  philatelist_collection_delete(const PhilatelistConfig *config,
                                        const gchar *slug, gboolean *deleted, GError **error);

GPtrArray *philatelist_collection_revision_list(const PhilatelistConfig *config,
                                               const gchar *slug, GError **error);
gboolean  philatelist_collection_restore_revision(const PhilatelistConfig *config,
                                                  gint64 revision_id,
                                                  gboolean *restored, GError **error);

GPtrArray *philatelist_collection_list_public(const PhilatelistConfig *config, GError **error);
GPtrArray *philatelist_collection_list_all(const PhilatelistConfig *config, GError **error);

gboolean  philatelist_collection_get_public_by_slug(const PhilatelistConfig *config,
                                                    const gchar *slug,
                                                    PhilatelistCollection **collection, GError **error);
gboolean  philatelist_collection_get_by_slug(const PhilatelistConfig *config,
                                             const gchar *slug,
                                             PhilatelistCollection **collection, GError **error);
gboolean  philatelist_collection_get_by_id(const PhilatelistConfig *config,
                                           gint64 collection_id,
                                           PhilatelistCollection **collection, GError **error);
```

错误域 `PHILATELIST_COLLECTION_ERROR`：`INVALID_SLUG` / `INVALID_TITLE` / `INVALID_DESCRIPTION` / `ALREADY_EXISTS` / `NOT_FOUND`。

### 3.3 邮票（stamp）—— `stamp.h`

```c
typedef struct {
  gint64 id; gint64 collection_id;
  gchar *title; gchar *description; gchar *image_path;
  gchar *exif_taken_at; gchar *exif_camera_make; gchar *exif_camera_model;
  gchar *exif_gps_latitude;   /* 默认不对公众展示，仅管理员可见 */
  gchar *exif_gps_longitude;  /* 默认不对公众展示，仅管理员可见 */
} PhilatelistStamp;

void      philatelist_stamp_free(PhilatelistStamp *stamp);

gboolean  philatelist_stamp_create(const PhilatelistConfig *config,
                                   gint64 collection_id, const gchar *title,
                                   const gchar *description, const gchar *image_path,
                                   gint64 *stamp_id, GError **error);

/* 写入/覆盖某邮票的 EXIF 元数据（上传时自动提取，或管理员手动编辑后调用）。 */
gboolean  philatelist_stamp_set_exif(const PhilatelistConfig *config,
                                     gint64 stamp_id, const PhilatelistExif *exif,
                                     GError **error);

GPtrArray *philatelist_stamp_list_for_collection(const PhilatelistConfig *config,
                                                 gint64 collection_id, GError **error);

gboolean  philatelist_stamp_get_by_id(const PhilatelistConfig *config,
                                      gint64 stamp_id, PhilatelistStamp **stamp, GError **error);
gboolean  philatelist_stamp_get_public_by_id(const PhilatelistConfig *config,
                                             gint64 stamp_id, PhilatelistStamp **stamp, GError **error);

/* 判定某图片路径对应的邮票是否对外可见（用于图片资源的访问控制）。 */
gboolean  philatelist_stamp_image_visibility(const PhilatelistConfig *config,
                                             const gchar *image_path,
                                             gboolean *found, gboolean *is_public,
                                             gint64 *collection_id, GError **error);
```

错误域 `PHILATELIST_STAMP_ERROR`：`INVALID_TITLE` / `INVALID_DESCRIPTION` / `INVALID_IMAGE_PATH` / `COLLECTION_NOT_FOUND` / `NOT_FOUND`。`PhilatelistExif` 见 `exif.h`（§3.11）。

### 3.4 标签（tag）—— `tag.h`

```c
typedef struct { gint64 id; gchar *category; gchar *value; } PhilatelistTag;

void      philatelist_tag_free(PhilatelistTag *tag);

gboolean  philatelist_tag_attach_to_stamp(const PhilatelistConfig *config,
                                          gint64 stamp_id, const gchar *category,
                                          const gchar *value, gint64 *tag_id, GError **error);
GPtrArray *philatelist_tag_list_for_stamp(const PhilatelistConfig *config,
                                          gint64 stamp_id, GError **error);
GPtrArray *philatelist_tag_list_all(const PhilatelistConfig *config, GError **error);
gboolean  philatelist_tag_find(const PhilatelistConfig *config,
                               const gchar *category, const gchar *value,
                               PhilatelistTag **tag, GError **error);
GPtrArray *philatelist_tag_list_public_stamps(const PhilatelistConfig *config,
                                              const gchar *category, const gchar *value,
                                              GError **error);
```

错误域 `PHILATELIST_TAG_ERROR`：`INVALID_CATEGORY` / `INVALID_VALUE` / `STAMP_NOT_FOUND`。

### 3.5 搜索（search）—— `search.h`

```c
typedef struct {
  gchar *query;
  GPtrArray *collections;  /* PhilatelistCollection * */
  GPtrArray *stamps;       /* PhilatelistStamp * */
} PhilatelistSearchResults;

void      philatelist_search_results_free(PhilatelistSearchResults *results);

/* 仅在公开邮集/邮票范围内搜索（私有内容不出现在结果中）。 */
gboolean  philatelist_search_public(const PhilatelistConfig *config,
                                    const gchar *query,
                                    PhilatelistSearchResults **results, GError **error);
```

错误域 `PHILATELIST_SEARCH_ERROR`：`INVALID_QUERY`。

### 3.6 分享（share）—— `share.h`

```c
/* 为邮集创建一个带密码保护、可设过期的分享链接。expires_at 为 NULL 表示永不过期。 */
gboolean  philatelist_share_create_collection_link(const PhilatelistConfig *config,
                                                    gint64 collection_id,
                                                    const gchar *password,
                                                    const gchar *expires_at,
                                                    gchar **share_token, GError **error);

/* 依据 token 查询对应邮集 id（不校验密码，仅解析）。 */
gboolean  philatelist_share_lookup_collection_id(const PhilatelistConfig *config,
                                                 const gchar *share_token,
                                                 gint64 *collection_id, GError **error);

/* 校验 token + 密码，返回是否通过及对应邮集 id。 */
gboolean  philatelist_share_authenticate_collection_link(const PhilatelistConfig *config,
                                                         const gchar *share_token,
                                                         const gchar *password,
                                                         gboolean *authenticated,
                                                         gint64 *collection_id, GError **error);
```

错误域 `PHILATELIST_SHARE_ERROR`：`INVALID_PASSWORD` / `INVALID_TOKEN` / `COLLECTION_NOT_FOUND` / `HASH_FAILED`。

### 3.7 评论（comment）—— `comment.h`

```c
typedef struct {
  gint64 id; gint64 stamp_id;
  gchar *author_name; gchar *author_email; gchar *body;
  gchar *status; gchar *created_at;
} PhilatelistComment;

void      philatelist_comment_free(PhilatelistComment *comment);

/* 以 'pending' 状态创建评论（预审核）。author_email 不公开展示。 */
gboolean  philatelist_comment_create(const PhilatelistConfig *config,
                                     gint64 stamp_id, const gchar *author_name,
                                     const gchar *author_email, const gchar *body,
                                     const gchar *author_ip,
                                     gint64 *comment_id, GError **error);

/* 某邮票已通过审核的评论（公开页面展示，旧→新）。 */
GPtrArray *philatelist_comment_list_approved(const PhilatelistConfig *config,
                                             gint64 stamp_id, GError **error);

/* 待审核评论队列（全邮集，新→旧，供管理员审核）。 */
GPtrArray *philatelist_comment_list_for_moderation(const PhilatelistConfig *config, GError **error);

/* 审核：将评论状态置为 approved / spam / deleted / pending。updated 报告是否有匹配行。 */
gboolean  philatelist_comment_set_status(const PhilatelistConfig *config,
                                         gint64 comment_id, const gchar *status,
                                         gboolean *updated, GError **error);
```

错误域 `PHILATELIST_COMMENT_ERROR`：`INVALID_AUTHOR` / `INVALID_BODY` / `STAMP_NOT_FOUND` / `INVALID_STATUS`。

### 3.8 会话（session）—— `session.h`

```c
/* 管理员登录成功后创建服务端会话，返回会话 token。 */
gboolean  philatelist_session_create_for_admin(const PhilatelistConfig *config,
                                               const gchar *username,
                                               gchar **session_token, GError **error);

/* 校验会话 token：有效且未过期时返回 username。 */
gboolean  philatelist_session_validate(const PhilatelistConfig *config,
                                       const gchar *session_token,
                                       gchar **username, GError **error);

/* 从 Cookie 头值中拆分出 session_token 与 csrf_token。 */
gboolean  philatelist_session_split_cookie_value(const gchar *cookie_value,
                                                 gchar **session_token,
                                                 gchar **csrf_token, GError **error);

/* 注销（吊销）一个会话 token。 */
gboolean  philatelist_session_revoke(const PhilatelistConfig *config,
                                     const gchar *session_token, GError **error);
```

错误域 `PHILATELIST_SESSION_ERROR`：`INVALID_TOKEN` / `DB_FAILED`。

### 3.9 认证（auth）—— `auth.h`

```c
/* 用 Argon2id（libsodium）哈希密码。 */
gboolean  philatelist_auth_hash_password(const gchar *password,
                                         gchar **password_hash, GError **error);
/* 校验明文密码是否匹配已有的 Argon2id 哈希。 */
gboolean  philatelist_auth_verify_password(const gchar *password,
                                           const gchar *password_hash);

gboolean  philatelist_auth_create_admin(const PhilatelistConfig *config,
                                        const gchar *username, const gchar *password,
                                        GError **error);
GPtrArray *philatelist_auth_list_admin_usernames(const PhilatelistConfig *config, GError **error);
gboolean  philatelist_auth_set_admin_password(const PhilatelistConfig *config,
                                              const gchar *username, const gchar *password,
                                              gboolean *updated, GError **error);
gboolean  philatelist_auth_delete_admin(const PhilatelistConfig *config,
                                        const gchar *username,
                                        gboolean *deleted, GError **error);
gboolean  philatelist_auth_authenticate_admin(const PhilatelistConfig *config,
                                              const gchar *username, const gchar *password,
                                              gboolean *authenticated, GError **error);
```

错误域 `PHILATELIST_AUTH_ERROR`：`INVALID_USERNAME` / `INVALID_PASSWORD` / `HASH_FAILED` / `ALREADY_EXISTS`。`create_admin` / `set_admin_password` / `delete_admin` / `list_admin_usernames` 即 `philatelist-admin` 工具背后的能力。

### 3.10 媒体存储（storage）—— `storage.h`

```c
/* 经当前存储后端持久化图片字节，返回相对存储路径。 */
gboolean  philatelist_storage_store_image(const PhilatelistConfig *config,
                                          const gchar *original_filename,
                                          const guint8 *data, gsize data_len,
                                          gchar **relative_path, GError **error);

/* 将相对存储路径解析为后端特定的绝对路径。 */
gchar    *philatelist_storage_absolute_path(const PhilatelistConfig *config,
                                            const gchar *relative_path);

/* 读取图片字节（与 store_image 互逆）。 */
gboolean  philatelist_storage_read_image(const PhilatelistConfig *config,
                                         const gchar *relative_path,
                                         guint8 **data, gsize *data_len, GError **error);

/* 当前激活的后端名（用于诊断/展示）。 */
const gchar *philatelist_storage_backend_name(const PhilatelistConfig *config);
```

错误域 `PHILATELIST_STORAGE_ERROR`：`INVALID_FILENAME` / `UNSUPPORTED_FORMAT` / `WRITE_FAILED` / `CONFIG`。

### 3.11 EXIF 提取（exif）—— `exif.h`

```c
typedef struct {
  gchar *taken_at;       /* exif:DateTimeOriginal */
  gchar *camera_make;    /* exif:Make */
  gchar *camera_model;   /* exif:Model */
  gchar *gps_latitude;   /* exif:GPSLatitude  —— 默认不对公众展示 */
  gchar *gps_longitude;  /* exif:GPSLongitude —— 默认不对公众展示 */
} PhilatelistExif;

gboolean philatelist_exif_extract(const guint8 *data, gsize length,
                                  PhilatelistExif **out, GError **error);
void     philatelist_exif_free(PhilatelistExif *exif);
```

错误域 `PHILATELIST_EXIF_ERROR`：`DECODE`（图像无法解码）。缺失字段为 `NULL`；成功时 `*out` 始终为非空结构（即便全字段缺失）。由 `stamp_set_exif` 在上传流程中调用。

### 3.12 备份/恢复（backup）—— `backup.h`

```c
/* 在 dest_dir 下生成自包含备份：SQLite 库副本（database.db）+ 媒体树副本（storage/）。 */
gboolean  philatelist_backup_create(const PhilatelistConfig *config,
                                    const gchar *dest_dir, GError **error);
/* 从 backup_dir 恢复：库文件覆盖回 sqlite_path，媒体树覆盖回存储根目录。 */
gboolean  philatelist_backup_restore(const PhilatelistConfig *config,
                                     const gchar *backup_dir, GError **error);

/* 将已完成的备份目录复制到远程/二级位置（异地留存）。
 * remote_spec 形如 "<transport>:<target>"，transport ∈ {local, scp, rsync}。
 * 外部传输经 argv 数组 g_spawn（不经 shell），防止 target 被当作命令执行。 */
gboolean  philatelist_backup_transport(const gchar *local_backup_dir,
                                       const gchar *remote_spec, GError **error);
```

错误域 `PHILATELIST_BACKUP_ERROR`：`UNSUPPORTED`（未知 transport 等）/ `IO`。即 `philatelist-backup` 工具背后的能力。

> **补充**：以下公共接口虽不在本次清单内，但属于各层的关键入口，列此备查——
> - **server 层**：`http_server.h`（`philatelist_http_server_start/stop`、`philatelist_http_dispatch_request`、`PhilatelistHttpRequest/Response` 结构）、`routes.h`（`route_is_public_http_path` / `route_is_admin_http_path` / `route_requires_admin_session_for_post`）、`render.h`（一组 `philatelist_render_*` 页面渲染函数）、`gemini_server.h`（Gemini 协议接入）、`image_policy.h`（图片格式/尺寸策略）。
> - **core 层**：`migrate.h`（迁移引擎：`philatelist_migrate_discover` / `philatelist_migrate_apply_pending`、`PhilatelistMigration` / `PhilatelistMigrationPlan`）、`i18n.h`（见 §4.3）、`rate_limit.h`、`thumbnail.h`、`orm.h` / `orm_pool.h`（libgda 连接池）、`log.h`、`input.h`。
> - **tmpl 层**：`template.h`（模板引擎对外门面：`PhilatelistTemplateEngine`、`PhilatelistTemplateValue`、`PhilatelistTemplateConfig`、`philatelist_template_engine_new/render`）。

---

## 4. 扩展点

philatelist 在三个方向上预留了清晰的扩展点，新增实现无需改动既有调用方。

### 4.1 存储后端 vtable（`core/storage`）

媒体存储通过后端 vtable 抽象，公开 API（§3.10）只是对当前选中后端的薄委托，从不直接触碰文件系统。vtable 定义于 `src/core/storage.c`：

```c
typedef struct {
  const char *name;
  gboolean (*store)(const PhilatelistConfig *config, const gchar *original_filename,
                    const guint8 *data, gsize data_len, gchar **relative_path, GError **error);
  gboolean (*read)(const PhilatelistConfig *config, const gchar *relative_path,
                   guint8 **data, gsize *data_len, GError **error);
  gchar   *(*absolute_path)(const PhilatelistConfig *config, const gchar *relative_path);
} PhilatelistStorageBackend;
```

- **现状**：仅一个实现 `local_backend`（`name = "local"`），将 blob 存于 `config->storage_root_dir`。`storage_backend_for(config)` 当前无条件返回它。
- **扩展方式**：新增一个对象存储后端（如 S3），实现上述三个函数指针，构造一个 `static const PhilatelistStorageBackend s3_backend = { "s3", ... }`，并在 `storage_backend_for()` 中按配置项选中即可。**所有公开委托函数无需改动**，调用方零感知。

### 4.2 模板主题（`tmpl` + `render`）

页面外观通过模板 + 主题目录机制定制，无需改 C 代码：

- **模板解析顺序**由 `PhilatelistTemplateConfig`（`template.h`）控制：
  - `user_override_dir` —— 用户覆盖目录（优先级最高，运维/部署方放自定义主题于此）。
  - `system_dirs` —— 系统内置模板目录（`GPtrArray`，按序回退）。
  - `prefer_embedded` —— 是否优先使用编译期内置模板。
  - `compiled_cache_enabled` / `render_cache_enabled` / `render_cache_entries` / `render_cache_ttl_sec` —— 编译缓存与渲染缓存（按 `cache_key` + TTL 缓存渲染结果）。
- **主题机制**：部署方在 `template_user_override_dir` 下放置同名模板文件即可覆盖系统模板，形成新"主题"。`render.h` 的渲染函数通过模板引擎按上述顺序解析，命中覆盖文件即用之，否则回退到内置/系统模板。
- **块扩展**：`tmpl_engine.h` 提供 `tmpl_engine_register_block(engine, provider)`，允许注册自定义模板块（`TmplBlockProvider`），扩展模板语言的指令集。
- **转义策略**：渲染时按输出协议选择 `PHILATELIST_TEMPLATE_ESCAPE_HTML` / `PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT` / `PHILATELIST_TEMPLATE_ESCAPE_NONE`，同一模板可安全产出 HTML 与 Gemini 两种输出。

### 4.3 i18n locale 目录（`core/i18n`）

UI 字符串外置于 locale 目录，新增语言只需添加文件：

```c
PhilatelistI18n *philatelist_i18n_new(const gchar *locale_dir,
                                      const gchar *default_locale, GError **error);
const gchar     *philatelist_i18n_translate(PhilatelistI18n *i18n,
                                            const gchar *locale, const gchar *key);
gchar           *philatelist_i18n_negotiate_locale(PhilatelistI18n *i18n,
                                                    const gchar *accept_language);
```

- **目录格式**：`locale_dir` 下每个 `<locale>.ini` 是一个 GKeyFile，`[messages]` 组内为 `key = 翻译` 映射（如 `locale/zh.ini`、`locale/en.ini`）。
- **回退**：`translate(locale, key)` 在指定 locale 缺失键时回退到 `default_locale`，仍缺失则原样返回 `key`。
- **协商**：`negotiate_locale(accept_language)` 依据 HTTP `Accept-Language` 头，按列出顺序取首个可用语言（仅比较主语言子标签，大小写不敏感），无匹配返回 `default_locale`。
- **为何不用 GNU gettext**：libmicrohttpd 多线程下需按请求/会话切换 locale，而 gettext 的全局 `setlocale` 不适合 per-request 翻译，故采用应用层目录方案。
- **扩展方式**：新增语言只需在 `locale_dir` 添加 `<新locale>.ini`，无需改代码或重启模板引擎。`render` 层通过 `philatelist_render_set_i18n()` / `philatelist_render_set_request_locale()` / `philatelist_render_apply_request_locale()` 把 i18n 注入渲染流程并按线程切换 locale。
