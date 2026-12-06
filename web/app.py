# -*- coding: utf-8 -*-
from __future__ import print_function

import json
import os
import signal
import subprocess
import time

from flask import Flask, jsonify, render_template, request, send_from_directory

BASE_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
BIN_DIR = os.path.join(BASE_DIR, 'bin')
OUTPUT_DIR = os.path.join(BASE_DIR, 'output')
CLIENT_BIN = os.path.join(BIN_DIR, 'client')
SERVER_BIN = os.path.join(BIN_DIR, 'server')

app = Flask(__name__)
server_process = None

MODE_MAP = {
    'serial': 'serial',
    'pipelining': 'pipelining',
    'multiplex': 'multiplex'
}

OUTPUT_MAP = {
    'serial': 'serial.json',
    'pipelining': 'pipelining.json',
    'multiplex': 'multiplex.json'
}


def ensure_output_dir():
    if not os.path.isdir(OUTPUT_DIR):
        os.makedirs(OUTPUT_DIR)


def is_server_running():
    global server_process
    if server_process is None:
        return False
    return server_process.poll() is None


def read_json_file(path):
    with open(path, 'r') as f:
        return json.load(f)


def validate_int(value, default, minimum, maximum):
    try:
        parsed = int(value)
    except (TypeError, ValueError):
        parsed = default
    return max(minimum, min(maximum, parsed))


def validate_float(value, default, minimum, maximum):
    try:
        parsed = float(value)
    except (TypeError, ValueError):
        parsed = default
    return max(minimum, min(maximum, parsed))


def get_payload():
    data = request.get_json(silent=True) or {}
    mode = data.get('mode', 'serial')
    if mode not in MODE_MAP:
        mode = 'serial'
    return {
        'mode': mode,
        'requests': validate_int(data.get('requests'), 5, 1, 10),
        'delay': validate_int(data.get('delay'), 100, 0, 5000),
        'loss': validate_float(data.get('loss'), 0.0, 0.0, 1.0),
        'timeout': validate_int(data.get('timeout'), 10, 1, 60),
        'host': data.get('host') or '127.0.0.1',
        'port': validate_int(data.get('port'), 8080, 1, 65535)
    }


def run_client(config, mode):
    ensure_output_dir()
    output_path = os.path.join(OUTPUT_DIR, OUTPUT_MAP[mode])
    cmd = [
        CLIENT_BIN,
        '-m', MODE_MAP[mode],
        '-n', str(config['requests']),
        '-d', str(config['delay']),
        '-l', str(config['loss']),
        '-t', str(config['timeout']),
        '-h', config['host'],
        '-p', str(config['port']),
        '-o', output_path
    ]
    start = time.time()
    proc = subprocess.Popen(
        cmd,
        cwd=BASE_DIR,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE
    )
    stdout, stderr = proc.communicate()
    elapsed = time.time() - start

    if proc.returncode != 0:
        return {
            'success': False,
            'mode': mode,
            'returncode': proc.returncode,
            'stdout': stdout.decode('utf-8', 'ignore') if hasattr(stdout, 'decode') else stdout,
            'stderr': stderr.decode('utf-8', 'ignore') if hasattr(stderr, 'decode') else stderr,
            'elapsed_seconds': elapsed
        }

    if not os.path.exists(output_path):
        return {
            'success': False,
            'mode': mode,
            'returncode': proc.returncode,
            'stdout': stdout.decode('utf-8', 'ignore') if hasattr(stdout, 'decode') else stdout,
            'stderr': stderr.decode('utf-8', 'ignore') if hasattr(stderr, 'decode') else stderr,
            'error': '结果文件未生成',
            'elapsed_seconds': elapsed
        }

    return {
        'success': True,
        'mode': mode,
        'result': read_json_file(output_path),
        'stdout': stdout.decode('utf-8', 'ignore') if hasattr(stdout, 'decode') else stdout,
        'stderr': stderr.decode('utf-8', 'ignore') if hasattr(stderr, 'decode') else stderr,
        'elapsed_seconds': elapsed,
        'output_file': 'output/' + OUTPUT_MAP[mode]
    }


@app.route('/')
def index():
    return render_template('index.html')


@app.route('/api/server/status')
def server_status():
    return jsonify({
        'running': is_server_running(),
        'pid': server_process.pid if is_server_running() else None
    })


@app.route('/api/server/start', methods=['POST'])
def start_server():
    global server_process
    if is_server_running():
        return jsonify({'success': True, 'message': '服务器已在运行', 'pid': server_process.pid})

    if not os.path.exists(SERVER_BIN):
        return jsonify({'success': False, 'message': '未找到 bin/server，请先 make 编译'}), 400

    server_log = os.path.join(OUTPUT_DIR, 'web_server.log')
    ensure_output_dir()
    log_file = open(server_log, 'ab')
    server_process = subprocess.Popen(
        [SERVER_BIN],
        cwd=BASE_DIR,
        stdout=log_file,
        stderr=log_file,
        preexec_fn=os.setsid if hasattr(os, 'setsid') else None
    )
    time.sleep(0.3)
    return jsonify({'success': True, 'message': '服务器已启动', 'pid': server_process.pid})


@app.route('/api/server/stop', methods=['POST'])
def stop_server():
    global server_process
    if not is_server_running():
        server_process = None
        return jsonify({'success': True, 'message': '服务器未运行'})

    try:
        if hasattr(os, 'killpg'):
            os.killpg(os.getpgid(server_process.pid), signal.SIGTERM)
        else:
            server_process.terminate()
        server_process.wait()
    except Exception as exc:
        return jsonify({'success': False, 'message': str(exc)}), 500
    finally:
        server_process = None
    return jsonify({'success': True, 'message': '服务器已停止'})


@app.route('/api/run', methods=['POST'])
def run_single():
    if not os.path.exists(CLIENT_BIN):
        return jsonify({'success': False, 'message': '未找到 bin/client，请先 make 编译'}), 400
    config = get_payload()
    result = run_client(config, config['mode'])
    return jsonify(result), 200 if result['success'] else 500


@app.route('/api/run-all', methods=['POST'])
def run_all():
    if not os.path.exists(CLIENT_BIN):
        return jsonify({'success': False, 'message': '未找到 bin/client，请先 make 编译'}), 400
    config = get_payload()
    results = {}
    ok = True
    for mode in ['serial', 'pipelining', 'multiplex']:
        result = run_client(config, mode)
        results[mode] = result
        ok = ok and result.get('success', False)
    return jsonify({'success': ok, 'results': results}), 200 if ok else 500


@app.route('/api/results')
def list_results():
    ensure_output_dir()
    results = {}
    for mode, filename in OUTPUT_MAP.items():
        path = os.path.join(OUTPUT_DIR, filename)
        if os.path.exists(path):
            results[mode] = read_json_file(path)
    return jsonify({'success': True, 'results': results})


@app.route('/download/<path:filename>')
def download_file(filename):
    return send_from_directory(OUTPUT_DIR, filename, as_attachment=True)


if __name__ == '__main__':
    app.run(host='0.0.0.0', port=5000, debug=True)
