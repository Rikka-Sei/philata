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
port=$((43000 + ($$ % 1000)))
orm_db="philatelist_orm_test"
migrate_db="philatelist_migrate_test"

cleanup() {
  if [ -f "$pid_path" ]; then
    mariadb --protocol=TCP --host=127.0.0.1 --port="$port" -uroot -e "SHUTDOWN" >/dev/null 2>&1 || true
    kill "$(cat "$pid_path")" >/dev/null 2>&1 || true
  fi
  rm -rf "$tmp_root"
}

trap cleanup EXIT INT TERM

mkdir -p "$data_dir"

# 用临时数据目录拉起一次性实例，确保 MariaDB 回归测试不依赖外部服务。
mariadb-install-db \
  --no-defaults \
  --auth-root-authentication-method=normal \
  --skip-test-db \
  --datadir="$data_dir" \
  >/dev/null

mariadbd \
  --no-defaults \
  --datadir="$data_dir" \
  --socket="$socket_path" \
  --port="$port" \
  --bind-address=127.0.0.1 \
  --pid-file="$pid_path" \
  --log-error="$log_path" \
  --skip-name-resolve \
  >/dev/null 2>&1 &

ready=0
attempt=0
while [ "$attempt" -lt 60 ]; do
  if mariadb --protocol=TCP --host=127.0.0.1 --port="$port" -uroot -e "SELECT 1" >/dev/null 2>&1; then
    ready=1
    break
  fi
  sleep 1
  attempt=$((attempt + 1))
done

if [ "$ready" -ne 1 ]; then
  if grep -q "Operation not permitted" "$log_path" 2>/dev/null; then
    echo "MariaDB TCP bind is not permitted in this environment, skipping integration tests"
    exit 77
  fi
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
