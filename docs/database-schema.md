# 数据库 Schema 文档

本文档描述 philatelist（C17 集邮收藏 Web 应用）的数据库结构。所有 schema 均通过迁移脚本版本化管理，事实来源为 `migrations/` 目录下的 SQL 文件。

## 1. 介绍

### 1.1 双后端

philatelist 同时支持两种数据库后端，由配置项 `db_backend` 选择（详见 `docs/configuration.md`）：

- **SQLite** —— 单文件嵌入式数据库，默认后端，适合个人/小型部署。数据库文件路径由 `sqlite_path` 指定。
- **MariaDB** —— 网络服务型数据库，适合多实例或高并发部署。连接参数由 `mariadb_host`、`mariadb_port`、`mariadb_database`、`mariadb_user`、`mariadb_password` 指定。

两种后端的逻辑 schema 完全一致（表名、字段语义、索引、约束一一对应），仅在具体 SQL 类型与语法上存在差异（见 [§4 SQLite 与 MariaDB 差异](#4-sqlite-与-mariadb-差异)）。数据访问层（`repo/`）通过 libgda 5 统一使用参数化 SQL，对上层屏蔽后端差异。

### 1.2 迁移版本化机制

数据库结构演进通过**版本化迁移脚本**管理，核心要素：

- **目录布局**：迁移脚本按后端分目录存放：
  - `migrations/sqlite/` —— SQLite 专用脚本
  - `migrations/mariadb/` —— MariaDB 专用脚本
  - 两目录内的脚本**一一对应**（同名、同版本号、同语义），仅在 DDL 语法上适配各自后端。
- **文件命名**：`NNN_<描述>.sql`，三位数字版本号（如 `001`、`008`），按数字升序应用。
- **版本记录表**：每应用一个迁移，即在数据库的 `schema_migrations` 表中写入一行，记录版本号、脚本名与应用时间戳。
- **发现与应用**：
  - 迁移工具 `philatelist-migrate`（子命令 `up` / `list`）负责发现并应用待执行迁移。
  - 内部 API `philatelist_migrate_discover()` 扫描 `migration_dir` 目录下对应后端的脚本，与 `schema_migrations` 表中已记录的版本比对，生成待应用迁移计划（`PhilatelistMigrationPlan`）。
  - `philatelist_migrate_apply_pending()` 逐个执行待应用脚本并登记版本。
  - 主服务 `philatelistd` 启动时也会自动应用待执行的迁移（fail-fast：迁移失败则服务拒绝启动）。

截至当前版本，迁移脚本为 `001` ~ `008`，共 8 个，见下表。

| 版本 | 脚本名 | 内容 |
|------|--------|------|
| 001 | `001_initial.sql` | 初始 schema：`schema_migrations`、`admin_users`、`collections`、`stamps`、`tags`、`stamp_tags` |
| 002 | `002_indexes.sql` | 三个基础查询索引 |
| 003 | `003_admin_sessions.sql` | `admin_sessions` 表 + 索引 |
| 004 | `004_collection_revisions.sql` | `collection_revisions` 表 + 索引 |
| 005 | `005_collection_share_links.sql` | `collection_share_links` 表 + 索引 |
| 006 | `006_share_link_expiry.sql` | `collection_share_links` 增加 `expires_at` 列 |
| 007 | `007_comments.sql` | `comments` 表 + 索引 |
| 008 | `008_stamp_exif.sql` | `stamps` 增加 5 个 EXIF 元数据列 |

---

## 2. 逐表说明

下文以 **SQLite** 类型为准描述各表（MariaDB 对应类型见 [§4](#4-sqlite-与-mariadb-差异)）。约定：

- `INTEGER PRIMARY KEY AUTOINCREMENT` 为自增主键。
- `TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP` 为带默认值的时间戳列，存储应用写入时刻的 UTC 时间字符串。
- 外键 `REFERENCES` 在 SQLite 与 MariaDB 均声明，但 SQLite 默认不强制外键约束（依赖 `PRAGMA foreign_keys=ON`），MariaDB 由存储引擎强制。

### 2.1 `schema_migrations` —— 迁移版本记录

**用途**：记录已应用到本数据库的迁移版本，是迁移机制的核心。每次成功执行一个迁移脚本即追加一行。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `version` | `INTEGER` | `PRIMARY KEY` | 迁移版本号，与脚本文件名前缀一致（如 `8`） |
| `name` | `TEXT` | `NOT NULL` | 迁移脚本名（如 `008_stamp_exif`） |
| `applied_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 应用时刻时间戳 |

**索引**：无（主键即查询键）。

### 2.2 `admin_users` —— 管理员账户

**用途**：存储可登录管理后台的管理员账户。密码以 Argon2id 哈希存储（libsodium），永不存明文。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `username` | `TEXT` | `NOT NULL UNIQUE` | 登录用户名，唯一 |
| `password_hash` | `TEXT` | `NOT NULL` | Argon2id 密码哈希串 |
| `created_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 创建时间 |

**索引**：无（`username` 的 UNIQUE 约束自带唯一索引）。

### 2.3 `collections` —— 邮集（收藏集）

**用途**：一个邮集是若干邮票的容器，有公开/私密切换、slug 路由、描述等元数据。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `slug` | `TEXT` | `NOT NULL UNIQUE` | URL 友好标识，用于公开/管理路由 |
| `title` | `TEXT` | `NOT NULL` | 标题 |
| `description` | `TEXT` | `NOT NULL DEFAULT ''` | 描述，默认空串 |
| `is_public` | `INTEGER` | `NOT NULL DEFAULT 0` | 是否公开（0=私有，1=公开） |
| `created_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 创建时间 |

**索引**（来自 `002_indexes.sql`）：
- `idx_collections_public` on (`is_public`) —— 加速"列出所有公开邮集"。

### 2.4 `stamps` —— 邮票

**用途**：一张邮票属于一个邮集，含标题、描述、图片路径，以及上传时自动提取的 EXIF 元数据（008 引入）。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `collection_id` | `INTEGER` | `NOT NULL`，`FK → collections(id)` | 所属邮集 |
| `title` | `TEXT` | `NOT NULL` | 标题 |
| `description` | `TEXT` | `NOT NULL DEFAULT ''` | 描述 |
| `image_path` | `TEXT` | `NOT NULL DEFAULT ''` | 图片相对存储路径 |
| `created_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 创建时间 |
| `exif_taken_at` | `TEXT` | 可空（008 新增） | 拍摄时间（`DateTimeOriginal`），仅管理员可见 |
| `exif_camera_make` | `TEXT` | 可空（008 新增） | 相机厂商（`Make`），仅管理员可见 |
| `exif_camera_model` | `TEXT` | 可空（008 新增） | 相机型号（`Model`），仅管理员可见 |
| `exif_gps_latitude` | `TEXT` | 可空（008 新增） | GPS 纬度，**默认不对公众展示**，仅管理员可见 |
| `exif_gps_longitude` | `TEXT` | 可空（008 新增） | GPS 经度，**默认不对公众展示**，仅管理员可见 |

> EXIF 列由 `008_stamp_exif.sql` 通过 `ALTER TABLE stamps ADD COLUMN ...` 逐列追加（SQLite 每条 `ALTER` 仅能新增一列）。所有 EXIF 列均可空（无图像或无对应 EXIF 字段时为 NULL）。GPS 字段出于隐私默认不对公众展示，仅管理后台可见。

**索引**（来自 `002_indexes.sql`）：
- `idx_stamps_collection_id` on (`collection_id`) —— 加速"某邮集下的邮票列表"。

### 2.5 `tags` —— 标签

**用途**：标签由 `(category, value)` 二元组唯一标识，可被多张邮票复用。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `category` | `TEXT` | `NOT NULL`，`UNIQUE(category, value)` | 标签分类（如"国家"） |
| `value` | `TEXT` | `NOT NULL`，`UNIQUE(category, value)` | 标签值（如"中国"） |

**索引**（来自 `002_indexes.sql`）：
- `idx_tags_category_value` on (`category`, `value`) —— 加速按分类+值查找。

### 2.6 `stamp_tags` —— 邮票-标签关联（多对多）

**用途**：邮票与标签的多对多关联表。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `stamp_id` | `INTEGER` | `NOT NULL`，复合主键之一，`FK → stamps(id)` | 邮票 |
| `tag_id` | `INTEGER` | `NOT NULL`，复合主键之一，`FK → tags(id)` | 标签 |

**主键**：`PRIMARY KEY (stamp_id, tag_id)` —— 同一邮票不会重复挂同一标签。

**索引**：无（复合主键自带索引）。

### 2.7 `admin_sessions` —— 管理员会话

**用途**：管理员登录后的服务端会话 token 记录（来自 `003_admin_sessions.sql`）。token 为高熵随机串，存于 HttpOnly Cookie。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `admin_user_id` | `INTEGER` | `NOT NULL`，`FK → admin_users(id)` | 所属管理员 |
| `session_token` | `TEXT` | `NOT NULL UNIQUE` | 会话令牌 |
| `expires_at` | `TEXT` | `NOT NULL` | 过期时间 |
| `created_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 创建时间 |

**索引**（来自 `003_admin_sessions.sql`）：
- `idx_admin_sessions_token` on (`session_token`) —— 加速按 token 校验会话。

### 2.8 `collection_revisions` —— 邮集修订历史

**用途**：记录邮集每次变更（创建/更新/删除）的快照，支持历史回溯与恢复（来自 `004_collection_revisions.sql`）。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `collection_id` | `INTEGER` | `NOT NULL` | 被修订的邮集 |
| `slug` | `TEXT` | `NOT NULL` | 修订时的 slug 快照 |
| `title` | `TEXT` | `NOT NULL` | 修订时的标题快照 |
| `description` | `TEXT` | `NOT NULL DEFAULT ''` | 修订时的描述快照 |
| `is_public` | `INTEGER` | `NOT NULL DEFAULT 0` | 修订时的公开状态快照 |
| `revision_action` | `TEXT` | `NOT NULL` | 修订动作（如 `create`/`update`/`delete`） |
| `recorded_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 记录时刻 |

> 注意：本表无外键约束到 `collections`（因邮集可能被删除，修订历史仍需保留）。

**索引**（来自 `004_collection_revisions.sql`）：
- `idx_collection_revisions_collection_id` on (`collection_id`, `id DESC`) —— 按邮集倒序取历史。
- `idx_collection_revisions_slug` on (`slug`, `id DESC`) —— 按 slug 倒序取历史。

### 2.9 `collection_share_links` —— 邮集分享链接

**用途**：为私有邮集生成带密码保护、可设过期的对外分享链接（来自 `005`，过期列来自 `006`）。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `collection_id` | `INTEGER` | `NOT NULL`，`FK → collections(id)` | 分享的邮集 |
| `share_token` | `TEXT` | `NOT NULL UNIQUE` | 分享令牌（URL 中携带） |
| `password_hash` | `TEXT` | `NOT NULL` | 分享密码的 Argon2id 哈希 |
| `created_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 创建时间 |
| `expires_at` | `TEXT` | 可空（`006` 新增） | 过期时间，NULL 表示永不过期 |

**索引**（来自 `005_collection_share_links.sql`）：
- `idx_collection_share_links_collection_id` on (`collection_id`) —— 加速某邮集的全部分享链接。

### 2.10 `comments` —— 邮票评论

**用途**：访客对邮票的评论，经预审核（pre-moderation）后展示（来自 `007_comments.sql`）。

| 字段 | 类型 | 约束 | 说明 |
|------|------|------|------|
| `id` | `INTEGER` | `PRIMARY KEY AUTOINCREMENT` | 主键 |
| `stamp_id` | `INTEGER` | `NOT NULL`，`FK → stamps(id)` | 被评论的邮票 |
| `author_name` | `TEXT` | `NOT NULL` | 作者署名 |
| `author_email` | `TEXT` | `NOT NULL DEFAULT ''` | 作者邮箱，**不公开展示**，默认空串 |
| `body` | `TEXT` | `NOT NULL` | 评论正文 |
| `status` | `TEXT` | `NOT NULL DEFAULT 'pending'` | 审核状态：`pending`/`approved`/`spam`/`deleted` |
| `author_ip` | `TEXT` | `NOT NULL DEFAULT ''` | 作者 IP（反垃圾/限流用） |
| `created_at` | `TEXT` | `NOT NULL DEFAULT CURRENT_TIMESTAMP` | 创建时间 |

**索引**（来自 `007_comments.sql`）：
- `idx_comments_stamp_status` on (`stamp_id`, `status`, `id DESC`) —— 加速"某邮票已通过审核的评论"。
- `idx_comments_status` on (`status`, `id DESC`) —— 加速审核队列（按状态倒序）。

---

## 3. 迁移版本表

`schema_migrations` 表（见 [§2.1](#21-schema_migrations--迁移版本记录)）是整个迁移机制的账本。其工作流程：

1. **比对**：迁移工具读取该表得到"已应用版本集合"。
2. **计划**：扫描 `migrations/{sqlite,mariadb}/` 目录，将文件版本号与已应用集合做差集，得到待应用列表，按版本号升序排列。
3. **应用**：对每个待应用脚本，在事务内执行 SQL，成功后向 `schema_migrations` 插入一行 `(version, name, applied_at)`。
4. **幂等**：因 `version` 是主键，重复应用同一迁移会因主键冲突而失败，保证每个迁移只应用一次。

该表仅由迁移机制读写，应用业务代码不应直接操作。

---

## 4. SQLite 与 MariaDB 差异

两种后端的逻辑 schema 一一对应，仅在类型与 DDL 语法上存在系统性差异。下表为类型映射规则（左侧 SQLite，右侧 MariaDB）：

| 语义 | SQLite 类型 | MariaDB 类型 | 说明 |
|------|-------------|--------------|------|
| 自增主键 | `INTEGER PRIMARY KEY AUTOINCREMENT` | `BIGINT PRIMARY KEY AUTO_INCREMENT` | 自增语法不同；MariaDB 用 64 位整型显式声明 |
| 迁移版本号 | `INTEGER PRIMARY KEY` | `INT PRIMARY KEY` | 版本号无需 64 位 |
| 短字符串（用户名/标题/slug/token/状态等） | `TEXT` | `VARCHAR(n)` | MariaDB 按语义长度限长，如 `username VARCHAR(255)`、`share_token VARCHAR(64)`、`status VARCHAR(16)`、`session_token VARCHAR(128)` |
| 长文本（描述/正文/哈希等） | `TEXT` | `TEXT` 或 `VARCHAR(255)` | `description`/`body` 为 `TEXT`；`password_hash` MariaDB 用 `VARCHAR(255)` |
| 布尔标志 | `INTEGER NOT NULL DEFAULT 0` | `TINYINT(1) NOT NULL DEFAULT 0` | 如 `is_public` |
| 图片路径 | `TEXT NOT NULL DEFAULT ''` | `VARCHAR(1024) NOT NULL DEFAULT ''` | `image_path` |
| 时间戳 | `TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP` | `TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP` | `created_at` 等 |
| 可空时间 | `TEXT`（可空） | `DATETIME NULL`（如 `expires_at`）或 `TIMESTAMP NOT NULL` | `006` 中 MariaDB 用 `DATETIME NULL`，其它时间列用 `TIMESTAMP` |
| 唯一约束 | `UNIQUE(col_a, col_b)`（表级） | `UNIQUE KEY <name> (col_a, col_b)` | MariaDB 要求命名唯一键，如 `uq_tags_category_value` |
| 外键 | `FOREIGN KEY (col) REFERENCES t(id)` | `CONSTRAINT <name> FOREIGN KEY (col) REFERENCES t(id)` | MariaDB 外键需命名（如 `fk_stamps_collection`）；SQLite 外键内联或表级均可，默认不强制 |

**其它差异**：

- **EXIF 列（008）**：两后端均为 5 个可空 `TEXT` 列。SQLite 因单条 `ALTER TABLE` 仅能新增一列，故逐列 `ADD COLUMN`；MariaDB 同样逐列添加（语法上可合并，但保持与 SQLite 一致的迁移粒度）。
- **索引**：两后端的 `CREATE INDEX` 语法完全一致，索引名与列序一一对应（见各表"索引"小节）。
- **外键强制**：SQLite 需显式 `PRAGMA foreign_keys=ON` 才强制外键；MariaDB 由 InnoDB 存储引擎默认强制。

逻辑层（`repo/`）通过 libgda 参数化查询统一访问两种后端，上层无需感知上述差异。
