#!/usr/bin/env bash
# ==============================================================================
# Sofle-Dongle v1 - 本地 Docker 一键编译 1 拖 2 ZMK 固件套件
# 用法：
#   ./build_local.sh              # 默认编译全套 4 个 .uf2（Dongle + 左从机 + 右从机 + 重置）
#   ./build_local.sh dongle       # 编译核心 3 件（dongle + left_periph + right_periph）
#   ./build_local.sh dongle_only  # 仅编译接收器 sofle_v21_dongle_studio.uf2
#   ./build_local.sh left_periph  # 仅编译左手从机 sofle_v21_left_periph.uf2
#   ./build_local.sh right_periph # 仅编译右手从机 sofle_v21_right_periph.uf2
#   ./build_local.sh reset        # 仅编译 settings_reset.uf2
#   ./build_local.sh update       # 拉取/更新 ZMK 与 Zephyr 源码依赖
#   ./build_local.sh clean        # 清空编译缓存
# ==============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
RAW_WS_DIR="${ZMK_WEST_WORKSPACE:-${SCRIPT_DIR}/.west-workspace}"
if [[ -e "${RAW_WS_DIR}" ]]; then
    WS_DIR="$(cd -P "${RAW_WS_DIR}" && pwd)"
else
    WS_DIR="${RAW_WS_DIR}"
fi
CFG_DIR="${SCRIPT_DIR}/config"
MOD_DIR="${SCRIPT_DIR}/module"
OUT_DIR="${SCRIPT_DIR}/out"

IMAGE="${ZMK_DOCKER_IMAGE:-zmkfirmware/zmk-build-arm:stable}"
BOARD="${ZMK_BOARD:-nice_nano@2.0.0//zmk}"
PROXY_URL="${ZMK_DOCKER_PROXY:-http://host.docker.internal:7890}"

mkdir -p "${WS_DIR}" "${OUT_DIR}"

run_in_docker() {
    local use_proxy="$1"
    shift
    local proxy_args=()
    if [[ "${use_proxy}" == "1" && -n "${PROXY_URL}" ]]; then
        proxy_args=(
            -e "HTTP_PROXY=${PROXY_URL}"
            -e "HTTPS_PROXY=${PROXY_URL}"
            -e "http_proxy=${PROXY_URL}"
            -e "https_proxy=${PROXY_URL}"
        )
    fi

    docker run --rm \
        ${proxy_args[@]+"${proxy_args[@]}"} \
        -v "${WS_DIR}:/workspace" \
        -v "${CFG_DIR}:/workspace/config" \
        -v "${MOD_DIR}:/workspace/module:ro" \
        -v "${OUT_DIR}:/workspace/out" \
        -w /workspace \
        "${IMAGE}" \
        bash -lc "$*"
}

ensure_workspace() {
    if [[ ! -d "${WS_DIR}/.west" || ! -d "${WS_DIR}/zmk" || ! -d "${WS_DIR}/zephyr" ]]; then
        echo "[Sofle ZMK] 首次运行：正在初始化并拉取 ZMK / Zephyr 源码..."
        do_update
    fi
}

do_update() {
    run_in_docker 1 "
        set -e
        if [ ! -d /workspace/.west ]; then
            west init -l /workspace/config
        fi
        west update --narrow -o=--depth=1
        west zephyr-export
    "
}

build_left() {
    echo "[Sofle ZMK] 编译原版直连左手主手 (Central + ZMK Studio)..."
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build -s /workspace/zmk/app -d /workspace/build/left -b '${BOARD}' -S studio-rpc-usb-uart -- \
            -DSHIELD=sofle_left \
            -DZMK_CONFIG=/workspace/config \
            -DEXTRA_CONF_FILE=/workspace/config/sofle_central_left.conf \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/left/zephyr/zmk.uf2 /workspace/out/sofle_v21_left_studio.uf2
    "
    echo "[Sofle ZMK] 已输出: ${OUT_DIR}/sofle_v21_left_studio.uf2"
}

build_right() {
    echo "[Sofle ZMK] 编译右手从机 (Peripheral, Dongle 1 拖 2 套件)..."
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build -s /workspace/zmk/app -d /workspace/build/right -b '${BOARD}' -- \
            -DSHIELD=sofle_right \
            -DZMK_CONFIG=/workspace/config \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/right/zephyr/zmk.uf2 /workspace/out/sofle_v21_right_periph.uf2
    "
    echo "[Sofle ZMK] 已输出: ${OUT_DIR}/sofle_v21_right_periph.uf2"
}

build_left_periph() {
    echo "[Sofle ZMK] 编译 Dongle 模式左手从机 (Peripheral + IS_LEFT_HALF + 20-Mode OLED + 50FPS RGB)..."
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build -s /workspace/zmk/app -d /workspace/build/left_periph -b '${BOARD}' -- \
            -DSHIELD=sofle_left \
            -DZMK_CONFIG=/workspace/config \
            -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=n \
            -DCONFIG_ZMK_SPLIT_BLE_PERIPHERAL_STACK_SIZE=1536 \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/left_periph/zephyr/zmk.uf2 /workspace/out/sofle_v21_left_periph.uf2
    "
    echo "[Sofle ZMK] 已输出: ${OUT_DIR}/sofle_v21_left_periph.uf2"
}

build_dongle() {
    echo "[Sofle ZMK] 编译 Sofle-Dongle v1 Rev 2.2.1 接收器 (Central + 2.0in ST7789V + W25Q128 + 9x SK6812MINI-E + Studio)..."
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build -s /workspace/zmk/app -d /workspace/build/dongle -b '${BOARD}' -S studio-rpc-usb-uart -- \
            -DSHIELD=sofle_dongle \
            -DZMK_CONFIG=/workspace/config \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/dongle/zephyr/zmk.uf2 /workspace/out/sofle_v21_dongle_studio.uf2
    "
    echo "[Sofle ZMK] 已输出: ${OUT_DIR}/sofle_v21_dongle_studio.uf2"
}

build_reset() {
    echo "[Sofle ZMK] 编译重置配对固件 (settings_reset)..."
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build -s /workspace/zmk/app -d /workspace/build/reset -b '${BOARD}' -- \
            -DSHIELD=settings_reset
        cp /workspace/build/reset/zephyr/zmk.uf2 /workspace/out/sofle_v21_settings_reset.uf2
    "
    echo "[Sofle ZMK] 已输出: ${OUT_DIR}/sofle_v21_settings_reset.uf2"
}

CMD="${1:-all}"
case "${CMD}" in
    update)
        do_update
        ;;
    clean)
        rm -rf "${WS_DIR}/build"
        echo "[Sofle ZMK] 已清空编译缓存 ${WS_DIR}/build"
        ;;
    left)
        ensure_workspace
        build_left
        ;;
    right|right_periph)
        ensure_workspace
        build_right
        ;;
    left_periph)
        ensure_workspace
        build_left_periph
        ;;
    dongle_only)
        ensure_workspace
        build_dongle
        ;;
    dongle)
        ensure_workspace
        build_dongle
        build_left_periph
        build_right
        ;;
    reset)
        ensure_workspace
        build_reset
        ;;
    all)
        ensure_workspace
        build_dongle
        build_left_periph
        build_right
        build_reset
        echo ""
        echo "=============================================================="
        echo "全部 4 个 1 拖 2 固件已编译完成，位于: ${OUT_DIR}"
        ls -lh "${OUT_DIR}"/*.uf2
        echo "=============================================================="
        ;;
    *)
        echo "用法: $0 [all|dongle|dongle_only|left_periph|right_periph|reset|update|clean]" >&2
        exit 1
        ;;
esac
