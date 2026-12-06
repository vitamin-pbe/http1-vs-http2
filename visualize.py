#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
HTTP Simulator Results Visualizer
生成HTTP/1.1与HTTP/2性能测试可视化图表
"""
from __future__ import print_function, unicode_literals
import json
import sys
import os
from glob import glob

try:
    import matplotlib
    matplotlib.use('Agg')  # 非交互式后端
    import matplotlib.pyplot as plt
    import numpy as np
    import subprocess
    
    # 自动检测并配置中文字体
    def get_chinese_font():
        """检测系统中的中文字体"""
        try:
            # 使用fc-list查找中文字体
            result = subprocess.run(['fc-list', ':lang=zh', 'family'], 
                                  capture_output=True, text=True, timeout=5)
            fonts = result.stdout.strip().split('\n')
            # 优先选择常见的字体
            for font in fonts:
                if 'WenQuanYi' in font or 'Noto' in font or 'Source Han' in font or 'SimHei' in font or 'Microsoft' in font:
                    return font.split(',')[0].strip()
            if fonts:
                return fonts[0].split(',')[0].strip()
        except:
            pass
        
        # 尝试常见字体文件路径
        common_paths = [
            '/usr/share/fonts/wqy/wqy-microhei.ttc',
            '/usr/share/fonts/wqy/wqy-zenhei.ttc',
            '/usr/share/fonts/truetype/wqy/wqy-microhei.ttc',
            '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc',
        ]
        for path in common_paths:
            if os.path.exists(path):
                return path
        return None
    
    chinese_font = get_chinese_font()
    if chinese_font:
        from matplotlib import font_manager, rcParams
        if os.path.exists(chinese_font):
            font_manager.fontManager.addfont(chinese_font)
        rcParams['font.family'] = 'sans-serif'
        rcParams['font.sans-serif'] = [chinese_font] + ['DejaVu Sans', 'Arial']
        rcParams['axes.unicode_minus'] = False
    #else:
    #    print(u"警告: 未找到中文字体，图表中文可能显示为方框")
    #    print(u"请安装中文字体: sudo apt-get install fonts-wqy-microhei")
        
except ImportError:
    print("错误: 需要安装 matplotlib 和 numpy")
    print("  pip install matplotlib numpy")
    sys.exit(1)

# Set UTF-8 encoding for stdout (Python 2 compatibility)
if sys.version_info[0] < 3:
    import codecs
    sys.stdout = codecs.getwriter('utf-8')(sys.stdout)

def load_result(filepath):
    """加载单个结果文件"""
    with open(filepath, 'r') as f:
        return json.load(f)

def short_mode_name(mode):
    """将模式名称缩短，便于图表展示"""
    if '串行' in mode:
        return u'HTTP/1.1\n串行'
    if '管道化' in mode:
        return u'HTTP/1.1\n管道化'
    if '多路复用' in mode:
        return u'HTTP/2\n多路复用'
    return mode

def mode_color(mode):
    """协议模式配色"""
    if '串行' in mode:
        return '#4C78A8'
    if '管道化' in mode:
        return '#F58518'
    if '多路复用' in mode:
        return '#54A24B'
    return '#9AA0A6'

def set_axes_background(ax, color):
    """兼容不同 matplotlib 版本设置坐标轴背景色"""
    if hasattr(ax, 'set_facecolor'):
        ax.set_facecolor(color)
    else:
        ax.set_axis_bgcolor(color)

def set_cell_background(cell, color):
    """兼容不同 matplotlib 版本设置表格单元格背景色"""
    if hasattr(cell, 'set_facecolor'):
        cell.set_facecolor(color)
    else:
        cell.set_axis_bgcolor(color)

def plot_comparison(filepaths, output='output/comparison.png'):
    """对比多种模式的性能柱状图"""
    results = []
    for fp in filepaths:
        data = load_result(fp)
        results.append({
            'mode': data['configuration']['mode'],
            'duration': data['summary']['total_duration_ms'],
            'completed': data['summary']['completed_requests'],
            'hol_count': data['summary']['hol_block_count'],
            'hol_duration': data['summary']['total_hol_block_duration_ms']
        })
    
    modes = [r['mode'] for r in results]
    labels = [short_mode_name(m) for m in modes]
    durations = [r['duration'] for r in results]
    hol_counts = [r['hol_count'] for r in results]
    hol_durations = [r['hol_duration'] for r in results]
    colors = [mode_color(m) for m in modes]
    
    fig = plt.figure(figsize=(18, 6), facecolor='#F7F9FC')
    ax1 = fig.add_subplot(1, 3, 1)
    ax2 = fig.add_subplot(1, 3, 2)
    ax3 = fig.add_subplot(1, 3, 3)
    plt.subplots_adjust(wspace=0.35)
    fig.suptitle(u'HTTP/1.1 与 HTTP/2 并发传输性能对比', fontsize=18, fontweight='bold', y=0.97)
    
    x = np.arange(len(modes))
    bars1 = ax1.bar(x, durations, color=colors, width=0.58, edgecolor='white', linewidth=1.5)
    ax1.set_title(u'加载总耗时', fontsize=14, fontweight='bold')
    ax1.set_ylabel(u'耗时 (ms)', fontsize=12)
    ax1.set_xticks(x)
    ax1.set_xticklabels(labels, fontsize=11)
    ax1.grid(True, axis='y', linestyle='--', alpha=0.28)
    ax1.set_axisbelow(True)
    ax1.spines['top'].set_visible(False)
    ax1.spines['right'].set_visible(False)
    set_axes_background(ax1, 'white')
    
    for bar in bars1:
        height = bar.get_height()
        ax1.text(bar.get_x() + bar.get_width()/2., height,
                '{:.1f} ms'.format(height),
                ha='center', va='bottom', fontsize=11, fontweight='bold')
    
    bars2 = ax2.bar(x, hol_counts, color=colors, width=0.58, edgecolor='white', linewidth=1.5)
    ax2.set_title(u'队头阻塞次数', fontsize=14, fontweight='bold')
    ax2.set_ylabel(u'HOL Blocking 次数', fontsize=12)
    ax2.set_xticks(x)
    ax2.set_xticklabels(labels, fontsize=11)
    ax2.grid(True, axis='y', linestyle='--', alpha=0.28)
    ax2.set_axisbelow(True)
    ax2.spines['top'].set_visible(False)
    ax2.spines['right'].set_visible(False)
    set_axes_background(ax2, 'white')
    
    for bar in bars2:
        height = bar.get_height()
        ax2.text(bar.get_x() + bar.get_width()/2., height,
                '{:.0f}'.format(height),
                ha='center', va='bottom', fontsize=11, fontweight='bold')

    ax3.axis('off')
    summary_rows = []
    for r in results:
        summary_rows.append([
            short_mode_name(r['mode']).replace('\n', ' '),
            '{:.1f} ms'.format(r['duration']),
            '{}'.format(r['completed'] if 'completed' in r else '-'),
            '{}'.format(r['hol_count']),
            '{:.1f} ms'.format(r['hol_duration'])
        ])

    table = ax3.table(
        cellText=summary_rows,
        colLabels=[u'协议模式', u'总耗时', u'完成请求', u'HOL次数', u'HOL总时长'],
        cellLoc='center',
        colLoc='center',
        loc='center'
    )
    table.auto_set_font_size(False)
    table.set_fontsize(11)
    table.scale(1, 1.55)
    for (row, col), cell in table.get_celld().items():
        cell.set_edgecolor('#E5E7EB')
        if row == 0:
            set_cell_background(cell, '#EEF2F7')
            cell.set_text_props(weight='bold')
        else:
            set_cell_background(cell, 'white')
    
    fig.text(0.5, 0.02,
             u'说明：总耗时越低表示资源加载越快；HOL 次数越高表示队头阻塞越明显。',
             ha='center', fontsize=10, color='#4B5563')
    plt.savefig(output, dpi=180, bbox_inches='tight')
    plt.close(fig)
    print(u'对比图已保存: ' + output)

def plot_timeline(filepath, output=None):
    """绘制单个测试的请求时间线"""
    if output is None:
        output = filepath.replace('.json', '_timeline.png')
    
    data = load_result(filepath)
    requests = data['requests']
    mode = data['configuration']['mode']
    summary = data['summary']
    
    fig, ax = plt.subplots(figsize=(13, 7), facecolor='#F7F9FC')
    set_axes_background(ax, 'white')
    
    # 颜色映射
    colors = {
        'pending': '#95a5a6',
        'waiting': '#F2B84B',
        'transferring': '#3498db',
        'completed': '#59C98D',
        'failed': '#e74c3c'
    }
    
    y_positions = range(len(requests))
    
    for i, req in enumerate(requests):
        t = req['timeline']
        if req['state'] == 'failed':
            continue
        
        # 计算各阶段时间
        start = t['send_ms']
        first_byte = t['first_byte_ms']
        complete = t['complete_ms']
        
        if start > 0 and complete > start:
            # 等待阶段 (waiting)
            if first_byte > start:
                ax.barh(i, first_byte - start, left=start, 
                       color=colors['waiting'], height=0.55, alpha=0.92,
                       edgecolor='white', linewidth=1.0)
            
            # 传输阶段 (transferring)
            if complete > first_byte:
                ax.barh(i, complete - first_byte, left=first_byte,
                       color=colors['completed'], height=0.55, alpha=0.92,
                       edgecolor='white', linewidth=1.0)
            
            # 标记HOL阻塞
            if req['hol_blocked']:
                ax.scatter([start], [i], color='#D62728', s=120, marker='x',
                           linewidths=2.0, zorder=5)
            
            ax.text(complete + max(summary['total_duration_ms'] * 0.012, 4), i,
                    '{:.1f} ms'.format(complete - start),
                    va='center', fontsize=9, color='#374151')
    
    ax.set_yticks(y_positions)
    ax.set_yticklabels([u'请求 {}'.format(r['id']) for r in requests])
    ax.set_xlabel(u'时间 (ms)', fontsize=12)
    ax.set_ylabel(u'请求 ID', fontsize=12)
    ax.set_title(u'{} - 请求时间线'.format(mode), fontsize=16, fontweight='bold')
    ax.grid(True, alpha=0.25, axis='x', linestyle='--')
    ax.set_axisbelow(True)
    ax.spines['top'].set_visible(False)
    ax.spines['right'].set_visible(False)
    ax.set_xlim(left=0)
    
    # 图例
    from matplotlib.patches import Patch
    legend_elements = [
        Patch(facecolor=colors['waiting'], label=u'等待首字节'),
        Patch(facecolor=colors['completed'], label=u'响应体传输'),
        plt.Line2D([0], [0], marker='x', color='#D62728', linestyle='None',
                  markersize=9, label=u'队头阻塞')
    ]
    ax.legend(handles=legend_elements, loc='lower right')
    fig.text(0.5, 0.02,
             u'总耗时：{:.1f} ms    完成：{} / {}    HOL次数：{}'.format(
                 summary['total_duration_ms'],
                 summary['completed_requests'],
                 summary['total_requests'],
                 summary['hol_block_count']),
             ha='center', fontsize=10, color='#4B5563')
    
    plt.tight_layout(rect=[0, 0.04, 1, 1])
    plt.savefig(output, dpi=180, bbox_inches='tight')
    plt.close(fig)
    print(u'时间线图已保存: ' + output)

def plot_network_comparison(directory, output='output/network_comparison.png'):
    """对比不同网络条件下的性能"""
    files = glob(os.path.join(directory, '*.json'))
    
    # 按延迟分组
    by_delay = {}
    for f in files:
        data = load_result(f)
        delay = data['configuration']['network_delay_ms']
        mode = data['configuration']['mode']
        duration = data['summary']['total_duration_ms']
        
        if delay not in by_delay:
            by_delay[delay] = {}
        by_delay[delay][mode] = duration
    
    if not by_delay:
        print(u'未找到测试结果文件')
        return
    
    delays = sorted(by_delay.keys())
    modes = sorted(set(m for d in by_delay.values() for m in d.keys()))
    
    fig, ax = plt.subplots(figsize=(10, 6))
    
    x = np.arange(len(delays))
    width = 0.25
    
    colors = {'HTTP/1.1 serial': '#3498db', 
              'HTTP/1.1 pipelining': '#2ecc71',
              'HTTP/2 multiplex': '#e74c3c'}
    
    for i, mode in enumerate(modes):
        values = [by_delay[d].get(mode, 0) for d in delays]
        ax.bar(x + i*width, values, width, label=mode, 
               color=colors.get(mode, '#95a5a6'))
    
    ax.set_xlabel(u'网络延迟 (ms)', fontsize=12)
    ax.set_ylabel(u'总耗时 (ms)', fontsize=12)
    ax.set_title(u'不同网络条件下的性能对比', fontsize=14, fontweight='bold')
    ax.set_xticks(x + width)
    ax.set_xticklabels(['{}ms'.format(d) for d in delays])
    ax.legend()
    ax.grid(True, alpha=0.3, axis='y')
    
    plt.tight_layout()
    plt.savefig(output, dpi=150, bbox_inches='tight')
    print(u'网络条件对比图已保存: ' + output)

def main():
    if len(sys.argv) < 2:
        print(u"用法: python visualize.py <命令> [参数]")
        print(u"\n命令:")
        print(u"  compare <file1> <file2>... - 对比多种模式")
        print(u"  timeline <file.json>         - 生成时间线图")
        print(u"  network <directory>          - 网络条件对比")
        print(u"\n示例:")
        print(u"  python visualize.py compare output/serial.json output/multiplex.json")
        print(u"  python visualize.py timeline output/result.json")
        print(u"  python visualize.py network output/")
        sys.exit(1)
    
    cmd = sys.argv[1]
    
    if cmd == 'compare' and len(sys.argv) >= 3:
        plot_comparison(sys.argv[2:])
    
    elif cmd == 'timeline' and len(sys.argv) >= 3:
        output = sys.argv[3] if len(sys.argv) >= 4 else None
        plot_timeline(sys.argv[2], output)
    
    elif cmd == 'network' and len(sys.argv) >= 3:
        output = sys.argv[3] if len(sys.argv) >= 4 else 'output/network_comparison.png'
        plot_network_comparison(sys.argv[2], output)
    
    else:
        print(u"参数错误，请检查命令和参数")
        sys.exit(1)

if __name__ == '__main__':
    main()
