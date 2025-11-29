#!/bin/bash

# ESP32 三功能信号发生器项目开发环境设置脚本
# 使用方法：./dev.sh 即可自动设置环境并启动新的开发shell
# 在新shell中可以直接使用idf.py等命令，输入exit退出开发环境

# 加载配置文件
load_config() {
    local config_file="$(dirname "${BASH_SOURCE[0]}")/config.sh"
    if [ -f "$config_file" ]; then
        source "$config_file"
    fi
}

# 检测ESP-IDF路径
detect_idf_path() {
    # 首先检查环境变量和配置文件中设置的路径
    local configured_paths=(
        "$IDF_PATH"                    # 环境变量或配置文件中已设置的路径
    )

    # 如果配置的路径有效，直接使用
    for path in "${configured_paths[@]}"; do
        if [ -n "$path" ] && [ -d "$path" ] && [ -f "$path/export.sh" ]; then
            echo "$path"
            return 0
        fi
    done

    # 自动检测常见路径
    local auto_paths=(
        "${HOME}/esp/esp-idf"          # 标准安装路径
        "${HOME}/esp32/esp-idf"        # 另一种常见路径
        "/opt/esp-idf"                 # Linux系统路径
        "/usr/local/esp-idf"           # macOS Homebrew路径
        "${HOME}/.espressif/esp-idf"   # ESP-IDF安装器路径
    )

    for path in "${auto_paths[@]}"; do
        if [ -d "$path" ] && [ -f "$path/export.sh" ]; then
            echo "$path"
            return 0
        fi
    done

    return 1
}

# 显示环境信息
show_env_info() {
    echo ""
    echo "当前环境信息:"
    echo "  Python: $(python3 --version 2>/dev/null || python --version 2>/dev/null || echo "未找到")"
    echo "  IDF_PATH: $IDF_PATH"
    echo "  IDF_TOOLS_PATH: ${IDF_TOOLS_PATH:-未设置}"
    echo "  PATH包含idf.py: $(command -v idf.py >/dev/null && echo "✓" || echo "✗")"

    # 检查项目目录
    if [ -f "CMakeLists.txt" ] && [ -d "main" ]; then
        echo "  项目状态: ✓ ESP-IDF项目目录"
    else
        echo "  项目状态: ✗ 不是有效的ESP-IDF项目目录"
    fi
}

# 显示使用帮助
show_usage() {
    echo ""
    echo "常用命令:"
    echo "  idf.py build          # 构建项目"
    echo "  idf.py flash          # 烧录固件"
    echo "  idf.py monitor        # 串口监视器"
    echo "  idf.py flash monitor  # 烧录并监视"
    echo "  idf.py menuconfig     # 配置项目"
    echo "  idf.py clean          # 清理构建文件"
    echo "  exit                  # 退出开发环境"
}

# 主函数
main() {
    echo "========================================"
    echo " ESP32 三功能信号发生器开发环境设置"
    echo "========================================"

    # 加载配置文件
    load_config

    # 检查是否已设置IDF_PATH
    if [ -n "$IDF_PATH" ]; then
        echo "检测到IDF_PATH环境变量: $IDF_PATH"
        if [ ! -d "$IDF_PATH" ]; then
            echo "警告: IDF_PATH指向的路径不存在: $IDF_PATH"
        fi
    else
        echo "未检测到IDF_PATH环境变量，正在自动检测..."
        local detected_path=$(detect_idf_path)
        if [ -n "$detected_path" ]; then
            echo "自动检测到ESP-IDF路径: $detected_path"
            export IDF_PATH="$detected_path"
        else
            echo "未找到ESP-IDF安装路径。"
            echo "请手动设置IDF_PATH环境变量，或修改脚本中的DEFAULT_IDF_PATH"
            echo "例如: export IDF_PATH=$DEFAULT_IDF_PATH"
            echo ""
            echo "获取ESP-IDF的方法："
            echo "1. 下载ESP-IDF: git clone --recursive https://github.com/espressif/esp-idf.git"
            echo "2. 安装工具链: cd esp-idf && ./install.sh"
            echo "3. 设置环境: source ./export.sh"
            return 1
        fi
    fi

    # 验证ESP-IDF路径
    if [ ! -d "$IDF_PATH" ]; then
        echo "错误: ESP-IDF路径不存在: $IDF_PATH"
        return 1
    fi

    if [ ! -f "$IDF_PATH/export.sh" ]; then
        echo "错误: ESP-IDF export.sh脚本不存在: $IDF_PATH/export.sh"
        return 1
    fi

    echo "正在设置ESP-IDF环境..."
    echo "IDF_PATH: $IDF_PATH"

    # Source ESP-IDF环境设置
    if source "$IDF_PATH/export.sh"; then
        echo "✓ ESP-IDF环境设置成功"
    else
        echo "✗ ESP-IDF环境设置失败"
        return 1
    fi

    # 显示环境信息和使用帮助
    show_env_info
    show_usage

    echo ""
    echo "========================================"
    echo "  进入ESP-IDF开发环境 (输入 exit 退出)"
    echo "========================================"

    # 启动新的交互式shell
    exec "$SHELL"
}

# 直接执行脚本，设置环境并启动新shell
main
