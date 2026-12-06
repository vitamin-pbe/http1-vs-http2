#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
HTTP Simulator Results Analyzer
分析HTTP/1.1与HTTP/2并发传输性能仿真结果
"""
from __future__ import print_function, unicode_literals
import json
import sys
import os
from glob import glob

# Set UTF-8 encoding for stdout (Python 2 compatibility)
if sys.version_info[0] < 3:
    import codecs
    sys.stdout = codecs.getwriter('utf-8')(sys.stdout)

def load_result(filepath):
    """加载单个结果文件"""
    with open(filepath, 'r') as f:
        return json.load(f)

def print_summary(data):
    """打印单个结果汇总"""
    config = data['configuration']
    summary = data['summary']
    
    print("\n" + "="*60)
    print("模式: " + config['mode'])
    print("网络延迟: {}ms".format(config['network_delay_ms']))
    print("请求数: {}".format(config['concurrent_requests']))
    print("-"*60)
    print("总耗时: {:.2f} ms".format(summary['total_duration_ms']))
    print("完成请求: {}/{}".format(summary['completed_requests'], summary['total_requests']))
    print("失败请求: {}".format(summary['failed_requests']))
    
    if summary['hol_block_count'] > 0:
        print("\n队头阻塞统计:")
        print("  阻塞次数: {}".format(summary['hol_block_count']))
        print("  总阻塞时长: {:.2f} ms".format(summary['total_hol_block_duration_ms']))
    print("="*60 + "\n")

def compare_results(filepaths):
    """对比多个结果文件"""
    results = []
    for fp in filepaths:
        data = load_result(fp)
        results.append({
            'file': os.path.basename(fp),
            'mode': data['configuration']['mode'],
            'delay': data['configuration']['network_delay_ms'],
            'duration': data['summary']['total_duration_ms'],
            'completed': data['summary']['completed_requests'],
            'hol_count': data['summary']['hol_block_count'],
            'hol_duration': data['summary']['total_hol_block_duration_ms']
        })
    
    print("\n" + "="*100)
    print("{:<20} {:<12} {:<15} {:<8} {:<10} {:<15}".format("模式", "延迟(ms)", "总耗时(ms)", "完成", "HOL次数", "HOL时长(ms)"))
    print("-"*100)
    for r in results:
        print("{:<20} {:<12} {:<15.2f} {:<8} {:<10} {:<15.2f}".format(
            r['mode'], r['delay'], r['duration'], r['completed'], r['hol_count'], r['hol_duration']))
    print("="*100 + "\n")
    
    # 性能对比分析
    if len(results) > 1:
        base = results[0]['duration']
        print("性能对比（以第一个为基准）:")
        for r in results[1:]:
            diff = ((r['duration'] - base) / base) * 100
            print("  {}: {:+.1f}% ({:.2f} ms)".format(r['mode'], diff, r['duration']))
        print()

def find_hol_blocked(data):
    """找出队头阻塞的请求"""
    blocked = [r for r in data['requests'] if r['hol_blocked']]
    if blocked:
        print("\n队头阻塞请求详情（共{}个）:".format(len(blocked)))
        print("-"*80)
        for r in blocked:
            t = r['timeline']
            print("请求 {:2d}: {}".format(r['id'], r['url'][:40]))
            print("  阻塞时长: {:.2f} ms".format(r['hol_block_duration_ms']))
            print("  等待时间: {:.2f} ms".format(t['waiting_duration_ms']))
            print()
        print("-"*80 + "\n")
    else:
        print("\n无队头阻塞请求\n")

def export_csv(filepath, output=None):
    """导出为CSV格式便于Excel分析"""
    data = load_result(filepath)
    
    if output is None:
        output = filepath.replace('.json', '.csv')
    
    with open(output, 'w') as f:
        # 写入表头
        f.write("id,url,state,send_ms,first_byte_ms,complete_ms,total_ms,hol_blocked,hol_duration_ms\n")
        
        for r in data['requests']:
            t = r['timeline']
            total = t['complete_ms'] - t['send_ms']
            f.write("{},{},{},{:.2f},{:.2f},{:.2f},{:.2f},{},{:.2f}\n".format(
                r['id'], r['url'], r['state'], t['send_ms'], t['first_byte_ms'], 
                t['complete_ms'], total, r['hol_blocked'], r['hol_block_duration_ms']))
    
    print("CSV已导出: " + output)

def main():
    if len(sys.argv) < 2:
        print("用法: python analyze.py <命令> [参数]")
        print("\n命令:")
        print("  summary <file.json>       - 显示单个结果汇总")
        print("  compare <file1> <file2>... - 对比多个结果")
        print("  hol <file.json>             - 分析队头阻塞详情")
        print("  csv <file.json> [out.csv]   - 导出CSV格式")
        print("  all <directory>             - 分析目录下所有结果")
        print("\n示例:")
        print("  python analyze.py summary output/serial.json")
        print("  python analyze.py compare output/serial.json output/multiplex.json")
        print("  python analyze.py all output/")
        sys.exit(1)
    
    cmd = sys.argv[1]
    
    if cmd == 'summary' and len(sys.argv) >= 3:
        data = load_result(sys.argv[2])
        print_summary(data)
    
    elif cmd == 'compare' and len(sys.argv) >= 4:
        compare_results(sys.argv[2:])
    
    elif cmd == 'hol' and len(sys.argv) >= 3:
        data = load_result(sys.argv[2])
        print_summary(data)
        find_hol_blocked(data)
    
    elif cmd == 'csv' and len(sys.argv) >= 3:
        output = sys.argv[3] if len(sys.argv) >= 4 else None
        export_csv(sys.argv[2], output)
    
    elif cmd == 'all' and len(sys.argv) >= 3:
        files = glob(os.path.join(sys.argv[2], '*.json'))
        if files:
            compare_results(files)
        else:
            print("目录中未找到JSON文件: " + sys.argv[2])
    
    else:
        print("参数错误，请检查命令和参数")
        sys.exit(1)

if __name__ == '__main__':
    main()
