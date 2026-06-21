#!/bin/sh
set -eu

if ! command -v mariadbd >/dev/null 2>&1 || \
   ! command -v mariadb >/dev/null 2>&1 || \
   ! command -v mariadb-install-db >/dev/null 2>&1; then
  echo "MariaDB binaries unavailable, skipping integration tests"
  exit 77
fi

test_dir="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
tmp_root="$(mktemp -d "${TMPDIR:-/tmp}/philatelist-mariadb-XXXXXX")"
data_dir="${tmp_root}/data"
socket_path="${tmp_root}/mariadb.sock"
pid_path="${tmp_root}/mariadb.pid"
log_path="${tmp_root}/mariadb.log"
orm_db="philatelist_orm_test"
migrate_db="philatelist_migrate_test"

# 先初始化，保证 cleanup/trap 在任何退出路径都能引用（set -u 下不会 unbound）。
port=""
mariadbd_pid=""

# 关停一个 mariadbd 实例：优雅 SHUTDOWN → SIGTERM → SIGKILL 兜底，并等其退出。
# $1=端口（可空，用于 TCP SHUTDOWN），$2=后台进程 PID（可空）。
stop_mariadbd() {
  _stop_port="$1"
  _stop_pid="$2"
  if [ -n "$_stop_port" ]; then
    mariadb --protocol=TCP --host=127.0.0.1 --port="$_stop_port" -uroot \
      -e "SHUTDOWN" >/dev/null 2>&1 || true
  fi
  if [ -n "$_stop_pid" ]; then
    _i=0
    while [ "$_i" -lt 25 ] && kill -0 "$_stop_pid" 2>/dev/null; do
      sleep 0.2
      _i=$((_i + 1))
    done
    kill "$_stop_pid" >/dev/null 2>&1 || true
    _i=0
    while [ "$_i" -lt 10 ] && kill -0 "$_stop_pid" 2>/dev/null; do
      sleep 0.2
      _i=$((_i + 1))
    done
    kill -9 "$_stop_pid" >/dev/null 2>&1 || true
  fi
}

# 覆盖所有退出路径（含 mariadbd 尚未写 pid-file 时被中断的情形）：
# 用记录的后台 PID 关停，避免残留进程占端口影响后续运行。
cleanup() {
  stop_mariadbd "${port}" "${mariadbd_pid}"
  if [ -f "$pid_path" ]; then
    kill "$(cat "$pid_path" 2>/dev/null)" >/dev/null 2>&1 || true
  fi
  rm -rf "$tmp_root"
}

trap cleanup EXIT INT TERM HUP

mkdir -p "$data_dir"

# 用临时数据目录初始化一次性实例（与端口无关，故只需 install 一次），
# 确保 MariaDB 回归测试不依赖外部服务。
mariadb-install-db \
  --no-defaults \
  --auth-root-authentication-method=normal \
  --skip-test-db \
  --datadir="$data_dir" \
  >/dev/null

# 端口起点：默认在 10000-29999 间随机取（避开特权端口与两平台的临时端口区——
# macOS 49152+ / Linux 32768+——防止与 bind(0) 的服务器测试或系统出站连接相撞）。
# 可用 PHILATELIST_TEST_MARIADB_PORT_BASE 固定起点（便于确定性复现与排障）。
if [ -n "${PHILATELIST_TEST_MARIADB_PORT_BASE:-}" ]; then
  start_port="$PHILATELIST_TEST_MARIADB_PORT_BASE"
else
  start_port="$(awk 'BEGIN { srand(); print 10000 + int(rand() * 20000) }')"
fi

# 依次试探候选端口，让 mariadbd 自己充当“端口是否可用”的裁判：
# 端口被占时它会 bind 失败而退出，我们检测到后立刻换端口，而非空等超时。
max_port_attempts=25
attempt=0
while [ "$attempt" -lt "$max_port_attempts" ]; do
  candidate=$((start_port + attempt))
  # 回卷，避免越过 29999 进入临时端口区。
  if [ "$candidate" -gt 29999 ]; then
    candidate=$((10000 + candidate - 30000))
  fi

  # 清掉上一轮可能残留的 socket/pid，并截断日志（仅保留本轮诊断信息）。
  rm -f "$socket_path" "$pid_path"
  : > "$log_path"

  mariadbd \
    --no-defaults \
    --datadir="$data_dir" \
    --socket="$socket_path" \
    --port="$candidate" \
    --bind-address=127.0.0.1 \
    --pid-file="$pid_path" \
    --log-error="$log_path" \
    --skip-name-resolve \
    >/dev/null 2>&1 &
  mariadbd_pid=$!

  # 条件等待：轮询真正关心的条件——我们的 mariadbd 仍存活，且 @@socket 等于
  # 本实例独有的 socket 路径（确保连到的是我们、而非碰巧占用该端口的他人服务）。
  # 若进程已退出（多半端口冲突/启动失败），立即跳出去换端口，不再空等。
  ready=0
  wait_i=0
  while [ "$wait_i" -lt 150 ]; do  # 150 × 0.2s = 单端口最多等 30s
    if ! kill -0 "$mariadbd_pid" 2>/dev/null; then
      break
    fi
    probe="$(mariadb --protocol=TCP --host=127.0.0.1 --port="$candidate" -uroot \
      -N -B -e "SELECT @@socket" 2>/dev/null || true)"
    if [ "$probe" = "$socket_path" ]; then
      ready=1
      break
    fi
    sleep 0.2
    wait_i=$((wait_i + 1))
  done

  if [ "$ready" -eq 1 ]; then
    port="$candidate"
    break
  fi

  # 启动失败：先甄别“环境不允许 TCP bind”，这种情况无论换哪个端口都不行 → 跳过。
  if grep -q "Operation not permitted" "$log_path" 2>/dev/null; then
    echo "MariaDB TCP bind is not permitted in this environment, skipping integration tests"
    exit 77
  fi

  # 关停本轮残留并等其死透（释放 datadir 锁），再换下一个端口。
  stop_mariadbd "$candidate" "$mariadbd_pid"
  mariadbd_pid=""
  attempt=$((attempt + 1))
done

if [ -z "$port" ]; then
  echo "Failed to start MariaDB on any of ${max_port_attempts} candidate ports (from ${start_port})" >&2
  echo "----- last mariadbd error log -----" >&2
  cat "$log_path" >&2 || true
  exit 1
fi

mariadb --protocol=TCP --host=127.0.0.1 --port="$port" -uroot <<SQL
CREATE DATABASE ${orm_db};
CREATE DATABASE ${migrate_db};
CREATE USER 'collector'@'127.0.0.1' IDENTIFIED BY 'secret';
GRANT ALL PRIVILEGES ON ${orm_db}.* TO 'collector'@'127.0.0.1';
GRANT ALL PRIVILEGES ON ${migrate_db}.* TO 'collector'@'127.0.0.1';
FLUSH PRIVILEGES;
SQL

export PHILATELIST_TEST_MARIADB_HOST="127.0.0.1"
export PHILATELIST_TEST_MARIADB_PORT="$port"
export PHILATELIST_TEST_MARIADB_USER="collector"
export PHILATELIST_TEST_MARIADB_PASSWORD="secret"

cd "$test_dir"

export PHILATELIST_TEST_MARIADB_DATABASE="$orm_db"
./test_orm

export PHILATELIST_TEST_MARIADB_DATABASE="$migrate_db"
./test_migrate
