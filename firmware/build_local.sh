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
#   ./build_local.sh clean        # 清空本套件编译缓存（保留源码与其他项目缓存）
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
        echo "[Sofle-Dongle ZMK] 首次运行：正在初始化并拉取 ZMK / Zephyr 源码..."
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

build_dir_for() {
    local target="$1"
    echo "${WS_DIR}/build/dongle_${target}"
}

calc_cfg_fingerprint() {
    local target="$1"
    case "${target}" in
        central)
            shasum -a 256 \
                "${CFG_DIR}/sofle.conf" \
                "${CFG_DIR}/sofle_dongle.conf" \
                "${CFG_DIR}/boards/shields/sofle_dongle/sofle_dongle.conf" \
                "${CFG_DIR}/boards/shields/sofle_dongle/sofle_dongle.overlay" \
                "${CFG_DIR}/sofle_dongle.keymap" \
                "${MOD_DIR}/Kconfig" \
                | shasum -a 256 | awk '{print $1}'
            ;;
        left_periph)
            shasum -a 256 \
                "${CFG_DIR}/sofle.conf" \
                "${CFG_DIR}/sofle_left.conf" \
                "${CFG_DIR}/sofle_common.dtsi" \
                "${CFG_DIR}/sofle_left.overlay" \
                "${CFG_DIR}/sofle.keymap" \
                "${MOD_DIR}/Kconfig" \
                | shasum -a 256 | awk '{print $1}'
            ;;
        right_periph)
            shasum -a 256 \
                "${CFG_DIR}/sofle.conf" \
                "${CFG_DIR}/sofle_right.conf" \
                "${CFG_DIR}/sofle_common.dtsi" \
                "${CFG_DIR}/sofle_right.overlay" \
                "${CFG_DIR}/sofle.keymap" \
                "${MOD_DIR}/Kconfig" \
                | shasum -a 256 | awk '{print $1}'
            ;;
        left_direct)
            shasum -a 256 \
                "${CFG_DIR}/sofle.conf" \
                "${CFG_DIR}/sofle_left.conf" \
                "${CFG_DIR}/sofle_central_left.conf" \
                "${CFG_DIR}/sofle_common.dtsi" \
                "${CFG_DIR}/sofle_left.overlay" \
                "${CFG_DIR}/sofle.keymap" \
                "${MOD_DIR}/Kconfig" \
                | shasum -a 256 | awk '{print $1}'
            ;;
        *)
            echo "unknown target: ${target}" >&2
            return 1
            ;;
    esac
}

needs_pristine_build() {
    local target="$1"
    local bdir
    bdir="$(build_dir_for "${target}")"
    local stamp="${bdir}/.sofle_cfg_sha256"
    local cur
    cur="$(calc_cfg_fingerprint "${target}")"
    if [[ ! -f "${bdir}/zephyr/.config" || ! -f "${bdir}/zephyr/zephyr.dts" || ! -f "${stamp}" ]]; then
        return 0
    fi
    if [[ "$(cat "${stamp}")" != "${cur}" ]]; then
        return 0
    fi
    if ! grep -q "sofle_rgb: srgb {" "${bdir}/zephyr/zephyr.dts" 2>/dev/null; then
        return 0
    fi
    return 1
}

verify_build_stability() {
    local target="$1"
    local bdir
    bdir="$(build_dir_for "${target}")"
    local cfg="${bdir}/zephyr/.config"
    local dts="${bdir}/zephyr/zephyr.dts"
    local required=(
        "CONFIG_CLOCK_CONTROL_NRF_K32SRC_RC=y"
        "CONFIG_CLOCK_CONTROL_NRF_K32SRC_RC_CALIBRATION=y"
        "CONFIG_CLOCK_CONTROL_NRF_CALIBRATION_MAX_SKIP=0"
        "CONFIG_CLOCK_CONTROL_NRF_K32SRC_500PPM=y"
        "CONFIG_BT_CTLR_TX_PWR_PLUS_8=y"
        "CONFIG_SOC_FLASH_NRF_PARTIAL_ERASE=y"
        "CONFIG_ZERO_LATENCY_IRQS=y"
        "CONFIG_BT_CTLR_ZLI=y"
        "CONFIG_BT_CTLR_RX_BUFFERS=4"
    )
    case "${target}" in
        central)
            required+=(
                "CONFIG_SOFLE_DONGLE_HUB=y"
                "CONFIG_SOFLE_DONGLE_VIBE_LINK=y"
                "CONFIG_SOFLE_DONGLE_EXT_FONT=y"
                "CONFIG_ZMK_SPLIT_BLE_PREF_INT=12"
                "CONFIG_ZMK_SPLIT_BLE_PREF_LATENCY=10"
                "CONFIG_BT_CONN_PARAM_RETRY_COUNT=0"
                "CONFIG_ZMK_IDLE_TIMEOUT=600000"
                "CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000"
            )
            ;;
        left_periph)
            required+=(
                "CONFIG_SOFLE_HALF_LEFT=y"
                "CONFIG_SOFLE_POWER_SAFE_RGB=y"
                "CONFIG_SOFLE_OLED_HUB=y"
                "CONFIG_ZMK_SPLIT_BLE_PERIPHERAL_STACK_SIZE=1536"
                "CONFIG_ZMK_IDLE_TIMEOUT=300000"
                "CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=600000"
            )
            ;;
        right_periph)
            required+=(
                "CONFIG_SOFLE_HALF_RIGHT=y"
                "CONFIG_SOFLE_POWER_SAFE_RGB=y"
                "CONFIG_SOFLE_OLED_HUB=y"
                "CONFIG_ZMK_SPLIT_BLE_PERIPHERAL_STACK_SIZE=1536"
                "CONFIG_ZMK_IDLE_TIMEOUT=300000"
                "CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=600000"
            )
            ;;
        left_direct)
            required+=(
                "CONFIG_SOFLE_HALF_LEFT=y"
                "CONFIG_ZMK_SPLIT_ROLE_CENTRAL=y"
                "CONFIG_ZMK_SPLIT_BLE_PREF_INT=12"
                "CONFIG_ZMK_SPLIT_BLE_PREF_LATENCY=10"
                "CONFIG_BT_CONN_PARAM_RETRY_COUNT=0"
                "CONFIG_ZMK_IDLE_TIMEOUT=300000"
                "CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=600000"
            )
            ;;
    esac

    for opt in "${required[@]}"; do
        if ! grep -qx "${opt}" "${cfg}"; then
            echo "[Sofle-Dongle ZMK][ERROR] ${target} 固件缺失关键稳定性配置: ${opt}" >&2
            return 1
        fi
    done
    if grep -qx "CONFIG_BT_CTLR_XTAL_ADVANCED=y" "${cfg}"; then
        echo "[Sofle-Dongle ZMK][ERROR] ${target} 固件未关闭 CONFIG_BT_CTLR_XTAL_ADVANCED" >&2
        return 1
    fi
    if ! grep -q "sofle_rgb: srgb {" "${dts}" || ! grep -q "sofle_oled: soled {" "${dts}"; then
        echo "[Sofle-Dongle ZMK][ERROR] ${target} 固件设备树缺失短名称 behavior 节点 srgb/soled" >&2
        return 1
    fi
    if [[ "${target}" == "central" ]]; then
        if ! grep -q "sofle_vibe: svibe {" "${dts}" \
            || ! grep -q 'interrupts = < 0x23 0x3 >;' "${dts}" \
            || ! grep -q 'interrupts = < 0x2f 0x3 >;' "${dts}"; then
            echo "[Sofle-Dongle ZMK][ERROR] central 固件设备树未生效 svibe 或 SPI2/SPI3 Priority 3 中断降级" >&2
            return 1
        fi
    else
        if grep -qx "CONFIG_ZMK_RGB_UNDERGLOW=y" "${cfg}"; then
            echo "[Sofle-Dongle ZMK][ERROR] ${target} 固件错误启用了原生 CONFIG_ZMK_RGB_UNDERGLOW" >&2
            return 1
        fi
        if [[ "${target}" == "left_periph" || "${target}" == "right_periph" ]]; then
            if grep -qx "CONFIG_ZMK_SPLIT_ROLE_CENTRAL=y" "${cfg}"; then
                echo "[Sofle-Dongle ZMK][ERROR] ${target} 从机固件错误启用了 CONFIG_ZMK_SPLIT_ROLE_CENTRAL" >&2
                return 1
            fi
        fi
        if ! grep -q 'compatible = "nordic,nrf-twim";' "${dts}" || ! grep -q 'interrupts = < 0x3 0x3 >;' "${dts}"; then
            echo "[Sofle-Dongle ZMK][ERROR] ${target} 固件设备树未生效 EasyDMA TWIM / Priority 3 中断降级" >&2
            return 1
        fi
    fi
    echo "[Sofle-Dongle ZMK] 已校验 ${target} 固件蓝牙稳定性配置与设备树全部生效"
}

build_left() {
    echo "[Sofle-Dongle ZMK] 编译直连左手主手 (Central + ZMK Studio)..."
    local pristine_flag=""
    if needs_pristine_build left_direct; then
        echo "[Sofle-Dongle ZMK] 检测到配置/设备树变更，自动执行 pristine 重建 left_direct..."
        pristine_flag="-p always"
    fi
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build ${pristine_flag} -s /workspace/zmk/app -d /workspace/build/dongle_left_direct -b '${BOARD}' -S studio-rpc-usb-uart -- \
            -DSHIELD=sofle_left \
            -DZMK_CONFIG=/workspace/config \
            -DEXTRA_CONF_FILE=/workspace/config/sofle_central_left.conf \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/dongle_left_direct/zephyr/zmk.uf2 /workspace/out/sofle_v21_left_studio.uf2
    "
    verify_build_stability left_direct
    calc_cfg_fingerprint left_direct > "$(build_dir_for left_direct)/.sofle_cfg_sha256"
    echo "[Sofle-Dongle ZMK] 已输出: ${OUT_DIR}/sofle_v21_left_studio.uf2"
}

build_right() {
    echo "[Sofle-Dongle ZMK] 编译右手从机 (Peripheral + 20-Mode OLED + Boot/Wake Splash + 50FPS RGB)..."
    local pristine_flag=""
    if needs_pristine_build right_periph; then
        echo "[Sofle-Dongle ZMK] 检测到配置/设备树变更，自动执行 pristine 重建 right_periph..."
        pristine_flag="-p always"
    fi
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build ${pristine_flag} -s /workspace/zmk/app -d /workspace/build/dongle_right_periph -b '${BOARD}' -- \
            -DSHIELD=sofle_right \
            -DZMK_CONFIG=/workspace/config \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/dongle_right_periph/zephyr/zmk.uf2 /workspace/out/sofle_v21_right_periph.uf2
    "
    verify_build_stability right_periph
    calc_cfg_fingerprint right_periph > "$(build_dir_for right_periph)/.sofle_cfg_sha256"
    echo "[Sofle-Dongle ZMK] 已输出: ${OUT_DIR}/sofle_v21_right_periph.uf2"
}

build_left_periph() {
    echo "[Sofle-Dongle ZMK] 编译左手从机 (Peripheral + IS_LEFT_HALF + 20-Mode OLED + Boot/Wake Splash + 50FPS RGB)..."
    local pristine_flag=""
    if needs_pristine_build left_periph; then
        echo "[Sofle-Dongle ZMK] 检测到配置/设备树变更，自动执行 pristine 重建 left_periph..."
        pristine_flag="-p always"
    fi
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build ${pristine_flag} -s /workspace/zmk/app -d /workspace/build/dongle_left_periph -b '${BOARD}' -- \
            -DSHIELD=sofle_left \
            -DZMK_CONFIG=/workspace/config \
            -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=n \
            -DCONFIG_ZMK_SPLIT_BLE_PERIPHERAL_STACK_SIZE=1536 \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/dongle_left_periph/zephyr/zmk.uf2 /workspace/out/sofle_v21_left_periph.uf2
    "
    verify_build_stability left_periph
    calc_cfg_fingerprint left_periph > "$(build_dir_for left_periph)/.sofle_cfg_sha256"
    echo "[Sofle-Dongle ZMK] 已输出: ${OUT_DIR}/sofle_v21_left_periph.uf2"
}

build_dongle() {
    echo "[Sofle-Dongle ZMK] 编译 Sofle-Dongle v1 Rev 2.2.1 接收器 (Central + 2.0in ST7789V + W25Q128 + 9x SK6812MINI-E + Studio)..."
    local pristine_flag=""
    if needs_pristine_build central; then
        echo "[Sofle-Dongle ZMK] 检测到配置/设备树变更，自动执行 pristine 重建 central..."
        pristine_flag="-p always"
    fi
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build ${pristine_flag} -s /workspace/zmk/app -d /workspace/build/dongle_central -b '${BOARD}' -S studio-rpc-usb-uart -- \
            -DSHIELD=sofle_dongle \
            -DZMK_CONFIG=/workspace/config \
            -DZMK_EXTRA_MODULES=/workspace/module
        cp /workspace/build/dongle_central/zephyr/zmk.uf2 /workspace/out/sofle_v21_dongle_studio.uf2
    "
    verify_build_stability central
    calc_cfg_fingerprint central > "$(build_dir_for central)/.sofle_cfg_sha256"
    echo "[Sofle-Dongle ZMK] 已输出: ${OUT_DIR}/sofle_v21_dongle_studio.uf2"
}

build_reset() {
    echo "[Sofle-Dongle ZMK] 编译重置配对固件 (settings_reset)..."
    run_in_docker 0 "
        set -e
        west zephyr-export >/dev/null
        west build -s /workspace/zmk/app -d /workspace/build/dongle_reset -b '${BOARD}' -- \
            -DSHIELD=settings_reset
        cp /workspace/build/dongle_reset/zephyr/zmk.uf2 /workspace/out/sofle_v21_settings_reset.uf2
    "
    echo "[Sofle-Dongle ZMK] 已输出: ${OUT_DIR}/sofle_v21_settings_reset.uf2"
}

CMD="${1:-all}"
case "${CMD}" in
    update)
        do_update
        ;;
    clean)
        rm -rf \
            "${WS_DIR}/build/dongle_central" \
            "${WS_DIR}/build/dongle_left_periph" \
            "${WS_DIR}/build/dongle_right_periph" \
            "${WS_DIR}/build/dongle_reset" \
            "${WS_DIR}/build/dongle_left_direct"
        echo "[Sofle-Dongle ZMK] 已清空本套件编译缓存 (${WS_DIR}/build/dongle_*)"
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
